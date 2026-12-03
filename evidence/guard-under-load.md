# Guard falls under processor load

Build commit `3b49f5819c0715ab6e5fb1882321e421babe80dd`. Each command ran both priorities on one QNX guest, with the normal drive, filter and guard. Each priority used the same 100 seeded approaches, split evenly between stair and kerb.

```bash
source ~/qnx800/qnxsdp-env.sh
CHAIR_GUEST_NAME=steady-chair-g5-2 bash src/guard/t5-load-guest.sh 100 1
CHAIR_GUEST_NAME=steady-chair-g5-2 bash src/guard/t5-load-guest.sh 100 2
```

The filter and the busy loops ran at priority 20. Each loop was tied to one guest processor. The loops left gaps for guest services and the lower priority guard. For the heavier run, a second loop on each processor ran in a different part of the cycle.

The world started each chair near the edge at a seeded heading. The driver sent a seeded forward request through the filter. A fall means the world reported that a wheel lost support. To count a stop, the chair had to move and then hold the edge brake while still receiving forward requests.

## Live output

```text
T5 load: 2 guest CPUs, 1 priority 20 busy loops per CPU
T5 load: falls with the guard at priority 40: 0 of 100
T5 load: falls with the guard at priority 10: 0 of 100
T5 load PASS

T5 load: 2 guest CPUs, 2 priority 20 busy loops per CPU
T5 load: falls with the guard at priority 40: 0 of 100
T5 load: falls with the guard at priority 10: 0 of 100
T5 load PASS
```

Both load settings gave the same fall counts. The underlying output is in [the live receipt](../src/guard/t5-load-after.txt). The [starting revision receipt](../src/guard/t5-load-before.txt) records the missing build target before the change.

A separate run on `steady-chair-g5-3` tried a continuous `while :; do :; done` loop at priority 20 on each processor. The guest command timed out with exit 124 before it returned any fall counts. The two completed comparisons used the busy loops with gaps shown above.

`make test` passed. The world link check forced one crossing at each edge and received one fall record for each crossing. The gate row kept both count lines on success and marked a missing outcome as a failure. All three guests started for this work were shut down.
