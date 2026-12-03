#!/bin/bash
# gate-lib.sh: shared helpers for scripts/gate.sh. Prints one table and saves it to evidence/.
#   gate_begin "<entry name>"
#   gate_case T1 "what it checks" <command...>   # PASS if the command exits 0; its last output line is the number
#   gate_case ID "what it checks" --counts <command...>   # show output and keep fall counts without row duration
#   gate_todo T5 "what it will check"            # planned, not built yet: counts as RED
#   gate_end                                     # prints the table, writes evidence/gate-<time>.md, exits 1 if any RED
GATE_ROWS=(); GATE_RED=0; GATE_NAME=""
gate_begin() { GATE_NAME=$1; GATE_T0=$(date +%s); GATE_ROWS=(); GATE_RED=0; }
gate_case() {
  local id=$1 what=$2; shift 2
  local out rc last elapsed='' counts=0 t0
  if [[ $1 == --counts ]]; then counts=1; shift; else t0=$(date +%s); fi
  echo "Running $id. $what" >&2
  rc=0
  out=$("$@" 2>&1) || rc=$?
  if (( counts )); then
    printf '%s\n' "$out"
    last=$(printf '%s\n' "$out" | awk '/^T5 load: falls with the guard / {
        printf "%s%s", separator, $0; separator = "<br>"
    }')
  else
    elapsed="$(( $(date +%s) - t0 )) s"
  fi
  if [[ -z $last ]]; then
    last=$(printf '%s\n' "$out" | grep -v '^\s*$' | tail -1 | tr '|' '/' | cut -c1-80)
  fi
  if [ $rc -eq 0 ]; then GATE_ROWS+=("| $id | $what | PASS | $last | $elapsed |")
  else GATE_ROWS+=("| $id | $what | FAIL ($rc) | $last | $elapsed |"); GATE_RED=$((GATE_RED+1)); fi
}
gate_todo() { GATE_ROWS+=("| $1 | $2 | RED (not built) | | |"); GATE_RED=$((GATE_RED+1)); }
gate_end() {
  local dir; dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)/evidence"; mkdir -p "$dir"
  local f="$dir/gate-$(date +%Y%m%d-%H%M%S).md"
  { echo "# Gate: $GATE_NAME ($(date '+%d %b %Y %I:%M %p'))"; echo
    echo "| Row | Checks | Result | Number or last line | Time |"; echo "| --- | --- | --- | --- | --- |"
    printf '%s\n' "${GATE_ROWS[@]}"; echo
    echo "Red: $GATE_RED of ${#GATE_ROWS[@]}. Total time $(( $(date +%s) - GATE_T0 )) s."; } | tee "$f"
  [ $GATE_RED -eq 0 ]
}
