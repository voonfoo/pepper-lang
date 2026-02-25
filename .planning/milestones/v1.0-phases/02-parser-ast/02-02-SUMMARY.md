---
phase: 02-parser-ast
plan: 02
subsystem: parser
tags: [statement-parsing, error-recovery, fstring, block-parsing, control-flow, declarations]

# Dependency graph
requires:
  - phase: 02-parser-ast
    provides: "Pratt expression parser, AST node types, parser infrastructure (advance/consume/match/check)"
provides:
  - "Complete statement parsing: let/mut, assignment, expression statements, blocks"
  - "Control flow parsing: sniff/esniff/else, loop-range, loop-while, sit/stay/fetch"
  - "Definition parsing: fn with typed params and return type, breed with members"
  - "F-string interpolation parsing via sub-lexer/sub-parser approach"
  - "Panic-mode error recovery synchronizing at NEWLINE/DEDENT/keywords"
  - "parse_statement_standalone() test helper for single-statement parsing"
  - "parse() entry point producing NODE_PROGRAM with full error reporting"
affects: [02-parser-ast, 03-type-checker, 04-bytecode-compiler]

# Tech tracking
tech-stack:
  added: []
  patterns: [block-parsing-indent-dedent, panic-mode-error-recovery, sub-lexer-fstring-parsing, colon-disambiguation]

key-files:
  created:
    - tests/test_parser_stmt.c
  modified:
    - src/parser/parser.c
    - src/parser/parser.h
    - tests/CMakeLists.txt

key-decisions:
  - "loop while uses identifier text check (no TOKEN_WHILE in lexer); 'while' parsed as identifier"
  - "loop-range extracts start/end from NODE_BINARY(..) range expression parsed by Pratt parser"
  - "F-string interpolation uses sub-Lexer + sub-Parser to parse embedded expressions"
  - "Function return type disambiguation: colon after ) followed by type keyword means return type; followed by NEWLINE means block start"
  - "Breed body reuses parse_block(); block stmts become breed members directly"
  - "consume_newline tolerates EOF/DEDENT as implicit statement terminators"
  - "parse() implemented early (plan said Plan 03) to support error cap testing"

patterns-established:
  - "consume_newline: statement terminator that tolerates EOF/DEDENT"
  - "skip_newlines: skip NEWLINE tokens between statements in blocks"
  - "parse_type_annotation: handles int/float/str/bool/identifier and array [type] syntax"
  - "parse_declaration: top-level dispatch on token type to specific statement parsers"
  - "synchronize: panic-mode recovery at NEWLINE/DEDENT boundaries or statement-starting keywords"
  - "check_identifier: compare current token text for non-keyword identifiers like 'while'"

requirements-completed: [COMP-02]

# Metrics
duration: 5min
completed: 2026-02-25
---

# Phase 2 Plan 2: Statement and Declaration Parsing with Error Recovery Summary

**All Pepper statement types (let/mut, assignment, sniff/esniff/else, loop-range/while, fn, breed, sit/stay/fetch) with INDENT/DEDENT blocks, f-string interpolation parsing, and panic-mode error recovery capping at 10 errors**

## Performance

- **Duration:** 5 min
- **Started:** 2026-02-24T17:46:11Z
- **Completed:** 2026-02-24T17:51:12Z
- **Tasks:** 2 (TDD RED + GREEN; no refactoring needed)
- **Files modified:** 4

## Accomplishments
- Complete statement parsing for all Pepper statement types: variable declarations (let/mut with optional type annotation and initializer), assignment, expression statements, blocks (INDENT/DEDENT), sniff/esniff/else chains, loop-range, loop-while, break (sit), continue (stay), return (fetch), function definitions with typed parameters and return type, breed definitions
- F-string interpolation parsing using sub-lexer/sub-parser approach to parse embedded `{expr}` expressions
- Panic-mode error recovery that synchronizes at NEWLINE/DEDENT/keyword boundaries, suppresses cascading errors, and caps at ~10 errors
- parse() public entry point producing NODE_PROGRAM (implemented early for error cap testing)
- 24 test cases covering all statement types, error recovery, and multi-statement blocks

