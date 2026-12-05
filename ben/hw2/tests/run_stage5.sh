#!/usr/bin/env bash
# Stage 5 tests: log files and stats.txt.
# Usage: run_stage5.sh [path/to/hw2]   (default: ../src/hw2)
# On the course VM run it inside a bigger cgroup scope (test 5 uses 4096 threads):
#   systemd-run --user --scope -p TasksMax=4500 bash tests/run_stage5.sh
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
    if [ "$2" -ge "$3" ] && [ "$2" -le "$4" ]; then echo "PASS  $1 ($2)"; PASS=$((PASS+1))
    else echo "FAIL  $1: $2, expected $3..$4"; FAIL=$((FAIL+1)); fi
}
stat_val() { sed -n "$1p" stats.txt | awk '{print $(NF-1)}'; }   # number before "milliseconds"
clean() { rm -f dispatcher.txt thread*.txt stats.txt count*.txt; }

echo "== 1. log_enabled=0: no log files, stats.txt still written"
printf 'worker increment 0\n' > t1.txt
clean; "$HW2" t1.txt 4 1 0
check "no dispatcher.txt" "$(ls dispatcher.txt 2>/dev/null | wc -l)" 0
check "no threadXX.txt"   "$(ls thread*.txt 2>/dev/null | wc -l)" 0
check "stats.txt has 5 lines" "$(wc -l < stats.txt)" 5

echo "== 2. stats.txt format (exact text, %lld / %f)"
check "line 1" "$(sed -n 1p stats.txt | sed -E 's/[0-9]+/N/')" "total running time: N milliseconds"
check "line 2" "$(sed -n 2p stats.txt | sed -E 's/[0-9]+/N/')" "sum of jobs turnaround time: N milliseconds"
check "line 3" "$(sed -n 3p stats.txt | sed -E 's/[0-9]+/N/')" "min job turnaround time: N milliseconds"
check "line 4" "$(sed -n 4p stats.txt | sed -E 's/[0-9]+\.[0-9]{6}/F/')" "average job turnaround time: F milliseconds"
check "line 5" "$(sed -n 5p stats.txt | sed -E 's/[0-9]+/N/')" "max job turnaround time: N milliseconds"

echo "== 3. log files: one per thread, START/END per job, dispatcher logs every line"
{ echo "worker msleep 100; increment 0"; echo "worker repeat 3; increment 1"; echo "";
  echo "dispatcher_msleep 50"; echo "bogus"; echo "worker   msleep 50 ;decrement 0"; echo "dispatcher_wait"; } > t3.txt
clean; "$HW2" t3.txt 4 2 1 2>/dev/null
check "threadXX.txt files"     "$(ls thread*.txt | tr '\n' ' ')" "thread00.txt thread01.txt thread02.txt thread03.txt "
check "dispatcher.txt lines"   "$(wc -l < dispatcher.txt)" 7
check "dispatcher line format" "$(grep -cE '^TIME [0-9]+: read cmd line: ' dispatcher.txt)" 7
check "dispatcher keeps original text" "$(sed -n 6p dispatcher.txt | sed -E 's/^TIME [0-9]+: //')" "read cmd line: worker   msleep 50 ;decrement 0"
check "START lines" "$(cat thread*.txt | grep -cE '^TIME [0-9]+: START job worker ')" 3
check "END lines"   "$(cat thread*.txt | grep -cE '^TIME [0-9]+: END job worker ')" 3
check "START/END text matches job" "$(cat thread*.txt | grep -c 'job worker   msleep 50 ;decrement 0$')" 2
check "jobs counted in stats" "$(cat thread*.txt | grep -c END)" 3
DMS=$(grep 'msleep 50 ;' dispatcher.txt | awk '{print $2}' | tr -d :)
in_range "dispatcher_msleep delayed next read (ms)" "$DMS" 50 90

echo "== 4. turnaround includes queue time: 1 thread, 3 x msleep 200"
for i in 1 2 3; do echo "worker msleep 200"; done > t4.txt
clean; "$HW2" t4.txt 1 0 1
MIN=$(stat_val 3); MAX=$(stat_val 5); SUM=$(stat_val 2)
in_range "min >= 200 (first job: 200 + startup)" "$MIN" 200 400
in_range "max - min ~400 (2 jobs of queue wait)" "$((MAX - MIN))" 390 520
in_range "sum - 3*min ~600 (0+200+400 of waiting)" "$((SUM - 3 * MIN))" 590 800
in_range "total >= max" "$(( $(stat_val 1) - $(stat_val 5) ))" 0 50
AVG=$(sed -n 4p stats.txt | awk '{printf "%d", $5}')
in_range "avg = sum/3" "$AVG" $(( $(stat_val 2) / 3 - 1 )) $(( $(stat_val 2) / 3 + 1 ))
for f in thread00.txt; do
    check "per-thread log order" "$(awk '{print $3}' $f | tr '\n' ' ')" "START END START END START END "
done

echo "== 5. 4096 threads with logs (needs ~4100 open files)"
for i in $(seq 50); do echo "worker increment 0"; done > t5.txt
clean; "$HW2" t5.txt 4096 1 1; check "exit code" $? 0
check "thread log files" "$(ls thread*.txt | wc -l)" 4096
check "last one is thread4095.txt" "$(ls thread4095.txt 2>/dev/null)" "thread4095.txt"
check "count00" "$(cat count00.txt)" 50

echo "== 7. hard open-files limit of 1024 with 4096 threads (Amit's fd test)"
for i in $(seq 50); do echo "worker increment 0"; done > t7.txt
clean; ( ulimit -n 1024; "$HW2" t7.txt 4096 1 1 2> err7.txt ); check "exit code" $? 0
check "count00 (no lost update)" "$(cat count00.txt)" 50
check "thread log files" "$(ls thread*.txt | wc -l)" 4096
check "START+END lines" "$(cat thread*.txt | wc -l)" 100
check "no errors" "$(wc -l < err7.txt)" 0

echo "== 6. no jobs: stats are zero, no division by zero"
printf 'dispatcher_msleep 10\n' > t6.txt
clean; "$HW2" t6.txt 2 0 0
check "sum 0" "$(stat_val 2)" 0
check "avg 0.000000" "$(sed -n 4p stats.txt)" "average job turnaround time: 0.000000 milliseconds"

echo
echo "TOTAL: $PASS passed, $FAIL failed"
[ "$FAIL" -eq 0 ]
