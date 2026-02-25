---
phase: 07-modules-standard-library-polish
plan: 03
subsystem: compiler
tags: [modules, imports, vm, lexer, parser, checker, compiler, caching]

# Dependency graph
requires:
  - phase: 07-01
    provides: "Native function infrastructure (register_builtin_natives, OP_GET_GLOBAL)"
provides:
  - "TOKEN_FROM keyword and NODE_RETRIEVE AST node for retrieve/from syntax"
  - "OP_IMPORT opcode with variable-length encoding"
  - "VM file-based module loading with full pipeline (lex/parse/check/compile/execute)"
  - "Module caching in VM struct (loaded_modules Table)"
  - "Circular import detection with loading_stack"
  - "File extension fallback (.pe, .poodle)"
  - "Checker TYPE_ERROR poison propagation for imported names"
affects: [07-04, 07-05]

# Tech tracking
tech-stack:
  added: []
  patterns: [module-isolation-via-fresh-vm, ast-walking-for-export-mapping, poison-type-propagation]

key-files:
  created: []
  modified:
    - src/lexer/token.h
    - src/lexer/token.c
    - src/lexer/lexer.c
    - src/parser/ast.h
    - src/parser/ast.c
    - src/parser/parser.c
    - src/checker/checker.c
    - src/compiler/compiler.c
    - src/compiler/opcode.h
    - src/debug/debug.c
    - src/vm/vm.h
    - src/vm/vm.c
    - tests/test_integration.c

key-decisions:
  - "Module execution uses fresh temporary VM to avoid corrupting caller's execution state"
  - "Export table built by walking module AST to map declaration names to stack slot indices"
  - "Imported names registered as TYPE_ERROR (poison) in checker to suppress cascading type errors"
  - "Module caching via loaded_modules Table keyed by resolved path"
  - "Circular import detection via loading_stack array with formatted dependency chain error"

patterns-established:
  - "Module isolation: fresh VM per module execution, shared only via explicit export table"
  - "Poison propagation: TYPE_ERROR symbols silently propagate through check_call without 'undefined function' errors"
  - "File extension fallback: try as-is, then .pe, then .poodle"

requirements-completed: [IO-04]

# Metrics
duration: 45min
completed: 2026-02-25
---

# Phase 7 Plan 03: Module System Summary

**Full retrieve/from module system with file-based imports, fresh-VM isolation, module caching, and circular import detection across all pipeline stages**

## Performance

- **Duration:** ~45 min
- **Started:** 2026-02-25T15:00:00Z
- **Completed:** 2026-02-25T15:45:25Z
- **Tasks:** 2
- **Files modified:** 13

## Accomplishments
- Full `retrieve name1, name2 from "module_path"` syntax working across lexer, parser, checker, compiler, and VM
- File-based module loading with fresh temporary VM per module (avoids corrupting caller state)
- Module caching prevents re-execution of already-loaded modules
- Circular import detection with formatted dependency chain in error messages
- ASan-clean implementation: all module cache memory properly freed in vm_free
- 9 new integration tests covering imports, functions, multiple names, caching, circular detection, error paths, and extension fallback

## Task Commits

Each task was committed atomically:

1. **Task 1: Add TOKEN_FROM, NODE_RETRIEVE, and parse retrieve statements** - `2909b50` (feat)
2. **Task 2: Add checker validation, OP_IMPORT compilation, and VM module loading** - `18e6dd5` (feat)

## Files Created/Modified
- `src/lexer/token.h` - Added TOKEN_FROM keyword type to enum
- `src/lexer/token.c` - Added TOKEN_FROM name mapping
- `src/lexer/lexer.c` - Added 'from' keyword recognition in identifier trie
- `src/parser/ast.h` - Added NODE_RETRIEVE type and retrieve union member (names array, name_count, path)
- `src/parser/ast.c` - Added NODE_RETRIEVE case to ast_print
- `src/parser/parser.c` - Added parse_retrieve() function and TOKEN_RETRIEVE dispatch
- `src/checker/checker.c` - Added check_retrieve() with TYPE_ERROR poison, is_stdlib_module() helper, poison propagation in check_call
- `src/compiler/compiler.c` - Added emit_retrieve() emitting OP_IMPORT with path/name constants, add_local per imported name
- `src/compiler/opcode.h` - Added OP_IMPORT opcode
- `src/debug/debug.c` - Added OP_IMPORT disassembly case
- `src/vm/vm.h` - Added loaded_modules Table, loading_stack array, MAX_LOADING_DEPTH to VM struct
- `src/vm/vm.c` - Full module loading implementation (resolve paths, read files, compile, execute in fresh VM, build export table, cache, circular detection, cleanup)
- `tests/test_integration.c` - Added 9 module system integration tests

