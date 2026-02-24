---
phase: 02-parser-ast
plan: 03
subsystem: parser
tags: [parse-result, error-formatting, ast-printer, s-expression, integration-tests, fizzbuzz]

# Dependency graph
requires:
  - phase: 02-parser-ast
    provides: "Pratt expression parser, statement/declaration parsers, parse() entry point (early impl), error recovery"
provides:
  - "ParseResult struct with program root, had_error flag, error count, arena-allocated error array"
  - "format_parse_error() producing Rust-style diagnostic strings matching lexer format"
  - "ast_print() S-expression printer for all 22 AST node types"
  - "ast_to_string() convenience function for test assertions"
  - "13 integration tests including FizzBuzz example from PROJECT.md"
affects: [03-type-checker, 04-bytecode-compiler]

# Tech tracking
tech-stack:
  added: []
  patterns: [parse-result-struct, rust-style-error-format, s-expression-ast-debug]

key-files:
  created:
    - tests/test_parser_integration.c
  modified:
    - src/parser/ast.h
    - src/parser/ast.c
    - src/parser/parser.h
    - src/parser/parser.c
    - tests/test_parser_stmt.c
    - tests/CMakeLists.txt

key-decisions:
  - "ParseResult struct replaces old ASTNode* + DynArray* signature for cleaner public API"
  - "Error array arena-allocated in ParseResult (no caller cleanup needed beyond arena destroy)"
  - "format_parse_error takes full source string and walks to Nth line (no internal state dependency)"
  - "ast_to_string returns malloc'd copy so caller can free independently of StringBuffer"

patterns-established:
  - "ParseResult: standard return type for parse() with program + error info"
  - "format_parse_error: Rust-style diagnostic format matching format_lex_error output"
  - "ast_print: recursive S-expression printer using StringBuffer for all node types"
  - "ast_to_string: convenience wrapper that returns owned string for test assertions"

requirements-completed: [COMP-02]

# Metrics
duration: 9min
completed: 2026-02-25
---

# Phase 2 Plan 3: Parse Entry Point, Error Formatting, AST Printer, and Integration Tests Summary

**ParseResult-based parse() API with Rust-style error diagnostics, S-expression AST printer, and 13 integration tests verifying complete Pepper programs including FizzBuzz**

## Performance

- **Duration:** 9 min
- **Started:** 2026-02-24T17:54:28Z
- **Completed:** 2026-02-24T18:03:21Z
- **Tasks:** 2
- **Files modified:** 7

## Accomplishments
- ParseResult struct providing clean public API: program root, had_error flag, error count, and arena-allocated error array -- downstream phases call parse() and get everything in one return value
- format_parse_error() producing Rust-style diagnostic output (error: message, --> line N, column C, source line with caret) matching the lexer's format_lex_error pattern
- Complete ast_print() S-expression printer covering all 22 AST node types with StringBuffer output, plus ast_to_string() convenience function
- 13 integration tests covering: empty program, single/multiple declarations, function definitions, sniff/esniff/else chains, nested blocks (fn > loop > if), FizzBuzz from PROJECT.md, error recovery with partial AST, error formatting verification, breed definitions, AST printer output validation
- FizzBuzz example from PROJECT.md parses without errors and produces correct AST structure (fn_def + call expression)

## Task Commits

Each task was committed atomically:

1. **Task 1: parse() entry point and error formatting** - `c2cef36` (feat)
2. **Task 2: AST debug printer and integration tests** - `ff9279c` (feat)

## Files Created/Modified
- `src/parser/parser.h` - Added ParseResult struct, updated parse() signature, added format_parse_error() declaration
- `src/parser/parser.c` - Updated parse() to return ParseResult with arena-allocated errors, implemented format_parse_error() with Rust-style diagnostics
- `src/parser/ast.h` - Added ast_print() and ast_to_string() declarations, included strings.h
- `src/parser/ast.c` - Full S-expression printer implementation for all 22 node types using StringBuffer
- `tests/test_parser_integration.c` - 13 integration tests (empty program, variable decl, multi-statement, function def, sniff/esniff/else, nested blocks, FizzBuzz, error recovery, error formatting, breed def, AST printer tests)
- `tests/test_parser_stmt.c` - Updated error cap test to use new ParseResult API
- `tests/CMakeLists.txt` - Added test_parser_integration target

## Decisions Made
- ParseResult struct replaces old `ASTNode* parse(..., DynArray* errors)` signature for a cleaner API -- callers get everything in one return value without managing separate DynArrays
- Error array is arena-allocated in ParseResult (errors live as long as the arena, no separate free needed)
- format_parse_error takes the full source string and walks to the Nth line using error->line -- simple approach with no dependency on internal parser state
- ast_to_string returns a malloc'd copy of the StringBuffer content so caller can free independently

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Updated existing test for new parse() signature**
- **Found during:** Task 1
- **Issue:** test_error_count_caps_at_ten in test_parser_stmt.c used old parse() signature (ASTNode* with DynArray* errors)
- **Fix:** Updated to use new ParseResult return value and check result.error_count
- **Files modified:** tests/test_parser_stmt.c
- **Verification:** test_parser_stmt passes with updated API
- **Committed in:** c2cef36 (Task 1 commit)

---

**Total deviations:** 1 auto-fixed (1 bug)
**Impact on plan:** Necessary API migration for existing test. No scope creep.

## Issues Encountered
None

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- Phase 2 (Parser & AST) is now complete: all 3 plans delivered
- parse() returns ParseResult with full program AST, error info, and diagnostic formatting
- AST debug printer enables readable output for debugging in future phases
- All 10 test suites pass (68+ tests total across lexer, parser expression, statement, and integration tests)
- Ready for Phase 3: Type Checker (will call parse() and walk the AST)

## Self-Check: PASSED

- tests/test_parser_integration.c: FOUND
- src/parser/ast.h: FOUND (includes ast_print declaration)
- src/parser/ast.c: FOUND (268 lines)
- src/parser/parser.h: FOUND (includes ParseResult struct)
- src/parser/parser.c: FOUND (includes format_parse_error)
- Commit c2cef36 (Task 1): FOUND
- Commit ff9279c (Task 2): FOUND
- All 10 test suites pass (3 parser + 7 lexer/infra)

---
*Phase: 02-parser-ast*
*Completed: 2026-02-25*
