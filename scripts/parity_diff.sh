#!/usr/bin/env bash
# Differential parity check: compare dumps produced by two pepper binaries,
# or by one binary against pre-made reference dumps.
#
# Usage:
#   scripts/parity_diff.sh <binA> <binB> <mode: tokens|ast> <files...>
#   scripts/parity_diff.sh <binA> --vs-dir <refdir> <mode> <files...>
#
# Prints PASS/FAIL per file plus a summary. Exits non-zero on any mismatch.
set -u

TMPDIR_P=$(mktemp -d)
trap 'rm -rf "$TMPDIR_P"' EXIT

VS_DIR=""
if [ "${1:-}" = "--vs-dir" ]; then
    VS_DIR=$2
    shift 2
fi

if [ "$#" -lt 3 ] || [ "$VS_DIR" != "" -a "$#" -lt 3 ]; then
    echo "usage: parity_diff.sh <binA> <binB> <mode> <files...>" >&2
    echo "       parity_diff.sh --vs-dir <refdir> <binA> <mode> <files...>" >&2
    exit 2
fi

if [ "$VS_DIR" != "" ]; then
    REFDIR=$VS_DIR
    BINA=$1
    MODE=$2
    shift 2
else
    BINA=$1
    BINB=$2
    MODE=$3
    shift 3
fi

case "$MODE" in
    tokens|ast) ;;
    *) echo "parity_diff.sh: mode must be 'tokens' or 'ast'" >&2; exit 2 ;;
esac

scripts/dump.sh "$BINA" "$MODE" "$TMPDIR_P/a" "$@" || exit 2

pass=0
fail=0
for f in "$@"; do
    base=$(basename "$f" .poodle)
    if [ "$VS_DIR" != "" ]; then
        ref="$REFDIR/$base.$MODE.txt"
        [ -f "$ref" ] || { echo "FAIL $f (missing reference $ref)"; fail=$((fail+1)); continue; }
        cmp -s "$TMPDIR_P/a/$base.$MODE.txt" "$ref"
    else
        scripts/dump.sh "${BINB:?}" "$MODE" "$TMPDIR_P/b" "$f" || exit 2
        cmp -s "$TMPDIR_P/a/$base.$MODE.txt" "$TMPDIR_P/b/$base.$MODE.txt"
    fi
    if [ $? -eq 0 ]; then
        echo "PASS $f"
        pass=$((pass+1))
    else
        echo "FAIL $f"
        fail=$((fail+1))
    fi
done

echo "----------------------------------------"
echo "parity($MODE): $pass passed, $fail failed"
[ "$fail" -eq 0 ]
