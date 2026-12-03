# Steady Chair guest tests

Steady Chair is a research prototype, not a medical device.

Load the QNX kit in Ubuntu. Use a guest name assigned to you.

```bash
source ~/qnx800/qnxsdp-env.sh
export CHAIR_GUEST_NAME=your-worker-1
bash tests/target/s0_skeleton.sh
bash tests/target/t6.sh
bash scripts/gate.sh
```

## S0

The launcher starts the world, drive, guard and filter. The filter accepts one
recorded sample and exits. The reader checks drive state and wheel feedback
while moving and after command expiry. The world log confirms both ticks.

The shared launcher starts the drive and guard as user 0, group 1803. It starts
the filter and input as user 1803, group 1803. Before the guard opens its device,
the test runs under the filter account. That account can open the drive through
the group and gets a permission refusal on the guard device.

## T6

The policy case uses the same launcher rules as the filter. Before the guard
opens its device, the probe checks that the filter account can open the drive
and gets a permission refusal on the guard path. With the guard running, the
probe sets its priority to 20, checks that 21 is refused, and tries to stop and
terminate the guard. Both signals must be refused and the guard must stay up.

Each brake case starts a fresh guest and waits for the simulated chair to move and
turn. The drive state must show a brake, zero speed, zero turn and zero command
lifetime. The world log must show a later zero wheel step with the same command
sequence.

| Case | How the test observes the stop | Required drive reason |
| --- | --- | --- |
| Frozen sensors | Pause the world while sending joystick samples. Read the drive brake, then resume the world to check its queued brake step. | Stale sensors |
| Filter killed | Kill the filter. Read the drive brake and the world log within the command lifetime. | Filter lost |
| Input killed | Keep sending joystick packets after killing the input. Read the drive brake and the world log within the command lifetime. | Filter lost or input lost |

The drive sees commands from the filter. Both process losses can end that same
stream, so the drive cannot tell them apart. The receipt shows the reason the
drive returned.

## Timeout margins

The longest Steady Chair controller cycle gap in
[first check C1](../../evidence/first-checks/C1.md) was 68.1 ms.

| Limit | Time | Margin against 68.1 ms |
| --- | ---: | ---: |
| Sensor age | 50 ms | 18.1 ms below |
| Guard renewal received by the drive | 100 ms | 31.9 ms above |
| Drive command lifetime in continuous mode | Up to 100 ms | 31.9 ms above at the cap |
| Wait for an input or filter message reply | 100 ms | 31.9 ms above |
| Joystick sample age in continuous mode | Up to 120 ms | 51.9 ms above at the cap |
| T6 joystick sample lifetime | 80 ms | 11.9 ms above |
| S0 command lifetime | 3000 ms | 2931.9 ms above |

The filter shortens commands to the remaining joystick lifetime. T6 uses an
80 ms sample so the test can observe the brake within the 100 ms command limit
after a process kill, even if the filter still holds the last sample. The test
checks the drive within the same limit for frozen sensors. The paused world
gets a separate two second wait after it resumes, to record the queued step.

A gap beyond the 50 ms sensor age limit can stop the chair on a clear path.
The guard brakes when sensors go stale. Motion waits for fresh data.
