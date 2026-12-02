#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Draw the path comparison and cards. Encode the five silent clips."""

import argparse
import csv
from functools import lru_cache
import math
from pathlib import Path
import re
import statistics
import subprocess

from PIL import Image, ImageDraw, ImageFont

from capture import headless_survey, path_wobble
from check import CLIPS, STILLS, captions, frame


WIDTH, HEIGHT, RATE = 1280, 720, 25
LENGTHS = (10, 12, 14, 11, 10)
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
    word(draw, x + 22, y + 19, label, 26, color, True)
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
    for i in range(LENGTHS[0] * RATE):
        image, draw = canvas("The same hand at the doorway")
        position = i if span <= 198 else round(i * span / 198)
        map_panel(draw, 43, raw[:position + 1], AMBER, "No filter", measured["None"], gain)
        map_panel(draw, 659, filtered[:position + 1], TEAL, "Steady Chair filter",
                  measured["Fixed low pass"], gain)
        draw.rounded_rectangle((43, 546, 441, 681), radius=15, fill=PANEL)
        draw.rounded_rectangle((459, 546, 1237, 681), radius=15, fill=PANEL)
        word(draw, 63, 562, "Shared joystick input", 23, bold=True)
        word(draw, 479, 562, "Sideways shake, magnified", 23, bold=True)
        word(draw, 930, 567, "No filter", 16, AMBER, True)
        word(draw, 1031, 567, "Steady Chair filter", 16, TEAL, True)
        plot(draw, (63, 598, 421, 662), [(steer, INK)], 0.32, min(1, i / 38))
        trace_progress = (position - max(first[0][0], second[0][0])) / count
        plot(draw, (479, 598, 1217, 663), list(zip(signals, (AMBER, TEAL))),
             scale, min(1, max(0, trace_progress)))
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


def write_frames(images, output, env=None):
    args = ["ffmpeg", "-v", "error", "-y", "-filter_threads", "1", "-f", "rawvideo",
            "-pixel_format", "rgb24", "-video_size", f"{WIDTH}x{HEIGHT}",
            "-framerate", str(RATE), "-i", "-", *ENCODE, output]
    with subprocess.Popen(args, stdin=subprocess.PIPE, env=env) as encoder:
        for image in images:
            encoder.stdin.write(image.tobytes())
        encoder.stdin.close()
        if encoder.wait(timeout=30):
            raise RuntimeError(f"Encoder failed for {output.name}")


def hold(image, seconds):
    for _ in range(seconds * RATE):
        yield image


def project(x, y, z):
    return (134 + x * 123 + (4 - y) * 77, 271 + x * 12 + (4 - y) * 40 - z * 130)


def face(draw, points, color, edge=None):
    draw.polygon([project(*point) for point in points], fill=color, outline=edge)


def surface(draw, x0, x1, y0, y1, z, color):
    face(draw, ((x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)), color)


def stair_room(edge):
    image, draw = canvas("A stop at the stair top")
    wall = "#627677"
    face(draw, ((0, 4, -.76), (6, 4, -.76), (6, 4, 1.08), (0, 4, 1.08)), wall)
    for x in (0.55, 1.24, 1.93):
        face(draw, ((x, 4, .42), (x + .4, 4, .42),
                    (x + .4, 4, .88), (x, 4, .88)), "#293F48", "#879791")
        face(draw, ((x + .055, 4, .49), (x + .345, 4, .49),
                    (x + .345, 4, .81), (x + .055, 4, .81)), "#ABC4B1")
    face(draw, ((0, 0, -.76), (0, 4, -.76), (0, 4, 1.08), (0, 0, 1.08)), "#455B60")
    # Profiles match the standard home's three drops and 0.38 m treads.
    ends = (0, edge, edge + .38, edge + .76, 6)
    heights = (0, -.20, -.40, -.60)
    colors = ("#B69C78", "#AC906D", "#9D805F", "#90A195")
    for i in reversed(range(len(heights))):
        x0, x1 = ends[i:i + 2]
        z = heights[i]
        face(draw, ((x0, 0, -.76), (x1, 0, -.76),
                    (x1, 0, z), (x0, 0, z)), "#5D5143", "#766451")
        surface(draw, x0, x1, 0, 4, z, colors[i])
        for y in (.5, 1, 1.5, 2, 2.5, 3, 3.5):
            draw.line((project(x0, y, z), project(x1, y, z)), fill="#6C634F", width=1)
        if i:
            face(draw, ((x0, 0, z), (x0, 4, z),
                        (x0, 4, heights[i - 1]), (x0, 0, heights[i - 1])), "#493A30")
    surface(draw, edge - .065, edge, 0, 4, .004, "#363C37")
    px, py = project(edge, .23, 0)
    draw.line((px, py, px + 46, py + 53, px + 79, py + 53), fill=INK, width=2)
    word(draw, px + 88, py + 44, "Stair edge", 20, INK)
    return image


