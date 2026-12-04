#!/usr/bin/env bash
# Stage 3 test: build test_counters (with and without the mutex) and run both.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$HERE/../src"
CFLAGS="-Wall -Wextra -Werror -pedantic -std=c99 -D_POSIX_C_SOURCE=200809L -g -pthread"
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

gcc $CFLAGS -o "$WORK/tc"      "$HERE/test_counters.c" "$SRC/counters.c" || exit 1
gcc $CFLAGS -DNO_LOCK -o "$WORK/tc_nolock" "$HERE/test_counters.c" "$SRC/counters.c" || exit 1

cd "$WORK"
echo "=== with mutex (8 threads x 200) ==="
./tc 8 200; RC=$?
echo "--- file content check:"; cat -A count00.txt count01.txt
echo "=== WITHOUT mutex (demonstration, expected to FAIL) ==="
./tc_nolock 8 200 | head -4
exit $RC
