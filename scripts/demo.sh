#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Write the offline replay. Use --live to build and drive on fresh QNX guests.
# Usage: bash scripts/demo.sh [--live [--no-clinic] [--clinic-seconds N]]
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."
export LC_ALL=C PYTHONDONTWRITEBYTECODE=1
case ${1:-} in
    "") exec python3 -B scripts/demo.py --replay ;;
    --live) shift ;;
    --no-clinic|--clinic-seconds|--clinic-seconds=*) ;; # Existing live entry points.
    *) printf '%s\n' 'Usage: bash scripts/demo.sh [--live [--no-clinic] [--clinic-seconds N]]' >&2; exit 2 ;;
esac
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
