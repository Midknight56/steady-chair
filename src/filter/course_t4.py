"""Fetch and replay the bench's held out tremor recordings."""

from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import zipfile

from bench.report import FILTERS, MANIFEST_SHA, catalogue, checked_read


SEEDS = 64
RECORDINGS = 43
URL = "https://physionet.org/content/tremordb/get-zip/1.0.0/"


def replay(archive):
    manifest = checked_read(archive, "SHA256SUMS.txt", MANIFEST_SHA)
    sums = {path: digest for digest, path in
            (line.split() for line in manifest.decode("ascii").splitlines())}
    records = {path: count for path, (cohort, count) in catalogue(archive, sums).items()
               if cohort == "Held out"}
    if len(records) != RECORDINGS:
        raise ValueError(f"expected {RECORDINGS} held out recordings")

    hits = [0] * len(FILTERS)
    passes = [0] * len(FILTERS)
    for path, count in sorted(records.items()):
        result = subprocess.run(
            ["build/host/chair-loop-t4", "--course", str(count), str(SEEDS)],
            input=checked_read(archive, path, sums[path]), capture_output=True,
        )
        if result.returncode:
            raise ValueError(f"{path}: {result.stderr.decode().strip()}")
        rows = [tuple(map(int, line.split())) for line in result.stdout.splitlines()]
        if [row[0] for row in rows] != list(range(len(FILTERS))):
            raise ValueError(f"{path}: expected a result for each filter")
        for kind, contacts, cleared in rows:
            if contacts < 0 or not 0 <= cleared <= SEEDS:
                raise ValueError(f"{path}: invalid doorway totals")
            hits[kind] += contacts
            passes[kind] += cleared
    return hits, passes


def main():
    try:
        with TemporaryDirectory(prefix="chair-t4-") as scratch:
            path = Path(scratch) / "tremordb.zip"
            subprocess.run(["curl", "--fail", "--silent", "--show-error", "--location",
                            "--retry", "2", "--max-time", "60", URL, "--output", path],
                           check=True)
            with zipfile.ZipFile(path) as archive:
                hits, passes = replay(archive)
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
    print()
    print("| Filter | Wall hits | Doorway passes | Runs |")
    print("| --- | ---: | ---: | ---: |")
    for name, contacts, cleared in zip(FILTERS, hits, passes):
        print(f"| {name} | {contacts} | {cleared} | {RECORDINGS * SEEDS} |")
    if min(hits[1:]) < hits[0]:
        print("T4 PASS doorway rule. At least one filter had fewer wall hits than none.")
        return 0
    print("T4 FAIL doorway rule. No filter had fewer wall hits than none.")
    return 1


if __name__ == "__main__":
    sys.exit(main())
