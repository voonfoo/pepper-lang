---
phase: 13-pattern-matching
plan: 02
subsystem: compiler
tags: [pattern-matching, compiler, vm, opcode, dig, bone, type-check, cascading-jumps]

# Dependency graph
requires:
  - phase: 13-01
    provides: TOKEN_DIG/TOKEN_BONE lexer keywords, NODE_DIG AST node, parse_dig parser, check_dig checker
  - phase: 12-breed-inheritance
    provides: ObjClass.superclass chain for breed hierarchy type matching
provides:
  - OP_TYPE_CHECK opcode for runtime type testing (primitives and breed hierarchy)
  - emit_dig compiler function with cascading jump compilation for all bone arm types
  - Full end-to-end dig/bone pattern matching (value, multi-value, type, type-binding, binding, guarded-binding, wildcard)
affects: [pattern-matching, v1.1-completeness]

# Tech tracking
tech-stack:
  added: []
  patterns: [cascading jump compilation for pattern matching (mirrors emit_if), hidden $dig local for subject storage, OP_TYPE_CHECK with breed hierarchy walk]

key-files:
  created: []
  modified:
    - src/compiler/opcode.h
    - src/debug/debug.c
    - src/vm/vm.c
    - src/compiler/compiler.c

key-decisions:
  - "OP_TYPE_CHECK uses strcmp for primitive type names and pointer equality + strcmp fallback for breed names"
  - "Binding arm guard failure cleanup uses simple OP_POP (one local) rather than computed locals_to_pop loop"
  - "emit_dig outer scope wraps hidden $dig local; emit_block handles inner scope for arm bodies"

patterns-established:
  - "OP_TYPE_CHECK stack protocol: pop value, push bool -- clean separation from comparison/jump logic"
  - "Guard failure cleanup: begin_scope + end_scope on true path, explicit OP_POP on false path for binding locals"

requirements-completed: [PMTCH-01, PMTCH-02, PMTCH-03, PMTCH-04, PMTCH-05, PMTCH-06]

# Metrics
duration: 6min
completed: 2026-02-26
---

# Phase 13 Plan 02: Pattern Matching Compiler/VM Summary

**OP_TYPE_CHECK opcode with breed hierarchy walk, emit_dig cascading jump compiler for all bone arm types (value, type, binding, guard, wildcard), hidden $dig subject local**

## Performance

- **Duration:** 6 min
- **Started:** 2026-02-26T08:47:08Z
- **Completed:** 2026-02-26T08:53:55Z
- **Tasks:** 2
- **Files modified:** 4

## Accomplishments
- Added OP_TYPE_CHECK opcode that pops a value, checks it against a type name constant (primitives via strcmp, breed instances via superclass chain walk), and pushes bool result
- Implemented emit_dig compiler function with cascading jump pattern (mirroring emit_if) for all bone arm types: value, multi-value OR-chains, type checks with optional binding, binding with optional guards, and wildcard
- Full end-to-end pattern matching verified: all 9 verification tests pass (value, multi-value, type with breed hierarchy, binding, guard, wildcard, else fallthrough, guard failure, primitive type)

## Task Commits

Each task was committed atomically:

1. **Task 1: Add OP_TYPE_CHECK opcode, implement VM handler for runtime type testing, add debug disassembly** - `059b648` (feat)
2. **Task 2: Implement emit_dig in the compiler -- cascading jumps for all bone arm types, hidden subject local, scoped bindings** - `178a3d5` (feat)

## Files Created/Modified
- `src/compiler/opcode.h` - Added OP_TYPE_CHECK opcode to OpCode enum
- `src/debug/debug.c` - Added OP_TYPE_CHECK disassembly using constant_instruction format
- `src/vm/vm.c` - Added OP_TYPE_CHECK handler (computed goto dispatch table + handler with primitive and breed hierarchy checks)
- `src/compiler/compiler.c` - Added emit_dig function (180 lines) with cascading jump compilation for all bone arm types, NODE_DIG dispatch in emit_node

## Decisions Made
- OP_TYPE_CHECK uses strcmp for primitive types ("int", "float", "str", "bool") since constant pool strings may not share pointers with class names; breed names use pointer equality first with strcmp fallback
- Binding arm guard failure cleanup uses the simpler approach: one OP_POP for the binding value on the false path (binding arms always create exactly one local)
- emit_dig outer scope wraps the hidden $dig local; emit_block handles its own inner scope for arm body blocks, so binding scopes correctly nest outside block scopes

## Deviations from Plan

None - plan executed exactly as written.

## Issues Encountered
- Stale build cache caused initial test failures (lexer changes from 13-01 not recompiled); resolved with clean rebuild. Not a code issue.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- Phase 13 (Pattern Matching) is complete: dig/bone pattern matching works end-to-end
- All PMTCH requirements satisfied: lexer/parser/checker (13-01) + compiler/VM (13-02)
- v1.1 Language Completeness milestone fully complete

## Self-Check: PASSED

All 4 modified files verified on disk. Both task commits (059b648, 178a3d5) verified in git log. All 17 existing tests pass. All 9 end-to-end verification tests pass.

---
*Phase: 13-pattern-matching*
*Completed: 2026-02-26*
