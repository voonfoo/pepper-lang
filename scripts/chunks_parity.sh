#!/usr/bin/env bash
# Chunk-dump parity harness: compares stage-0's `--dump-chunks` recursive
# disassembly against the self-hosted compiler's output for each corpus file.
# Byte-identical output required (opcode streams, pool order, jump offsets).
set -u

PEPPER_C="${1:-build-g6/pepper.exe}"
PEPPER_D="${2:-build-dbg/pepper.exe}"
DRIVER="selfhost/codegen/dump_chunks.poodle"
shift 2 2>/dev/null || true
FILES=("$@")
if [ ${#FILES[@]} -eq 0 ]; then
    FILES=(examples/*.poodle)
fi

TMP_OUT=$(mktemp)
trap 'rm -f "$TMP_OUT"' EXIT

pass=0; fail=0; failed_files=()
for f in "${FILES[@]}"; do
    if ! "$PEPPER_C" --dump-chunks "$f" > "$TMP_OUT.c" 2>/dev/null; then
        echo "SKIP (stage0 compile error): $f"
        continue
    fi
    if ! "$PEPPER_D" run "$DRIVER" "$f" > "$TMP_OUT.sh" 2>/dev/null; then
        echo "FAIL (selfhost error): $f"
        fail=$((fail+1)); failed_files+=("$f")
        continue
    fi
    if cmp -s "$TMP_OUT.c" "$TMP_OUT.sh"; then
        pass=$((pass+1))
    else
        echo "MISMATCH: $f"
        diff "$TMP_OUT.c" "$TMP_OUT.sh" | head -6
        fail=$((fail+1)); failed_files+=("$f")
    fi
done

echo "chunks parity: $pass identical, $fail mismatch"
[ $fail -eq 0 ]