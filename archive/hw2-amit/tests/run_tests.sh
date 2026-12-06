#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC_DIR="$(cd "$SCRIPT_DIR/../src" && pwd)"
HW2_BIN="$SRC_DIR/hw2"
TEST_TXT="$SRC_DIR/test.txt"

TMP_ROOT="$(mktemp -d /tmp/hw2_tests_XXXXXX)"
trap 'rm -rf "$TMP_ROOT"' EXIT

fail() {
    echo "FAIL: $1" >&2
    exit 1
}

echo "=== Building hw2 ==="
make -C "$SRC_DIR" clean
make -C "$SRC_DIR"

echo ""
echo "=== Test 1: test.txt with log_enabled=1 (4 threads, 4 counters) ==="
T1="$TMP_ROOT/t1"
mkdir -p "$T1"
(cd "$T1" && "$HW2_BIN" "$TEST_TXT" 4 4 1)

[ "$(tr -d '\r\n' < "$T1/count00.txt")" = "9" ] || fail "count00.txt expected 9, got $(cat "$T1/count00.txt")"
[ "$(tr -d '\r\n' < "$T1/count01.txt")" = "5" ] || fail "count01.txt expected 5, got $(cat "$T1/count01.txt")"
[ "$(tr -d '\r\n' < "$T1/count02.txt")" = "4" ] || fail "count02.txt expected 4, got $(cat "$T1/count02.txt")"
[ "$(tr -d '\r\n' < "$T1/count03.txt")" = "3" ] || fail "count03.txt expected 3, got $(cat "$T1/count03.txt")"

[ -f "$T1/stats.txt" ] || fail "stats.txt missing"
[ "$(wc -l < "$T1/stats.txt")" -eq 5 ] || fail "stats.txt should have 5 lines"
grep -q '^total running time: [0-9]\+ milliseconds$' "$T1/stats.txt" || fail "bad stats line 1"
grep -q '^sum of jobs turnaround time: [0-9]\+ milliseconds$' "$T1/stats.txt" || fail "bad stats line 2"
grep -q '^min job turnaround time: [0-9]\+ milliseconds$' "$T1/stats.txt" || fail "bad stats line 3"
grep -q '^average job turnaround time: [0-9]\+\.[0-9]\+ milliseconds$' "$T1/stats.txt" || fail "bad stats line 4"
grep -q '^max job turnaround time: [0-9]\+ milliseconds$' "$T1/stats.txt" || fail "bad stats line 5"

[ -f "$T1/dispatcher.txt" ] || fail "dispatcher.txt missing"
DISP_LINES="$(grep -c '^TIME [0-9]\+: read cmd line: ' "$T1/dispatcher.txt")"
[ "$DISP_LINES" -eq 10 ] || fail "dispatcher.txt expected 10 entries, got $DISP_LINES"

for i in 00 01 02 03; do
    [ -f "$T1/thread${i}.txt" ] || fail "thread${i}.txt missing"
done

START_CNT="$(cat "$T1"/thread*.txt | grep -c 'START job ')"
END_CNT="$(cat "$T1"/thread*.txt | grep -c 'END job ')"
[ "$START_CNT" -eq 7 ] || fail "expected 7 START job lines, got $START_CNT"
[ "$END_CNT" -eq 7 ] || fail "expected 7 END job lines, got $END_CNT"

echo "PASS: Test 1"
echo "--- Sample stats.txt ---"
cat "$T1/stats.txt"
echo "--- Sample dispatcher.txt (first 4 lines) ---"
head -n 4 "$T1/dispatcher.txt"
echo "--- Sample thread00.txt ---"
cat "$T1/thread00.txt"

echo ""
echo "=== Test 2: test.txt with log_enabled=0 ==="
T2="$TMP_ROOT/t2"
mkdir -p "$T2"
(cd "$T2" && "$HW2_BIN" "$TEST_TXT" 4 4 0)

[ ! -e "$T2/dispatcher.txt" ] || fail "dispatcher.txt should not exist when log_enabled=0"
if ls "$T2"/thread*.txt >/dev/null 2>&1; then
    fail "thread*.txt should not exist when log_enabled=0"
fi
[ "$(tr -d '\r\n' < "$T2/count00.txt")" = "9" ] || fail "t2 count00.txt expected 9"
[ "$(tr -d '\r\n' < "$T2/count01.txt")" = "5" ] || fail "t2 count01.txt expected 5"
[ "$(tr -d '\r\n' < "$T2/count02.txt")" = "4" ] || fail "t2 count02.txt expected 4"
[ "$(tr -d '\r\n' < "$T2/count03.txt")" = "3" ] || fail "t2 count03.txt expected 3"
[ -f "$T2/stats.txt" ] || fail "t2 stats.txt missing"
echo "PASS: Test 2"

