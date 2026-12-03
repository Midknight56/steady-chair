#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Draw the path comparison and cards. Encode the six silent clips."""

import argparse
import csv
from functools import lru_cache
import math
from pathlib import Path
import re
import statistics
import subprocess

from PIL import Image, ImageDraw, ImageFont

from capture import CLINIC_FPS, path_wobble
from check import CLIPS, STILLS, captions, frame, media, probe


WIDTH, HEIGHT, RATE = 1280, 720, 25
DOOR_CARD_SECONDS = 9
NUMBERS_SECONDS = 11
GATE_SECONDS = 12
INK = "#F2F6F4"
SOFT = "#AEC4CC"
BG = "#101F29"
PANEL = "#1A303B"
GRID = "#34515B"
TEAL = "#80E2CB"
AMBER = "#F5AE73"
FONT_DIR = Path("/usr/share/fonts/truetype/dejavu")
ENCODE = ["-an", "-c:v", "libx264", "-preset", "fast", "-crf", "19",
          "-threads", "3", "-pix_fmt", "yuv420p", "-movflags", "+faststart"]


@lru_cache
def font(size, bold):
    face = "DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf"
    return ImageFont.truetype(str(FONT_DIR / face), size)


def word(draw, x, y, value, size, color=INK, bold=False, anchor="lt"):
    draw.text((x, y), value, fill=color, font=font(size, bold), anchor=anchor)


def canvas(title, detail=None):
    image = Image.new("RGB", (WIDTH, HEIGHT), BG)
    draw = ImageDraw.Draw(image)
    word(draw, 44, 34, "Steady Chair", 22, TEAL, True)
    word(draw, 42, 73, title, 50, bold=True)
    if detail:
        word(draw, 45, 139, detail, 23, SOFT)
    return image, draw


def read_rows(file):
    with file.open(newline="", encoding="ascii") as source:
        return list(csv.DictReader(source))


def route(path):
    rows = read_rows(path)
    end = next(i for i, row in enumerate(rows) if float(row["x"]) > 3.40)
    return [(float(row["x"]), float(row["y"]), float(row["heading"]),
             float(row["applied_turn"])) for row in rows[:end + 1]]


def chair(draw, x, y, angle, color, scale):
    def shape(parts):
        return [(x + scale * (px * math.cos(angle) - py * math.sin(angle)),
                 y - scale * (px * math.sin(angle) + py * math.cos(angle)))
                for px, py in parts]

    def box(left, low, right, high, fill):
        draw.polygon(shape(((left, low), (left, high), (right, high), (right, low))), fill)

    draw.ellipse((x - 0.40 * scale, y - 0.40 * scale, x + 0.40 * scale, y + 0.40 * scale),
                 fill="#112029", outline=color, width=2)
    box(-0.18, -0.30, 0.24, 0.30, "#526D76")
    box(-0.16, -0.335, 0.17, -0.27, "#0A161D")
    box(-0.16, 0.27, 0.17, 0.335, "#0A161D")
    box(-0.18, -0.20, 0.11, 0.20, color)
    box(0.15, -0.18, 0.28, 0.18, SOFT)
    draw.line(shape(((0.07, 0), (0.27, 0))), INK, width=3)


def magnified(path, gain):
    """Keep each point's local average and multiply its sideways motion around it by gain."""
    ys = [py for _, py, _, _ in path]
    shown = []
    for i, (px, py, angle, extra) in enumerate(path):
        near = ys[max(0, i - 5):i + 6]
        middle = statistics.fmean(near)
        # Fade the magnification over the last five points, so the chair sits on its real line.
        fade = min(1.0, (len(path) - 1 - i) / 5)
        shown.append((px, middle + (py - middle) * gain * fade, angle, extra))
    return shown


