#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."
repo=$PWD
mode=${1:-capture}
if [[ $# -gt 1 || ( $mode != capture && $mode != refresh && $mode != check ) ]]; then
    echo 'Usage: bash film/make.sh [capture|refresh|check]' >&2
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

mkdir -p build
work=$(mktemp -d "$repo/build/film.XXXXXX")
echo "Film work: $work"
bridge=
gate_names=()
cleanup() {
    result=$?
    for name in "${gate_names[@]}"; do qvm down "$name"; done
    if (( result == 0 )); then
        rm -rf -- "$work"
    else
        echo "Film work kept for diagnosis: $work" >&2
    fi
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
source ~/qnx800/qnxsdp-env.sh
source scripts/lib/qvm.sh
export QVM_MAX=12 CHAIR_GUEST_BACKEND=qvm
mkdir "$work/source" "$work/evidence"
archive=(git)
if ! git rev-parse --git-dir >/dev/null 2>&1; then
    archive=(git.exe -C "$(wslpath -w "$repo")")
fi
"${archive[@]}" ls-files -z -- Makefile bench include scripts sim src tests |
    tar -cf - --null -T - |
    tar -x -C "$work/source"

export CHAIR_GUEST_NAME="steady-chair-g11-$$" CHAIR_T5_GUEST_NAME="steady-chair-g11-$(( $$ + 1 ))"
export CHAIR_FILM_LOAD_TRACE="$work/priority-load.txt" CHAIR_FILM_POLICY_TRACE="$work/priority-policy.txt"
while true; do
    guests=$(qvm list)
    if awk -v gate_name="$CHAIR_GUEST_NAME" -v load_name="$CHAIR_T5_GUEST_NAME" '
        $2 == "active" && ($1 == gate_name || $1 == load_name) { used=1 } END { exit !used }
    ' <<<"$guests"; then
        echo 'Film guest name is already active' >&2
        exit 1
    fi
    active=$(awk '$2 == "active" { n++ } END { print n+0 }' <<<"$guests")
    (( active < QVM_MAX )) && break
    echo "Waiting for a guest slot ($active active)"
    sleep 30
done
gate_names=("$CHAIR_GUEST_NAME" "$CHAIR_T5_GUEST_NAME")
(
    cd "$work/source"
    # The clinic checks Unix file modes. Its temporary files need Linux storage.
    TMPDIR=/tmp script -q -e -f -T "$work/gate.timing" \
        -c 'timeout -k 30 2400 bash scripts/gate.sh' "$work/gate.log" </dev/null |
        sed -u '/^Counts /d; /^Wheels /d'
)
for name in "${gate_names[@]}"; do qvm down "$name"; done
gate_names=()
gate_table=("$work"/source/evidence/gate-*.md)
cp "${gate_table[0]}" "$work/evidence/gate-run.md"

if [[ $mode == capture ]]; then
    bridge="$work/bridge"
    mkdir "$bridge"
    (
        cd "$work/source"
        make -s -j2 build/qnx/chair-{drive,guard,filter,input,clinic-state} build/host/chair-clinic-tool
        bash sim/home3d/build_world.sh "$work/world"
    )
    cp -R "$work/source/"{include,sim,src} "$bridge/"

    curl --fail --silent --show-error --location --retry 2 --max-time 60 \
        https://physionet.org/content/tremordb/get-zip/1.0.0/ --output "$work/tremordb.zip"
    timeout -k 30 2400 python3 -B film/capture.py drive "$work" --bridge "$bridge" | tee "$work/evidence/live-checks.txt"
    rm -f -- "$work/tremordb.zip"

    browser_python=${CHAIR_FILM_BROWSER_PYTHON:-python3}
    if ! "$browser_python" -c 'import playwright.sync_api' 2>/dev/null; then
        python3 -m pip install --no-cache-dir --disable-pip-version-check --target "$work/browser-python" playwright
        export PYTHONPATH="$work/browser-python${PYTHONPATH:+:$PYTHONPATH}"
    fi
    export CHAIR_FILM_BROWSER=${CHAIR_FILM_BROWSER:-$HOME/.cache/qnx-browser/chrome-headless-shell-linux64/chrome-headless-shell}
    if [[ ! -x $CHAIR_FILM_BROWSER ]]; then
        unset CHAIR_FILM_BROWSER
        export PLAYWRIGHT_BROWSERS_PATH="$work/browser"
        "$browser_python" -m playwright install chromium --only-shell
    fi
    "$browser_python" -B film/capture.py clinic "$work" | tee -a "$work/evidence/live-checks.txt"
else
    cp evidence/film/{01-home,02-door,03-stair,04-clinic}.mp4 "$work/evidence/"
    cp evidence/film/{01-home,02-door,03-stair}.png "$work/evidence/"
    awk -F, '$1 != "05-numbers"' evidence/film/window-survey.csv >"$work/evidence/window-survey.csv"
    head -3 <(awk '/^PASS / && !/at the kerb/' evidence/film/live-checks.txt) >"$work/evidence/live-checks.txt"
fi
python3 -B film/render.py "$work" ${bridge:+"$bridge/sim/home3d/build"} | tee -a "$work/evidence/live-checks.txt"
tail -1 "${gate_table[0]}" | tee -a "$work/evidence/live-checks.txt"
python3 -B film/check.py --output "$work/evidence" | tee "$work/evidence/check-after.txt"
# Join the film before publishing the checked bundle.
bash film/join.sh "$work/evidence"
mkdir -p evidence/film
cp "$work/evidence/"* evidence/film/
rm -f -- evidence/film/{01-door,02-stair,03-clinic,04-numbers,05-gate,05-numbers}.mp4 \
    evidence/film/{01-door,02-stair,05-gate}.png
