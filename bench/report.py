#!/usr/bin/env python3
import argparse
import csv
import hashlib
from pathlib import Path
import re
import statistics
import subprocess
import sys
import zipfile


ARCHIVE = "effect-of-deep-brain-stimulation-on-parkinsonian-tremor-1.0.0/"
MANIFEST_SHA = "dd0945eb863c1e7d2f8bd2871c18f95cb9e6347b3038f317dbe20e8a2cad1efb"
NAME = re.compile(r"(?P<target>[gsv])(?P<subject>1[0-6]|[1-9])r(?P<condition>en|ef|on|of|(?:15|30|45|60)of)\.(?:let|rit)")
FILTERS = ("None", "Fixed low pass", "Adaptive Fourier")
DEFAULT_ADAPTIVE = ("4", "8", "0.8")
FIELDS = ("recording", "set", "samples", "filter", "shake_cut_pct", "step_delay_ms",
          "path_error_mm", "wall_hits", "path_fingerprint")
CREDIT = """# Steady Chair 0.1 filter bench

Contains information from Effect of Deep Brain Stimulation on Parkinsonian Tremor,
made available under the Open Data Commons Attribution License version 1.0.
https://physionet.org/content/tremordb/view-license/1.0.0/

Beuter, A., Titcombe, M. S., & Glass, L. (2001). Effect of Deep Brain
Stimulation on Parkinsonian Tremor (version 1.0.0). PhysioNet.
https://doi.org/10.13026/C2D097

Beuter, A., Titcombe, M. S., Richer, F., Gross, C., & Guehl, D. (2001).
Effect of deep brain stimulation on amplitude and frequency characteristics of
rest tremor in Parkinson's disease. Thalamus & Related Systems 1(3), 203 to 211.

Pollard, T., Moody, B. E., Lehman, L., Gow, B., Fernandes, C., Xie, C.,
Johnson, A., Mark, R. G., & Heldt, T. (2026). PhysioNet as a global platform
for biomedical research. Nature Health. https://doi.org/10.1038/s44360-026-00096-z

The catalogue is at https://physionet.org/content/tremordb/1.0.0/.
The bench checks all 101 records against RECORDS and the published SHA256 list.
The file descriptions give the length and 100 Hz sample rate for each record.
Each file has one finger velocity per sample. The scale to steering travel is a bench choice.

Tuning uses subjects 2, 4, 6, 8, 10, 12, 14 and 16.
Held out uses subjects 1, 5, 7, 9, 11, 13 and 15.
The catalogue describes 16 subjects. Subject 3 has no file, so the split is eight and seven.
Tuning has four subjects from each amplitude group. Held out has three high and four low.
Every recording from a subject stays in one set. Each recording has equal weight in the table.

Shake cut compares steering amplitude in the 3 to 12 Hz band before drive limits.
It uses the square root of summed power after removing the mean and tapering the ends.
Step delay is the time from a clean step of 0.40 steering travel to its first output of 0.20.
Zero means the first sample reached 0.20. The same step is measured for each recording.
Path error is the root mean square position gap across all ticks of each replay.
The reference uses the same drive with clean input and no filter.
Wall hits count distinct contact events on each replay.
Worst means the smallest shake cut or the largest delay, error or hit count."""


def checked_read(archive, path, checksum):
    data = archive.read(ARCHIVE + path)
    if hashlib.sha256(data).hexdigest() != checksum:
        raise ValueError(f"checksum mismatch for {path}")
    return data


