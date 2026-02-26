---
phase: 10-tuples
verified: 2026-02-26T06:30:00Z
status: passed
score: 26/26 must-haves verified
re_verification: false
---

# Phase 10: Tuples Verification Report

**Phase Goal:** Users can create immutable fixed-size heterogeneous collections, destructure them, and use them as dictionary keys
**Verified:** 2026-02-26T06:30:00Z
**Status:** PASSED
**Re-verification:** No — initial verification

---

## Goal Achievement

### Observable Truths (Plan 10-01)

| # | Truth | Status | Evidence |
|---|-------|--------|----------|
| 1 | NODE_TUPLE_LITERAL and NODE_TUPLE_DESTRUCTURE are defined in the AST | VERIFIED | `src/parser/ast.h` lines 23-24: both enum values present after NODE_SET_LITERAL |
| 2 | Parser produces NODE_TUPLE_LITERAL when it sees a comma after the first expression inside parentheses | VERIFIED | `src/parser/parser.c`: `make_node(p, NODE_TUPLE_LITERAL)` in grouping() when comma detected |
| 3 | (42,) is parsed as a single-element tuple; (42) remains a grouping expression | VERIFIED | Functional test confirmed: `let g: int = (42)` works; `let t: (int,) = (42,)` works |
| 4 | (1, 2, 3) is parsed as a 3-element tuple literal | VERIFIED | End-to-end test: `let t: (int, str, bool) = (42, "hello", true)` compiles and runs |
| 5 | Trailing commas are accepted: (1, 2, 3,) is valid | VERIFIED | Parser code checks `!check(p, TOKEN_RIGHT_PAREN)` before each loop iteration |
| 6 | Tuple type annotations (int, str, bool) parse correctly in parse_type_annotation | VERIFIED | `let t: (int, str, bool) = ...` confirmed working end-to-end |
| 7 | Single-element tuple type (int,) parses correctly; (int) without comma is an error or grouping | VERIFIED | `let s: (int,) = (42,)` test passed |
| 8 | let (x, y) = expr parses as NODE_TUPLE_DESTRUCTURE with 2 names | VERIFIED | `src/parser/parser.c`: `make_node(p, NODE_TUPLE_DESTRUCTURE)` in parse_let_or_mut |
| 9 | let (x, _) = expr parses with underscore wildcard at position 1 | VERIFIED | Functional test: `let (a, _) = (42, "skip")` produces 42 |
| 10 | ObjTuple struct is defined with Obj header, count, and Value* elements | VERIFIED | `src/vm/object.h` lines 107-110: `Obj obj; int count; Value* elements;` |
| 11 | new_tuple() constructor allocates, retains elements, and registers in object linked list | VERIFIED | `src/vm/object.c` lines 162-180: allocation, OBJ_TUPLE type set, linked list prepend, per-element value_retain |
| 12 | obj_release releases tuple elements; obj_free frees the elements array and struct | VERIFIED | `src/vm/object.c` lines 306-309 (obj_release) and 435-440 (obj_free): correct two-phase cleanup |
| 13 | OP_TUPLE_NEW opcode is defined and disassembles correctly | VERIFIED | `src/compiler/opcode.h` line 73; `src/debug/debug.c` lines 159-160 |

### Observable Truths (Plan 10-02)

