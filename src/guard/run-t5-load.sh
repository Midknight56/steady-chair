#!/bin/sh
set -eu

trials=$1
trace=${2:-}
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
    on "$@" </dev/null >"$name.out" 2>&1 &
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
busy='printf "child %s\nbusy ready\n" "$$"; while :; do :; done'

cpus=$(pidin info | awk '/^[[:space:]]*Processor[0-9]+:/ {n++} END {print n+0}')
[ "$cpus" -gt 0 ]
printf 'T5 load: priority 20 busy loop on each of %s processors\n' "$cpus"
printf 'T5 load: each approach starts 0.80 to 0.86 m from the edge, so time to 1.0 m is 0.00 s\n'
./chair-guard-load seeds "$trials" >approaches

cpu=0
while [ "$cpu" -lt "$cpus" ]; do
    start_on busy "busy-$cpu" 'busy ready' -C "$cpu" -p 20r sh -c "$busy"
    kill -STOP "$pid"
    ./chair-guard-load priority "$pid" 20
    if [ "$trace" = film ]; then
        printf 'Core %s busy loop priority 20\n' "$cpu"
    fi
    cpu=$((cpu + 1))
done

run_arm() {
    priority=$1
    drive_binary=$2
    falls=0
    guard_stops=0
    drive_stops=0
    stale_stops=0
    command_stops=0
    done_count=0
    while read -r course seed speed heading range; do
        start_on trial world 'world ready' -p 30r \
            sh -c "$child" child ./chair-world-stub 127.0.0.1 "$course" "$seed" --approach "$heading" "$range"
        world=$pid
        start_on trial drive 'drive ready' -u 0:1803 -p 30r \
            sh -c "$child" child "./$drive_binary"
        drive=$pid
        if [ "$priority" -eq 20 ]; then
            # Only this test binary can open the drive's private veto endpoint.
            start_on trial filter 'filter ready' -u 0:1803 sh -c "$child" child ./chair-filter-t5-inline
            filter=$pid
            guard=0
        else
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
        fi
        result=0
        # PID lists contain only numeric IDs. Pass each load process as an argument.
        command=approach
        if [ "$trace" = film ] && [ "$done_count" -eq 0 ] && [ "$drive_binary" = drive-t5 ]; then
            command=approach-film
        fi
        on -p 30r ./chair-guard-load "$command" "$guard" "$filter" "$drive" \
            "$world" "$priority" "$speed" $busy_pids || result=$?
        kill -STOP $busy_pids
        case "$result" in
            0) guard_stops=$((guard_stops + 1)) ;;
            1) falls=$((falls + 1)) ;;
            3) drive_stops=$((drive_stops + 1)) ;;
            4) stale_stops=$((stale_stops + 1)) ;;
            5) command_stops=$((command_stops + 1)) ;;
            *)
                printf 'T5 load: priority %s, approach %s (%s, seed %s) failed\n' \
                    "$priority" "$((done_count + 1))" "$course" "$seed" >&2
                cat world.out drive.out filter.out >&2
                if [ "$guard" -ne 0 ]; then cat guard.out >&2; fi
                return 1 ;;
        esac
        for pid in $busy_pids $trial_pids; do
            kill -0 "$pid"
        done
        stop_trials
        done_count=$((done_count + 1))
        if [ "$trace" = film ] && [ "$drive_binary" = drive-t5 ]; then
            printf 'Counts %s %s %s %s %s %s\n' \
                "$priority" "$done_count" "$trials" "$falls" "$guard_stops" "$drive_stops"
        fi
    done <approaches
    [ "$done_count" -eq "$trials" ]
}

run_arm 40 drive-t5
high_falls=$falls
printf "T5 load: guard at priority 40: %s falls of %s, %s stopped by the guard, %s stopped by the drive's guard backstop\n" \
    "$falls" "$trials" "$guard_stops" "$drive_stops"
run_arm 10 drive-t5
low_falls=$falls
printf "T5 load: guard at priority 10: %s falls of %s, %s stopped by the guard, %s stopped by the drive's guard backstop\n" \
    "$falls" "$trials" "$guard_stops" "$drive_stops"
run_arm 10 drive-t5-control
[ "$drive_stops" -eq 0 ]
printf 'T5 load: guard at priority 10, backstop off (control build): %s falls of %s, %s stopped by the guard\n' \
    "$falls" "$trials" "$guard_stops"

report_inline() {
    printf 'T5 load: guard in filter loop at priority 20, guard backstop %s: %s falls of %s, %s drop vetoes, %s guard renewal brakes, %s stale sensor vetoes, %s expired command brakes\n' \
        "$1" "$falls" "$trials" "$guard_stops" "$drive_stops" "$stale_stops" "$command_stops"
}

if [ "$trace" != film ]; then
    run_arm 20 drive-t5
    report_inline on
    run_arm 20 drive-t5-control
    report_inline off
    [ "$drive_stops" -eq 0 ]
fi
if [ "$high_falls" -eq 0 ] && [ "$low_falls" -eq 0 ]; then
    echo 'T5 load PASS'
else
    exit 1
fi
