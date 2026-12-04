#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Draw the path comparison and cards. Encode the six silent clips."""

import argparse
import csv
from functools import lru_cache
import math
from pathlib import Path
import re
import shutil
import statistics
import subprocess
import sys

from PIL import Image, ImageDraw, ImageFont

from capture import CLINIC_FPS, path_wobble
from check import CLIPS, STILLS, TIMING_NOTE, captions, frame, gate_report, media, probe


# Every scene is drawn on a 1280 by 720 plan and rendered at S times that: 1920 by 1080.
S = 1.5
WIDTH, HEIGHT, RATE = 1920, 1080, 25
DOOR_CARD_SECONDS = 9
PRIORITY_SECONDS = 11
GATE_SECONDS = 12
DOOR_EXPLANATION = "Less shake at the wheels, not more door passes. The slower Room profile raises passes."
# The look: friendly and accessible. Sand page, white panels, access blue, sun yellow.
INK = "#1F2A36"
SOFT = "#5B6672"
BG = "#F6F2EA"
PANEL = "#FFFFFF"
GRID = "#DDD5C4"
TEAL = "#2459C4"      # access blue, dark enough for text on white
BLUE = "#2F6FDF"
SUN = "#F2B134"
AMBER = "#D9920B"     # lines and fills
AMBERT = "#8A5A00"    # amber text
FONT_DIR = Path("/usr/share/fonts/truetype/dejavu")
ENCODE = ["-an", "-c:v", "libx264", "-preset", "fast", "-crf", "19",
          "-threads", "3", "-pix_fmt", "yuv420p", "-movflags", "+faststart"]


@lru_cache
def font(size, bold):
    face = "DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf"
    return ImageFont.truetype(str(FONT_DIR / face), size)


class Scaled:
    """Draw with plan coordinates (1280 by 720) on the full size picture."""

    def __init__(self, draw):
        self.draw = draw

    @staticmethod
    def points(value):
        if isinstance(value, (int, float)):
            return value * S
        scaled = [Scaled.points(item) for item in value]
        return tuple(scaled) if isinstance(value, tuple) else scaled

    @staticmethod
    def stroke(width):
        return max(1, round(width * S)) if width else 0

    def rounded_rectangle(self, box, radius=0, fill=None, outline=None, width=1):
        self.draw.rounded_rectangle(self.points(box), radius * S, fill, outline, self.stroke(width))

    def rectangle(self, box, fill=None, outline=None, width=1):
        self.draw.rectangle(self.points(box), fill, outline, self.stroke(width))

    def ellipse(self, box, fill=None, outline=None, width=1):
        self.draw.ellipse(self.points(box), fill, outline, self.stroke(width))

    def polygon(self, xy, fill=None, outline=None):
        self.draw.polygon(self.points(xy), fill, outline)

    def line(self, xy, fill=None, width=0):
        self.draw.line(self.points(xy), fill, self.stroke(width))


def word(draw, x, y, value, size, color=INK, bold=False, anchor="lt"):
    draw.draw.text((x * S, y * S), value, fill=color, font=font(round(size * S), bold), anchor=anchor)


def canvas(title, detail=None):
    image = Image.new("RGB", (WIDTH, HEIGHT), BG)
    draw = Scaled(ImageDraw.Draw(image))
    draw.rectangle((24, 30, 29, 124), fill=SUN)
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

    draw.rounded_rectangle((x, y, x + width, y + height), radius=16, fill=PANEL, outline=GRID)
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
        draw.rounded_rectangle((43, 546, 441, 681), radius=15, fill=PANEL, outline=GRID)
        draw.rounded_rectangle((459, 546, 1237, 681), radius=15, fill=PANEL, outline=GRID)
        word(draw, 63, 562, "Shared joystick input", 23, bold=True)
        word(draw, 479, 562, "Sideways shake, magnified", 23, bold=True)
        word(draw, 895, 567, "No filter", 16, AMBERT, True)
        word(draw, 990, 567, "Low pass profile", 16, TEAL, True)
        plot(draw, (63, 598, 421, 662), [(steer, INK)], 0.32, min(1, i / 38))
        trace_progress = (position - max(first[0][0], second[0][0])) / count
        plot(draw, (479, 598, 1217, 663), list(zip(signals, (AMBER, TEAL))),
             scale, min(1, max(0, trace_progress)))
        yield image


