---
phase: 06-collections-closures-breed
plan: 02
subsystem: runtime
tags: [arrays, collections, type-system, compound-types, vm, compiler]

# Dependency graph
requires:
  - phase: 06-01
    provides: "String methods, OP_INVOKE dispatch, f-string compilation"
  - phase: 04
    provides: "ObjFunction, object system, VM execution loop"
provides:
  - "ObjArray with DynArray elements and element type tracking"
  - "Compound PepperType with TYPE_ARRAY and recursive element_type"
  - "Array literal compilation via OP_ARRAY_NEW"
  - "Array indexing, index assignment, bounds checking"
  - "Array methods: push, pop, length, join"
  - "String split() returning [str] array"
  - "types_equal() for structural compound type comparison"
affects: [06-03-closures, 06-04-breeds]

# Tech tracking
tech-stack:
  added: []
  patterns:
    - "ElemTypeKind enum in object.h mirrors PepperTypeKind to avoid circular deps"
    - "Compound PepperType uses union with nested struct for array element_type pointer"
    - "Parser stores TOKEN_LEFT_BRACKET as name type to signal array type annotations"
    - "Empty array literal returns TYPE_ARRAY with NULL element_type (resolved by annotation)"

key-files:
  created: []
  modified:
    - "src/vm/object.h"
    - "src/vm/object.c"
    - "src/vm/value.c"
    - "src/vm/vm.c"
    - "src/compiler/opcode.h"
    - "src/compiler/compiler.c"
    - "src/checker/checker.h"
    - "src/checker/checker.c"
    - "src/debug/debug.c"
    - "src/parser/ast.h"
    - "src/parser/parser.c"
    - "tests/test_compiler.c"
    - "tests/test_integration.c"

key-decisions:
  - "ElemTypeKind separate from PepperTypeKind to avoid circular header dependency between object.h and checker.h"
  - "Array element type stored as PepperType pointer in compound type, enabling nested [int], [str], [bool], [float]"
  - "Empty array literals return TYPE_ARRAY with NULL element_type; resolved via type annotation in check_var_decl"
  - "Array print format: [elem1, elem2, ...] with string elements quoted"
  - "OP_ARRAY_NEW uses byte operand for count (max 255 elements in literal)"
  - "Array push() returns the array itself for stack consistency (result popped by OP_POP)"

patterns-established:
  - "Compound type system: PepperType struct with union for compound type data (array element_type)"
  - "types_equal() for structural type comparison (handles nested compound types)"
  - "type_name_full() for human-readable compound type names ([int], [str], etc.)"
  - "Runtime method dispatch pattern: invoke_array_method mirrors invoke_string_method"
  - "Parser inner_type field on type_ann for array type annotations [T]"

requirements-completed: [DATA-01]

# Metrics
duration: 8min
completed: 2026-02-25
---

# Phase 6 Plan 02: Arrays Summary

**Dynamic typed arrays with ObjArray, compound TYPE_ARRAY type system, array literal compilation, element access, push/pop/length/join methods, and string split()**

## Performance

- **Duration:** 8 min
- **Started:** 2026-02-25T08:48:15Z
- **Completed:** 2026-02-25T08:57:00Z
- **Tasks:** 2
- **Files modified:** 13

## Accomplishments
- ObjArray object type with DynArray storage and ElemTypeKind element tracking
- Compound PepperType expansion with TYPE_ARRAY kind and recursive element_type pointer
- Full array lifecycle: creation with `[1, 2, 3]`, indexing with `nums[0]`, push/pop/length/join methods
- String split() now returns `[str]` array (previously deferred from Plan 01)
- Homogeneous type enforcement in checker with clear error messages
- Runtime bounds checking on array access with line-number error reporting
- Empty array creation with type annotation: `let empty: [int] = []`
- 19 new tests (8 compiler/checker + 11 integration) with zero regressions

## Task Commits

Each task was committed atomically:

1. **Task 1: ObjArray type, compound PepperType, array type checking, and array opcodes** - `a02fe01` (feat)
2. **Task 2: Array compilation, VM execution, and integration tests** - `a82558f` (feat)

## Files Created/Modified
- `src/vm/object.h` - ObjArray struct, ElemTypeKind enum, IS_ARRAY/AS_ARRAY macros, new_array()
- `src/vm/object.c` - new_array() implementation, obj_free for OBJ_ARRAY
- `src/vm/value.c` - Array printing in value_print and value_to_string
- `src/vm/vm.c` - OP_ARRAY_NEW, OP_INDEX_GET/SET for arrays, invoke_array_method, string split()
- `src/compiler/opcode.h` - OP_ARRAY_NEW, OP_INDEX_SET opcodes
- `src/compiler/compiler.c` - emit_array_literal, index assignment compilation
- `src/checker/checker.h` - TYPE_ARRAY in PepperTypeKind, compound PepperType struct, types_equal, type_name_full
- `src/checker/checker.c` - check_array_literal, array methods/index in checker, resolve_type for [T], types_equal
- `src/debug/debug.c` - Disassembly for OP_ARRAY_NEW, OP_INDEX_SET
- `src/parser/ast.h` - inner_type field on type_ann for array types
- `src/parser/parser.c` - Preserve inner type in array type annotation parsing
- `tests/test_compiler.c` - 8 new tests for array compilation and checker validation
- `tests/test_integration.c` - 11 new end-to-end array tests

## Decisions Made
- Used ElemTypeKind enum in object.h instead of importing PepperTypeKind from checker.h to avoid circular header dependencies
- Empty array literals return TYPE_ARRAY with NULL element_type; check_var_decl resolves from annotation context
- Array print format shows `[1, 2, 3]` for ints and `["a", "b"]` with quotes for strings
- push() returns the array itself for OP_INVOKE stack consistency (result is OP_POP'd anyway)
- Parser stores TOKEN_LEFT_BRACKET in type_ann.name to signal array type, with inner_type node carrying element type

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] Parser array type annotation was discarding inner type**
- **Found during:** Task 1 (Type system expansion)
- **Issue:** Parser's parse_type_annotation for `[int]` stored the `]` token and discarded the inner type node, making it impossible to determine element type in the checker
- **Fix:** Added `inner_type` field to type_ann AST struct; parser now stores inner type node and uses TOKEN_LEFT_BRACKET as marker
- **Files modified:** src/parser/ast.h, src/parser/parser.c
- **Verification:** Checker correctly resolves [int], [str], [bool], [float] annotations
- **Committed in:** a02fe01 (Task 1 commit)

---

**Total deviations:** 1 auto-fixed (Rule 3 - blocking)
**Impact on plan:** Parser fix was necessary for array type annotations to work. No scope creep.

## Issues Encountered
None

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- Array infrastructure complete, ready for closures (Plan 03) and breeds (Plan 04)
- Compound PepperType system established for TYPE_ARRAY; same pattern extends to TYPE_FUNCTION and TYPE_BREED
- types_equal() supports recursive comparison for nested compound types

## Self-Check: PASSED

- All key files verified present
- Commit a02fe01 verified (Task 1)
- Commit a82558f verified (Task 2)
- All 16 test suites pass (100%, 0 failures)

---
*Phase: 06-collections-closures-breed*
*Completed: 2026-02-25*
