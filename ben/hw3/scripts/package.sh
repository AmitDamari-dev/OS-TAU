#!/usr/bin/env bash
# package.sh - build the Moodle archive for HW3 and check it in a clean folder.
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT=$PWD
IDS=$(basename ../hw2/doc/hw2_*_*.pdf .pdf | sed 's/^hw2_//')
NAME="hw3_$IDS"
[ -s "doc/$NAME.pdf" ] || { echo "ERROR: doc/$NAME.pdf is missing"; exit 1; }

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
mkdir "$TMP/$NAME"
cp src/Makefile src/*.c src/*.h "doc/$NAME.pdf" "$TMP/$NAME/"
tar -C "$TMP" -czf "$NAME.tgz" "$NAME"
rm -r "${TMP:?}/$NAME"

cd "$TMP"
tar -xzvf "$ROOT/$NAME.tgz"
cd "$NAME"
make > /dev/null
PORT=$((20000 + RANDOM % 10000))
./hw3server $PORT > server.log &
sleep 0.5
printf 'hi\n!exit\n' | ./hw3client 127.0.0.1 $PORT ben > client.log
sleep 0.2
kill $!
diff client.log <(printf 'ben: hi\nben: !exit\nclient exiting\n')
diff server.log <(printf 'client ben connected from 127.0.0.1\nclient ben disconnected\n')
make clean > /dev/null
[ ! -e hw3server ] && [ ! -e hw3client ] && ! ls ./*.o > /dev/null 2>&1
echo "OK: $ROOT/$NAME.tgz is ready"
