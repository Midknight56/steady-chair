#!/bin/sh
set -eu

trials=$1
loops=$2
trial_pids= trial_launchers= busy_pids= busy_launchers=

stop_processes() {
    pids=$1
    launchers=$2
    for pid in $pids; do
        kill -KILL "$pid" 2>/dev/null || true
    done
    for pid in $launchers; do
        wait "$pid" 2>/dev/null || true
    done
}

stop_trials() {
    stop_processes "$trial_pids" "$trial_launchers"
    trial_pids= trial_launchers=
}

cleanup() {
    # A launcher may have failed before its child reported a PID.
    for pid in $busy_launchers $trial_launchers; do
        kill -KILL "$pid" 2>/dev/null || true
    done
    stop_processes "$busy_pids" "$busy_launchers"
    stop_trials
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

ready() {
    if ! ./chair-guard-load ready "$@"; then
        cat "$2"
        return 1
    fi
}

# 'on' waits for its child. Record the child's PID before it replaces the shell.
start_on() {
    group=$1 name=$2 marker=$3
    shift 3
    : >"$name.out"
    on "$@" >"$name.out" 2>&1 &
    launcher=$!
    if [ "$group" = busy ]; then
        busy_launchers="$busy_launchers $launcher"
    else
        trial_launchers="$trial_launchers $launcher"
    fi
    ready "$marker" "$name.out" "$launcher"
    read -r tag pid <"$name.out"
    [ "$tag" = child ]
    if [ "$group" = busy ]; then
        busy_pids="$busy_pids $pid"
    else
        trial_pids="$trial_pids $pid"
    fi
}
child='echo "child $$"; exec "$@"'

cpus=$(pidin info | awk '/^[[:space:]]*Processor[0-9]+:/ {n++} END {print n+0}')
[ "$cpus" -gt 0 ]
./chair-guard-load seeds "$trials" >approaches

cpu=0
while [ "$cpu" -lt "$cpus" ]; do
    slot=0
    while [ "$slot" -lt "$loops" ]; do
        name="busy-$cpu-$slot"
        start_on busy "$name" 'busy ready' -C "$cpu" -p 20r \
            sh -c "$child" child ./chair-guard-load busy "$slot"
        slot=$((slot + 1))
    done
    cpu=$((cpu + 1))
done
printf 'T5 load: %s guest CPUs, %s priority 20 busy loops per CPU\n' "$cpus" "$loops"

run_arm() {
    priority=$1
    falls=0
    done_count=0
    while read -r course seed speed heading range; do
        : >world.out
        ./chair-world-stub 127.0.0.1 "$course" "$seed" --approach "$heading" "$range" >world.out 2>&1 &
        world=$! trial_pids=$! trial_launchers=$!
        ready 'world ready' world.out "$world"
        # Use the same accounts and filter ability as the normal launcher.
        start_on trial drive 'drive ready' -u 0:1803 \
            sh -c "$child" child ./chair-drive
        start_on trial filter 'filter ready' -u 1803:1803 -A nonroot,allow,inherit,public_channel \
            sh -c "$child" child ./chair-filter
        filter=$pid
        if [ "$priority" -eq 40 ]; then
            start_on trial guard 'guard ready' -u 0:1803 \
                sh -c "$child" child ./chair-guard
        else
            start_on trial guard 'guard ready' -u 0:1803 -p 10r \
                sh -c "$child" child ./chair-guard --t5-load-inherit-priority
        fi
        guard=$pid
        result=0
        ./chair-guard-load approach "$guard" "$filter" "$priority" "$speed" || result=$?
        case "$result" in
            0) ;;
            1) falls=$((falls + 1)) ;;
            *)
                printf 'T5 load: priority %s, approach %s (%s, seed %s) failed\n' \
                    "$priority" "$((done_count + 1))" "$course" "$seed" >&2
                cat world.out drive.out filter.out guard.out >&2
                return 1 ;;
        esac
        for pid in $busy_pids $trial_pids; do
            kill -0 "$pid"
        done
        stop_trials
        done_count=$((done_count + 1))
    done <approaches
    [ "$done_count" -eq "$trials" ]
    printf 'T5 load: falls with the guard at priority %s: %s of %s\n' "$priority" "$falls" "$trials"
}

run_arm 40
high_falls=$falls
run_arm 10
if [ "$high_falls" -eq 0 ]; then
    echo 'T5 load PASS'
else
    exit 1
fi
