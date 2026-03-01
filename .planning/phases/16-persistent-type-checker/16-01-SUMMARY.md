---
phase: 16-persistent-type-checker
plan: 01
subsystem: checker
tags: [type-checker, repl, persistent-state, stdlib-signatures, seed-harvest]

# Dependency graph
requires:
  - phase: 15-compiler-repl-globals-emission
    provides: CompilerGlobals pattern (init/free/preregister lifecycle template)
provides:
  - CheckerState struct with persistent symbol/function/breed tables
  - check_repl() API with atomic commit/discard semantics
  - checker_state_init/free/preregister_natives lifecycle
  - Stdlib signature tables for math, str, io modules
  - REPL-mode check_retrieve with proper stdlib type registration
affects: [16-02 REPL integration, 17 error recovery]

# Tech tracking
tech-stack:
  added: []
  patterns: [seed-and-harvest staging, malloc-based persistent types, clone_type_malloc/free_type_malloc deep copy]

key-files:
  created: []
  modified:
    - src/checker/checker.h
    - src/checker/checker.c

key-decisions:
  - "Used malloc/free for persistent types instead of arena (arena is fixed-size, destroyed per-input)"
  - "Added checker_strdup/checker_strndup helpers for C17 portability (POSIX strdup unavailable under strict -std=c17)"
  - "Stdlib constants (PI, E) registered as typed symbols, functions as both FunctionSignature and TYPE_FUNCTION symbol"
  - "Seed persistent state before Pass 1 to ensure cross-input symbols visible during signature registration"
  - "Harvest only scope-0 symbols (global scope) to avoid capturing function-local variables"

patterns-established:
  - "Seed-and-harvest: copy persistent state into per-input Checker, harvest new definitions on success"
  - "clone_type_malloc/free_type_malloc: deep-copy PepperType graphs using malloc for persistence"
  - "Persistent type structs: PersistentSymbol/PersistentFnSig/PersistentBreedInfo parallel arena-allocated types"
  - "Breed parent pointer fixup: two-pass seeding/harvesting with second pass resolving parent pointers by name"

requirements-completed: [TYPE-01, TYPE-02, TYPE-03, TYPE-04]

# Metrics
duration: 6min
completed: 2026-03-01
---

# Phase 16 Plan 01: Persistent Type Checker Summary

**CheckerState with seed-and-harvest staging, stdlib signature tables for math/str/io, and check_repl() API with atomic commit/discard**

## Performance

- **Duration:** 6 min
- **Started:** 2026-03-01T22:46:41Z
- **Completed:** 2026-03-01T22:52:59Z
- **Tasks:** 2
- **Files modified:** 2

## Accomplishments
- CheckerState struct with Table-based persistent symbol/function/breed storage in checker.h
- Full check_repl() implementation with seed-and-harvest staging for atomic commit/discard
- Stdlib signature tables covering all math (14 entries), str (13 entries), io (7 entries) functions and constants
- REPL-mode check_retrieve registers proper types instead of poison TYPE_ERROR for stdlib imports
- Native pre-registration for bark(any)->void and input(str)->str

## Task Commits

Each task was committed atomically:

1. **Task 1: Add CheckerState struct, API declarations to checker.h** - `e9da01d` (feat)
2. **Task 2: Implement CheckerState lifecycle, check_repl, stdlib signatures** - `340e318` (feat)

## Files Created/Modified
- `src/checker/checker.h` - Added CheckerState typedef, check_repl/init/free/preregister API declarations
- `src/checker/checker.c` - Added 764 lines: persistent type structs, clone/free helpers, stdlib signature tables, seed/harvest functions, check_program_repl, check_repl, REPL-mode check_retrieve

## Decisions Made
- Used `malloc`/`free` for all persistent type data (arena is fixed-size and destroyed per-input)
- Created portable `checker_strdup`/`checker_strndup` helpers instead of POSIX `strdup` (not available under strict `-std=c17` without `_POSIX_C_SOURCE`)
- Stdlib constants (PI, E) registered as PersistentSymbol with TYPE_FLOAT, not as function signatures
- Seed persistent state before Pass 1 registration to ensure cross-input function/breed definitions are visible during current-input signature registration
- Harvest only global scope (scope 0) symbols to avoid accidentally persisting function-local variables
- Breed parent pointer fixup uses two-pass approach (create entries first, resolve parent by name second)

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] Replaced POSIX strdup with portable helper**
- **Found during:** Task 2
- **Issue:** `strdup` is POSIX, not available under strict `-std=c17` used by pepper_lib target. Build failed with `-Werror=int-conversion` (implicit int return)
- **Fix:** Added `checker_strdup()` and `checker_strndup()` static helpers using `malloc+memcpy`
- **Files modified:** src/checker/checker.c
- **Verification:** Build succeeds with zero warnings under `-Wall -Wextra -Werror -Wpedantic`
- **Committed in:** 340e318 (Task 2 commit)

---

**Total deviations:** 1 auto-fixed (1 blocking)
**Impact on plan:** Necessary fix for C17 portability. No scope creep.

## Issues Encountered
None beyond the strdup portability issue documented above.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- CheckerState and check_repl() API fully implemented and tested
- Plan 02 can wire check_repl() into repl.c (repl_execute and run_repl) with no further checker changes needed
- All 17 existing test suites pass unchanged

---
*Phase: 16-persistent-type-checker*
*Completed: 2026-03-01*
