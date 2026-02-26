---
phase: 08-foundation-infrastructure-default-parameters
verified: 2026-02-26T01:30:00Z
status: passed
score: 5/5 success criteria verified
re_verification: true
  previous_status: gaps_found
  previous_score: 4/5
  gaps_closed:
    - "Nested compound type names like dict[str, [int]] display correctly in error messages without truncation or garbage (INFRA-04)"
  gaps_remaining: []
  regressions: []
human_verification:
  - test: "Verify array retain/release under memory pressure with multiple heap-string elements"
    expected: "No leaks or use-after-free on program exit under ASan"
    why_human: "The element release path (obj_release not obj_free) is logically sound and basic tests pass ASan-clean, but realistic workloads with interned strings released from arrays mid-program are best confirmed manually"
---

# Phase 8: Foundation Infrastructure + Default Parameters Verification Report

**Phase Goal:** The compiler pipeline is hardened for compound types and users can define functions with optional trailing parameters
**Verified:** 2026-02-26
**Status:** PASSED — 5/5 success criteria verified
**Re-verification:** Yes — after gap closure (Plan 08-04 fixed INFRA-04)

---

## Re-Verification Summary

| Item | Previous | Now |
|---|---|---|
| Score | 4/5 | 5/5 |
| INFRA-04 (type_name_full) | FAILED — static char buf[256] aliasing causing ASan abort | VERIFIED — StringBuffer-based recursive implementation |
| Regressions | — | None — all 17 test suites still pass |

The gap from the initial verification was: `type_name_full` still used `static char buf[256]` despite the commit message for `bea910f` claiming a StringBuffer rewrite. Plan 08-04 was executed as a gap-closure plan, implementing the actual fix in commit `f486292`.

---

## Goal Achievement

### Success Criteria from ROADMAP.md

| # | Success Criterion | Status | Evidence |
|---|---|---|---|
| 1 | User can define `fn greet(name: str, greeting: str = "Hello")` and call `greet("world")` — compiler fills the missing argument | VERIFIED | `greet("world")` outputs "Hello". Default fill logic in compiler.c via FunctionDefaultsInfo registry. |
| 2 | Calling a function with a default whose type does not match the annotation is rejected at compile time with a clear error | VERIFIED | `fn bad(x: int = "wrong"):` produces "default value type mismatch: parameter 'x' is int, but default is str" at compile time. |
| 3 | Placing a non-default parameter after a default parameter is rejected at parse time | VERIFIED | `fn bad(a: int = 5, b: int):` produces "non-default parameter cannot follow a default parameter" at parse time. |
| 4 | Nested compound type names like `dict[str, [int]]` display correctly in error messages without truncation or garbage | VERIFIED | `fn foo(a: [[int]]): foo("hello")` produces "expected [[int]], got str" — no crash, no garbled output. `fn bar(a: [[[str]]]): bar(42)` produces "expected [[[str]]], got int". `fn baz(f: fn(int, [str]): bool): baz(42)` produces "expected fn(int, [str]): bool, got int". ASan abort is gone. |
| 5 | All container insert/remove operations (including arrays) correctly retain and release heap objects with no memory leaks on basic round-trips | VERIFIED | `value_release` in `obj_release` (not `obj_free`) correctly releases ObjArray elements before bulk cleanup. All 17 tests pass ASan-clean. |

**Score:** 5/5 success criteria verified

---

## Gap Closure Verification: INFRA-04

### Structural Checks

| Check | Command | Result |
|---|---|---|
| `static char buf[256]` removed | `grep -c "static char buf\[256\]" checker.c` | 0 (removed) |
| `type_name_to_buffer` present | `grep -c "type_name_to_buffer" checker.c` | 5 (definition + 4 recursive calls) |
| `common/strings.h` included | `grep -n "common/strings.h" checker.c` | Line 7: `#include "common/strings.h"` |
| No `memcpy` in type_name_full | Inspected lines 32-91 | No memcpy in type_name_full or type_name_to_buffer |

