"""Door profile replay on the bench's 43 held out tremor recordings (host only).

Usage: python3 -m src.filter.door_t4 [--scale N] [tremordb zip]
--scale multiplies the recorded tremor (default 1, which is 30 % peak steering).
Without a zip path it downloads the PhysioNet archive, as T4 does.
"""

from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import zipfile

from bench.report import FILTERS, MANIFEST_SHA, catalogue, checked_read

SEEDS = 64
RECORDINGS = 43
URL = "https://physionet.org/content/tremordb/get-zip/1.0.0/"
PROFILES = ("Travel", "Room (door profile)")
GAINS = (3, 4, 5, 6, 7, 8, 10, 12, 15)
SCALE = "1"


def replay(archive):
    manifest = checked_read(archive, "SHA256SUMS.txt", MANIFEST_SHA)
    sums = {path: digest for digest, path in
            (line.split() for line in manifest.decode("ascii").splitlines())}
    records = {path: count for path, (cohort, count) in catalogue(archive, sums).items()
               if cohort == "Held out"}
    if len(records) != RECORDINGS:
        raise ValueError(f"expected {RECORDINGS} held out recordings")
    totals = {}
    for path, count in sorted(records.items()):
        data = checked_read(archive, path, sums[path])
        for gain in GAINS:
            result = subprocess.run(["build/host/chair-door-t4", str(count), str(SEEDS), str(gain), SCALE],
                                    input=data, capture_output=True)
            if result.returncode:
                raise ValueError(f"{path}: {result.stderr.decode().strip()}")
            for line in result.stdout.decode().splitlines():
                room, kind, passes, hits, seconds = line.split()
                key = (gain, int(room), int(kind))
                old = totals.get(key, (0, 0, 0.0))
                totals[key] = (old[0] + int(passes), old[1] + int(hits), old[2] + float(seconds))
    return totals


def main():
    global SCALE
    if len(sys.argv) > 2 and sys.argv[1] == "--scale":
        SCALE = str(float(sys.argv[2]))
        del sys.argv[1:3]
    try:
        if len(sys.argv) > 1:
            with zipfile.ZipFile(sys.argv[1]) as archive:
                totals = replay(archive)
        else:
            with TemporaryDirectory(prefix="chair-door-") as scratch:
                path = Path(scratch) / "tremordb.zip"
                subprocess.run(["curl", "--fail", "--silent", "--show-error", "--location",
                                "--retry", "2", "--max-time", "120", URL, "--output", path],
                               check=True)
                with zipfile.ZipFile(path) as archive:
                    totals = replay(archive)
    except (KeyError, OSError, ValueError, subprocess.CalledProcessError, zipfile.BadZipFile) as error:
        print(f"DOOR ERROR: {error}", file=sys.stderr)
        return 2

    runs = RECORDINGS * SEEDS
    print("Source data: https://physionet.org/content/tremordb/1.0.0/")
    print("Held out subjects 1, 5, 7, 9, 11, 13 and 15. All 43 recordings, seeds 0 to 63.")
    print("Doorway 815 mm clear width (ADA 404.2.3), chair 800 mm wide, start within 4 cm of centre.")
    print("A simple driver sees the chair 0.3 s late, steers toward the centre of the opening")
    print("and pushes forward (0.65) until the chair is through or 30 s pass. Its steering gain")
    print("stands for how hard a person corrects; nine gains from 3 to 15 are run, the same for every row.")
    if SCALE == "1":
        print("The recorded tremor, scaled to 30 % peak steering, is added to the driver's steering.")
    else:
        print(f"The recorded tremor, scaled to 30 % peak steering and then multiplied by {SCALE}, "
              "is added to the driver's steering.")
    print("Travel: 0.8 m/s, 1.0 rad/s. Room (door profile): 0.4 m/s, 0.6 rad/s, the clinic's Room limits.")
    print()
    print("Passes per 100 runs, averaged over the nine driver gains:")
    print()
    print("| Profile | Filter | Passes per 100 | Wall hits per run | Mean time to pass (s) |")
    print("| --- | --- | ---: | ---: | ---: |")
    summary = {}
    for room, profile in enumerate(PROFILES):
        for kind, name in enumerate(FILTERS):
            rows = [totals[(gain, room, kind)] for gain in GAINS]
            passes = sum(r[0] for r in rows)
            hits = sum(r[1] for r in rows)
            seconds = sum(r[2] for r in rows)
            summary[(room, kind)] = 100 * passes / (runs * len(GAINS))
            mean = f"{seconds / passes:.2f}" if passes else "none"
            print(f"| {profile} | {name} | {summary[(room, kind)]:.1f} | "
                  f"{hits / (runs * len(GAINS)):.2f} | {mean} |")
    print()
    print("Passes per 100 runs by driver gain:")
    print()
    print("| Profile | Filter | " + " | ".join(f"Gain {g}" for g in GAINS) + " |")
    print("| --- | --- | " + " | ".join("---:" for _ in GAINS) + " |")
    for room, profile in enumerate(PROFILES):
        for kind, name in enumerate(FILTERS):
            cells = " | ".join(f"{100 * totals[(g, room, kind)][0] / runs:.1f}" for g in GAINS)
            print(f"| {profile} | {name} | {cells} |")
    print()
    print(f"DOOR RESULT: the door profile changed passes per 100 from {summary[(0, 2)]:.1f} to "
          f"{summary[(1, 2)]:.1f} with the shipped adaptive filter, and from {summary[(0, 0)]:.1f} to "
          f"{summary[(1, 0)]:.1f} with no filter.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