## Decisions Made
- **Fresh VM per module:** Module execution uses a fresh temporary VM (`mod_vm`) rather than sharing the caller's VM. This avoids corrupting the caller's execution state (stack, frames, globals) and makes the module boundary clean. The cost is slight overhead per first-time module load, but caching prevents repeat execution.
- **AST walking for exports:** After module execution, the module's AST is walked to build an export table mapping declaration names to stack slot indices. This approach works because the compiler assigns local slots sequentially for top-level declarations, and the fresh VM's stack retains locals after vm_interpret returns.
- **TYPE_ERROR poison for imports:** Imported names are registered with TYPE_ERROR (poison type) in the checker. This is the simplest approach: runtime resolves actual types, and the checker silently propagates poison without cascading "undefined" errors.
- **Checker call propagation fix:** Added explicit TYPE_ERROR check in check_call so imported function names (registered as TYPE_ERROR) don't trigger "undefined function" errors. This was essential for function imports to work.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Fixed checker reporting imported functions as undefined**
- **Found during:** Task 2 (integration test test_retrieve_function_from_file)
- **Issue:** check_call did not check for TYPE_ERROR symbols before reporting "undefined function". When an imported function (registered with TYPE_ERROR) was called, the checker would report it as undefined rather than silently propagating the poison type.
- **Fix:** Added explicit TYPE_ERROR check in check_call before the "undefined function" error path. TYPE_ERROR symbols now silently propagate and their arguments are still checked for internal errors.
- **Files modified:** src/checker/checker.c
- **Verification:** test_retrieve_function_from_file now passes
- **Committed in:** 18e6dd5 (Task 2 commit)

**2. [Rule 1 - Bug] Fixed memory leaks in module cache cleanup**
- **Found during:** Task 2 (ASan leak detection)
- **Issue:** vm_free() only called table_free() on loaded_modules, which freed the Table's internal entries array but not the Table* export tables or their malloc'd Value* entries stored within.
- **Fix:** Added iteration over loaded_modules in vm_free() to free each Table* and its Value* entries before freeing the table itself. Also freed module source strings at end of load_user_module.
- **Files modified:** src/vm/vm.c
- **Verification:** All 123 integration tests pass with ASan enabled, exit code 0
- **Committed in:** 18e6dd5 (Task 2 commit)

---

**Total deviations:** 2 auto-fixed (2 bugs)
**Impact on plan:** Both auto-fixes necessary for correctness. No scope creep.

## Issues Encountered
- Module source file not modified (`src/main.c`): Plan listed it as needing changes to pass file_path, but this was already correctly implemented from Phase 4. No changes needed.
- Integration test Unity output not visible in piped mode: The freopen-based stdout capture mechanism loses Unity output when running non-interactively. Used `script` command to capture tty output for debugging. This is a pre-existing infrastructure limitation, not a regression.

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness
- Module infrastructure complete and ready for Plan 04 (standard library modules: math, str, io)
- OP_IMPORT handler already checks for stdlib modules and looks up names in globals table
- Plan 04 just needs to register stdlib native functions and the retrieve mechanism will work
- Module caching, circular detection, and file loading all tested and operational

## Self-Check: PASSED

- All 13 modified files exist on disk
- Task 1 commit 2909b50 found in git log
- Task 2 commit 18e6dd5 found in git log
- TOKEN_FROM present in token.h
- NODE_RETRIEVE present in ast.h
- OP_IMPORT present in opcode.h
- loaded_modules present in vm.h
- All 17 test suites pass (123 integration tests, 0 failures)

---
*Phase: 07-modules-standard-library-polish*
*Completed: 2026-02-25*
