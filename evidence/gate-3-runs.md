# Whole gate, three runs at 6923c1e

Each run starts from a fresh clone of the same commit, builds, and runs every row on fresh QNX machines.
Times are for our own program under QEMU on a shared PC; they are not a measure of QNX.

| Run | Commit | Started | QNX machines up | Rows passed | Failed row |
| --- | --- | --- | --- | --- | --- |
| 1 | 6923c1e | 03 Dec 2026 04:28 AM | 8 | 10 of 10 | none |
| 2 | 6923c1e | 03 Dec 2026 04:49 AM | 10 | 10 of 10 | none |
| 3 | 6923c1e | 03 Dec 2026 05:05 AM | 11 | 10 of 10 | none |

3 of 3 runs passed every row.

## Run 1

Commit 6923c1e97eec60b333022e1c80c88430e4ac5d14, 03 Dec 2026 04:28 AM, 8 QNX machines up on the PC at the start.

| Row | Checks | Result | Number or last line | Time |
| --- | --- | --- | --- | --- |
| S0 | One joystick reading and an expired command | PASS | S0 PASS: one reading reached the world and the drive braked on expiry | 52 s |
| T1 | Shake reduction, step delay and limits | PASS | T1 PASS: filters and limits | 0 s |
| T2 | Equal paths on repeat runs | PASS | T2 PASS: repeat paths and world link | 1 s |
| T3 | Brake by the command deadline | PASS | T3 PASS: all drive checks | 69 s |
| T4 | Doorway contacts with each filter | PASS | T4 PASS approved settings at start and on reload. Invalid and unapproved reloads | 102 s |
| T5 | Stair and kerb approaches with the guard | PASS | T5 live: held stop after the sensor feed paused | 56 s |
| T5 load | Falls and stop reasons under continuous processor load | PASS | T5 load: guard at priority 40: 0 falls of 100, 100 stopped by the guard, 0 stopped by the drive's guard backstop<br>T5 load: guard at priority 10: 0 falls of 100, 0 stopped by the guard, 100 stopped by the drive's guard backstop<br>T5 load: guard at priority 10, backstop off (control build): 100 falls of 100, 0 stopped by the guard |  |
| T6 | Frozen sensors and lost processes | PASS | T6 PASS: guard policy held and three faults braked with the expected reasons | 205 s |
| T7 | Clinic pages and settings bounds | PASS | T7 PASS: clinic pages, settings bounds and drive snapshots | 56 s |
| T8 | Start script holds the brake until the guard runs | PASS | T8 PASS: start script holds the brake until the guard runs | 62 s |

Exit code 0.

## Run 2

Commit 6923c1e97eec60b333022e1c80c88430e4ac5d14, 03 Dec 2026 04:49 AM, 10 QNX machines up on the PC at the start.

| Row | Checks | Result | Number or last line | Time |
| --- | --- | --- | --- | --- |
| S0 | One joystick reading and an expired command | PASS | S0 PASS: one reading reached the world and the drive braked on expiry | 43 s |
| T1 | Shake reduction, step delay and limits | PASS | T1 PASS: filters and limits | 0 s |
| T2 | Equal paths on repeat runs | PASS | T2 PASS: repeat paths and world link | 1 s |
| T3 | Brake by the command deadline | PASS | T3 PASS: all drive checks | 30 s |
| T4 | Doorway contacts with each filter | PASS | T4 PASS approved settings at start and on reload. Invalid and unapproved reloads | 83 s |
| T5 | Stair and kerb approaches with the guard | PASS | T5 live: held stop after the sensor feed paused | 47 s |
| T5 load | Falls and stop reasons under continuous processor load | PASS | T5 load: guard at priority 40: 0 falls of 100, 100 stopped by the guard, 0 stopped by the drive's guard backstop<br>T5 load: guard at priority 10: 0 falls of 100, 0 stopped by the guard, 100 stopped by the drive's guard backstop<br>T5 load: guard at priority 10, backstop off (control build): 100 falls of 100, 0 stopped by the guard |  |
| T6 | Frozen sensors and lost processes | PASS | T6 PASS: guard policy held and three faults braked with the expected reasons | 154 s |
| T7 | Clinic pages and settings bounds | PASS | T7 PASS: clinic pages, settings bounds and drive snapshots | 37 s |
| T8 | Start script holds the brake until the guard runs | PASS | T8 PASS: start script holds the brake until the guard runs | 36 s |