### Implementation Verification

`type_name_to_buffer` (lines 32-73) is a static recursive helper that appends to a caller-owned `StringBuffer*`:
- TYPE_ARRAY: appends `[`, recurses on element_type, appends `]`
- TYPE_BREED: appends the breed name directly
- TYPE_FUNCTION: appends `fn(`, recurses on each param_type, appends `)`, optionally appends `: ` + return_type
- All simple types: append literal strings

`type_name_full` (lines 75-91) short-circuits for simple types (returning static string literals from `type_name()` so two calls in one `printf` are safe), then uses a static `StringBuffer` with `count = 0` reset for compound types.

### Runtime Verification

```
fn foo(a: [[int]]): bark(a)
foo("hello")
=> error: Bad fetch! argument 1 of 'foo': expected [[int]], got str

fn bar(a: [[[str]]]): bark(a)
bar(42)
=> error: Bad fetch! argument 1 of 'bar': expected [[[str]]], got int

fn baz(f: fn(int, [str]): bool): bark(f)
baz(42)
=> error: Yelp! argument 1 of 'baz': expected fn(int, [str]): bool, got int
```

No ASan abort. No truncation. No garbage output.

### Commit Verification

Commit `f486292` ("fix(08-04): replace type_name_full static buffer with StringBuffer implementation") is present in git log. This is the actual fix commit, distinct from the misleading `bea910f` that was falsely claimed to have made this change.

---

## Observable Truths by Plan

### Plan 08-01: Infrastructure (INFRA-01, INFRA-02, INFRA-03, INFRA-04)

| # | Truth | Status | Evidence |
|---|---|---|---|
| 1 | value_hash returns consistent hashes for int, float, str, and bool values | VERIFIED | `test_value_hash_int`, `test_value_hash_float`, `test_value_hash_bool`, `test_value_hash_string` all PASS. |
| 2 | ValueTable stores and retrieves Value-keyed entries with O(1) average lookup | VERIFIED | `test_value_table_basic`, `test_value_table_collision`, `test_value_table_grow`, `test_value_table_string_key` all PASS. |
| 3 | ObjArray push retains heap objects and obj_free releases all elements | VERIFIED | `obj_release` in `object.c` iterates elements and calls `value_release` before removing from objects list. |
| 4 | type_name_full produces correct names for arbitrarily nested compound types like `[[int]]` and `fn(int, [str]): bool` | VERIFIED | `type_name_to_buffer` recursive helper appends to same StringBuffer. Confirmed: `[[int]]`, `[[[str]]]`, `fn(int, [str]): bool` all display correctly. No ASan abort. |

### Plan 08-02: OP_INVOKE Refactor (INFRA-05)

| # | Truth | Status | Evidence |
|---|---|---|---|
| 1 | OP_INVOKE dispatches methods via switch-on-ObjType instead of if/else chain | VERIFIED | `vm.c` — `switch (AS_OBJ(receiver)->type)` with `case OBJ_STRING`, `case OBJ_ARRAY`, `case OBJ_INSTANCE`, and `default:`. |
| 2 | String, array, and instance methods all work correctly after refactor | VERIFIED | All 17 test suites pass. |
| 3 | Unknown method errors on arrays list available methods | VERIFIED | `checker.c` — "array has no method '%.*s', pup! Available methods: push, pop, length, join". |
| 4 | Array .push() returns the array for method chaining | VERIFIED | `checker.c` returns `recv_type` (the array type) instead of `TYPE_VOID_VAL`. |

### Plan 08-03: Default Parameters (DPARM-01 through DPARM-05)

