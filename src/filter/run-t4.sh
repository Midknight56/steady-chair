#!/bin/sh
set -eu
world= drive= guard= filter= input= filter_pid=
cleanup() {
    if [ -n "$filter_pid" ]; then
        kill "$filter_pid" 2>/dev/null || true
    fi
    for pid in $input $filter $guard $drive $world; do
        kill "$pid" 2>/dev/null || true
        wait "$pid" 2>/dev/null || true
    done
}
trap cleanup EXIT
wait_line() {
    count=0
    until grep -Fx "$1" "$2" >/dev/null; do
        kill -0 "$3" 2>/dev/null || { cat "$2"; return 1; }
        count=$((count + 1))
        [ "$count" -lt 15 ] || { cat "$2"; return 1; }
        sleep 1
    done
}

publish_settings() {
    (
        umask 077
        cat >settings.tmp
    )
    chown 1803:1803 settings.tmp
    mv -f settings.tmp approved.json
}

check_settings() {
    awk -v end="$1" 'BEGIN { for (i = end - 1199; i <= end; ++i) print i, "0 1" }' >settings-drive.txt
    sh launch.sh input --replay settings-drive.txt & input=$!
    on -u 1803:1803 ./chair-link-t4 "$2"
    wait "$input"
    input=
}

./chair-world-stub >world.out 2>&1 & world=$!
wait_line 'world ready' world.out "$world"
sh launch.sh drive >drive.out 2>&1 & drive=$!
wait_line 'drive ready' drive.out "$drive"
on -u 1803:1803 ./chair-link-t4 access
on -u 0:1803 -p 25f ./chair-link-t4 guard >guard.out 2>&1 & guard=$!
wait_line 'test guard ready' guard.out "$guard"
sh launch.sh filter --single >filter.out 2>&1 & filter=$!
wait_line 'filter ready' filter.out "$filter"
sh launch.sh input 37 0 0.5 3000
wait "$filter"
filter=
on -u 1803:1803 ./chair-link-t4 single-moving
wait_line 'world tick=2 seq=37 wheel=0.000' world.out "$world"
on -u 1803:1803 ./chair-link-t4 single-braked

publish_settings <room.json
sh launch.sh filter --settings approved.json >filter.out 2>&1 & filter=$!
wait_line 'filter settings applied at start' filter.out "$filter" || {
    echo 'T4 FAIL approved settings at start'
    exit 1
}
filter_pid=$(sed -n 's/^filter settings process //p' filter.out)
[ "$filter_pid" -gt 1 ]
wait_line 'filter ready' filter.out "$filter"
sh launch.sh input --network 127.0.0.1 19002 >input.out 2>&1 & input=$!
wait_line 'input ready' input.out "$input"
on -u 1803:1803 ./chair-link-t4 network
kill "$input"
wait "$input" 2>/dev/null || true
input=

awk 'BEGIN { for (i = 600; i <= 639; ++i) print i, "0.12 0.65" }' >drive.txt
sh launch.sh input --replay drive.txt & input=$!
on -u 1803:1803 ./chair-link-t4 recorded
wait "$input"
input=

check_settings 2000 approved-start

publish_settings <travel.json
kill -HUP "$filter_pid"
wait_line 'filter settings applied on reload' filter.out "$filter"
check_settings 3400 approved-reload

sed 's/"sample_hz": 200/"sample_hz": 201/' room.json | publish_settings
kill -HUP "$filter_pid"
wait_line 'filter settings rejected on reload: invalid settings' filter.out "$filter"
check_settings 4800 approved-invalid

publish_settings <room.json
chmod 644 approved.json
kill -HUP "$filter_pid"
wait_line 'filter settings rejected on reload: unapproved file' filter.out "$filter"
check_settings 6200 approved-private
echo 'T4 PASS approved settings at start and on reload. Invalid and unapproved reloads preserve drive settings.'
