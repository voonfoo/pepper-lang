---
phase: 07-modules-standard-library-polish
plan: 05
subsystem: repl, cli, compiler
tags: [repl, linenoise, line-editing, tab-completion, compile-repl, cli-modes, interactive]

# Dependency graph
requires:
  - phase: 07-01
    provides: "Native function infrastructure (register_builtin_natives, OP_GET_GLOBAL)"
  - phase: 07-02
    provides: "Diagnostic module for error formatting in REPL"
  - phase: 07-03
    provides: "Module system for stdlib imports in REPL"
  - phase: 07-04
    provides: "Standard library modules available in REPL via register_all_stdlib()"
provides:
  - "Interactive REPL with linenoise line editing (history, completion, multi-line)"
  - "compile_repl() variant that keeps expression values as return values"
  - "Dog emoji prompt and => prefix expression display"
  - "CLI supporting three invocation modes: REPL, direct file, run subcommand"
  - "VM last_result/has_last_result for script return value capture"
affects: []

# Tech tracking
tech-stack:
  added: [linenoise]
  patterns: [compile_repl for expression-preserving compilation, VM last_result capture, Windows fgets fallback]

key-files:
  created:
    - src/repl/repl.h
    - src/repl/repl.c
    - src/repl/linenoise.h
    - src/repl/linenoise.c
  modified:
    - src/compiler/compiler.h
    - src/compiler/compiler.c
    - src/vm/vm.h
    - src/vm/vm.c
    - src/CMakeLists.txt
    - src/main.c
    - tests/test_integration.c

key-decisions:
  - "Linenoise vendored as separate static library (linenoise_lib) without -Werror to avoid third-party warning failures"
  - "compile_repl() skips OP_POP for top-level expression statements and emits OP_RETURN directly (expression becomes return value)"
  - "Type checker skipped in REPL mode for v1 -- checker lacks cross-input state tracking for previously defined globals"
  - "VM stores last_result/has_last_result on OP_RETURN from top-level script for REPL expression display"
  - "Windows fallback uses fgets wrapper with same API signatures when linenoise unavailable"
  - "CLI accepts both .poodle and .pe extensions without warning; only unknown extensions get warning"

patterns-established:
  - "REPL execution pattern: parse -> compile_repl -> vm_interpret -> check last_result"
  - "Multi-line detection: trailing colon triggers block mode (empty line ends), unbalanced brackets trigger bracket mode"
  - "Tab completion: static keywords + dynamic VM globals table iteration"

requirements-completed: [DX-04]

# Metrics
duration: 11min
completed: 2026-02-25
---

# Phase 7 Plan 05: Interactive REPL and CLI Polish Summary

**Interactive REPL with linenoise line-editing, expression display (=> prefix), multi-line input, tab completion, and three-mode CLI (REPL/direct file/run subcommand)**

## Performance

- **Duration:** ~11 min
- **Started:** 2026-02-25T16:01:49Z
- **Completed:** 2026-02-25T16:12:25Z
- **Tasks:** 2
- **Files modified:** 11

## Accomplishments
- Vendored linenoise line-editing library with separate build target (no -Werror for third-party code)
- Created full REPL module with dog emoji prompt, expression result display, multi-line input detection, command history, and tab completion for keywords and VM globals
- Added compile_repl() to compiler that preserves expression values as return values (no OP_POP, direct OP_RETURN)
- Refactored CLI to support three invocation modes: `pepper` (REPL), `pepper file.pe` (direct), `pepper run file.pe` (backward compat)
- Both .poodle and .pe extensions accepted without warning
- 5 new integration tests covering compile_repl behavior
- All 17 test suites pass with 0 failures

## Task Commits

Each task was committed atomically:

1. **Task 1: Vendor linenoise, create REPL module with expression display and multi-line input** - `fff12dd` (feat)
2. **Task 2: Update CLI invocation model and add integration tests** - `e63a1d5` (feat)

## Files Created/Modified
- `src/repl/repl.h` - REPL public API (run_repl)
- `src/repl/repl.c` - Full REPL implementation: linenoise loop, multi-line detection, expression display, tab completion, persistent VM
- `src/repl/linenoise.h` - Vendored linenoise header (third-party)
- `src/repl/linenoise.c` - Vendored linenoise implementation (third-party)
- `src/compiler/compiler.h` - Added compile_repl() declaration
- `src/compiler/compiler.c` - Added compiler_repl_mode flag, compile_repl() that skips OP_POP for top-level expressions and returns value directly
- `src/vm/vm.h` - Added last_result/has_last_result fields to VM struct
- `src/vm/vm.c` - OP_RETURN stores result in last_result when returning from top-level script
- `src/CMakeLists.txt` - Added linenoise_lib static library target, repl/repl.c to pepper_lib
- `src/main.c` - Refactored CLI: REPL on no args, direct file, run subcommand, --help, .pe/.poodle support
- `tests/test_integration.c` - 5 new tests: compile_repl expression value, string expression, bark void return, multi-input persistence, normal compile still pops

## Decisions Made
- **Linenoise as separate static library:** Third-party code compiled without -Werror (PEPPER_WARNINGS) to avoid build failures from upstream warnings. Only built on non-MSVC platforms since linenoise requires POSIX termios.
- **compile_repl expression return:** Instead of patching bytecode post-compilation, added a static `compiler_repl_mode` flag. When true and the last statement is a non-bark expression, the NODE_PROGRAM emitter skips OP_FALSE and emits OP_RETURN directly, making the expression value the script's return value.
- **Skip checker in REPL mode:** The checker has no mechanism to track variables defined in previous REPL inputs. Rather than adding complex cross-input state tracking, v1 skips type checking in REPL mode entirely. Runtime errors still catch type mismatches.
- **VM last_result field:** Added last_result and has_last_result to the VM struct, set during OP_RETURN when frame_count reaches 0. This cleanly passes the script return value to the REPL display code without stack pointer gymnastics.
- **Windows fgets fallback:** On _WIN32, linenoise functions are replaced with simple fgets-based wrappers that provide basic input without line editing. The REPL still functions, just without arrow key history or tab completion.

## Deviations from Plan

None - plan executed exactly as written.

## Issues Encountered
None - plan executed cleanly.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- Phase 7 is now complete with all 5 plans executed
- Pepper language has a full interactive REPL for experimentation
- CLI supports three invocation modes for different use cases
- All standard library modules accessible from REPL via retrieve/from
- Language is ready for end-user experimentation and further development

## Self-Check: PASSED

- All 4 created files exist (repl.h, repl.c, linenoise.h, linenoise.c)
- Task 1 commit fff12dd found in git log
- Task 2 commit e63a1d5 found in git log
- compile_repl present in compiler.h
- run_repl present in repl.h
- last_result present in vm.h
- run_file and run_repl present in main.c
- All 17 test suites pass (0 failures)

---
*Phase: 07-modules-standard-library-polish*
*Completed: 2026-02-25*