| # | Truth | Status | Evidence |
|---|-------|--------|----------|
| 14 | TYPE_TUPLE is a PepperTypeKind value with per-element types in a tuple union field | VERIFIED | `src/checker/checker.h` line 20: TYPE_TUPLE; line 32: `struct { PepperType* element_types; int count; } tuple;` |
| 15 | resolve_type handles TOKEN_LEFT_PAREN annotations producing TYPE_TUPLE | VERIFIED | `src/checker/checker.c` line 365: `result.kind = TYPE_TUPLE;` in resolve_type |
| 16 | Tuple literal type checking infers per-element types and produces TYPE_TUPLE | VERIFIED | check_tuple_literal at line 2120; end-to-end tests confirm TYPE_TUPLE returned |
| 17 | Tuple index access with constant integer index returns the position-specific type | VERIFIED | `src/checker/checker.c` line 1580: `return obj_type.tuple.element_types[idx];` |
| 18 | Non-constant tuple index is rejected at compile time | VERIFIED | Functional test: `bark(t[i])` produces "tuple index must be a constant integer, pup!" error |
| 19 | Out-of-bounds constant tuple index is rejected at compile time | VERIFIED | Functional test: `bark(t[5])` on 2-element tuple produces bounds error |
| 20 | Tuple element assignment (t[0] = val) is rejected at compile time by the checker | VERIFIED | Functional test: `t[0] = 99` produces immutability error at compile time |
| 21 | Tuple destructuring validates element count matches tuple size | VERIFIED | check_tuple_destructure lines 2186-2192: count mismatch produces type error |
| 22 | Underscore wildcard in destructuring does not create a binding | VERIFIED | Compiler emits OP_POP for `_`; functional test confirms `_` not accessible |
| 23 | Tuples are hashable when all elements are hashable types (recursive check) | VERIFIED | is_hashable_type_full lines 328-342; dict key test `dict[(int, str), bool]` works |
| 24 | Compiler emits OP_TUPLE_NEW with count operand for tuple literals | VERIFIED | `src/compiler/compiler.c` line 1569: `emit_bytes(c, OP_TUPLE_NEW, (uint8_t)count, ...)` |
| 25 | Compiler emits sequential index-gets for destructuring bindings | VERIFIED | emit_tuple_destructure lines 1596-1609: OP_GET_LOCAL + emit_constant(INT_VAL(i)) + OP_INDEX_GET per slot |
| 26 | VM executes OP_TUPLE_NEW: pops count values, creates ObjTuple | VERIFIED | `src/vm/vm.c` lines 1685-1697: reads count, fills temp[], calls new_tuple, adjusts stack_top |
| 27 | OP_INDEX_GET on ObjTuple returns the element at the given index | VERIFIED | `src/vm/vm.c` lines 1387-1399: IS_TUPLE branch returns tuple->elements[idx] |
| 28 | OP_INDEX_SET on ObjTuple is rejected at runtime with immutability error | VERIFIED | `src/vm/vm.c` lines 1410-1413: IS_TUPLE check produces runtime error |
| 29 | Tuple bark format is (42, "hello", true) | VERIFIED | Functional test output: `(42, "hello", true)` |
| 30 | Tuples support structural equality with == | VERIFIED | `src/vm/value.c` lines 194-201; test `(1,2)==(1,2)` = true, `(1,2)==(1,3)` = false |
| 31 | Tuple hashing uses FNV-1a combination of element hashes | VERIFIED | `src/vm/value.c` lines 381-389: FNV offset 2166136261u, prime 16777619u |
| 32 | Tuple .length() method returns the element count | VERIFIED | invoke_tuple_method lines 722+; functional test `t.length()` = 3 |
| 33 | type_name_to_buffer displays tuple types as (int, str, bool) | VERIFIED | `src/checker/checker.c` lines 76-83: parentheses + comma-separated element names |

**Score:** 33/33 truths verified (plan had 13 + 20 truths across two plans; all passed)

---

## Required Artifacts

### Plan 10-01 Artifacts

| Artifact | Expected | Status | Details |
|----------|----------|--------|---------|
| `src/parser/ast.h` | NODE_TUPLE_LITERAL and NODE_TUPLE_DESTRUCTURE with union fields | VERIFIED | Contains both enum values and tuple_literal/tuple_destructure union fields |
| `src/parser/parser.c` | Modified grouping(), parse_type_annotation, parse_let_or_mut | VERIFIED | Contains NODE_TUPLE_LITERAL and NODE_TUPLE_DESTRUCTURE creation |
| `src/vm/object.h` | OBJ_TUPLE, ObjTuple struct, IS_TUPLE/AS_TUPLE macros, new_tuple declaration | VERIFIED | All present and correct |
| `src/vm/object.c` | new_tuple constructor; obj_release/obj_free for OBJ_TUPLE | VERIFIED | Correct two-phase memory management |
| `src/compiler/opcode.h` | OP_TUPLE_NEW opcode | VERIFIED | Line 73: OP_TUPLE_NEW defined |
| `src/debug/debug.c` | Disassembly for OP_TUPLE_NEW | VERIFIED | Lines 159-160: byte_instruction("OP_TUPLE_NEW", ...) |

