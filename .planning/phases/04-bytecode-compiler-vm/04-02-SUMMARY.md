---
phase: 04-bytecode-compiler-vm
plan: 02
subsystem: compiler
tags: [bytecode, compiler, ast-walker, short-circuit, locals, bark, opcode-emission]

# Dependency graph
requires:
  - phase: 04-bytecode-compiler-vm
    provides: OpCode enum, Chunk container, Value tagged union, ObjString with interning
  - phase: 01-foundation
    provides: DynArray, Table, StringBuffer, Arena, memory macros
  - phase: 02-parser-ast
    provides: ASTNode types, Parser with parse() API
  - phase: 03-type-checker
    provides: CheckResult, check() API for typed AST validation
provides:
  - Compiler struct with local variable tracking and scope management
  - compile() API that transforms typed AST into Chunk bytecode
  - Bytecode emission for all Phase 4 expression and statement types
  - Short-circuit evaluation for and/or using jump instructions
  - bark() compilation via dedicated OP_BARK opcode
affects: [04-03-vm, 04-04-cli]

# Tech tracking
tech-stack:
  added: []
  patterns: [ast-walker-compiler, local-variable-flat-array, short-circuit-via-jumps, bark-dedicated-opcode]

key-files:
  created:
    - src/compiler/compiler.h
    - src/compiler/compiler.c
    - tests/test_compiler.c
  modified:
    - src/CMakeLists.txt
    - tests/CMakeLists.txt

key-decisions:
  - "NODE_ASSIGN emits OP_POP after OP_SET_LOCAL because assignment is always a statement (parser returns it unwrapped from NODE_EXPRESSION_STMT)"
  - "bark() detected by name matching in emit_call, compiles to single OP_BARK opcode (no general call mechanism needed in Phase 4)"
  - "Expression statements emit OP_POP except after bark() which already consumes its argument"
  - "Local variables tracked in flat array with slot indices mirroring runtime stack layout"

patterns-established:
  - "compile_source() test helper: parse -> check -> compile pipeline for full integration testing"
  - "emit_node() dispatch pattern: switch on node->type to dedicated emit_* functions"
  - "Jump patching: emit_jump returns placeholder offset, patch_jump writes actual distance"

requirements-completed: [COMP-04, PRIM-01, PRIM-03, PRIM-04, PRIM-05, PRIM-06]

# Metrics
duration: 6min
completed: 2026-02-25
---

# Phase 4 Plan 02: Bytecode Compiler Summary

**AST-walking bytecode compiler with expression/operator emission, short-circuit and/or via jump patching, local variable tracking in flat array, bark() as OP_BARK, and expression statement OP_POP**

## Performance

- **Duration:** 6 min
- **Started:** 2026-02-25T05:36:24Z
- **Completed:** 2026-02-25T05:42:40Z
- **Tasks:** 2
- **Files modified:** 5

## Accomplishments
- Complete AST-walking compiler emitting correct bytecode for all Phase 4 node types: literals (int, float, bool, string), unary (-/not), binary (+,-,*,/,%,==,!=,<,<=,>,>=), short-circuit (and/or), grouping
- Local variable system: let/mut declarations store values on stack at compile-time slot indices, OP_GET_LOCAL/OP_SET_LOCAL for access/assignment, scope management with OP_POP cleanup
- bark() compiles to dedicated OP_BARK opcode; expression statements emit OP_POP to prevent stack growth
- 31 TDD tests covering all expression types, operators, variables, bark, comments, and source location propagation

## Task Commits

Each task was committed atomically:

1. **Task 1: Compiler infrastructure, literal/expression compilation, and operator bytecode emission** - `8e32ee2` (feat)
2. **Task 2: Variable declaration/access compilation, bark() opcode, and expression statement pop** - `6cfa9fe` (feat)

## Files Created/Modified
- `src/compiler/compiler.h` - Compiler struct, Local struct, CompileResult, compile() API
- `src/compiler/compiler.c` - AST-walking compiler with emit_node dispatch, all expression/statement handlers, jump patching
- `tests/test_compiler.c` - 31 tests covering literals, operators, short-circuit, variables, bark, comments
- `src/CMakeLists.txt` - Added compiler/compiler.c to pepper_lib
- `tests/CMakeLists.txt` - Added test_compiler test target

## Decisions Made
- NODE_ASSIGN emits OP_POP after OP_SET_LOCAL because Pepper's parser returns assignment as a bare NODE_ASSIGN (not wrapped in NODE_EXPRESSION_STMT), so the compiler must handle the pop directly
- bark() is detected by name matching on the callee identifier; compiles argument + OP_BARK with no extra OP_POP (OP_BARK consumes the value)
- Expression statements always OP_POP unless the expression is a bark() call
- Local variables use a flat array with UINT8_MAX+1 capacity, matching the single-byte slot index encoding of OP_GET_LOCAL/OP_SET_LOCAL

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Fixed assignment statement not popping result**
- **Found during:** Task 2 (variable compilation)
- **Issue:** NODE_ASSIGN is returned directly by the parser (not wrapped in NODE_EXPRESSION_STMT), so emit_expr_stmt's OP_POP was never reached for assignments, causing stack growth
- **Fix:** Added OP_POP emission directly in emit_assign after OP_SET_LOCAL
- **Files modified:** src/compiler/compiler.c
- **Verification:** test_compile_mut_assignment passes, verifying OP_SET_LOCAL followed by OP_POP
- **Committed in:** 6cfa9fe (Task 2 commit)

**2. [Rule 3 - Blocking] Removed premature vm/vm.c and test_vm CMakeLists.txt entries**
- **Found during:** Task 1 (build verification)
- **Issue:** External linter added vm/vm.c (nonexistent file) and test_vm references to CMakeLists.txt, breaking the build
- **Fix:** Removed the premature entries; these belong to Plan 04-03
- **Files modified:** src/CMakeLists.txt, tests/CMakeLists.txt
- **Verification:** Build succeeds, all 14 test suites pass
- **Committed in:** 6cfa9fe (Task 2 commit)

---

**Total deviations:** 2 auto-fixed (1 bug, 1 blocking)
**Impact on plan:** Both auto-fixes necessary for correctness. No scope creep.

## Issues Encountered
- External linter repeatedly injected vm/vm.c and test_vm references into CMakeLists.txt (files from Plan 04-03 that don't exist yet). Required manual correction after each file edit.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- Compiler complete and ready to feed Chunks to the VM (Plan 03)
- compile() takes typed AST from check() and produces Chunk with bytecode for all Phase 4 constructs
- All opcodes used: OP_CONSTANT, OP_TRUE, OP_FALSE, OP_ADD through OP_GREATER_EQUAL, OP_NEGATE, OP_NOT, OP_GET_LOCAL, OP_SET_LOCAL, OP_JUMP, OP_JUMP_IF_FALSE, OP_POP, OP_BARK, OP_RETURN
- Source line/column propagated to every bytecode byte for runtime error reporting

## Self-Check: PASSED

- All 3 created files verified present (compiler.h, compiler.c, test_compiler.c)
- Commit 8e32ee2 (Task 1) verified
- Commit 6cfa9fe (Task 2) verified
- All 14 test suites pass (31 tests in test_compiler)

---
*Phase: 04-bytecode-compiler-vm*
*Completed: 2026-02-25*
