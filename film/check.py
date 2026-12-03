#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Verify the Steady Chair film bundle."""

import argparse
import csv
import json
import math
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from fractions import Fraction


OUTPUT = Path(__file__).resolve().parents[1] / "evidence/film"
CLIPS = ("01-home", "02-door", "03-stair", "04-clinic", "05-priority", "06-gate")
# These clips show the live home recorder or clinic browser.
SURVEYED = {"01-home", "02-door", "03-stair", "04-clinic"}
CLIP_LIMITS = {"01-home": (10, 15), "02-door": (8, 10), "05-priority": (10, 12)}
CAPTIONS = (
    "The QNX controller drives the chair through the door.",
    "Same shaky hand. Steadier path through the door.",
    "The guard stops the chair before the stairs.",
    "The clinician fits and approves the settings.",
    "Under load, the guard stops the chair. At lower priority, the drive takes over.",
    "All ten checks pass in the recorded run.",
)
DOOR_EXPLANATION = "Less shake at the wheels, not more door passes. The slower Room profile raises passes."
DOOR_INTRO_MS = 3000
STILLS = {"01-home": 4.36, "02-door": 8, "03-stair": 8}
GATE_ROWS = ("S0", "T1", "T2", "T3", "T4", "T5", "T5 load", "T6", "T7", "T8")
TIMING_NOTE = "our own program under QEMU, not a measure of QNX"
BANNED = re.compile(
    r"\b(?:simulat(?:ed|ion|ions)|tests?|fakes?|samples?|demos?|mocks?|sandboxes?|sandbox)\b"
    r"|qemu|godot|physio\s*net|chromium|playwright|ubuntu|\bwsl\b"
    r"|permobil|invacare|quickie|sunrise medical|ottobock|whill|quantum rehab"
    r"|pride mobility|linx|logitech|thrustmaster|razer|xbox|playstation",
    re.IGNORECASE,
)


def media(*args, **options):
    return subprocess.check_output([str(arg) for arg in args], timeout=90, **options)


def probe(path):
    return json.loads(media("ffprobe", "-v", "error", "-show_streams", "-of", "json", path))


def srt_time(milliseconds):
    seconds, fraction = divmod(milliseconds, 1000)
    minutes, seconds = divmod(seconds, 60)
    hours, minutes = divmod(minutes, 60)
    return f"{hours:02d}:{minutes:02d}:{seconds:02d},{fraction:03d}"


def captions(durations, door_explanation=DOOR_EXPLANATION):
    start = 0
    cues = []
    for stem, length, line in zip(CLIPS, durations, CAPTIONS, strict=True):
        end = start + round(length * 1000)
        if stem == "02-door":
            split = start + DOOR_INTRO_MS
            cues.extend(((start, split, line), (split, end, door_explanation)))
        else:
            cues.append((start, end, line))
        start = end
    return "\n\n".join(f"{i}\n{srt_time(start)} --> {srt_time(end)}\n{line}"
                       for i, (start, end, line) in enumerate(cues, 1)) + "\n"


def frame(clip, second, destination):
    media("ffmpeg", "-v", "error", "-y", "-ss", second, "-threads", 2, "-i", clip,
          "-frames:v", 1, "-threads", 1, destination)


def frame_hash(path):
    return media("ffmpeg", "-v", "error", "-threads", 1, "-i", path, "-frames:v", 1,
                 "-pix_fmt", "rgb24", "-f", "md5", "-")


def check_media(output):
    clips = {stem: output / f"{stem}.mp4" for stem in CLIPS}
    stills = {stem: output / f"{stem}.png" for stem in STILLS}
    required = (*clips.values(), *stills.values(), output / "captions.srt",
                output / "window-survey.csv", output / "priority-load.txt",
                output / "priority-policy.txt")
    missing = [file.name for file in required if not file.is_file()]
    if missing:
        raise ValueError("Missing " + ", ".join(missing))
    durations = []
    rates = {}
    for stem, clip in clips.items():
        streams = probe(clip)["streams"]
        if len(streams) != 1 or streams[0]["codec_type"] != "video":
            raise ValueError(f"{clip.name}: expected one video stream and silence")
        video = streams[0]
        size = video["width"], video["height"]
        rate = Fraction(video["avg_frame_rate"])
        duration = int(video["duration_ts"]) * Fraction(video["time_base"])
        if (video["codec_name"] != "h264" or size not in ((1280, 720), (1920, 1080))
                or rate not in (25, 30) or rate != Fraction(video["r_frame_rate"])
                or duration * rate != int(video["nb_frames"])):
            raise ValueError(f"{clip.name}: wrong codec, size, frame rate or count")
        minimum, maximum = CLIP_LIMITS.get(stem, (10, 40))
        if not minimum <= duration <= maximum:
            raise ValueError(f"{clip.name}: expected {minimum} to {maximum} seconds")
        durations.append(duration)
        rates[stem] = int(rate)
        print(f"PASS {clip.name}, {float(duration):.2f} s, {size[0]} x {size[1]}, "
              f"{int(rate)} frames/s, {clip.stat().st_size:,} bytes")
    total = sum(durations)
    if total >= 180:
        raise ValueError("Film must be shorter than 180 seconds")
    priority_index = CLIPS.index("05-priority")
    if sum(durations[:priority_index]) != 57 or sum(durations[:priority_index + 1]) != 68:
        raise ValueError("The priority scene must run from 0:57 to 1:08")
    live = sum(length for stem, length in zip(CLIPS, durations, strict=True) if stem in SURVEYED)
    if live * 2 <= total:
        raise ValueError("Live footage must take more than half the film")
    if (output / "captions.srt").read_text(encoding="utf-8").strip() != captions(durations).strip():
        raise ValueError("Caption text or clip boundaries differ")
    print(f"PASS {len(CAPTIONS) + 1} exact captions and {float(total):.2f} s of silent video, "
          f"{float(live):.2f} s live")
    return clips, stills, rates, durations


