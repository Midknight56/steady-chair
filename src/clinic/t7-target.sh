#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
: "${CHAIR_GUEST_NAME:?Set CHAIR_GUEST_NAME to your assigned guest name}"
source scripts/lib/guest.sh
make -s build/qnx/chair-{clinic-state,drive,filter,input,link-t4,world-stub}
trap guest_down EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
guest_up
guest_run 'mkdir -p /tmp/chair-clinic'
guest_put build/qnx/chair-{clinic-state,drive,filter,input,link-t4,world-stub} \
    src/input/launch.sh src/clinic/t7-state.sh /tmp/chair-clinic/
record=$(guest_root 'cd /tmp/chair-clinic && sh t7-state.sh')
python3 -B - "$record" <<'PY'
import json
import sys

moving, braked = map(json.loads, sys.argv[1].splitlines())
assert moving["seq"] == braked["seq"] == 37
assert moving["speed_mps"] == moving["left_mps"] == moving["right_mps"] == 0.5
assert braked["speed_mps"] == braked["left_mps"] == braked["right_mps"] == 0
assert moving["braked"] == 0 and braked["braked"] == 1
assert moving["sensor_tick"] == 1 and braked["sensor_tick"] == 2
print("T7 target PASS: read moving and braked controller snapshots")
PY
guest_down
