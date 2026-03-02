---
phase: 17-error-recovery-and-script-parity
verified: 2026-03-02T05:27:33Z
status: passed
score: 4/4 success criteria verified
must_haves:
  truths:
    - "A type error or runtime error in one input does not corrupt state -- the next valid input executes correctly with all previous state intact"
    - "A sequence of good-input, bad-input, good-input works reliably without mysterious failures or undefined variable errors"
    - "Error messages in the REPL match script-mode quality: source line display, caret positioning, dog-themed wording"
    - "Every language feature (closures, arrays, dicts, sets, tuples, matrices, inheritance, pattern matching) works in the REPL identically to script mode"
  artifacts:
    - path: "src/repl/repl.c"
      provides: "GlobalsSnapshot struct and snapshot/restore/discard helpers, three-state rollback in repl_execute()"
    - path: "tests/test_integration.c"
      provides: "34 new REPL parity and recovery test functions"
    - path: "src/compiler/compiler.c"
      provides: "Deep-copy fix for fn_defaults_registry to survive arena destruction in REPL mode"
  key_links:
    - from: "repl_execute() in src/repl/repl.c"
      to: "vm_interpret()"
      via: "globals_snapshot_take() before call, globals_snapshot_restore() on INTERPRET_RUNTIME_ERROR"
    - from: "repl_execute() in src/repl/repl.c"
      to: "checker_state (CheckerState)"
      via: "count snapshots before check_repl(), count restore on runtime error"
    - from: "repl_execute() in src/repl/repl.c"
      to: "compiler_globals (CompilerGlobals)"
      via: "count snapshot before compile_repl_persistent(), count restore on runtime error"
    - from: "tests/test_integration.c new tests"
      to: "ReplSession infrastructure"
      via: "repl_input() / repl_input_silent() helpers with snapshot/rollback"
---

# Phase 17: Error Recovery and Script Parity Verification Report

**Phase Goal:** Failed REPL inputs leave all persistent state unchanged, and all language features work identically to script mode
**Verified:** 2026-03-02T05:27:33Z
**Status:** passed
**Re-verification:** No -- initial verification

## Goal Achievement

### Observable Truths

| # | Truth | Status | Evidence |
|---|-------|--------|----------|
| 1 | A type/runtime error in one input does not corrupt state -- next valid input executes correctly | VERIFIED | `globals_snapshot_take()` at repl.c:384 before `vm_interpret()`, `globals_snapshot_restore()` at repl.c:393 on error; CheckerState count restore at repl.c:399-401; CompilerGlobals count restore at repl.c:396. 7 recovery tests all pass (closure, array, breed, default param, mut reassignment, new global rollback, multi-error sequence). |
| 2 | Good-bad-good sequence works reliably without mysterious failures | VERIFIED | `test_repl_recovery_sequence_multiple_errors` (line 2881) runs good-bad-good-bad-good and verifies state from all good inputs is intact. `test_repl_parity03_multiple_inputs_after_runtime_error` (line 2818) confirms successive valid inputs succeed after error. All 204 integration tests pass. |
| 3 | Error messages in REPL match script-mode quality | VERIFIED | repl.c:336 calls `print_errors()` for parse errors, repl.c:366 calls `print_errors()` for type errors -- same diagnostic system as script mode. VM runtime errors use `format_diagnostic()` (vm.c:104) with source text and file path. REPL passes the original input as source and `"<repl>"` as filepath, enabling source line display and caret positioning identical to script mode. |
| 4 | Every language feature works in REPL identically to script mode | VERIFIED | 34 new tests cover all 15 feature categories: closures (3), arrays (3), dicts (2), sets (2), tuples (1), matrices (1), breed fields+tricks (3), breed inheritance+super (2), pattern matching dig/bone (3), modules retrieve (2), default parameters (2), loops range+while (2), nested control flow (1), string methods (2), error message quality (2), recovery general (3). All pass with correct output assertions. |

**Score:** 4/4 truths verified

### Required Artifacts

| Artifact | Expected | Status | Details |
|----------|----------|--------|---------|
| `src/repl/repl.c` | GlobalsSnapshot struct + helpers + rollback in repl_execute() | VERIFIED | Lines 244-323: GlobalsSnapshot typedef, globals_snapshot_take(), globals_snapshot_restore(), globals_snapshot_discard(). Lines 357-401: three-state rollback in repl_execute(). 486 lines total, substantive implementation. |
| `tests/test_integration.c` | 30+ new REPL parity and recovery test functions | VERIFIED | 34 new test functions (lines 2242-2907) + 34 RUN_TEST() calls (lines 3153-3186). Total 204 RUN_TEST calls in file. 3189 lines total. |
| `src/compiler/compiler.c` | Deep-copy fix for fn_defaults_registry | VERIFIED | Lines 268-284: deep-copy default ASTNode via malloc in register_function_defaults(). Lines 316-333: free_fn_defaults_registry() frees cloned nodes. |

