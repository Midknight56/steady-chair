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

work=$(mktemp -d -t steady-chair-film.XXXXXX)
trap 'rm -rf -- "$work"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
export LC_ALL=C PYTHONDONTWRITEBYTECODE=1

media_tools=${CHAIR_FILM_MEDIA:-}
if [[ -z $media_tools ]] && { ! command -v ffmpeg >/dev/null ||
    ! command -v ffprobe >/dev/null || ! command -v tesseract >/dev/null ||
    ! python3 -c 'import PIL' 2>/dev/null; }; then
    mkdir "$work/packages" "$work/download"
    packages=(ffmpeg tesseract-ocr tesseract-ocr-eng python3-pil)
    (
        cd "$work/download"
        apt-get -s --no-install-recommends install "${packages[@]}" |
            sed -n 's/^Inst \([^ ]*\).*/\1/p' >list
        xargs -r apt-get download <list
        for package in ./*.deb; do
            if [[ -f $package ]]; then dpkg-deb -x "$package" "$work/packages"; fi
        done
    )
    media_tools=$work/packages/usr
fi
if [[ -n $media_tools ]]; then
    libs=$media_tools/lib/x86_64-linux-gnu
    export PATH="$media_tools/bin:$PATH"
    export LD_LIBRARY_PATH="$libs:$libs/blas:$libs/lapack${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
    export PYTHONPATH="$media_tools/lib/python3/dist-packages${PYTHONPATH:+:$PYTHONPATH}"
    if [[ -d $media_tools/share/tesseract-ocr/5/tessdata ]]; then
        export TESSDATA_PREFIX="$media_tools/share/tesseract-ocr/5/tessdata"
    fi
fi
if [[ $mode == check ]]; then
    python3 -B film/check.py
    exit
fi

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

curl --fail --silent --show-error --location --retry 2 --max-time 60 \
    https://physionet.org/content/tremordb/get-zip/1.0.0/ --output "$work/tremordb.zip"
python3 -B film/capture.py drive "$work"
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
"$browser_python" -B film/capture.py clinic "$work"
python3 -B film/render.py "$work"
rm -f -- "$work/tremor.txt" "$work/input.txt"
python3 -B film/check.py --output "$work/evidence" | tee "$work/evidence/check-after.txt"
mkdir -p evidence/film
cp "$work/evidence/"* evidence/film/
