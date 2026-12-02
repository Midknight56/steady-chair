#!/bin/sh
set -eu
# Use the original S0 runner with a guard that permits the test sample.
./chair-drive-real >drive-real.out 2>&1 & drive=$!
./drive-t3 s0-guard >guard.out 2>&1 & guard=$!
trap 'kill "$guard" "$drive" 2>/dev/null || true' EXIT
trap 'exit 143' TERM
i=0
until grep -Fx 'guard ready' guard.out >/dev/null; do
    kill -0 "$drive" && kill -0 "$guard" || { cat drive-real.out guard.out; exit 1; }
    i=$((i + 1))
    [ "$i" -lt 15 ] || { cat drive-real.out guard.out; exit 1; }
    sleep 1
done
echo 'drive ready'
wait "$drive"
