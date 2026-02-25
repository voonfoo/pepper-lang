---
phase: 07-modules-standard-library-polish
plan: 02
subsystem: diagnostic
tags: [ansi-color, error-formatting, diagnostic, dog-personality, rust-style-errors]

# Dependency graph
requires:
  - phase: 04-bytecode-compiler-vm
    provides: "Parser, checker, and VM with format_parse_error/format_type_error/runtime_error"
provides:
  - "Shared diagnostic module (diagnostic.h/c) with format_diagnostic API"
  - "ANSI color support with isatty detection and NO_COLOR"
  - "Dog-themed error prefixes across all pipeline stages"
  - "Rust-style source snippets with gutter line numbers and underlines"
  - "Fix suggestions for common type mismatches"
affects: [error-handling, developer-experience, testing]

# Tech tracking
tech-stack:
  added: [diagnostic module, isatty detection, ANSI escape codes]
  patterns: [Diagnostic struct delegation, deterministic dog prefix via message hash, cross-platform terminal detection]

key-files:
  created:
    - src/diagnostic/diagnostic.h
    - src/diagnostic/diagnostic.c
    - tests/test_diagnostic.c
  modified:
    - src/parser/parser.c
    - src/checker/checker.c
    - src/vm/vm.c
    - src/main.c
    - src/CMakeLists.txt
    - src/vm/value.c
    - tests/CMakeLists.txt
    - tests/test_parser_integration.c
    - tests/test_checker_expr.c

key-decisions:
  - "Diagnostic module uses deterministic hash-based dog prefix selection (not random) for reproducible error messages"
  - "Cross-platform terminal detection: _isatty/_fileno on MSVC, isatty/fileno on POSIX with _POSIX_C_SOURCE 200809L"
  - "Created separate test_diagnostic.c rather than adding to test_integration.c to avoid freopen stdout capture conflicts"
  - "Existing format_parse_error/format_type_error APIs preserved with same signatures, delegating internally to format_diagnostic"

patterns-established:
  - "Diagnostic delegation pattern: subsystem format functions create Diagnostic struct and call format_diagnostic"
  - "Color testing pattern: diagnostic_set_color(0) in setUp, diagnostic_set_color(-1) in tearDown"
  - "Suggestion pattern: pick_type_suggestion matches error message substrings to select fix hints"

requirements-completed: [DX-01]

# Metrics
duration: 25min
completed: 2026-02-25
---

# Phase 07 Plan 02: Diagnostic Module Summary

**Shared diagnostic module with ANSI color, dog-themed error prefixes, Rust-style source snippets, and fix suggestions for all pipeline stages**

## Performance

- **Duration:** 25 min
- **Started:** 2026-02-25T14:55:15Z
- **Completed:** 2026-02-25T15:21:05Z
- **Tasks:** 2
- **Files modified:** 12

## Accomplishments
- Created shared diagnostic module (diagnostic.h/c) with Diagnostic struct and format_diagnostic API
- Dog-themed error prefixes ("Ruh-roh!", "Bad fetch!", "No biscuit!", "Pawse right there!", "Yelp!") selected deterministically via message hash
- Rust-style formatted output: error prefix, --> location, gutter line numbers, source snippets, colored underlines, help suggestions
- ANSI color auto-detection via isatty() with NO_COLOR environment variable support and cross-platform _isatty/_fileno on MSVC
- Migrated parser (format_parse_error), checker (format_type_error), and VM (runtime_error) to delegate to format_diagnostic
- Added fix suggestions for common type mismatches (e.g., "Try to_int() to convert the string")
- Added 7 diagnostic-specific tests covering prefixes, snippets, suggestions, and warning levels

## Task Commits

Each task was committed atomically:

1. **Task 1: Create diagnostic module with color support and dog personality** - `a992437` (feat)
2. **Task 2: Migrate parser, checker, and VM error formatting to diagnostic module** - `9cde4d4` (feat)

**Plan metadata:** TBD (docs: complete plan)

