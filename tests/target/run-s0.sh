#!/bin/sh
set -eu

world= drive= guard= filter=
cleanup() {
    for pid in $filter $guard $drive $world; do
        kill "$pid" 2>/dev/null || true
        wait "$pid" 2>/dev/null || true
    done
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

# Wait for a marker written after each service has registered its endpoint.
wait_line() {
    i=0
    until grep -Fx "$1" "$2" >/dev/null; do
        kill -0 "$3" 2>/dev/null || { cat "$2"; return 1; }
        i=$((i + 1))
        [ "$i" -lt 15 ] || { cat "$2"; return 1; }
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
sh launch.sh filter --single >filter.out 2>&1 & filter=$!
wait_line 'filter ready' filter.out "$filter"
sh launch.sh input 37 0 0.5 3000
wait "$filter"
filter=

moving_tick=$(on -u 1803:1803 ./read-state moving)
grep -Fx "world tick=$moving_tick seq=37 wheel=0.500" world.out
braked_tick=$(on -u 1803:1803 ./read-state braked)
[ "$braked_tick" -gt "$moving_tick" ]
grep -Fx "world tick=$braked_tick seq=37 wheel=0.000" world.out
echo 'S0 PASS: one reading reached the world and the drive braked on expiry'
