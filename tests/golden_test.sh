#!/usr/bin/env bash
#
# Golden-output regression tests for deterministic example programs.
#
# Usage:
#   golden_test.sh <pepper-binary>            # run: diff output against tests/golden/*.out
#   golden_test.sh <pepper-binary> --record   # regenerate the golden files
#
# Excludes examples whose output is non-deterministic (random, clock, args).

set -u

PEPPER="${1:?usage: golden_test.sh <pepper-binary> [--record]}"
MODE="${2:-run}"
DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$DIR/.." && pwd)"
GOLDEN="$DIR/golden"

EXAMPLES="hello fizzbuzz primes fibonacci sorting breeds closures demo \
nqueens knapsack lcs edit_distance graph_bfs astar dijkstra error_handling \
pipeline lambdas enums"

mkdir -p "$GOLDEN"
fail=0

for name in $EXAMPLES; do
    src="$ROOT/examples/$name.poodle"
    if [ ! -f "$src" ]; then
        echo "MISSING SOURCE: $name"; fail=1; continue
    fi
    # Compare stdout only; diagnostics (and any sanitizer output in Debug CI
    # builds) go to stderr and are not part of a program's golden output.
    if ! out="$("$PEPPER" "$src" 2>/dev/null)"; then
        echo "FAILED: $name"
        fail=1
        continue
    fi
    gold="$GOLDEN/$name.out"

    if [ "$MODE" = "--record" ]; then
        printf '%s\n' "$out" > "$gold"
        echo "recorded: $name"
    else
        if [ ! -f "$gold" ]; then
            echo "NO GOLDEN: $name (run with --record)"; fail=1; continue
        fi
        if [ "$out" != "$(cat "$gold")" ]; then
            echo "MISMATCH: $name"
            diff <(printf '%s\n' "$out") "$gold" | head -12
            fail=1
        else
            echo "ok: $name"
        fi
    fi
done

if [ "$MODE" != "--record" ] && [ $fail -eq 0 ]; then
    echo "All golden outputs match."
fi
exit $fail
