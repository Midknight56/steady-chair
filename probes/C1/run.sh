#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/../../scripts/lib/qvm.sh"

if [[ $# != 7 ]]; then
    echo "usage: bash run.sh machine host_port output_dir label rate cycles priority" >&2
    exit 2
fi
machine=$1
host_port=$2
output=$3
label=$4
rate=$5
cycles=$6
priority=$7
probe=$(cd -- "$(dirname -- "$0")" && pwd)

guest_log="$output/$label.guest.log"
host_log="$output/$label.host.log"
replies="$output/$label.replies.tsv"
for file in "$guest_log" "$host_log" "$replies"; do
    if [[ -e $file ]]; then
        echo "output already exists: $file" >&2
        exit 2
    fi
done

QVM_TIMEOUT=660 qvm sudo "$machine" "/tmp/c1-loop 19001 $rate $cycles $priority" >"$guest_log" 2>&1 &
guest_session=$!
for ((attempt = 0; attempt < 100; attempt++)); do
    if grep -q '^ready ' "$guest_log"; then
        break
    fi
    if ! kill -0 "$guest_session" 2>/dev/null; then
        cat "$guest_log" >&2
        exit 1
    fi
    sleep 0.1
done
if ! grep -q '^ready ' "$guest_log"; then
    echo "probe did not announce readiness" >&2
    cat "$guest_log" >&2
    exit 1
fi

host_status=0
python3 -B "$probe/host.py" 127.0.0.1 "$host_port" "$rate" "$cycles" "$replies" |
    tee "$host_log" || host_status=$?
guest_status=0
wait "$guest_session" || guest_status=$?
cat "$guest_log"
test "$host_status" = 0 && test "$guest_status" = 0