def map_panel(draw, origin, path, color, label, wobble=None, gain=1):
    x, y = origin, 163
    width, height = 578, 365
    scale = 96

    def place(px, py):
        return x + 45 + (px - 0.5) * scale, y + 205 - (py - 2) * scale

    draw.rounded_rectangle((x, y, x + width, y + height), radius=16, fill=PANEL)
    word(draw, x + 22, y + 19, label, 21 if wobble else 26, color, True)
    draw.rectangle((x + 19, y + 66, x + width - 19, y + height - 19), fill="#203944")
    for px in range(1, 6):
        gx, _ = place(px, 2)
        draw.line((gx, y + 66, gx, y + height - 19), fill=GRID, width=1)
    for py in (1, 2, 3):
        _, gy = place(1, py)
        draw.line((x + 19, gy, x + width - 19, gy), fill=GRID, width=1)
    door_x, gap_top = place(3, 2.5)
    _, gap_bottom = place(3, 1.5)
    draw.rectangle((door_x - 5, y + 66, door_x + 5, gap_top), fill="#B6C8C8")
    draw.rectangle((door_x - 5, gap_bottom, door_x + 5, y + height - 19), fill="#B6C8C8")
    word(draw, door_x + 13, y + 80, "Doorway", 18, SOFT)
    points = [place(px, py) for px, py, _, _ in magnified(path, gain)]
    if len(points) > 1:
        draw.line(points, color, width=4)
    px, py = points[-1]
    chair(draw, px, py, path[-1][2], color, scale)
    if wobble:
        word(draw, x + width - 22, y + 19, f"{wobble} mm wobble", 24, color, True, anchor="rt")
        word(draw, door_x + 16, y + height - 52, "Sideways motion magnified", 16, SOFT)


def plot(draw, bounds, series, scale, progress):
    left, top, right, bottom = bounds
    middle = (top + bottom) / 2
    draw.line((left, middle, right, middle), fill=GRID, width=1)
    for values, color in series:
        points = [(left + (right - left) * j / (len(values) - 1),
                   middle - value / scale * (bottom - top) / 2)
                  for j, value in enumerate(values[:max(2, round(len(values) * progress))])]
        draw.line(points, color, width=2)


def path_frames(work):
    raw = route(work / "raw.csv")
    filtered = route(work / "filtered.csv")
    input_rows = (work / "tremor.txt").read_text(encoding="ascii").splitlines()
    start = 50
    steer = [float(row.split()[1]) for row in input_rows[start:start + 300:2]]
    first = path_wobble([(x, y) for x, y, _, _ in raw])
    second = path_wobble([(x, y) for x, y, _, _ in filtered])
    count = min(len(first), len(second))
    if count < 20:
        raise ValueError("Doorway wobble inset does not have enough motion")
    signals = ([value for _, value in first[:count]], [value for _, value in second[:count]])
    scale = max(abs(value) for signal in signals for value in signal) * 1.12
    if not scale or statistics.fmean(map(abs, signals[1])) >= statistics.fmean(map(abs, signals[0])):
        raise ValueError("The doorway take did not show less sideways shake with the filter")
    print("PASS The filtered path shows less short sideways shake.", flush=True)
    doorway = (work / "source/src/filter/t4-doorway-after.txt").read_text(encoding="utf-8")
    measured = dict(re.findall(r"^\| 815 \| ([^|]+?) \| (?:[\d.]+ \| ){4}([\d.]+) \|$", doorway, re.M))
    if measured.get("None") != "2.171" or measured.get("Fixed low pass") != "1.380":
        raise ValueError("Doorway evidence differs from the film numbers")
    # The same magnification for both trails: the widest no filter swing fills 0.45 m of the map.
    gain = 0.45 / max(abs(value) for value in signals[0])
    span = max(len(raw), len(filtered))
    for i in range(DOOR_CARD_SECONDS * RATE):
        image, draw = canvas("The same hand at the doorway")
        position = i if span <= 198 else round(i * span / 198)
        map_panel(draw, 43, raw[:position + 1], AMBER, "No filter", measured["None"], gain)
        map_panel(draw, 659, filtered[:position + 1], TEAL, "Low pass profile",
                  measured["Fixed low pass"], gain)
        draw.rounded_rectangle((43, 546, 441, 681), radius=15, fill=PANEL)
        draw.rounded_rectangle((459, 546, 1237, 681), radius=15, fill=PANEL)
        word(draw, 63, 562, "Shared joystick input", 23, bold=True)
        word(draw, 479, 562, "Sideways shake, magnified", 23, bold=True)
        word(draw, 895, 567, "No filter", 16, AMBER, True)
        word(draw, 990, 567, "Low pass profile", 16, TEAL, True)
        plot(draw, (63, 598, 421, 662), [(steer, INK)], 0.32, min(1, i / 38))
        trace_progress = (position - max(first[0][0], second[0][0])) / count
        plot(draw, (479, 598, 1217, 663), list(zip(signals, (AMBER, TEAL))),
             scale, min(1, max(0, trace_progress)))
        yield image


