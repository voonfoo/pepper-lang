#!/usr/bin/env bash
# Types parity harness: compares stage-0 `--dump-types` output against the
# self-hosted checker (selfhost/checker/dump_types.poodle) for every example.
# Files where the self-hosted checker reports an error are listed as TODO
# (checker subset still growing); files that check clean must be identical.
set -u
cd "$(dirname "$0")/.."
PEPPER=${PEPPER:-build-dbg/pepper.exe}
SELFHOST="selfhost/checker/dump_types.poodle"
TMP=${TMP_DIR:-$(mktemp -d)}
pass=0; fail=0; todo=0
for f in examples/*.poodle; do
    "$PEPPER" --dump-types "$f" 1>"$TMP/c.txt" 2>/dev/null
    "$PEPPER" run "$SELFHOST" "$f" >"$TMP/s.txt" 2>&1
    if grep -q "^error:" "$TMP/s.txt" || grep -q "parse error" "$TMP/s.txt"; then
        todo=$((todo+1))
        echo "TODO (unsupported construct): $f"
        continue
    fi
    if diff -q "$TMP/c.txt" "$TMP/s.txt" >/dev/null; then
        pass=$((pass+1))
    else
        fail=$((fail+1))
        echo "TYPES MISMATCH: $f"
        diff "$TMP/c.txt" "$TMP/s.txt" | head -10
    fi
done
echo "types parity: $pass identical, $todo todo, $fail mismatch"
[ "$fail" -eq 0 ]