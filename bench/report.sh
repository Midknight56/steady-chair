#!/usr/bin/env bash
set -euo pipefail
export LC_ALL=C
cd "$(dirname "$0")/.."

scratch=$(mktemp -d build/host/tremordb.XXXXXX)
trap 'rm -r -- "$scratch"' EXIT
curl --fail --silent --show-error --location --retry 2 --max-time 60 \
    https://physionet.org/content/tremordb/get-zip/1.0.0/ --output "$scratch/tremordb.zip"
python3 bench/report.py "$scratch/tremordb.zip" "$@"
