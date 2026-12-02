#!/usr/bin/env bash
cd "$(dirname "$0")/.." || exit 1
source scripts/lib/gate-lib.sh
gate_begin "Steady Chair"
gate_case S0 "One joystick sample and an expired command" bash tests/target/s0_skeleton.sh
gate_todo T1 "Shake reduction, step delay and limits"
gate_todo T2 "Equal paths on repeat runs"
gate_todo T3 "Brake by the command deadline"
gate_todo T4 "Doorway contacts with each filter"
gate_todo T5 "Stair and kerb approaches with the guard"
gate_todo T6 "Frozen sensors and lost processes"
gate_todo T7 "Clinic pages and settings bounds"
gate_end
