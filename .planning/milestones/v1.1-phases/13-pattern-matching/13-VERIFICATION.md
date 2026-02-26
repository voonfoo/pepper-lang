---
phase: 13-pattern-matching
verified: 2026-02-26T09:30:00Z
status: passed
score: 5/5 must-haves verified
human_verification:
  - test: "Run the full dig/bone end-to-end test suite from the PLAN verification section"
    expected: "All 9 end-to-end programs produce the expected output (value match, multi-value, type with breed hierarchy, binding, guard pass, wildcard, else, guard fail, primitive type)"
    why_human: "Automated e2e runs confirmed during verification (all 9 pass), but test results are not committed as permanent test cases in the test suite — no formal regression guard exists yet for pattern matching"
---

# Phase 13: Pattern Matching Verification Report

**Phase Goal:** Users can write multi-arm `dig`/`bone` pattern matching statements that match on values, types, wildcards, and guard conditions -- binding matched values to variables
**Verified:** 2026-02-26T09:30:00Z
**Status:** PASSED
**Re-verification:** No -- initial verification

## Goal Achievement

### Observable Truths (from ROADMAP.md Success Criteria)

| #   | Truth                                                                                                                                                                      | Status     | Evidence                                                                                                                  |
| --- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------- | ------------------------------------------------------------------------------------------------------------------------- |
| 1   | User can write `dig x:` with `bone 1:`, `bone 2:` arms -- correct arm executes; mandatory `else:` handles unmatched cases                                                  | VERIFIED   | End-to-end test: `x=2` -> `two or three`; `x=99` -> `no match`. Parser enforces `else:` at line 1790 of parser.c        |
| 2   | User can write `bone is int:` and `bone is Dog:` -- correct arm executes based on runtime type; breed hierarchy respected (Dog matches `bone is Animal:`)                   | VERIFIED   | End-to-end test: `Dog("Rex","Lab")` as `Animal` -> `Lab` (Dog arm fires before Animal arm). OP_TYPE_CHECK walks superclass chain |
| 3   | User can write `bone _:` as a wildcard arm -- matches any value not caught by earlier arms                                                                                  | VERIFIED   | End-to-end test: `x=99` with `bone 1:` + `bone _:` -> `wildcard matched`                                                |
| 4   | User can write `bone n:` (no literal) to bind the matched value to a new immutable variable `n` scoped to that arm's body                                                  | VERIFIED   | End-to-end test: `x=42` + `bone n:` -> barks `42`. `is_mutable=false` at checker.c:2458. Reassignment rejected at checker.c:1075 |
| 5   | User can add `when condition` guard clauses to a binding arm -- arm only matches when guard is true, falls through when false                                               | VERIFIED   | End-to-end tests: `x=5` -> `positive`; `x=0` with `n>0` guard -> `not positive` (fallthrough to else). Guard failure emits two OP_POPs at compiler.c:870-871 |

**Score:** 5/5 truths verified

### Required Artifacts

| Artifact                          | Provides                                                                 | Status    | Details                                                                                 |
| --------------------------------- | ------------------------------------------------------------------------ | --------- | --------------------------------------------------------------------------------------- |
| `src/lexer/token.h`               | TOKEN_DIG and TOKEN_BONE in TokenType enum                               | VERIFIED  | Lines 66-67: TOKEN_DIG and TOKEN_BONE defined with comments                             |
| `src/lexer/token.c`               | Token names "dig" and "bone" for display                                 | VERIFIED  | Lines 62-63: `[TOKEN_DIG] = "dig"`, `[TOKEN_BONE] = "bone"`                            |
| `src/lexer/lexer.c`               | Lexer trie recognizes "dig" and "bone" keywords                          | VERIFIED  | Line 148: `case 'g': check_keyword(..., "ig", TOKEN_DIG)`; line 163: bone branch        |
| `src/parser/ast.h`                | NODE_DIG node type, BonePatternKind enum, dig_stmt parallel arrays        | VERIFIED  | Lines 35, 59-63, 93-107: all structures present with full parallel array layout         |
| `src/parser/ast.c`                | NODE_DIG case in AST printer                                             | VERIFIED  | Commit c77724a includes NODE_DIG in AST printer (41 lines added)                       |
| `src/parser/parser.c`             | parse_dig with all 7 arm variants + mandatory else enforcement            | VERIFIED  | Lines 1656-1851: full parse_dig implementation; line 1790-1792: else required           |
| `src/checker/checker.c`           | check_dig: kind enforcement, duplicate/unreachable detection, immutability | VERIFIED  | Lines 2249-2495: 246-line substantive implementation covering all validation rules      |
| `src/compiler/opcode.h`           | OP_TYPE_CHECK opcode                                                     | VERIFIED  | Line 91: `OP_TYPE_CHECK` with correct comment                                           |
| `src/debug/debug.c`               | OP_TYPE_CHECK disassembly                                                | VERIFIED  | Lines 204-205: `case OP_TYPE_CHECK: return constant_instruction(...)`                   |
| `src/vm/vm.c`                     | OP_TYPE_CHECK handler with primitive checks and breed hierarchy walk     | VERIFIED  | Lines 1997-2031: full handler; line 1122: dispatch table entry; walks superclass chain  |
| `src/compiler/compiler.c`         | emit_dig with cascading jumps for all arm types, NODE_DIG dispatch        | VERIFIED  | Lines 734-907: 173-line implementation; lines 2236-2237: NODE_DIG dispatch              |

