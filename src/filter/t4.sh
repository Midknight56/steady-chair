#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
: "${CHAIR_GUEST_NAME:?Set CHAIR_GUEST_NAME to your assigned guest name}"
source scripts/lib/guest.sh
make -s build/host/chair-loop-t4
build/host/chair-loop-t4
course_status=0
python3 -B -m src.filter.course_t4 || course_status=$?
make -s qnx
trap guest_down EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
guest_up
guest_run 'mkdir -p /tmp/chair-t4'
guest_put build/qnx/chair-{drive,filter,input,world-stub,loop-t4,link-t4} \
    src/input/launch.sh src/filter/run-t4.sh /tmp/chair-t4/
guest_root 'cd /tmp/chair-t4 && ./chair-loop-t4 && sh ./run-t4.sh'
exit "$course_status"
