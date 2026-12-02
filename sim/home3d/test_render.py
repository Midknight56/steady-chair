"""Check the film, the world samples and the capture desktop."""

import argparse
import csv
import json
import math
from pathlib import Path
from statistics import median
import subprocess
import sys

HERE = Path(__file__).resolve().parent
WIDTH, HEIGHT = 960, 540
COURSES = ("doorway", "ramp", "stair")


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def read_rows(path):
    with path.open(encoding="utf-8", newline="") as stream:
        return list(csv.DictReader(stream))


def near(actual, expected):
    return math.isclose(float(actual), expected, abs_tol=0.00001)


def check_world(run_dir):
    steps = read_rows(run_dir / "steps.csv")
    frames = read_rows(run_dir / "frames.csv")
    require(steps and steps == frames, "rendered frame samples differ from the world trace")
    geometry = json.loads((run_dir / "geometry.json").read_text(encoding="utf-8"))
    for key, expected in {
        "door_x": 3.0, "door_low_y": 1.5, "door_high_y": 2.5,
        "ramp_start_x": 2.0, "ramp_end_x": 4.0, "ramp_rise": 0.4, "stair_drop": 0.2,
    }.items():
        require(near(geometry[key], expected), f"rendered geometry differs at {key}")

    reports = {}
    for course in COURSES:
        rows = [row for row in steps if row["course"] == course]
        require(len(rows) >= 60, f"{course}: need at least 60 frames")
        for index, row in enumerate(rows, 1):
            require(int(row["tick"]) == index * 8 and int(row["time_ns"]) == index * 40_000_000,
                    f"{course}: frame does not follow the world clock")
            require(row["hits"] == row["falls"] == "0", f"{course}: contact or fall")
            speed, turn = (float(row[key]) for key in ("applied", "applied_turn"))
            require(near(row["wheel_left"], speed - 0.25 * turn) and
                    near(row["wheel_right"], speed + 0.25 * turn),
                    f"{course}: wheel samples do not match the command")
            if course == "stair":
                heading, x = float(row["heading"]), float(row["x"])
                projected_front = x + 0.3 * math.cos(heading)
                left_x = projected_front - 0.25 * math.sin(heading)
                right_x = projected_front + 0.25 * math.sin(heading)
                for side, corner in (("left", left_x), ("right", right_x)):
                    expected = (geometry["stair_edge_x"] - corner) / math.cos(heading)
                    require(near(row[f"drop_{side}"], expected), "stair: sensor misses the drawn edge")
        require(float(rows[-1]["x"]) - float(rows[0]["x"]) > 1.2, f"{course}: chair did not move")
        reports[course] = rows

    require(float(reports["doorway"][0]["x"]) < 3 < float(reports["doorway"][-1]["x"]),
            "doorway: chair did not cross the opening")
    ramp = reports["ramp"]
    require(any(2.3 < float(row["x"]) < 3.7 and near(row["pitch"], math.atan(0.20))
                for row in ramp), "ramp: no matching uphill pitch")
    require(near(ramp[0]["pitch"], 0) and near(ramp[-1]["pitch"], 0),
            "ramp: level floor does not have level pitch")
    stair = reports["stair"]
    stopped = stair[-15:]
    require(any(row["veto"] == "1" for row in stair), "stair: missing slow veto")
    require(all(row["veto"] == "2" and row["reason"] == "3" and
                float(row["request"]) > 0 and near(row["applied"], 0) and
                near(row["x"], float(stopped[0]["x"])) and float(row["drop_left"]) > 0
                for row in stopped), "stair: guard did not stop before the edge")
    print(f"PASS: {len(steps)} frames match world steps. Doorway crossing, ramp pitch and stair stop.")
    return steps


def stair_brightness(frame, point):
    # Project into the planned stair shot and sample a five pixel square.
    eye = (8.0, 4.0, 4.5)
    target = (3.2, 0.12, -2.0)
    back = tuple(a - b for a, b in zip(eye, target))
    length = math.hypot(*back)
    bx, by, bz = (axis / length for axis in back)
    horizontal = math.hypot(bx, bz)
    right = (bz / horizontal, 0, -bx / horizontal)
    up = (-bx * by / horizontal, horizontal, -bz * by / horizontal)
    offset = tuple(a - b for a, b in zip(point, target))
    scale = HEIGHT / 4.6
    x = round(WIDTH / 2 + scale * sum(a * b for a, b in zip(right, offset)))
    y = round(HEIGHT / 2 - scale * sum(a * b for a, b in zip(up, offset)))
    require(2 <= x < WIDTH - 2 and 88 <= y < 444, "stair stop probe is outside the scene")
    samples = []
    for row in range(y - 2, y + 3):
        for col in range(x - 2, x + 3):
            pos = (row * WIDTH + col) * 3
            red, green, blue = frame[pos:pos + 3]
            samples.append(0.2126 * red + 0.7152 * green + 0.0722 * blue)
    return median(samples)


