# Guard and backup brake under processor load

Build commit `4d4c7f94f1e06ab08f2faf8773e38b7dac69e321`, the commit of the newest whole gate ([gate record](gate-20261203-134030.md)). All five runs used the same seeded paths, headings and forward requests on one test machine. Each run split its approaches evenly between a stair and a kerb.

```bash
source ~/qnx800/qnxsdp-env.sh
CHAIR_GUEST_NAME=steady-chair-g5-503 timeout -k 30 2400 bash src/guard/t5-load-guest.sh 100
```

| Part | Priority |
| --- | ---: |
| Shell that stops the load | 45 |
| Guard in the first run | 40 |
| World, driver and drive | 30 |
| Filter and one continuous loop on each of the 2 processors | 20 |
| Guard in the second and third runs | 10 |
| Guard inside the filter loop, fourth and fifth runs | 20 |

The world and driver stand in for the room and the person. The drive stands in for a motor controller. Both test builds keep the drive at priority 30 while it handles messages from tasks at other priorities. The third build also switches off the drive's brake on missing guard renewals. Both drive builds are for this check only. The fourth and fifth runs check the guard inside the filter loop, with the drive's backup brake on and then off. Five runs take longer than three, so each guest command may run for up to 2100 s (it was 1200 s for three runs). [Message priority rules](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.sys_arch/topic/ipc_Priority_inheritance_messages.html)

Each approach starts the world and controller fresh. The guard releases the startup brake, and the driver starts the load when the wheels first move. Both loops stay active through the outcome. The world reports a fall when a wheel loses support. A stop requires still wheels across fresh readings while the driver keeps asking to move. The drive reports whether an edge stop came from the guard or the backup brake came on after the guard stopped renewing permission to move.

## Live output

```text
T5 load: guard at priority 40: 0 falls of 100, 100 stopped by the guard, 0 stopped by the drive's guard backstop
T5 load: guard at priority 10: 0 falls of 100, 0 stopped by the guard, 100 stopped by the drive's guard backstop
T5 load: guard at priority 10, backstop off (control build): 100 falls of 100, 0 stopped by the guard
T5 load: guard in filter loop at priority 20, guard backstop on: 0 falls of 100, 100 drop vetoes, 0 guard renewal brakes, 0 stale sensor vetoes, 0 expired command brakes
T5 load: guard in filter loop at priority 20, guard backstop off: 0 falls of 100, 100 drop vetoes, 0 guard renewal brakes, 0 stale sensor vetoes, 0 expired command brakes
T5 load PASS
```

At priority 10, the guard missed its renewal under load. The drive caught the missed renewal and stopped the chair. With that brake off, the guard did not stop the chair before a wheel lost support. Inside the filter loop at priority 20, the guard stopped all 100 with the backup brake on or off. This load does not starve the filter's own priority.

## Test gate row

| Row | Checks | Result | Counts | Time |
| --- | --- | --- | --- | --- |
| T5 load | Falls and stop reasons under continuous processor load | PASS | T5 load: guard at priority 40: 0 falls of 100, 100 stopped by the guard, 0 stopped by the drive's guard backstop<br>T5 load: guard at priority 10: 0 falls of 100, 0 stopped by the guard, 100 stopped by the drive's guard backstop<br>T5 load: guard at priority 10, backstop off (control build): 100 falls of 100, 0 stopped by the guard |  |

[Saved counts](../src/guard/t5-load-after.txt) · [Earlier starting check](../src/guard/t5-load-before.txt)
