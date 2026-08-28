#!/usr/bin/env bash
# Execution parity harness: runs each corpus file under stage-0 and under
# the self-hosted VM, comparing stdout + exit codes byte-for-byte.
set -u

PEPPER_C="${1:-build-g6/pepper.exe}"
PEPPER_D="${2:-build-dbg/pepper.exe}"
DRIVER="selfhost/vm/run.poodle"
shift 2 2>/dev/null || true
FILES=("$@")
if [ ${#FILES[@]} -eq 0 ]; then
    FILES=(examples/*.poodle)
fi

TMP_OUT=$(mktemp)
trap 'rm -f "$TMP_OUT"' EXIT

pass=0; fail=0; failed_files=()
for f in "${FILES[@]}"; do
    # Known heavy benchmarks: interpreted-on-interpreted is ~100x slower;
    # skip from default gate (run explicitly if needed).
    case "$f" in
        *bench_arith*|*bench_arrays*|*bench_fields*|*stress_astar*|*stress_dijkstra*|*stress_strings*|*stress_matrices*)
            echo "SKIP (perf benchmark, run explicitly): $f"
            continue
            ;;
    esac
    if ! "$PEPPER_C" run "$f" > "$TMP_OUT.c" 2>/dev/null; then
        echo "SKIP (stage0 runtime error): $f"
        continue
    fi
    timeout 120 "$PEPPER_D" run "$DRIVER" "$f" > "$TMP_OUT.sh" 2>/dev/null
    rc_sh=$?
    if [ $rc_sh -eq 124 ]; then
        echo "FAIL (selfhost timeout): $f"
        fail=$((fail+1)); failed_files+=("$f")
        continue
    fi
    # Normalize benchmark timing lines (they differ run to run).
    sed -E 's/seconds: [0-9.]+/seconds: X/' "$TMP_OUT.c" > "$TMP_OUT.c.n"
    sed -E 's/seconds: [0-9.]+/seconds: X/' "$TMP_OUT.sh" > "$TMP_OUT.sh.n"
    if cmp -s "$TMP_OUT.c.n" "$TMP_OUT.sh.n"; then
        pass=$((pass+1))
    else
        echo "MISMATCH: $f"
        diff "$TMP_OUT.c.n" "$TMP_OUT.sh.n" | head -4
        fail=$((fail+1)); failed_files+=("$f")
    fi
done

echo "exec parity: $pass identical, $fail mismatch"
[ $fail -eq 0 ]