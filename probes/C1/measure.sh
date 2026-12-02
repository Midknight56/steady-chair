#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/../../scripts/lib/qvm.sh"

if [[ $# -lt 2 || $# -gt 3 ]]; then
    echo "usage: bash measure.sh machine output_dir [200|100]" >&2
    exit 2
fi
machine=$1
output=$2
rate=${3:-200}
case "$rate" in
    200) prefix= ;;
    100) prefix=100- ;;
    *) echo "rate must be 200 or 100" >&2; exit 2 ;;
esac
cycles=$((rate * 600))
probe=$(cd -- "$(dirname -- "$0")" && pwd)
monitor="/tmp/c1-$machine.hmp"
mkdir -p "$output"

source ~/qnx800/qnxsdp-env.sh >/dev/null
qcc -Vgcc_ntox86_64 -std=gnu11 -O2 -Wall -Wextra -Werror "$probe/guest.c" \
    -lsocket -o "$output/c1-loop"

trap 'exit 130' INT
trap 'exit 143' TERM
while true; do
    if startup=$(qvm up "$machine" -- -monitor "unix:$monitor,server=on,wait=off" 2>&1); then
        trap 'qvm down "$machine"' EXIT
        printf '%s\n' "$startup" | cut -d'(' -f1
        break
    fi
    case "$startup" in
        'qvm: limit reached:'*) printf '%s\n' "$startup"; sleep 15 ;;
        *'is already up'*) printf '%s\n' "$startup" >&2; exit 1 ;;
        *) qvm down "$machine"; printf '%s\n' "$startup" >&2; exit 1 ;;
    esac
done

info=$(qvm info "$machine")
printf '%s\n' "$info"
if [[ ! $info =~ ssh_port=([0-9]+) ]]; then
    echo "could not read the guest port block" >&2
    exit 1
fi
host_port=$((BASH_REMATCH[1] + 4))
printf '%s\n' "hostfwd_add net0 udp:127.0.0.1:$host_port-:39001" |
    nc -U -q 1 "$monitor" >"$output/forward.log"
ss -H -lun "sport = :$host_port" | tee "$output/udp-listener.log"
if ! grep -Fq "127.0.0.1:$host_port" "$output/udp-listener.log"; then
    echo "UDP host forward is missing" >&2
    exit 1
fi

qvm put "$machine" "$output/c1-loop" /tmp
bash "$probe/run.sh" "$machine" "$host_port" "$output" "${prefix}smoke-fifo" "$rate" "$rate" 20
bash "$probe/run.sh" "$machine" "$host_port" "$output" "${prefix}smoke-default" "$rate" "$rate" 0
bash "$probe/run.sh" "$machine" "$host_port" "$output" "${prefix}fifo" "$rate" "$cycles" 20
bash "$probe/run.sh" "$machine" "$host_port" "$output" "${prefix}default" "$rate" "$cycles" 0
