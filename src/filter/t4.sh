#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
: "${CHAIR_GUEST_NAME:?Set CHAIR_GUEST_NAME to your assigned guest name}"
source scripts/lib/guest.sh
make -s build/host/chair-loop-t4
build/host/chair-loop-t4
python3 -B -m unittest src.filter.test_course
course_status=0
python3 -B -m src.filter.course_t4 || course_status=$?
make -s qnx
settings_dir=$(mktemp -d)
cleanup() {
    guest_down
    rm -f -- "$settings_dir/room.json" "$settings_dir/travel.json"
    rmdir -- "$settings_dir"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
python3 -B - "$settings_dir" <<'PY'
from pathlib import Path
import sys

from src.clinic.clinic import Proposals

model_output = ('{"kind": 1, "low_pass_hz": 3.0, "tremor_min_hz": 4.0, '
                '"tremor_max_hz": 8.0, "adaptation_gain": 0.8}')
for profile in ("room", "travel"):
    proposals = Proposals(Path(sys.argv[1]) / f"{profile}.json")
    proposal = proposals.propose(profile, (), predict=lambda _: model_output)
    proposals.approve(proposal.revision)
PY
guest_up
guest_run 'mkdir -p /tmp/chair-t4'
guest_put build/qnx/chair-{drive,filter,input,world-stub,loop-t4,link-t4} \
    src/input/launch.sh src/filter/run-t4.sh "$settings_dir/"{room,travel}.json /tmp/chair-t4/
guest_root 'cd /tmp/chair-t4 && ./chair-loop-t4 && sh ./run-t4.sh'
exit "$course_status"