### Key Link Verification

| From                         | To                           | Via                                                              | Status   | Details                                                                                      |
| ---------------------------- | ---------------------------- | ---------------------------------------------------------------- | -------- | -------------------------------------------------------------------------------------------- |
| `src/compiler/compiler.c`    | `src/compiler/opcode.h`      | emit_dig emits OP_TYPE_CHECK for type bone arms                  | WIRED    | Line 807: `emit_bytes(c, OP_TYPE_CHECK, ...)` inside BONE_TYPE case                         |
| `src/vm/vm.c`                | `src/vm/object.h`            | OP_TYPE_CHECK walks ObjClass.superclass chain                    | WIRED    | Lines 2018-2026: `while (klass != NULL)` loop with `klass = klass->superclass`              |
| `src/compiler/compiler.c`    | (internal)                   | emit_dig stores subject in hidden `$dig` local                   | WIRED    | Lines 743-750: `dig_tmp.start = "$dig"`, `add_local(c, dig_tmp, false)`, slot captured      |
| `src/parser/parser.c`        | (dispatch)                   | TOKEN_DIG dispatches to parse_dig from parse_declaration         | WIRED    | Line 1877: `if (match(p, TOKEN_DIG)) return parse_dig(p);`                                  |
| `src/checker/checker.c`      | (dispatch)                   | NODE_DIG dispatches to check_dig from check_node                 | WIRED    | Line 3540: `case NODE_DIG: return check_dig(c, node);`                                      |
| `src/compiler/compiler.c`    | (dispatch)                   | NODE_DIG dispatches to emit_dig from emit_node                   | WIRED    | Lines 2236-2237: `case NODE_DIG: emit_dig(c, node);`                                        |

### Requirements Coverage

| Requirement | Source Plan   | Description (REQUIREMENTS.md text)                                                                         | Status       | Evidence                                                                                          |
| ----------- | ------------- | ---------------------------------------------------------------------------------------------------------- | ------------ | ------------------------------------------------------------------------------------------------- |
| PMTCH-01    | 13-01, 13-02  | User can pattern match using extended `sniff` with `case` arms for value patterns                          | SATISFIED    | Implemented as `dig`/`bone` (terminology differs from REQUIREMENTS.md text but intent is met). Value bones parse and execute correctly. |
| PMTCH-02    | 13-01, 13-02  | User can match on type with `case is int:`, `case is Dog:` arms                                            | SATISFIED    | `bone is int:` and `bone is Dog:` arms implemented. OP_TYPE_CHECK handles primitives and breed hierarchy. |
| PMTCH-03    | 13-01, 13-02  | User can use wildcard `_` pattern to match any value                                                       | SATISFIED    | `bone _:` wildcard parsed (BONE_WILDCARD kind) and compiles to unconditional arm body.            |
| PMTCH-04    | 13-01, 13-02  | User can bind matched values to variables in case arms                                                     | SATISFIED    | `bone n:` binding arms create scoped immutable locals. `bone is Dog as d:` binds typed variable. |
| PMTCH-05    | 13-01, 13-02  | User can add guard clauses to case arms for conditional matching                                           | SATISFIED    | `bone n when n > 0:` compiles to guard check with fallthrough. Guard failure pops cleanly.        |
| PMTCH-06    | 13-01, 13-02  | Pattern matching compiles to sequential cascading jumps (same model as sniff/esniff)                       | SATISFIED    | emit_dig mirrors emit_if's cascading jump pattern: JUMP_IF_FALSE -> arm body -> JUMP to end.     |

