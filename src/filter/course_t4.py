"""Fetch and replay the bench's held out tremor recordings."""

from math import inf, isfinite
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import zipfile

from bench.report import FILTERS, MANIFEST_SHA, catalogue, checked_read


SEEDS = 64
RECORDINGS = 43
URL = "https://physionet.org/content/tremordb/get-zip/1.0.0/"
COURSES = (("doorway", 1000), ("doorway-narrow", 815))


def replay(archive):
    manifest = checked_read(archive, "SHA256SUMS.txt", MANIFEST_SHA)
    sums = {path: digest for digest, path in
            (line.split() for line in manifest.decode("ascii").splitlines())}
    records = {path: count for path, (cohort, count) in catalogue(archive, sums).items()
               if cohort == "Held out"}
    if len(records) != RECORDINGS:
        raise ValueError(f"expected {RECORDINGS} held out recordings")

    totals = {course: [[0, 0, inf, 0.0] for _ in FILTERS] for course, _ in COURSES}
    for path, count in sorted(records.items()):
        recording = checked_read(archive, path, sums[path])
        for course, _ in COURSES:
            result = subprocess.run(
                ["build/host/chair-loop-t4", "--course", str(count), str(SEEDS), course],
                input=recording, capture_output=True,
            )
            if result.returncode:
                raise ValueError(f"{path} {course}: {result.stderr.decode().strip()}")
            rows = [line.split() for line in result.stdout.splitlines()]
            if len(rows) != len(FILTERS):
                raise ValueError(f"{path} {course}: expected a result for each filter")
            for expected, row in enumerate(rows):
                kind, contacts, cleared = map(int, row[:3])
                clearance, wobble = map(float, row[3:])
                if (kind != expected or contacts < 0 or not 0 <= cleared <= SEEDS or
                        not all(isfinite(x) and x >= 0 for x in (clearance, wobble))):
                    raise ValueError(f"{path} {course}: invalid doorway results")
                total = totals[course][kind]
                total[0] += contacts
                total[1] += cleared
                total[2] = min(total[2], clearance)
                total[3] += wobble
    return totals


def main():
    try:
        with TemporaryDirectory(prefix="chair-t4-") as scratch:
            path = Path(scratch) / "tremordb.zip"
            subprocess.run(["curl", "--fail", "--silent", "--show-error", "--location",
                            "--retry", "2", "--max-time", "60", URL, "--output", path],
                           check=True)
            with zipfile.ZipFile(path) as archive:
                totals = replay(archive)
    except (KeyError, OSError, ValueError, subprocess.CalledProcessError, zipfile.BadZipFile) as error:
        print(f"T4 ERROR doorway replay: {error}", file=sys.stderr)
        return 2

    print("Beuter, Titcombe and Glass (2001). Effect of Deep Brain Stimulation on Parkinsonian Tremor.")
    print("PhysioNet version 1.0.0. https://doi.org/10.13026/C2D097")
    print("Open Data Commons Attribution License 1.0.")
    print("https://physionet.org/content/tremordb/view-license/1.0.0/")
    print("Held out subjects 1, 5, 7, 9, 11, 13 and 15. All 43 recordings.")
    print(f"Seeds 0 to {SEEDS - 1} sample the doorway start offsets within 4 cm of centre.")
    print("Each recording is centred, scaled to 30% peak steering and interpolated to 200 Hz.")
    print("Forward input is 0.65 from 2 to 9 seconds.")
    print("A doorway pass means the whole chair clears the divider.")
    print("Minimum clearance measures the gap to the divider during attempted motion. Contact is 0 mm.")
    print("Mean wobble averages the full side to side span of each path from the start of forward input")
    print("until the chair clears the doorway or forward input ends. It includes drift and blocked runs.")
    print("The 815 mm course sets the wall hit verdict. The 1000 mm course is the original baseline.")
    print("Source for 815 mm clear width: ADA Accessibility Standards, section 404.2.3.")
    print("https://www.access-board.gov/ada/chapter/ch04/")
    print()
    print("| Width (mm) | Filter | Wall hits | Doorway passes | Runs | Min clearance (mm) | Mean wobble (mm) |")
    print("| ---: | --- | ---: | ---: | ---: | ---: | ---: |")
    for course, width in COURSES:
        for name, (contacts, cleared, clearance, wobble) in zip(FILTERS, totals[course]):
            print(f"| {width} | {name} | {contacts} | {cleared} | {RECORDINGS * SEEDS} | "
                  f"{clearance:.3f} | {wobble / RECORDINGS:.3f} |")
    raw, fixed, adaptive = (row[0] for row in totals["doorway-narrow"])
    if min(fixed, adaptive) < raw:
        print("T4 PASS doorway rule. At least one filter had fewer wall hits than none.")
        return 0
    print("T4 FAIL doorway rule. No filter had fewer wall hits than none.")
    return 1


if __name__ == "__main__":
    sys.exit(main())
