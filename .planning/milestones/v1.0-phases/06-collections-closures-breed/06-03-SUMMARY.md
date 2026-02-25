---
phase: 06-collections-closures-breed
plan: 03
subsystem: compiler, vm
tags: [closures, upvalues, ObjClosure, ObjUpvalue, capture-by-reference, nested-functions]

# Dependency graph
requires:
  - phase: 06-01
    provides: "String/f-string infrastructure and OP_INVOKE pattern"
  - phase: 05-02
    provides: "ObjFunction, CallFrame, OP_CALL/OP_RETURN, function-based compilation"
provides:
  - "ObjClosure and ObjUpvalue object types"
  - "Compiler upvalue resolution with transitive capture"
  - "OP_CLOSURE variable-length instruction with upvalue descriptors"
  - "VM upvalue management (open/closed lifecycle)"
  - "All user-defined functions are ObjClosure (even 0 upvalues)"
affects: [06-04-breed-definitions, future-first-class-functions, future-lambda-expressions]

# Tech tracking
tech-stack:
  added: []
  patterns: [clox-closure-pattern, open-upvalue-linked-list, capture-by-reference, two-pass-nested-functions]

key-files:
  created: []
  modified:
    - src/vm/object.h
    - src/vm/object.c
    - src/vm/value.c
    - src/vm/vm.h
    - src/vm/vm.c
    - src/compiler/opcode.h
    - src/compiler/compiler.h
    - src/compiler/compiler.c
    - src/checker/checker.c
    - src/debug/debug.c
    - tests/test_compiler.c
    - tests/test_vm.c
    - tests/test_integration.c

key-decisions:
  - "06-03: Top-level script closure NOT pushed on stack (backward compat with slot indices, ref counting makes GC roots unnecessary)"
  - "06-03: Checker two-pass extended to nested function bodies (register nested fn signatures before checking body)"
  - "06-03: Lambda expressions and function type annotations deferred (not needed for core closure capture)"

patterns-established:
  - "Closure pattern: All user functions are ObjClosure wrapping ObjFunction with upvalue pointer array"
  - "Upvalue lifecycle: open (points to stack) -> closed (heap-copied) when scope exits via OP_CLOSE_UPVALUE"
  - "Nested function registration: check_fn_def does two-pass like check_program for nested fn signatures"

requirements-completed: [FUNC-04]

# Metrics
duration: 20min
completed: 2026-02-25
---

# Phase 6 Plan 3: Closures Summary

**ObjClosure/ObjUpvalue types with compiler upvalue resolution, VM open/closed upvalue lifecycle, and capture-by-reference semantics for nested functions**

## Performance

- **Duration:** ~20 min (across two sessions due to context continuation)
- **Started:** 2026-02-25
- **Completed:** 2026-02-25
- **Tasks:** 2
- **Files modified:** 13

## Accomplishments
- All user-defined functions are now ObjClosure objects (even with 0 upvalues), following the standard clox pattern
- Closures capture variables from enclosing scopes by reference with full read/write support
- Transitive capture works across multiple scope levels (grandparent -> parent -> child)
- Upvalues correctly close when scope exits: stack value copied to heap, pointer redirected
- VM open_upvalues linked list deduplicates and maintains stack-order sorting
- Checker extended with two-pass for nested function bodies, allowing nested functions to call each other

## Task Commits

Each task was committed atomically:

1. **Task 1: ObjClosure/ObjUpvalue types, compiler upvalue resolution, OP_CLOSURE emission** - `e0944a0` (feat)
2. **Task 2: VM closure execution, upvalue management, and integration tests** - `e704a7f` (feat)

**Plan metadata:** (pending final commit)

