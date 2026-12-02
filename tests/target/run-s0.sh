#!/bin/sh
set -eu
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
./chair-drive >drive.out 2>&1 & drive=$!
./chair-filter >filter.out 2>&1 & filter=$!
trap 'kill "$world" "$drive" "$filter" 2>/dev/null || true' EXIT
wait_line 'world ready' world.out "$world"
wait_line 'drive ready' drive.out "$drive"
wait_line 'filter ready' filter.out "$filter"
./chair-input 37 0 0.5 3000
# The first read requires the sensor reply from the matching step.
i=0
until ./read-state moving; do
    i=$((i + 1)); [ "$i" -lt 3 ] || exit 1
    sleep 1
done
# No command or state query can cause this second world step.
wait_line 'world tick=2 seq=37 wheel=0.000' world.out "$world"
i=0
until ./read-state braked; do
    i=$((i + 1)); [ "$i" -lt 5 ] || exit 1
    sleep 1
done
echo 'S0 PASS: sample 37 reached the world, sensors returned, drive braked'