Exit code 0.

## Run 3

Commit 6923c1e97eec60b333022e1c80c88430e4ac5d14, 03 Dec 2026 05:05 AM, 11 QNX machines up on the PC at the start.

| Row | Checks | Result | Number or last line | Time |
| --- | --- | --- | --- | --- |
| S0 | One joystick reading and an expired command | PASS | S0 PASS: one reading reached the world and the drive braked on expiry | 47 s |
| T1 | Shake reduction, step delay and limits | PASS | T1 PASS: filters and limits | 0 s |
| T2 | Equal paths on repeat runs | PASS | T2 PASS: repeat paths and world link | 1 s |
| T3 | Brake by the command deadline | PASS | T3 PASS: all drive checks | 29 s |
| T4 | Doorway contacts with each filter | PASS | T4 PASS approved settings at start and on reload. Invalid and unapproved reloads | 84 s |
| T5 | Stair and kerb approaches with the guard | PASS | T5 live: held stop after the sensor feed paused | 43 s |
| T5 load | Falls and stop reasons under continuous processor load | PASS | T5 load: guard at priority 40: 0 falls of 100, 100 stopped by the guard, 0 stopped by the drive's guard backstop<br>T5 load: guard at priority 10: 0 falls of 100, 0 stopped by the guard, 100 stopped by the drive's guard backstop<br>T5 load: guard at priority 10, backstop off (control build): 100 falls of 100, 0 stopped by the guard |  |
| T6 | Frozen sensors and lost processes | PASS | T6 PASS: guard policy held and three faults braked with the expected reasons | 145 s |
| T7 | Clinic pages and settings bounds | PASS | T7 PASS: clinic pages, settings bounds and drive snapshots | 33 s |
| T8 | Start script holds the brake until the guard runs | PASS | T8 PASS: start script holds the brake until the guard runs | 35 s |

Exit code 0.

## What changed between the two sets

The earlier set at ea306f3 passed 2 of 3: run 1 failed T4's live speed check (`drive reached the approved speed cap`). The drive never went above the approved cap, but the 600 reading replay (3 s) ended before the drive reached the cap on a busy PC. The same check had flaked once before. In 6923c1e each replay is 1200 readings (6 s), so the drive has time to reach the cap; the check that the speed never passes the cap is unchanged ([the check](../src/filter/link_test.c)). Another lane stopped some processes by name on this PC that night; the earlier run 1 may have overlapped that, but its T4 line is a measured speed result, not a stopped process, so it is kept as a fail.

## Earlier set at ea306f3

Each run starts from a fresh clone of the same commit, builds, and runs every row on fresh QNX machines.
Times are for our own program under QEMU on a shared PC; they are not a measure of QNX.

| Run | Commit | Started | QNX machines up | Rows passed | Failed row |
| --- | --- | --- | --- | --- | --- |
| 1 | ea306f3 | 03 Dec 2026 03:30 AM | 8 | 9 of 10 | T4 |
| 2 | ea306f3 | 03 Dec 2026 03:46 AM | 13 | 10 of 10 | none |
| 3 | ea306f3 | 03 Dec 2026 04:09 AM | 10 | 10 of 10 | none |

2 of 3 runs passed every row.

### Earlier run 1

Commit ea306f314f51b463f41785ff469c41f85d77fe15, 03 Dec 2026 03:30 AM, 8 QNX machines up on the PC at the start.

| Row | Checks | Result | Number or last line | Time |
| --- | --- | --- | --- | --- |
| S0 | One joystick reading and an expired command | PASS | S0 PASS: one reading reached the world and the drive braked on expiry | 36 s |
| T1 | Shake reduction, step delay and limits | PASS | T1 PASS: filters and limits | 0 s |
| T2 | Equal paths on repeat runs | PASS | T2 PASS: repeat paths and world link | 1 s |
| T3 | Brake by the command deadline | PASS | T3 PASS: all drive checks | 32 s |
| T4 | Doorway contacts with each filter | FAIL (1) | T4 FAIL drive reached the approved speed cap | 67 s |
| T5 | Stair and kerb approaches with the guard | PASS | T5 live: held stop after the sensor feed paused | 50 s |
| T5 load | Falls and stop reasons under continuous processor load | PASS | T5 load: guard at priority 40: 0 falls of 100, 100 stopped by the guard, 0 stopped by the drive's guard backstop<br>T5 load: guard at priority 10: 0 falls of 100, 0 stopped by the guard, 100 stopped by the drive's guard backstop<br>T5 load: guard at priority 10, backstop off (control build): 100 falls of 100, 0 stopped by the guard |  |
| T6 | Frozen sensors and lost processes | PASS | T6 PASS: guard policy held and three faults braked with the expected reasons | 153 s |
| T7 | Clinic pages and settings bounds | PASS | T7 PASS: clinic pages, settings bounds and drive snapshots | 35 s |
| T8 | Start script holds the brake until the guard runs | PASS | T8 PASS: start script holds the brake until the guard runs | 40 s |

