---
phase: 06-collections-closures-breed
plan: 01
subsystem: compiler, vm, checker
tags: [fstring, string-methods, utf8, opcodes, method-dispatch]

# Dependency graph
requires:
  - phase: 05-control-flow-functions
    provides: ObjFunction, OP_CALL, function compilation, VM call frames
provides:
  - OP_TO_STRING opcode for value-to-string conversion
  - OP_INVOKE method dispatch infrastructure (reusable for arrays and breeds)
  - OP_INDEX_GET indexing infrastructure (reusable for arrays)
  - UTF-8 codepoint helpers (decode, count, offset_of, codepoint_at)
  - F-string interpolation compilation (emit_fstring)
  - String method dispatch in VM (length, contains, slice)
  - Checker method call and index expression validation
affects: [06-02-arrays, 06-04-breeds]

# Tech tracking
tech-stack:
  added: []
  patterns: [OP_INVOKE combined property+call dispatch, f-string to OP_TO_STRING+OP_ADD chain, UTF-8 codepoint indexing]

key-files:
  created: []
  modified:
    - src/compiler/opcode.h
    - src/compiler/compiler.c
    - src/checker/checker.c
    - src/vm/vm.c
    - src/vm/object.h
    - src/vm/object.c
    - src/debug/debug.c
    - src/parser/parser.c
    - tests/test_compiler.c
    - tests/test_integration.c

key-decisions:
  - "F-string literal parts handled specially in compiler (no quote stripping) since parser stores raw text segments"
  - "OP_INVOKE uses 3-byte encoding: opcode + name_constant + arg_count (clox pattern)"
  - "String method dispatch uses name comparison in VM (not vtable) for simplicity in v1"
  - "split() deferred to Plan 02 (needs ObjArray); runtime error if called now"
  - "UTF-8 codepoint indexing is O(n) per access -- acceptable for v1 per user decision"

patterns-established:
  - "OP_INVOKE dispatch: emit receiver, emit args, emit OP_INVOKE(name, argc) -- arrays and breeds will extend the VM dispatch table"
  - "emit_fstring: iterate parts, OP_TO_STRING for non-strings, OP_ADD to concatenate"
  - "check_method_call: dispatcher in checker for built-in type methods by receiver type"
  - "Arena-allocated f-string expression sources to prevent dangling pointers"

requirements-completed: [IO-03, DATA-02]

# Metrics
duration: 5min
completed: 2026-02-25
---

# Phase 6 Plan 01: F-String Interpolation & String Operations Summary

**F-string interpolation with OP_TO_STRING chains, string methods (length/contains/slice) via OP_INVOKE dispatch, UTF-8 codepoint indexing via OP_INDEX_GET**

## Performance

- **Duration:** 5 min
- **Started:** 2026-02-25T08:39:50Z
- **Completed:** 2026-02-25T08:45:17Z
- **Tasks:** 2
- **Files modified:** 10

## Accomplishments
- F-string interpolation compiles and runs end-to-end: `bark(f"Hello {name}!")` outputs interpolated strings with any expression type
- String methods work via OP_INVOKE: `s.length()`, `s.contains("x")`, `s.slice(0, 5)` with full type checking
- UTF-8-aware string indexing: `s[0]` returns first codepoint as string, with bounds checking
- OP_INVOKE infrastructure established for reuse by arrays (Plan 02) and breeds (Plan 04)
- All 16 test suites pass with 68 compiler tests and 60+ integration tests

## Task Commits

Each task was committed atomically:

1. **Task 1: OP_TO_STRING, OP_INVOKE, OP_INDEX_GET + f-string compilation + checker validation** - `bc2beee` (feat)
2. **Task 2: F-string and string operations integration tests** - `d7cc4a9` (test)

## Files Created/Modified
- `src/compiler/opcode.h` - Added OP_TO_STRING, OP_INVOKE, OP_INDEX_GET opcodes
- `src/compiler/compiler.c` - emit_fstring, emit_invoke, emit_index; wired into emit_node and emit_call
- `src/checker/checker.c` - check_method_call for string methods, check_index_expr for string indexing
- `src/vm/vm.c` - OP_TO_STRING handler, OP_INVOKE with string method dispatch, OP_INDEX_GET with UTF-8 indexing
- `src/vm/object.h` - UTF-8 helper declarations (utf8_decode, utf8_codepoint_count, utf8_offset_of, utf8_codepoint_at)
- `src/vm/object.c` - UTF-8 helper implementations
- `src/debug/debug.c` - Disassembly for OP_TO_STRING, OP_INVOKE, OP_INDEX_GET
- `src/parser/parser.c` - Fixed f-string expression source lifetime (arena-allocate instead of malloc+free)
- `tests/test_compiler.c` - 12 new tests for f-string compilation, method calls, indexing, checker validation
- `tests/test_integration.c` - 16 new end-to-end tests for f-strings and string operations

## Decisions Made
- F-string literal parts bypass emit_literal to avoid quote stripping (raw text from parser)
- OP_INVOKE uses 3-byte encoding matching clox pattern (name constant + arg count)
- String method dispatch in VM uses name comparison (simple for v1, vtable can come later)
- split() produces runtime error until ObjArray exists in Plan 02
- UTF-8 indexing is O(n) per access, matching Python semantics per user decision

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Fixed f-string parser use-after-free**
- **Found during:** Task 2 (test_compile_fstring_simple)
- **Issue:** F-string expression source strings were malloc'd and freed after parsing, leaving dangling pointers in AST token start/length fields. Compiler saw empty/garbage variable names.
- **Fix:** Changed from malloc+free to arena_alloc so expression source memory lives as long as the AST.
- **Files modified:** src/parser/parser.c
- **Verification:** test_compile_fstring_simple passes; all f-string integration tests pass
- **Committed in:** d7cc4a9 (Task 2 commit)

---

**Total deviations:** 1 auto-fixed (1 bug)
**Impact on plan:** Essential fix for f-string correctness. No scope creep.

## Issues Encountered
None beyond the auto-fixed f-string parser bug.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- OP_INVOKE dispatch is ready for arrays (Plan 02) to add invoke_array_method
- OP_INDEX_GET is ready for arrays to add array indexing alongside strings
- String split() method is deferred to Plan 02 when ObjArray becomes available
- All existing tests pass -- zero regressions

## Self-Check: PASSED

- All 10 modified/created source files verified present
- Commit bc2beee (Task 1) verified in git log
- Commit d7cc4a9 (Task 2) verified in git log
- All 16 test suites pass (100%)

---
*Phase: 06-collections-closures-breed*
*Completed: 2026-02-25*
