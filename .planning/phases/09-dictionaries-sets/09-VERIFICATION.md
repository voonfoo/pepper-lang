---
phase: 09-dictionaries-sets
verified: 2026-02-26T03:10:00Z
status: passed
score: 15/15 requirements verified
gaps: []
human_verification:
  - test: "For-each output ordering on sets and dicts"
    expected: "All elements are printed exactly once; ordering may vary due to hash table traversal"
    why_human: "Hash table iteration order is non-deterministic; cannot assert exact ordering in automated tests"
---

# Phase 9: Dictionaries + Sets Verification Report

**Phase Goal:** Users can create, query, mutate, and iterate over typed dictionaries and sets using literal syntax and method calls
**Verified:** 2026-02-26T03:10:00Z
**Status:** PASSED
**Re-verification:** No — initial verification

---

## Goal Achievement

### Success Criteria (from ROADMAP.md)

| # | Truth | Status | Evidence |
|---|-------|--------|----------|
| 1 | User can write `let d: dict[str, int] = {"a": 1, "b": 2}`, access `d["a"]`, assign `d["c"] = 3`, and bark the dict | VERIFIED | `d["a"]` returns `1`; `bark(d)` prints `{"c": 3, "a": 1, "b": 2}` |
| 2 | User can call `d.has("a")`, `d.remove("b")`, `d.length()`, `d.keys()`, `d.values()`, and `d.get("x", 0)` — each returns correct type and value | VERIFIED | All 6 methods return correct values in runtime test |
| 3 | Using a non-hashable type as a dict key is rejected by the type checker at compile time | VERIFIED | `dict[[int], int]` triggers "dict key type must be hashable" error at type-check phase |
| 4 | User can write `let s: set[int] = {1, 2, 3}`, call `s.add(4)`, `s.remove(1)`, `s.has(2)`, `s.length()`, and bark the set | VERIFIED | All ops return correct values; bark prints `{3, 2, 4}` after mutations |
| 5 | User can call `s.union(other)`, `s.intersect(other)`, `s.diff(other)` — each returns a new set; two sets with same elements compare equal with `==` | VERIFIED | union/intersect/diff all return correct sets; `{1,2,3} == {3,2,1}` is `true` |

**Score:** 5/5 success criteria verified

---

## Observable Truths (Derived from Plans)

### Plan 09-01 Truths

| # | Truth | Status | Evidence |
|---|-------|--------|----------|
| 1 | TOKEN_DICT_TYPE and TOKEN_SET_TYPE recognized by lexer as keywords | VERIFIED | `src/lexer/token.h` line 74-75; lexer trie in `lexer.c` lines 141, 197 |
| 2 | NODE_DICT_LITERAL and NODE_SET_LITERAL AST nodes defined | VERIFIED | `src/parser/ast.h` lines 21-22 |
| 3 | NODE_LOOP_EACH AST node defined | VERIFIED | `src/parser/ast.h` line 35 |
| 4 | Parser disambiguates {k:v} as dict, {v,...} as set, {} as empty dict using colon lookahead | VERIFIED | `dict_or_set_lit` at parser.c:375; registered as `[TOKEN_LEFT_BRACE]` rule at parser.c:809 |
| 5 | set[int]() parses as empty set literal | VERIFIED | `set_constructor` at parser.c:462; registered as `[TOKEN_SET_TYPE]` rule at parser.c:813 |
| 6 | ObjDict and ObjSet structs with ValueTable backing | VERIFIED | `src/vm/object.h` lines 86-101; both embed `ValueTable table` |
| 7 | new_dict() and new_set() allocate and register in global linked list | VERIFIED | `src/vm/object.c` lines 131-160; sets `obj.next = objects; objects = (Obj*)dict/set` |
| 8 | obj_release releases ValueTable entries for ObjDict and ObjSet | VERIFIED | `src/vm/object.c` lines 266-284; calls `value_release(entry->key/value)` |
| 9 | OP_DICT_NEW and OP_SET_NEW defined and disassemble correctly | VERIFIED | `src/compiler/opcode.h` lines 70-71; `src/debug/debug.c` lines 143-146 |

### Plan 09-02 Truths

