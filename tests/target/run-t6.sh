#!/bin/sh
set -eu

fault=$1
world= drive= guard= filter= input=
cleanup() {
    if [ -n "$world" ]; then
        kill -CONT "$world" 2>/dev/null || true
    fi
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
on -u 1803:1803 ./chair-fault-t6 access
sh launch.sh guard >guard.out 2>&1 & guard=$!
wait_line 'guard ready' guard.out "$guard"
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
