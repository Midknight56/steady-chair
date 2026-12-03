# Steady Chair

A power wheelchair controller on QNX 8.0 ([build steps](BUILD.md)) that smooths hand tremor out of the joystick and stops the chair before a stair edge or a kerb.

[Open the saved replay](evidence/demo/index.html) · [Watch the film with captions](evidence/film/steady-chair-film.mp4)

## Judging criteria at a glance

**Technological Implementation.** Five QNX processes pass messages to read the joystick, filter the steering, drive the chair, read the world and guard against drops. The drive brakes when fresh commands stop arriving. The guard watches drop and tilt sensors. It runs ahead of the filter and has its own path to slow or stop the chair. The filter's permissions prevent it from using that path, raising its priority or signalling the guard. The image starts the base processes at boot and holds the brake until the guard starts. Under processor load the guard stopped every approach. When we lowered its priority, the drive's backup brake took over. Across 10,000 stair and kerb approaches, the guard held every stop at full speed. [Guard results](src/guard/t5-after.txt)

**Design.** The clinic fits the filter from 30 seconds of recorded steering. A clinician reviews the drive report and approves a Room or Travel profile. The controller rejects invalid settings. The home replays show a doorway drive and a stair stop. [Clinic page](src/clinic/clinic.py) · [Settings check](src/filter/t4-settings-after.txt) · [Home](sim/home3d/README.md)

**Potential Impact.** Steady Chair is for power wheelchair drivers whose hands shake. In a survey of adult power wheelchair users, 28.3 percent had multiple sclerosis. The UK medicines regulator (MHRA, FOI 23/961, Table 2a, page 2) received 22, 12, 12, 19, 13 and 2 voluntary reports of powered wheelchairs tipping, of any kind, for 2018 to 2023. In replay, the guard had 0 falls in 10,000 stair and kerb approaches, against 10,000 for a 0.4 m/s speed cap. [Survey](docs/research/README.md) · [Tipping reports](docs/research/mhra-2024-powered-wheelchair-tipping.txt) · [Guard results](src/guard/t5-after.txt)

**Innovation & AI Creativity.** The adaptive filter is not a trained model. It is a bank of tones across the tremor band, placed by the peak of the driver's own spectrum, whose weights adjust every step. It needs no training data and gives the same output every time, so it can be checked line by line. The filter's abilities policy keeps it off the guard path. On recordings set aside from tuning, it removed a median of 57.08 percent of tremor band shake without adding step delay. [Bench report](bench/report.md) · [Clinic page](src/clinic/clinic.py) · [Policy output](tests/target/t6-policy-after.txt)

## In short

People with hand tremor who drive a power wheelchair fight a joystick that shakes. Steady Chair filters the shake, limits speed and turning to a profile the clinician approved, and stops the chair before a drop, on QNX 8.0. The guard is the measured gain: 0 falls in 10,000 stair and kerb approaches, against 10,000 falls for a 0.4 m/s speed cap alone. In an 815 mm doorway, the clinician's slower Room profile raises passes from 57.8 to 69.6 per 100 runs with the shipped adaptive filter. The filters cut side to side wobble by about a third (2.171 mm with no filter, 1.380 mm low pass), but they do not raise passes, even with the tremor doubled or tripled. Check it: [guard](src/guard/t5-after.txt), [door profile](src/filter/t4-door-profile-after.txt), [doorway wobble](src/filter/t4-doorway-after.txt), [2x tremor](src/filter/t4-door-scale2-after.txt), [3x tremor](src/filter/t4-door-scale3-after.txt).

## Run it

Ubuntu 24.04 in WSL, the QNX SDP 8.0 kit for x86_64, and the QNX 8.0 quick start image for QEMU. Full steps: [BUILD.md](BUILD.md). Run `bash scripts/demo.sh` to refresh the [offline replay](evidence/demo/index.html). After setup, `bash scripts/demo.sh --live` runs the doorway and stair drives and starts the clinic page. A saved run from a fresh clone: [evidence/demo-run.txt](evidence/demo-run.txt).

```bash
source ~/qnx800/qnxsdp-env.sh
./scripts/build.sh
make test
bash scripts/gate.sh
```

The gate starts a fresh QNX test machine for each test, stops it after, and writes a table under `evidence/`.

## Check it

Each setup ran the same 10,000 stair and kerb approaches for up to 11 s. Mean time uses the approaches that came within 1 m of the edge. [Guard comparison](src/guard/t5-after.txt)

