#!/usr/bin/env bash
# Copyright 2026 Adrian Ferguson
# SPDX-License-Identifier: Apache-2.0
# Join the six clips in order into one film with the captions burned in.
# Usage: bash film/join.sh [evidence/film]
set -eo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."
folder=${1:-evidence/film}
list=$(mktemp)
trap 'rm -f -- "$list"' EXIT
for stem in 01-home 02-door 03-stair 04-clinic 05-priority 06-gate; do
    printf "file '%s'\n" "$(realpath "$folder/$stem.mp4")" >> "$list"
done
ffmpeg -v error -y -f concat -safe 0 -i "$list" \
    -vf "subtitles=$folder/captions.srt:force_style='FontName=DejaVu Sans,FontSize=11,PrimaryColour=&H00FFFFFF,OutlineColour=&H80000000,BorderStyle=3,Outline=1,Shadow=0,MarginV=3'" \
    -an -c:v libx264 -threads 3 -preset medium -crf 20 -pix_fmt yuv420p -movflags +faststart "$folder/steady-chair-film.mp4"
seconds=$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$folder/steady-chair-film.mp4")
echo "PASS Joined film: $folder/steady-chair-film.mp4, $seconds s, captions burned in"
