#!/usr/bin/env bash
# Copyright 2026 Adrian Ferguson
# SPDX-License-Identifier: Apache-2.0
# T8: the start script brings the drive up braked, and it stays braked until the guard runs.
set -euo pipefail
cd "$(dirname "$0")/../.."
: "${CHAIR_GUEST_NAME:?Set CHAIR_GUEST_NAME to your worker name and a numeric suffix}"
source scripts/lib/guest.sh
trap guest_down EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

make -s build/qnx/chair-drive build/qnx/chair-filter build/qnx/chair-guard \
    build/qnx/chair-world-stub build/qnx/chair-boot-t8

guest_up
guest_run 'mkdir -p /tmp/chair-t8'
guest_put build/qnx/chair-drive build/qnx/chair-filter build/qnx/chair-guard \
    build/qnx/chair-world-stub build/qnx/chair-boot-t8 src/input/launch.sh \
    src/rc/steady-chair.rc /tmp/chair-t8
guest_root 'cd /tmp/chair-t8 || exit 1
stop_all() { for f in guard filter drive world; do [ -f $f.pid ] && kill $(cat $f.pid) 2>/dev/null; done; return 0; }
trap stop_all EXIT
sh steady-chair.rc base && ./chair-boot-t8 held && sh steady-chair.rc guard && ./chair-boot-t8 moves'
echo "T8 PASS: start script holds the brake until the guard runs"
