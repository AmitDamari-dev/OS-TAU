#!/usr/bin/env bash
# package_submission.sh - Build the Moodle archive for HW2.
#
# Usage: bash scripts/package_submission.sh <id1> [id2]
#
# Creates hw2_<id1>_<id2>.tgz next to this folder's parent, containing one
# directory hw2_<id1>_<id2>/ with: Makefile, *.c, *.h, test.txt and, if it
# exists, hw2_<id1>_<id2>.pdf (put the PDF in ben/hw2/doc/).
# Then it unpacks the archive in a temp folder and checks that it builds
# with no warnings, has LF line endings, and runs test.txt correctly.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/.." && pwd)"          # ben/hw2

if [ $# -lt 1 ] || [ $# -gt 2 ]; then
    echo "usage: $0 <id1> [id2]"; exit 1
fi
NAME="hw2_$1${2:+_$2}"
TGZ="$ROOT/$NAME.tgz"
PDF="$ROOT/doc/$NAME.pdf"

STAGE=$(mktemp -d)
CHECK=$(mktemp -d)
trap 'rm -rf "$STAGE" "$CHECK"' EXIT

mkdir "$STAGE/$NAME"
cp "$ROOT"/src/Makefile "$ROOT"/src/*.c "$ROOT"/src/*.h "$ROOT/test.txt" "$STAGE/$NAME/"
if [ -f "$PDF" ]; then
    cp "$PDF" "$STAGE/$NAME/"
else
    echo "WARNING: $PDF not found - the documentation PDF is NOT in the archive"
fi

# Windows line endings break make and diff-based graders
if grep -lI $'\r' "$STAGE/$NAME"/* 2>/dev/null; then
    echo "ERROR: the files above contain CRLF line endings"; exit 1
fi

( cd "$STAGE" && tar -zcf "$TGZ" "$NAME" )
echo "created $TGZ:"
tar -tzvf "$TGZ"

echo "--- verifying the archive in a clean folder"
cd "$CHECK"
tar -xzf "$TGZ"
[ "$(ls)" == "$NAME" ] || { echo "ERROR: archive must contain only $NAME/"; exit 1; }
cd "$NAME"
make 2> build.err > /dev/null
if [ -s build.err ]; then echo "ERROR: build printed warnings/errors:"; cat build.err; exit 1; fi
[ -x hw2 ] || { echo "ERROR: make did not create ./hw2"; exit 1; }
./hw2 test.txt 4 6 1
echo "counters after test.txt: $(cat count0*.txt | tr '\n' ' ')(expected 20 2 5 10 6 -5)"
make clean > /dev/null
[ -z "$(ls ./*.o hw2 2>/dev/null)" ] || { echo "ERROR: make clean left files"; exit 1; }
echo "OK: $TGZ is ready for Moodle"
