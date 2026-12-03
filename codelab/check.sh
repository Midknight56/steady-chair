#!/usr/bin/env bash
set -euo pipefail

cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."
guide=codelab/markdown/fixed-rate-loop-with-veto/fixed-rate-loop-with-veto.md
if [[ ! -f "$guide" ]]; then
    printf 'FAIL: Codelab guide is missing.\n' >&2
    exit 1
fi

export QVM_BIN="$PWD/tools/qvm"
source scripts/lib/qvm.sh
export CODELAB_GUEST=steady-chair-g2-lab-1
state_dir=${QVM_STATE:-$HOME/qvm}
mkdir -p -- "$state_dir"
exec 8>"$state_dir/.${CODELAB_GUEST}.check.lock"
flock -n 8 || { printf 'FAIL: A codelab check is already running.\n' >&2; exit 1; }
guest_state() {
    qvm list | awk -v name="$CODELAB_GUEST" '$1 == name { print $2 }'
}
status=$(guest_state)
if [[ "$status" == active ]]; then
    printf 'FAIL: The test guest is already in use.\n' >&2
    exit 1
fi

export CODELAB_SCRATCH
CODELAB_SCRATCH=$(mktemp -d)
finish_check() {
    local result=$?
    local status
    if [[ -f "$CODELAB_SCRATCH/started" ]]; then
        if qvm down "$CODELAB_GUEST" >/dev/null 2>&1 &&
            status=$(guest_state) && [[ "$status" == inactive || -z "$status" ]]; then
            printf 'Test guest stopped.\n'
        else
            printf 'FAIL: Could not confirm that the test guest stopped.\n' >&2
            result=1
        fi
    fi
    rm -rf -- "$CODELAB_SCRATCH"
    exit "$result"
}
trap finish_check EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

start_test_guest() {
    touch "$CODELAB_SCRATCH/started"
    if ! qvm up "$CODELAB_GUEST" >"$CODELAB_SCRATCH/start.log" 2>&1; then
        sed -n '/^qvm: \(limit reached\|only \|the Windows PC \|raw image missing\|no free port block\|lock busy\)/p' "$CODELAB_SCRATCH/start.log" >&2
        printf 'FAIL: Could not start the test guest.\n' >&2
        return 1
    fi
    QSTI_PORT=$(qvm info "$CODELAB_GUEST" | sed -n 's/^ssh_port=\([0-9]*\) .*/\1/p')
    [[ "$QSTI_PORT" =~ ^[0-9]+$ ]]
    SSHPASS=qnxuser
}
export -f start_test_guest

python3 - "$guide" <<'PY'
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys

guide = Path(sys.argv[1]).read_text(encoding="utf-8")
blocks = re.findall(r"^(?:(<!-- fresh guest -->)\n\n)?```([\w-]*)\n(.*?)^```$", guide, re.M | re.S)
languages = [language for _, language, _ in blocks]
if len(blocks) < 8 or languages != ["bash", "text"] * (len(blocks) // 2):
    sys.exit("FAIL: Pair each command block with its expected output.")
markers = [i for i, (marker, _, _) in enumerate(blocks) if marker]
if len(markers) != 1 or markers[0] % 2:
    sys.exit("FAIL: Mark the first guest command block.")

scratch = Path(os.environ["CODELAB_SCRATCH"])
runner = scratch / "steps.sh"
steps = ["set -eo pipefail"]
for number, ((marker, _, commands), (_, _, expected)) in enumerate(zip(blocks[::2], blocks[1::2]), 1):
    output = scratch / f"step{number}.log"
    expectation = scratch / f"step{number}.expected"
    expectation.write_text(expected, encoding="utf-8")
    steps.append(f"printf 'Step {number}\\n'")
    if marker:
        steps.append("start_test_guest")
    steps.extend([
        f"step_output={shlex.quote(str(output))}",
        f"trap 'cat \"$step_output\" >&2; printf \"FAIL: Step {number} did not complete.\\n\" >&2' ERR",
        "{",
        commands,
        '} >"$step_output" 2>&1',
        "trap - ERR",
        'cat "$step_output"',
        f'diff -U 3 --label expected --label actual {shlex.quote(str(expectation))} "$step_output"',
    ])
runner.write_text("\n".join(steps) + "\n", encoding="utf-8")
result = subprocess.run(["bash", str(runner)], stdin=subprocess.DEVNULL, env={**os.environ, "TMPDIR": str(scratch)})
if result.returncode:
    sys.exit(result.returncode)
print("PASS: All codelab output matched.")
PY
