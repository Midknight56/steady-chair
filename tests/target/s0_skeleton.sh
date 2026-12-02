#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
source scripts/lib/guest.sh
bins=(chair-drive chair-guard chair-filter chair-input chair-world-stub read-state chair-fault-t6)
make -s "${bins[@]/#/build/qnx/}"
trap guest_down EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
guest_up
guest_run 'mkdir -p /tmp/chair'
guest_put "${bins[@]/#/build/qnx/}" src/input/launch.sh tests/target/run-s0.sh /tmp/chair/
guest_root 'cd /tmp/chair && sh ./run-s0.sh'