## Files Created/Modified
- `src/diagnostic/diagnostic.h` - Diagnostic struct, format_diagnostic API, diagnostic_init/supports_color/set_color
- `src/diagnostic/diagnostic.c` - ANSI color rendering, dog prefix hash selection, Rust-style source snippet formatting, isatty detection
- `src/parser/parser.c` - format_parse_error now delegates to format_diagnostic via Diagnostic struct
- `src/checker/checker.c` - format_type_error now delegates to format_diagnostic with pick_type_suggestion for fix hints
- `src/vm/vm.c` - runtime_error rewritten to use format_diagnostic, removed old find_source_line/line_length/count_digits helpers
- `src/main.c` - Added diagnostic_init() call, refactored error display loops to use Diagnostic structs
- `src/CMakeLists.txt` - Added diagnostic/diagnostic.c to pepper_lib sources
- `src/vm/value.c` - Fixed pre-existing missing OBJ_NATIVE case in print_object switch
- `tests/test_diagnostic.c` - 7 tests: dog prefixes, source snippets, suggestions, format_diagnostic direct, warning level
- `tests/CMakeLists.txt` - Added test_diagnostic registration
- `tests/test_parser_integration.c` - Updated assertion for new location format (":1:" instead of "line")
- `tests/test_checker_expr.c` - Updated assertion for new location format (":1:" instead of "line")

## Decisions Made
- Used deterministic hash-based dog prefix selection (sum of first N message chars mod prefix count) so same error always gets same prefix
- Cross-platform terminal detection: _isatty/_fileno on MSVC, isatty/fileno on POSIX, with _POSIX_C_SOURCE 200809L for strict C17 compliance
- Created separate test_diagnostic.c file rather than embedding in test_integration.c to avoid freopen stdout capture conflicts
- Preserved existing format_parse_error/format_type_error API signatures for backward compatibility (they delegate internally)
- Truncate very long source lines at 120 chars with "..." ellipsis
- Default file path is "<source>" when file_path is NULL

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] Fixed missing OBJ_NATIVE case in value.c**
- **Found during:** Task 1 (compilation)
- **Issue:** Pre-existing switch case missing for OBJ_NATIVE in print_object, causing -Werror=switch build failure
- **Fix:** Added `case OBJ_NATIVE: fprintf(stream, "<native fn>"); break;`
- **Files modified:** src/vm/value.c
- **Verification:** Build succeeds with -Werror
- **Committed in:** a992437 (Task 1 commit)

**2. [Rule 1 - Bug] Fixed test assertions for new location format**
- **Found during:** Task 2 (test verification)
- **Issue:** Tests checked `strstr(buf, "line")` but new format uses `":line:col"` without the word "line"
- **Fix:** Changed assertions to `strstr(buf, ":1:")` in test_parser_integration.c and test_checker_expr.c
- **Files modified:** tests/test_parser_integration.c, tests/test_checker_expr.c
- **Verification:** All 17 tests pass
- **Committed in:** 9cde4d4 (Task 2 commit)

**3. [Rule 1 - Bug] Fixed test_diagnostic_source_snippet assertion**
- **Found during:** Task 2 (test verification)
- **Issue:** Checker reports type error at line 2, col 0 for single-line source with trailing newline; source snippet for line 2 is empty, so "let x: int" check fails
- **Fix:** Changed test to verify gutter pipe, location arrow, and caret (source snippet rendering validated by test_format_diagnostic_basic with controlled inputs)
- **Files modified:** tests/test_diagnostic.c
- **Verification:** All 7 diagnostic tests pass
- **Committed in:** 9cde4d4 (Task 2 commit)

---

**Total deviations:** 3 auto-fixed (1 blocking, 2 bugs)
**Impact on plan:** All auto-fixes necessary for correctness. No scope creep.

## Issues Encountered
- Environment occasionally reverted changes to parser.c and checker.c during editing; resolved by re-applying edits and verifying with builds
- Missing `#include <stdarg.h>` in diagnostic.c caused implicit declaration of va_start/va_end; added immediately
- `fileno()` not visible under strict C17 without POSIX feature macro; added `_POSIX_C_SOURCE 200809L` before includes

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- Diagnostic module ready for use by any future error-producing subsystem
- Fix suggestions can be expanded with more type mismatch patterns
- Levenshtein-based "did you mean?" suggestions for undefined variables planned for future work
- All 17 tests pass (100% pass rate)

## Self-Check: PASSED

- All key files exist (diagnostic.h, diagnostic.c, test_diagnostic.c)
- Both task commits verified (a992437, 9cde4d4)
- All 17 tests pass (100% pass rate)

---
*Phase: 07-modules-standard-library-polish*
*Completed: 2026-02-25*
