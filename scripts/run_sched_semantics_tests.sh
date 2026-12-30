#!/bin/bash
# Scheduler-semantics regression tests: each test in tests/sched_semantics is
# simulated with Icarus Verilog (golden) and with metalfpga in four modes
# (4-state/2-state x scheduler VM on/off). Outputs must match exactly.
#
# Usage (from the repository root):
#   scripts/run_sched_semantics_tests.sh [path/to/metalfpga_cli]
#
# Requires iverilog/vvp on PATH. Exit status is non-zero only for unexpected
# failures; known open issues are reported as XFAIL (and XPASS once fixed).
# A test may name command-line plusargs for both simulators in a header line:
#   // plusargs: +foo +n=5
# A test with x or z literals or tristate gates runs in the 4-state modes only:
#   // modes: 4state
# And one that needs an option of Icarus names it:
#   // icarus: -gspecify
set -u

CLI="${1:-build/metalfpga_cli}"
DIR="tests/sched_semantics"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

if ! command -v iverilog >/dev/null || ! command -v vvp >/dev/null; then
  echo "error: iverilog/vvp not found on PATH" >&2
  exit 2
fi
if [[ ! -x "$CLI" ]]; then
  echo "error: metalfpga CLI not found at $CLI" >&2
  exit 2
fi

MODES=("--4state --sched-vm" "--4state" "--sched-vm" "")

# Known open issues: print the reason for an expected failure, or nothing.
# Keep it a plain function (no associative arrays): runs on macOS's bash 3.2.
known_issue() {
  # No known open issues. Add "test|mode" cases here (echo the reason) when a
  # failure is understood but not fixed yet; they are reported as XFAIL.
  return 0
}

pass=0; fail=0; xfail=0; xpass=0
for src in "$DIR"/t_*.v; do
  t="$(basename "$src" .v)"
  extra="$(sed -n 's,^// icarus: *,,p' "$src" | head -n 1)"
  # shellcheck disable=SC2086
  if ! iverilog -g2005 $extra -o "$WORK/$t.vvp" "$src" 2>"$WORK/$t.iverr"; then
    echo "ERROR $t: iverilog failed"; cat "$WORK/$t.iverr"; fail=$((fail + 1)); continue
  fi
  plusargs="$(sed -n 's,^// plusargs: *,,p' "$src" | head -n 1)"
  # Golden output: the test's own $display lines (drop simulator chatter).
  # shellcheck disable=SC2086
  vvp -n "$WORK/$t.vvp" $plusargs 2>/dev/null \
    | grep -v -E '\$finish called|^WARNING|^VCD info' > "$WORK/$t.want"
  # Keep only metalfpga lines whose first word is one the golden output uses.
  tags="$(awk '{print $1}' "$WORK/$t.want" | sort -u | paste -sd'|' -)"
  only4="$(grep -c '^// modes: 4state' "$src")"
  for mode in "${MODES[@]}"; do
    if [[ "$only4" != 0 && "$mode" != *4state* ]]; then continue; fi
    # shellcheck disable=SC2086
    timeout 120 "$CLI" "$src" --top "$t" $mode --run --vcd-dir "$WORK" $plusargs 2>&1 \
      | grep -E "^(${tags}) " > "$WORK/$t.got"
    known="$(known_issue "$t" "$mode")"
    label="[${mode:-2-state}]"
    if cmp -s "$WORK/$t.want" "$WORK/$t.got"; then
      if [[ -n "$known" ]]; then
        printf 'XPASS %-16s %-22s (was: %s)\n' "$t" "$label" "$known"
        xpass=$((xpass + 1))
      else
        printf 'PASS  %-16s %s\n' "$t" "$label"
        pass=$((pass + 1))
      fi
    elif [[ -n "$known" ]]; then
      printf 'XFAIL %-16s %-22s %s\n' "$t" "$label" "$known"
      xfail=$((xfail + 1))
    else
      printf 'FAIL  %-16s %s\n' "$t" "$label"
      printf '      want: %s\n' "$(tr '\n' ' ' < "$WORK/$t.want")"
      printf '      got:  %s\n' "$(tr '\n' ' ' < "$WORK/$t.got")"
      fail=$((fail + 1))
    fi
  done
done
echo "pass=$pass fail=$fail xfail=$xfail xpass=$xpass"
[[ $fail -eq 0 ]]
