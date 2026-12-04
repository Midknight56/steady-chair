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
duration() {
    ffprobe -v error -show_entries format=duration -of csv=p=0 "$folder/$1.mp4"
}
read -r clinic_start clinic_end < <(
    for stem in 01-home 02-door 03-stair 04-clinic; do duration "$stem"; done |
        LC_ALL=C awk 'NR <= 3 { start += $1 } { end += $1 } END { if (NR == 4) print start, end }'
)
# The saved clinic scrolls to the bottom of the frame. Give its captions a separate strip.
clinic_strip="[0:v]split[full][inset];[inset]scale=1776:999,pad=1920:1080:72:0:color=0xF6F2EA[clinic];"
clinic_strip+="[full][clinic]overlay=enable='gte(t,$clinic_start)*lt(t,$clinic_end)'"
style="FontName=DejaVu Sans,FontSize=11,PrimaryColour=&H00FFFFFF,OutlineColour=&H80000000,BorderStyle=3,Outline=1,Shadow=0,MarginV=3"
ffmpeg -v error -y -filter_complex_threads 2 -f concat -safe 0 -i "$list" \
    -filter_complex "$clinic_strip,subtitles=$folder/captions.srt:force_style='$style'[film]" -map '[film]' \
    -an -c:v libx264 -threads 3 -preset medium -crf 20 -pix_fmt yuv420p -movflags +faststart "$folder/steady-chair-film.mp4"
seconds=$(duration steady-chair-film)
echo "PASS Joined film: $folder/steady-chair-film.mp4, $seconds s, captions burned in"