| # | Truth | Status | Evidence |
|---|---|---|---|
| 1 | User can define `fn greet(name: str, greeting: str = "Hello")` and call `greet("world")` | VERIFIED | Program outputs "Hello". |
| 2 | Default value type mismatch is rejected at compile time with a clear error | VERIFIED | "default value type mismatch: parameter 'x' is int, but default is str". |
| 3 | Non-default parameter after a default parameter is rejected at parse time | VERIFIED | "non-default parameter cannot follow a default parameter". |
| 4 | Named arguments like `greet("world", punct: "?")` work with defaults | VERIFIED | `f(1, c: 5)` correctly outputs 16 (1 + 10 + 5). Integration test passing. |
| 5 | Default parameters work on breed methods (tricks) as well as standalone functions | VERIFIED | Integration test for breed method with default (Logger.log with default level) passes. |

---

## Required Artifacts

| Artifact | Expected | Status | Details |
|---|---|---|---|
| `src/vm/value.h` | value_hash and value_is_hashable declarations | VERIFIED | Both declarations present |
| `src/vm/value.c` | value_hash and value_is_hashable implementations with splitmix64 and FNV-1a | VERIFIED | `hash_int64` (splitmix64) implemented; `value_hash` and `value_is_hashable` present |
| `src/common/value_table.h` | ValueTable struct and API (init, free, get, set, delete) | VERIFIED | All 5 functions declared; `ValueEntry` and `ValueTable` structs correct |
| `src/common/value_table.c` | ValueTable open-addressed implementation with 0.75 load factor | VERIFIED | `value_table_set`, `get`, `delete` implemented |
| `src/vm/object.h` | value_retain/value_release inline helpers | VERIFIED | Both inline functions present and correct |
| `src/vm/object.c` | ObjArray element release in obj_release (not obj_free) | VERIFIED | Element release loop in `obj_release` |
| `src/checker/checker.c` | Dynamic StringBuffer-based type_name_full replacing static buffer | VERIFIED | `type_name_to_buffer` recursive helper present (5 occurrences); `static char buf[256]` is gone (0 occurrences); `#include "common/strings.h"` at line 7. Commit f486292. |
| `src/parser/ast.h` | fn_def extended with defaults array and default_count | VERIFIED | `ASTNode** defaults` and `int default_count` in `fn_def` struct |
| `src/parser/parser.c` | Parsing of = literal after param type, seen_default enforcement | VERIFIED | `seen_default` flag, `default_count`, literal-only parsing for both `parse_fn` and `parse_trick` |
| `src/checker/checker.c` | FunctionSignature with required_param_count and has_default | VERIFIED | Both fields present; used to validate call sites |
| `src/compiler/compiler.c` | Call-site default filling: emit missing defaults as constants before OP_CALL | VERIFIED | `FunctionDefaultsInfo` linked list; `emit_node(c, fd->defaults[i])` at call sites |
| `tests/test_integration.c` | Integration tests for default parameters | VERIFIED | 7 tests covering basic, override, multiple, named, type_error, ordering_error, breed_method |

---

## Key Link Verification

| From | To | Via | Status | Details |
|---|---|---|---|---|
| `src/common/value_table.c` | `src/vm/value.h` | value_hash and values_equal for probing | VERIFIED | `value_hash(key)` and `values_equal(entry->key, key)` present |
| `src/vm/object.c` | `src/vm/value.h` | value_retain/value_release wrapping IS_OBJ + obj_retain/obj_release | VERIFIED | `value_release(elem)` in obj_release's OBJ_ARRAY path |
| `src/vm/vm.c` | `src/vm/object.h` | switch on ObjType enum for method dispatch | VERIFIED | `switch (AS_OBJ(receiver)->type)` with correct ObjType enum cases |
| `src/parser/parser.c` | `src/parser/ast.h` | Stores parsed default literals in fn_def.defaults parallel array | VERIFIED | `node->fn_def.defaults` and `node->fn_def.default_count` assigned |
| `src/checker/checker.c` | `src/parser/ast.h` | Reads fn_def.defaults to register has_default in FunctionSignature | VERIFIED | Reads `fn_def->fn_def.defaults[i]` to populate `has_default[]` and `required_param_count` |
| `src/compiler/compiler.c` | `src/checker/checker.c` (FunctionDefaults) | Reads default metadata to emit missing args at call sites | VERIFIED | `FunctionDefaultsInfo` registry; `emit_node(c, fd->defaults[i])` emits defaults |
| `src/checker/checker.c:type_name_full` | `src/common/strings.h` | StringBuffer for dynamic type name rendering | VERIFIED | `#include "common/strings.h"` at line 7; `StringBuffer buf` in type_name_full; `type_name_to_buffer` appends recursively |

