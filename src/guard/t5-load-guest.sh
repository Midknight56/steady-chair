#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
: "${CHAIR_GUEST_NAME:?Set CHAIR_GUEST_NAME to steady-chair-g5-<N> or your assigned guest name}"
trials=${1:-100}
if [[ ! $CHAIR_GUEST_NAME =~ ^steady-chair-g(5|11|15)-[0-9]+$ ]]; then
    echo 'Guest name must use steady-chair-g5-, steady-chair-g11- or steady-chair-g15- and a numeric suffix' >&2
    exit 2
fi
if [[ ! $trials =~ ^[1-9][0-9]{0,2}$ ]] || (( trials % 2 || $# > 1 )); then
    echo 'Usage: t5-load-guest.sh [even approach count]' >&2
    exit 2
fi

source scripts/lib/guest.sh
# Five arms of 100 approaches under load: 1200 s was enough for three arms, not five, on a shared PC.
export CHAIR_GUEST_BACKEND=qvm QVM_TIMEOUT=2100
if [[ ! ${QVM_MAX:-} =~ ^[1-9][0-9]?$ ]] || (( QVM_MAX > 12 )); then
    export QVM_MAX=12
fi

bins=(build/qnx/{chair-guard,chair-guard-load,chair-filter,drive-t5,drive-t5-control,chair-world-stub})
if [[ -z ${CHAIR_FILM_LOAD_TRACE:-} ]]; then
    bins+=(build/qnx/chair-filter-t5-inline)
fi
make -s "${bins[@]}"
while true; do
    guests=$(qvm list)
    read -r active same_name < <(awk -v name="$CHAIR_GUEST_NAME" '
        $2 == "active" { n++; if ($1 == name) used = 1 }
        END { print n+0, used+0 }
    ' <<<"$guests")
    if (( same_name )); then
        echo "Guest $CHAIR_GUEST_NAME is already active" >&2
        exit 1
    fi
    (( active < QVM_MAX )) && break
    echo 'Waiting for a guest slot' >&2
    sleep 30
done
# Claim this checked name before boot so a host timeout during boot still shuts it down.
guest_backend=qvm
guest_owned=1
trap guest_down EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
guest_up
dir=/tmp/chair-guard-t5-load
guest_run "mkdir -p $dir"
guest_put "${bins[@]}" src/guard/run-t5-load.sh "$dir"
if [[ -n ${CHAIR_FILM_LOAD_TRACE:-} ]]; then
    guest_root "cd $dir && on -p 45r sh run-t5-load.sh $trials film" | tee "$CHAIR_FILM_LOAD_TRACE"
else
    guest_root "cd $dir && on -p 45r sh run-t5-load.sh $trials"
fi