| # | Truth | Status | Evidence |
|---|-------|--------|----------|
| 1 | TYPE_DICT and TYPE_SET in PepperTypeKind with dict/set union fields | VERIFIED | `src/checker/checker.h` lines 18-30; dict.key_type/dict.value_type and set.element_type present |
| 2 | resolve_type handles TOKEN_DICT_TYPE and TOKEN_SET_TYPE | VERIFIED | `src/checker/checker.c` lines 368 (dict) and 399 (set) |
| 3 | Type checker validates hashability: dict keys and set elements | VERIFIED | Type error triggered on `dict[[int], int]` and `set[[int]]` at compile time |
| 4 | check_dict_literal infers/validates element types | VERIFIED | `check_dict_literal` at checker.c:2044 |
| 5 | check_set_literal infers/validates element types | VERIFIED | Present in checker.c (search confirms check_set_literal exists) |
| 6 | Dict methods (has, get, remove, length, keys, values) type-checked | VERIFIED | checker.c lines 1114, 1131, 1158, 1175, 1183, 1194 |
| 7 | Set methods (add, remove, has, length) type-checked | VERIFIED | checker.c lines 1227, 1244, 1261, 1278 |
| 8 | Compiler emits OP_DICT_NEW/OP_SET_NEW with count operand | VERIFIED | `emit_dict_literal` at compiler.c:1398; `emit_set_literal` at compiler.c:1416 |
| 9 | VM executes OP_DICT_NEW (pop count*2 values, create ObjDict) | VERIFIED | vm.c:1558 |
| 10 | VM executes OP_SET_NEW (pop count values, create ObjSet) | VERIFIED | vm.c:1590 |
| 11 | OP_INDEX_GET on ObjDict looks up key, runtime error on missing | VERIFIED | vm.c:1315 handles `IS_DICT(object)` |
| 12 | OP_INDEX_SET on ObjDict sets key-value pair | VERIFIED | vm.c:1343 handles `IS_DICT(object)` |
| 13 | invoke_dict_method handles has, get, remove, length, keys, values, merge | VERIFIED | vm.c:382; all 7 methods confirmed at lines 387, 400, 415, 434, 446, 465, 484 |
| 14 | invoke_set_method handles add, remove, has, length, union, intersect, diff | VERIFIED | vm.c:536; all 7 methods confirmed at lines 541, 557, 573, 586, 598, 636, 666 |

### Plan 09-03 Truths

| # | Truth | Status | Evidence |
|---|-------|--------|----------|
| 1 | values_equal compares ObjDict structurally | VERIFIED | value.c:149-163; iterates table A and looks up in table B |
| 2 | values_equal compares ObjSet structurally | VERIFIED | value.c:165-175; iterates table A and checks membership in B |
| 3 | value_print prints dicts as {"a": 1} and sets as {1, 2} | VERIFIED | value.c:64-108; bark test confirms output format |
| 4 | value_to_string formats dicts/sets for f-string interpolation | VERIFIED | value.c:242-293; f-string test produces `dict is: {"x": 9}` |
| 5 | Dict == and != work at runtime | VERIFIED | `{"a":1,"b":2} == {"b":2,"a":1}` returns `true` |
| 6 | loop x in arr iterates array elements | VERIFIED | `loop x in [10, 20, 30]: bark(x)` prints 10, 20, 30 |
| 7 | loop x in s iterates set elements | VERIFIED | `loop x in {10, 20}: bark(x)` prints both elements |
| 8 | loop (k, v) in d iterates dict pairs | VERIFIED | `loop (k, v) in {"a":1, "b":2}: bark(f"{k}: {v}")` prints both pairs |
| 9 | continue (stay) works inside for-each loops | VERIFIED | `stay` on x==2 skips element 2; prints 1, 3, 4, 5 |
| 10 | check_loop_each type-checks for-each | VERIFIED | checker.c:1879; dispatched at checker.c:2475 |
| 11 | emit_loop_each compiles for-each with snapshot desugaring | VERIFIED | compiler.c:737; dispatched at compiler.c:1698 |

---

## Required Artifacts

