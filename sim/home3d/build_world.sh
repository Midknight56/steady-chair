#!/usr/bin/env bash
set -euo pipefail
output=$1
gcc -std=c11 -O2 -Wall -Wextra -Werror -Iinclude -Isim/headless -Isrc/guard -Isrc/control \
    sim/home3d/film_world.c sim/headless/world.c src/guard/guard.c src/control/stop.c \
    -lm -o "$output"
