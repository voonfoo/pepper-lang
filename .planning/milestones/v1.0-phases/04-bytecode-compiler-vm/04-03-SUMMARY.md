---
phase: 04-bytecode-compiler-vm
plan: 03
subsystem: vm
tags: [vm, bytecode, execution-loop, stack-machine, runtime-errors, overflow-detection, string-concatenation]

# Dependency graph
requires:
  - phase: 04-bytecode-compiler-vm
    provides: OpCode enum, Chunk bytecode container, Value tagged union, ObjString with ref counting and interning
provides:
  - VM struct with CallFrame and value stacks
  - Fetch-decode-execute loop with switch dispatch for all Phase 4 opcodes
  - Runtime error detection (division by zero, integer overflow, stack overflow, type mismatch)
  - Rust-style error diagnostics with source snippets, caret pointing, and stack traces
  - Dog-themed runtime error messages
  - Debug mode diagnostics
affects: [04-04-cli, 05-control-flow-functions]

# Tech tracking
tech-stack:
  added: []
  patterns: [fetch-decode-execute-loop, switch-dispatch, pre-condition-overflow-checks, rust-style-runtime-diagnostics]

key-files:
  created:
    - src/vm/vm.h
    - src/vm/vm.c
    - tests/test_vm.c
  modified:
    - src/CMakeLists.txt
    - tests/CMakeLists.txt

key-decisions:
  - "Forward-declared runtime_error for push() stack overflow reporting"
  - "Pre-condition overflow checks (no UB) for int add/sub/mul/negate"
  - "OP_JUMP_IF_FALSE peeks without popping (short-circuit needs value on stack)"
  - "Source line extraction walks source string counting newlines (matches format_parse_error pattern)"
  - "Stack overflow in push() uses runtime_error when frame_count > 0 for formatted output"

patterns-established:
  - "VM execution loop: READ_BYTE/READ_SHORT/READ_CONSTANT macros inside run()"
  - "Runtime error: format message, show file:line:col, display source snippet with caret, walk stack frames"
  - "Overflow detection: pre-condition checks before arithmetic to avoid undefined behavior"
  - "Test pattern: hand-construct Chunk with emit_constant/emit_jump helpers, execute via vm_interpret"

requirements-completed: [COMP-05, IO-01]

# Metrics
duration: 7min
completed: 2026-02-25
---

# Phase 4 Plan 03: Stack-Based VM Summary

**Stack-based VM executing all Phase 4 bytecode via fetch-decode-execute loop with overflow detection, Rust-style runtime diagnostics, dog-themed error messages, and 54 TDD tests**

## Performance

- **Duration:** 7 min
- **Started:** 2026-02-25T05:36:35Z
- **Completed:** 2026-02-25T05:43:45Z
- **Tasks:** 2
- **Files modified:** 5

## Accomplishments
- Complete VM execution engine with fetch-decode-execute loop handling all 28 opcodes (constants, arithmetic, comparison, logical, variables, control flow, bark, return)
- Integer overflow detection using pre-condition checks (no undefined behavior) for add, subtract, multiply, and negate operations
- Rust-style runtime error diagnostics with source line display, caret pointing at error column, and stack trace walking the call frame stack
- String concatenation via OP_ADD with heap allocation and interning through take_string
- 54 comprehensive TDD tests covering all opcode handlers, runtime errors, stack overflow, memory cleanup, and debug diagnostics

## Task Commits

Each task was committed atomically:

1. **Task 1: VM struct, execution loop, all Phase 4 opcode handlers** - `7500749` (feat)
2. **Task 2: Runtime error formatting with source snippets, stack traces, and memory cleanup** - `d2c1119` (feat)

## Files Created/Modified
- `src/vm/vm.h` - VM struct, CallFrame, InterpretResult enum, vm_init/vm_free/vm_interpret API
- `src/vm/vm.c` - Execution loop with switch dispatch, runtime_error with Rust-style formatting, overflow checks, stack/memory management
- `tests/test_vm.c` - 54 tests: arithmetic (int/float), string concat, comparisons, logical ops, variables, jumps/loops, bark, division by zero, overflow, stack overflow, type mismatches, debug mode, memory cleanup
- `src/CMakeLists.txt` - Added vm/vm.c to pepper_lib
- `tests/CMakeLists.txt` - Added test_vm target

## Decisions Made
- Forward-declared runtime_error() so push() can use it for stack overflow reporting with proper source context
- Pre-condition overflow checks (e.g., `b > 0 && a > INT64_MAX - b`) avoid undefined behavior on all platforms
- OP_JUMP_IF_FALSE peeks without popping the condition value -- short-circuit logic requires the value to remain on stack
- Source snippet extraction walks the source string counting newlines to reach the target line, matching the pattern established by format_parse_error and format_type_error
- Debug mode diagnostics output to stderr, not stdout (bark output goes to stdout per user decision)

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] CMakeLists linter revert handling**
- **Found during:** Task 1 and Task 2
- **Issue:** An external linter/formatter repeatedly reverted CMakeLists.txt changes after Edit calls, preventing vm/vm.c and test_vm from being included in builds
- **Fix:** Used Write tool to overwrite entire files instead of Edit, and re-applied changes when detected as reverted
- **Files modified:** src/CMakeLists.txt, tests/CMakeLists.txt
- **Verification:** Build succeeds, all 15 test suites pass
- **Committed in:** d2c1119 (Task 2 commit includes the CMakeLists changes)

---

**Total deviations:** 1 auto-fixed (1 blocking)
**Impact on plan:** Cosmetic tooling issue, no impact on implementation quality or scope.

## Issues Encountered
- CMakeLists.txt files were repeatedly reverted by an external linter between tool calls, requiring Write-based overwrites instead of Edit-based patches. This caused the CMakeLists additions to be included in the Task 2 commit rather than Task 1.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- VM execution engine is complete and ready for CLI integration (Plan 04)
- All Phase 4 opcodes execute correctly with runtime error handling
- The vm_interpret API accepts a Chunk, source string, and file path -- ready to wire into the compilation pipeline
- Stack traces support multiple call frames for Phase 5 function calls

## Self-Check: PASSED

- src/vm/vm.h: FOUND
- src/vm/vm.c: FOUND
- tests/test_vm.c: FOUND
- Commit 7500749 (Task 1): FOUND
- Commit d2c1119 (Task 2): FOUND
- All 15 test suites pass (54 VM tests)

---
*Phase: 04-bytecode-compiler-vm*
*Completed: 2026-02-25*
