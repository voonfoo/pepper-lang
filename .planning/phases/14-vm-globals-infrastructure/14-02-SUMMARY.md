---
phase: 14-vm-globals-infrastructure
plan: 02
subsystem: vm
tags: [opcodes, define-global, set-global, dispatch, disassembler, vm-tests]

# Dependency graph
requires:
  - "14-01: GlobalEntry struct wrapping values in vm->globals table"
provides:
  - "OP_DEFINE_GLOBAL opcode with name+mutability encoding and redefinition error"
  - "OP_SET_GLOBAL opcode with existence and mutability checks"
  - "Disassembler output for both new opcodes"
  - "8 unit tests covering all success/error paths and cross-interpret persistence"
affects: [15-compiler-repl-globals]

# Tech tracking
tech-stack:
  added: []
  patterns: ["OP_DEFINE_GLOBAL 3-byte format: opcode+name_constant+is_mutable", "OP_SET_GLOBAL uses PEEK(0) to leave value on stack (expression semantics)"]

key-files:
  created: []
  modified:
    - src/compiler/opcode.h
    - src/vm/vm.c
    - src/debug/debug.c
    - tests/test_vm.c

key-decisions:
  - "OP_DEFINE_GLOBAL pops value from stack (statement semantics, no result)"
  - "OP_SET_GLOBAL leaves value on stack via PEEK (expression semantics, matches OP_SET_LOCAL)"
  - "Strict redefinition: OP_DEFINE_GLOBAL errors if name already exists in globals table"

patterns-established:
  - "Global define 3-byte encoding: [opcode][name_constant_idx][is_mutable_byte]"
  - "Global set 2-byte encoding: [opcode][name_constant_idx] with PEEK semantics"
  - "Three error conditions: define-existing, set-undefined, set-immutable"

requirements-completed: []

# Metrics
duration: 4min
completed: 2026-02-27
---

# Phase 14 Plan 02: VM Globals Opcodes Summary

**OP_DEFINE_GLOBAL and OP_SET_GLOBAL opcodes with dispatch, disassembler, and 8 unit tests proving cross-interpret persistence**

## Performance

- **Duration:** 4 min
- **Started:** 2026-02-27T01:53:29Z
- **Completed:** 2026-02-27T01:57:24Z
- **Tasks:** 2
- **Files modified:** 4

## Accomplishments
- Added OP_DEFINE_GLOBAL and OP_SET_GLOBAL to opcode enum with dispatch table entries
- Implemented VM handlers: define pops value + allocates GlobalEntry, set checks existence + mutability + updates via PEEK
- Added disassembler cases: OP_DEFINE_GLOBAL shows name + let/mut flag, OP_SET_GLOBAL reuses constant_instruction
- 8 new unit tests covering define+get round-trip, define+set+get, define-existing error, set-undefined error, set-immutable error, cross-interpret persistence, native coexistence, various types (float, bool)
- All 71 VM tests pass (63 existing + 8 new), zero ASan/UBSan reports

## Task Commits

Each task was committed atomically:

1. **Task 1: Add opcodes, dispatch entries, and VM handlers** - `742c99c` (feat)
2. **Task 2: Add disassembler cases and comprehensive unit tests** - `d301a74` (feat)

## Files Created/Modified
- `src/compiler/opcode.h` - Added OP_DEFINE_GLOBAL and OP_SET_GLOBAL to enum
- `src/vm/vm.c` - Added dispatch table entries and CASE handlers for both opcodes
- `src/debug/debug.c` - Added disassembler cases for both opcodes
- `tests/test_vm.c` - Added 8 unit tests for global define/set/get operations

## Decisions Made
- OP_DEFINE_GLOBAL uses POP (statement semantics) -- define is a statement, not an expression
- OP_SET_GLOBAL uses PEEK(0) (expression semantics) -- matches OP_SET_LOCAL pattern
- Strict redefinition: define-on-existing errors at runtime (redefinition support deferred to Phase 19)

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] Fixed test_vm_native_still_works_after_global_entry to use existing API**
- **Found during:** Task 2 (unit test implementation)
- **Issue:** Plan referenced `register_stdlib()` and `len()` native function, neither of which exist. Only `register_builtin_natives()` and `input()` are available.
- **Fix:** Rewrote test to use `register_builtin_natives()`, define a user global via OP_DEFINE_GLOBAL, verify native "input" is still retrievable via OP_GET_GLOBAL, and return the user global value.
- **Files modified:** tests/test_vm.c
- **Verification:** All 71 VM tests pass
- **Committed in:** d301a74 (part of Task 2 commit)

---

**Total deviations:** 1 auto-fixed (1 blocking)
**Impact on plan:** Test was referencing nonexistent function. Fix verified the same intent (native + user global coexistence) using actual API. No scope creep.

## Issues Encountered
None

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- All three global opcodes (GET, DEFINE, SET) are fully operational with dispatch and disassembly
- Phase 15 (Compiler REPL Globals Emission) can emit OP_DEFINE_GLOBAL and OP_SET_GLOBAL for top-level let/mut statements
- Cross-interpret persistence verified: globals survive across vm_interpret() calls (REPL use case)
- Error semantics proven: define-existing, set-undefined, set-immutable all produce runtime errors

## Self-Check: PASSED

- All 4 modified files exist on disk
- Commit 742c99c verified in git log
- Commit d301a74 verified in git log
- OP_DEFINE_GLOBAL found in opcode.h, vm.c, debug.c
- OP_SET_GLOBAL found in opcode.h, vm.c, debug.c
- 71/71 VM tests pass (63 existing + 8 new)

---
*Phase: 14-vm-globals-infrastructure*
*Completed: 2026-02-27*
