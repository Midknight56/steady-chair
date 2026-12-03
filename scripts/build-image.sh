#!/usr/bin/env bash
# Copyright 2026 Adrian Ferguson
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
cd "$(dirname "$0")/.."
: "${QNX_TARGET:?Source the QNX kit environment first}"
command -v mkqnximage >/dev/null
command -v ssh-keygen >/dev/null

image=$(realpath -m -- "${1:?Supply a new or empty image folder outside this checkout}")
case "$image/" in
    "$(pwd -P)/"*) echo 'Image folder must be outside this checkout' >&2; exit 1 ;;
esac
mkdir -p -- "$image"
if [[ -n $(find "$image" -mindepth 1 -maxdepth 1 -print -quit) ]]; then
    echo "Image folder must be empty: $image" >&2
    exit 1
fi

programs=(chair-world-stub chair-drive chair-filter chair-guard chair-boot-t8)
bins=("${programs[@]/#/build/qnx/}")
make -s "${bins[@]}"
mkdir -- "$image/local"
mkdir -- "$image/local/chair" "$image/local/snippets"
install -m 755 "${bins[@]}" src/input/launch.sh src/rc/steady-chair.rc "$image/local/chair"
install -m 644 src/image/{data_files,post_start}.chair "$image/local/snippets"
ssh-keygen -q -t ed25519 -N '' -f "$image/guest-key"
cd "$image"
mkqnximage --type=qemu --arch=x86_64 --boot-mode=qemu \
    --ssh-ident="$image/guest-key.pub" --sshd-pregen=no --noprompt
printf 'Image ready in %s\n' "$image/output"
