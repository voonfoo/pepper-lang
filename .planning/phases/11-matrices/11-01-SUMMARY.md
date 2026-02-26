---
phase: 11-matrices
plan: 01
subsystem: compiler
tags: [matrix, ObjMatrix, TYPE_MATRIX, opcode, method-dispatch, value-print]

# Dependency graph
requires:
  - phase: 10-tuples
    provides: ObjTuple pattern for heap-allocated container types
provides:
  - ObjMatrix struct with flat double* row-major storage
  - TOKEN_MATRIX_TYPE keyword and TYPE_MATRIX type
  - OP_MATRIX_NEW opcode for Matrix() constructor
  - Matrix get/set/rows/cols method dispatch in VM
  - bark grid output and f-string [[row]] format for matrices
affects: [11-02-PLAN, 11-03-PLAN]

# Tech tracking
tech-stack:
  added: []
  patterns: [flat-double-storage, keyword-as-member-name]

key-files:
  created: []
  modified:
    - src/lexer/token.h
    - src/lexer/token.c
    - src/lexer/lexer.c
    - src/vm/object.h
    - src/vm/object.c
    - src/vm/value.c
    - src/vm/vm.c
    - src/compiler/opcode.h
    - src/compiler/compiler.c
    - src/debug/debug.c
    - src/checker/checker.h
    - src/checker/checker.c
    - src/parser/parser.c

key-decisions:
  - "Parser accepts keywords as member names after dot (m.set works despite 'set' being TOKEN_SET_TYPE)"
  - "Matrix data stored as flat double* (not Value*) -- no ref-counted elements, no obj_release needed"
  - "Bark output uses two-pass formatting for column alignment with smart float display"

patterns-established:
  - "Keyword member names: parser member() accepts token_is_keyword() tokens after dot"
  - "Numeric container: ObjMatrix uses flat native array instead of Value* -- no element retention/release"

requirements-completed: [MATR-01, MATR-02, MATR-05, MATR-06]

# Metrics
duration: 10min
completed: 2026-02-26
---

# Phase 11 Plan 01: Matrix Foundations Summary

**ObjMatrix with flat double* storage, Matrix(rows, cols, fill) constructor, get/set/rows/cols methods, and multi-line grid bark output**

## Performance

- **Duration:** 10 min
- **Started:** 2026-02-26T04:47:54Z
- **Completed:** 2026-02-26T04:57:42Z
- **Tasks:** 2
- **Files modified:** 13

## Accomplishments
- ObjMatrix runtime object with flat row-major double* storage, proper obj_free (no obj_release needed)
- Full type system integration: TOKEN_MATRIX_TYPE keyword, TYPE_MATRIX checker type, OP_MATRIX_NEW opcode
- Matrix(rows, cols) and Matrix(rows, cols, fill) constructor with auto-coercion of int fill to double
- get/set/rows/cols methods wired through checker, compiler, and VM with bounds checking
- Multi-line grid bark output with dimension header and aligned pipe-delimited columns
- Compact [[row], [row]] f-string interpolation format

## Task Commits

Each task was committed atomically:

1. **Task 1: Add ObjMatrix runtime, keyword, type, opcode, bark/f-string** - `a21811c` (feat)
2. **Task 2: Wire Matrix() constructor, methods, fix parser** - `d759346` (feat)

## Files Created/Modified
- `src/lexer/token.h` - Added TOKEN_MATRIX_TYPE to TokenType enum
- `src/lexer/token.c` - Added "matrix" to token_names array, updated keyword range
- `src/lexer/lexer.c` - Restructured case 'm' trie for mut/matrix disambiguation
- `src/vm/object.h` - Added OBJ_MATRIX, ObjMatrix struct, IS_MATRIX/AS_MATRIX macros, new_matrix declaration
- `src/vm/object.c` - Implemented new_matrix(), added OBJ_MATRIX to obj_free
- `src/vm/value.c` - Added OBJ_MATRIX to print_object (grid format) and value_to_string ([[row]] format)
- `src/vm/vm.c` - Added OP_MATRIX_NEW handler, invoke_matrix_method, OBJ_MATRIX in OP_INVOKE dispatch
- `src/compiler/opcode.h` - Added OP_MATRIX_NEW opcode
- `src/compiler/compiler.c` - Added Matrix() constructor special case in emit_call
- `src/debug/debug.c` - Added OP_MATRIX_NEW disassembly
- `src/checker/checker.h` - Added TYPE_MATRIX to PepperTypeKind, TYPE_MATRIX_VAL constant
- `src/checker/checker.c` - Extended type_name, type_name_to_buffer, resolve_type, check_call, check_method_call for TYPE_MATRIX
- `src/parser/parser.c` - Added TOKEN_MATRIX_TYPE to type annotation parsing, keywords as member names

## Decisions Made
- Parser now accepts any keyword token as a member name after dot (not just TOKEN_IDENTIFIER). This fixes `m.set()` where "set" is TOKEN_SET_TYPE. Applies to all keyword-named methods going forward.
- Matrix data uses flat `double*` instead of `Value*`. No ref-counting overhead for matrix elements. Only obj_free needed (FREE data, FREE struct), no obj_release handling.
- Bark output uses two-pass column width computation for proper alignment. Smart float display: whole numbers show as integers (5.0 -> "5"), fractional values show 2 decimal places (9.5 -> "9.50").

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] Parser rejects keywords as member names after dot**
- **Found during:** Task 2 (wiring Matrix methods)
- **Issue:** `m.set(0, 0, 1.0)` failed with "expected field name after '.'" because 'set' is TOKEN_SET_TYPE, not TOKEN_IDENTIFIER. The parser's member() function only accepted TOKEN_IDENTIFIER.
- **Fix:** Changed parser member() to accept `token_is_keyword(p->current.type)` in addition to TOKEN_IDENTIFIER.
- **Files modified:** src/parser/parser.c
- **Verification:** `m.set()` calls parse and execute correctly. All 17 existing tests pass.
- **Committed in:** d759346 (Task 2 commit)

**2. [Rule 3 - Blocking] Parser type annotation doesn't recognize TOKEN_MATRIX_TYPE**
- **Found during:** Task 2 (wiring Matrix constructor)
- **Issue:** `let m: matrix = ...` failed with "unknown type 'matrix'" because parse_type_annotation() only checked for TOKEN_INT_TYPE, TOKEN_FLOAT_TYPE, TOKEN_STR_TYPE, TOKEN_BOOL_TYPE, and TOKEN_IDENTIFIER.
- **Fix:** Added TOKEN_MATRIX_TYPE to the type keyword check in parse_type_annotation().
- **Files modified:** src/parser/parser.c
- **Verification:** `let m: matrix = Matrix(3, 3)` compiles and runs correctly. All 17 existing tests pass.
- **Committed in:** d759346 (Task 2 commit)

---

**Total deviations:** 2 auto-fixed (both Rule 3 blocking)
**Impact on plan:** Both auto-fixes necessary for basic functionality. No scope creep.

## Issues Encountered
- CMake did not detect file changes on WSL2 filesystem, requiring `--clean-first` rebuild to pick up parser modifications.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- ObjMatrix runtime foundation complete with constructor, methods, and output
- Ready for Plan 11-02: arithmetic operators (+, -, *), scalar broadcasting, equality, transpose, dot, trace, determinant
- Ready for Plan 11-03: matrix literal syntax [[1,2],[3,4]], convenience constructors Matrix.identity/zeros

## Self-Check: PASSED

All 13 modified files exist. Both task commits (a21811c, d759346) verified in git log.

---
*Phase: 11-matrices*
*Completed: 2026-02-26*
