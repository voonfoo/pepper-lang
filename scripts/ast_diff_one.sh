#!/usr/bin/env bash
set -u
cd "$(dirname "$0")/.."
PEPPER=${PEPPER:-build-dbg/pepper.exe}
SELFHOST="selfhost/parser/ast_dump.poodle"
TMP=${TMP_DIR:-$(mktemp -d)}
for f in "$@"; do
    "$PEPPER" --dump-ast "$f" 2>"$TMP/c.txt"
    "$PEPPER" run "$SELFHOST" "$f" >"$TMP/s.txt" 2>&1
    if ! diff -q "$TMP/c.txt" "$TMP/s.txt" >/dev/null; then
        python - "$TMP/c.txt" "$TMP/s.txt" "$f" <<'EOF'
import sys
c = open(sys.argv[1], 'rb').read()
s = open(sys.argv[2], 'rb').read()
print(f"=== {sys.argv[3]} (C {len(c)}B, SH {len(s)}B) ===")
n = min(len(c), len(s))
i = 0
while i < n and c[i] == s[i]:
    i += 1
print("first diff at", i)
print("C :", c[max(0,i-30):i+50])
print("SH:", s[max(0,i-30):i+50])
EOF
    fi
done