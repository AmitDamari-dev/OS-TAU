#!/usr/bin/env bash
# run_all.sh - Full HW2 check of ANY implementation, given its source folder.
#
# Usage:  bash tests/run_all.sh [SRC_DIR]        (default: ../src next to this script)
#   e.g.  bash tests/run_all.sh ~/OS-TAU/ben/hw2/src
#         bash tests/run_all.sh ~/OS-TAU/hw2/src       (Amit's version)
#
# Steps: build (warnings = failure) -> make clean -> stage 4 tests -> stage 5 tests
#        -> valgrind memcheck / helgrind / drd.
# The source folder is copied first, so the tree under test is never modified.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$(realpath "${1:-$HERE/../src}")"

# 4096 threads need more tasks than a GNOME Terminal scope allows (2272 on the
# course VM). If the limit is too low, re-run this script in a bigger scope.
PIDS_MAX=$(cat "/sys/fs/cgroup$(cut -d: -f3 /proc/self/cgroup)/pids.max" 2>/dev/null || echo max)
if [ "${RUN_ALL_SCOPED:-0}" != 1 ] && [ "$PIDS_MAX" != max ] && [ "$PIDS_MAX" -lt 4500 ] \
   && command -v systemd-run > /dev/null; then
    echo "(pids.max=$PIDS_MAX is too low for 4096 threads: re-running in a systemd scope)"
    exec systemd-run --user --scope --quiet -p TasksMax=4500 \
         env RUN_ALL_SCOPED=1 bash "$0" "$SRC"
fi

BUILD=$(mktemp -d)
trap 'rm -rf "$BUILD"' EXIT
RESULTS=()
FAILED=0
record() {  # record <name> <ok 0/1> <detail>
    if [ "$2" -eq 0 ]; then RESULTS+=("PASS  $1  $3"); else RESULTS+=("FAIL  $1  $3"); FAILED=1; fi
}

echo "=================== source: $SRC"
cp -r "$SRC"/. "$BUILD"/
cd "$BUILD"
rm -f ./*.o hw2

echo "=================== 1. build"
make > build.out 2> build.err; RC=$?
cat build.out build.err
WARN=$(grep -ci 'warning' build.err)
[ $RC -eq 0 ] && [ -x hw2 ]; record "make builds ./hw2" $? "(rc=$RC)"
[ "$WARN" -eq 0 ]; record "no compiler warnings" $? "($WARN)"
FLAGS=$(grep -E '^CFLAGS' Makefile | head -1)
echo "$FLAGS" | grep -q -- '-Wall' && echo "$FLAGS" | grep -q -- '-Werror'
record "Makefile uses -Wall -Werror" $? ""
cp hw2 hw2.keep
make clean > /dev/null 2>&1
LEFT=$(ls ./*.o hw2 2>/dev/null | wc -l)
[ "$LEFT" -eq 0 ]; record "make clean removes hw2 and .o" $? "($LEFT left)"
mv hw2.keep hw2
REAL="$BUILD/hw2"

if [ ! -x "$REAL" ]; then
    echo "no binary, stopping"; printf '%s\n' "${RESULTS[@]}"; exit 1
fi

# Every run goes through a 30 s timeout, so a deadlocked version (e.g. a
# worker that never wakes up at shutdown) fails the test instead of hanging.
HW2="$BUILD/hw2_timeout"
printf '#!/bin/sh\nexec timeout 30 "%s" "$@"\n' "$REAL" > "$HW2"
chmod +x "$HW2"

echo "=================== 2. stage 4 tests (queue, workers, dispatcher)"
bash "$HERE/run_stage4.sh" "$HW2" | tee s4.out
record "stage 4 tests" "${PIPESTATUS[0]}" "($(tail -1 s4.out))"

echo "=================== 3. stage 5 tests (logs, stats)"
bash "$HERE/run_stage5.sh" "$HW2" 2>/dev/null | tee s5.out
record "stage 5 tests" "${PIPESTATUS[0]}" "($(tail -1 s5.out))"

echo "=================== 4. valgrind"
if command -v valgrind > /dev/null; then
    mkdir -p vg && cd vg
    { for i in $(seq 40); do echo "worker increment 0; repeat 3; decrement 1; msleep 1"; done
      echo "dispatcher_wait"; echo "worker increment 1"; echo "dispatcher_msleep 5"
      for i in $(seq 10); do echo "worker increment 1"; done; } > vg.txt
    timeout 120 valgrind -q --error-exitcode=9 --leak-check=full --errors-for-leak-kinds=definite,indirect \
        "$REAL" vg.txt 4 2 1 2> memcheck.log
    record "memcheck: no memory errors / leaks" $? ""
    timeout 120 valgrind -q --tool=helgrind --error-exitcode=9 "$REAL" vg.txt 4 2 1 2> helgrind.log
    record "helgrind: no data races / lock misuse" $? ""
    timeout 120 valgrind -q --tool=drd --error-exitcode=9 "$REAL" vg.txt 4 2 1 2> drd.log
    record "drd: no data races" $? ""
    for f in memcheck.log helgrind.log drd.log; do
        [ -s "$f" ] && { echo "--- $f (first 30 lines)"; head -30 "$f"; }
    done
    cd ..
else
    echo "valgrind not installed, skipped"
fi

echo
echo "=================== SUMMARY for $SRC"
printf '%s\n' "${RESULTS[@]}"
exit $FAILED
