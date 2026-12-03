#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Record controller paths and click through the local clinic."""

import argparse
from contextlib import contextmanager
import csv
import json
import math
import os
from pathlib import Path
import re
import select
import signal
import statistics
import subprocess
import sys
from threading import Event, Thread
from time import monotonic, sleep
import zipfile

from check import STILLS


ROOT = Path(__file__).resolve().parents[1]
SURVEY_FIELDS = ("seconds", "handle", "left", "top", "right", "bottom",
                 "intersects_monitor", "user_desktop_windows", "private_startup_windows")
PREFIX = "steady-chair-g2-film"
DOOR_SECONDS = 12
STAIR_SECONDS = 12
KERB_SECONDS = 11
CLINIC_FPS = 5


def qvm(*args):
    return subprocess.run(
        ["bash", "-c", 'qvm "$@"', "qvm", *map(str, args)], text=True,
        capture_output=True, timeout=250,
    )


def require_guest(*args):
    result = qvm(*args)
    if result.returncode:
        # Print qvm's own last line (the pool cap, the memory guard or a boot timeout), for every operation.
        lines = (result.stderr or result.stdout or "").strip().splitlines()
        note = lines[-1] if lines else ""
        raise RuntimeError(f"Capture guest operation {args[0]} exited {result.returncode}. {note}".rstrip())
    return result.stdout


@contextmanager
def guest(name):
    active = qvm("list")
    if active.returncode or re.search(rf"^{re.escape(name)}\s+active\b", active.stdout, re.M):
        raise RuntimeError(f"Could not reserve {name}")
    try:
        deadline = monotonic() + 600
        while True:
            # The PC pool is shared: wait up to 10 minutes for a free machine.
            result = qvm("up", name)
            if not result.returncode:
                break
            if "limit reached" not in (result.stderr + result.stdout) or monotonic() > deadline:
                require_guest("up", name)
            sleep(10)
        yield
    finally:
        require_guest("down", name)


@contextmanager
def running(args, **options):
    with subprocess.Popen(args, **options) as process:
        try:
            yield process
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()


def read_ready(stream, label):
    if not select.select([stream], [], [], 10)[0]:
        raise RuntimeError(f"{label} did not open")
    return stream.readline().strip()


@contextmanager
def headless_survey(path):
    # This display has no connection to the Windows desktop.
    with running(["Xvfb", "-displayfd", "1", "-screen", "0", "1280x720x24",
                  "-nolisten", "tcp", "-nolisten", "unix"],
                 stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True) as server:
        display_number = read_ready(server.stdout, "Private display")
        if not display_number.isdecimal():
            raise RuntimeError("Private display returned no number")
        display = ":" + display_number
        env = dict(os.environ, DISPLAY=display)
        env.pop("WAYLAND_DISPLAY", None)
        end = Event()
        recorded = Event()
        errors = []

        def observe():
            try:
                with path.open("w", newline="", encoding="utf-8") as stream:
                    writer = csv.writer(stream)
                    writer.writerow(SURVEY_FIELDS)
                    started = monotonic()
                    target = started
                    while True:
                        elapsed = monotonic() - started
                        listing = subprocess.check_output(
                            ["xwininfo", "-root", "-children"], env=env, text=True, timeout=2,
                        )
                        if not re.search(r"^\s*0 children\.$", listing, re.M):
                            raise RuntimeError("A headless capture opened a window")
                        writer.writerow([f"{elapsed:.3f}", "", "", "", "", "", 0, 0, 0])
                        stream.flush()
                        if elapsed >= 0.19:
                            recorded.set()
                        target += 0.2
                        if end.wait(max(0, target - monotonic())):
                            return
            except (OSError, RuntimeError, subprocess.SubprocessError) as error:
                errors.append(error)
                recorded.set()

        survey = Thread(target=observe)
        survey.start()
        try:
            yield env
        finally:
            recorded.wait(timeout=2)
            end.set()
            survey.join()
            if errors:
                raise errors[0]


def recording(work):
    sys.path.insert(0, str(work / "source"))
    from bench import report

    path = "rofh/v4rof.rit"
    with zipfile.ZipFile(work / "tremordb.zip") as source:
        manifest = report.checked_read(source, "SHA256SUMS.txt", report.MANIFEST_SHA)
        sums = dict((name, digest) for digest, name in
                    (line.split() for line in manifest.decode("ascii").splitlines()))
        _, count = report.catalogue(source, sums)[path]
        values = [float(value) for value in report.checked_read(source, path, sums[path]).split()]
    if len(values) != count or not all(map(math.isfinite, values)) or count < 3000:
        raise ValueError("Expected a report recording of at least 30 seconds")
    mean = statistics.fmean(values)
    centered = [value - mean for value in values]
    scale = 0.30 / max(map(abs, centered))
    axes = []
    for left, right in zip(centered, centered[1:]):
        axes.extend((left * scale, (left + right) * scale / 2))
    axes.extend([centered[-1] * scale] * 2)
    return axes


