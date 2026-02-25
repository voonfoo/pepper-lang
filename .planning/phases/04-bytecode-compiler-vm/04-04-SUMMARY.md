---
phase: 04-bytecode-compiler-vm
plan: 04
subsystem: cli
tags: [cli, entry-point, pipeline, integration-tests, end-to-end, pepper-executable]

# Dependency graph
requires:
  - phase: 04-bytecode-compiler-vm
    provides: Parser, Checker, Compiler, VM, Debug disassembler -- full compilation pipeline
  - phase: 01-foundation
    provides: Arena, DynArray, Table, StringBuffer
  - phase: 02-parser-ast
    provides: parse() API, ParseResult, format_parse_error
  - phase: 03-type-checker
    provides: check() API, CheckResult, format_type_error
provides:
  - pepper CLI executable with `pepper run <file.poodle>` command
  - Full pipeline wiring: read -> parse -> check -> compile -> execute
  - --disassemble and --debug flags for development diagnostics
  - Exit codes: 0=success, 1=runtime error, 2=compile error
  - 33 end-to-end integration tests covering all Phase 4 requirements
affects: [05-control-flow-functions, 06-collections-closures, 07-modules-stdlib]

# Tech tracking
tech-stack:
  added: []
  patterns: [cli-pipeline-wiring, freopen-output-capture, integration-test-helper]

key-files:
  created:
    - src/main.c
    - tests/test_integration.c
  modified:
    - CMakeLists.txt
    - tests/CMakeLists.txt

key-decisions:
  - "pepper executable uses separate target (pepper_exe with OUTPUT_NAME pepper) linking pepper_lib to avoid name collision with project"
  - "Output capture in integration tests uses freopen to redirect stdout to temp file, cross-platform (CON on Windows, /dev/tty on Unix)"
  - "Float bark output uses %g format (value_print) so 1.5+2.5 prints '4' not '4.000000'"
  - "intern_table_init/free called in main.c for string interning lifecycle management"

patterns-established:
  - "run_program() test helper: parse -> check -> compile -> vm_interpret with stdout capture for bark verification"
  - "CLI pipeline pattern: read_file -> arena_create -> parse -> check -> compile -> arena_destroy -> vm_interpret -> cleanup"
  - "Integration test pattern: test each requirement (PRIM-01 through PRIM-06, IO-01, DX-03) with full pipeline execution"

requirements-completed: [DX-02, DX-03, PRIM-01, PRIM-02, PRIM-03, PRIM-04, PRIM-05, PRIM-06, IO-01]

# Metrics
duration: 4min
completed: 2026-02-25
---

# Phase 4 Plan 04: CLI Entry Point & Integration Tests Summary

**pepper CLI executable running .poodle files end-to-end with full pipeline wiring, --disassemble/--debug flags, proper exit codes, and 33 integration tests proving all Phase 4 requirements**

## Performance

- **Duration:** 4 min
- **Started:** 2026-02-25T05:47:07Z
- **Completed:** 2026-02-25T05:50:53Z
- **Tasks:** 2
- **Files modified:** 4

## Accomplishments
- Complete CLI entry point (`pepper run file.poodle`) wiring the full pipeline: read -> lex -> parse -> check -> compile -> execute with correct exit codes (0/1/2)
- --disassemble flag prints bytecode to stderr before execution; --debug flag prints memory diagnostics after execution
- 33 comprehensive integration tests covering PRIM-01 through PRIM-06, IO-01, DX-02, DX-03 with full pipeline execution and stdout capture verification
- End-to-end verification: `bark("Hello, world!")` prints "Hello, world!" to stdout with exit code 0

## Task Commits

Each task was committed atomically:

1. **Task 1: CLI entry point with full pipeline, flags, exit codes, and pepper executable** - `005cafb` (feat)
2. **Task 2: End-to-end integration tests covering all Phase 4 requirements** - `07430c3` (feat)

## Files Created/Modified
- `src/main.c` - CLI entry point with argument parsing, file reading, full pipeline, and exit code handling
- `CMakeLists.txt` - Added pepper executable target (pepper_exe with OUTPUT_NAME pepper) linking pepper_lib
- `tests/test_integration.c` - 33 integration tests with run_program() helper and freopen-based stdout capture
- `tests/CMakeLists.txt` - Added test_integration target

## Decisions Made
- Used separate CMake target name `pepper_exe` with `OUTPUT_NAME pepper` to avoid collision with the project name
- Output capture in integration tests uses `freopen` to redirect stdout to a temp file, with platform-specific restore (`CON` on Windows, `/dev/tty` on Unix)
- Float output uses `%g` format (from value_print), so `1.5 + 2.5` prints "4" not "4.000000"
- String interning lifecycle (intern_table_init/free) managed in main.c alongside the pipeline

## Deviations from Plan

None - plan executed exactly as written.

## Issues Encountered
None.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- Phase 4 (Bytecode Compiler & VM) is fully complete
- All Phase 4 success criteria from ROADMAP.md are met: bark("Hello, world!") works, all primitive types supported, runtime errors produce stack traces, comments are ignored
- The pepper executable and full pipeline are ready for Phase 5 (Control Flow & Functions) extensions
- 16 test suites with 100+ tests all passing

## Self-Check: PASSED

- src/main.c: FOUND
- tests/test_integration.c: FOUND
- Commit 005cafb (Task 1): FOUND
- Commit 07430c3 (Task 2): FOUND
- All 16 test suites pass (33 integration tests)

---
*Phase: 04-bytecode-compiler-vm*
*Completed: 2026-02-25*
