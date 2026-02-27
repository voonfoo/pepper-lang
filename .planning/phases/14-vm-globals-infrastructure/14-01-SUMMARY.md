---
phase: 14-vm-globals-infrastructure
plan: 01
subsystem: vm
tags: [globalentry, vm-refactor, native-functions, globals-table]

# Dependency graph
requires: []
provides:
  - "GlobalEntry struct wrapping values in vm->globals table"
  - "Uniform OP_GET_GLOBAL code path for natives and future user globals"
  - "GlobalEntry cleanup in vm_free() preventing memory leaks"
affects: [14-02, 15-compiler-repl-globals]

# Tech tracking
tech-stack:
  added: []
  patterns: ["GlobalEntry* heap-allocated wrapper in globals table", "vm_free iterates table entries before table_free"]

key-files:
  created: []
  modified:
    - src/vm/vm.h
    - src/vm/vm.c
    - tests/test_vm.c

key-decisions:
  - "GlobalEntry heap-allocated via malloc for uniform void* storage in table"
  - "Natives marked is_mutable=false at registration time"

patterns-established:
  - "GlobalEntry pattern: all globals table values are GlobalEntry* with value+is_mutable fields"
  - "vm_free cleanup: iterate globals entries and free each GlobalEntry* before table_free"

requirements-completed: []

# Metrics
duration: 2min
completed: 2026-02-27
---

# Phase 14 Plan 01: VM Globals Infrastructure Summary

**GlobalEntry struct wrapping native functions in vm->globals, with uniform OP_GET_GLOBAL read path and proper vm_free cleanup**

## Performance

- **Duration:** 2 min
- **Started:** 2026-02-27T01:48:44Z
- **Completed:** 2026-02-27T01:51:01Z
- **Tasks:** 1
- **Files modified:** 3

## Accomplishments
- Added GlobalEntry typedef to vm.h (value + is_mutable fields)
- Refactored define_native() to wrap ObjNative in heap-allocated GlobalEntry with is_mutable=false
- Updated OP_GET_GLOBAL to cast void* to GlobalEntry* and push entry->value (uniform code path)
- Added GlobalEntry* cleanup loop in vm_free() before table_free (zero ASan leaks)
- All 17 tests pass with zero regressions

## Task Commits

Each task was committed atomically:

1. **Task 1: Add GlobalEntry struct and refactor define_native + OP_GET_GLOBAL + vm_free** - `840017c` (feat)

## Files Created/Modified
- `src/vm/vm.h` - Added GlobalEntry typedef before VM struct definition
- `src/vm/vm.c` - Updated define_native(), OP_GET_GLOBAL handler, vm_free() cleanup
- `tests/test_vm.c` - Updated test_vm_input_registered to unwrap through GlobalEntry

## Decisions Made
- GlobalEntry is heap-allocated via malloc so it can be stored as void* in the generic hash table
- Natives are always registered with is_mutable=false (immutable by design)

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Updated test_vm_input_registered to unwrap GlobalEntry**
- **Found during:** Task 1 (verification step)
- **Issue:** Test directly cast table_get result to ObjNative*, but storage format changed to GlobalEntry*
- **Fix:** Updated test to cast to GlobalEntry*, verify is_mutable=false, then unwrap entry->value via AS_NATIVE
- **Files modified:** tests/test_vm.c
- **Verification:** All 17 tests pass including test_vm_input_registered
- **Committed in:** 840017c (part of task commit)

---

**Total deviations:** 1 auto-fixed (1 bug)
**Impact on plan:** Test was directly accessing internal storage format. Fix was necessary for test correctness after refactor. No scope creep.

## Issues Encountered
None

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- GlobalEntry struct is in place and proven by all existing tests
- Plan 02 can now add OP_DEFINE_GLOBAL and OP_SET_GLOBAL using the same GlobalEntry pattern
- The is_mutable field is ready for let/mut distinction in user-defined globals

## Self-Check: PASSED

- All 3 modified files exist on disk
- Commit 840017c verified in git log
- GlobalEntry typedef found in vm.h (1 occurrence)
- GlobalEntry usage found in vm.c (4 occurrences: define_native, OP_GET_GLOBAL, vm_free comment, vm_free cast)
- 17/17 tests pass

---
*Phase: 14-vm-globals-infrastructure*
*Completed: 2026-02-27*
