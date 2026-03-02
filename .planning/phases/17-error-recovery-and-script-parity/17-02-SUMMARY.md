---
phase: 17-error-recovery-and-script-parity
plan: 02
subsystem: testing
tags: [repl, parity, integration-tests, closures, breeds, pattern-matching, rollback]

requires:
  - phase: 17-error-recovery-and-script-parity
    plan: 01
    provides: GlobalsSnapshot rollback mechanism and ReplSession test infrastructure
  - phase: 16-persistent-type-checker
    provides: CheckerState persistent type-checker state for REPL
  - phase: 15-compiler-repl-globals-emission
    provides: CompilerGlobals persistent compiler state for REPL

provides:
  - 34 REPL parity tests proving all language features work identically in REPL and script mode
  - 8 good-bad-good recovery tests proving runtime error rollback preserves state
  - Fix for use-after-free in compiler fn_defaults_registry (deep-copied default AST nodes)

affects: [18-multi-line-input, 19-redefinition-and-introspection]

tech-stack:
  added: []
  patterns: [deep-copy arena-allocated defaults for REPL persistence]

key-files:
  created: []
  modified:
    - tests/test_integration.c
    - src/compiler/compiler.c

key-decisions:
  - "Deep-copy default parameter AST nodes in register_function_defaults() to survive arena destruction in REPL mode"
  - "Free deep-copied ASTNode defaults in free_fn_defaults_registry() to prevent memory leaks"
  - "Use abs(-7.0) not abs(-7) in retrieve test since abs() is typed as float->float in type checker"
  - "dig/bone tests use else: (mandatory) not bone _: (parser requires else arm)"
  - "Tuple test uses type inference (let t = (...)) not explicit tuple annotation"

patterns-established:
  - "REPL parity test pattern: single-input (feature in one input) + cross-input (define then use) + recovery (good-bad-good)"
  - "Deep-copy pattern for arena-allocated data that must persist across REPL inputs in compiler registries"

requirements-completed: [PARITY-01, PARITY-03]

duration: 6min
completed: 2026-03-02
---

# Phase 17 Plan 02: REPL Parity Test Suite Summary

**34 REPL parity and recovery tests covering closures, arrays, dicts, sets, tuples, matrices, breeds, inheritance, pattern matching, modules, default params, loops, and error recovery with use-after-free bug fix in compiler defaults registry**

## Performance

- **Duration:** 6 min
- **Started:** 2026-03-02T05:00:00Z
- **Completed:** 2026-03-02T05:06:00Z
- **Tasks:** 1 (TDD: test + fix)
- **Files modified:** 2

## Accomplishments
- Added 34 new REPL parity test functions covering all 15 feature categories from CONTEXT.md
- Fixed use-after-free in compiler fn_defaults_registry: deep-copy default AST nodes so they survive arena destruction in REPL mode
- All 204 integration tests pass (170 existing + 34 new), 17/17 ctest suites pass
- Coverage includes 8 good-bad-good recovery tests proving runtime error rollback works across closures, arrays, breeds, default params, mut reassignment, new globals, and multi-error sequences

## Task Commits

Each task was committed atomically:

1. **Task 1: REPL parity and recovery test suite + compiler fix** - `87a0f4a` (test+fix)

## Files Created/Modified
- `tests/test_integration.c` - 34 new test functions covering all REPL feature categories, plus RUN_TEST wiring in main()
- `src/compiler/compiler.c` - Deep-copy defaults array in register_function_defaults(), free cloned nodes in free_fn_defaults_registry()

## Decisions Made
- Deep-copy default parameter AST nodes (NODE_LITERAL) in register_function_defaults() using malloc instead of storing arena pointers directly. Shallow copy of each ASTNode is sufficient since NODE_LITERAL data is a Token (plain struct, no pointers to arena memory).
- Updated free_fn_defaults_registry() to free each cloned default node and the defaults array itself, preventing memory leaks.
- Used abs(-7.0) instead of abs(-7) in retrieve test because abs() is registered as float->float in the type checker.
- dig/bone tests use `else:` as the fallback arm because Pepper's parser requires a mandatory `else:` arm (not `bone _:`).
- Tuple test uses `let t = (1, "hello", true)` with type inference because explicit `tuple` type annotation is not supported.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Use-after-free in compiler fn_defaults_registry for REPL cross-input default parameters**
- **Found during:** Task 1 (cross-input default param test)
- **Issue:** register_function_defaults() stored arena-allocated ASTNode** defaults pointers directly. After arena_destroy() in repl_input_silent(), these became dangling. emit_call() at compiler.c:2279 read freed memory when calling a function with defaults across inputs.
- **Fix:** Deep-copy each non-NULL default ASTNode via malloc in register_function_defaults(). Updated free_fn_defaults_registry() to free cloned nodes.
- **Files modified:** src/compiler/compiler.c
- **Verification:** ASAN clean, all 204 tests pass including test_repl_parity_default_param_cross_input and test_repl_recovery_default_param_runtime_error
- **Committed in:** 87a0f4a (part of task commit)

**2. [Rule 1 - Bug] Test syntax corrections for Pepper language specifics**
- **Found during:** Task 1 (initial test run)
- **Issue:** Plan examples used `bone _:` (parser requires `else:` instead), `let t: tuple = (...)` (explicit tuple annotation unsupported), and `abs(-7)` (abs typed as float->float)
- **Fix:** Changed dig/bone tests to use `else:` fallback, tuple test to use type inference, abs test to use float argument
- **Files modified:** tests/test_integration.c
- **Verification:** All corrected tests pass
- **Committed in:** 87a0f4a (part of task commit)

---

**Total deviations:** 2 auto-fixed (2 bugs)
**Impact on plan:** Bug fix was essential for REPL correctness with default parameters. Syntax corrections aligned tests with actual Pepper language behavior. No scope creep.

## Issues Encountered
None beyond the deviations documented above.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- Phase 17 complete: runtime error rollback (17-01) and comprehensive parity test suite (17-02) both operational
- All 204 integration tests pass covering every REPL feature category
- Ready for Phase 18 (Multi-line Input) and Phase 19 (Redefinition and Introspection)
- Deep-copy pattern established for arena-allocated data in compiler registries

## Self-Check: PASSED

All files verified present, commit 87a0f4a verified in git log, 204 tests pass with 0 failures.

---
*Phase: 17-error-recovery-and-script-parity*
*Completed: 2026-03-02*