def stair_frame(room, state):
    image = room.copy()
    draw = ImageDraw.Draw(image)
    x, y = (float(state[axis]) for axis in ("x", "y"))
    edge = float(state["edge_x"])
    stopped = int(state["veto"]) == 2
    for side, sensor in ((-.25, "drop_right"), (.25, "drop_left")):
        start = x + .30
        end = min(edge, start + float(state[sensor]))
        draw.line((project(start, y + side, .02), project(end, y + side, .02)), AMBER, width=4)
        px, py = project(end, y + side, .02)
        draw.ellipse((px - 4, py - 4, px + 4, py + 4), fill=AMBER)

    def box(left, right, half, low, high, top, front, side):
        a, b, c, d = x + left, x + right, y - half, y + half
        face(draw, ((a, c, low), (b, c, low), (b, c, high), (a, c, high)), side)
        face(draw, ((b, c, low), (b, d, low), (b, d, high), (b, c, high)), front)
        surface(draw, a, b, c, d, high, top)

    def wheel(offset, side, height, radius):
        center = project(x + offset, y + side, height)
        outline = [project(x + offset + radius * math.cos(n * math.tau / 24), y + side,
                           height + radius * math.sin(n * math.tau / 24)) for n in range(24)]
        draw.polygon(outline, fill="#202729", outline="#0E171B")
        px, py = center
        width = radius * 43
        draw.ellipse((px - width, py - width, px + width, py + width), fill="#89A5AB")

    # The stair drive steers straight. Sizes match the home chair.
    wheel(-.30, .25, .16, .16)
    wheel(.30, .25, .07, .07)
    box(-.35, .22, .22, .12, .33, "#65BDAE", "#2F746D", "#3F8D82")
    box(.21, .40, .21, .075, .115, "#405158", "#233139", "#2B3941")
    box(-.31, .22, .245, .49, .57, "#354B54", "#182A32", "#243A42")
    box(-.35, -.24, .24, .54, .99, "#9DEBD8", "#579B96", "#4CAD9D")
    wheel(-.30, -.27, .16, .16)
    wheel(.30, -.27, .07, .07)
    draw.line((project(x - .21, y - .27, .58), project(x - .21, y - .27, .76),
               project(x + .12, y - .27, .76)), fill="#172730", width=6)

    draw.rounded_rectangle((43, 610, 1237, 683), radius=15, fill=PANEL)
    for start, label, value, color in (
        (66, "Forward input", "Held", TEAL),
        (418, "Chair speed", f"{float(state['applied']):.2f} m/s", INK),
        (802, "Guard", "Stops at the drop" if stopped else "Watches the edge", AMBER if stopped else INK),
    ):
        word(draw, start, 622, label, 17, SOFT)
        word(draw, start, 646, value, 23, color, True)
    return image


def stair_frames(work):
    rows = read_rows(work / "stair-shot.csv")
    room = stair_room(float(rows[-1]["edge_x"]))
    display_frames = min(len(rows), 195)
    for i in range(display_frames):
        yield stair_frame(room, rows[round(i * (len(rows) - 1) / (display_frames - 1))])
    final = stair_frame(room, rows[-1])
    for _ in range(LENGTHS[1] * RATE - display_frames):
        yield final


def clinic_frames(work):
    for index, length in enumerate((4, 5, 5), 1):
        with Image.open(work / f"clinic-{index}.png") as screenshot:
            page = screenshot.convert("RGB")
            page.thumbnail((WIDTH, HEIGHT), Image.Resampling.LANCZOS)
            image = Image.new("RGB", (WIDTH, HEIGHT), page.getpixel((0, 0)))
            image.paste(page, ((WIDTH - page.width) // 2, (HEIGHT - page.height) // 2))
            yield from hold(image, length)


def window_report(work, output):
    sources = {"door": work / "door-windows.csv", "stair": work / "stair-windows.csv",
               "clinic": work / "clinic-windows.csv"}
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
    args = parser.parse_args()
    work = args.work
    output = work / "evidence"
    clips = [output / f"{stem}.mp4" for stem in CLIPS]
    with headless_survey(work / "door-windows.csv") as env:
        write_frames(path_frames(work), clips[0], env)
    with headless_survey(work / "stair-windows.csv") as env:
        write_frames(stair_frames(work), clips[1], env)
    write_frames(clinic_frames(work), clips[2])
    write_frames(hold(numbers(work), LENGTHS[3]), clips[3])
    write_frames(hold(gate(work), LENGTHS[4]), clips[4])
    for stem, second in STILLS.items():
        frame(output / f"{stem}.mp4", second, output / f"{stem}.png")
    (output / "captions.srt").write_text(captions(LENGTHS), encoding="utf-8")
    window_report(work, output / "window-survey.csv")


if __name__ == "__main__":
    main()