def check_stair_drop(frame, edge):
    # Check three unobstructed places across the stair width.
    edge_contrasts = []
    drop_contrasts = []
    for z in (-1.55, -1.2, -0.85):
        landing = stair_brightness(frame, (edge - 0.20, 0, z))
        strip = stair_brightness(frame, (edge - 0.045, 0.003, z))
        contrast = landing - strip
        require(contrast >= 45,
                f"stair stop: edge contrast {contrast:.1f}/255, need at least 45")
        edge_contrasts.append(contrast)
        for step in range(3):
            x = edge + step * 0.38
            height = -0.20 * step
            riser = stair_brightness(frame, (x, height - 0.10, z))
            tread = stair_brightness(frame, (x + 0.19, height - 0.20, z))
            contrast = tread - riser
            require(contrast >= 35,
                    f"stair stop: drop {step + 1} contrast {contrast:.1f}/255, need at least 35")
            drop_contrasts.append(contrast)
    print(f"PASS: stair edge contrast {min(edge_contrasts):.1f}/255 (need 45). "
          f"Three drops {min(drop_contrasts):.1f}/255 (need 35).")


def check_movie(run_dir, steps):
    movie = run_dir / "chair.avi"
    streams = json.loads(subprocess.check_output([
        "ffprobe", "-v", "error", "-show_streams", "-of", "json", str(movie),
    ]))["streams"]
    video = [stream for stream in streams if stream["codec_type"] == "video"]
    require(len(video) == 1 and (video[0]["width"], video[0]["height"]) == (WIDTH, HEIGHT),
            "movie needs one 960 by 540 picture stream")
    require(video[0]["avg_frame_rate"] == "25/1", "movie must use 25 frames per second")

    indices = {}
    for course in COURSES:
        course_indices = [i for i, step in enumerate(steps) if step["course"] == course]
        indices[course_indices[4]] = (course, 0)
        indices[course_indices[-5]] = (course, 1)

    select = "+".join(rf"eq(n\,{index})" for index in sorted(indices))
    pixels = subprocess.check_output([
        "ffmpeg", "-v", "error", "-i", str(movie), "-vf", f"select={select}",
        "-fps_mode", "passthrough", "-f", "rawvideo", "-pix_fmt", "rgb24", "-",
    ])
    frame_size = WIDTH * HEIGHT * 3
    require(len(pixels) == frame_size * len(indices), "could not open the selected frames")
    centers = {}
    for offset, index in enumerate(sorted(indices)):
        frame = pixels[offset * frame_size:(offset + 1) * frame_size]
        # The chair has a cobalt shell. Leave out the text and lower data strip.
        points = []
        for y in range(85, 425):
            for x in range(90, 870):
                pos = (y * WIDTH + x) * 3
                red, green, blue = frame[pos:pos + 3]
                if blue > 100 and blue > red * 1.65 and blue > green * 1.3:
                    points.append((x, y))
        require(len(points) >= 100, f"frame {index + 1}: no visible chair shell")
        centers[indices[index]] = tuple(sum(point[axis] for point in points) / len(points)
                                        for axis in (0, 1))
        if indices[index] == ("stair", 1):
            check_stair_drop(frame, float(steps[index]["edge_x"]))
    for course in COURSES:
        require(math.dist(centers[course, 0], centers[course, 1]) > 28,
                f"{course}: the chair did not move in the picture")
    decoded = subprocess.check_output([
        "ffprobe", "-v", "error", "-count_frames", "-select_streams", "v:0",
        "-show_entries", "stream=nb_read_frames", "-of", "csv=p=0", str(movie),
    ], text=True)
    require(int(decoded.strip()) == len(steps), "movie frame count differs from trace")
    # The movie writer can add an audio track even with every bus muted.
    sound = [stream for stream in streams if stream["codec_type"] == "audio"]
    if sound:
        pcm = subprocess.check_output([
            "ffmpeg", "-v", "error", "-i", str(movie), "-vn", "-f", "s16le", "-",
        ])
        require(pcm and not any(pcm), "movie audio is not silent")
    print("PASS: movie opens. Chair moves in all three shots. Audio is silent.")


def check_windows(run_dir):
    rows = read_rows(run_dir / "windows.csv")
    samples = [row for row in rows if row["handle"]]
    require(samples and all(row["intersects_monitor"] == "0" for row in samples),
            "full size capture window overlaps a monitor")
    require(all(row["user_desktop_windows"] == "0" for row in rows),
            "capture had a window on the user's desktop")
    print(f"PASS: {len(rows)} window samples. Zero capture windows on the user's desktop.")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("run_dir", type=Path)
    args = parser.parse_args()
    run_dir = args.run_dir.resolve()
    missing = [name for name in ("project.godot", "home.tscn", "capture.py")
               if not (HERE / name).is_file()]
    require(not missing, f'capture scene, launcher and clip are absent ({", ".join(missing)})')
    subprocess.run([sys.executable, str(HERE / "capture.py"), str(run_dir)], check=True)
    check_movie(run_dir, check_world(run_dir))
    check_windows(run_dir)


if __name__ == "__main__":
    try:
        main()
    except (AssertionError, OSError, ValueError, subprocess.CalledProcessError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        sys.exit(1)
