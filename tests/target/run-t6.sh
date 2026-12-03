#!/bin/sh
set -eu

fault=$1
world= drive= guard= filter= input=
cleanup() {
    for pid in $world $guard; do
        kill -CONT "$pid" 2>/dev/null || true
    done
    for pid in $input $filter $guard $drive $world; do
        kill "$pid" 2>/dev/null || true
        wait "$pid" 2>/dev/null || true
    done
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

wait_line() {
    count=0
    until grep -Fxq "$1" "$2"; do
        kill -0 "$3" 2>/dev/null || { cat "$2"; return 1; }
        count=$((count + 1))
        [ "$count" -lt 15 ] || { cat "$2"; return 1; }
        sleep 1
    done
}

./chair-world-stub >world.out 2>&1 & world=$!
wait_line 'world ready' world.out "$world"
sh launch.sh drive >drive.out 2>&1 & drive=$!
wait_line 'drive ready' drive.out "$drive"
# An open while the guard holds the device tests exclusivity instead of permission.
if [ "$fault" = policy ]; then
    sh launch.sh filter-probe
fi
sh launch.sh guard >guard.out 2>&1 & guard=$!
wait_line 'guard ready' guard.out "$guard"
if [ "$fault" = policy ]; then
    result=0
    sh launch.sh filter-probe "$guard" || result=$?
    if ! kill -0 "$guard"; then
        echo 'T6 policy FAIL: guard process is down' >&2
        exit 1
    fi
    echo 'T6 policy PASS: guard process is still up'
    exit "$result"
fi
sh launch.sh filter >filter.out 2>&1 & filter=$!
wait_line 'filter ready' filter.out "$filter"
sh launch.sh input --network 127.0.0.1 19026 >input.out 2>&1 & input=$!
wait_line 'input ready' input.out "$input"

case "$fault" in
    sensors) target=$world ;;
    filter) target=$filter ;;
    input) target=$input ;;
    *) exit 2 ;;
esac
./chair-fault-t6 "$fault" "$target"
