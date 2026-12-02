#!/bin/sh
set -eu

# The stock guest uses numeric IDs for the separate controller account.
role=${1:-}
[ "$#" -gt 0 ] && shift
case "$role" in
    drive) exec on -u 0:1803 ./chair-drive "$@" ;;
    guard) exec on -u 0:1803 -p 25f ./chair-guard "$@" ;;
    filter) exec on -u 1803:1803 -A nonroot,allow,inherit,public_channel \
                ./chair-filter "$@" ;;
    input) exec on -u 1803:1803 ./chair-input "$@" ;;
    *) echo 'usage: sh launch.sh drive|guard|filter|input [arguments]' >&2; exit 2 ;;
esac