## Files Created/Modified
- `src/vm/object.h` - Added OBJ_CLOSURE, OBJ_UPVALUE enum values, ObjUpvalue/ObjClosure structs, IS_/AS_ macros, upvalue_count on ObjFunction
- `src/vm/object.c` - new_closure(), new_upvalue() allocation, obj_free for closure/upvalue
- `src/vm/value.c` - print_object/value_to_string for OBJ_CLOSURE and OBJ_UPVALUE
- `src/vm/vm.h` - ObjClosure* in CallFrame, ObjUpvalue* open_upvalues in VM
- `src/vm/vm.c` - capture_upvalue(), close_upvalues(), OP_CLOSURE/GET_UPVALUE/SET_UPVALUE/CLOSE_UPVALUE handlers, updated OP_CALL for ObjClosure, OP_RETURN closes upvalues
- `src/compiler/opcode.h` - OP_CLOSURE, OP_GET_UPVALUE, OP_SET_UPVALUE, OP_CLOSE_UPVALUE
- `src/compiler/compiler.h` - is_captured on Local, CompilerUpvalue struct, upvalues[256] array
- `src/compiler/compiler.c` - add_upvalue(), resolve_upvalue(), emit_fn_def emits OP_CLOSURE, end_scope emits OP_CLOSE_UPVALUE for captured locals, emit_break/emit_continue updated
- `src/checker/checker.c` - check_fn_def pre-registers nested function signatures (two-pass)
- `src/debug/debug.c` - Disassembly for OP_CLOSURE (variable-length), OP_GET/SET_UPVALUE, OP_CLOSE_UPVALUE
- `tests/test_compiler.c` - Updated 2 tests: expect OP_CLOSURE instead of OP_CONSTANT for function defs
- `tests/test_vm.c` - Updated 4 tests: wrap ObjFunction in ObjClosure for OP_CALL
- `tests/test_integration.c` - Added 6 new closure tests: capture_read, capture_mutate, transitive, no_capture, existing_functions_still_work, multiple_closures_same_variable

## Decisions Made
- **Top-level script closure not pushed on stack:** Unlike clox which pushes the script closure at slot 0, we keep it only in the CallFrame. This preserves backward compatibility with existing local slot indices (decision 05-02 says "Top-level script compiler does not reserve slot 0 for function"). Works because Pepper uses ref counting, not GC, so the closure doesn't need to be on the stack as a GC root.
- **Checker two-pass for nested functions:** Extended check_fn_def to do a pre-registration pass for nested NODE_FN_DEF statements, mirroring what check_program does at the top level. This allows nested functions to call each other and to be called before their definition within the same scope.
- **Lambda expressions deferred:** The plan mentioned anonymous closures (lambda expressions) and function type annotations (arrow syntax). These were not implemented because: (1) the parser doesn't have lambda syntax support, (2) function type annotations require parser changes, (3) the core closure functionality works without them. They can be added in a future plan.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] Checker doesn't support nested function definitions**
- **Found during:** Task 2 (integration test execution)
- **Issue:** The type checker's two-pass approach (register signatures, then check bodies) only worked at the program level. Nested functions defined inside other functions were not registered in the functions table, causing "undefined function 'inner'" errors.
- **Fix:** Added a pre-registration pass in check_fn_def that scans the function body for NODE_FN_DEF statements and calls register_function_signature() for each, before checking the body statements.
- **Files modified:** src/checker/checker.c
- **Verification:** All 6 closure integration tests pass, including transitive capture and mutual references.
- **Committed in:** e704a7f (Task 2 commit)

---

**Total deviations:** 1 auto-fixed (1 blocking)
**Impact on plan:** Essential fix for nested function calls. The checker's top-level-only two-pass was architecturally correct but incomplete for closures. No scope creep.

### Deferred from Plan

- **Lambda expressions (anonymous closures):** Requires parser syntax support for `fn(params): expr` without a name. Deferred to future plan.
- **Function type annotations (arrow syntax):** Requires parser support for `(int, int) -> int` in type positions. Deferred to future plan.
- **TYPE_FUNCTION in PepperType:** Not added since function type annotations aren't implemented yet.

## Issues Encountered
- **vm_interpret stack layout:** Initially followed clox pattern of pushing the script closure on the stack at slot 0, which would shift all existing local variable indices by 1. Reverted to storing the closure only in the CallFrame (not on stack), maintaining backward compatibility. The ref-counting memory model makes this safe.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- All functions are ObjClosure, ready for breed methods in Plan 04
- Upvalue infrastructure complete, ready for first-class function values when function type annotations are added
- 16 test suites, 100% passing (all 73+ integration tests green)

## Self-Check: PASSED

- All 13 modified files verified present
- Commit e0944a0 (Task 1) verified in git log
- Commit e704a7f (Task 2) verified in git log
- 06-03-SUMMARY.md verified present
- All 16 test suites pass (ctest 100%)

---
*Phase: 06-collections-closures-breed*
*Completed: 2026-02-25*
