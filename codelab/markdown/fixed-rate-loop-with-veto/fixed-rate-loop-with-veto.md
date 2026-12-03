id: fixed-rate-loop-with-veto
title: A fixed rate control loop with a safety veto on QNX
summary: Build a loop that filters a made up input. Stop motion with a message from a separate process or when the input goes stale.
categories: Real Time
tags: intermediate
platforms: QEMU, Windows (WSL)
published: 2026-12-02
status: Published
authors: Adrian Ferguson
feedback_link: https://github.com/qnx/codelabs/issues

# A fixed rate control loop with a safety veto on QNX
## Introduction
Duration: 1:00

### Overview

A pulse is a short notice. A QNX timer sends one pulse per period to the control loop. The loop counts those pulses as ticks. Each tick reads and smooths a sample.

A separate guard process can veto a command. A veto stops motion even when input still arrives. A deadline also stops motion when input goes stale. The lab prints commands and uses no hardware. Steady Chair is a research prototype, not a medical device.

### Prerequisites

* WSL 2. Open the root of your Steady Chair checkout in Bash. Keep the same terminal for all steps.
* The QNX 8.0 development kit at `~/qnx800`. Install the `openssh-client` and `sshpass` packages in WSL.
* A fresh x86_64 QNX 8.0 Quick Start Target Image (QSTI). Follow the [QSTI codelab for WSL](https://qnx.github.io/codelabs/qsti-qemu-on-wsl/index.html) to get the image. Skip the network bridge setup. Make these changes to the QEMU launch command.
  * Use `-drive file=output/disk-qemu,if=ide,format=raw` and add `-snapshot` to keep lab changes off the base disk.
  * Use `-netdev user,id=net0,hostfwd=tcp:127.0.0.1:2222-:22`. Keep the network card on `net0`. The guest accepts connections from the host on port 2222.
  * Use `-device virtio-vga` and `-display none` for the display. Open a second WSL terminal for the steps below.

---
## Build the loop
Duration: 2:00

Open `codelab/loop.c`. The loop sets `it_interval` on its timer once. Each pulse wakes `MsgReceive`. The timer keeps sending pulses while the loop also handles guard messages on the same channel [an inbox for messages and pulses].

The input alternates between 80 and 120. The filter starts at the first sample. On each fresh sample it adds one quarter of the gap to the new value, using whole numbers. Build the program for the guest.

```bash
set -eo pipefail
work=$(mktemp -d)
source ~/qnx800/qnxsdp-env.sh >/dev/null
qcc -Vgcc_ntox86_64 -std=c11 -Wall -Wextra -Werror -D_QNX_SOURCE \
    codelab/loop.c -o "$work/loop"
test -x "$work/loop"
printf 'Lab program built.\n'
```

```text
Lab program built.
```

---
## Copy the program
Duration: 2:00

Enter the password for the guest account when asked. If you chose a different port, set `QSTI_PORT` to that port before this step. Copy the program to a new folder in the guest.

<!-- fresh guest -->

```bash
if [[ ! -v SSHPASS ]]; then
    read -rsp 'Guest password: ' SSHPASS
    printf '\n'
fi
export SSHPASS
port=${QSTI_PORT:-2222}
ssh_options=(-o StrictHostKeyChecking=accept-new -o "UserKnownHostsFile=$work/known_hosts" -o LogLevel=ERROR)
guest() { timeout 30 sshpass -e ssh -n "${ssh_options[@]}" -p "$port" qnxuser@127.0.0.1 "$@"; }

remote=$(guest 'umask 077; mktemp -d /data/home/qnxuser/loop-lab.XXXXXXXX')
timeout 30 sshpass -e scp -q "${ssh_options[@]}" -P "$port" "$work/loop" "qnxuser@127.0.0.1:$remote/"
guest "test -x '$remote/loop'"
printf 'Lab program copied.\n'
```

```text
Lab program copied.
```

---
## Stop with a guard message
Duration: 2:00

At tick 2 the loop starts the guard as a child process. The guard acts as if it saw a hazard. It sends a stop request with `MsgSend`. The loop checks who sent it, sets the veto, applies a zero command and replies with `MsgReply`. Another timer pulse arrives and fresh input still comes in. The veto keeps the applied command at zero.

```bash
guest "'$remote/loop' veto"
```

```text
Tick 1: input 80, applied command 80
Tick 2: input 120, applied command 90
Applied command: 0 (guard veto)
Applied command at the next tick: 0
```

---
## Stop when input goes stale
Duration: 2:00

Run the loop again without a guard stop. Each fresh sample moves the command deadline forward. The loop uses a clock that only moves forward. After four samples the demo stops giving it fresh input. The timer still sends pulses. At the first tick that reaches the deadline, the loop brakes by setting the command to zero.

```bash
guest "'$remote/loop' stale"
```

```text
Tick 1: input 80, applied command 80
Tick 2: input 120, applied command 90
Fresh input paused.
Applied command: 0 (stale input)
```

---
## Clean up
Duration: 1:00

Remove the lab files. Stop the QEMU guest when you finish.

```bash
guest "rm '$remote/loop' && rmdir '$remote'"
rm -- "$work/loop" "$work/known_hosts"
rmdir -- "$work"
unset SSHPASS
printf 'Lab files removed.\n'
```

```text
Lab files removed.
```