Exit code 1.

### Earlier run 2

Commit ea306f314f51b463f41785ff469c41f85d77fe15, 03 Dec 2026 03:46 AM, 13 QNX machines up on the PC at the start.

| Row | Checks | Result | Number or last line | Time |
| --- | --- | --- | --- | --- |
| S0 | One joystick reading and an expired command | PASS | S0 PASS: one reading reached the world and the drive braked on expiry | 45 s |
| T1 | Shake reduction, step delay and limits | PASS | T1 PASS: filters and limits | 0 s |
| T2 | Equal paths on repeat runs | PASS | T2 PASS: repeat paths and world link | 1 s |
| T3 | Brake by the command deadline | PASS | T3 PASS: all drive checks | 33 s |
| T4 | Doorway contacts with each filter | PASS | T4 PASS approved settings at start and on reload. Invalid and unapproved reloads | 77 s |
| T5 | Stair and kerb approaches with the guard | PASS | T5 live: held stop after the sensor feed paused | 38 s |
| T5 load | Falls and stop reasons under continuous processor load | PASS | T5 load: guard at priority 40: 0 falls of 100, 100 stopped by the guard, 0 stopped by the drive's guard backstop<br>T5 load: guard at priority 10: 0 falls of 100, 0 stopped by the guard, 100 stopped by the drive's guard backstop<br>T5 load: guard at priority 10, backstop off (control build): 100 falls of 100, 0 stopped by the guard |  |
| T6 | Frozen sensors and lost processes | PASS | T6 PASS: guard policy held and three faults braked with the expected reasons | 138 s |
| T7 | Clinic pages and settings bounds | PASS | T7 PASS: clinic pages, settings bounds and drive snapshots | 37 s |
| T8 | Start script holds the brake until the guard runs | PASS | T8 PASS: start script holds the brake until the guard runs | 39 s |

Exit code 0.

### Earlier run 3

Commit ea306f314f51b463f41785ff469c41f85d77fe15, 03 Dec 2026 04:09 AM, 10 QNX machines up on the PC at the start.

| Row | Checks | Result | Number or last line | Time |
| --- | --- | --- | --- | --- |
| S0 | One joystick reading and an expired command | PASS | S0 PASS: one reading reached the world and the drive braked on expiry | 34 s |
| T1 | Shake reduction, step delay and limits | PASS | T1 PASS: filters and limits | 0 s |
| T2 | Equal paths on repeat runs | PASS | T2 PASS: repeat paths and world link | 1 s |
| T3 | Brake by the command deadline | PASS | T3 PASS: all drive checks | 29 s |
| T4 | Doorway contacts with each filter | PASS | T4 PASS approved settings at start and on reload. Invalid and unapproved reloads | 78 s |
| T5 | Stair and kerb approaches with the guard | PASS | T5 live: held stop after the sensor feed paused | 38 s |
| T5 load | Falls and stop reasons under continuous processor load | PASS | T5 load: guard at priority 40: 0 falls of 100, 100 stopped by the guard, 0 stopped by the drive's guard backstop<br>T5 load: guard at priority 10: 0 falls of 100, 0 stopped by the guard, 100 stopped by the drive's guard backstop<br>T5 load: guard at priority 10, backstop off (control build): 100 falls of 100, 0 stopped by the guard |  |
| T6 | Frozen sensors and lost processes | PASS | T6 PASS: guard policy held and three faults braked with the expected reasons | 137 s |
| T7 | Clinic pages and settings bounds | PASS | T7 PASS: clinic pages, settings bounds and drive snapshots | 35 s |
| T8 | Start script holds the brake until the guard runs | PASS | T8 PASS: start script holds the brake until the guard runs | 36 s |

Exit code 0.
