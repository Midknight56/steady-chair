"""Cycle to cycle gaps from the Steady Chair C1 replies (guest monotonic start of each cycle)."""
import sys

for path, period_ms in [(a.split(":")[0], float(a.split(":")[1])) for a in sys.argv[1:]]:
    times = []
    with open(path) as f:
        next(f)
        for line in f:
            parts = line.split("\t")
            times.append(int(parts[1]))
    gaps = [(b - a) / 1e6 for a, b in zip(times, times[1:])]
    n = len(gaps)
    off1 = sum(1 for g in gaps if abs(g - period_ms) > 1.0)
    off_half = sum(1 for g in gaps if abs(g - period_ms) > 0.5)
    s = sorted(gaps)
    pct = lambda q: s[min(n - 1, int(q * n))]
    print(f"{path.split('/')[-1]}: gaps {n}, mean {sum(gaps)/n:.4f} ms, p50 {pct(0.5):.3f}, "
          f"p99 {pct(0.99):.3f}, p99.99 {pct(0.9999):.3f}, max {s[-1]:.3f}, "
          f"off by >0.5 ms {off_half}, off by >1 ms {off1}")
