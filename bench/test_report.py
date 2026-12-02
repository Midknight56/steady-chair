#!/usr/bin/env python3
import math
import re
import subprocess


def report():
    return subprocess.check_output(["make", "-s", "bench-report"], text=True)


def check(condition, message):
    if not condition:
        raise AssertionError(message)


def main():
    first = report()
    check(first == report(), "fresh runs must produce the same report and path fingerprints")
    for item in (
        "PhysioNet", "rofh/v4rof.rit", "10.13026/C2D097", "Beuter",
        "3ae1c1ad2fa64c12726da22cbf897d8f176865de49da4807faf14b6a5b551255",
        "https://physionet.org/content/tremordb/view-license/1.0.0/",
        "10.1038/s44360-026-00096-z", "6282 samples at an assumed 100 Hz",
        "Joystick amplitude scale chosen here", "seed 42", "doorway",
    ):
        check(item in first, f"report must include {item}")

    reference = re.search(r"Reference end x ([0-9.]+) m, wall hits ([0-9]+)\.", first)
    check(reference is not None, "expected clean reference outcome")
    check(3.4 < float(reference[1]) < 5.6 and int(reference[2]) == 0,
          "clean drive must clear the doorway and stop before the far wall")

    rows = re.findall(
        r"^\| (None|Fixed low pass|Adaptive Fourier) \| ([^\n]+) \|$", first, re.M
    )
    check([name for name, _ in rows] == ["None", "Fixed low pass", "Adaptive Fourier"],
          "expected exactly one row per filter")

    fingerprints = set()
    for name, values in rows:
        error, elapsed, hits, cut, delay, fingerprint = values.split(" | ")
        check(0 < float(error) < math.hypot(6, 4), f"{name} path error in room bounds")
        check(float(elapsed) == 62.820, f"{name} elapsed simulated time")
        check(0 <= int(hits) <= 6282 * 2, f"{name} wall hit count")
        check(math.isfinite(float(cut)) and float(cut) <= 100, f"{name} tremor cut")
        check(0 <= float(delay) <= 2000, f"{name} delay in ms")
        check(re.fullmatch(r"[0-9a-f]{16}", fingerprint), f"{name} path fingerprint")
        fingerprints.add(fingerprint)
        if name == "None":
            check(float(cut) == float(delay) == 0, "bypass is the measurement baseline")
        if name == "Fixed low pass":
            check(float(delay) > 0, "fixed filter delays the clean step")
    check(len(fingerprints) == 3, "the three filters must drive distinct paths")
    print("PASS: recording credit, repeatability, path error, simulated time, wall hits, cut and delay")


if __name__ == "__main__":
    main()
