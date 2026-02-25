---
phase: 07-modules-standard-library-polish
plan: 01
subsystem: vm, stdlib, compiler
tags: [native-functions, input, ObjNative, OP_GET_GLOBAL, stdlib]

# Dependency graph
requires:
  - phase: 06-collections-closures-breed
    provides: "ObjClosure-based function calls, OP_CALL dispatch, VM globals table"
provides:
  - "ObjNative type for calling C functions from Pepper code"
  - "NativeFn calling convention (VM*, arg_count, args) -> Value"
  - "define_native() helper for registering native functions in VM globals"
  - "OP_GET_GLOBAL opcode for accessing globals by name"
  - "input(prompt) native function reading stdin"
  - "Checker recognition of input() signature (str) -> str"
affects: [07-02, 07-03, 07-04, 07-05]

# Tech tracking
tech-stack:
  added: [stdlib module]
  patterns: [ObjNative dispatch via OP_CALL, OP_GET_GLOBAL for native builtins, NativeFn convention]

key-files:
  created:
    - src/stdlib/stdlib.h
    - src/stdlib/stdlib.c
  modified:
    - src/vm/object.h
    - src/vm/object.c
    - src/vm/vm.h
    - src/vm/vm.c
    - src/vm/value.c
    - src/compiler/opcode.h
    - src/compiler/compiler.c
    - src/checker/checker.c
    - src/debug/debug.c
    - src/CMakeLists.txt
    - src/main.c
    - tests/test_vm.c
    - tests/test_integration.c

key-decisions:
  - "Added OP_GET_GLOBAL opcode for native function lookup since compiler has no global variable mechanism (all vars are locals/upvalues)"
  - "Compiler uses is_native_builtin() check to emit OP_GET_GLOBAL for known native names instead of local/upvalue resolution"
  - "NativeFn typedef includes VM* pointer for future natives that need runtime access (e.g., runtime_error)"
  - "ObjNative name is NOT owned (points to static string) to avoid allocation for stdlib registration"
  - "bark() remains special-cased OP_BARK opcode; input() uses general OP_CALL through ObjNative"

patterns-established:
  - "Native function registration: define_native(vm, name, fn_ptr, arity) in stdlib.c"
  - "Global name resolution: OP_GET_GLOBAL + name constant index for native builtins"
  - "Checker built-in registration: register_builtin_* functions with FunctionSignature"

requirements-completed: [IO-02]

# Metrics
duration: 15min
completed: 2026-02-25
---

# Phase 7 Plan 01: Native Function Infrastructure Summary

**ObjNative type with OP_CALL dispatch, OP_GET_GLOBAL for native builtins, input(prompt) stdlib function, and checker recognition**

## Performance

- **Duration:** 15 min
- **Started:** 2026-02-25T14:54:57Z
- **Completed:** 2026-02-25T15:10:45Z
- **Tasks:** 2
- **Files modified:** 15

## Accomplishments
- Added ObjNative type to the object system with NativeFn calling convention
- VM dispatches native calls via OP_CALL without creating a CallFrame (direct C function invocation)
- Added OP_GET_GLOBAL opcode and compiler support for accessing native builtins from globals table
- Implemented input(prompt) as first stdlib native: prints prompt, reads stdin line, returns str
- Checker validates input() signature with strict str parameter type
- All 16 test suites pass with 7 new tests (3 VM + 4 integration)

## Task Commits

Each task was committed atomically:

1. **Task 1: Add ObjNative type and VM native call dispatch** - `ccc2975` (feat)
2. **Task 2: Update checker for input() and add integration tests** - `8312dce` (feat)

