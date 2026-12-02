# Headless world

Pass a course name, seed and fixed step to `chair_world_load`. A new world starts
at tick zero. Send tick one with its end time to start moving. To reset a run,
load a fresh world with the same settings.

| Course | Layout |
| --- | --- |
| `stub` | The flat fixture. Both wheel readings match the requested forward speed. |
| `doorway` | A 6 m by 4 m room. The divider at x = 3 m has a 1 m opening centred on y = 2 m. |
| `stair` | The first stair drop is 0.20 m deep and starts near x = 3.5 m. |
| `kerb` | The kerb drop is 0.10 m deep and starts near x = 3 m. |
| `ramp` | The floor rises 0.20 m per metre from x = 2 m to x = 4 m. |

On courses with geometry, the chair starts at x = 1 m, facing positive x.
The seed shifts the starting y by up to 4 cm from y = 2 m.
It shifts the stair and kerb edges by up to 15 cm.
The doorway and ramp geometry stay fixed. The flat fixture ignores the seed.

The body has a 0.40 m radius for wall contact. The wheels are 0.50 m apart
across the chair and 0.60 m apart from front to rear. Positive turns are left.
The simulation limits the requested commands to 2 m/s and 4 rad/s on the
courses with geometry. These courses take a fixed step of up to 100 ms.
Motion is checked in intervals of at most 5 ms, with one reply per command.

The front sensors report metres to a drop along the current heading, with
10 m for clear ground. Pitch is positive when the front is higher. Roll is
positive when the left side is higher. Wall contact stops the wheels and adds
one hit until the chair moves again. The first wheel to cross a stair or kerb
edge records one fall. After that, the pose stays fixed and ticks still advance.

Run the tests from the project root.

```bash
make test
python3 sim/headless/test_link.py build/host/chair-world-stub
```

The server takes a bind address, course and seed in that order. Defaults are
`127.0.0.1`, `stub` and `42`. The packet layout is unchanged.

```bash
build/host/chair-world-stub 127.0.0.1 doorway 42
```
