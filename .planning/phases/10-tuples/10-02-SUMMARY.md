---
phase: 10-tuples
plan: 02
subsystem: checker, compiler, vm
tags: [tuples, type-checking, compilation, vm-execution, structural-equality, hashing, destructuring]

# Dependency graph
requires:
  - phase: 10-tuples/01
    provides: "NODE_TUPLE_LITERAL, NODE_TUPLE_DESTRUCTURE, ObjTuple, OP_TUPLE_NEW"
provides:
  - "TYPE_TUPLE in checker with per-element type tracking and recursive hashability"
  - "Tuple type annotation resolution, literal checking, destructuring checking with wildcard support"
  - "Tuple compile to OP_TUPLE_NEW with sequential index-get destructuring using hidden locals"
  - "VM tuple creation, index access, immutability enforcement, length()/elements() methods"
  - "Structural equality, FNV-1a hashing, and print/to_string for tuples"
affects: [11-breeds, 12-default-params, 13-pattern-matching]

# Tech tracking
tech-stack:
  added: []
  patterns:
    - "Recursive hashability checking: is_hashable_type_full() traverses tuple element types"
    - "Hidden local pattern: $tup temporary for destructuring avoids re-evaluating initializer"
    - "Heterogeneous elements() return type: uses first element type for type inference"

key-files:
  created: []
  modified:
    - src/checker/checker.h
    - src/checker/checker.c
    - src/compiler/compiler.c
    - src/vm/vm.c
    - src/vm/value.c

key-decisions:
  - "Replaced is_hashable_type(kind) with recursive is_hashable_type_full(type*) for tuple element traversal"
  - "Tuple elements() returns array typed with first element type for heterogeneous tuples"
  - "Tuple destructuring uses hidden $tup local with sequential OP_INDEX_GET"

patterns-established:
  - "Recursive type property checking: is_hashable_type_full pattern for compound types"
  - "VM tuple method dispatch: invoke_tuple_method with length/elements"

requirements-completed: [TUPL-01, TUPL-02, TUPL-03, TUPL-04, TUPL-05, TUPL-06]

# Metrics
duration: 12min
completed: 2026-02-26
---

# Phase 10 Plan 02: Tuple Checker/Compiler/VM Summary

**TYPE_TUPLE with per-element checking, recursive hashability, OP_TUPLE_NEW compilation, VM index access/immutability/methods, and structural equality/hashing**

## Performance

- **Duration:** 12 min
- **Started:** 2026-02-26T03:43:00Z
- **Completed:** 2026-02-26T03:55:00Z
- **Tasks:** 2
- **Files modified:** 5

## Accomplishments
- Full tuple type system integration: TYPE_TUPLE with per-element types, type_name_to_buffer formatting as (int, str, bool), types_equal with element-wise comparison
- Recursive hashability checking: tuples are hashable iff all elements are hashable, enabling tuples as dict keys and set members
- Complete compilation pipeline: emit_tuple_literal emits elements then OP_TUPLE_NEW, emit_tuple_destructure uses hidden $tup local with sequential index-gets
- VM execution: OP_TUPLE_NEW pops N values into ObjTuple, index access with bounds checking, immutability enforcement, length()/elements() methods
- Structural equality (element-wise ==), FNV-1a hash combination, print/to_string with proper formatting
- All 17 existing tests pass, comprehensive end-to-end tests verified (literals, typed, index, destructuring, wildcard, methods, equality, nesting, dict keys)

## Task Commits

Each task was committed atomically:

1. **Task 1: Add TYPE_TUPLE to checker with full type system integration** - `5df83f7` (feat)
2. **Task 2: Add tuple compilation, VM execution, and value operations** - `5a19300` (feat)

## Files Created/Modified
- `src/checker/checker.h` - Added TYPE_TUPLE to PepperTypeKind, tuple union member with element_types and count
- `src/checker/checker.c` - TYPE_TUPLE in type_name/type_name_to_buffer/type_name_full/types_equal, is_hashable_type_full recursive check, resolve_type for tuple annotations, check_tuple_literal, check_tuple_destructure with wildcard, tuple index/assign/method/equality checking
- `src/compiler/compiler.c` - emit_tuple_literal (elements + OP_TUPLE_NEW), emit_tuple_destructure ($tup hidden local + index-gets), emit_node wiring
- `src/vm/vm.c` - OP_TUPLE_NEW handler, OP_INDEX_GET for OBJ_TUPLE, OP_INDEX_SET rejection, invoke_tuple_method (length/elements), OP_INVOKE dispatch
- `src/vm/value.c` - OBJ_TUPLE in print_object/value_to_string, structural equality in values_equal, FNV-1a hashing in value_hash, recursive value_is_hashable

## Decisions Made
- Replaced simple is_hashable_type(PepperTypeKind) with recursive is_hashable_type_full(const PepperType*) to support compound type traversal -- tuples with all-hashable elements are hashable, tuples containing arrays/dicts are not
- Tuple elements() method returns array typed with first element's type for heterogeneous tuples -- pragmatic approach since the checker doesn't have union/any types
- Tuple destructuring uses hidden $tup local variable (following existing $coll pattern from for-each loops) to avoid re-evaluating the initializer expression

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 2 - Missing Critical] Fixed elements() return type for proper type inference**
- **Found during:** Task 2 (verification)
- **Issue:** elements() returned array type with NULL element_type, triggering "cannot infer type of empty array" error on `let arr = t.elements()`
- **Fix:** Changed to derive element type from tuple's first element type (or TYPE_INT for empty tuples)
- **Files modified:** src/checker/checker.c
- **Verification:** `let arr = t.elements()` compiles and runs correctly
- **Committed in:** 5a19300 (Task 2 commit)

---

**Total deviations:** 1 auto-fixed (1 missing critical)
**Impact on plan:** Essential for elements() method usability. No scope creep.

## Issues Encountered
None

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- Tuple feature is complete across all layers (parser, checker, compiler, VM)
- Phase 10 (Tuples) is fully done -- ready for Phase 11 (Breeds)
- Tuples can be used as dict keys, set members, function arguments/returns, and in destructuring
- No blockers

---
*Phase: 10-tuples*
*Completed: 2026-02-26*

## Self-Check: PASSED
