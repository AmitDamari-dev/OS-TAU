#!/usr/bin/env bash
# package_submission.sh - Tel Aviv University Moodle Submission Packaging Script
# Course: Operating Systems (0512.4402) - Homework 2

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_HW2="$(cd "${SCRIPT_DIR}/.." && pwd)"
SRC_DIR="${ROOT_HW2}/src"

if [ $# -lt 1 ] || [ $# -gt 2 ]; then
    echo "Usage: $0 <id1> [id2]" >&2
    exit 1
fi

ID1="$1"
if [ $# -eq 2 ]; then
    ID2="$2"
    SUBMISSION_NAME="hw2_${ID1}_${ID2}"
else
    SUBMISSION_NAME="hw2_${ID1}"
fi

TAR_FILE="${SUBMISSION_NAME}.tgz"
WORK_DIR="$(mktemp -d)"
VERIFY_DIR=""
trap 'rm -rf "${WORK_DIR}" "${VERIFY_DIR}"' EXIT

FILES=(Makefile hw2.h hw2.c queue.c counters.c worker.c test.txt)
for file in "${FILES[@]}"; do
    if [ ! -f "${SRC_DIR}/${file}" ]; then
        echo "ERROR: Missing ${SRC_DIR}/${file}" >&2
        exit 1
    fi
done

STAGING_DIR="${WORK_DIR}/${SUBMISSION_NAME}"
mkdir -p "${STAGING_DIR}"
for file in "${FILES[@]}"; do
    cp "${SRC_DIR}/${file}" "${STAGING_DIR}/"
    sed -i 's/\r$//' "${STAGING_DIR}/${file}"
done

rm -f "${STAGING_DIR}"/*.o "${STAGING_DIR}/hw2"

OUTPUT_TAR="${ROOT_HW2}/${TAR_FILE}"
(cd "${WORK_DIR}" && tar -zcvf "${OUTPUT_TAR}" "${SUBMISSION_NAME}")

echo ""
echo "=== Archive Contents ==="
tar -tzvf "${OUTPUT_TAR}"

echo ""
echo "=== Verifying extracted build, run, and clean in /tmp ==="
VERIFY_DIR="$(mktemp -d /tmp/tau_verify_hw2_XXXXXX)"
tar -zxvf "${OUTPUT_TAR}" -C "${VERIFY_DIR}" >/dev/null

EXTRACTED="${VERIFY_DIR}/${SUBMISSION_NAME}"
[ -d "${EXTRACTED}" ] || { echo "ERROR: Missing ${SUBMISSION_NAME} dir in archive"; exit 1; }

make -C "${EXTRACTED}" clean >/dev/null 2>&1 || true
make -C "${EXTRACTED}"
[ -x "${EXTRACTED}/hw2" ] || { echo "ERROR: make did not produce hw2"; exit 1; }

RUN_DIR="${VERIFY_DIR}/run"
mkdir -p "${RUN_DIR}"
(cd "${RUN_DIR}" && "${EXTRACTED}/hw2" "${EXTRACTED}/test.txt" 4 4 1)

[ "$(tr -d '\r\n' < "${RUN_DIR}/count00.txt")" = "9" ] || { echo "ERROR: count00.txt != 9"; exit 1; }
[ "$(tr -d '\r\n' < "${RUN_DIR}/count01.txt")" = "5" ] || { echo "ERROR: count01.txt != 5"; exit 1; }
[ "$(tr -d '\r\n' < "${RUN_DIR}/count02.txt")" = "4" ] || { echo "ERROR: count02.txt != 4"; exit 1; }
[ "$(tr -d '\r\n' < "${RUN_DIR}/count03.txt")" = "3" ] || { echo "ERROR: count03.txt != 3"; exit 1; }
[ "$(wc -l < "${RUN_DIR}/stats.txt")" -eq 5 ] || { echo "ERROR: stats.txt != 5 lines"; exit 1; }

make -C "${EXTRACTED}" clean
if [ -f "${EXTRACTED}/hw2" ] || ls "${EXTRACTED}"/*.o >/dev/null 2>&1; then
    echo "ERROR: make clean left build artifacts behind" >&2
    exit 1
fi

echo ""
echo "SUCCESS: ${OUTPUT_TAR} verified cleanly."
