#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "$0")"
build=$(mktemp -d)
trap 'rm -rf -- "$build"' EXIT
cc -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -ffp-contract=off \
    test.c world.c -lm -o "$build/test-c2"
"$build/test-c2"
