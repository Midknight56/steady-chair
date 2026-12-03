#!/usr/bin/env bash
cd "$(dirname "$0")/.." || exit 1
source scripts/lib/gate-lib.sh
# Each guest test needs a test machine name. One name for the whole gate; each test starts and stops its own.
export CHAIR_GUEST_NAME="${CHAIR_GUEST_NAME:-chair-gate}"
gate_begin "Steady Chair"
gate_case S0 "One joystick reading and an expired command" bash tests/target/s0_skeleton.sh
gate_case T1 "Shake reduction, step delay and limits" bash -ec '
    make -s build/host/{filter-check,limits-check}
    build/host/filter-check
    build/host/limits-check
    echo "T1 PASS: filters and limits"'
gate_case T2 "Equal paths on repeat runs" bash -ec '
    make -s build/host/{chair-world-t2,chair-world-stub}
    build/host/chair-world-t2
    python3 -B sim/headless/test_link.py build/host/chair-world-stub
    echo "T2 PASS: repeat paths and world link"'
gate_case T3 "Brake by the command deadline" bash -ec '
    make -s build/qnx/{chair-drive,drive-t3}
    bash src/drive/t3.sh'
gate_case T4 "Doorway contacts with each filter" bash src/filter/t4.sh
gate_case T5 "Stair and kerb approaches with the guard" bash src/guard/t5-guest.sh --live
gate_case "T5 load" "Falls and stop reasons under continuous processor load" --counts \
    env CHAIR_GUEST_NAME="${CHAIR_T5_GUEST_NAME:-steady-chair-g5-$$}" \
    timeout -k 30 2400 bash src/guard/t5-load-guest.sh
gate_case T6 "Frozen sensors and lost processes" bash tests/target/t6.sh
if [[ -f src/clinic/t7-target.sh ]]; then
    gate_case T7 "Clinic pages and settings bounds" bash -ec '
        make -s t7
        bash src/clinic/t7-target.sh
        echo "T7 PASS: clinic pages, settings bounds and drive snapshots"'
else
    gate_todo T7 "Clinic pages and settings bounds"
fi
gate_case T8 "Brake holds from boot until the guard runs" timeout -k 30 1200 bash tests/target/t8.sh
gate_end
