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
from time import monotonic
import zipfile


ROOT = Path(__file__).resolve().parents[1]
SURVEY_FIELDS = ("seconds", "handle", "left", "top", "right", "bottom",
                 "intersects_monitor", "user_desktop_windows", "private_startup_windows")
PREFIX = "l6-sol-b-film"


def qvm(*args):
    return subprocess.run(
        ["bash", "-c", 'qvm "$@"', "qvm", *map(str, args)], text=True,
        capture_output=True, timeout=250,
    )


def require_guest(*args):
    result = qvm(*args)
    if result.returncode:
        note = result.stderr.strip() if args[0] != "up" else ""
        raise RuntimeError(f"Capture guest operation {args[0]} exited {result.returncode}. {note}".rstrip())
    return result.stdout


@contextmanager
def guest(name):
    active = qvm("list")
    if active.returncode or re.search(rf"^{re.escape(name)}\s+active\b", active.stdout, re.M):
        raise RuntimeError(f"Could not reserve {name}")
    try:
        require_guest("up", name)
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


def run_course(work, index, stem, course, mode, drive_input):
    name = f"{PREFIX}-{index}"
    src = work / "source"
    programs = [src / f"build/qnx/chair-{part}"
                for part in ("drive", "guard", "filter", "input", "clinic-state")]
    rows = work / f"{stem}.csv"
    with guest(name):
        require_guest("ssh", name, "mkdir -p /tmp/film")
        require_guest("put", name, *programs, src / "src/input/launch.sh",
                      ROOT / "film/guest.sh", drive_input, "/tmp/film/")
        with rows.open("w", encoding="ascii") as trace, running(
                ["stdbuf", "-oL", work / "world", "live", "127.0.0.1", course,
                 "60000", "34106"], stdout=trace, stderr=subprocess.PIPE, text=True) as world:
            if read_ready(world.stderr, "Capture world") != "world ready 34106":
                raise RuntimeError("Capture world could not open its local link")
            status = require_guest("sudo", name, f"cd /tmp/film && sh guest.sh {mode}")
    with rows.open(newline="", encoding="ascii") as source:
        trace = list(csv.DictReader(source))
    if not trace or any(int(row["falls"]) for row in trace):
        raise RuntimeError(f"{stem}: no usable chair path")
    return trace, status


def path_wobble(points):
    """Measure side motion around the local path over eleven world frames."""
    window = [(index, y) for index, (x, y) in enumerate(points) if 1.5 <= x < 2.5]
    return [(index, y - statistics.fmean(item[1] for item in window[i - 5:i + 6]))
            for i, (index, y) in enumerate(window) if 5 <= i < len(window) - 5]


def drives(work):
    axes = recording(work)
    write_input(work / "tremor.txt", axes[:6000], lambda _: 0.65)
    input_path = work / "input.txt"
    write_input(input_path, axes[:3200], lambda index: 0.85 if index > 50 else 0)
    raw, _ = run_course(work, 1, "raw", "doorway", "none", input_path)
    filtered, _ = run_course(work, 2, "filtered", "doorway", "lowpass", input_path)
    for trace in (raw, filtered):
        if min(float(row["x"]) for row in trace) >= 1.1 or max(float(row["x"]) for row in trace) <= 3.4:
            raise RuntimeError("A doorway path did not show an approach and full crossing")
    print("PASS Same recorded input. Both chairs cross the doorway.", flush=True)

    write_input(input_path, [0] * 3400, lambda index: 1 if index > 50 else 0)
    stair, status = run_course(work, 3, "stair", "stair", "adaptive", input_path)
    snapshots = [json.loads(line) for line in status.splitlines() if line.startswith("{")]
    stops = [item for item in snapshots if item["veto_level"] == 2 and item["veto_reason"] == 3
             and item["braked"] == 1 and 50 < item["seq"] <= 3400]
    if not stops or max(float(row["applied"]) for row in stair) <= 0.1:
        raise RuntimeError("No edge stop was recorded while forward input was held")
    stop_tick = stops[0]["sensor_tick"]
    last = next((row for row in stair if int(row["tick"]) >= stop_tick), None)
    if (last is None or float(last["applied"]) or
            not 0 < float(last["edge_x"]) - float(last["x"]) - 0.30 < 0.70):
        raise RuntimeError("The stopped chair is outside the expected edge clearance")
    print("PASS Chair moves and stops at the edge with forward input held.", flush=True)
    (work / "drive-state.json").write_text(json.dumps(stops[0]), encoding="ascii")
    # Preserve the measured stop. The live link does not carry guard state, so
    # leave the earlier rows marked live and label the confirmed stop only.
    moving = next(i for i, row in enumerate(stair) if float(row["applied"]) > 0)
    final = stair.index(last)
    selected = stair[moving:final + 1]
    last["veto"] = "2"
    with (work / "stair-shot.csv").open("w", newline="", encoding="ascii") as stream:
        writer = csv.DictWriter(stream, fieldnames=stair[0])
        writer.writeheader()
        writer.writerows(selected)


