#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
: "${CHAIR_GUEST_NAME:?Set CHAIR_GUEST_NAME to your assigned guest name}"
source scripts/lib/guest.sh
for bin in chair-drive chair-filter chair-input chair-world-stub read-state drive-t3; do
    [[ -x build/qnx/$bin ]] || { echo "Missing build/qnx/$bin" >&2; exit 1; }
done
trap guest_down EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
guest_up
guest_run 'mkdir -p /tmp/chair-s0-guard'
guest_put build/qnx/{chair-drive,chair-filter,chair-input,chair-world-stub,read-state,drive-t3} /tmp/chair-s0-guard/
guest_put tests/target/run-s0.sh src/drive/s0-drive.sh /tmp/chair-s0-guard/
guest_root 'cd /tmp/chair-s0-guard && mv chair-drive chair-drive-real && cp s0-drive.sh chair-drive && chmod +x chair-drive && sh ./run-s0.sh'
