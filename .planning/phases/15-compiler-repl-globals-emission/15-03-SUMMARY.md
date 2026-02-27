---
phase: 15-compiler-repl-globals-emission
plan: 03
subsystem: testing
tags: [repl, integration-tests, globals-persistence, multi-input, compile_repl_persistent]

# Dependency graph
requires:
  - phase: 15-compiler-repl-globals-emission
    plan: 01
    provides: CompilerGlobals, compile_repl_persistent(), compiler_globals_init/free/preregister_natives, compiler_cleanup_repl_registries
  - phase: 15-compiler-repl-globals-emission
    plan: 02
    provides: REPL-mode emit_fn_def, emit_breed_def, emit_retrieve with OP_DEFINE_GLOBAL and child compiler repl_globals propagation
provides:
  - 11 end-to-end REPL integration tests validating all 5 phase success criteria
  - ReplSession test helper for simulating multi-input REPL sessions
affects: [16-persistent-type-checker]

# Tech tracking
tech-stack:
  added: []
  patterns: [repl-session-test-helper, multi-input-test-simulation]

key-files:
  created: []
  modified:
    - tests/test_integration.c

key-decisions:
  - "Renamed test_repl_variable_persistence to test_repl_let_variable_persistence to avoid name collision with existing DX-04 test"
  - "sqrt(4.0) outputs '2' not '2.0' because value_print uses %g format; test expectations match actual runtime behavior"
  - "Function/trick syntax requires block-opening colon after return type (e.g., ': int:' not ': int')"

patterns-established:
  - "ReplSession pattern: init/free/input/input_silent helpers encapsulate VM + CompilerGlobals lifecycle for test reuse"
  - "REPL integration test pattern: repl_input_silent for setup, repl_input with capture for assertions"

requirements-completed: [STATE-01, STATE-02, STATE-03, STATE-04, PARITY-02]

# Metrics
duration: 4min
completed: 2026-02-27
---

# Phase 15 Plan 03: REPL Integration Tests Summary

**11 end-to-end REPL integration tests validating variable, function, breed, and import persistence across multi-input sessions with atomic failure recovery**

## Performance

- **Duration:** 4 min
- **Started:** 2026-02-27T03:49:35Z
- **Completed:** 2026-02-27T03:53:52Z
- **Tasks:** 1
- **Files modified:** 1

## Accomplishments
- ReplSession helper (init/free/input/input_silent) for simulating multi-input REPL sessions through the full pipeline
- 11 new integration tests covering all 5 phase success criteria
- All 153 tests pass (142 existing + 11 new), zero regressions, no ASan/UBSan warnings

## Task Commits

Each task was committed atomically:

1. **Task 1: Add REPL multi-input test helper and comprehensive integration tests** - `14cd19a` (test)

## Files Created/Modified
- `tests/test_integration.c` - Added ReplSession helper struct and 4 helper functions (repl_session_init, repl_session_free, repl_input, repl_input_silent), plus 11 new test functions covering variable persistence, mutable reassignment, function persistence, breed persistence, breed with tricks, module import persistence, immutability enforcement, atomic failure recovery, multiple variables, function composition, and function reading global variables

## Decisions Made
- Renamed plan's `test_repl_variable_persistence` to `test_repl_let_variable_persistence` to avoid name collision with the existing DX-04 REPL expression evaluation test
- Fixed `sqrt(4.0)` expected output from `"2.0\n"` to `"2\n"` because `value_print` uses `%g` format which strips trailing zeros
- Fixed function/trick syntax in test source strings to include block-opening colon after return type (`: int:` not `: int`)

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Fixed function definition syntax in test source strings**
- **Found during:** Task 1 (initial test run showed compile errors)
- **Issue:** Plan's test code used `"fn add(a: int, b: int): int\n"` which is missing the block-opening colon after the return type. Pepper syntax requires `: return_type:` with trailing colon to open the function body block.
- **Fix:** Added trailing colon to all function return type annotations: `": int:"` not `": int"`. Also fixed trick syntax from `trick greet(paw): str` to `trick greet(): str:` (paw is implicit, needs trailing colon).
- **Files modified:** tests/test_integration.c
- **Verification:** All 11 tests pass after fix
- **Committed in:** 14cd19a (Task 1 commit)

**2. [Rule 1 - Bug] Fixed sqrt output expectation**
- **Found during:** Task 1 (test_repl_retrieve_persistence expected "2.0\n" but got "2\n")
- **Issue:** `sqrt(4.0)` returns `FLOAT_VAL(2.0)` but `value_print` uses `%g` format which prints `2` not `2.0`
- **Fix:** Changed expected output from `"2.0\n"` to `"2\n"`
- **Files modified:** tests/test_integration.c
- **Verification:** test_repl_retrieve_persistence passes
- **Committed in:** 14cd19a (Task 1 commit)

**3. [Rule 1 - Bug] Renamed conflicting test function**
- **Found during:** Task 1 (existing `test_repl_variable_persistence` in DX-04 section)
- **Issue:** Plan specified `test_repl_variable_persistence` but that name already exists for a different test (REPL expression evaluation)
- **Fix:** Renamed new test to `test_repl_let_variable_persistence`
- **Files modified:** tests/test_integration.c
- **Verification:** Both old and new tests pass independently
- **Committed in:** 14cd19a (Task 1 commit)

---

**Total deviations:** 3 auto-fixed (3 bug fixes in plan's test code)
**Impact on plan:** All fixes necessary for tests to compile and match actual runtime behavior. No scope creep.

## Issues Encountered
None beyond the plan syntax issues documented above.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- Phase 15 complete: all 3 plans delivered, all 5 success criteria verified end-to-end
- Ready for Phase 16 (Persistent Type Checker) which will add cross-input type checking to REPL sessions

## Self-Check: PASSED

All files exist, all commits verified.

---
*Phase: 15-compiler-repl-globals-emission*
*Completed: 2026-02-27*