def guard_numbers(work):
    guard = (work / "source/src/guard/t5-after.txt").read_text(encoding="utf-8")
    if "0 stair falls, 0 kerb falls, 10000 stops held in 10000 approaches" not in guard:
        raise ValueError("The guard evidence does not match the film")
    cap = re.search(r"^T5 cap 0\.4 m/s, no guard: (\d+) falls", guard, re.M)
    if cap is None or cap.group(1) != "10000":
        raise ValueError("The speed cap evidence does not match the film")


def kerb_movie(work, takes, output):
    """The live kerb take with the guard result from 10,000 approaches under it."""
    guard_numbers(work)
    image = Image.new("RGB", (WIDTH, HEIGHT), BG)
    draw = ImageDraw.Draw(image)
    draw.rounded_rectangle((43, 556, 631, 700), radius=15, fill=PANEL)
    draw.rounded_rectangle((649, 556, 1237, 700), radius=15, fill=PANEL)
    word(draw, 67, 568, "0 falls", 56, TEAL, True)
    word(draw, 67, 640, "with the guard, 10,000 stair and kerb approaches", 20, SOFT)
    word(draw, 673, 568, "10,000 falls", 56, AMBER, True)
    word(draw, 673, 640, "with a 0.4 m/s speed cap alone, same paths and time", 20, SOFT)
    overlay = work / "kerb-overlay.png"
    image.save(overlay)
    media("ffmpeg", "-v", "error", "-y", "-filter_threads", "1",
          "-i", overlay, "-i", takes / "05-kerb/chair.avi", "-filter_complex",
          "[1:v]crop=960:504:0:36,scale=1032:542,setsar=1,tpad=stop_mode=clone:stop_duration=3[a];[0:v][a]overlay=124:6,fps=25[v]",
          "-map", "[v]", "-t", NUMBERS_SECONDS, *ENCODE, output)


GATE_PLAY_SECONDS = 9
ANSI = re.compile(r"\x1b\[[0-9;?]*[A-Za-z]")


def terminal_text(raw):
    text = ANSI.sub("", raw.decode("utf-8", errors="replace"))
    lines = []
    for row in text.replace("\r\n", "\n").split("\n"):
        lines.append(row.rsplit("\r", 1)[-1])
    return lines


def gate_movie(work, output):
    """Replay the terminal of a real gate run recorded during the film build."""
    log = (work / "gate.log").read_bytes()
    if log.startswith(b"Script started"):
        log = log[log.index(b"\n") + 1:]
    events = []
    clock = 0.0
    end = 0
    for row in (work / "gate.timing").read_text(encoding="ascii").split("\n"):
        if row.strip():
            delay, length = row.split()
            clock += float(delay)
            end += int(length)
            events.append((clock, end))
    final = "\n".join(terminal_text(log[:events[-1][1]]))
    if not re.search(r"^Red: 0 of 8\. Total time \d+ s\.$", final, re.M):
        raise ValueError("The recorded gate run did not end with Red: 0 of 8")
    total = events[-1][0]
    mono = ImageFont.truetype(str(FONT_DIR / "DejaVuSansMono.ttf"), 13)
    measured, image = None, None
    for i in range(GATE_SECONDS * RATE):
        moment = min(total, i / RATE * total / GATE_PLAY_SECONDS)
        upto = max([size for when, size in events if when <= moment], default=0)
        if upto != measured:
            image, draw = canvas("Every check passes",
                                 f"A real gate run on fresh QNX machines: {total:.0f} s shown in {GATE_PLAY_SECONDS} s")
            draw.rounded_rectangle((32, 186, 1248, 704), radius=14, fill="#0B151C", outline=GRID, width=2)
            shown = ["$ bash scripts/gate.sh", *[line for line in terminal_text(log[:upto])
                                                  if line.strip() and not line.startswith(("QNX_", "MAKEFLAGS"))]]
            for row, line in enumerate(shown[-28:]):
                draw.text((48, 198 + row * 17.6), line[:150], font=mono,
                          fill=TEAL if line.startswith("Red:") else INK)
            measured = upto
        yield image


