---
phase: 05-control-flow-functions
plan: 01
subsystem: compiler
tags: [bytecode, control-flow, conditionals, loops, break-continue, return, ObjFunction]

# Dependency graph
requires:
  - phase: 04-bytecode-compiler-vm
    provides: "Compiler, VM, opcodes (OP_JUMP, OP_JUMP_IF_FALSE, OP_LOOP, OP_RETURN), CallFrame, value stack"
provides:
  - "ObjFunction type with per-function chunks"
  - "CompileResult returning ObjFunction* instead of Chunk"
  - "Compiler restructured with enclosing pointer, loop context, break/continue jump arrays"
  - "Bytecode emission for sniff/esniff/else, loop range, loop while, sit, stay, fetch"
  - "Checker loop_depth tracking for sit/stay validation"
  - "FRAMES_MAX=1024, STACK_MAX=16384"
affects: [05-02-function-calls, 06-collections-closures]

# Tech tracking
tech-stack:
  added: []
  patterns:
    - "Per-function chunks via ObjFunction (clox pattern)"
    - "Forward-jump patching for break and range-loop continue"
    - "Saved/restored loop context for nested loop compilation"

key-files:
  created: []
  modified:
    - "src/vm/object.h"
    - "src/vm/object.c"
    - "src/vm/value.c"
    - "src/vm/vm.h"
    - "src/compiler/compiler.h"
    - "src/compiler/compiler.c"
    - "src/checker/checker.c"
    - "src/main.c"
    - "tests/test_compiler.c"
    - "tests/test_integration.c"

key-decisions:
  - "ObjFunction allocated through Obj system (heap-tracked, ref-counted) for future first-class function support"
  - "Range loop continue uses forward-jump patching (OP_JUMP to increment section) rather than backward jump to avoid skipping increment"
  - "While loop continue uses backward OP_LOOP to condition (standard pattern)"
  - "emit_fetch uses OP_FALSE as void sentinel before OP_RETURN for void functions"
  - "Hidden loop end variable uses $end synthetic name to avoid user-name collisions"
  - "Function definitions (NODE_FN_DEF) are skipped at top level; Plan 02 will compile function bodies"

patterns-established:
  - "current_chunk(c) helper for all chunk access through ObjFunction"
  - "Save/restore loop context pattern for nested loops (start, continue, scope, break_count)"
  - "Break/continue use separate forward-jump arrays patched at loop end"

requirements-completed: [FLOW-01, FLOW-02, FLOW-03, FLOW-04, FLOW-05]

# Metrics
duration: 11min
completed: 2026-02-25
---

# Phase 5 Plan 01: Control Flow Bytecode Summary

**ObjFunction-based compiler restructure with bytecode emission for sniff/esniff/else conditionals, exclusive range loops, while loops, sit/stay loop control, and fetch return**

## Performance

- **Duration:** 11 min
- **Started:** 2026-02-25T07:24:06Z
- **Completed:** 2026-02-25T07:35:48Z
- **Tasks:** 2
- **Files modified:** 10

## Accomplishments
- Restructured compiler to use per-function ObjFunction chunks (foundation for Plan 02 function calls)
- Implemented complete control flow bytecode emission: conditionals, range loops, while loops, break, continue, return
- Added checker loop_depth tracking to catch sit/stay outside loops at compile time
- All control flow constructs execute correctly end-to-end through the full pipeline (parse -> check -> compile -> VM)
- 37 new tests added (7 infrastructure + 12 compiler + 18 integration)

## Task Commits

Each task was committed atomically:

1. **Task 1: ObjFunction, Compiler restructure, checker loop_depth, VM constant updates** - `e2ea9f3` (feat)
2. **Task 2: Control flow bytecode emission** - `b8e0e0b` (feat)

## Files Created/Modified
- `src/vm/object.h` - Added OBJ_FUNCTION type, ObjFunction struct, IS_FUNCTION/AS_FUNCTION macros, new_function() declaration
- `src/vm/object.c` - Implemented new_function() constructor, added OBJ_FUNCTION case to obj_free()
- `src/vm/value.c` - Added OBJ_FUNCTION printing in value_print() and value_to_string()
- `src/vm/vm.h` - Updated FRAMES_MAX to 1024, STACK_MAX to 16384
- `src/compiler/compiler.h` - Restructured Compiler as self-referencing struct with enclosing, function, loop context fields; CompileResult returns ObjFunction*
- `src/compiler/compiler.c` - Added current_chunk() helper, emit_if, emit_loop_range, emit_loop_while, emit_break, emit_continue, emit_fetch; updated compile() to create ObjFunction
- `src/checker/checker.c` - Added loop_depth field to Checker, increment/decrement in check_loop_range/check_loop_while, validation in NODE_BREAK/NODE_CONTINUE
- `src/main.c` - Updated to use comp.function->chunk instead of comp.chunk
- `tests/test_compiler.c` - Updated all 31 existing tests for new API + added 19 new tests (ObjFunction, checker, control flow)
- `tests/test_integration.c` - Updated for new API + added 18 new end-to-end control flow tests

## Decisions Made
- Used forward-jump patching for range loop continue (OP_JUMP patched after body compilation) rather than the simpler backward jump approach, since the increment must execute after continue
- Hidden loop end variable uses "$end" as a synthetic name ($ prefix prevents collision with user identifiers)
- Function definitions are silently skipped (no error) during compilation since Plan 02 will handle function body compilation
- emit_return_op renamed from emit_return to avoid confusion with emit_fetch (which handles NODE_RETURN/fetch statements)

## Deviations from Plan

None - plan executed exactly as written.

## Issues Encountered
- Range loop continue required careful design: continue must jump FORWARD to the increment section (not backward to the condition), requiring a separate continue_jumps array with forward-patching similar to break_jumps. This was anticipated by the plan's note about needing a separate innermost_loop_continue offset.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- ObjFunction infrastructure is complete and ready for Plan 02 (function calls)
- Compiler has enclosing pointer ready for nested function compilation
- All existing bytecode patterns preserved with zero regressions
- VM already has OP_CALL placeholder ready for function dispatch implementation

## Self-Check: PASSED

- All 11 key files: FOUND
- Commit e2ea9f3 (Task 1): FOUND
- Commit b8e0e0b (Task 2): FOUND
- OBJ_FUNCTION in object.h: FOUND
- emit_if in compiler.c: FOUND
- emit_loop_range in compiler.c: FOUND
- loop_depth in checker.c: FOUND
- FRAMES_MAX=1024: FOUND
- STACK_MAX=16384: FOUND
- All 16 test suites: PASSED

---
*Phase: 05-control-flow-functions*
*Completed: 2026-02-25*