## Task Commits

Each task was committed atomically:

1. **TDD RED: Failing tests for statement parsing** - `997f784` (test)
2. **TDD GREEN: Implement all statement parsers** - `d3a5f63` (feat)

_No refactoring commit needed -- code was clean from the start._

## Files Created/Modified
- `tests/test_parser_stmt.c` - 24 test cases for statement/declaration parsing, f-strings, error recovery
- `src/parser/parser.c` - Statement parsing functions, block parsing, error recovery, f-string parsing, parse() entry point (381 -> 1036 lines)
- `src/parser/parser.h` - Added parse_statement_standalone() declaration
- `tests/CMakeLists.txt` - Added test_parser_stmt target

## Decisions Made
- `loop while` uses identifier text comparison instead of a dedicated TOKEN_WHILE token type, since "while" is not a standalone keyword in Pepper's lexer (it only appears after `loop`)
- Loop-range parsing relies on the Pratt parser producing a NODE_BINARY with TOKEN_DOT_DOT operator, then extracts left/right as start/end -- clean reuse of expression infrastructure
- F-string parsing creates a sub-Lexer and sub-Parser for each `{expr}` interpolation, reusing the full expression parser for arbitrary expression complexity
- Function return type colon disambiguation: after `)`, if `:` is followed by a type keyword/identifier (not NEWLINE/INDENT/EOF), parse as return type annotation then expect second `:` for block start
- Breed body parsing reuses parse_block() directly; the block's statements become the breed's members
- consume_newline() tolerates EOF and DEDENT as implicit statement terminators (last statement in block may not have trailing newline)
- parse() was implemented in this plan (plan specified Plan 03) to enable the error-count-cap test

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] No TOKEN_WHILE in lexer**
- **Found during:** Task 2 (GREEN implementation)
- **Issue:** Plan referenced TOKEN_WHILE but the lexer has no such token; "while" after "loop" is scanned as TOKEN_IDENTIFIER
- **Fix:** Added check_identifier() helper that compares current token text against "while" string
- **Files modified:** src/parser/parser.c
- **Verification:** test_loop_while passes correctly
- **Committed in:** d3a5f63 (Task 2 commit)

**2. [Rule 2 - Missing Critical] parse() entry point implemented early**
- **Found during:** Task 2 (GREEN implementation)
- **Issue:** The error cap test (test_error_count_caps_at_ten) needed parse() to parse multiple statements, but plan said parse() would be in Plan 03
- **Fix:** Implemented parse() with full program parsing (skip newlines, parse declarations, synchronize on errors, copy to arena, return NODE_PROGRAM)
- **Files modified:** src/parser/parser.c
- **Verification:** test_error_count_caps_at_ten passes, parse() produces correct NODE_PROGRAM
- **Committed in:** d3a5f63 (Task 2 commit)

---

**Total deviations:** 2 auto-fixed (1 blocking, 1 missing critical)
**Impact on plan:** Both fixes necessary for correctness. parse() implementation is minimal and will be extended in Plan 03. No scope creep.

## Issues Encountered
None

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- All statement types parse correctly and are tested
- parse() entry point is functional (will be extended with AST debug printer in Plan 03)
- Error recovery works and caps at ~10 errors
- Ready for Plan 03: top-level parse() refinement, AST debug printer, and integration tests

## Self-Check: PASSED

- tests/test_parser_stmt.c: FOUND
- src/parser/parser.c: FOUND (1036 lines)
- Commit 997f784 (test RED): FOUND
- Commit d3a5f63 (feat GREEN): FOUND
- All 9 test suites pass (24 statement tests + 31 expression tests + 7 lexer/infra suites)

---
*Phase: 02-parser-ast*
*Completed: 2026-02-25*