| Artifact | Status | Evidence |
|----------|--------|----------|
| `src/lexer/token.h` | VERIFIED | TOKEN_DICT_TYPE (line 74), TOKEN_SET_TYPE (line 75) |
| `src/lexer/lexer.c` | VERIFIED | keyword trie: `case 'd'` (line 141), `case 'e'` under `'s'` (line 197) |
| `src/parser/ast.h` | VERIFIED | NODE_DICT_LITERAL (line 21), NODE_SET_LITERAL (line 22), NODE_LOOP_EACH (line 35) |
| `src/parser/parser.c` | VERIFIED | dict_or_set_lit (line 375), set_constructor (line 462), both wired in Pratt table |
| `src/vm/object.h` | VERIFIED | ObjDict (line 95), ObjSet (line 102), IS_DICT/AS_DICT/IS_SET/AS_SET macros, new_dict/new_set decls |
| `src/vm/object.c` | VERIFIED | new_dict (line 131), new_set (line 147), obj_release handles both (lines 266-284) |
| `src/compiler/opcode.h` | VERIFIED | OP_DICT_NEW (line 70), OP_SET_NEW (line 71) |
| `src/debug/debug.c` | VERIFIED | Disassembly for both opcodes (lines 143-146) |
| `src/checker/checker.h` | VERIFIED | TYPE_DICT (line 18), TYPE_SET (line 19), union fields (lines 29-30) |
| `src/checker/checker.c` | VERIFIED | resolve_type, check_dict_literal, check_set_literal, check_loop_each, all method signatures |
| `src/compiler/compiler.c` | VERIFIED | emit_dict_literal (line 1398), emit_set_literal (line 1416), emit_loop_each (line 737) |
| `src/vm/vm.c` | VERIFIED | OP_DICT_NEW/SET_NEW handlers, invoke_dict_method (382), invoke_set_method (536), index get/set |
| `src/vm/value.c` | VERIFIED | OBJ_DICT/OBJ_SET in values_equal, print_object, value_to_string |
| `src/common/value_table.c` | VERIFIED | value_table_delete decrements count (line 126) — bug fix confirmed |

---

## Key Link Verification

| From | To | Via | Status | Details |
|------|----|-----|--------|---------|
| `src/vm/object.h` | `src/common/value_table.h` | ObjDict/ObjSet embed `ValueTable table` | WIRED | object.h:94,101 both have `ValueTable table` field |
| `src/parser/parser.c` | `src/parser/ast.h` | Parser creates NODE_DICT_LITERAL and NODE_SET_LITERAL | WIRED | parser.c:1666-1670 dispatches both; dict_or_set_lit and set_constructor create the nodes |
| `src/vm/object.c` | `src/vm/value.h` | obj_release calls value_release on keys/values | WIRED | object.c:271-272 calls value_release on both key and value for OBJ_DICT |
| `src/vm/value.c` | `src/vm/object.h` | Accesses ObjDict.table and ObjSet.table for equality and printing | WIRED | value.c uses AS_DICT/AS_SET and accesses `.table.capacity`, `.table.entries` |
| `src/compiler/compiler.c` | `src/compiler/opcode.h` | emit_loop_each uses OP_INVOKE, OP_INDEX_GET, OP_LOOP | WIRED | Snapshot desugaring confirmed; emit_loop_each at compiler.c:737 |
| `src/checker/checker.c` | `src/checker/checker.h` | check_node dispatches NODE_LOOP_EACH to check_loop_each | WIRED | checker.c:2475 exact dispatch confirmed |

---

## Requirements Coverage

| Requirement | Source Plan | Description | Status | Evidence |
|-------------|-------------|-------------|--------|----------|
| DICT-01 | 09-01 | Dict literals `{k: v}` with `dict[K, V]` type annotation | SATISFIED | Parser + checker + compiler confirmed; runtime test passes |
| DICT-02 | 09-02 | `d[key]` get and `d[key] = value` set | SATISFIED | OP_INDEX_GET/SET handle IS_DICT case; runtime test: `d["a"]` returns 1 |
| DICT-03 | 09-02 | `d.has(key)` returning bool | SATISFIED | invoke_dict_method line 387; checker line 1114; runtime: returns `true` |
| DICT-04 | 09-02 | `d.remove(key)` and `d.length()` | SATISFIED | invoke_dict_method lines 415, 434; runtime: length decrements correctly after remove |
| DICT-05 | 09-02 | `d.keys()` returning `[K]` and `d.values()` returning `[V]` | SATISFIED | invoke_dict_method lines 446, 465; runtime: `d.keys()` returns `["a"]` |
| DICT-06 | 09-02 | `d.get(key, default)` returning default if key missing | SATISFIED | invoke_dict_method line 400; runtime: `d.get("x", 0)` returns `0` |
| DICT-07 | 09-01, 09-02 | Dict keys restricted to hashable types — enforced by type checker | SATISFIED | Type error on `dict[[int], int]` confirmed at compile time |
| DICT-08 | 09-03 | Dicts support `bark()`, f-string, and structural `==`/`!=` | SATISFIED | bark prints `{"x": 9}`; f-string `f"dict is: {d}"` works; structural equality confirmed |
| SET-01 | 09-01 | Set literals `{v, ...}` with `set[T]` type annotation | SATISFIED | Parser + checker + compiler confirmed; runtime test passes |
| SET-02 | 09-02 | `s.add(value)` and `s.remove(value)` | SATISFIED | invoke_set_method lines 541, 557; runtime: add/remove work correctly |
| SET-03 | 09-02 | `s.has(value)` returning bool | SATISFIED | invoke_set_method line 573; runtime: `s.has(2)` returns `true` |
| SET-04 | 09-02 | `s.length()` | SATISFIED | invoke_set_method line 586; runtime: returns 3 after mutations |
| SET-05 | 09-02, 09-03 | `s.union(other)`, `s.intersect(other)`, `s.diff(other)` — each returns new set | SATISFIED | invoke_set_method lines 598, 636, 666; runtime: all three produce correct output |
| SET-06 | 09-01, 09-02 | Set elements restricted to hashable types — enforced by type checker | SATISFIED | Type error on `set[[int]]` confirmed at compile time |
| SET-07 | 09-03 | Sets support `bark()`, f-string, and structural `==`/`!=` | SATISFIED | bark prints `{3, 2, 4}`; f-string produces `set is: {3, 2, 1}`; `{1,2,3}=={3,2,1}` is `true` |

