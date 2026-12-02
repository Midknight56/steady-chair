#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
: "${CHAIR_GUEST_NAME:?Set CHAIR_GUEST_NAME to your worker name and a numeric suffix}"
source scripts/lib/guest.sh
trap guest_down EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

make -s build/qnx/chair-guard-t5
if [[ ${1:-} == --live ]]; then
    make -s build/qnx/chair-guard build/qnx/chair-guard-live build/qnx/chair-filter \
        build/qnx/chair-world-stub
    if [[ ! ${CHAIR_GUARD_TEST_DRIVE:-} ]]; then
        make -s build/qnx/chair-drive
    fi
    drive=${CHAIR_GUARD_TEST_DRIVE:-build/qnx/chair-drive}
fi

guest_up
guest_put build/qnx/chair-guard-t5 /tmp
guest_run /tmp/chair-guard-t5

if [[ ${1:-} == --live ]]; then
    guest_run 'mkdir -p /tmp/chair-guard-t5-live'
    guest_put "$drive" build/qnx/chair-guard build/qnx/chair-guard-live \
        build/qnx/chair-filter build/qnx/chair-world-stub src/guard/run-t5-live.sh \
        /tmp/chair-guard-t5-live
    guest_root 'cd /tmp/chair-guard-t5-live && sh run-t5-live.sh'
fi