| Setup | Falls | Reached 1 m | Mean time | Results |
| --- | ---: | ---: | ---: | --- |
| No guard or cap | 10,000 | 10,000 | 1.35 s | [T5 output](src/guard/t5-after.txt) |
| Separate guard | 0 | 10,000 | 1.93 s | [T5 output](src/guard/t5-after.txt) |
| Guard in the filter loop | 0 | 10,000 | 1.93 s | [T5 output](src/guard/t5-after.txt) |
| Slow zone at 0.4 m/s inside 1 m, no stop | 10,000 | 10,000 | 1.35 s | [T5 output](src/guard/t5-after.txt) |
| Fixed cap at 0.4 m/s | 10,000 | 10,000 | 3.03 s | [T5 output](src/guard/t5-after.txt) |
| Fixed cap at 0.2 m/s | 5,279 | 9,982 | 5.84 s | [T5 output](src/guard/t5-after.txt) |
| Fixed cap at 0.1 m/s | 0 | 4,442 | 8.12 s | [T5 output](src/guard/t5-after.txt) |

| Claim | Where to look |
| --- | --- |
| Guard: 0 falls in 10,000 approaches, 10,000 falls with the guard off | [src/guard/t5-after.txt](src/guard/t5-after.txt) |
| Filter loop runs at 200 Hz. The guard uses priority 40 and the filter uses 20 | [Bench rate](bench/report.md), [loop rate](include/chair_msgs.h), [priority setup](evidence/guard-under-load.md), [filter](src/filter/main.c), [drive](src/drive/main.c), [guard](src/guard/main.c) |
| With a busy loop at priority 20 on each of 2 processors, the guard at 40 stopped 100 of 100 approaches. At priority 10, the drive stopped all 100. With its backup brake off, all 100 fell | [Load counts](src/guard/t5-load-after.txt), [setup](evidence/guard-under-load.md) |
| Noisy drop readings: 0 falls and 10,000 stops held in 10,000 approaches each at 5% and 20% missed updates | [src/guard/t5-noisy-after.txt](src/guard/t5-noisy-after.txt) |
| Our drive device brakes when commands stop (QEMU) | [evidence/brake-on-silence.md](evidence/brake-on-silence.md) |
| Over the same 11 s and paths, speed caps of 0.4 and 0.2 m/s gave 10,000 and 5,279 falls. At 0.1 m/s there were 0 falls, but only 4,442 of 10,000 got within 1 m of the edge, in 8.12 s on average. With the guard and no cap, all 10,000 reached that point in 1.93 s on average and stopped 0.58 m short on average | [Guard and cap results](src/guard/t5-after.txt) |
| Under the same load, a guard inside the filter loop also had 0 falls of 100, the same as the separate guard at 40. The separate guard is kept so a filter fault cannot disable it: the filter is refused on the guard path, and a killed filter still brakes | [load counts](src/guard/t5-load-after.txt), [fault and policy checks](tests/target/t6-after.txt) |
| UK medicines regulator (MHRA), FOI 23/961, Table 2a, page 2: 22, 12, 12, 19, 13 and 2 reports of powered wheelchairs tipping for 2018 to 2023. Reporting is voluntary and covers tipping of any kind | [Published table](https://assets.publishing.service.gov.uk/media/668d3fdc4a94d44125d9cf93/FOI_23_961_final_redaction.pdf#page=2), [saved excerpt](docs/research/mhra-2024-powered-wheelchair-tipping.txt) |
| Given 80 s per approach, every speed cap falls 10,000 times; the guard 0 | [src/guard/t5-80s-after.txt](src/guard/t5-80s-after.txt) |
| Sensor age: falls, false stops and time to the edge | [Host sweep](evidence/sensor-age.md) |
| In an 815 mm doorway with an 800 mm chair, the slower Room profile raised passes from 57.8 to 69.6 per 100 with the adaptive filter across nine driver styles | [Door profile results](src/filter/t4-door-profile-after.txt), [door width standard](docs/research/ada-404-2-3.txt) |
| Frozen sensors, a killed filter and a killed input all brake the chair | [tests/target/t6-after.txt](tests/target/t6-after.txt) |
| The filter's account can drive but is refused on the guard path | [tests/target/t6-after.txt](tests/target/t6-after.txt) |
| The filter can use priority 20. The policy refuses the guard path, priority 21 and signals to the guard | [tests/target/t6-policy-after.txt](tests/target/t6-policy-after.txt) |
| T8 boots a fresh machine. The image starts the world feed, drive and filter. The brake holds on 400 of 400 commands before the guard starts, then 400 of 400 move | [Start hook](src/image/post_start.chair), [start script](src/rc/steady-chair.rc), [boot check](tests/target/t8-after.txt) |
| Newest whole gate, at the final code commit 4d4c7f9: Red: 0 of 10. Total time 1260 s | [evidence/gate-20261203-134030.md](evidence/gate-20261203-134030.md) |
| The gate before it, at b70dde0, ran out of time in T5 load after two arms were added; the command limit went from 1200 s to 2100 s | [evidence/gate-20261203-125141.md](evidence/gate-20261203-125141.md) |
| Whole gate, 10 rows: 3 of 3 fresh runs passed every row; the earlier set (2 of 3) and the T4 fix are kept | [evidence/gate-3-runs.md](evidence/gate-3-runs.md) |
| The 200 Hz bench preset uses sine and cosine tones from 4 to 8 Hz, with weights updated every 5 ms | [Bench preset](bench/report.md), [loop rate](include/chair_msgs.h) |
| The bench replays 101 rest tremor recordings. On 43 held out recordings, the adaptive filter cut 57.08 percent of shake at the median with no step delay. Worst path error was 37.46 mm adaptive and 59.03 mm low pass | [Bench results](bench/report.md) |
| A 30 second drive fit suggests settings within fixed limits for the clinician to approve | [Clinic page](src/clinic/clinic.py) |
| In the 2017 survey of 262 adults, 28.3 percent had multiple sclerosis, 94.6 percent used a hand joystick and 28.0 percent reported an accident or mishap | [Survey abstract](docs/research/dolan-2017-abstract.txt) |
| A 2023 review reports tremor in 12.5 to 68.9 percent of people with multiple sclerosis, most often action tremor of the arms | [Review abstract](docs/research/luitel-2023-abstract.txt) |
| Clinicians in a 2000 survey report steering and manoeuvring are difficult or impossible for 40 percent of their power wheelchair patients across control types | [Survey abstract](docs/research/fehr-2000-abstract.txt) |
| A 2009 study of an adaptive tremor filter found no gain in virtual driving | [Study abstract](docs/research/dicianno-2009-abstract.txt) |
| Doorway wall hits, clearance and wobble per filter | [src/filter/t4-doorway-after.txt](src/filter/t4-doorway-after.txt) |
| Approved settings load live; bad files are refused | [src/filter/t4-settings-after.txt](src/filter/t4-settings-after.txt) |

## Honest limits

- Research prototype, not a medical device. It has not driven a real chair or a real person.
- It runs on QNX 8.0 in QEMU ([build steps](BUILD.md)), with a simulated chair, simulated drop and tilt sensors, and a simulated home.
- The tremor recordings are finger motion at rest. Their scale to joystick travel is our choice, written in the bench report.
- The filters cut wobble. They do not raise door passes, even at 2 or 3 times the recorded tremor ([2x](src/filter/t4-door-scale2-after.txt), [3x](src/filter/t4-door-scale3-after.txt)). They do not cut wall hits in any useful way: at 815 mm, 4,396 hits with no filter, 4,410 low pass, 4,377 adaptive ([doorway results](src/filter/t4-doorway-after.txt)). In the door replay they do not raise passes either; the gain there comes from the slower Room profile, and it costs time (9.92 s to pass against 5.17 s).
- The door replay uses a simple driver model (0.3 s reaction, steering toward the centre of the gap), not real drivers ([door profile results](src/filter/t4-door-profile-after.txt)).
- Our 200 Hz filter loop has a 5 ms period. Under QEMU on a shared PC its longest gap between cycles was 42.6 ms at the shipped FIFO priority 20 and 68.1 ms at the default priority, in 119,999 gaps each ([cycle gaps](evidence/first-checks/C1.md)). This is our own loop under QEMU, not a timing of QNX. The drive still brakes on any command older than its 100 ms lifetime.
- When the input process dies, the drive reports that the filter link was lost, because it watches one link. The chair still brakes.
- The guard stops the chair when its estimate of sensor age reaches 50 ms. Late updates on a busy emulator can stop the chair on a clear path. In the [host sweep](evidence/sensor-age.md) with readings delayed by 40 ms, 50 ms was the smallest limit tested that let all 10,000 approaches reach 1 m from the edge. There were 377 false stops and zero falls. Limits from 60 to 100 ms gave the same result at that delay.

Source data: [PhysioNet tremordb 1.0.0](https://physionet.org/content/tremordb/1.0.0/) · [Licence](https://physionet.org/content/tremordb/view-license/1.0.0/)

Codelab: [A fixed rate control loop with a safety veto on QNX](codelab/markdown/fixed-rate-loop-with-veto/fixed-rate-loop-with-veto.md)

## Licence

Apache 2.0. See [LICENSE](LICENSE).
