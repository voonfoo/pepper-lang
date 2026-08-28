#!/usr/bin/env bash
# Produce deterministic dumps for one or more Pepper source files.
#
# Usage: scripts/dump.sh <pepper-bin> <mode: tokens|ast> <outdir> <files...>
#
# Writes <outdir>/<basename>.<mode>.txt for each input file.
set -u

if [ "$#" -lt 3 ]; then
    echo "usage: dump.sh <pepper-bin> <mode: tokens|ast> <outdir> <files...>" >&2
    exit 2
fi

BIN=$1
MODE=$2
OUTDIR=$3
shift 3

case "$MODE" in
    tokens) FLAG=--dump-tokens ;;
    ast)    FLAG=--dump-ast ;;
    *) echo "dump.sh: mode must be 'tokens' or 'ast'" >&2; exit 2 ;;
esac

mkdir -p "$OUTDIR"

for f in "$@"; do
    base=$(basename "$f" .poodle)
    if ! "$BIN" "$FLAG" "$f" > "$OUTDIR/$base.$MODE.txt"; then
        echo "dump.sh: failed to dump $f ($MODE)" >&2
        exit 2
    fi
done
