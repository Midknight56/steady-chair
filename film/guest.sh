#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
mode=$1
drive= guard= filter= input=
cleanup() {
    for pid in $input $filter $guard $drive; do
        kill "$pid" 2>/dev/null || true
        wait "$pid" 2>/dev/null || true
    done
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

ready() {
    for attempt in 1 2 3 4 5 6 7 8 9 10; do
        if grep -Fxq "$1" "$2"; then return 0; fi
        kill -0 "$3" 2>/dev/null || break
        sleep 1
    done
    echo "Could not start $2" >&2
    return 1
}

sh launch.sh drive 10.0.2.2 >drive.log 2>&1 & drive=$!
ready 'drive ready' drive.log "$drive"
sh launch.sh guard >guard.log 2>&1 & guard=$!
ready 'guard ready' guard.log "$guard"
sh launch.sh filter "$mode" >filter.log 2>&1 & filter=$!
ready 'filter ready' filter.log "$filter"
sh launch.sh input --replay input.txt & input=$!
if [ "$mode" = adaptive ]; then
    while kill -0 "$input" 2>/dev/null; do
        ./chair-clinic-state
        sleep 1
    done
fi
wait "$input"
input=