def gate_report(text):
    rows = re.findall(r"^\| ([ST][^|]+?) \| ([^|]+?) \| PASS \|", text, re.M)
    summary = re.search(r"^Red: 0 of 10\. Total time \d+ s\.$", text, re.M)
    if tuple(row for row, _ in rows) != GATE_ROWS or summary is None:
        raise ValueError("The gate recording must end with ten passing rows")
    return rows, summary[0]


def check_windows(path):
    with path.open(newline="", encoding="utf-8") as stream:
        survey = list(csv.DictReader(stream))
    groups = {}
    windows = set()
    for row in survey:
        scene = row["capture"]
        seconds = float(row["seconds"])
        if not math.isfinite(seconds) or seconds < 0:
            raise ValueError(f"{scene}: invalid survey time")
        if row["intersects_monitor"] not in ("", "0") or row["user_desktop_windows"] != "0":
            raise ValueError(f"{scene} at {seconds:g} s: capture appeared on a monitor")
        if row["handle"]:
            if row["intersects_monitor"] != "0":
                raise ValueError(f"{scene}: visible window lacks a monitor check")
            left, top, right, bottom = (int(row[key]) for key in ("left", "top", "right", "bottom"))
            if left >= right or top >= bottom:
                raise ValueError(f"{scene}: invalid window bounds")
            if right >= -2048 and left <= 2048:
                raise ValueError(f"{scene} at {seconds:g} s: window crossed the reserved x range")
            windows.add(scene)
        elif any(row[key] for key in ("left", "top", "right", "bottom")):
            raise ValueError(f"{scene}: window bounds without a handle")
        groups.setdefault(scene, set()).add(seconds)
    if set(groups) != SURVEYED or windows != {"01-home", "02-door", "03-stair"}:
        raise ValueError("Window survey must show offscreen home windows and a headless clinic")
    for scene, times in groups.items():
        ordered = sorted(times)
        if len(ordered) < 2 or ordered[0] > 0.1:
            raise ValueError(f"{scene}: window survey lacks a start or followup")
        if any(right - left > 0.30 for left, right in zip(ordered, ordered[1:])):
            raise ValueError(f"{scene}: gap in 0.2 second window survey")
    print(f"PASS {len(survey)} window observations clear of all monitors and the reserved x range")


def check_words(output, images):
    lines = []
    hits = []
    for label, path in images:
        words = media("tesseract", path, "stdout", "-l", "eng", "--psm", 11,
                      text=True, stderr=subprocess.DEVNULL,
                      env={**os.environ, "OMP_THREAD_LIMIT": "1"})
        words = " ".join(words.split())
        lines.append(f"{label} | {words}")
        if label.startswith("06-gate.mp4"):
            words = re.sub(re.escape(TIMING_NOTE), "", words, flags=re.I)
        hits.extend(f"{label}: {match[0]}" for match in BANNED.finditer(words))
    result = f"{'FAIL' if hits else 'PASS'} {len(hits)} hits across {len(lines)} images"
    (output / "word-check.txt").write_text(
        "\n".join((result, *hits, "", *lines)) + "\n", encoding="utf-8"
    )
    if hits:
        raise ValueError(result + ". See word-check.txt")
    print(result)


def check(output):
    clips, stills, rates, durations = check_media(output)
    _, summary = gate_report((output / "gate-run.md").read_text(encoding="utf-8"))
    if (output / "live-checks.txt").read_text(encoding="utf-8").splitlines()[4:5] != [summary]:
        raise ValueError("The live checks must show the recorded ten row gate result on line 5")
    print("PASS Ten recorded gate rows and the live checks agree")
    check_windows(output / "window-survey.csv")
    with tempfile.TemporaryDirectory(prefix="chair-film-check-") as temp:
        work = Path(temp)
        for stem, still in stills.items():
            reference = work / "reference.png"
            frame(clips[stem], STILLS[stem], reference)
            if probe(still)["streams"][0]["codec_name"] != "png" or frame_hash(still) != frame_hash(reference):
                raise ValueError(f"{still.name}: differs from the clip at {STILLS[stem]} s")
        print("PASS 3 stills match the clips")
        images = []
        for (stem, clip), duration in zip(clips.items(), durations, strict=True):
            folder = work / stem
            folder.mkdir()
            period = rates[stem] * 2
            media("ffmpeg", "-v", "error", "-threads", 2, "-i", clip, "-vf",
                  rf"select=not(mod(n\,{period}))", "-fps_mode", "vfr",
                  "-threads", 1, folder / "%03d.png")
            times = range(0, math.ceil(duration), 2)
            extracted = sorted(folder.glob("*.png"))
            if len(extracted) != len(times):
                raise ValueError(f"{clip.name}: missing OCR frames")
            images.extend((f"{clip.name} at {time:02d} s", path)
                          for time, path in zip(times, extracted, strict=True))
        images.extend((path.name, path) for path in stills.values())
        check_words(output, images)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=OUTPUT)
    args = parser.parse_args()
    try:
        check(args.output)
    except (OSError, ValueError, KeyError, subprocess.SubprocessError) as error:
        sys.exit(f"FAIL film: {error}")
