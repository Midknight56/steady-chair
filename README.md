# Steady Chair

A power wheelchair controller on QNX 8.0 ([build steps](BUILD.md)) that smooths hand tremor out of the joystick and stops the chair before a stair edge or a kerb.

Film, 80 s, captions on: [watch the film](evidence/film/steady-chair-film.mp4)

## Judging criteria at a glance

**Technological Implementation.** Five QNX processes talk by messages. The filter loop runs at 200 Hz ([bench report](bench/report.md)). The drive is a resource manager at `/dev/chair/drive` that brakes by itself when fresh commands stop. A separate guard runs at a higher priority than the filter (40 against 20) and can only slow or stop the chair, through its own path `/dev/chair/guard`. The filter can run at priority 20, and its locked permissions block higher priorities and signals to the guard ([policy output](tests/target/t6-policy-after.txt)). The QNX image starts the world feed, drive and filter by itself at boot, with no command typed; T8 boots a fresh machine, reads that, and sees the brake held on 400 of 400 commands before it starts the guard, then the chair moves on 400 of 400 ([start hook](src/image/post_start.chair), [start script](src/rc/steady-chair.rc), [boot check](tests/target/t8-after.txt)). On a QNX guest under processor load, priority changed which part stopped the chair: with a busy loop at the filter's priority 20 on each of the 2 processors, the guard at priority 40 stopped 100 of 100 stair and kerb approaches. Set to priority 10, the guard was starved and the drive's own backup brake stopped all 100; with that brake also off (a build used only for this check), 100 of 100 fell ([load counts](src/guard/t5-load-after.txt), [setup](evidence/guard-under-load.md)). With noisy drop readings, the guard had 0 falls and held 10,000 stops in 10,000 approaches at each missed update rate of 5% and 20% ([noisy guard results](src/guard/t5-noisy-after.txt)). In 10,000 random approaches to a stair top and a kerb, the guard held every stop: 0 falls. We compared it with the simple fix a chair could ship instead, a speed cap with no guard, on the same paths over the same 11 s. A 0.4 m/s cap gave 10,000 falls and a 0.2 m/s cap 5,279. A 0.1 m/s cap gave 0 falls too, but only 4,442 of 10,000 chairs even got within 1 m of the edge, taking 8.12 s on average; with the guard and no cap all 10,000 got there in 1.93 s and stopped 0.58 m short. The cap only delays a fall (given 80 s, the 0.1 m/s cap also gave 10,000 falls: [long run](src/guard/t5-80s-after.txt)); the guard stops it and keeps full speed. The whole test gate has 10 rows and passed every row in 3 of 3 fresh runs; an earlier set passed 2 of 3, before a fix that gives T4's speed replay time to reach the cap ([gate runs](evidence/gate-3-runs.md)). Check it: [guard test output](src/guard/t5-after.txt), [loop rate](include/chair_msgs.h), [filter priority](src/filter/main.c), [drive](src/drive/main.c), [guard](src/guard/main.c), [gate runs](evidence/gate-3-runs.md).

**Design.** A clinic page shows the user's tremor spectrum. It runs a 30 second fit of the filter on a recorded drive, offers a Room profile and a Travel profile, and shows a drive report. The clinician approves the settings. The live controller loads them at start and on reload, and it refuses a file that is invalid or not approved. A 3D home shows the chair through a doorway, up a ramp, and stopping at a stair top. Check it: [clinic page](src/clinic/clinic.py), [settings check](src/filter/settings.c), [3D home](sim/home3d/README.md).