def numbers(work):
    source = work / "source/src"
    doorway = (source / "filter/t4-doorway-after.txt").read_text(encoding="utf-8")
    entries = re.findall(r"^\| 815 \| ([^|]+?) \| (?:[\d.]+ \| ){4}([\d.]+) \|$", doorway, re.M)
    if entries != [("None", "2.171"), ("Fixed low pass", "1.380"), ("Adaptive Fourier", "1.509")]:
        raise ValueError("Doorway evidence differs from the film numbers")
    guard = (source / "guard/t5-after.txt").read_text(encoding="utf-8")
    if "0 stair falls, 0 kerb falls, 10000 stops held in 10000 approaches" not in guard:
        raise ValueError("The guard evidence does not match the film")
    image, draw = canvas("Less sideways wobble", "Mean path span in an 815 mm doorway")
    for i, ((_, value), label) in enumerate(zip(entries, ("No filter", "Low pass", "Adaptive"), strict=True)):
        x = 43 + i * 403
        draw.rounded_rectangle((x, 203, x + 386, 449), radius=18, fill=PANEL)
        color = AMBER if i == 0 else TEAL
        word(draw, x + 25, 233, label, 30, SOFT)
        word(draw, x + 21, 291, value, 69, color, True)
        word(draw, x + 251, 323, "mm", 27, SOFT)
        draw.line((x + 26, 412, x + 26 + float(value) * 136, 412), color, width=6)
    draw.line((43, 491, 1235, 491), GRID, width=2)
    word(draw, 43, 534, "0 falls", 70, TEAL, True)
    word(draw, 315, 564, "Across 10,000 stair and kerb approaches", 34, SOFT)
    return image


def gate(work):
    data = (work / "source/evidence/gate-3-runs.md").read_text(encoding="utf-8")
    results = re.findall(r"^\| ([123]) \| [0-9a-f]+ \| (8 of 8) \|$", data, re.M)
    if results != [("1", "8 of 8"), ("2", "8 of 8"), ("3", "8 of 8")]:
        raise ValueError("Three passing fresh starts must be on record")
    image, draw = canvas("Every check passes", "Three fresh starts in a row")
    for i, (run, score) in enumerate(results):
        x = 43 + i * 403
        draw.rounded_rectangle((x, 234, x + 386, 552), radius=18, fill=PANEL)
        word(draw, x + 193, 270, f"Run {run}", 34, SOFT, anchor="mt")
        word(draw, x + 193, 349, score, 77, TEAL, True, anchor="mt")
        word(draw, x + 193, 473, "checks passed", 24, INK, anchor="mt")
    return image


def write_frames(images, output):
    args = ["ffmpeg", "-v", "error", "-y", "-filter_threads", "1", "-f", "rawvideo",
            "-pixel_format", "rgb24", "-video_size", f"{WIDTH}x{HEIGHT}",
            "-framerate", str(RATE), "-i", "-", *ENCODE, output]
    with subprocess.Popen(args, stdin=subprocess.PIPE) as encoder:
        for image in images:
            encoder.stdin.write(image.tobytes())
        encoder.stdin.close()
        if encoder.wait(timeout=30):
            raise RuntimeError(f"Encoder failed for {output.name}")


def hold(image, seconds):
    for _ in range(seconds * RATE):
        yield image


def clinic_movie(work, output):
    images = work / "clinic" / "%04d.png"
    media("ffmpeg", "-v", "error", "-y", "-filter_threads", "1",
          "-framerate", CLINIC_FPS, "-i", images,
          "-vf", "scale=1152:720,pad=1280:720:64:0:color=0x101F29,fps=25",
          *ENCODE, output)