def catalogue(archive, sums):
    names = checked_read(archive, "RECORDS", sums["RECORDS"]).decode("ascii").splitlines()
    description = checked_read(archive, "file_description.txt", sums["file_description.txt"])
    counts = {}
    for line in description.decode("ascii").splitlines():
        fields = line.split()
        if len(fields) != 7 or not NAME.fullmatch(fields[1]):
            continue
        subject, name, _, _, _, hz, count = fields
        match = NAME.fullmatch(name)
        if hz != "100" or subject != match["target"] + match["subject"] or name in counts:
            raise ValueError(f"invalid file description for {name}")
        counts[name] = int(count)
    recordings = {}
    for name in names:
        match = NAME.fullmatch(name)
        if not match or name not in counts:
            raise ValueError(f"invalid rest recording in RECORDS: {name}")
        subject = int(match["subject"])
        group = "h" if subject <= 8 else "l"
        path = f"r{match['condition']}{group}/{name}"
        cohort = "Tuning" if subject % 2 == 0 else "Held out"
        recordings[path] = cohort, counts[name]
    listed_files = {path for path in sums if NAME.fullmatch(path.rsplit("/", 1)[-1])}
    if len(names) != 101 or len(recordings) != 101 or set(names) != counts.keys() or recordings.keys() != listed_files:
        raise ValueError("expected 101 rest recordings shared by RECORDS, descriptions and checksums")
    return recordings


def replay(archive, scratch, settings, tuning_only):
    with zipfile.ZipFile(archive) as source:
        manifest = checked_read(source, "SHA256SUMS.txt", MANIFEST_SHA)
        sums = {path: digest for digest, path in
                (line.split() for line in manifest.decode("ascii").splitlines())}
        records = catalogue(source, sums)
        rows = []
        description = None
        for path, (cohort, count) in sorted(records.items()):
            if tuning_only and cohort != "Tuning":
                continue
            recording = scratch / Path(path).name
            recording.write_bytes(checked_read(source, path, sums[path]))
            mode = "describe" if description is None else "rows"
            try:
                output = subprocess.run(
                    ["build/host/chair-bench-replay", mode, *settings, str(count), str(recording)],
                    check=True, capture_output=True, text=True,
                ).stdout.splitlines()
            except subprocess.CalledProcessError as error:
                raise ValueError(f"{path}: {error.stderr.strip()}") from error
            recording.unlink()
            if description is None:
                description = "\n".join(output[:-len(FILTERS)])
                output = output[-len(FILTERS):]
            measures = list(csv.reader(output))
            if tuple(row[0] for row in measures) != FILTERS:
                raise ValueError(f"{path}: expected a replay for each filter")
            rows.extend((path, cohort, count, *row) for row in measures)
    return description, rows


def summary(description, rows, cohorts):
    print(CREDIT)
    print()
    print(description)
    print()
    print("| Set | Filter | Recordings | Shake cut median / worst (%) | Step delay median / worst (ms) | Path error median / worst (mm) | Wall hits median / worst |")
    print("| --- | --- | ---: | ---: | ---: | ---: | ---: |")
    for cohort in cohorts:
        for name in FILTERS:
            runs = [row[4:8] for row in rows if row[3] == name and
                    (cohort == "All" or row[1] == cohort)]
            cells = []
            for column, worst in zip(zip(*runs), (min, max, max, max)):
                values = [float(value) for value in column]
                cells.append(f"{statistics.median(values):.2f} / {worst(values):.2f}")
            print(f"| {cohort} | {name} | {len(runs)} | " + " | ".join(cells) + " |")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("archive", type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--records", action="store_true")
    mode.add_argument("--tuning", nargs=3, metavar=("MIN_HZ", "MAX_HZ", "GAIN"))
    args = parser.parse_args()
    try:
        description, rows = replay(args.archive, args.archive.parent,
                                   args.tuning or DEFAULT_ADAPTIVE, bool(args.tuning))
    except (KeyError, OSError, ValueError, zipfile.BadZipFile) as error:
        parser.exit(1, f"Bench error: {error}\n")
    if args.records:
        writer = csv.writer(sys.stdout, lineterminator="\n")
        writer.writerow(FIELDS)
        writer.writerows(rows)
    else:
        summary(description, rows, ("Tuning",) if args.tuning else ("All", "Tuning", "Held out"))


if __name__ == "__main__":
    main()
