#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."
repo=$PWD
mode=${1:-capture}
if [[ $# -gt 1 || ( $mode != capture && $mode != check ) ]]; then
    echo 'Usage: bash film/make.sh [capture|check]' >&2
    exit 2
fi

export LC_ALL=C PYTHONDONTWRITEBYTECODE=1

for tool in ffmpeg ffprobe tesseract; do
    command -v "$tool" >/dev/null || { echo "Missing $tool on PATH" >&2; exit 1; }
done
if [[ $mode == check ]]; then
    python3 -B film/check.py
    exit
fi

work=$(mktemp -d -t steady-chair-film.XXXXXX)
bridge=
cleanup() {
    rm -rf -- "$work"
    if [[ -n $bridge ]]; then rm -rf -- "$bridge"; fi
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
bridge=$(mktemp -d "$repo/film/.home-capture.XXXXXX")

source ~/qnx800/qnxsdp-env.sh
source scripts/lib/qvm.sh
mkdir "$work/source" "$work/evidence"
archive=(git)
if ! git rev-parse --git-dir >/dev/null 2>&1; then
    archive=(git.exe -C "$(wslpath -w "$repo")")
fi
"${archive[@]}" archive HEAD Makefile bench evidence/gate-3-runs.md include scripts sim src tests |
    tar -x -C "$work/source"
(
    cd "$work/source"
    make -s -j2 build/qnx/chair-{drive,guard,filter,input,clinic-state} build/host/chair-clinic-tool
    bash sim/home3d/build_world.sh "$work/world"
)
cp -R "$work/source/"{include,sim,src} "$bridge/"

curl --fail --silent --show-error --location --retry 2 --max-time 60 \
    https://physionet.org/content/tremordb/get-zip/1.0.0/ --output "$work/tremordb.zip"
python3 -B film/capture.py drive "$work" --bridge "$bridge" | tee "$work/evidence/live-checks.txt"
rm -f -- "$work/tremordb.zip"

browser_python=${CHAIR_FILM_BROWSER_PYTHON:-python3}
if ! "$browser_python" -c 'import playwright.sync_api' 2>/dev/null; then
    python3 -m pip install --disable-pip-version-check --target "$work/browser-python" playwright
    export PYTHONPATH="$work/browser-python${PYTHONPATH:+:$PYTHONPATH}"
fi
export CHAIR_FILM_BROWSER=${CHAIR_FILM_BROWSER:-$HOME/.cache/qnx-browser/chrome-headless-shell-linux64/chrome-headless-shell}
if [[ ! -x $CHAIR_FILM_BROWSER ]]; then
    unset CHAIR_FILM_BROWSER
    export PLAYWRIGHT_BROWSERS_PATH="$work/browser"
    "$browser_python" -m playwright install chromium --only-shell
fi
"$browser_python" -B film/capture.py clinic "$work" | tee -a "$work/evidence/live-checks.txt"

# Record the terminal of a real gate run on the same source for clip 06.
(
    cd "$work/source"
    CHAIR_GUEST_NAME=steady-chair-g2-film-gate script -q -e -T "$work/gate.timing" \
        -c 'bash scripts/gate.sh' "$work/gate.log" >/dev/null
)
gate_table=$(ls -t "$work"/source/evidence/gate-*.md | head -1)
cp "$gate_table" "$work/evidence/gate-run.md"
tail -1 "$gate_table" | tee -a "$work/evidence/live-checks.txt"
python3 -B film/render.py "$work" "$bridge/sim/home3d/build"
rm -f -- "$work/tremor.txt" "$work/input.txt"
python3 -B film/check.py --output "$work/evidence" | tee "$work/evidence/check-after.txt"
mkdir -p evidence/film
cp "$work/evidence/"* evidence/film/
rm -f -- evidence/film/{01-door,02-stair,03-clinic,04-numbers,05-gate}.mp4 \
    evidence/film/{01-door,02-stair,05-gate}.png

# One film with the captions burned in.
bash film/join.sh evidence/film
