#!/bin/sh
set -eu
./chair-drive >drive.out 2>&1 & drive=$!
trap 'status=$?; kill "$drive" 2>/dev/null || true; exit "$status"' EXIT
i=0
until grep -Fx 'drive ready' drive.out >/dev/null; do
    kill -0 "$drive" 2>/dev/null || { cat drive.out; exit 1; }
    i=$((i + 1))
    [ "$i" -lt 15 ] || { cat drive.out; exit 1; }
    sleep 1
done
./drive-t3
echo 'T3 PASS: all drive checks'
