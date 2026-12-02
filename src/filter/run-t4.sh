#!/bin/sh
set -eu
world= drive= guard= filter= input=
cleanup() {
    for pid in $input $filter $guard $drive $world; do
        kill "$pid" 2>/dev/null || true
        wait "$pid" 2>/dev/null || true
    done
}
trap cleanup EXIT
wait_line() {
    count=0
    until grep -Fx "$1" "$2" >/dev/null; do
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
on -u 1803:1803 ./chair-link-t4 access
on -u 0:1803 -p 25f ./chair-link-t4 guard >guard.out 2>&1 & guard=$!
wait_line 'test guard ready' guard.out "$guard"
sh launch.sh filter --single >filter.out 2>&1 & filter=$!
wait_line 'filter ready' filter.out "$filter"
sh launch.sh input 37 0 0.5 3000
wait "$filter"
filter=
on -u 1803:1803 ./chair-link-t4 single-moving
wait_line 'world tick=2 seq=37 wheel=0.000' world.out "$world"
on -u 1803:1803 ./chair-link-t4 single-braked

sh launch.sh filter >filter.out 2>&1 & filter=$!
wait_line 'filter ready' filter.out "$filter"
sh launch.sh input --network 127.0.0.1 39002 >input.out 2>&1 & input=$!
wait_line 'input ready' input.out "$input"
on -u 1803:1803 ./chair-link-t4 network
kill "$input"
wait "$input" 2>/dev/null || true
input=

awk 'BEGIN { for (i = 600; i <= 639; ++i) print i, "0.12 0.65" }' >drive.txt
sh launch.sh input --replay drive.txt
on -u 1803:1803 ./chair-link-t4 recorded