### Plan 10-02 Artifacts

| Artifact | Expected | Status | Details |
|----------|----------|--------|---------|
| `src/checker/checker.h` | TYPE_TUPLE in PepperTypeKind; tuple union member | VERIFIED | Line 20 (TYPE_TUPLE) and line 32 (tuple union) |
| `src/checker/checker.c` | resolve_type, check_tuple_literal, check_tuple_destructure, index/assign/hash/method checking | VERIFIED | All functions present and wired into check_node() |
| `src/compiler/compiler.c` | emit_tuple_literal, emit_tuple_destructure, emit_node wiring | VERIFIED | OP_TUPLE_NEW emitted; $tup hidden local pattern used |
| `src/vm/vm.c` | OP_TUPLE_NEW handler, OP_INDEX_GET/SET for OBJ_TUPLE, invoke_tuple_method, OP_INVOKE dispatch | VERIFIED | Contains invoke_tuple_method (length, elements), full dispatch |
| `src/vm/value.c` | value_print, value_to_string, values_equal, value_hash, value_is_hashable for OBJ_TUPLE | VERIFIED | IS_TUPLE branches present in all 5 functions |

---

## Key Link Verification

### Plan 10-01 Key Links

| From | To | Via | Status | Details |
|------|----|-----|--------|---------|
| `src/parser/parser.c` | `src/parser/ast.h` | Parser creates NODE_TUPLE_LITERAL and NODE_TUPLE_DESTRUCTURE nodes | VERIFIED | Both `make_node(p, NODE_TUPLE_LITERAL)` and `make_node(p, NODE_TUPLE_DESTRUCTURE)` present |
| `src/vm/object.c` | `src/vm/value.h` | new_tuple retains elements via value_retain | VERIFIED | `value_retain(elements[i])` in new_tuple; `value_release` in obj_release for OBJ_TUPLE |

### Plan 10-02 Key Links

| From | To | Via | Status | Details |
|------|----|-----|--------|---------|
| `src/checker/checker.c` | `src/checker/checker.h` | TYPE_TUPLE kind used in type checking | VERIFIED | TYPE_TUPLE used at lines 76, 115, 144, 335, 365, 760, 888, 1402, 1560, 2128, 2156, 2173, 2184 |
| `src/compiler/compiler.c` | `src/compiler/opcode.h` | Compiler emits OP_TUPLE_NEW for tuple literals | VERIFIED | `emit_bytes(c, OP_TUPLE_NEW, ...)` at line 1569 |
| `src/vm/vm.c` | `src/vm/object.h` | VM creates ObjTuple via new_tuple and indexes via tuple->elements[idx] | VERIFIED | new_tuple() called in OP_TUPLE_NEW handler; AS_TUPLE used in OP_INDEX_GET |
| `src/vm/value.c` | `src/vm/object.h` | Value functions handle OBJ_TUPLE for print, equality, hash | VERIFIED | IS_TUPLE/AS_TUPLE used in all value functions (print, to_string, equal, hash, is_hashable) |

---

## Requirements Coverage

| Requirement | Source Plan | Description | Status | Evidence |
|-------------|-------------|-------------|--------|----------|
| TUPL-01 | 10-01, 10-02 | User can create tuple literals with (a, b, c) syntax — type is per-position (int, str, bool) | SATISFIED | Parser + checker + compiler + VM all verified; `(42, "hello", true)` end-to-end tested |
| TUPL-02 | 10-02 | User can access tuple elements by constant index t[0] | SATISFIED | check_index_expr constant-only check; VM OP_INDEX_GET for OBJ_TUPLE; `t[0]` returns 42 |
| TUPL-03 | 10-01, 10-02 | User can destructure tuples with let (x, y) = t binding each element to a variable | SATISFIED | NODE_TUPLE_DESTRUCTURE parsed; check_tuple_destructure; emit_tuple_destructure with $tup hidden local |
| TUPL-04 | 10-02 | Tuples are immutable — mutation rejected at compile time and runtime | SATISFIED | check_assign rejects t[0]=val at compile time; OP_INDEX_SET for IS_TUPLE produces runtime error |
| TUPL-05 | 10-02 | Tuples are hashable when all elements are hashable (can be used as dict keys) | SATISFIED | is_hashable_type_full recursive check; value_is_hashable for OBJ_TUPLE; dict[(int,str),bool] tested |
| TUPL-06 | 10-02 | Tuples support bark(), f-string interpolation, and structural equality | SATISFIED | value_print (bark), value_to_string (f-string `f"... {t}"`), values_equal (== comparison) all implemented |

