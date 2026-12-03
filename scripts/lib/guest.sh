#!/usr/bin/env bash
# Source in a test that traps guest_down before calling guest_up.
source "$(dirname "${BASH_SOURCE[0]}")/qvm.sh"
guest_owned=0
guest_backend=
guest_pid=
guest_dir=
guest_name=${CHAIR_GUEST_NAME:-chair-s0-$$}
guest_port=${CHAIR_GUEST_PORT:-2222}
guest_root_key=
guest_ssh_opts=()

guest_login() {
    if [[ -n $guest_root_key ]]; then
        timeout "${CHAIR_SSH_TIMEOUT:-90}" ssh "${guest_ssh_opts[@]}" \
            -o BatchMode=yes -o IdentitiesOnly=yes -i "$guest_root_key" -p "$guest_port" root@127.0.0.1 "$@"
        return
    fi
    SSHPASS=${CHAIR_GUEST_PASSWORD:-qnxuser} timeout "${CHAIR_SSH_TIMEOUT:-90}" \
        sshpass -e ssh "${guest_ssh_opts[@]}" -p "$guest_port" qnxuser@127.0.0.1 "$@"
}

guest_up() {
    if command -v qvm >/dev/null && [[ ${CHAIR_GUEST_BACKEND:-auto} != qemu ]]; then
        guest_backend=qvm
        local start=$SECONDS report
        while true; do
            if report=$(qvm up "$guest_name" 2>&1); then
                guest_owned=1
                return 0
            fi
            case "$report" in
                *"limit reached"*)
                    if (( SECONDS - start >= 3600 )); then
                        echo 'No guest slot in 60 minutes' >&2
                        return 1
                    fi
                    echo 'Waiting for a guest slot' >&2
                    sleep 30 ;;
                *"did not answer ssh"*|*"stopped while booting"*)
                    guest_owned=1
                    printf '%s\n' "$report" >&2
                    return 1 ;;
                *) printf '%s\n' "$report" >&2; return 1 ;;
            esac
        done
    fi
    guest_backend=qemu
    : "${QNX_IMAGE_DIR:?Set QNX_IMAGE_DIR to the stock image output folder}"
    local program
    for program in ssh sshpass scp ss; do command -v "$program" >/dev/null || return 1; done
    if [[ ! $guest_port =~ ^[1-9][0-9]{0,4}$ ]] || (( guest_port > 65535 )); then
        echo "Invalid guest port: $guest_port" >&2
        return 1
    fi
    [[ -z $(ss -H -ltn "sport = :$guest_port") ]] || { echo "Port $guest_port is busy" >&2; return 1; }
    mkdir -p build/guest
    guest_dir=$(mktemp -d build/guest/s0.XXXXXX)
    guest_ssh_opts=(-o StrictHostKeyChecking=accept-new -o "UserKnownHostsFile=$guest_dir/keys"
                    -o ConnectTimeout=3 -o LogLevel=ERROR)
    bash scripts/run-qemu.sh "$QNX_IMAGE_DIR" "$guest_port" </dev/null >"$guest_dir/console" 2>&1 &
    guest_pid=$!
    guest_owned=1
    local end=$((SECONDS + 180))
    until (( SECONDS >= end )); do
        kill -0 "$guest_pid" 2>/dev/null || { tail -n 4 "$guest_dir/console" >&2; return 1; }
        if [[ $(ss -H -ltnp "sport = :$guest_port") == *"pid=$guest_pid,"* ]] &&
                CHAIR_SSH_TIMEOUT=5 guest_login true </dev/null 2>/dev/null; then
            kill -0 "$guest_pid" 2>/dev/null && return 0
        fi
        sleep 1
    done
    echo 'Guest login deadline reached' >&2
    return 1
}

guest_put() {
    if [[ $guest_backend == qvm ]]; then qvm put "$guest_name" "$@"; return; fi
    local files=("$@") dest=${!#}
    unset 'files[-1]'
    SSHPASS=${CHAIR_GUEST_PASSWORD:-qnxuser} timeout 90 sshpass -e scp -q \
        "${guest_ssh_opts[@]}" -P "$guest_port" "${files[@]}" "qnxuser@127.0.0.1:$dest"
}

guest_run() {
    if [[ $guest_backend == qvm ]]; then qvm ssh "$guest_name" "$@"; else guest_login "$@"; fi
}

guest_root() {
    if [[ $guest_backend == qvm ]]; then qvm sudo "$guest_name" "$@"; return; fi
    printf '%s\n' "${CHAIR_GUEST_PASSWORD:-qnxuser}" | guest_login "sudo -S -p '' sh -c $(printf '%q' "$1")"
}

guest_down() {
    [[ $guest_owned == 1 ]] || return 0
    if [[ $guest_backend == qvm ]]; then
        qvm down "$guest_name"
    else
        kill "$guest_pid" 2>/dev/null || true
        wait "$guest_pid" 2>/dev/null || true
        rm -f -- "$guest_dir/keys"
    fi
    guest_owned=0
}