def priority_record(work):
    load = (work / "priority-load.txt").read_text(encoding="utf-8")
    policy = (work / "priority-policy.txt").read_text(encoding="utf-8")
    accepted = "priority 20 accepted (EOK), current priority 20"
    refused = "priority 21 refused (Operation not permitted), current priority 20"
    required_policy = {f"T6 policy PASS: {line}" for line in (accepted, refused)}
    cores = re.findall(r"^Core (\d+) busy loop priority (\d+)$", load, re.M)
    if cores != [("0", "20"), ("1", "20")] or not required_policy <= set(policy.splitlines()):
        raise ValueError("Missing two checked busy loops or the filter's priority refusal")
    if not load.rstrip().endswith("T5 load PASS"):
        raise ValueError("The guest did not finish the load check")

    recordings = []
    gate = (work / "evidence/gate-run.md").read_text(encoding="utf-8")
    for priority in (40, 10):
        wheels = [(int(tick), float(left), float(right), int(braked))
                  for tick, left, right, braked in re.findall(
                      rf"^Wheels {priority} (\d+) (-?[\d.]+) (-?[\d.]+) ([01])$", load, re.M)]
        counts = [tuple(map(int, fields)) for fields in re.findall(
            rf"^Counts {priority} (\d+) (\d+) (\d+) (\d+) (\d+)$", load, re.M)]
        if (len(wheels) < 2 or min(wheels[0][1:3]) <= 0 or wheels[0][3] != 0
                or wheels[-1][1:] != (0, 0, 1)
                or any(a[0] >= b[0] for a, b in zip(wheels, wheels[1:]))):
            raise ValueError(f"Priority {priority}: missing live wheel motion or the held brake")
        if not counts:
            raise ValueError(f"Priority {priority}: missing approach counts")
        total = len(counts)
        first_stop = (0, 1, 0) if priority == 40 else (0, 0, 1)
        if counts[0][2:] != first_stop:
            raise ValueError(f"Priority {priority}: the recorded first stop has the wrong cause")
        previous = (0, 0, 0)
        for index, (done, trials, falls, guard, backstop) in enumerate(counts, 1):
            outcomes = (falls, guard, backstop)
            changes = sorted(new - old for new, old in zip(outcomes, previous, strict=True))
            if (done, trials) != (index, total) or changes != [0, 0, 1]:
                raise ValueError(f"Priority {priority}: approach counts are incomplete")
            previous = outcomes
        summary = (f"T5 load: guard at priority {priority}: {falls} falls of {trials}, "
                   f"{guard} stopped by the guard, {backstop} stopped by the drive's guard backstop")
        if summary not in load.splitlines() or summary not in gate:
            raise ValueError(f"Priority {priority}: the live counts and gate summary differ")
        recordings.append((priority, wheels, counts))
    if len(recordings[0][2]) != len(recordings[1][2]):
        raise ValueError("The two priorities ran different numbers of approaches")
    return cores, recordings, accepted, refused


