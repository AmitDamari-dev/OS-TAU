#!/usr/bin/env bash
# Stage 4 tests: queue, workers, dispatcher_msleep / dispatcher_wait.
# Usage: run_stage4.sh [path/to/hw2]   (default: ../src/hw2)
# Takes the binary as an argument so the same tests can run on any version.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
HW2="$(realpath "${1:-$HERE/../src/hw2}")"
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
cd "$WORK"
PASS=0; FAIL=0

check() {   # check <name> <actual> <expected>
    if [ "$2" == "$3" ]; then echo "PASS  $1"; PASS=$((PASS+1))
    else echo "FAIL  $1: got '$2', expected '$3'"; FAIL=$((FAIL+1)); fi
}
in_range() {  # in_range <name> <value> <min> <max>
    if [ "$2" -ge "$3" ] && [ "$2" -le "$4" ]; then echo "PASS  $1 ($2 ms)"; PASS=$((PASS+1))
    else echo "FAIL  $1: $2 ms, expected $3..$4"; FAIL=$((FAIL+1)); fi
}
ms_now() { date +%s%3N; }
run_ms() {  # run_ms <args...> -> prints wall ms of one hw2 run
    local t0; t0=$(ms_now); "$HW2" "$@" > /dev/null; echo $(( $(ms_now) - t0 ))
}

echo "== 1. 1000 x increment, 8 threads"
for i in $(seq 1000); do echo "worker increment 0"; done > t1.txt
"$HW2" t1.txt 8 1 0; check "exit code" $? 0
check "count00" "$(cat count00.txt)" 1000

echo "== 2. repeat + decrement, 4 threads"
for i in $(seq 20); do echo "worker increment 3; repeat 100; increment 1; decrement 2"; done > t2.txt
"$HW2" t2.txt 4 4 0
check "count01" "$(cat count01.txt)" 2000
check "count02" "$(cat count02.txt)" -2000
check "count03" "$(cat count03.txt)" 20

echo "== 3. parallelism: 8 x msleep 500"
for i in $(seq 8); do echo "worker msleep 500"; done > t3.txt
in_range "8 threads run in parallel"  "$(run_ms t3.txt 8 0 0)" 450 900
in_range "1 thread runs serially"      "$(run_ms t3.txt 1 0 0)" 3900 4600

echo "== 4. dispatcher_wait waits for RUNNING jobs, not only queued ones"
# All 4 jobs are picked up at once by 8 threads, so the queue is empty while
# they still run. A wait that only checks the queue would give ~300 ms.
{ for i in 1 2 3 4; do echo "worker msleep 300"; done; echo "dispatcher_wait";
  for i in 1 2 3 4; do echo "worker msleep 300"; done; } > t4.txt
in_range "two rounds of 300"   "$(run_ms t4.txt 8 0 0)" 550 900

echo "== 5. edge cases must not hang: wait with no jobs, empty file"
printf 'dispatcher_wait\ndispatcher_wait\n' > t5.txt
: > t5e.txt
timeout 5 "$HW2" t5.txt 4 0 0; check "wait with no jobs" $? 0
timeout 5 "$HW2" t5e.txt 4 0 0; check "empty command file" $? 0

echo "== 6. dispatcher_msleep"
printf 'dispatcher_msleep 400\nworker increment 0\n' > t6.txt
in_range "dispatcher sleeps" "$(run_ms t6.txt 4 1 0)" 380 700

echo "== 7. 4096 threads"
for i in $(seq 100); do echo "worker increment 0"; done > t7.txt
"$HW2" t7.txt 4096 1 0; check "exit code" $? 0
check "count00" "$(cat count00.txt)" 100

echo "== 8. no busy waiting: 100 idle threads + sleeping dispatcher for 2s"
printf 'worker msleep 2000\ndispatcher_msleep 2000\n' > t8.txt
TIMEFORMAT='%U %S'
CPU=$( { time "$HW2" t8.txt 100 0 0 > /dev/null; } 2>&1 )
CPU_MS=$(echo "$CPU" | awk '{printf "%d", ($1 + $2) * 1000}')
in_range "CPU time (user+sys)" "$CPU_MS" 0 200

echo "== 9. invalid lines are skipped, run continues"
printf 'worker increment 0\nworker increment 99\nbogus\nworker increment 0\n' > t9.txt
"$HW2" t9.txt 2 1 0 2> err.txt
check "count00" "$(cat count00.txt)" 2
check "errors printed" "$(wc -l < err.txt)" 2

echo
echo "TOTAL: $PASS passed, $FAIL failed"
[ "$FAIL" -eq 0 ]
