#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
: "${CHAIR_GUEST_NAME:?Set CHAIR_GUEST_NAME to your worker name and a numeric suffix}"
trials=${1:-100}
loops=${2:-1}
if [[ ! $trials =~ ^[1-9][0-9]{0,2}$ || ! $loops =~ ^[12]$ ]] || (( trials % 2 )); then
    echo 'Usage: t5-load-guest.sh [even approach count] [1 or 2 loops per CPU]' >&2
    exit 2
fi

source scripts/lib/guest.sh
trap guest_down EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
export QVM_TIMEOUT=660
if [[ ! ${QVM_MAX:-} =~ ^[0-9]+$ ]] || (( QVM_MAX > 12 )); then
    export QVM_MAX=12
fi

make -s build/qnx/{chair-guard,chair-guard-load,chair-filter,chair-drive,chair-world-stub}
while (( $(qvm list | awk '$2 == "active" {n++} END {print n+0}') >= QVM_MAX )); do
    echo 'Waiting for a guest slot' >&2
    sleep 30
done
guest_up
dir=/tmp/chair-guard-t5-load
guest_run "mkdir -p $dir"
guest_put build/qnx/{chair-guard,chair-guard-load,chair-filter,chair-drive,chair-world-stub} \
    src/guard/run-t5-load.sh "$dir"
guest_root "cd $dir && on -p 30r sh run-t5-load.sh $trials $loops"
