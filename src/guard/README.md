# Drop and tilt guard

Start `chair-guard` after `chair-drive`. The launcher must allow the guard to set its scheduling priority to 40. The guard reads `STATE` from `/dev/chair/drive` and sends only `VETO` to `/dev/chair/guard`. It schedules a veto renewal every control step. The drive holds motion at zero when this connection closes or the renewal expires.

The guard needs a new world tick and a new world timestamp to mark a sample fresh. It measures the age from the previous valid read on the local monotonic clock. A reading already in the drive at startup needs a new tick before it can release the stop. An absent, invalid or 50 ms old sample calls for a stop.

The guard uses the shorter of the two front clearances. The stop distance uses a reaction time of 0.10 s, a braking rate of 1.66 m/s² and a margin of 0.18 m. It also uses the greatest magnitude of applied speed and measured wheel speed. While stopped, the guard reserves the distance needed for the next request at half the world speed cap before it allows SLOW. It reserves the full speed cap before it allows NONE. The tilt limit is 0.30 rad in either direction on either axis. These values are for the test world.

Run the host check in WSL.

```bash
make build/host/chair-guard-t5
build/host/chair-guard-t5
```

T5 runs 5,000 approaches at the stair and 5,000 at the kerb. Each pass uses the same set of seeds, speeds from 0.4 to 2.0 m/s and headings from minus 0.8 to plus 0.8 rad. Both guard setups must move, slow and hold each stop while the request still asks to move. The other comparisons are the unguarded chair, fixed caps and a zone that slows the chair without stopping it. Separate cases check tilt, missing data, stale ticks and startup. See the [comparison plan](baselines.md) and [results](t5-after.txt).

Run the same check in a guest. Use your own guest name.

```bash
source ~/qnx800/qnxsdp-env.sh
CHAIR_GUEST_NAME=your-worker-1 bash src/guard/t5-guest.sh
```

Once the drive provides `/dev/chair/guard`, add `--live` to exercise the guard process with the real drive and filter. This check reads the active priorities, sends joystick samples through the filter and watches drive state and wheel feedback at the stair. The recorded live run used drive revision `6d22c93`.

T5 load repeats the same 100 seeded approaches in five runs on one test machine.
Half are at a stair and half at a kerb. Each starts near the edge at a drawn
heading and sends a drawn forward speed through the normal filter. Each processor
runs one continuous loop at priority 20 once the wheels start moving. The world,
the driver and drive run at 30. The shell that stops the loops runs at 45.

The first two runs use guard priorities 40 and 10. The third uses priority 10
and a test build of the drive with the guard renewal check switched off. The
last two run the same guard logic at priority 20 in the filter loop, with and
without the renewal check. Only the test filter gets permission to send vetoes.
The test counts falls and records which part stopped the chair. Each approach
starts within 1 m of the edge. A missing outcome fails the check.

```bash
source ~/qnx800/qnxsdp-env.sh
CHAIR_GUEST_NAME=steady-chair-g5-1 timeout -k 30 1200 bash src/guard/t5-load-guest.sh 100
```

See [the test setup and results](../../evidence/guard-under-load.md).
