---
phase: 04-bytecode-compiler-vm
plan: 01
subsystem: compiler
tags: [bytecode, opcode, chunk, value, tagged-union, objstring, ref-counting, interning, disassembler]

# Dependency graph
requires:
  - phase: 01-foundation
    provides: DynArray, Table (hash table with find_string), StringBuffer, memory macros, fnv1a_hash
provides:
  - OpCode enum with all bytecode instructions
  - Chunk bytecode container (code + constants + source locations)
  - Value tagged union (bool, int, float, obj) with type-safe macros
  - ObjString heap object with reference counting and string interning
  - Bytecode disassembler for all instruction formats
affects: [04-02-compiler, 04-03-vm, 04-04-cli]

# Tech tracking
tech-stack:
  added: []
  patterns: [tagged-union-value, heap-object-casting, reference-counting, string-interning, variable-length-bytecode]

key-files:
  created:
    - src/compiler/opcode.h
    - src/compiler/chunk.h
    - src/compiler/chunk.c
    - src/vm/value.h
    - src/vm/value.c
    - src/vm/object.h
    - src/vm/object.c
    - src/debug/debug.h
    - src/debug/debug.c
    - tests/test_value.c
  modified:
    - src/CMakeLists.txt
    - tests/CMakeLists.txt

key-decisions:
  - "Tagged union over NaN-boxing for value representation (debuggability)"
  - "Variable-length opcodes (1-3 bytes) matching clox/CPython convention"
  - "Global intern table for string deduplication with ref counting"
  - "value.h includes strings.h directly (forward-declaring typedef struct fails on GCC)"

patterns-established:
  - "Obj base struct as first field for C struct casting (ObjString -> Obj)"
  - "Global intern_table_init/free lifecycle for string interning"
  - "value_print to FILE*, value_to_string to StringBuffer"
  - "disassemble_instruction returns next offset for variable-length decode"

requirements-completed: [PRIM-02, COMP-04]

# Metrics
duration: 7min
completed: 2026-02-25
---

# Phase 4 Plan 01: Bytecode Infrastructure Summary

**Bytecode data structures: variable-length opcodes, chunk container with per-byte source locations, tagged-union values (int/float/bool/obj), heap-allocated strings with ref counting and interning, and bytecode disassembler**

## Performance

- **Duration:** 7 min
- **Started:** 2026-02-25T05:25:13Z
- **Completed:** 2026-02-25T05:32:26Z
- **Tasks:** 2
- **Files modified:** 12

## Accomplishments
- Complete OpCode enum with 28 instructions covering constants, arithmetic, comparison, logical, variables, control flow, stack, functions, and built-in operations
- Chunk bytecode container storing variable-length instruction bytes with per-byte line/column source locations and a constant pool (DynArray of Value)
- Tagged-union Value with VAL_BOOL, VAL_INT, VAL_FLOAT, VAL_OBJ types plus constructor, type-check, and accessor macros
- ObjString heap object with reference counting (obj_retain/obj_release), string interning via global Table, and the C struct casting pattern for object polymorphism
- Bytecode disassembler handling simple (1-byte), constant (2-byte), byte (2-byte), long constant (3-byte), and jump (3-byte) instruction formats
- 40 TDD tests covering all infrastructure components

## Task Commits

Each task was committed atomically:

1. **Task 1: Opcode enum, Chunk container, Value tagged union** - `3c98e94` (feat)
2. **Task 2: ObjString with ref counting, string interning, disassembler** - `ca4149e` (feat)

