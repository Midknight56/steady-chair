#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# One command start: build, then drive the chair on fresh QNX guests (one at a time) through
# the doorway with and without the filter and up to the stairs, then open the clinic page.
# No window opens. Each guest is stopped and removed after its drive.
# Usage: bash scripts/demo.sh [--no-clinic] [--clinic-seconds N]
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."
repo=$PWD
export LC_ALL=C PYTHONDONTWRITEBYTECODE=1
work=$(mktemp -d -t steady-chair-demo.XXXXXX)
trap 'rm -rf -- "$work"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

source ~/qnx800/qnxsdp-env.sh >/dev/null
source scripts/lib/qvm.sh
echo 'Building...'
mkdir "$work/source"
cp -R Makefile bench include scripts sim src tests "$work/source/"
(
    cd "$work/source"
    make -s -j2 build/qnx/chair-{drive,guard,filter,input,clinic-state} build/host/chair-clinic-tool
    bash sim/home3d/build_world.sh "$work/world"
)
cache=${CHAIR_DATA_DIR:-$HOME/.cache/steady-chair-data}
mkdir -p "$cache"
if [[ ! -s $cache/tremordb.zip ]]; then
    echo 'Fetching the tremor recordings (tremordb 1.0.0, PhysioNet)...'
    curl --fail --silent --show-error --location --retry 2 --max-time 120 \
        https://physionet.org/content/tremordb/get-zip/1.0.0/ --output "$cache/tremordb.zip.part"
    mv "$cache/tremordb.zip.part" "$cache/tremordb.zip"
fi
ln -s "$cache/tremordb.zip" "$work/tremordb.zip"
python3 -B scripts/demo.py "$work" "$@"
