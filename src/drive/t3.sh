#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
: "${CHAIR_GUEST_NAME:?Set CHAIR_GUEST_NAME to your assigned guest name}"
source scripts/lib/guest.sh
for bin in chair-drive drive-t3; do
    [[ -x build/qnx/$bin ]] || { echo "Missing build/qnx/$bin" >&2; exit 1; }
done
trap guest_down EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
guest_up
guest_run 'mkdir -p /tmp/chair-t3'
guest_put build/qnx/{chair-drive,drive-t3} /tmp/chair-t3/
guest_put src/drive/run-t3.sh /tmp/chair-t3/
if report=$(guest_root 'cd /tmp/chair-t3 && sh ./run-t3.sh' 2>&1); then
    printf '%s\n' "$report"
    grep -Fxq 'T3 PASS: all drive checks' <<<"$report"
else
    printf '%s\n' "$report" >&2
    exit 1
fi