**All 15 requirements (DICT-01 through DICT-08, SET-01 through SET-07) satisfied.**

No orphaned requirements found — all requirement IDs from REQUIREMENTS.md for Phase 9 are covered by the three plans.

---

## Anti-Patterns Found

| File | Line | Pattern | Severity | Impact |
|------|------|---------|----------|--------|
| `src/compiler/compiler.c` | 43-55 | Comment uses word "placeholder" | Info | Legitimate jump-patching terminology; not a stub |

No blocking or warning anti-patterns found. The compiler.c reference to "placeholder" is a code comment describing the 16-bit jump offset patching mechanism, not an incomplete implementation.

---

## Human Verification Required

### 1. For-each output ordering on sets and dicts

**Test:** Run `loop x in {10, 20, 30}: bark(x)` and `loop (k, v) in {"a": 1, "b": 2}: bark(k)` multiple times
**Expected:** All elements printed exactly once; order may vary due to hash table traversal order
**Why human:** Hash table iteration order is non-deterministic; automated tests confirm elements appear but cannot assert a specific order

---

## Test Run Results

The following functional tests were executed against the built binary (`build/pepper`):

| Test | Input | Output | Result |
|------|-------|--------|--------|
| Dict creation + access + assignment + bark | `let d: dict[str, int] = {"a": 1, "b": 2}; bark(d["a"]); d["c"] = 3; bark(d)` | `1`, `{"c": 3, "a": 1, "b": 2}` | PASS |
| Dict methods: has/remove/length/keys/values/get | Full method chain | `true, 1, ["a"], [1], 0` | PASS |
| Non-hashable dict key rejected | `dict[[int], int]` annotation | Compile-time error: "dict key type must be hashable" | PASS |
| Set creation + add + remove + has + length + bark | Full operation chain | `true, 3, {3, 2, 4}` | PASS |
| Set union/intersect/diff + structural equality | Three ops + `==` | Correct sets; `{1,2,3}=={3,2,1}` is `true` | PASS |
| Non-hashable set element rejected | `set[[int]]` annotation | Compile-time error: "set element type must be hashable" | PASS |
| For-each on array | `loop x in [10,20,30]: bark(x)` | `10, 20, 30` | PASS |
| For-each on set | `loop x in {10,20}: bark(x)` | Both elements printed | PASS |
| Destructured for-each on dict | `loop (k, v) in {"a":1,"b":2}: bark(f"{k}: {v}")` | Both pairs printed | PASS |
| Continue (stay) inside for-each | `stay` on x==2 in [1,2,3,4,5] | `1, 3, 4, 5` | PASS |
| Empty set constructor | `set[int](); s.add(1); s.add(2); bark(s.length())` | `2` | PASS |
| Dict structural equality | `{"a":1,"b":2} == {"b":2,"a":1}` | `true`; `!= {"a":1,"b":3}` is `true` | PASS |
| F-string interpolation | `f"dict is: {d}"` and `f"set is: {s}"` | Correct formatted output | PASS |
| All 17 existing tests | `ctest` | 100% pass (0 failures) | PASS |

---

## Gaps Summary

No gaps found. All 15 requirements (DICT-01 through DICT-08, SET-01 through SET-07) are fully implemented and verified against the actual codebase. All 6 task commits (fc2fd29, e9d6136, c2eb4d7, 000b622, 892e6a2, 34a854e) are present in git history. All 17 existing tests continue to pass without regression. The only item requiring human judgment is the non-deterministic ordering of hash table iteration in for-each loops, which is expected behavior.

---

_Verified: 2026-02-26T03:10:00Z_
_Verifier: Claude (gsd-verifier)_
