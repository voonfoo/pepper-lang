---
phase: 08-foundation-infrastructure-default-parameters
plan: 04
subsystem: infra
tags: [stringbuffer, type-names, asan-fix, checker, recursive-formatting]

# Dependency graph
requires:
  - phase: 08-foundation-infrastructure-default-parameters
    provides: StringBuffer API in common/strings.h (from plan 01)
provides:
  - Dynamic StringBuffer-based type_name_full replacing static buffer
  - type_name_to_buffer recursive helper for compound type name rendering
  - Safe nested compound type name display (no memcpy overlap)
affects: [09-array-methods, 10-dict-type, 11-set-type, 12-tuple-type, 13-pattern-matching]

# Tech tracking
tech-stack:
  added: []
  patterns: [StringBuffer for recursive type name formatting]

key-files:
  created: []
  modified:
    - src/checker/checker.c

key-decisions:
  - "Simple types return string literals directly from type_name() to preserve caller safety when two type_name_full calls appear in same printf"
  - "Static StringBuffer reused across calls via count=0 reset (no allocation per call)"

patterns-established:
  - "type_name_to_buffer: recursive StringBuffer append pattern for compound types"

requirements-completed: [INFRA-04]

# Metrics
duration: 3min
completed: 2026-02-26
---

# Phase 8 Plan 4: type_name_full StringBuffer Fix Summary

**Replaced static char buf[256] with StringBuffer-based recursive type_name_to_buffer, eliminating memcpy-param-overlap ASan abort on nested compound types like [[int]] and fn(int, [str]): bool**

## Performance

- **Duration:** 3 min
- **Started:** 2026-02-26T01:16:10Z
- **Completed:** 2026-02-26T01:19:37Z
- **Tasks:** 1
- **Files modified:** 1

## Accomplishments
- Replaced buggy `static char buf[256]` in `type_name_full` with dynamic `StringBuffer`-based implementation
- Added `type_name_to_buffer` recursive helper handling all PepperTypeKind variants (INT, FLOAT, BOOL, STR, VOID, ERROR, ARRAY, BREED, FUNCTION)
- Nested array types now render correctly: `[[int]]`, `[[[str]]]`
- Function types now render correctly: `fn(int, [str]): bool`
- No ASan memcpy-param-overlap abort on any compound type

## Task Commits

Each task was committed atomically:

1. **Task 1: Replace type_name_full with StringBuffer-based implementation** - `f486292` (fix)

**Plan metadata:** `322e228` (docs: complete plan)

## Files Created/Modified
- `src/checker/checker.c` - Replaced type_name_full implementation, added type_name_to_buffer helper, added #include "common/strings.h"

## Decisions Made
- Simple types (int, float, bool, str, void, error) bypass StringBuffer and return string literals from `type_name()` directly. This preserves the existing caller contract where two `type_name_full` calls for simple types in the same printf/snprintf are safe (different pointers). The old code had this behavior implicitly; the new code makes it explicit.
- The static StringBuffer is reused across calls by resetting `buf.count = 0` rather than freeing and reallocating, keeping the same zero-allocation-per-call property as the old static buffer.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Simple types must return string literals to avoid printf aliasing**
- **Found during:** Task 1 (verification)
- **Issue:** Initial implementation routed ALL types through StringBuffer, causing two `type_name_full` calls in the same printf to return the same buffer pointer (second call overwrites first). Tests like `"expected float, got int"` showed `"expected float, got float"`.
- **Fix:** Added early-return for simple types (non-ARRAY, non-BREED, non-FUNCTION) that delegates to `type_name()` which returns static string literals. Only compound types use the StringBuffer path.
- **Files modified:** src/checker/checker.c
- **Verification:** All 17 tests pass, type error messages show correct distinct type names.
- **Committed in:** f486292 (part of Task 1 commit)

---

**Total deviations:** 1 auto-fixed (1 bug)
**Impact on plan:** Auto-fix was essential for correctness. The plan mentioned this aliasing concern but the initial implementation didn't handle it. No scope creep.

## Issues Encountered
None beyond the auto-fixed deviation above.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- type_name_full now handles arbitrarily nested compound types safely
- Downstream phases (9-13) adding dict, set, tuple, matrix types can extend type_name_to_buffer with new cases
- All existing tests pass with no regressions

## Self-Check: PASSED

- FOUND: src/checker/checker.c
- FOUND: 08-04-SUMMARY.md
- FOUND: commit f486292

---
*Phase: 08-foundation-infrastructure-default-parameters*
*Completed: 2026-02-26*
