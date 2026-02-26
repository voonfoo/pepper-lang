---
phase: 08-foundation-infrastructure-default-parameters
plan: 01
subsystem: infra
tags: [hashing, hash-table, refcount, type-display, splitmix64, fnv1a]

# Dependency graph
requires: []
provides:
  - value_hash and value_is_hashable for dict/set key support
  - ValueTable (Value-keyed open-addressed hash table)
  - value_retain/value_release inline helpers for container lifetimes
  - Dynamic type_name_full with StringBuffer (no static buffer aliasing)
affects: [09-collection-types-dicts, 10-collection-types-sets, 11-iterators-for-in]

# Tech tracking
tech-stack:
  added: []
  patterns:
    - "splitmix64 finalizer for integer hashing"
    - "FNV-1a via fnv1a_hash for double hashing"
    - "Value-keyed hash table mirroring Table pattern"
    - "StringBuffer-based recursive type name rendering"
    - "Element release in obj_release (not obj_free) to prevent cascading frees during bulk cleanup"

key-files:
  created:
    - src/common/value_table.h
    - src/common/value_table.c
  modified:
    - src/vm/value.h
    - src/vm/value.c
    - src/vm/object.h
    - src/vm/object.c
    - src/checker/checker.c
    - src/CMakeLists.txt
    - tests/test_value.c

key-decisions:
  - "ObjArray element release in obj_release not obj_free to avoid use-after-free during intern_table_free bulk cleanup"
  - "ValueTable does not retain/release keys or values -- caller manages lifetimes"
  - "type_name_full uses static StringBuffer with count reset for allocation reuse"

patterns-established:
  - "Value hashing: splitmix64 for ints, NaN-canonicalized FNV-1a for doubles, cached hash for strings"
  - "Container element release: always in obj_release (refcount-driven path), never in obj_free (bulk-free path)"

requirements-completed: [INFRA-01, INFRA-02, INFRA-03, INFRA-04]

# Metrics
duration: 8min
completed: 2026-02-26
---

# Phase 8 Plan 01: Foundation Infrastructure Summary

**Value hashing with splitmix64/FNV-1a, Value-keyed hash table, value_retain/value_release helpers, and dynamic StringBuffer-based type_name_full**

## Performance

- **Duration:** 8 min
- **Started:** 2026-02-26T00:37:34Z
- **Completed:** 2026-02-26T00:45:26Z
- **Tasks:** 2
- **Files modified:** 9

## Accomplishments
- Implemented value_hash (splitmix64 for ints, NaN-canonical FNV-1a for doubles, cached hash for strings) and value_is_hashable
- Created ValueTable: open-addressed hash table keyed by Value with 0.75 load factor, linear probing, tombstone handling
- Added value_retain/value_release inline helpers; fixed ObjArray element lifetime management
- Replaced buggy static-buffer type_name_full with recursive StringBuffer-based type_name_to_buffer
- Added 9 new unit tests (5 hash, 4 ValueTable), all passing; 0 regressions in 17 test suites

## Task Commits

Each task was committed atomically:

1. **Task 1: Implement value_hash, value_is_hashable, and value_retain/value_release** - `3fe384e` (feat)
2. **Task 2: Implement ValueTable and dynamic type_name_full** - `bea910f` (feat)

## Files Created/Modified
- `src/vm/value.h` - Added value_hash and value_is_hashable declarations
- `src/vm/value.c` - Implemented hash_int64 (splitmix64), hash_double (FNV-1a with NaN canonicalization), value_hash, value_is_hashable
- `src/vm/object.h` - Added value_retain/value_release inline helpers
- `src/vm/object.c` - Moved array element release from obj_free to obj_release; added comment explaining why
- `src/common/value_table.h` - ValueTable struct and API declarations (init, free, get, set, delete)
- `src/common/value_table.c` - Open-addressed hash table implementation with 0.75 load factor
- `src/checker/checker.c` - Replaced type_name_full with StringBuffer-based type_name_to_buffer; added strings.h include
- `src/CMakeLists.txt` - Added common/value_table.c to pepper_lib sources
- `tests/test_value.c` - Added 9 new tests (5 hash + 4 ValueTable)

## Decisions Made
- ObjArray element release placed in obj_release (not obj_free) because intern_table_free iterates the objects linked list calling obj_free directly; cascading value_release from obj_free would corrupt the list and cause use-after-free
- ValueTable does not auto-retain/release keys or values -- caller is responsible for lifetime management (matches the plan and keeps the table generic for dict/set implementations)
- type_name_full uses a static StringBuffer that resets count to 0 on each call (reuses allocation, no per-call malloc)

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Fixed ObjArray use-after-free during intern_table_free**
- **Found during:** Task 2 (verification step, ctest discovered integration test crash)
- **Issue:** Task 1's obj_free for OBJ_ARRAY called value_release on each element. During intern_table_free bulk cleanup, this caused cascading obj_release calls that freed strings still in the objects linked list, leading to heap-use-after-free (ASan abort)
- **Fix:** Moved element release loop from obj_free to obj_release. obj_free (called during bulk cleanup) only frees the array struct; obj_release (called during normal refcount-driven free) releases elements first
- **Files modified:** src/vm/object.c
- **Verification:** All 17 test suites pass (134 integration tests, 49 value tests), ASan clean
- **Committed in:** bea910f (Task 2 commit)

---

**Total deviations:** 1 auto-fixed (1 bug)
**Impact on plan:** Essential correctness fix. The plan's instruction to add value_release in obj_free was conceptually correct but incompatible with the existing bulk-cleanup pattern. No scope creep.

## Issues Encountered
None beyond the auto-fixed deviation above.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- value_hash and ValueTable are ready for ObjDict (Phase 9) and ObjSet (Phase 10)
- value_retain/value_release are ready for container element lifetime management
- type_name_full correctly renders nested compound types for error messages
- All infrastructure primitives tested in isolation with 9 new unit tests

---
*Phase: 08-foundation-infrastructure-default-parameters*
*Completed: 2026-02-26*
