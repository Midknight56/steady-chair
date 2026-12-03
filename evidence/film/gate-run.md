# Gate: Steady Chair (03 Dec 2026 06:26 AM)

| Row | Checks | Result | Number or last line | Time |
| --- | --- | --- | --- | --- |
| S0 | One joystick reading and an expired command | PASS | S0 PASS: one reading reached the world and the drive braked on expiry | 39 s |
| T1 | Shake reduction, step delay and limits | PASS | T1 PASS: filters and limits | 2 s |
| T2 | Equal paths on repeat runs | PASS | T2 PASS: repeat paths and world link | 5 s |
| T3 | Brake by the command deadline | PASS | T3 PASS: all drive checks | 40 s |
| T4 | Doorway contacts with each filter | PASS | T4 PASS approved settings at start and on reload. Invalid and unapproved reloads | 87 s |
| T5 | Stair and kerb approaches with the guard | PASS | T5 live: held stop after the sensor feed paused | 43 s |
| T5 load | Falls and stop reasons under continuous processor load | PASS | T5 load: guard at priority 40: 0 falls of 100, 100 stopped by the guard, 0 stopped by the drive's guard backstop<br>T5 load: guard at priority 10: 0 falls of 100, 0 stopped by the guard, 100 stopped by the drive's guard backstop<br>T5 load: guard at priority 10, backstop off (control build): 100 falls of 100, 0 stopped by the guard |  |
| T6 | Frozen sensors and lost processes | PASS | T6 PASS: guard policy held and three faults braked with the expected reasons | 245 s |
| T7 | Clinic pages and settings bounds | PASS | T7 PASS: clinic pages, settings bounds and drive snapshots | 124 s |
| T8 | Start script holds the brake until the guard runs | PASS | T8 PASS: start script holds the brake until the guard runs | 405 s |

Red: 0 of 10. Total time 1487 s.