def write_input(path, axes, forward):
    path.write_text("".join(
        f"{index} {steer:.9f} {forward(index)}\n"
        for index, steer in enumerate(axes, 1)
    ), encoding="ascii")


def wait_for_world(process, log):
    deadline = monotonic() + 15
    while monotonic() < deadline:
        if "world ready 14106" in log.read_text(encoding="utf-8", errors="replace"):
            return
        if process.poll() is not None:
            break
        sleep(0.1)
    receipt = log.read_text(encoding="utf-8", errors="replace").strip()
    raise RuntimeError(f"Home recorder did not open port 14106. {receipt}".strip())


def windows_path(path):
    return subprocess.check_output(["wslpath", "-w", path], text=True).strip()


def live_home(bridge, stem, course, mode, seconds, name):
    home = bridge / "sim/home3d"
    take = home / "build" / stem
    transcript = bridge / f"{stem}.log"
    args = [os.getenv("CHAIR_FILM_WINDOWS_PYTHON", "python.exe"), "-B",
            windows_path(home / "capture.py"), windows_path(take),
            "--live", course, "--ticks", str(seconds * 200)]
    with transcript.open("wb") as log, running(
            args, cwd=bridge, stdout=log, stderr=subprocess.STDOUT) as recorder:
        try:
            wait_for_world(recorder, transcript)
            status = require_guest("sudo", name, f"cd /tmp/film && sh guest.sh {mode}")
        finally:
            result = recorder.wait(timeout=205)
        if result:
            raise RuntimeError(f"Home recorder for {stem} exited {result}: "
                               + transcript.read_text(encoding="utf-8", errors="replace").strip())
    steps = take / "steps.csv"
    if steps.read_bytes() != (take / "frames.csv").read_bytes():
        raise RuntimeError(f"{stem}: the home did not record the live steps unchanged")
    return steps, status


def run_course(work, index, stem, course, mode, drive_input, bridge=None, seconds=None):
    name = f"{PREFIX}-{index}"
    src = work / "source"
    programs = [src / f"build/qnx/chair-{part}"
                for part in ("drive", "guard", "filter", "input", "clinic-state")]
    rows = work / f"{stem}.csv"
    with guest(name):
        require_guest("ssh", name, "mkdir -p /tmp/film")
        require_guest("put", name, *programs, src / "src/input/launch.sh",
                      ROOT / "film/guest.sh", drive_input, "/tmp/film/")
        if bridge is not None:
            rows, status = live_home(bridge, stem, course, mode, seconds, name)
        else:
            with rows.open("w", encoding="ascii") as trace, running(
                ["stdbuf", "-oL", work / "world", "live", "127.0.0.1", course,
                 "60000", "14106"], stdout=trace, stderr=subprocess.PIPE, text=True) as world:
                if read_ready(world.stderr, "Capture world") != "world ready 14106":
                    raise RuntimeError("Capture world could not open its local link")
                status = require_guest("sudo", name, f"cd /tmp/film && sh guest.sh {mode}")
    with rows.open(newline="", encoding="ascii") as source:
        trace = list(csv.DictReader(source))
    if not trace or any(int(row["falls"]) for row in trace):
        raise RuntimeError(f"{stem}: no usable chair path")
    if seconds is not None and len(trace) != seconds * 25:
        raise RuntimeError(f"{stem}: live capture did not provide a full take")
    return trace, status


def path_wobble(points):
    """Measure side motion around the local path over eleven world frames."""
    window = [(index, y) for index, (x, y) in enumerate(points) if 1.5 <= x < 2.5]
    return [(index, y - statistics.fmean(item[1] for item in window[i - 5:i + 6]))
            for i, (index, y) in enumerate(window) if 5 <= i < len(window) - 5]


