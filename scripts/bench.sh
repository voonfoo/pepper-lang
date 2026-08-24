#!/usr/bin/env bash
# Run the internal-timing benchmarks and print a compact table.
# Usage: scripts/bench.sh [pepper-binary]
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PEPPER="${1:-$ROOT/build/pepper}"

if [ ! -x "$PEPPER" ]; then
    echo "error: Pepper binary '$PEPPER' is missing or not executable." >&2
    exit 2
fi

for b in bench_arith bench_strings bench_arrays bench_fields; do
    src="$ROOT/examples/$b.poodle"
    if [ ! -f "$src" ]; then
        echo "error: expected benchmark '$src' is missing." >&2
        exit 2
    fi
    echo "== $b =="
    if ! out="$("$PEPPER" "$src" 2>&1)"; then
        printf '%s\n' "$out" >&2
        exit 1
    fi
    printf '%s\n' "$out" | grep -E "seconds|seconds:"
done
