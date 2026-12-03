# Sensor age in T5

[Sweep results](../src/guard/t5-age-after.txt) · [Plot](sensor-age.svg)

At a fixed 40 ms delay, 50 ms was the smallest limit tested that let all
10,000 approaches reach 1.0 m from the edge. It had zero falls and 462
approaches with a false stop. Limits from 60 to 100 ms tied at that delay.
With the shipped 50 ms limit, readings 50 ms old or older stopped every
approach before it reached 1.0 m. The 40 ms case is close to the 42.6 ms
cycle gap seen in the [saved timing probe](first-checks/C1.md). That probe
measured time between cycles. The sweep sets the exact age of each reading.

Each row uses the same paths, speeds, seeds and 11 s limit as T5. The chair
starts at rest while the test fills its sensor history. Once the trial starts,
the guard gets the saved sensor sample from the chosen delay and the current
drive command. The test knows the age from the simulator clock and applies the
chosen limit before asking the guard to check for hazards. The live guard
estimates age from local reads of new sensor ticks.

A false stop blocks a motion request when the same guard with fresh data sees
no edge within its stop distance. Each approach counts at most once. Mean time
uses only approaches that reach 1.0 m. These are simulator results.

## Rebuild

Run from the project folder in Ubuntu under Windows Subsystem for Linux.

```bash
make -s build/host/chair-guard-t5
build/host/chair-guard-t5 --sensor-age > src/guard/t5-age-after.txt
python3 evidence/sensor-age.py
```
