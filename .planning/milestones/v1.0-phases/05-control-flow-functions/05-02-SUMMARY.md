---
phase: 05-control-flow-functions
plan: 02
subsystem: compiler
tags: [bytecode, functions, call-dispatch, recursion, stack-overflow, ObjFunction, FizzBuzz]

# Dependency graph
requires:
  - phase: 05-control-flow-functions
    provides: "ObjFunction type, per-function chunks, compiler restructure with enclosing pointer, control flow bytecode"
provides:
  - "Function definition compilation (emit_fn_def) creating ObjFunction values with per-function chunks"
  - "General function call dispatch via OP_CALL in VM (push CallFrame, execute function body)"
  - "OP_RETURN from functions (pop CallFrame, return value to caller)"
  - "Stack overflow protection at 1024 frames with last-5-calls error trace"
  - "vm_interpret accepts ObjFunction* instead of Chunk* (cleaner API)"
  - "FizzBuzz end-to-end acceptance test passing"
affects: [06-collections-closures]

# Tech tracking
tech-stack:
  added: []
  patterns:
    - "Child Compiler with enclosing pointer for nested function compilation"
    - "OP_FALSE void sentinel before OP_RETURN for void functions and script-level return"
    - "CallFrame stack push/pop for function call dispatch"
    - "run_chunk() test helper wrapping Chunk in ObjFunction for VM tests"

key-files:
  created: []
  modified:
    - "src/compiler/compiler.c"
    - "src/vm/vm.c"
    - "src/vm/vm.h"
    - "src/main.c"
    - "tests/test_compiler.c"
    - "tests/test_vm.c"
    - "tests/test_integration.c"

key-decisions:
  - "Top-level script compiler does NOT reserve slot 0 for function value (preserves backward compatibility with existing local slot indices)"
  - "vm_interpret signature changed to accept ObjFunction* instead of Chunk* for cleaner function-based API"
  - "OP_FALSE used as void sentinel before all OP_RETURN instructions (script and function level) to ensure pop() in OP_RETURN always has a value"
  - "Stack overflow reported with last 5 call frames for debugging recursive depth issues"
  - "Function parameters start at slot 1 (slot 0 reserved for function itself in child compiler)"

patterns-established:
  - "init_compiler() helper centralizes Compiler initialization for both script and function contexts"
  - "emit_fn_def creates child Compiler, compiles body, emits ObjFunction as OP_CONSTANT in parent"
  - "General function calls: compile callee + args + OP_CALL(arg_count); bark() remains special-cased as OP_BARK"

requirements-completed: [FUNC-01, FUNC-02, FUNC-03]

# Metrics
duration: 7min
completed: 2026-02-25
---

# Phase 5 Plan 02: Function Calls & FizzBuzz Summary

**Function call dispatch via OP_CALL/OP_RETURN with per-function ObjFunction chunks, recursive factorial/fibonacci, 1024-frame stack overflow protection, and FizzBuzz acceptance test**

## Performance

- **Duration:** 7 min
- **Started:** 2026-02-25T07:38:53Z
- **Completed:** 2026-02-25T07:46:12Z
- **Tasks:** 2
- **Files modified:** 7

## Accomplishments
- Implemented function definition compilation creating ObjFunction values with per-function bytecode chunks
- Implemented VM OP_CALL dispatch (push CallFrame) and OP_RETURN (pop CallFrame, return value to caller)
- Added stack overflow protection at 1024 frames with last-5-calls error trace
- FizzBuzz acceptance test passes end-to-end through full pipeline (parse -> check -> compile -> VM)
- Recursive factorial and fibonacci work correctly
- 25 new tests added (6 compiler + 5 VM + 14 integration)

## Task Commits

Each task was committed atomically:

1. **Task 1: Function definition compilation and general call emission** - `35ce2de` (feat)
2. **Task 2: VM call/return dispatch, stack overflow protection, pipeline update, FizzBuzz** - `227d20a` (feat)

## Files Created/Modified
- `src/compiler/compiler.c` - Added emit_fn_def, init_compiler(), general emit_call, OP_FALSE void sentinel before script OP_RETURN
- `src/vm/vm.c` - Implemented OP_CALL dispatch, OP_RETURN from functions, runtime_error_overflow(), updated vm_interpret to accept ObjFunction*
- `src/vm/vm.h` - Changed vm_interpret signature from Chunk* to ObjFunction*
- `src/main.c` - Updated pipeline to pass ObjFunction* to vm_interpret
- `tests/test_compiler.c` - Added 6 function compilation tests, updated 8 existing tests for OP_FALSE+OP_RETURN pattern
- `tests/test_vm.c` - Added run_chunk() helper, 5 new function call tests, updated all existing tests for ObjFunction-based API
- `tests/test_integration.c` - Added 14 integration tests including FizzBuzz, updated run_program() for new API

## Decisions Made
- Top-level script compiler does not reserve slot 0 for the script function value, preserving backward compatibility with all existing local variable slot indices. Only child function compilers reserve slot 0.
- Changed vm_interpret to accept ObjFunction* instead of Chunk*, making the API cleaner and more consistent with function-based compilation.
- Added OP_FALSE void sentinel before all script-level OP_RETURN instructions to ensure the pop() in OP_RETURN always has a value on the stack. This required updating 8 existing compiler tests to account for the extra byte.
- Stack overflow error shows the last 5 call frames with function names and line numbers for debugging deep recursion.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Script-level OP_RETURN stack underflow**
- **Found during:** Task 2 (OP_RETURN implementation)
- **Issue:** OP_RETURN now pops a return value, but the script-level OP_RETURN had no value on the stack (bark() consumes its argument, leaving stack empty)
- **Fix:** Added OP_FALSE void sentinel before script-level OP_RETURN in NODE_PROGRAM compilation
- **Files modified:** src/compiler/compiler.c, tests/test_compiler.c (8 existing tests updated)
- **Verification:** All 16 test suites pass
- **Committed in:** 227d20a (Task 2 commit)

---

**Total deviations:** 1 auto-fixed (1 bug)
**Impact on plan:** Essential fix for correct OP_RETURN behavior. No scope creep.

## Issues Encountered
- Changing vm_interpret from Chunk* to ObjFunction* required updating all hand-constructed VM tests to wrap chunks in ObjFunction objects. Added a run_chunk() helper to minimize boilerplate.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- All Phase 5 requirements complete (FLOW-01 through FLOW-05, FUNC-01 through FUNC-03)
- ObjFunction infrastructure ready for Phase 6 closures
- CallFrame stack and vm_interpret(ObjFunction*) API ready for first-class function support
- All 16 test suites (100+ tests) pass with zero regressions

## Self-Check: PASSED

- All 7 modified files: FOUND
- Commit 35ce2de (Task 1): FOUND
- Commit 227d20a (Task 2): FOUND
- emit_fn_def in compiler.c: FOUND
- OP_CALL dispatch in vm.c: FOUND
- runtime_error_overflow in vm.c: FOUND
- vm_interpret(ObjFunction*) in vm.h: FOUND
- FizzBuzz test in test_integration.c: FOUND
- All 16 test suites: PASSED

---
*Phase: 05-control-flow-functions*
*Completed: 2026-02-25*
