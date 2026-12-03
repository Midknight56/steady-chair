# Steady Chair

Steady Chair smooths joystick shake from hand tremor and uses a separate guard to stop the chair before a stair or kerb.
<!-- 120 characters -->

## Judging criteria at a glance

**Technological Implementation.** A separate guard at higher priority can only slow or stop the chair. A plain speed cap either still let chairs fall or crawled so slowly that most never reached the edge; the guard held every stop in 10,000 approaches to a stair or kerb at full speed in the test world. [Check it](../../src/guard/t5-after.txt)

**Design.** The clinic page fits a filter from 30 seconds of recorded steering. The clinician can review the fit and approve a Room or Travel profile. [Check it](../../src/clinic/clinic.py)

**Potential Impact.** The user is a power wheelchair driver whose hand shakes. In a survey of adult power wheelchair users of one NHS service, the largest group had multiple sclerosis (28.3 percent), a disease where action tremor of the arms is common, and almost all drove with a hand joystick. Doorways and stair edges are where a shaking hand hurts, so Steady Chair pairs a tremor filter and a slower door profile with a guard that stops the chair at the edge. [Check it](../research/README.md)

**Innovation & AI Creativity.** The adaptive filter is a Fourier linear combiner, not a trained network: a bank of tones across the tremor band whose weights adjust every step to cancel the shake, placed by the peak of the user's own spectrum. It needs no training data from the user and gives the same output every time. In bench replays of drives set aside from tuning, it removed 57.08 percent of the tremor band shake at the median. [Check it](../../bench/report.md)

## In short

Film, 80 s, captions on: [watch the film](../../evidence/film/steady-chair-film.mp4)

Hand tremor can make a power wheelchair joystick hard to hold steady. Steady Chair filters the steering input. The filter follows limits approved by a clinician. A separate guard can slow or stop the chair when the sensors see a drop.

## What it does

The clinic page shows how much the steering shakes at each frequency. The clinician picks a Room or Travel profile, reviews the suggested settings and approves them. The controller loads the approved settings and rejects invalid files. [Clinic page](../../src/clinic/clinic.py) [Settings checks](../../src/filter/t4-settings-after.txt)

The film shows the chair crossing a doorway, stopping at the stairs while forward input is held, and braking with both QNX cores busy. It ends with ten passing checks. [Film checks](../../evidence/film/live-checks.txt)

## How it was built

The input process sends joystick readings to the filter through QNX messages. The filter receives the readings through a named service. [Sender](../../src/input/main.c) [Receiver](../../src/filter/main.c)

A QNX resource manager lets other programs talk to the drive through device files. A QNX timer lets the drive brake when fresh commands stop. [Drive source](../../src/drive/main.c)

The QNX scheduler gives the guard priority over the filter. The guard reads the sensors and has its own path to request a slower speed or a stop. [Guard source](../../src/guard/main.c) [Filter source](../../src/filter/main.c)

The QNX image starts the stack by itself at boot through a startup hook built with mkqnximage, with the drive braked until the guard runs. [Start hook](../../src/image/post_start.chair) [Boot check](../../tests/target/t8-after.txt)

## Challenges

The controller ran on QNX in QEMU, a virtual machine. The chair, drop and tilt sensors, and home were simulated. Steady Chair is a research prototype, not a medical device. It has never driven a physical chair or carried a person. [Test limits](../../README.md#honest-limits)

The drive watches its link to the filter. If the input process exits, the drive brakes and reports loss of that filter link. Old sensor readings can also cause a stop when there is no drop in front of the chair. [Test limits](../../README.md#honest-limits)

## What we learned

Two numbers measure different things. The 57.08 percent is tremor band shake removed from the joystick signal by the adaptive filter on 43 held out drives. The film's "about a third" is the chair's sideways wobble in an 815 mm doorway with the fixed low pass filter, from 2.171 mm to 1.380 mm. [Bench report](../../bench/report.md) [Doorway results](../../src/filter/t4-doorway-after.txt)

The product starts with the adaptive filter. On the held out drives it removed 2.42 percentage points more shake than the fixed low pass filter, its worst path error was 21.57 mm smaller, and it followed a new command sooner. The fixed low pass filter did better on doorway wobble (1.380 mm against 1.509 mm), so it stays as the other profile a clinician can choose. [Bench report](../../bench/report.md), [doorway results](../../src/filter/t4-doorway-after.txt)

Less wobble in the doorway did not lead to a meaningful drop in wall hits. The recordings measure finger motion at rest. We chose how to scale them to joystick travel. [Test limits](../../README.md#honest-limits) [Bench report](../../bench/report.md)

The replay results keep each person's recordings together. We chose the filter settings before checking the people set aside from tuning. [Bench report](../../bench/report.md) [PhysioNet tremor recordings](https://physionet.org/content/tremordb/1.0.0/) [Data licence](https://physionet.org/content/tremordb/view-license/1.0.0/)

## What is next

Run the controller and guard on a physical chair in a controlled test rig. Check how measured joystick motion relates to the tremor recordings.

## Built with

- QNX
- C
- Python
- Godot
- QEMU

## Codelab

A fixed rate control loop with a safety veto on QNX. [`codelab/markdown/fixed-rate-loop-with-veto/fixed-rate-loop-with-veto.md`](../../codelab/markdown/fixed-rate-loop-with-veto/fixed-rate-loop-with-veto.md)

## Video guide

- 0:00 The QNX controller drives the chair through the door.
- 0:12 Same shaky hand. Steadier path through the door.
- 0:15 Less shake at the wheels, not more door passes. The slower Room profile raises passes.
- 0:21 The guard stops the chair before the stairs.
- 0:33 The clinician fits and approves the settings.
- 0:57 Under load, the guard stops the chair. At lower priority, the drive takes over.
- 1:08 All ten checks pass in the recorded run.