def door_movie(work, takes, output):
    """Two live home takes side by side: the same recorded hand, no filter and low pass."""
    raw = route(work / "raw.csv")
    filtered = route(work / "filtered.csv")
    def turn_shake(path):
        # Turn command at the wheels, minus its own local mean over eleven frames, in degrees per second.
        turn = [math.degrees(row[3]) for row in path]
        return statistics.fmean(abs(turn[i] - statistics.fmean(turn[i - 5:i + 6]))
                                for i in range(5, len(turn) - 5))

    shake = [turn_shake(raw), turn_shake(filtered)]
    if not shake[1] < shake[0]:
        raise ValueError("The live doorway takes did not show less steering shake with the filter")
    image, draw = canvas("The same hand at the doorway", "Two live runs from the same recording")
    for x, label, color, value in ((16, "No filter", AMBER, shake[0]),
                                   (648, "Low pass profile", TEAL, shake[1])):
        word(draw, x + 8, 535, label, 28, color, True)
        word(draw, x + 8, 580, "Shake in the turn command at the wheels, this run", 20, SOFT)
        word(draw, x + 8, 610, f"{value:.1f} degrees per second", 40, color, True)
    overlay = work / "door-overlay.png"
    image.save(overlay)
    media("ffmpeg", "-v", "error", "-y", "-filter_threads", "1",
          "-i", takes / "02-raw/chair.avi", "-i", takes / "01-home/chair.avi", "-i", overlay,
          "-filter_complex",
          "[0:v]crop=960:504:0:36,scale=616:323,setsar=1[a];"
          "[1:v]crop=960:504:0:36,scale=616:323,setsar=1[b];"
          "[2:v][a]overlay=16:190[c];[c][b]overlay=648:190,fps=25[v]",
          "-map", "[v]", "-t", DOOR_CARD_SECONDS, *ENCODE, output)
    print(f"PASS Live doorway takes side by side: turn shake {shake[0]:.1f} deg/s no filter, "
          f"{shake[1]:.1f} deg/s low pass.", flush=True)


def home_movie(take, output):
    # Crop the top banner. Keep the room, chair and readouts from the movie writer.
    media("ffmpeg", "-v", "error", "-y", "-filter_threads", "1", "-i", take / "chair.avi",
          "-vf", "crop=960:504:0:36,scale=1280:672,pad=1280:720:0:24:color=0x101F29,setsar=1",
          *ENCODE, output)


def window_report(work, takes, output):
    sources = {"01-home": takes / "01-home/windows.csv", "02-door": takes / "02-raw/windows.csv", "05-numbers": takes / "05-kerb/windows.csv", "03-stair": takes / "03-stair/windows.csv",
               "04-clinic": work / "clinic-windows.csv"}
    with output.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.writer(stream)
        for index, (scene, path) in enumerate(sources.items()):
            with path.open(newline="", encoding="utf-8") as source:
                reader = csv.reader(source)
                fields = next(reader)
                if index == 0:
                    writer.writerow(["capture", *fields])
                writer.writerows([scene, *row] for row in reader)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path)
    parser.add_argument("takes", type=Path)
    args = parser.parse_args()
    work = args.work
    output = work / "evidence"
    clips = [output / f"{stem}.mp4" for stem in CLIPS]
    home_movie(args.takes / "01-home", clips[0])
    door_movie(work, args.takes, clips[1])
    home_movie(args.takes / "03-stair", clips[2])
    clinic_movie(work, clips[3])
    kerb_movie(work, args.takes, clips[4])
    write_frames(gate_movie(work, clips[5]), clips[5])
    for stem, second in STILLS.items():
        frame(output / f"{stem}.mp4", second, output / f"{stem}.png")
    lengths = [int(probe(clip)["streams"][0]["nb_frames"]) / RATE for clip in clips]
    (output / "captions.srt").write_text(captions(lengths), encoding="utf-8")
    window_report(work, args.takes, output / "window-survey.csv")


if __name__ == "__main__":
    main()
