#!/usr/bin/env bash
#
# macOS memory-safety check for Pepper.
#
# AddressSanitizer's runtime deadlocks at startup under AppleClang on recent
# macOS, so this uses Apple's Guard Malloc (libgmalloc) instead. Guard Malloc
# places every allocation on its own page and makes freed pages inaccessible,
# so use-after-free, double-free, and buffer overruns fault immediately.
#
# Usage:
#   scripts/memcheck-macos.sh [build-dir]
#
# build-dir defaults to "build-debug-nosan" (a sanitizer-free Debug build, which
# keeps assertions on). Build it first, e.g.:
#   cmake --preset debug-nosan && cmake --build --preset debug-nosan
#
# Exits non-zero if any program crashes or any test fails under Guard Malloc.

set -u

BUILD_DIR="${1:-build-debug-nosan}"
GMALLOC="/usr/lib/libgmalloc.dylib"
ROOT="$(cd "$(dirname "$0")/.." && pwd)" || exit 2
cd "$ROOT" || exit 2

if [[ ! -f "$GMALLOC" ]]; then
    echo "error: Guard Malloc ($GMALLOC) not found — this script requires macOS." >&2
    exit 2
fi
if [[ ! -d "$BUILD_DIR" ]]; then
    echo "error: build directory '$BUILD_DIR' not found. Build it first." >&2
    exit 2
fi

# Strong Guard Malloc settings: scribble freed memory and guard allocation edges.
export DYLD_INSERT_LIBRARIES="$GMALLOC"
export MallocScribble=1
export MallocGuardEdges=1

fail=0
test_count=0

run_guarded() {
    # $1 = label, rest = command
    local label="$1"; shift
    local out
    out="$("$@" 2>&1)"
    local rc=$?
    # Guard Malloc traps memory errors with SIGSEGV/SIGBUS (rc >= 128).
    if [[ $rc -ge 128 ]]; then
        echo "FAIL (signal $((rc - 128))): $label"
        echo "$out" | grep -iE 'GuardMalloc|pointer|freed|bounds' | head -5
        fail=1
    elif [[ $rc -ne 0 ]]; then
        echo "FAIL (exit $rc): $label"
        echo "$out" | tail -3
        fail=1
    else
        echo "ok: $label"
    fi
}

echo "== Test binaries under Guard Malloc =="
for t in "$BUILD_DIR"/tests/test_*; do
    [[ -x "$t" && ! -d "$t" ]] || continue
    ((test_count += 1))
    run_guarded "$(basename "$t")" "$t"
done
if [[ $test_count -eq 0 ]]; then
    echo "FAIL: no test executables found in '$BUILD_DIR/tests'."
    fail=1
fi

echo ""
echo "== Example programs under Guard Malloc =="
# Skip the stress_* benchmarks: under Guard Malloc every allocation gets its own
# page, so their large workloads exhaust memory (OOM) on constrained CI runners.
# Correctness of those programs is covered by the normal Release run.
for f in examples/*.poodle; do
    case "$(basename "$f")" in
        stress_*) continue ;;
    esac
    run_guarded "$f" "$BUILD_DIR/pepper" "$f"
done

echo ""
if [[ $fail -eq 0 ]]; then
    echo "All clear: no memory errors detected under Guard Malloc."
else
    echo "Memory errors detected — see failures above."
fi
exit $fail
