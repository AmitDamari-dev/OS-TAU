#!/usr/bin/env bash
# check_test_txt.sh - run the submitted test.txt and verify the final counters.
# Usage: check_test_txt.sh [path/to/hw2]    (run with 4 threads, 6 counters, logs on)
#
# Expected counters (they do not depend on thread timing, only on the commands):
#   count00 = 1 + 20 - 1      = 20
#   count01 = 2 + 1 - 1       = 2
#   count02 = -1 + 3*2        = 5
#   count03 = 10              = 10
#   count04 = 1 + 5           = 6
#   count05 = -5              = -5
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
HW2="$(realpath "${1:-$HERE/../src/hw2}")"
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
cd "$WORK"
"$HW2" "$HERE/../test.txt" 4 6 1 || { echo "FAIL: exit code $?"; exit 1; }
GOT=$(for i in 0 1 2 3 4 5; do printf '%s ' "$(cat count0$i.txt)"; done)
EXP="20 2 5 10 6 -5 "
echo "counters: $GOT"
echo "stats.txt:"; sed 's/^/    /' stats.txt
echo "jobs in thread logs: $(cat thread*.txt | grep -c END) (expected 9)"
if [ "$GOT" == "$EXP" ] && [ "$(cat thread*.txt | grep -c END)" -eq 9 ]; then echo PASS; else echo "FAIL (expected $EXP)"; exit 1; fi
