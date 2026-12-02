#!/usr/bin/env python3
import csv
import hashlib
import io
import math
import re
import statistics
import subprocess


FILTERS = ("None", "Fixed low pass", "Adaptive Fourier")
CATALOGUE_SHA = "a2501a57bac3ae71a154ed64125f5b02b91ea0e18099e5c7e76c8e4aeeaf6454"
METRICS = ("shake_cut_pct", "step_delay_ms", "path_error_mm", "wall_hits")
RECORD = re.compile(r"r(?:en|ef|on|of|(?:15|30|45|60)of)[hl]/[gsv](\d+)r\w+\.(?:let|rit)")
HEADER = "| Set | Filter | Recordings | Shake cut median / worst (%) | Step delay median / worst (ms) | Path error median / worst (mm) | Wall hits median / worst |"


def check(condition, message):
    if not condition:
        raise SystemExit(f"FAIL: {message}")


def main():
    report = subprocess.check_output(["make", "-s", "bench-report"], text=True)
    check(HEADER in report, "expected all 101 recordings in a table with median and worst results")
    for item in (
        "https://physionet.org/content/tremordb/1.0.0/",
        "https://physionet.org/content/tremordb/view-license/1.0.0/",
        "100 Hz", "seed 42", "doorway",
    ):
        check(item in report, f"report must include {item}")
    # Owner decision: source links only, no citation block or credit line.
    for item in ("Contains information from", "Beuter, A.", "Pollard, T."):
        check(item not in report, f"report must not carry a citation: {item}")

    reference = re.search(r"Reference end x ([0-9.]+) m, wall hits ([0-9]+)\.", report)
    check(reference and 3.4 < float(reference[1]) < 5.6 and int(reference[2]) == 0,
          "clean drive must clear the doorway and stop before the far wall")

    command = ["make", "-s", "bench-records"]
    records = subprocess.check_output(command, text=True)
    check(records == subprocess.check_output(command, text=True),
          "fresh replays must reproduce all paths and measurements")
    rows = list(csv.DictReader(io.StringIO(records)))
    paths = {row["recording"] for row in rows}
    check(len(rows) == 303 and len(paths) == 101, "each of 101 recordings needs three rows")
    names = "\n".join(sorted(path.split("/")[1] for path in paths)) + "\n"
    check(hashlib.sha256(names.encode()).hexdigest() == CATALOGUE_SHA,
          "record names must match the published version 1.0.0 catalogue")
    subjects = {"Tuning": set(), "Held out": set()}

    for path in paths:
        match = RECORD.fullmatch(path)
        check(match, f"invalid rest recording path {path}")
        subject = int(match[1])
        expected = "Tuning" if subject % 2 == 0 else "Held out"
        subjects[expected].add(subject)
        runs = [row for row in rows if row["recording"] == path]
        check(tuple(row["filter"] for row in runs) == FILTERS, f"{path}: one run per filter")
        check(len({row["samples"] for row in runs}) == 1, f"{path}: same input length")
        if path == "rofh/v4rof.rit":
            check(runs[0]["samples"] == "6282", "C3 recording has 6282 samples")
        for row in runs:
            check(row["set"] == expected, f"{path}: keep the subject in one set")
            count = int(row["samples"])
            check(count > 1, f"{path}: enough samples")
            cut, delay, error, hits = (float(row[k]) for k in METRICS)
            check(math.isfinite(cut) and cut <= 100, f"{path}: shake cut")
            check(0 <= delay < 2000, f"{path}: step delay")
            check(0 <= error < 1000 * math.hypot(6, 4), f"{path}: path error")
            check(0 <= hits <= count * 2 and hits.is_integer(), f"{path}: wall hits")
            check(re.fullmatch(r"[0-9a-f]{16}", row["path_fingerprint"]), f"{path}: fingerprint")
            if row["filter"] == "None":
                check(cut == delay == 0, "bypass is the measurement baseline")
            if row["filter"] == "Fixed low pass":
                check(delay > 0, "fixed filter delays the clean step")
    check(subjects == {"Tuning": set(range(2, 17, 2)), "Held out": {1, 5, 7, 9, 11, 13, 15}},
          "expected eight tuning subjects and seven held out subjects")
    check(sum(row["set"] == "Tuning" for row in rows) == 58 * len(FILTERS),
          "expected 58 tuning and 43 held out recordings")

    table_rows = re.findall(r"^\| (All|Tuning|Held out) \| ([^\n]+) \|$", report, re.M)
    check(len(table_rows) == 9, "expected three filters in each of three summary sets")
    actual = {}
    for cohort, row in table_rows:
        name, count, *metrics = row.split(" | ")
        actual[cohort, name] = int(count), metrics
    for cohort in ("All", "Tuning", "Held out"):
        for name in FILTERS:
            runs = [row for row in rows if row["filter"] == name and
                    (cohort == "All" or row["set"] == cohort)]
            count, metrics = actual[cohort, name]
            check(count == len(runs) and len(metrics) == len(METRICS), f"{cohort}, {name}: table coverage")
            for key, cell in zip(METRICS, metrics):
                values = [float(row[key]) for row in runs]
                expected = statistics.median(values), (min if key == "shake_cut_pct" else max)(values)
                measured = tuple(float(value) for value in cell.split(" / "))
                check(len(measured) == 2 and all(abs(a - b) <= 0.005001 for a, b in zip(measured, expected)),
                      f"{cohort}, {name}: incorrect median or worst for {key}")
    print("PASS: all 101 catalogue recordings, 15 recorded subjects, 303 runs, source links and repeatable results")


if __name__ == "__main__":
    main()