def priority_movie(cores, recordings, accepted, refused):
    span = max(wheels[-1][0] - wheels[0][0] for _, wheels, _ in recordings)
    top_speed = max(speed for _, wheels, _ in recordings for row in wheels for speed in row[1:3])
    approach_frames = 3 * RATE
    count_frames = 4 * RATE
    for i in range(PRIORITY_SECONDS * RATE):
        detail = ("Two approaches replayed from live QNX wheel and brake readings"
                  if i <= approach_frames else "Recorded approaches and stop counts from the same QNX run")
        image, draw = canvas("Who stops the chair under load?",
                             detail)
        draw.rounded_rectangle((44, 184, 1236, 227), 10, fill=PANEL, outline=GRID)
        word(draw, 64, 195, "Load in both runs", 20, SOFT, True)
        for panel, (core, priority) in enumerate(cores):
            x = 314 + panel * 450
            word(draw, x, 195, f"Core {core}    Busy loop at priority {priority}", 20, AMBERT, True)
        for panel, (priority, wheels, counts) in enumerate(recordings):
            x = 44 + panel * 605
            color = (TEAL, AMBERT)[panel]
            draw.rounded_rectangle((x, 238, x + 587, 557), 14, fill=PANEL, outline=GRID)
            word(draw, x + 20, 253, f"Guard priority {priority}", 32, color, True)
            word(draw, x + 22, 294, "Drive backstop on", 20, SOFT)
            tick = wheels[0][0] + i * span / approach_frames
            seen = [row for row in wheels if row[0] <= tick]
            _, left, right, braked = seen[-1]
            if len(seen) == len(wheels):
                stop = "Guard holds brake" if counts[0][3] else "Backstop holds brake"
            else:
                stop = "Brake set" if braked else "Chair moving"
            word(draw, x + 22, 331, stop, 22, color, True)
            word(draw, x + 565, 334, f"Wheels {left:.4f} / {right:.4f} m/s", 19, INK, anchor="rt")
            draw.line((x + 24, 426, x + 563, 426), fill=GRID, width=2)
            for wheel, ink, width in ((1, color, 5), (2, INK, 2)):
                points = [(x + 24 + 539 * (row[0] - wheels[0][0]) / span,
                           426 - 58 * row[wheel] / top_speed) for row in seen]
                if len(points) > 1:
                    draw.line(points, fill=ink, width=width)
            progress = min(len(counts), max(0, (i - approach_frames) * len(counts) // count_frames))
            draw.rounded_rectangle((x + 22, 532, x + 565, 539), 3, fill=GRID)
            if progress:
                done, total, falls, guard, backstop = counts[progress - 1]
                word(draw, x + 22, 451, f"{guard} guard stops", 24, TEAL, True)
                word(draw, x + 280, 451, f"{backstop} backstop stops", 24, AMBERT, True)
                word(draw, x + 22, 495, f"{done} of {total} approaches", 22, SOFT)
                word(draw, x + 565, 495, f"{falls} falls", 22, INK, True, anchor="rt")
                draw.rounded_rectangle((x + 22, 532, x + 22 + 543 * done / total, 539), 3, fill=color)
            else:
                word(draw, x + 22, 495, "Same first approach under load", 22, SOFT)
        if i >= approach_frames + count_frames:
            draw.rounded_rectangle((44, 574, 1236, 655), 12, fill=PANEL, outline=GRID)
            word(draw, 64, 586, f"Filter: {accepted}", 20, SOFT)
            word(draw, 64, 615, f"Filter: {refused}", 23, INK, True)
        yield image


GATE_PLAY_SECONDS = 7
ANSI = re.compile(r"\x1b\[[0-9;?]*[A-Za-z]")


def terminal_text(raw):
    text = ANSI.sub("", raw.decode("utf-8", errors="replace"))
    lines = []
    for row in text.replace("\r\n", "\n").split("\n"):
        lines.append(row.rsplit("\r", 1)[-1])
    return lines


def gate_movie(work):
    """Replay the terminal of a real gate run recorded during the film build."""
    log = (work / "gate.log").read_bytes()
    if log.startswith(b"Script started"):
        log = log[log.index(b"\n") + 1:]
    chunks = []
    clock = 0.0
    end = 0
    for row in (work / "gate.timing").read_text(encoding="ascii").split("\n"):
        if row.strip():
            delay, length = row.split()
            clock += float(delay)
            end += int(length)
            chunks.append((clock, end))
    rows, summary = gate_report("\n".join(terminal_text(log[:chunks[-1][1]])))
    if (rows, summary) != gate_report((work / "evidence/gate-run.md").read_text(encoding="utf-8")):
        raise ValueError("The live gate output differs from the saved table")
    moments = []
    for row, label in rows:
        marker = f"Running {row}. {label}".encode()
        offset = log.index(marker) + len(marker)
        moments.append(next(when for when, end in chunks if end >= offset))
    total = chunks[-1][0]
    for i in range(GATE_SECONDS * RATE):
        complete = i >= GATE_PLAY_SECONDS * RATE
        moment = i / RATE * total / GATE_PLAY_SECONDS
        title = "All ten checks pass" if complete else "Steady Chair checks in progress"
        image, draw = canvas(title, "Recorded run on fresh QNX machines, sped up")
        for index, ((row, label), started) in enumerate(zip(rows, moments, strict=True)):
            y = 183 + 42 * index
            active = moment >= started
            fill = PANEL if index % 2 == 0 or active else BG
            draw.rounded_rectangle((44, y, 1236, y + 39), 7, fill=fill)
            word(draw, 61, y + 8, row, 23, TEAL if active else SOFT, True)
            word(draw, 183, y + 8, label, 23, INK if active else SOFT)
            if complete:
                word(draw, 1209, y + 8, "PASS", 23, TEAL, True, anchor="rt")
            elif active and (index == len(moments) - 1 or moment < moments[index + 1]):
                word(draw, 1209, y + 8, "Running", 23, AMBERT, True, anchor="rt")
        if complete:
            word(draw, 48, 620, summary, 29, TEAL, True)
        word(draw, 49, 659, TIMING_NOTE, 19, SOFT)
        yield image


def saved_gate_card(record, log):
    """Draw the saved result without inventing progress times."""
    rows, summary = gate_report(record)
    if (rows, summary) != gate_report(log):
        raise ValueError("The full gate log differs from the saved record")
    if re.findall(r"^Running (\S+(?: load)?)\. (.+)$", log, re.M) != rows:
        raise ValueError("The full gate log has different rows or order")
    commit = re.search(r"^Fresh clone of commit ([0-9a-f]{40}),", record, re.M)
    if commit is None or commit[1] not in log.splitlines()[0]:
        raise ValueError("The full gate log does not identify the saved commit")
    total = summary.removesuffix(" s.").rsplit(" ", 1)[-1]
    if f"gate_exit=0 seconds={total}" not in log.splitlines():
        raise ValueError("The full gate log does not confirm the saved result and time")

    times = {row: seconds for row, seconds in re.findall(
        r"^\| (\S+(?: load)?) \| [^|]+ \| PASS \| [^|]+ \| *(\d+ s)? *\|$", record, re.M)}
    if tuple(times) != tuple(row for row, _ in rows):
        raise ValueError("The saved gate record does not have a time column for every row")
    image, draw = canvas("All ten checks pass",
                         f"Saved record of the whole gate at commit {commit[1][:7]}")
    for index, (row, label) in enumerate(rows):
        y = 183 + 42 * index
        fill = PANEL if index % 2 == 0 else BG
        draw.rounded_rectangle((44, y, 1236, y + 39), 7, fill=fill)
        word(draw, 61, y + 8, row, 23, TEAL, True)
        word(draw, 183, y + 8, label, 23)
        if times[row]:
            word(draw, 1080, y + 8, times[row], 21, SOFT, anchor="rt")
        word(draw, 1209, y + 8, "PASS", 23, TEAL, True, anchor="rt")
    word(draw, 48, 620, summary, 29, TEAL, True)
    word(draw, 49, 659, TIMING_NOTE, 19, SOFT)
    return image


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
        draw.rounded_rectangle((x, 203, x + 386, 449), radius=18, fill=PANEL, outline=GRID)
        color = AMBER if i == 0 else TEAL
        word(draw, x + 25, 233, label, 30, SOFT)
        word(draw, x + 21, 291, value, 69, color, True)
        word(draw, x + 251, 323, "mm", 27, SOFT)
        draw.line((x + 26, 412, x + 26 + float(value) * 136, 412), color, width=6)
    draw.line((43, 491, 1235, 491), GRID, width=2)
    word(draw, 43, 534, "0 falls", 70, TEAL, True)
    word(draw, 315, 564, "Across 10,000 stair and kerb approaches", 34, SOFT)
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
          "-vf", "scale=1728:1080,pad=1920:1080:96:0:color=0xF6F2EA,fps=25",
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
    less = 100 * (1 - shake[1] / shake[0])
    image, draw = canvas("The same hand at the doorway", "Two live runs from the same recording")
    top, bottom = 176, 676
    for x, label, pill, ink, value, winner in (
            (24, "No filter", SUN, INK, shake[0], False),
            (700, "Low pass profile", BLUE, "#FFFFFF", shake[1], True)):
        draw.rounded_rectangle((x, top, x + 556, bottom), 22, fill=PANEL,
                               outline=BLUE if winner else GRID, width=4 if winner else 2)
        width = font(24, True).getlength(label)
        draw.rounded_rectangle((x + 20, top + 16, x + 52 + width, top + 58), 21, fill=pill)
        word(draw, x + 36, top + 26, label, 24, ink, True)
        draw.rectangle((x + 10, top + 64, x + 546, top + 341), outline=GRID, width=2)
        word(draw, x + 24, top + 352, "Shake in the turn command at the wheels, this run", 19, SOFT)
        number = f"{value:.2f}"
        word(draw, x + 24, top + 374, number, 96, TEAL if winner else INK, True)
        word(draw, x + 24 + font(96, True).getlength(number) + 18, top + 396, "degrees", 28, SOFT)
        word(draw, x + 24 + font(96, True).getlength(number) + 18, top + 430, "per second", 28, SOFT)
    # The plain winner line, between the two cards.
    for y, text, size, color, bold in ((338, "Low pass", 20, SOFT, True), (366, "shakes", 22, SOFT, False),
                                       (398, f"{less:.0f}%", 44, TEAL, True), (452, "less", 22, SOFT, False)):
        word(draw, 640, y, text, size, color, bold, anchor="mt")
    overlay = work / "door-overlay.png"
    image.save(overlay)
    media("ffmpeg", "-v", "error", "-y", "-filter_threads", "1",
          "-i", takes / "02-raw/chair.avi", "-i", takes / "01-home/chair.avi", "-i", overlay,
          "-filter_complex",
          f"[0:v]crop=700:356:200:88,scale={round(532 * S)}:{round(271 * S)},setsar=1[a];"
          f"[1:v]crop=700:356:200:88,scale={round(532 * S)}:{round(271 * S)},setsar=1[b];"
          f"[2:v][a]overlay={round(36 * S)}:{round((top + 66) * S)}[c];"
          f"[c][b]overlay={round(712 * S)}:{round((top + 66) * S)},fps=25[v]",
          "-map", "[v]", "-t", DOOR_CARD_SECONDS, *ENCODE, output)
    (work / "evidence" / "door-shake.txt").write_text(
        f"No filter {shake[0]:.4f} deg/s, low pass {shake[1]:.4f} deg/s, {less:.2f}% less (shown as {less:.0f}%).\n",
        encoding="utf-8")
    print(f"PASS Live doorway takes side by side: turn shake {shake[0]:.4f} deg/s no filter, "
          f"{shake[1]:.4f} deg/s low pass, {less:.2f}% less.", file=sys.stderr, flush=True)


def home_movie(take, output):
    # Crop the top banner. Keep the room, chair and readouts from the movie writer.
    media("ffmpeg", "-v", "error", "-y", "-filter_threads", "1", "-i", take / "chair.avi",
          "-vf", "crop=960:504:0:36,scale=1920:1008,pad=1920:1080:0:36:color=0xF6F2EA,setsar=1",
          *ENCODE, output)


def window_report(work, takes, output):
    sources = {"01-home": takes / "01-home/windows.csv", "02-door": takes / "02-raw/windows.csv",
               "03-stair": takes / "03-stair/windows.csv",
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


def write_captions(output):
    lengths = [float(probe(output / f"{stem}.mp4")["streams"][0]["duration"]) for stem in CLIPS]
    (output / "captions.srt").write_text(captions(lengths, DOOR_EXPLANATION), encoding="utf-8")


def render_saved_gate(output, record_path, log_path):
    record = record_path.read_text(encoding="utf-8")
    log = log_path.read_text(encoding="utf-8")
    card = saved_gate_card(record, log)
    notes_path = output / "live-checks.txt"
    notes = notes_path.read_text(encoding="utf-8").splitlines()
    _, summary = gate_report(record)
    _, previous = gate_report((output / "gate-run.md").read_text(encoding="utf-8"))
    if notes[4:5] != [previous]:
        raise ValueError("The previous gate summary is missing from the film checks")

    write_frames(hold(card, GATE_SECONDS), output / "06-gate.mp4")
    write_captions(output)
    (output / "gate-run.md").write_text(record, encoding="utf-8")
    notes[4] = summary
    notes_path.write_text("\n".join(notes) + "\n", encoding="utf-8")
    print(f"PASS Saved gate card matches the full run log. {summary}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path, help="film work folder, or output folder with --saved-gate")
    parser.add_argument("takes", type=Path, nargs="?")
    parser.add_argument("--saved-gate", type=Path, help="replace only the gate clip using this saved record")
    parser.add_argument("--gate-log", type=Path, help="full run log for --saved-gate")
    args = parser.parse_args()
    if args.saved_gate:
        if args.gate_log is None or args.takes is not None:
            parser.error("--saved-gate requires --gate-log and reuses all other clips")
        render_saved_gate(args.work, args.saved_gate, args.gate_log)
        return
    if args.gate_log is not None:
        parser.error("--gate-log requires --saved-gate")
    work = args.work
    output = work / "evidence"
    clips = [output / f"{stem}.mp4" for stem in CLIPS]
    if args.takes is not None:
        home_movie(args.takes / "01-home", clips[0])
        door_movie(work, args.takes, clips[1])
        home_movie(args.takes / "03-stair", clips[2])
        clinic_movie(work, clips[3])
        frame(clips[3], 20, output / "clinic-page.jpg")
        for stem, second in STILLS.items():
            frame(output / f"{stem}.mp4", second, output / f"{stem}.png")
        window_report(work, args.takes, output / "window-survey.csv")
    recording = priority_record(work)
    write_frames(priority_movie(*recording), clips[4])
    write_frames(gate_movie(work), clips[5])
    write_captions(output)
    for name in ("priority-load.txt", "priority-policy.txt"):
        shutil.copyfile(work / name, output / name)
    print("PASS Live wheel motion, held brakes, approach counts and the filter priority refusal.")


if __name__ == "__main__":
    main()
