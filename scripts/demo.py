#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Write the saved replay or drive the chair on QNX and open the clinic."""

import argparse
from html import escape
import json
import math
from pathlib import Path
import re
import statistics
import subprocess
import sys
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
REPLAYS = (
    ("01-home", "Home", "The chair crosses the doorway."),
    ("02-door", "Doorway", "The same steering input with and without the filter."),
    ("03-stair", "Stair stop", "The guard stops the chair while forward input is held."),
    ("04-clinic", "Clinic page", "The recorded clinic page shows the fit, drive report and approval."),
    ("05-priority", "Guard priority", "The recorded wheel and brake readings show who stops the chair under load."),
    ("06-gate", "Whole gate", "The saved result of the controller checks."),
)


def write_replay():
    folder = ROOT / "evidence" / "demo"
    film = folder.parent / "film"
    required = [film / f"{stem}.mp4" for stem, _, _ in REPLAYS]
    required += [film / "clinic-page.jpg", folder.parent / "gate-20261203-082800.md"]
    missing = [path.name for path in required if not path.is_file()]
    if missing:
        raise ValueError("Missing replay evidence: " + ", ".join(missing))

    sections = []
    for stem, title, description in REPLAYS:
        clip = f"../film/{stem}.mp4"
        poster = ' poster="../film/clinic-page.jpg"' if stem == "04-clinic" else ""
        sections.append(f"""<section aria-labelledby="{stem}">
<h2 id="{stem}">{escape(title)}</h2>
<p>{escape(description)}</p>
<video controls playsinline preload="auto" aria-labelledby="{stem}" src="{clip}"{poster}>
  <a href="{clip}">Open the clip</a>
</video>
</section>""")
    content = "\n".join(sections)
    page = f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Steady Chair replay</title>
<style>
  :root {{ color-scheme: dark; font: 16px/1.5 system-ui, sans-serif; background: #101f29; color: #f2f6f4; }}
  body {{ max-width: 72rem; margin: auto; padding: 1rem clamp(1rem, 4vw, 2.5rem) 2rem; }}
  main {{ display: grid; grid-template-columns: repeat(auto-fit, minmax(min(100%, 30rem), 1fr)); gap: 1rem; }}
  section {{ padding: 1rem; border: 1px solid #40616c; border-radius: .6rem; background: #1a303b; }}
  h1, h2, p {{ margin: 0 0 .6rem; }}
  video {{ display: block; width: 100%; aspect-ratio: 16 / 9; background: #101f29; }}
  a {{ color: #80e2cb; }}
</style>
</head>
<body>
<header>
<h1>Steady Chair replay</h1>
<p>Research prototype, not a medical device.</p>
<p><a href="../film/steady-chair-film.mp4">Watch the full film with captions</a> ·
<a href="../gate-20261203-082800.md">Read the saved gate record</a></p>
</header>
<main>
{content}
</main>
</body>
</html>
"""
    folder.mkdir(exist_ok=True)
    index = folder / "index.html"
    index.write_text(page, encoding="utf-8", newline="\n")
    print(index)


def summary(trace):
    xs = [float(row["x"]) for row in trace]
    return max(xs), sum(int(row["hits"]) for row in trace[-1:]), float(trace[-1]["applied"])


def drive(args):
    sys.path.insert(0, str(ROOT / "film"))
    import capture

    work = args.work
    capture.PREFIX = "steady-chair-g2-demo"
    axes = capture.recording(work)
    capture.write_input(work / "tremor.txt", axes[:6000], lambda _: 0.65)
    (work / "door").mkdir()
    door_input = work / "door" / "input.txt"  # the guest script replays input.txt
    capture.write_input(door_input, axes[:3200], lambda index: 0.85 if 50 < index <= 1100 else 0)

    print("1. Doorway: the same recorded hand tremor, no filter, then fixed low pass.", flush=True)
    for index, mode in ((1, "none"), (2, "lowpass")):
        trace, _ = capture.run_course(work, index, f"door-{mode}", "doorway", mode, door_input)
        # Turn command at the wheels minus its local mean over eleven frames, as in film clip 02.
        turn = [math.degrees(float(r["applied_turn"])) for r in trace]
        shake = statistics.fmean(abs(turn[i] - statistics.fmean(turn[i - 5:i + 6]))
                                 for i in range(5, len(turn) - 5))
        far, hits, _ = summary(trace)
        print(f"   {mode:8} crossed to x {far:.2f} m, wall contacts {hits}, "
              f"turn shake {shake:.1f} degrees per second", flush=True)

    print("2. Stairs: forward held the whole time, adaptive filter on.", flush=True)
    (work / "stair").mkdir()
    stair_input = work / "stair" / "input.txt"
    capture.write_input(stair_input, [0] * 3000, lambda index: 1 if index > 50 else 0)
    trace, status = capture.run_course(work, 3, "stair", "stair", "adaptive", stair_input)
    snapshots = [json.loads(line) for line in status.splitlines() if line.startswith("{")]
    stops = [s for s in snapshots if s["veto_level"] == 2 and s["braked"] == 1]
    last = trace[-1]
    gap = float(last["edge_x"]) - float(last["x"]) - 0.30
    print(f"   guard stop recorded: {'yes' if stops else 'NO'}; chair front {gap:.2f} m from the edge; "
          f"falls {last['falls']}", flush=True)
    if not stops or int(last["falls"]):
        sys.exit("FAIL demo: the chair did not stop at the edge")
    (work / "drive-state.json").write_text(json.dumps(stops[0]), encoding="ascii")
    if args.no_clinic:
        return
    print("3. Clinic: fit the tremor recording, review and approve a profile.", flush=True)
    src = work / "source"
    with subprocess.Popen([sys.executable, "-B", src / "src/clinic/clinic.py", "--trace", work / "tremor.txt",
                           "--approved", work / "approved.json", "--state", work / "drive-state.json",
                           "--port", "0"], cwd=src, stdout=subprocess.PIPE, text=True) as server:
        address = server.stdout.readline().strip()
        if not re.fullmatch(r"http://127\.0\.0\.1:\d+/", address):
            server.terminate()
            sys.exit("FAIL demo: the clinic did not start")
        print(f"   Open the clinic: {address}  (Ctrl+C to stop)", flush=True)
        with urllib.request.urlopen(address, timeout=5) as response:
            page = response.read()
            print(f"   The clinic page answered HTTP {response.status} with {len(page):,} bytes.", flush=True)
        try:
            server.wait(timeout=args.clinic_seconds or None)
        except subprocess.TimeoutExpired:
            print(f"   Stopped the clinic after {args.clinic_seconds} s.", flush=True)
            server.terminate()
        except KeyboardInterrupt:
            server.terminate()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path, nargs="?")
    parser.add_argument("--replay", action="store_true")
    parser.add_argument("--no-clinic", action="store_true")
    parser.add_argument("--clinic-seconds", type=int, default=0,
                        help="stop the clinic after this many seconds (0: run until Ctrl+C)")
    args = parser.parse_args()
    if args.replay:
        write_replay()
    elif args.work is not None:
        drive(args)
    else:
        parser.error("a live work directory or --replay is required")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        sys.exit(f"FAIL demo: {error}")