## Files Created/Modified
- `src/stdlib/stdlib.h` - Native function registration API (register_builtin_natives)
- `src/stdlib/stdlib.c` - input() implementation and registration
- `src/vm/object.h` - OBJ_NATIVE enum, NativeFn typedef, ObjNative struct, IS_NATIVE/AS_NATIVE macros
- `src/vm/object.c` - new_native() allocator, OBJ_NATIVE in obj_free
- `src/vm/vm.h` - define_native() declaration, struct VM tag for forward declaration
- `src/vm/vm.c` - OBJ_NATIVE dispatch in OP_CALL, OP_GET_GLOBAL handler, define_native() implementation
- `src/vm/value.c` - OBJ_NATIVE in value_to_string
- `src/compiler/opcode.h` - OP_GET_GLOBAL opcode
- `src/compiler/compiler.c` - is_native_builtin() check, OP_GET_GLOBAL emission for native names
- `src/checker/checker.c` - register_builtin_input() with (str)->str signature
- `src/debug/debug.c` - OP_GET_GLOBAL disassembly
- `src/CMakeLists.txt` - Added stdlib/stdlib.c to pepper_lib
- `src/main.c` - Added register_builtin_natives() call after vm_init
- `tests/test_vm.c` - 3 new tests: native dispatch, wrong arity, input registration
- `tests/test_integration.c` - 4 new tests: input type checking (str accepted, int rejected, no-args rejected, return type checked)

## Decisions Made
- **OP_GET_GLOBAL for native builtins:** The existing compiler resolves all identifiers as locals or upvalues (no global variable support). Rather than fundamentally restructuring the compiler, added OP_GET_GLOBAL specifically for known native builtin names. The compiler's `is_native_builtin()` check determines when to emit OP_GET_GLOBAL vs local/upvalue resolution. This keeps the architecture clean while enabling native function access.
- **Kept bark() as OP_BARK:** Per the plan, bark() retains its special-cased opcode for backward compatibility and performance. Only new stdlib functions use the ObjNative mechanism.
- **Forward declaration of VM in object.h:** Added `typedef struct VM VM;` in object.h to break the circular dependency (object.h defines NativeFn which needs VM*, but vm.h includes object.h). Changed VM typedef from anonymous struct to named `struct VM`.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] Added OP_GET_GLOBAL opcode for native function access**
- **Found during:** Task 2 (checker and compiler integration)
- **Issue:** The compiler has no global variable mechanism -- all variables are locals or upvalues. The plan assumed native functions in vm->globals would be accessible, but the compiler has no way to emit code to look them up.
- **Fix:** Added OP_GET_GLOBAL opcode to opcode.h, VM dispatch in vm.c (name-based lookup in globals table), compiler emission via is_native_builtin() check in emit_identifier, and debug.c disassembly support.
- **Files modified:** src/compiler/opcode.h, src/compiler/compiler.c, src/vm/vm.c, src/debug/debug.c
- **Verification:** All tests pass, native functions correctly dispatched via globals lookup
- **Committed in:** 8312dce (Task 2 commit)

**2. [Rule 2 - Missing Critical] Added OBJ_NATIVE to value_to_string**
- **Found during:** Task 1 (ObjNative type addition)
- **Issue:** The value_to_string function in value.c had no branch for the new OBJ_NATIVE type
- **Fix:** Added `else if (OBJ_TYPE(value) == OBJ_NATIVE)` branch returning "<native fn>"
- **Files modified:** src/vm/value.c
- **Verification:** Build succeeds, no compiler warnings about unhandled enum cases
- **Committed in:** ccc2975 (Task 1 commit)

---

**Total deviations:** 2 auto-fixed (1 blocking, 1 missing critical)
**Impact on plan:** OP_GET_GLOBAL was necessary infrastructure the plan didn't account for (compiler's local-only design). Clean solution that benefits future stdlib expansion.

## Issues Encountered
- Pre-existing stashed changes from a diagnostic module refactoring were interleaved during git operations. Required careful restoration of only plan-related changes while preserving pre-existing modified files. No impact on final code correctness.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- ObjNative infrastructure is ready for Plans 02-05 (str methods, type conversion, file I/O, math functions)
- define_native() API makes adding new natives trivial: one C function + one register call
- OP_GET_GLOBAL mechanism extends to any new native function names added to is_native_builtin()
- Checker pattern (register_builtin_*) can be replicated for each new stdlib function

---
*Phase: 07-modules-standard-library-polish*
*Completed: 2026-02-25*
