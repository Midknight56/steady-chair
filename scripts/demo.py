#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Drive the chair on QNX through the doorway and up to the stairs, then open the clinic."""

import argparse
import json
import math
from pathlib import Path
import re
import statistics
import subprocess
import sys
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "film"))
import capture  # noqa: E402  (shared, tested drive steps from the film)


def summary(trace):
    xs = [float(row["x"]) for row in trace]
    return max(xs), sum(int(row["hits"]) for row in trace[-1:]), float(trace[-1]["applied"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path)
    parser.add_argument("--no-clinic", action="store_true")
    parser.add_argument("--clinic-seconds", type=int, default=0,
                        help="stop the clinic after this many seconds (0: run until Ctrl+C)")
    args = parser.parse_args()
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


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        sys.exit(f"FAIL demo: {error}")