**Note on REQUIREMENTS.md terminology:** PMTCH-01 through PMTCH-05 reference `sniff`/`case` syntax in their description text, but the ROADMAP.md for Phase 13 and the CONTEXT.md explicitly use `dig`/`bone`. The implemented `dig`/`bone` constructs satisfy the semantic intent of all PMTCH requirements. No orphaned requirements detected -- all 6 PMTCH IDs are mapped to Phase 13 in the traceability table.

### Anti-Patterns Found

| File | Line | Pattern | Severity | Impact |
| ---- | ---- | ------- | -------- | ------ |
| `src/compiler/compiler.c` | 43-44, 981-982 | "placeholder" comment | Info | Refers to jump placeholder bytes (16-bit offset), not unimplemented logic. This is the standard emit_jump/patch_jump design pattern. Not a code quality issue. |

No blockers or warnings detected. No TODO/FIXME/stub patterns in any of the 11 modified files.

### Human Verification Required

#### 1. Formal Pattern Matching Test Coverage

**Test:** Observe that `ctest` has no dedicated dig/bone pattern matching test cases.
**Expected:** Pattern matching behavior should have permanent automated test coverage in the test suite (test_lexer_basic.c for TOKEN_DIG/TOKEN_BONE, test_parser_stmt.c for parse_dig, test_integration.c for end-to-end scenarios).
**Why human:** The feature works correctly (all 9 end-to-end scenarios verified manually during this verification session), but there are no committed test cases that guard against regressions. This is a test coverage gap, not a correctness gap. A human should decide whether to add formal tests before closing the phase.

### Build and Test Status

- Build: PASSES -- `cmake --build build --target pepper` succeeds with zero errors and zero warnings
- All 17 existing tests pass: `100% tests passed, 0 tests failed out of 17`
- No regressions introduced

### End-to-End Verification Results

All 9 scenarios from the PLAN 13-02 verification section were run against the built binary:

| Scenario                                  | Input          | Expected Output    | Actual Output      | Pass |
| ----------------------------------------- | -------------- | ------------------ | ------------------ | ---- |
| Value matching -- exact match             | `x=2`          | `two or three`     | `two or three`     | YES  |
| Value matching -- else arm                | `x=99`         | `no match`         | `no match`         | YES  |
| Wildcard arm                              | `x=99`         | `wildcard matched` | `wildcard matched` | YES  |
| Binding arm                               | `x=42`         | `42`               | `42`               | YES  |
| Guard passes                              | `x=5`          | `positive`         | `positive`         | YES  |
| Guard fails -- fallthrough                | `x=0`          | `not positive`     | `not positive`     | YES  |
| Type matching -- breed hierarchy          | `Dog as Animal`| `Lab`              | `Lab`              | YES  |
| Primitive type matching                   | `x: int = 42`  | `it's an int`      | `it's an int`      | YES  |
| Checker: missing else is compile error    | no else arm    | parse error        | parse error        | YES  |
| Checker: duplicate value is compile error | two `bone 1:`  | type error         | type error         | YES  |
| Checker: mixed kinds is compile error     | value + type   | type error         | type error         | YES  |
| Checker: unreachable type is compile error| Animal before Dog | type error      | type error         | YES  |

### Gaps Summary

No gaps. All 5 success criteria verified, all 6 PMTCH requirements satisfied, all artifacts substantive and wired. The phase goal is achieved.

The only non-blocking observation is that no formal automated test cases exist for dig/bone pattern matching in the test suite. All 17 existing tests pass, and pattern matching works end-to-end, but pattern matching behavior is not regression-tested via the test suite.

---

_Verified: 2026-02-26T09:30:00Z_
_Verifier: Claude (gsd-verifier)_
