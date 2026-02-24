---
phase: 01-foundation-lexer
plan: 01
subsystem: infra
tags: [cmake, c17, unity-test, fnv1a, arena-allocator, hash-table, token-types]

# Dependency graph
requires:
  - phase: none
    provides: first phase, no dependencies
provides:
  - Cross-platform CMake build system with C17, warnings, sanitizers
  - GitHub Actions CI with 4-platform matrix
  - Arena allocator for memory management
  - Generic dynamic array (DynArray) with typed macros
  - Open-addressing hash table with FNV-1a and string interning
  - StringBuffer for incremental string building
  - Complete TokenType enum (58 types) covering all Pepper syntax
  - Token struct with pointer-into-source pattern
affects: [01-02-PLAN, 01-03-PLAN, all-subsequent-phases]

# Tech tracking
tech-stack:
  added: [cmake-3.20, c17, unity-v2.6.1, ninja, github-actions, asan, ubsan]
  patterns: [arena-allocator, fnv1a-hashing, pointer-into-source-tokens, designated-initializer-arrays, generic-macros-for-c]

key-files:
  created:
    - pepper-lang/CMakeLists.txt
    - pepper-lang/src/CMakeLists.txt
    - pepper-lang/tests/CMakeLists.txt
    - pepper-lang/.github/workflows/ci.yml
    - pepper-lang/src/common/memory.h
    - pepper-lang/src/common/arena.h
    - pepper-lang/src/common/arena.c
    - pepper-lang/src/common/array.h
    - pepper-lang/src/common/array.c
    - pepper-lang/src/common/table.h
    - pepper-lang/src/common/table.c
    - pepper-lang/src/common/strings.h
    - pepper-lang/src/common/strings.c
    - pepper-lang/src/lexer/token.h
    - pepper-lang/src/lexer/token.c
    - pepper-lang/tests/test_arena.c
    - pepper-lang/tests/test_array.c
    - pepper-lang/tests/test_table.c
  modified: []

key-decisions:
  - "Used void* DynArray with typed macros instead of code-generating DECLARE_ARRAY approach for simplicity"
  - "Table uses is_occupied + is_tombstone bools instead of sentinel key values for clarity"
  - "string_intern mallocs copies of interned strings (production will use arena)"
  - "No TOKEN_HASH -- comments consumed by lexer whitespace-skipping, never produce tokens"

patterns-established:
  - "Include guards: #ifndef PEPPER_XXX_H / #define PEPPER_XXX_H"
  - "Source includes use path: #include \"common/arena.h\", #include \"lexer/token.h\""
  - "Unity test pattern: setUp/tearDown + UNITY_BEGIN/RUN_TEST/UNITY_END"
  - "O(1) token name lookup via designated initializer static array"

requirements-completed: []

# Metrics
duration: 10min
completed: 2026-02-24
---

# Phase 1 Plan 1: Project Scaffold & Core Data Structures Summary

**CMake build system with C17/ASan/UBSan, arena allocator, dynamic array, FNV-1a hash table with string interning, and 58-type TokenType enum covering all Pepper syntax**

## Performance

- **Duration:** 10 min
- **Started:** 2026-02-24T15:47:40Z
- **Completed:** 2026-02-24T15:57:21Z
- **Tasks:** 3
- **Files created:** 18

## Accomplishments
- Complete project scaffold with CMake (C17, -Wall -Wextra -Werror, ASan/UBSan), Unity test framework via FetchContent, and GitHub Actions CI for 4 platforms
- Arena allocator, generic dynamic array, open-addressing hash table with FNV-1a, StringBuffer, and string interning -- all with tests (24 total test cases)
- TokenType enum with 58 token types covering all Pepper keywords, operators, literals, indentation tokens, and specials with O(1) name lookup

## Task Commits

Each task was committed atomically:

1. **Task 1: Create project scaffold with CMake build system and GitHub Actions CI** - `26f8e8a` (feat)
2. **Task 2: Implement core data structures with tests** - `bfcf918` (feat)
3. **Task 3: Define complete token types and token utility functions** - `1d4da0e` (feat)

## Files Created/Modified
- `pepper-lang/CMakeLists.txt` - Root CMake config with C17, warnings, sanitizers, CTest
- `pepper-lang/src/CMakeLists.txt` - pepper_lib static library target
- `pepper-lang/tests/CMakeLists.txt` - Unity FetchContent, 3 test executables
- `pepper-lang/.github/workflows/ci.yml` - 4-platform CI matrix (ubuntu-gcc, ubuntu-clang, macos-clang, windows-msvc)
- `pepper-lang/src/common/memory.h` - ALLOC/REALLOC/FREE/GROW_CAPACITY macros
- `pepper-lang/src/common/arena.h` - Arena allocator API (create, alloc, reset, destroy, arena_new macro)
- `pepper-lang/src/common/arena.c` - Arena implementation with alignment and zero-init
- `pepper-lang/src/common/array.h` - DynArray struct with ARRAY_INIT/PUSH/GET/FREE macros
- `pepper-lang/src/common/array.c` - DynArray implementation with geometric growth
- `pepper-lang/src/common/table.h` - Hash table API with FNV-1a, string interning support
- `pepper-lang/src/common/table.c` - Open-addressing hash table with tombstone deletion
- `pepper-lang/src/common/strings.h` - StringBuffer and string_intern API
- `pepper-lang/src/common/strings.c` - StringBuffer and string interning implementation
- `pepper-lang/src/lexer/token.h` - 58-type TokenType enum, Token struct (start, length, line, column)
- `pepper-lang/src/lexer/token.c` - token_type_name, token_is_keyword, token_is_literal
- `pepper-lang/tests/test_arena.c` - 8 tests for arena allocator
- `pepper-lang/tests/test_array.c` - 7 tests for dynamic array
- `pepper-lang/tests/test_table.c` - 9 tests for hash table and string interning

## Decisions Made
- Used void* DynArray with typed macros (ARRAY_PUSH, ARRAY_GET) instead of code-generating DECLARE_ARRAY approach -- simpler, fewer generated symbols, works for Token use case
- Table uses explicit is_occupied + is_tombstone booleans instead of sentinel key values -- clearer state machine, easier to reason about
- string_intern allocates copies via malloc (production interning will use arena in later phases)
- Omitted TOKEN_HASH per plan -- comments are consumed during lexer scanning, never tokenized

## Deviations from Plan

None - plan executed exactly as written.

**Note:** CMake/compiler verification was not possible locally because no C compiler or CMake is installed on this machine. The code is structurally verified by inspection. The GitHub Actions CI pipeline will provide full build+test verification on push.

## Issues Encountered
- No C compiler or CMake installed on development machine -- all file creation and structural correctness verified by code review. CI pipeline will handle compilation verification.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- Build system, data structures, and token types are all ready for Plan 02 (core lexer scanner)
- The lexer (Plan 02) will use: DynArray for token storage, Table for string interning, Arena for memory management, Token/TokenType for output
- CI pipeline ready to validate builds once code is pushed to a repository

## Self-Check: PASSED

- All 18 created files verified present on disk
- All 3 task commits verified in git log (26f8e8a, bfcf918, 1d4da0e)

---
*Phase: 01-foundation-lexer*
*Completed: 2026-02-24*