## Files Created/Modified
- `src/compiler/opcode.h` - OpCode enum with all 28 bytecode instructions
- `src/compiler/chunk.h` - Chunk struct definition and API declarations
- `src/compiler/chunk.c` - Chunk implementation (init, write, add_constant, free)
- `src/vm/value.h` - Value tagged union, constructor/check/accessor macros, value operations
- `src/vm/value.c` - value_print, values_equal, value_to_string with ObjString support
- `src/vm/object.h` - Obj base struct, ObjString, type check macros, interning API
- `src/vm/object.c` - ObjString allocation, interning, reference counting, obj_free
- `src/debug/debug.h` - Disassembler API declarations
- `src/debug/debug.c` - disassemble_chunk and disassemble_instruction for all opcode types
- `tests/test_value.c` - 40 tests covering chunk, value, object, and disassembler
- `src/CMakeLists.txt` - Added compiler/chunk.c, vm/value.c, vm/object.c, debug/debug.c
- `tests/CMakeLists.txt` - Added test_value test target

## Decisions Made
- Tagged union over NaN-boxing for value representation (per user discretion decision -- debuggability over compactness)
- Variable-length opcodes (1-byte for simple, 2-byte for constant/byte, 3-byte for long constant/jump) matching clox/CPython/JVM conventions
- Global intern table with init/free lifecycle rather than parameter-passing (simpler API, matches pattern from research)
- value.h includes strings.h directly rather than forward-declaring StringBuffer (GCC rejects forward-declared typedef struct as incompatible pointer type)
- value_print tests use value_to_string instead of tmpfile() (tmpfile() returns NULL on Windows due to permissions)

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Fixed StringBuffer forward declaration incompatibility**
- **Found during:** Task 1 (Value tagged union)
- **Issue:** `struct StringBuffer;` forward declaration in value.h created a different type than the `typedef struct { ... } StringBuffer;` in strings.h, causing GCC to reject pointer parameters as incompatible types under -Werror
- **Fix:** Changed value.h to `#include "common/strings.h"` directly instead of forward declaration
- **Files modified:** src/vm/value.h
- **Verification:** Build succeeds with zero warnings under -Wall -Wextra -Werror -Wpedantic
- **Committed in:** 3c98e94 (Task 1 commit)

**2. [Rule 1 - Bug] Fixed tmpfile() failure on Windows**
- **Found during:** Task 1 (value_print tests)
- **Issue:** `tmpfile()` returns NULL on Windows due to lacking write permission to C:\ root directory, causing 4 test failures
- **Fix:** Rewrote value_print tests to use value_to_string + StringBuffer capture instead of file-based capture
- **Files modified:** tests/test_value.c
- **Verification:** All 25 Task 1 tests pass on Windows
- **Committed in:** 3c98e94 (Task 1 commit)

**3. [Rule 3 - Blocking] Created build directory and configured CMake**
- **Found during:** Task 1 (build verification)
- **Issue:** No build/ directory existed; ASan/UBSan libraries missing for mingw64 GCC (cannot find -lasan, -lubsan)
- **Fix:** Configured with Release mode to bypass sanitizer linking issue (pre-existing environment issue, not caused by this plan)
- **Files modified:** None (build configuration only)
- **Verification:** Full test suite (13 suites) passes in Release mode
- **Committed in:** N/A (build directory is gitignored)

---

**Total deviations:** 3 auto-fixed (2 bugs, 1 blocking)
**Impact on plan:** All auto-fixes necessary for correctness on the Windows/mingw64 platform. No scope creep.

## Issues Encountered
- ASan/UBSan not available on mingw64 GCC 15.1.0 -- used Release build mode. This is a pre-existing environment limitation, not caused by plan changes.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- All bytecode infrastructure ready for compiler (Plan 02) and VM (Plan 03)
- Chunk, Value, ObjString, and disassembler APIs are complete and tested
- Compiler can emit opcodes into Chunks, store constants, and track source locations
- VM can use tagged-union Values for its stack and ObjString for heap strings

## Self-Check: PASSED

- All 10 created files verified present
- Commit 3c98e94 (Task 1) verified
- Commit ca4149e (Task 2) verified
- All 13 test suites pass (40 tests in test_value)

---
*Phase: 04-bytecode-compiler-vm*
*Completed: 2026-02-25*
