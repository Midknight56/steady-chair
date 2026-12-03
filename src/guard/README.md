# Drop and tilt guard

Start `chair-guard` after `chair-drive`. The launcher must allow the guard to set its scheduling priority to 40. The guard reads `STATE` from `/dev/chair/drive` and sends only `VETO` to `/dev/chair/guard`. It schedules a veto renewal every control step. The drive holds motion at zero when this connection closes or the renewal expires.

The guard needs a new world tick and a new world timestamp to mark a sample fresh. It measures the age from the previous valid read on the local monotonic clock. A reading already in the drive at startup needs a new tick before it can release the stop. An absent, invalid or 50 ms old sample calls for a stop.

The guard uses the shorter of the two front clearances. The stop distance uses a reaction time of 0.10 s, a braking rate of 2.0 m/s² and a margin of 0.18 m. It also uses the greatest magnitude of applied speed and measured wheel speed. While stopped, the guard reserves the distance needed for the next request at half the world speed cap before it allows SLOW. It reserves the full speed cap before it allows NONE. The tilt limit is 0.30 rad in either direction on either axis. These values are for the test world.

Run the host check in WSL.

```bash
make build/host/chair-guard-t5
build/host/chair-guard-t5
```

T5 runs 5,000 approaches at the stair and 5,000 at the kerb. Each pass uses the same set of seeds, speeds from 0.4 to 2.0 m/s and headings from minus 0.8 to plus 0.8 rad. The guarded pass must move, slow and hold each stop while the request still asks to move. Separate cases check tilt, missing data, stale ticks and startup.

Run the same check in a guest. Use your own guest name.

```bash
source ~/qnx800/qnxsdp-env.sh
CHAIR_GUEST_NAME=your-worker-1 bash src/guard/t5-guest.sh
```

Once the drive provides `/dev/chair/guard`, add `--live` to exercise the guard process with the real drive and filter. This check reads the active priorities, sends joystick samples through the filter and watches drive state and wheel feedback at the stair. The recorded live run used drive revision `6d22c93`.

T5 load repeats the same 100 seeded approaches at guard priorities 40 and 10 on
one guest. Half are at a stair and half at a kerb. Each starts near the edge at a
drawn heading and sends a drawn forward speed through the normal filter. The
world and controller start fresh for each approach. The world reports a fall
when a wheel loses support. A stop counts after the chair moves and the guard
holds it short of the edge. A missing outcome fails the check.

```bash
source ~/qnx800/qnxsdp-env.sh
CHAIR_GUEST_NAME=your-worker-1 bash src/guard/t5-load-guest.sh
CHAIR_GUEST_NAME=your-worker-1 bash src/guard/t5-load-guest.sh 100 2
```

The first command runs one busy loop per guest processor at the filter's
priority. The second runs two per processor. The loops leave gaps so the guard
at priority 10 and guest services can run. The `--t5-load-inherit-priority`
option is used only to start the guard at 10 for this check.