**Potential Impact.** The UK medicines regulator lists “22” under “Number of device incident reports” for powered wheelchair tipping in 2018 ([published table](https://assets.publishing.service.gov.uk/media/668d3fdc4a94d44125d9cf93/FOI_23_961_final_redaction.pdf#page=2), [saved excerpt](docs/research/mhra-2024-powered-wheelchair-tipping.txt)). Those reports are voluntary. In our test world, the separate guard and the same guard in the filter loop each had 0 falls in 10,000 stair and kerb approaches without processor load. A zone that capped speed at 0.4 m/s inside 1 m without stopping had 10,000 falls over the same paths ([guard comparison](src/guard/t5-after.txt)). With the separate guard set to priority 10 under processor load, the chair fell 0 times in 100 approaches with the backup brake on and 100 times in 100 with it off. Under the same load, the guard in the filter loop at priority 20 stopped all 100 approaches with the backup on and all 100 with it off. It matched the separate guard at priority 40 in this test ([load counts](src/guard/t5-load-after.txt)). Steady Chair is a research prototype, not a medical device. The user is a power wheelchair driver whose hand shakes. In a postal survey of 262 adult users of one NHS wheelchair service, multiple sclerosis was the largest group (28.3 %), 94.6 % drove with a hand joystick, and 28.0 % reported an accident or mishap ([Dolan and Henderson, 2017](https://pubmed.ncbi.nlm.nih.gov/27434381/)). In multiple sclerosis, studies put tremor at 12.5 % to 68.9 %, most often action tremor of the arms ([Luitel and others, 2023](https://pubmed.ncbi.nlm.nih.gov/37719089/)). Across all control types, clinicians report that 40 % of their power wheelchair patients find steering and maneuvering difficult or impossible ([Fehr, Langbein and Skaar, 2000](https://pubmed.ncbi.nlm.nih.gov/10917267/)). Doorways are where a shaking joystick shows: an 815 mm door (the ADA minimum) leaves an 800 mm chair almost no room. In our doorway replay with a simple driver model and real held out tremor, switching to the clinic's Room profile at the door raised passes from 57.8 to 69.6 per 100 across nine driver styles, with the shipped adaptive filter. Check it: [door profile results](src/filter/t4-door-profile-after.txt), [sources, saved word for word](docs/research/README.md), [plan of the controller](DESIGN.md). A stop must never wait behind other work, so a real time base with a priority guard and a dead man drive fits the job.

**Innovation & AI Creativity.** The one published wheelchair test of an adaptive tremor filter found no gain in virtual driving ([Dicianno and others, 2009](https://pubmed.ncbi.nlm.nih.gov/19533540/), [saved abstract](docs/research/dicianno-2009-abstract.txt)). So we built a bench instead of a claim. The adaptive filter is a Fourier linear combiner, not a learned model: a bank of sine and cosine tones from 4 to 8 Hz whose weights adjust every 5 ms to cancel the tremor, and a clinic step that reads the peak of the user's tremor spectrum to place that band. We chose it on purpose. Tremor sits in a narrow band, so a tracker that follows that band needs no training data from the user, gives the same output for the same input every time, has a fixed cost at 200 Hz, and can be checked line by line, which a trained network cannot. It replays 101 real rest tremor recordings through no filter, a fixed low pass filter and an adaptive filter, and tunes on one group of people and reports on the others. On the 43 held out recordings, the adaptive filter cut 57.08 % of the shake at the median, with no step delay. Its worst path error was 37.46 mm, against 59.03 mm for the low pass filter. A proposal step reads the tremor peak from 30 seconds of driving and suggests settings; plain code keeps them inside fixed limits, and the clinician approves them. Check it: [bench report](bench/report.md), [doorway results](src/filter/t4-doorway-after.txt).

## In short

People with hand tremor who drive a power wheelchair fight a joystick that shakes. Steady Chair filters the shake, limits speed and turning to a profile the clinician approved, and stops the chair before a drop, on QNX 8.0. The guard is the measured gain: 0 falls in 10,000 stair and kerb approaches, against 10,000 falls for a 0.4 m/s speed cap alone. In an 815 mm doorway, the clinician's slower Room profile raises passes from 57.8 to 69.6 per 100 runs with the shipped adaptive filter. The filters cut side to side wobble by about a third (2.171 mm with no filter, 1.380 mm low pass), but they do not raise passes, even with the tremor doubled or tripled. Check it: [guard](src/guard/t5-after.txt), [door profile](src/filter/t4-door-profile-after.txt), [doorway wobble](src/filter/t4-doorway-after.txt), [2x tremor](src/filter/t4-door-scale2-after.txt), [3x tremor](src/filter/t4-door-scale3-after.txt).

## Run it

Ubuntu 24.04 in WSL, the QNX SDP 8.0 kit for x86_64, and the QNX 8.0 quick start image for QEMU. Full steps: [BUILD.md](BUILD.md). One command start after setup: `bash scripts/demo.sh` (doorway drives with and without the filter, the stair stop, then the clinic page). A saved run from a fresh clone: [evidence/demo-run.txt](evidence/demo-run.txt).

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
| Falls and stop reasons under processor load for the separate guard and the guard in the filter loop | [load counts](src/guard/t5-load-after.txt) |
| Noisy drop readings: 0 falls and 10,000 stops held in 10,000 approaches each at 5% and 20% missed updates | [src/guard/t5-noisy-after.txt](src/guard/t5-noisy-after.txt) |
| Our drive device brakes when commands stop (QEMU) | [evidence/brake-on-silence.md](evidence/brake-on-silence.md) |
| Given 80 s per approach, every speed cap falls 10,000 times; the guard 0 | [src/guard/t5-80s-after.txt](src/guard/t5-80s-after.txt) |
| Sensor age: falls, false stops and time to the edge | [Host sweep](evidence/sensor-age.md) |
| Door profile: passes per 100 at 815 mm | [src/filter/t4-door-profile-after.txt](src/filter/t4-door-profile-after.txt) |
| Frozen sensors, a killed filter and a killed input all brake the chair | [tests/target/t6-after.txt](tests/target/t6-after.txt) |
| The filter's account can drive but is refused on the guard path | [tests/target/t6-after.txt](tests/target/t6-after.txt) |
| The policy refuses the guard path, priority 21 and signals to the guard | [tests/target/t6-policy-after.txt](tests/target/t6-policy-after.txt) |
| Started by the image at boot; brake held on 400 of 400 commands until the guard runs, then 400 of 400 move | [tests/target/t8-after.txt](tests/target/t8-after.txt) |
| Newest whole gate, at commit 70cda77: Red: 0 of 10. Total time 852 s | [evidence/gate-20261203-082800.md](evidence/gate-20261203-082800.md) |
| Whole gate, 10 rows: 3 of 3 fresh runs passed every row; the earlier set (2 of 3) and the T4 fix are kept | [evidence/gate-3-runs.md](evidence/gate-3-runs.md) |
| Shake cut, step delay and path error on 101 real recordings | [bench/report.md](bench/report.md) |
| Doorway wall hits, clearance and wobble per filter | [src/filter/t4-doorway-after.txt](src/filter/t4-doorway-after.txt) |
| Approved settings load live; bad files are refused | [src/filter/t4-settings-after.txt](src/filter/t4-settings-after.txt) |

## Honest limits

- Research prototype, not a medical device. It has not driven a real chair or a real person.
- It runs on QNX 8.0 in QEMU ([build steps](BUILD.md)), with a simulated chair, simulated drop and tilt sensors, and a simulated home.
- The tremor recordings are finger motion at rest. Their scale to joystick travel is our choice, written in the bench report.
- The filters cut wobble. They do not raise door passes, even at 2 or 3 times the recorded tremor ([2x](src/filter/t4-door-scale2-after.txt), [3x](src/filter/t4-door-scale3-after.txt)). They do not cut wall hits in any useful way: at 815 mm, 4,396 hits with no filter, 4,410 low pass, 4,377 adaptive ([doorway results](src/filter/t4-doorway-after.txt)). In the door replay they do not raise passes either; the gain there comes from the slower Room profile, and it costs time (9.92 s to pass against 5.17 s).
- The door replay uses a simple driver model (0.3 s reaction, steering toward the centre of the gap), not real drivers ([door profile results](src/filter/t4-door-profile-after.txt)).
- When the input process dies, the drive reports that the filter link was lost, because it watches one link. The chair still brakes.
- The guard stops the chair when its estimate of sensor age reaches 50 ms. Late updates on a busy emulator can stop the chair on a clear path. In the [host sweep](evidence/sensor-age.md) with readings delayed by 40 ms, 50 ms was the smallest limit tested that let all 10,000 approaches reach 1 m from the edge. There were 377 false stops and zero falls. Limits from 60 to 100 ms gave the same result at that delay.

Source data: [PhysioNet tremordb 1.0.0](https://physionet.org/content/tremordb/1.0.0/) · [Licence](https://physionet.org/content/tremordb/view-license/1.0.0/)

Codelab: [A fixed rate control loop with a safety veto on QNX](codelab/markdown/fixed-rate-loop-with-veto/fixed-rate-loop-with-veto.md)

## Licence

Apache 2.0. See [LICENSE](LICENSE).
