#!/usr/bin/env bash
set -eo pipefail
cd "$(dirname "$0")/.."
: "${QNX_TARGET:?Source the QNX kit environment first}"
make host
make qnx