def clinic(work):
    from playwright.sync_api import sync_playwright

    css = """
    main { max-width: none; padding: 24px 36px; }
    h1 { font-size: 48px; }
    header p { margin: 4px 0 18px; }
    .panels { grid-template-columns: 1fr 1fr; align-items: start; }
    section { padding: 16px 20px; }
    th,td { padding: .31rem .48rem; }
    section h3 { margin: .8rem 0 .55rem; }
    section p { margin: .65rem 0; }
    section form { margin-top: .65rem; }
    .plot { height: 4rem; }
    .panels > section + section:not(.proposal) tbody tr:nth-child(n+13) { display: none; }
    button:hover { outline: 2px solid #fff; outline-offset: 3px; }
    .report { display: none; }
    """
    words = """() => {
      for (const node of document.querySelectorAll('p, td')) {
        if (node.children.length === 0) {
          node.textContent = node.textContent.replace('6000 samples', '6,000 readings')
            .replace('Sample rate', 'Reading rate').replace('Simulated time', 'World time');
        }
      }
    }"""
    src = work / "source"
    approved = work / "approved.json"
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
                page = browser.new_page(viewport={"width": 1280, "height": 720}, bypass_csp=True)
                page.goto(address, wait_until="load")
                page.add_style_tag(content=css)
                page.evaluate(words)
                page.locator("select[name=profile]").select_option("travel")
                fit = page.get_by_role("button", name="Fit and review")
                fit.hover()
                page.screenshot(path=work / "clinic-1.png")
                fit.click()
                page.get_by_text("Fit ready for review.", exact=True).wait_for()
                page.add_style_tag(content=css)
                page.evaluate(words)
                page.evaluate("""() => {
                  const left = document.querySelector('.panels section');
                  const right = left.nextElementSibling;
                  const title = [...left.querySelectorAll('h3')].find(n => n.textContent === 'Review proposal');
                  right.replaceChildren(...[title, title.nextElementSibling, title.nextElementSibling.nextElementSibling]);
                  right.classList.add('proposal');
                  title.style.marginTop = '0';
                }""")
                approve = page.get_by_role("button", name="Approve these settings")
                approve.hover()
                page.screenshot(path=work / "clinic-2.png")
                approve.click()
                page.get_by_text("Settings approved for the Travel profile.", exact=True).wait_for()
                page.add_style_tag(content=css)
                page.evaluate(words)
                page.screenshot(path=work / "clinic-3.png")
                if json.loads(approved.read_text(encoding="utf-8"))["max_speed_mps"] != 0.8:
                    raise RuntimeError("Approval did not save the Travel speed")
            finally:
                browser.close()
    print("PASS Clinic fits the recording and saves the approved Travel profile.", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("drive", "clinic"))
    parser.add_argument("work", type=Path)
    args = parser.parse_args()
    if args.mode == "drive":
        drives(args.work)
    else:
        clinic(args.work)


if __name__ == "__main__":
    signal.signal(signal.SIGTERM, signal.default_int_handler)
    try:
        main()
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        sys.exit(f"FAIL capture: {error}")
