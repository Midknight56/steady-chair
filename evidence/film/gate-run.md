# Gate: Steady Chair (03 Dec 2026 08:28 AM)

File stamp: 20261203-082800 (date and time of the summary).
Fresh clone of commit 70cda77ffda600729e8b18cf287cda11a455c86b, run with `bash scripts/gate.sh` on QNX 8.0 under QEMU. This is the newest whole gate run.

| Row | Checks | Result | Number or last line | Time |
| --- | --- | --- | --- | --- |
| S0 | One joystick reading and an expired command | PASS | S0 PASS: one reading reached the world and the drive braked on expiry | 33 s |
| T1 | Shake reduction, step delay and limits | PASS | T1 PASS: filters and limits | 0 s |
| T2 | Equal paths on repeat runs | PASS | T2 PASS: repeat paths and world link | 1 s |
| T3 | Brake by the command deadline | PASS | T3 PASS: all drive checks | 29 s |
| T4 | Doorway contacts with each filter | PASS | T4 PASS approved settings at start and on reload. Invalid and unapproved reloads | 80 s |
| T5 | Stair and kerb approaches with the guard | PASS | T5 live: held stop after the sensor feed paused | 36 s |
| T5 load | Falls and stop reasons under continuous processor load | PASS | T5 load: guard at priority 40: 0 falls of 100, 100 stopped by the guard, 0 stopped by the drive's guard backstop<br>T5 load: guard at priority 10: 0 falls of 100, 0 stopped by the guard, 100 stopped by the drive's guard backstop<br>T5 load: guard at priority 10, backstop off (control build): 100 falls of 100, 0 stopped by the guard |  |
| T6 | Frozen sensors and lost processes | PASS | T6 PASS: guard policy held and three faults braked with the expected reasons | 123 s |
| T7 | Clinic pages and settings bounds | PASS | T7 PASS: clinic pages, settings bounds and drive snapshots | 33 s |
| T8 | Brake holds from boot until the guard runs | PASS | T8 PASS: base started by the image at boot, brake held until guard ran | 27 s |

Red: 0 of 10. Total time 852 s.
