---
phase: 07-modules-standard-library-polish
plan: 04
subsystem: stdlib, vm, checker
tags: [stdlib, native-functions, math, string, io, NativeModule, NativeEntry, module-registry]

# Dependency graph
requires:
  - phase: 07-01
    provides: "ObjNative type, NativeFn convention, define_native(), OP_GET_GLOBAL"
  - phase: 07-03
    provides: "OP_IMPORT handler, retrieve/from syntax, module system infrastructure"
provides:
  - "NativeModule/NativeEntry registry for stdlib modules with function and constant support"
  - "Math module: abs, min, max, pow, sqrt, floor, ceil, sin, cos, tan, clamp, random + PI, E constants"
  - "Str module: trim, upper, lower, contains, starts_with, ends_with, replace, repeat, to_int, to_float, is_numeric, pad_left, pad_right"
  - "IO module: read_file, write_file, open, read, write, close, read_line"
  - "Checker compile-time validation of stdlib import names"
  - "OP_IMPORT stdlib path using module registry instead of VM globals"
affects: [07-05]

# Tech tracking
tech-stack:
  added: [libm]
  patterns: [NativeModule registry, NativeEntry with is_constant flag, native_error stderr pattern]

key-files:
  created:
    - src/stdlib/math_mod.c
    - src/stdlib/str_mod.c
    - src/stdlib/io_mod.c
  modified:
    - src/stdlib/stdlib.h
    - src/stdlib/stdlib.c
    - src/vm/vm.c
    - src/checker/checker.c
    - src/main.c
    - src/CMakeLists.txt
    - tests/test_integration.c

key-decisions:
  - "NativeEntry has is_constant flag and constant_value field; constants pushed directly as values, not wrapped in ObjNative"
  - "Module registry is a static array in stdlib.c with stdlib_register_module() for individual module files to register"
  - "Native error reporting via fprintf(stderr) with native_error helper; checker prevents most type errors at compile time"
  - "Checker validates stdlib import names at compile time using hardcoded known-name arrays per module"
  - "IO module uses static file handle table (max 64 handles) for open/read/write/close operations"

patterns-established:
  - "stdlib module pattern: create *_mod.c with NativeEntry array, call stdlib_register_module() in register_*_module()"
  - "Constant entry pattern: NativeEntry with is_constant=true, function=NULL, constant_value set"
  - "Compile-time stdlib validation: checker has known-name arrays matching module registry entries"

requirements-completed: [IO-05]

# Metrics
duration: 8min
completed: 2026-02-25
---

# Phase 7 Plan 04: Standard Library Modules Summary

**Three stdlib modules (math/str/io) with 34 native functions + 2 constants, NativeModule registry, compile-time name validation, and OP_IMPORT integration**

## Performance

- **Duration:** ~8 min
- **Started:** 2026-02-25T15:50:30Z
- **Completed:** 2026-02-25T15:58:06Z
- **Tasks:** 2
- **Files modified:** 10

## Accomplishments
- Implemented NativeModule/NativeEntry registry with support for both functions and constants
- Math module: 12 functions (abs, min, max, pow, sqrt, floor, ceil, sin, cos, tan, clamp, random) + 2 constants (PI, E)
- Str module: 13 functions (trim, upper, lower, contains, starts_with, ends_with, replace, repeat, to_int, to_float, is_numeric, pad_left, pad_right)
- IO module: 7 functions (read_file, write_file, open, read, write, close, read_line)
- OP_IMPORT handler queries module registry for stdlib imports, creating ObjNative for functions and pushing constants directly
- Checker validates stdlib import names at compile time (unknown names produce errors)
- 7 new integration tests covering math, str, io modules and error paths
- All 17 test suites pass with 0 failures

## Task Commits

Each task was committed atomically:

1. **Task 1: Create stdlib module registry and implement math + str + io modules** - `96dda31` (feat)
2. **Task 2: Wire stdlib into VM OP_IMPORT, update checker, add tests** - `de69976` (feat)

## Files Created/Modified
- `src/stdlib/stdlib.h` - NativeEntry, NativeModule types, registry API, stdlib_register_module()
- `src/stdlib/stdlib.c` - Module registry implementation with stdlib_register_module(), register_all_stdlib()
- `src/stdlib/math_mod.c` - 12 native math functions + 2 constants (PI, E) with int/float promotion
- `src/stdlib/str_mod.c` - 13 native string functions with defensive type validation
- `src/stdlib/io_mod.c` - 7 native IO functions with file handle table (max 64 handles)
- `src/vm/vm.c` - OP_IMPORT handler updated to query NativeModule registry for stdlib imports
- `src/checker/checker.c` - Added compile-time validation of stdlib import names with known-name arrays
- `src/main.c` - Added register_all_stdlib() call after register_builtin_natives()
- `src/CMakeLists.txt` - Added math_mod.c, str_mod.c, io_mod.c sources; linked libm on non-MSVC
- `tests/test_integration.c` - Added register_all_stdlib() to test helpers, 7 new stdlib tests

## Decisions Made
- **Constants as NativeEntry with is_constant flag:** Rather than making PI/E zero-arity functions (which would require `PI()` call syntax), added is_constant and constant_value fields to NativeEntry. The OP_IMPORT handler pushes constant values directly onto the stack, so `PI` works as a plain value.
- **Module registry separate from VM globals:** Stdlib modules are registered in a static array in stdlib.c, not in the VM globals table. The OP_IMPORT handler queries this registry for stdlib module names. This keeps the module system clean and avoids polluting the global namespace.
- **Native error via fprintf(stderr):** Since runtime_error is static in vm.c, native function error reporting uses fprintf(stderr) with a dog-themed message pattern. The checker prevents most type errors at compile time, so runtime errors are last-resort guards.
- **IO module fully implemented in Task 1:** Although the plan placed IO in Task 2, the module was fully implemented alongside math/str to avoid a compile-time stub issue (register_all_stdlib needs all three register functions). The VM wiring and tests were still in Task 2.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] Implemented IO module in Task 1 instead of Task 2**
- **Found during:** Task 1 (register_all_stdlib compilation)
- **Issue:** register_all_stdlib() calls register_io_module() but the plan placed IO module implementation in Task 2. Without at least a stub, Task 1 would not compile.
- **Fix:** Implemented the full IO module in Task 1 alongside math and str, rather than creating a minimal stub. The VM wiring and integration tests remained in Task 2.
- **Files modified:** src/stdlib/io_mod.c, src/CMakeLists.txt
- **Verification:** Build succeeds, all tests pass
- **Committed in:** 96dda31 (Task 1 commit)

---

**Total deviations:** 1 auto-fixed (1 blocking)
**Impact on plan:** Minor task boundary shift. All functionality delivered as specified.

## Issues Encountered
None - plan executed cleanly.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- All three stdlib modules operational via `retrieve ... from "math"/"str"/"io"`
- Module registry pattern established for any future stdlib modules
- Ready for Plan 05 (polish and final improvements)

## Self-Check: PASSED

- All 3 created files exist on disk (math_mod.c, str_mod.c, io_mod.c)
- Task 1 commit 96dda31 found in git log
- Task 2 commit de69976 found in git log
- NativeModule present in stdlib.h
- native_abs present in math_mod.c
- native_trim present in str_mod.c
- native_read_file present in io_mod.c
- get_stdlib_module present in vm.c
- is_known_stdlib_member present in checker.c
- register_all_stdlib present in main.c
- All 17 test suites pass (0 failures)

---
*Phase: 07-modules-standard-library-polish*
*Completed: 2026-02-25*
