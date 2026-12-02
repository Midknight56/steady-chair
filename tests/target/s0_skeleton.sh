#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
source scripts/lib/guest.sh
for bin in chair-drive chair-filter chair-input chair-world-stub read-state; do
    [[ -x build/qnx/$bin ]] || { echo "Missing build/qnx/$bin" >&2; exit 1; }
done
trap guest_down EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
guest_up
guest_run 'mkdir -p /tmp/chair'
guest_put build/qnx/{chair-drive,chair-filter,chair-input,chair-world-stub,read-state} /tmp/chair/
guest_put tests/target/run-s0.sh /tmp/chair/
guest_root 'cd /tmp/chair && sh ./run-s0.sh'
