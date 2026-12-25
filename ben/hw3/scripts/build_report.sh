#!/usr/bin/env bash
# build_report.sh - fill the ids into doc/report.html and make the PDF.
# The ids are taken from the name of the HW2 report in the repo.
set -euo pipefail
cd "$(dirname "$0")/.."
IDS=$(basename ../hw2/doc/hw2_*_*.pdf .pdf | sed 's/^hw2_//')
NAME="hw3_$IDS"
sed "s/ID1/${IDS%_*}/; s/ID2/${IDS#*_}/" doc/report.html > "doc/$NAME.html"
for b in google-chrome google-chrome-stable chromium chromium-browser; do
    if command -v "$b" > /dev/null; then
        "$b" --headless --disable-gpu --no-pdf-header-footer --print-to-pdf-no-header \
             --print-to-pdf="$PWD/doc/$NAME.pdf" "file://$PWD/doc/$NAME.html" 2> /dev/null || true
        [ -s "doc/$NAME.pdf" ] && { echo "OK: doc/$NAME.pdf"; exit 0; }
    fi
done
echo "No Chrome here. Print it from Firefox and save it as:"
echo "$PWD/doc/$NAME.pdf"
firefox "file://$PWD/doc/$NAME.html" > /dev/null 2>&1 &
