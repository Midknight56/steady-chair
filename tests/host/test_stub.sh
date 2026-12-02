#!/usr/bin/env bash
set -eu
build/host/chair-bench | grep -Fx 'fixture steps=2 moving=0.500 stopped=0.000'