All 6 requirements (TUPL-01 through TUPL-06) from REQUIREMENTS.md are satisfied. No orphaned requirements found.

---

## Anti-Patterns Found

No anti-patterns were identified in any of the 11 modified files:
- No TODO/FIXME/HACK/PLACEHOLDER comments in tuple-related code paths
- No stub implementations (empty returns, console-log-only handlers)
- No orphaned wiring (all artifacts are imported and dispatched through check_node/emit_node/OP_INVOKE)

---

## Human Verification Required

The following behaviors are confirmed by automated functional tests and do not require additional human verification. All critical behaviors were directly exercised:

1. `(42, "hello", true)` — bark output format confirmed via program output
2. `t[0]` returning 42, `t[1]` returning "hello" — confirmed
3. `t.length()` returning 3 — confirmed
4. `let (x, y, z) = t` destructuring — x=42 confirmed
5. `let (a, _) = (1, 2)` wildcard — a=1 confirmed
6. `(1,2)==(1,2)` true / `(1,2)==(1,3)` false — confirmed
7. `dict[(int, str), bool]` with tuple keys — confirmed
8. `t[0] = 99` compile-time rejection — confirmed
9. `t[5]` out-of-bounds compile-time rejection — confirmed
10. `t[i]` non-constant index compile-time rejection — confirmed
11. f-string interpolation `f"tuple is {t}"` — confirmed as `tuple is (1, "hello")`

---

## Commit Verification

All 4 commits documented in SUMMARYs are verified in the git log:

| Commit | Plan | Description |
|--------|------|-------------|
| `01034a0` | 10-01 Task 1 | feat(10-01): add AST nodes and parser support for tuples |
| `cefe84f` | 10-01 Task 2 | feat(10-01): add ObjTuple runtime object, OP_TUPLE_NEW opcode, and debug disassembly |
| `5df83f7` | 10-02 Task 1 | feat(10-02): add TYPE_TUPLE to checker with full type system integration |
| `5a19300` | 10-02 Task 2 | feat(10-02): add tuple compilation, VM execution, and value operations |

---

## Test Suite

All 17 existing tests pass with zero regressions (confirmed by `ctest --output-on-failure`). No tuple-specific integration tests were added to the test suite — tuple behavior was verified through direct functional testing during this verification.

Note: The absence of formal regression tests for tuples is an observation, not a blocker. The phase goal is achieved.

---

## Summary

Phase 10 goal is fully achieved. All 6 requirements (TUPL-01 through TUPL-06) are implemented end-to-end across the complete pipeline:

- **Parser:** Tuple literals, single-element tuples, type annotations, and destructuring all parse correctly with (42) preserved as grouping.
- **Checker:** TYPE_TUPLE with per-element type tracking, constant-only index enforcement, immutability at compile time, recursive hashability, and .length() method checking.
- **Compiler:** emit_tuple_literal emits elements then OP_TUPLE_NEW; emit_tuple_destructure uses the $tup hidden local pattern with sequential index-gets; wildcard _ discarded with OP_POP.
- **VM:** OP_TUPLE_NEW creates ObjTuple from stack; OP_INDEX_GET returns element by index; OP_INDEX_SET on tuple raises runtime immutability error; invoke_tuple_method handles length() and elements().
- **Value layer:** Print/to_string format as (a, b, c); structural equality element-wise; FNV-1a hashing; recursive hashability enabling tuples as dict keys.

---

_Verified: 2026-02-26T06:30:00Z_
_Verifier: Claude (gsd-verifier)_
