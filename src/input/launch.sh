#!/bin/sh
set -eu

run_filter() {
    # Lock the range and signal denial so they survive exec and cannot be widened.
    exec on -u 1803:1803 -p 20f \
        -A nonroot,allow,inherit,public_channel \
        -A nonroot,allow,lock,inherit,priority:1-20 \
        -A all,deny,lock,inherit,signal "$@"
}

# The stock guest uses numeric IDs for the separate controller account.
role=${1:-}
[ "$#" -gt 0 ] && shift
# The target shell treats an empty "$@" as unset under set -u.
case "$role" in
    drive) exec on -u 0:1803 -p 30f ./chair-drive ${1+"$@"} ;;
    guard) exec on -u 0:1803 -p 25f ./chair-guard ${1+"$@"} ;;
    filter) run_filter ./chair-filter ${1+"$@"} ;;
    filter-probe) run_filter ./chair-fault-t6 policy ${1+"$@"} ;;
    input) exec on -u 1803:1803 ./chair-input ${1+"$@"} ;;
    *) echo 'usage: sh launch.sh drive|guard|filter|input [arguments]' >&2; exit 2 ;;
esac
