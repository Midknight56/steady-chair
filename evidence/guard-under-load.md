# Guard and backup brake under processor load

Build commit `3b0306f48415943bd233db248d6845f8d7c077f2`. All three runs used the same seeded paths, headings and forward requests on one test machine. Each run split its approaches evenly between a stair and a kerb.

```bash
source ~/qnx800/qnxsdp-env.sh
CHAIR_GUEST_NAME=steady-chair-g5-503 timeout -k 30 1200 bash src/guard/t5-load-guest.sh 100
```

| Part | Priority |
| --- | ---: |
| Shell that stops the load | 45 |
| Guard in the first run | 40 |
| World, driver and drive | 30 |
| Filter and one continuous loop on each of the 2 processors | 20 |
| Guard in the second and third runs | 10 |

The world and driver stand in for the room and the person. The drive stands in for a motor controller. Both test builds keep the drive at priority 30 while it handles messages from tasks at other priorities. The third build also switches off the drive's brake on missing guard renewals. Both drive builds are for this check only. [Message priority rules](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.sys_arch/topic/ipc_Priority_inheritance_messages.html)

Each approach starts the world and controller fresh. The guard releases the startup brake, and the driver starts the load when the wheels first move. Both loops stay active through the outcome. The world reports a fall when a wheel loses support. A stop requires still wheels across fresh readings while the driver keeps asking to move. The drive reports whether an edge stop came from the guard or the backup brake came on after the guard stopped renewing permission to move.

## Live output

```text
T5 load: guard at priority 40: 0 falls of 100, 100 stopped by the guard, 0 stopped by the drive's guard backstop
T5 load: guard at priority 10: 0 falls of 100, 0 stopped by the guard, 100 stopped by the drive's guard backstop
T5 load: guard at priority 10, backstop off (control build): 100 falls of 100, 0 stopped by the guard
T5 load PASS
```

At priority 10, the guard missed its renewal under load. The drive caught the missed renewal and stopped the chair. With that brake off, the guard did not stop the chair before a wheel lost support.

## Test gate row

| Row | Checks | Result | Counts | Time |
| --- | --- | --- | --- | --- |
| T5 load | Falls and stop reasons under continuous processor load | PASS | T5 load: guard at priority 40: 0 falls of 100, 100 stopped by the guard, 0 stopped by the drive's guard backstop<br>T5 load: guard at priority 10: 0 falls of 100, 0 stopped by the guard, 100 stopped by the drive's guard backstop<br>T5 load: guard at priority 10, backstop off (control build): 100 falls of 100, 0 stopped by the guard |  |

[Saved counts](../src/guard/t5-load-after.txt) · [Earlier starting check](../src/guard/t5-load-before.txt)