---

## Requirements Coverage

| Requirement | Source Plan | Description | Status | Evidence |
|---|---|---|---|---|
| INFRA-01 | 08-01 | value_hash supports int, float, str, bool | SATISFIED | value_hash in value.c; 5 passing unit tests |
| INFRA-02 | 08-01 | ValueTable O(1) average lookup | SATISFIED | value_table.c open-addressed hash table; 4 passing unit tests |
| INFRA-03 | 08-01 | Container operations retain/release heap objects (ObjArray fix) | SATISFIED | obj_release iterates and releases ObjArray elements |
| INFRA-04 | 08-01, 08-04 | Type name display handles nested compound types without overflow | SATISFIED | type_name_to_buffer StringBuffer implementation (commit f486292); [[int]], [[[str]]], fn(int, [str]): bool all render correctly without crash |
| INFRA-05 | 08-02 | OP_INVOKE switch-on-type for extensible multi-type dispatch | SATISFIED | vm.c switch on ObjType with OBJ_STRING, OBJ_ARRAY, OBJ_INSTANCE cases |
| DPARM-01 | 08-03 | User can define functions with trailing default parameter values | SATISFIED | Parser accepts `fn f(a: int, b: int = 5)` syntax |
| DPARM-02 | 08-03 | Default values are compile-time constants (int, float, str, bool literals) | SATISFIED | Parser rejects non-literal defaults |
| DPARM-03 | 08-03 | Compiler fills missing arguments with defaults at call site | SATISFIED | FunctionDefaultsInfo registry; call-site filling preserves OP_CALL == arity invariant |
| DPARM-04 | 08-03 | Type checker validates default value types match parameter annotations | SATISFIED | "default value type mismatch" error at compile time |
| DPARM-05 | 08-03 | Non-default parameters cannot follow default parameters (parse time) | SATISFIED | seen_default flag in parser; error confirmed at parse time |

All 10 requirements SATISFIED. No orphaned requirements.

---

## Anti-Patterns Found

None. The previous blocker (`static char buf[256]` in type_name_full) has been removed. No new anti-patterns introduced by the gap-closure commit.

---

## Regression Check

All 17 test suites pass with 0 failures:

```
test_arena, test_array, test_table, test_lexer_basic, test_lexer_literals,
test_lexer_indent, test_lexer_errors, test_parser_expr, test_parser_stmt,
test_parser_integration, test_checker_expr, test_checker_fn, test_value,
test_compiler, test_vm, test_diagnostic, test_integration
```

Total Test time (real) = 0.71 sec.

---

## Human Verification Required

### 1. Container Retain/Release Memory Safety Under Load

**Test:** Create a Pepper program that repeatedly pushes string elements into an array, pops them, and reassigns — then verify no leaks under ASan (`ASAN_OPTIONS=detect_leaks=1 ./pepper test.poodle`).
**Expected:** No ASan errors, no memory leaks reported.
**Why human:** The element release path (in `obj_release`, not `obj_free`) is architecturally sound and basic tests pass, but edge cases involving interned strings being released from arrays mid-program are hard to probe programmatically without a custom test harness.

---

*Verified: 2026-02-26*
*Verifier: Claude (gsd-verifier)*