### Key Link Verification

| From | To | Via | Status | Details |
|------|----|-----|--------|---------|
| repl_execute() (repl.c:384) | vm_interpret() (repl.c:387) | globals_snapshot_take() before, restore/discard after | WIRED | Snapshot taken at line 384, INTERPRET_OK discards at 390, error restores at 393 |
| repl_execute() (repl.c:359-361) | CheckerState | count snapshots before check_repl(), restore on error | WIRED | symbols/functions/breeds count snapshots at 359-361, restored at 399-401 |
| repl_execute() (repl.c:373) | CompilerGlobals | count snapshot before compile_repl_persistent(), restore on error | WIRED | globals->count snapshot at 373, restored at 396 |
| test functions | ReplSession infrastructure | repl_input()/repl_input_silent() with full rollback | WIRED | Both helpers (lines 225-277, 281-313) include identical three-state rollback logic |
| register_function_defaults() (compiler.c:271-284) | REPL cross-input usage | Deep-copied ASTNode defaults survive arena destruction | WIRED | malloc'd copies at 272-276, freed in free_fn_defaults_registry() at 322-326 |

### Requirements Coverage

| Requirement | Source Plan | Description | Status | Evidence |
|-------------|-----------|-------------|--------|----------|
| PARITY-01 | 17-01, 17-02 | All language features work identically in REPL and script mode | SATISFIED | 34 parity tests covering all 15 feature categories pass. Snapshot/restore mechanism ensures failed inputs don't corrupt state. |
| PARITY-03 | 17-01, 17-02 | Error messages in REPL match script mode quality and formatting | SATISFIED | REPL uses same print_errors()/format_diagnostic() pipeline as script mode with original source text. Tests confirm runtime errors are properly detected and subsequent inputs succeed. |

### Anti-Patterns Found

| File | Line | Pattern | Severity | Impact |
|------|------|---------|----------|--------|
| -- | -- | No TODOs, FIXMEs, placeholders, or stub implementations found | -- | -- |

No anti-patterns detected in any modified files. All implementations are complete and substantive.

### Human Verification Required

### 1. Visual Error Message Quality in REPL

**Test:** Launch `./build/pepper`, type `bark(1/0)`, observe the error message format.
**Expected:** Error message shows the source line `bark(1/0)` with a caret (`^`) pointing to the division, matching the formatting style of script-mode errors.
**Why human:** Programmatic verification confirms the same diagnostic pipeline is used, but visual inspection of actual terminal output confirms formatting (colors, alignment, dog-themed wording) matches expectations.

### 2. Interactive Good-Bad-Good Sequence in Live REPL

**Test:** Launch `./build/pepper`, type `let x = 42`, then `bark(1/0)`, then `bark(x)`.
**Expected:** First input succeeds silently, second shows a runtime error, third prints `42`. No "undefined variable" or crash.
**Why human:** Tests simulate the pipeline but do not exercise the actual linenoise-based interactive REPL loop.

### 3. Complex Feature Interaction in Live REPL

**Test:** Launch `./build/pepper`, define a breed with inheritance across multiple inputs, trigger a runtime error, then verify the breed is still usable.
**Expected:** Breed definitions persist across errors, inheritance works correctly, tricks are callable.
**Why human:** Tests verify the pipeline in isolation but live REPL includes multi-line detection (check_multiline) which is not exercised by the test infrastructure.

### Gaps Summary

No gaps found. All four success criteria are fully verified:

1. **State integrity after errors:** Three-state snapshot/restore mechanism (VM globals, CompilerGlobals, CheckerState) is implemented and tested with 7 dedicated recovery tests plus 2 PARITY-03 tests.
2. **Good-bad-good reliability:** Explicitly tested with multiple patterns including multi-error sequences.
3. **Error message quality:** Same diagnostic pipeline used for both REPL and script mode, with source text passed through.
4. **Feature parity:** All 15 language feature categories tested with 34 dedicated tests.

The compiler bug fix (deep-copy defaults in fn_defaults_registry) was an essential correctness fix discovered during testing, properly committed as part of the test suite plan.

---

_Verified: 2026-03-02T05:27:33Z_
_Verifier: Claude (gsd-verifier)_
