---
phase: 02-parser-ast
plan: 01
subsystem: parser
tags: [pratt-parser, ast, expression-parsing, tagged-union, arena-allocation]

# Dependency graph
requires:
  - phase: 01-foundation-lexer
    provides: "Lexer token stream, Arena allocator, DynArray, Token types"
provides:
  - "Complete NodeType enum with all AST node types (expressions, statements, definitions, top-level)"
  - "ASTNode tagged union struct with per-kind data fields"
  - "Pratt expression parser with ParseRule table"
  - "parse_expression_standalone() test convenience function"
  - "Parser struct with token pair, error tracking, panic mode"
affects: [02-parser-ast, 03-type-checker, 04-bytecode-compiler]

# Tech tracking
tech-stack:
  added: []
  patterns: [pratt-parser, parse-rule-table, arena-allocated-ast, tagged-union-ast]

key-files:
  created:
    - src/parser/ast.h
    - src/parser/ast.c
    - src/parser/parser.h
    - src/parser/parser.c
    - tests/test_parser_expr.c
  modified:
    - src/CMakeLists.txt
    - tests/CMakeLists.txt

key-decisions:
  - "TOKEN_BARK registered as variable prefix in parse rules so bark() parses as regular call expression"
  - "Precedence enum matches CONTEXT.md locked order: OR < AND < EQUALITY < COMPARISON < RANGE < TERM < FACTOR < UNARY < CALL"
  - "All binary operators left-associative via precedence+1 in infix handler"
  - "DynArray used during parse then copied to arena for final AST storage (avoids dangling pointers)"
  - "Unary/grouping/array/call/index handlers capture line/col before parsing sub-expressions"

patterns-established:
  - "ParseRule table: static array indexed by TokenType mapping to prefix/infix/precedence"
  - "make_node helper: arena-allocates ASTNode, sets type/line/column from previous token"
  - "parse_expression_standalone: test convenience function that wraps lexer+parser init"
  - "DynArray-to-arena copy: collect items in DynArray during parse, copy to arena, free DynArray"

requirements-completed: []

# Metrics
duration: 15min
completed: 2026-02-25
---

# Phase 2 Plan 1: Pratt Expression Parser with Complete AST Summary

**Pratt expression parser with 9-level precedence table, complete AST tagged union, and 31 test cases covering all expression types**

## Performance

- **Duration:** 15 min
- **Started:** 2026-02-24T17:27:53Z
- **Completed:** 2026-02-24T17:43:15Z
- **Tasks:** 2 (TDD RED + GREEN; no refactoring needed)
- **Files modified:** 7

## Accomplishments
- Complete NodeType enum defining all 22 AST node types (expressions, statements, definitions, top-level) -- future plans won't need to modify the enum
- Pratt parser with ParseRule table covering 25 token types with correct prefix/infix handlers and precedence
- All binary operators are left-associative; all 9 precedence levels match the CONTEXT.md locked specification
- Postfix chaining (call, index, member) works correctly left-to-right: a.b(c)[d] parses as INDEX(CALL(MEMBER(a,b),[c]),d)
- 31 expression parsing tests covering: literals (int/float/string/bool), identifiers, binary arithmetic, precedence, associativity, unary, grouping, range, comparison, equality, logical operators, call/index/member, array literals, bark-as-callable, and source location tracking

## Task Commits

Each task was committed atomically:

1. **TDD RED: Failing tests** - `45ca68c` (test)
2. **TDD GREEN: Passing implementation** - `920084b` (feat)

_No refactoring commit needed -- code was clean from the start._

## Files Created/Modified
- `src/parser/ast.h` - Complete NodeType enum and ASTNode tagged union with all per-kind data structs
- `src/parser/ast.c` - AST module (make_node helper is static in parser.c for now)
- `src/parser/parser.h` - Parser struct, ParseError struct, public API declarations
- `src/parser/parser.c` - Full Pratt parser: precedence enum, ParseRule table, advance/consume/check/match helpers, prefix handlers (literal/variable/unary/grouping/array_lit), infix handlers (binary/call/index_expr/member), parse_expression core, parse_expression_standalone
- `tests/test_parser_expr.c` - 31 test cases for expression parsing
- `src/CMakeLists.txt` - Added parser/ast.c and parser/parser.c to pepper_lib
- `tests/CMakeLists.txt` - Added test_parser_expr target

## Decisions Made
- TOKEN_BARK registered as variable prefix in parse rules (not a special construct) -- this allows bark() to parse naturally as a call expression via the infix call handler
- Used designated initializers in the ParseRule table for clarity (C11/C17 feature)
- make_node is static in parser.c rather than exported from ast.c, since only the parser creates nodes
- Unary/grouping/call/index handlers capture source location before parsing sub-expressions, then manually set line/column instead of using make_node (which reads from p->previous after sub-expressions change it)

## Deviations from Plan

None - plan executed exactly as written.

## Issues Encountered
- cmake and gcc were not installed on the local machine; installed cmake and ninja via pip, and downloaded MinGW GCC 14.2.0 from winlibs. GCC 5.3 (from conda m2w64-gcc) did not support C17. Resolved by using the standalone GCC 14.2.0 build.
- ASan/UBSan not available with MinGW GCC on Windows; built in Release mode for local testing (sanitizers run in CI on Linux/macOS). This is a pre-existing limitation, not introduced by this plan.

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness
- AST node types and parser infrastructure are complete and ready for Plan 02 (statement/declaration parsing)
- The parse_expression and expression functions are static in parser.c and will be called by statement parsers in Plan 02
- The parse() public entry point is stubbed and ready for Plan 03 implementation
- All existing Phase 1 tests continue to pass (no regressions)

## Self-Check: PASSED

- All 5 created files verified present on disk
- Commit 45ca68c (test RED) verified in git log
- Commit 920084b (feat GREEN) verified in git log
- All 8 test suites pass (31 parser tests + 7 existing)

---
*Phase: 02-parser-ast*
*Completed: 2026-02-25*