echo ""
echo "=== Test 3: Concurrency stress test (16 threads, 1 counter) ==="
T3="$TMP_ROOT/t3"
mkdir -p "$T3"
for _ in $(seq 1 20); do
    echo "worker repeat 25; increment 0" >> "$T3/stress.txt"
    echo "worker repeat 25; decrement 0" >> "$T3/stress.txt"
done
(cd "$T3" && "$HW2_BIN" "$T3/stress.txt" 16 1 0)
[ "$(tr -d '\r\n' < "$T3/count00.txt")" = "0" ] || fail "stress count00.txt expected 0, got $(cat "$T3/count00.txt")"
echo "PASS: Test 3"

echo ""
echo "=== Test 4: Edge cases ==="
T4A="$TMP_ROOT/t4a"
mkdir -p "$T4A"
cat > "$T4A/disp_only.txt" <<'EOF'
dispatcher_msleep 5
dispatcher_wait
EOF
(cd "$T4A" && "$HW2_BIN" "$T4A/disp_only.txt" 2 1 0)
grep -q '^average job turnaround time: 0\.000000 milliseconds$' "$T4A/stats.txt" || fail "zero-job avg expected 0.000000"

T4B="$TMP_ROOT/t4b"
mkdir -p "$T4B"
echo "worker repeat 0; increment 0" > "$T4B/rep0.txt"
(cd "$T4B" && "$HW2_BIN" "$T4B/rep0.txt" 2 1 0)
[ "$(tr -d '\r\n' < "$T4B/count00.txt")" = "0" ] || fail "repeat 0 expected count00.txt=0"

T4C="$TMP_ROOT/t4c"
mkdir -p "$T4C"
if (cd "$T4C" && "$HW2_BIN" 2>/dev/null); then
    fail "expected non-zero exit on missing CLI args"
fi
if (cd "$T4C" && "$HW2_BIN" "$TEST_TXT" 5000 1 0 2>/dev/null); then
    fail "expected non-zero exit on num_threads > 4096"
fi
if (cd "$T4C" && "$HW2_BIN" "$TEST_TXT" 4294967297 1 0 2>/dev/null); then
    fail "expected non-zero exit on 64-bit wraparound num_threads"
fi

T4D="$TMP_ROOT/t4d"
mkdir -p "$T4D"
printf "worker repeat 10; decrement 0\ndispatcher_wait\nworker increment 0\n" > "$T4D/neg.txt"
(cd "$T4D" && "$HW2_BIN" "$T4D/neg.txt" 2 1 0)
[ "$(tr -d '\r\n' < "$T4D/count00.txt")" = "-9" ] || fail "negative truncation expected -9, got $(cat "$T4D/count00.txt")"

T4E="$TMP_ROOT/t4e"
mkdir -p "$T4E"
echo "worker increment 0" > "$T4E/zero_t.txt"
(cd "$T4E" && timeout 3 "$HW2_BIN" "$T4E/zero_t.txt" 0 1 0 2>/dev/null) || fail "0-thread worker job deadlocked or failed"
[ "$(tr -d '\r\n' < "$T4E/count00.txt")" = "0" ] || fail "0-thread count00.txt expected 0"
echo "PASS: Test 4"

echo ""
echo "=== Test 5: FD exhaustion regression (ulimit -n 1024, 1500 threads, log_enabled=1) ==="
T5_FD="$TMP_ROOT/t5_fd"
mkdir -p "$T5_FD"
printf "dispatcher_msleep 150\nworker increment 0\n" > "$T5_FD/fd.txt"
(cd "$T5_FD" && ulimit -n 1024 && "$HW2_BIN" "$T5_FD/fd.txt" 1500 1 1)
[ "$(tr -d '\r\n' < "$T5_FD/count00.txt")" = "1" ] || fail "fd test count00.txt expected 1, got $(cat "$T5_FD/count00.txt")"
LOG_CNT="$(ls "$T5_FD"/thread*.txt | wc -l)"
[ "$LOG_CNT" -eq 1500 ] || fail "expected 1500 thread log files, got $LOG_CNT"
echo "PASS: Test 5"

echo ""
echo "=== Test 5: Valgrind memory/leak check ==="
if command -v valgrind >/dev/null 2>&1; then
    T5="$TMP_ROOT/t5"
    mkdir -p "$T5"
    (cd "$T5" && valgrind --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all --error-exitcode=1 "$HW2_BIN" "$TEST_TXT" 4 4 1)
    echo "PASS: Test 5 (valgrind clean)"
else
    echo "SKIP: valgrind not installed in WSL"
fi

echo ""
echo "ALL TESTS PASSED!"
