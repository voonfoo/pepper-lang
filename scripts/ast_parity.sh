#!/usr/bin/env bash
# AST parity harness: compares stage-0 --dump-ast vs selfhost parser (ast_dump.poodle)
# for every example. Exits nonzero on any mismatch.
set -u
cd "$(dirname "$0")/.."
PEPPER=${PEPPER:-build-dbg/pepper.exe}
SELFHOST="selfhost/parser/ast_dump.poodle"
TMP_DIR=${TMP_DIR:-$(mktemp -d)}
pass=0; fail=0
for f in examples/*.poodle; do
    "$PEPPER" --dump-ast "$f" 2>/dev/null 1>"$TMP_DIR/c_ast.txt"
    "$PEPPER" run "$SELFHOST" "$f" >"$TMP_DIR/sh_ast.txt" 2>&1
    if diff -q "$TMP_DIR/c_ast.txt" "$TMP_DIR/sh_ast.txt" >/dev/null; then
        pass=$((pass+1))
    else
        fail=$((fail+1))
        echo "AST MISMATCH: $f"
        diff "$TMP_DIR/c_ast.txt" "$TMP_DIR/sh_ast.txt" | head -20
    fi
done
echo "AST parity: $pass pass, $fail fail"
[ "$fail" -eq 0 ]