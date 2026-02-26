---
phase: 09-dictionaries-sets
plan: 02
subsystem: language-core
tags: [dict, set, checker, compiler, vm, type-checking, methods, indexing]

# Dependency graph
requires:
  - phase: 09-dictionaries-sets
    provides: "ObjDict/ObjSet runtime objects, dict/set AST nodes, OP_DICT_NEW/OP_SET_NEW opcodes, dict[K,V]/set[T] type annotation parsing"
provides:
  - "TYPE_DICT and TYPE_SET type checker kinds with full structural equality"
  - "Type-checked dict methods: has, get, remove, length, keys, values, merge"
  - "Type-checked set methods: add, remove, has, length, union, intersect, diff"
  - "Dict/set literal type inference and validation (hashability enforcement)"
  - "Dict index access (d[key]) and assignment (d[key]=val) with type checking"
  - "Compiler emission of OP_DICT_NEW and OP_SET_NEW with stack layout"
  - "VM execution of all dict/set operations with proper retain/release"
  - "Dict/set bark output format: {\"a\": 1} for dicts, {1, 2} for sets"
affects: [09-03]

# Tech tracking
tech-stack:
  added: []
  patterns:
    - "Void-returning methods push INT_VAL(0) sentinel for OP_POP compatibility"
    - "Dict/set methods follow array method dispatch pattern in OP_INVOKE"

key-files:
  created: []
  modified:
    - "src/checker/checker.h"
    - "src/checker/checker.c"
    - "src/compiler/compiler.c"
    - "src/vm/vm.c"
    - "src/vm/value.c"
    - "src/common/value_table.c"

key-decisions:
  - "Void-returning methods (remove, add) push INT_VAL(0) sentinel so OP_POP in expression statements has a value to discard"
  - "Dict/set type names use StringBuffer path (type_name_full) for compound rendering like dict[str, int] and set[int]"

patterns-established:
  - "Collection method dispatch: static invoke_X_method functions called from OP_INVOKE switch"
  - "Void method sentinel: all VM method handlers must push a result value even for void methods"

requirements-completed: [DICT-01, DICT-02, DICT-03, DICT-04, DICT-05, DICT-06, DICT-07, SET-01, SET-02, SET-03, SET-04, SET-05, SET-06]

# Metrics
duration: 16min
completed: 2026-02-26
---

# Phase 9 Plan 2: Dict/Set Checker, Compiler, and VM Summary

**Full dict/set pipeline: TYPE_DICT/TYPE_SET checking with method signatures, compiler emission of OP_DICT_NEW/OP_SET_NEW, and VM execution of 14 methods plus index access/assignment**

## Performance

- **Duration:** 16 min
- **Started:** 2026-02-26T02:16:45Z
- **Completed:** 2026-02-26T02:32:45Z
- **Tasks:** 2
- **Files modified:** 6

## Accomplishments
- Type checker validates dict and set literals, annotations, method calls, and index operations with hashability enforcement
- Compiler emits OP_DICT_NEW and OP_SET_NEW with correct stack layout for key-value pairs and elements
- VM executes all 7 dict methods (has, get, remove, length, keys, values, merge) and 7 set methods (add, remove, has, length, union, intersect, diff) with proper memory management
- Dict index access and assignment work with retain/release correctness; missing key produces helpful error with .get() suggestion

## Task Commits

Each task was committed atomically:

1. **Task 1: Extend type checker with TYPE_DICT/TYPE_SET** - `c2eb4d7` (feat)
2. **Task 2: Implement compiler emission and VM execution** - `000b622` (feat)

## Files Created/Modified
- `src/checker/checker.h` - Added TYPE_DICT, TYPE_SET to PepperTypeKind; dict/set union fields
- `src/checker/checker.c` - resolve_type for dict[K,V]/set[T], check_dict_literal, check_set_literal, 14 method signatures, index/assign checking
- `src/compiler/compiler.c` - emit_dict_literal, emit_set_literal, NODE_DICT_LITERAL/NODE_SET_LITERAL in emit_node
- `src/vm/vm.c` - OP_DICT_NEW/OP_SET_NEW handlers, invoke_dict_method, invoke_set_method, OP_INDEX_GET/SET for dicts, OP_INVOKE dispatch
- `src/vm/value.c` - OBJ_DICT/OBJ_SET cases in print_object and value_to_string for bark output
- `src/common/value_table.c` - Fixed value_table_delete to decrement count on tombstone placement

## Decisions Made
- Void-returning methods (dict.remove, set.add, set.remove) push INT_VAL(0) as sentinel so the OP_POP emitted by expression statements has a value to consume
- type_name_full routes TYPE_DICT and TYPE_SET through StringBuffer path for compound type rendering (e.g., "dict[str, int]")

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Fixed value_table_delete not decrementing count**
- **Found during:** Task 2 (VM execution testing)
- **Issue:** value_table_delete placed tombstone but did not decrement table->count, causing dict.length() and set.length() to report stale counts after remove operations
- **Fix:** Added `table->count--` after tombstone placement in value_table_delete
- **Files modified:** src/common/value_table.c
- **Verification:** dict remove test shows correct count (2 -> 3 -> 2)
- **Committed in:** 000b622 (Task 2 commit)

**2. [Rule 1 - Bug] Fixed void-returning methods not pushing stack sentinel**
- **Found during:** Task 2 (VM execution testing)
- **Issue:** dict.remove(), set.add(), and set.remove() returned INTERPRET_OK without pushing a value, but emit_expr_stmt always emits OP_POP which would pop the wrong value
- **Fix:** Added `push(vm, INT_VAL(0))` after stack cleanup in all void-returning method handlers
- **Files modified:** src/vm/vm.c
- **Verification:** Multiple remove/add calls in sequence work correctly without stack corruption
- **Committed in:** 000b622 (Task 2 commit)

**3. [Rule 2 - Missing Critical] Added OBJ_DICT/OBJ_SET to print_object and value_to_string**
- **Found during:** Task 2 (full clean build)
- **Issue:** value.c switch on OBJ_TYPE lacked OBJ_DICT and OBJ_SET cases, causing -Werror=switch compile failure and missing bark() output support
- **Fix:** Added dict format {"key": val} and set format {val1, val2} to both print_object and value_to_string
- **Files modified:** src/vm/value.c
- **Verification:** bark(d) prints {"a": 1}, bark(s) prints {1, 2, 3}
- **Committed in:** 000b622 (Task 2 commit)

---

**Total deviations:** 3 auto-fixed (2 bugs, 1 missing critical)
**Impact on plan:** All auto-fixes necessary for correctness. No scope creep.

## Issues Encountered
- Incremental build cached stale object files from before plan 09-01 changes; a clean rebuild resolved the dict[K,V] type annotation parsing issue

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- All dict and set operations functional; ready for Plan 09-03 (for-loop iteration and integration tests)
- 14 methods fully operational across both collection types with proper type checking and memory management

---
*Phase: 09-dictionaries-sets*
*Completed: 2026-02-26*

## Self-Check: PASSED

All 6 files found. Both task commits verified (c2eb4d7, 000b622). All key artifacts confirmed: TYPE_DICT, TYPE_SET, check_dict_literal, emit_dict_literal, invoke_dict_method, invoke_set_method, OBJ_DICT in value.c, count decrement fix in value_table.c. 17/17 tests pass.
