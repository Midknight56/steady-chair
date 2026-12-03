#!/usr/bin/env bash
# Copyright 2026 Adrian Ferguson
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
cd "$(dirname "$0")/../.."
CHAIR_GUEST_BACKEND=qemu
source scripts/lib/guest.sh

image=$(mktemp -d /tmp/steady-chair-boot.XXXXXX)
cleanup() {
    guest_down
    rm -rf -- "$image"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
if ! bash scripts/build-image.sh "$image/image" >"$image/build.log" 2>&1; then
    cat "$image/build.log" >&2
    exit 1
fi
QNX_IMAGE_DIR=$image/image/output
guest_root_key=$image/image/guest-key

while true; do
    active=$(qvm list | awk '$2 == "active" { n++ } END { print n+0 }')
    (( active < 12 )) && break
    echo 'Waiting for a guest slot' >&2
    sleep 10
done

# Use a range above the named machine pool.
for ((attempt = 0; attempt < 20; attempt++)); do
    guest_port=$((40000 + RANDOM % 10000))
    if [[ -z $(ss -H -ltn "sport = :$guest_port") ]]; then
        break
    fi
done
guest_up

guest_run '
    set -eu
    cd /data/steady-chair
    marker="Steady Chair base started by the image at boot"
    i=0
    until grep -Fx "$marker" boot.log >/dev/null 2>&1; do
        i=$((i + 1))
        if [ "$i" -ge 30 ]; then
            cat boot.log >&2
            exit 1
        fi
        sleep 1
    done
    for role in world drive filter; do
        pid=$(cat "$role.pid")
        case "$pid" in ""|0|1|*[!0-9]*) exit 1 ;; esac
        kill -0 "$pid"
    done
    test ! -e guard.pid
    grep -Fx "$marker" boot.log
    echo "T8 running before guard: world, drive and filter"
    ./chair-boot-t8 state
'
guest_run 'cd /data/steady-chair && sh steady-chair.rc guard && ./chair-boot-t8 moves'
echo 'T8 PASS: base started by the image at boot, brake held until guard ran'
