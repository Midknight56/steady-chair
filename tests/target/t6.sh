#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
if (( $# == 1 )); then
    export CHAIR_GUEST_NAME=$1
elif (( $# > 1 )); then
    echo 'Usage: t6.sh [guest-name]' >&2
    exit 2
fi
: "${CHAIR_GUEST_NAME:?Set CHAIR_GUEST_NAME to your worker name and a numeric suffix}"
source scripts/lib/guest.sh
trap guest_down EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

bins=(chair-drive chair-filter chair-input chair-guard chair-world-stub chair-fault-t6)
make -s "${bins[@]/#/build/qnx/}"

result=0
for fault in policy sensors filter input; do
    guest_up
    guest_run 'mkdir -p /tmp/chair-t6'
    guest_put "${bins[@]/#/build/qnx/}" src/input/launch.sh tests/target/run-t6.sh /tmp/chair-t6/
    if report=$(guest_root "cd /tmp/chair-t6 && sh ./run-t6.sh $fault" 2>&1); then
        grep -q "^T6 $fault PASS:" <<<"$report" || result=1
    else
        result=1
    fi
    guest_down
    if [[ $fault == policy && -n ${CHAIR_FILM_POLICY_TRACE:-} ]]; then
        printf '%s\n' "$report" >"$CHAIR_FILM_POLICY_TRACE"
    fi
    printf '%s\n' "$report"
done
if (( result != 0 )); then
    echo 'T6 FAIL: at least one policy or fault check did not pass'
    exit "$result"
fi
echo 'T6 PASS: guard policy held and three faults braked with the expected reasons'