def drives(work, bridge):
    axes = recording(work)
    write_input(work / "tremor.txt", axes[:6000], lambda _: 0.65)
    input_path = work / "input.txt"
    write_input(input_path, axes[:3200], lambda index: 0.85 if 50 < index <= 1100 else 0)
    raw, _ = run_course(work, 1, "02-raw", "doorway", "none", input_path, bridge, DOOR_SECONDS)
    (work / "raw.csv").write_bytes((bridge / "sim/home3d/build/02-raw/steps.csv").read_bytes())
    filtered, _ = run_course(work, 2, "01-home", "doorway", "lowpass", input_path,
                             bridge, DOOR_SECONDS)
    for trace in (raw, filtered):
        if min(float(row["x"]) for row in trace) >= 1.1 or max(float(row["x"]) for row in trace) <= 3.4:
            raise RuntimeError("A doorway path did not show an approach and full crossing")
    if any(int(row["hits"]) for row in filtered) or float(filtered[-1]["applied"]) != 0:
        raise RuntimeError("The live doorway take did not finish parked in the room")
    if float(filtered[8 * 25]["x"]) <= 3.4:
        raise RuntimeError("The live doorway still is before the chair clears the door")
    (work / "filtered.csv").write_bytes((bridge / "sim/home3d/build/01-home/steps.csv").read_bytes())
    print("PASS Same recorded input. Both chairs cross the doorway. The home recorded both live runs.",
          flush=True)

    stair_input_ticks = 3000
    write_input(input_path, [0] * stair_input_ticks, lambda index: 1 if index > 50 else 0)
    stair, status = run_course(work, 3, "03-stair", "stair", "adaptive", input_path,
                               bridge, STAIR_SECONDS)
    snapshots = [json.loads(line) for line in status.splitlines() if line.startswith("{")]
    stops = [item for item in snapshots if item["veto_level"] == 2 and item["veto_reason"] == 3
             and item["braked"] == 1 and 50 < item["seq"] <= stair_input_ticks]
    if not stops or max(float(row["applied"]) for row in stair) <= 0.1:
        raise RuntimeError("No edge stop was recorded while forward input was held")
    stop_tick = stops[0]["sensor_tick"]
    still_index = STILLS["03-stair"] * 25
    last = stair[still_index]
    stopped = stair[still_index:]
    if (int(last["tick"]) < stop_tick or any(float(row["applied"]) for row in stopped) or
            not 0 < float(last["edge_x"]) - float(last["x"]) - 0.30 < 0.70):
        raise RuntimeError("The stopped chair is outside the expected edge clearance")
    print("PASS Chair moves and stops at the edge with forward input held.", flush=True)
    (work / "drive-state.json").write_text(json.dumps(stops[0]), encoding="ascii")

    kerb, status = run_course(work, 4, "05-kerb", "kerb", "adaptive", input_path, bridge, KERB_SECONDS)
    snapshots = [json.loads(line) for line in status.splitlines() if line.startswith("{")]
    if (not any(item["veto_level"] == 2 and item["braked"] == 1 for item in snapshots)
            or max(float(row["applied"]) for row in kerb) <= 0.1 or float(kerb[-1]["applied"]) != 0):
        raise RuntimeError("No kerb stop was recorded while forward input was held")
    print("PASS Chair moves and stops at the kerb with forward input held.", flush=True)


def take_clinic(page, folder, seconds):
    start = monotonic()
    first = len(list(folder.glob("*.png")))
    for index in range(seconds * CLINIC_FPS):
        sleep(max(0, start + index / CLINIC_FPS - monotonic()))
        page.screenshot(path=folder / f"{first + index:04d}.png")


def clinic(work):
    from playwright.sync_api import sync_playwright

    src = work / "source"
    approved = work / "approved.json"
    frames = work / "clinic"
    frames.mkdir()
    with running([sys.executable, "-B", src / "src/clinic/clinic.py", "--trace", work / "tremor.txt",
                  "--approved", approved, "--state", work / "drive-state.json", "--port", "0"],
                 cwd=src, stdout=subprocess.PIPE, text=True) as server:
        address = read_ready(server.stdout, "Clinic server")
        if not re.fullmatch(r"http://127\.0\.0\.1:\d+/", address):
            raise RuntimeError("Clinic did not print a local address")
        with headless_survey(work / "clinic-windows.csv") as env, sync_playwright() as tools:
            browser = tools.chromium.launch(
                headless=True, executable_path=os.getenv("CHAIR_FILM_BROWSER"),
                args=["--mute-audio"], env=env,
            )
            try:
                page = browser.new_page(viewport={"width": 1280, "height": 800})
                page.goto(address, wait_until="load")
                profile = page.locator("select[name=profile]")
                take_clinic(page, frames, 4)
                profile.select_option("travel")
                fit = page.get_by_role("button", name="Fit and review")
                take_clinic(page, frames, 3)
                fit.click()
                page.get_by_text("Fit ready for review.", exact=True).wait_for()
                take_clinic(page, frames, 3)
                review = page.get_by_role("heading", name="Review proposal")
                review.evaluate("""heading => {
                  heading.scrollIntoView({block: "start"});
                  window.scrollBy(0, -24);
                }""")
                approve = page.get_by_role("button", name="Approve these settings")
                take_clinic(page, frames, 6)
                approve.scroll_into_view_if_needed()
                take_clinic(page, frames, 3)
                approve.click()
                page.get_by_text("Settings approved for the Travel profile.", exact=True).wait_for()
                take_clinic(page, frames, 5)
                if json.loads(approved.read_text(encoding="utf-8"))["max_speed_mps"] != 0.8:
                    raise RuntimeError("Approval did not save the Travel speed")
            finally:
                browser.close()
    print("PASS Clinic fits the recording and saves the approved Travel profile.", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("drive", "clinic"))
    parser.add_argument("work", type=Path)
    parser.add_argument("--bridge", type=Path)
    args = parser.parse_args()
    if args.mode == "drive":
        if args.bridge is None:
            parser.error("--bridge is required for the home recorder")
        drives(args.work, args.bridge)
    else:
        clinic(args.work)


if __name__ == "__main__":
    signal.signal(signal.SIGTERM, signal.default_int_handler)
    try:
        main()
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        sys.exit(f"FAIL capture: {error}")
