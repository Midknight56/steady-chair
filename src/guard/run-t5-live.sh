#!/bin/sh
set -eu

wait_ready() {
    i=0
    until grep -Fx "$1" "$2" >/dev/null; do
        kill -0 "$3" 2>/dev/null || { cat "$2"; return 1; }
        i=$((i + 1))
        [ "$i" -lt 10 ] || { cat "$2"; return 1; }
        sleep 1
    done
}

./chair-world-stub 127.0.0.1 stair >world.out 2>&1 & world=$!
./chair-drive >drive.out 2>&1 & drive=$!
./chair-filter >filter.out 2>&1 & filter=$!
guard=
trap 'kill -CONT "$world" 2>/dev/null || true; kill "$world" "$drive" "$filter" ${guard:+"$guard"} 2>/dev/null || true' EXIT
wait_ready 'world ready' world.out "$world"
wait_ready 'drive ready' drive.out "$drive"
wait_ready 'filter ready' filter.out "$filter"
./chair-guard >guard.out 2>&1 & guard=$!
wait_ready 'guard ready' guard.out "$guard"
./chair-guard-live "$guard" "$filter" "$world"
