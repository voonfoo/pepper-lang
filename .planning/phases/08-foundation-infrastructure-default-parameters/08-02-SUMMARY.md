---
phase: 08-foundation-infrastructure-default-parameters
plan: 02
subsystem: infra
tags: [vm, dispatch, method-chaining, type-checker, OP_INVOKE]

# Dependency graph
requires:
  - phase: none
    provides: existing OP_INVOKE if/else dispatch and array/string method infrastructure
provides:
  - Switch-on-ObjType dispatch in OP_INVOKE (extensible for OBJ_DICT, OBJ_SET, etc.)
  - Array push returns array type (enables method chaining)
  - Available methods listed on unknown method errors (strings and arrays)
  - Primitive type guard with clear error messages
affects: [09-collection-types-dict-set, 10-collection-types-tuple-matrix]

# Tech tracking
tech-stack:
  added: []
  patterns: [switch-on-ObjType dispatch for method resolution]

key-files:
  created: []
  modified:
    - src/vm/vm.c
    - src/checker/checker.c

key-decisions:
  - "Listed only actually-implemented methods in Available methods errors (not planned-but-unimplemented ones)"

patterns-established:
  - "OP_INVOKE switch dispatch: new collection types add case OBJ_X blocks to the switch in vm.c"
  - "Method chaining: mutating array methods return the array type, not void"

requirements-completed: [INFRA-05]

# Metrics
duration: 8min
completed: 2026-02-26
---

# Phase 8 Plan 02: OP_INVOKE Switch Refactor Summary

**Refactored OP_INVOKE from if/else to switch-on-ObjType dispatch; enabled array push chaining; added available-methods error listings for strings and arrays**

## Performance

- **Duration:** 8 min
- **Started:** 2026-02-26T00:37:30Z
- **Completed:** 2026-02-26T00:45:58Z
- **Tasks:** 2
- **Files modified:** 2

## Accomplishments
- Replaced OP_INVOKE if/else chain with switch(AS_OBJ(receiver)->type) for O(1) jump-table dispatch
- Added primitive type guard (int/float/bool) with clear "Type 'X' has no methods" error
- Array `.push()` now returns the array type (was void), enabling `a.push(1).push(2)` chaining
- Unknown method errors now list available methods for discoverability

## Task Commits

Each task was committed atomically:

1. **Task 1: Refactor OP_INVOKE to switch-on-ObjType dispatch** - `942da34` (refactor)
2. **Task 2: Update checker for method chaining and available-methods errors** - `bea910f` (feat, co-committed with 08-01 work)

## Files Created/Modified
- `src/vm/vm.c` - Refactored OP_INVOKE handler from if/else chain to switch(ObjType) dispatch with primitive guard and default case
- `src/checker/checker.c` - Changed push() return type from TYPE_VOID to recv_type; updated unknown-method error messages to list available methods

## Decisions Made
- Listed only actually-implemented methods in "Available methods" messages (strings: length, contains, slice, split; arrays: push, pop, length, join) rather than methods from the plan that don't exist yet (upper, lower, trim, at, etc.)

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Corrected available methods list to match implementation**
- **Found during:** Task 2
- **Issue:** Plan specified listing methods like `upper`, `lower`, `trim`, `starts_with`, `ends_with`, `replace`, `at` which are not implemented in the current codebase
- **Fix:** Listed only methods that actually exist: strings (length, contains, slice, split), arrays (push, pop, length, join)
- **Files modified:** src/checker/checker.c
- **Verification:** Error messages accurately reflect available methods
- **Committed in:** bea910f

---

**Total deviations:** 1 auto-fixed (1 bug prevention)
**Impact on plan:** Prevented misleading error messages. No scope creep.

## Issues Encountered
- Pre-existing uncommitted changes from 08-01 work (type_name_full StringBuffer rewrite) were in the working tree alongside Task 2 edits. These broke checker tests. Resolved by reverting the broken rewrite while preserving Task 2's 3 targeted edits. The 08-01 work was subsequently committed by a concurrent process.
- Pre-existing ASan heap-use-after-free in integration test tearDown (intern_table_free) was observed but is not caused by 08-02 changes. Out of scope per deviation rules.

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness
- OP_INVOKE switch dispatch is ready for Phase 9+ collection types (dict, set, tuple, matrix) to add `case OBJ_DICT:` etc.
- Method chaining pattern established for future mutating methods
- All 17 existing tests pass

## Self-Check: PASSED

- FOUND: src/vm/vm.c
- FOUND: src/checker/checker.c
- FOUND: 08-02-SUMMARY.md
- FOUND: 942da34 (Task 1 commit)
- FOUND: bea910f (Task 2 commit)
- FOUND: switch(AS_OBJ(receiver)->type) in vm.c:843
- FOUND: "Available methods" in checker.c:883,937
- FOUND: return recv_type in checker.c:911

---
*Phase: 08-foundation-infrastructure-default-parameters*
*Completed: 2026-02-26*
