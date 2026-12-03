#!/usr/bin/env bash
set -eu
img=${1:?Supply the stock quick start image output folder}
port=${2:-2222}
accel=(-enable-kvm -cpu host)
if [[ ! -w /dev/kvm ]]; then
    accel=(-accel tcg -cpu max)
fi
exec "${QEMU:-qemu-system-x86_64}" -smp 2 -m 2G "${accel[@]}" -snapshot \
    -drive "file=$img/disk-qemu,if=ide,format=raw" -kernel "$img/ifs.bin" \
    -netdev "user,id=n,hostfwd=tcp:127.0.0.1:$port-:22" -device virtio-net-pci,netdev=n \
    -object rng-random,filename=/dev/urandom,id=r -device virtio-rng-pci,rng=r \
    -serial stdio -monitor none -display none -vga none
