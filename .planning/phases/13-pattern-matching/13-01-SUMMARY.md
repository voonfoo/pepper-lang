---
phase: 13-pattern-matching
plan: 01
subsystem: compiler
tags: [pattern-matching, lexer, parser, checker, dig, bone, ast]

# Dependency graph
requires:
  - phase: 12-breed-inheritance
    provides: BreedInfo parent chain for unreachable type detection
provides:
  - TOKEN_DIG and TOKEN_BONE lexer keywords
  - NODE_DIG AST node with BonePatternKind enum and parallel-array dig_stmt
  - parse_dig handling all bone arm variants (value, multi-value, type, type-binding, binding, guarded-binding, wildcard)
  - check_dig with pattern-kind enforcement, duplicate detection, unreachable type detection, binding/guard validation
affects: [13-02-compiler-vm, pattern-matching]

# Tech tracking
tech-stack:
  added: []
  patterns: [parallel-array AST storage for bone arms, contextual keyword parsing (is/as/when)]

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

key-decisions:
  - "Lexer trie restructured for 'b' (bool/bone) and 'd' (dict/dig) disambiguation using third-character dispatch"
  - "BonePatternKind enum with parallel arrays in dig_stmt (not separate struct per arm) for consistency with existing AST patterns"
  - "Contextual keywords (is, as, when) remain TOKEN_IDENTIFIER in lexer -- only recognized in bone arm parsing context"
  - "Type matching in bone is patterns validates against TOKEN_*_TYPE for primitives and breeds table for user types"
  - "Unreachable type detection walks BreedInfo parent chain to find ancestor matches in earlier arms"

patterns-established:
  - "Contextual keyword pattern: check_identifier(p, 'keyword') for non-reserved words that have special meaning in specific syntax contexts"
  - "DynArray-to-arena copy pattern for variable-count bone arms (same as parse_breed member collection)"

requirements-completed: [PMTCH-01, PMTCH-02, PMTCH-03, PMTCH-04, PMTCH-05, PMTCH-06]

# Metrics
duration: 6min
completed: 2026-02-26
---

# Phase 13 Plan 01: Pattern Matching Lexer/Parser/Checker Summary

**dig/bone pattern matching with 7 bone arm variants, parallel-array AST, and comprehensive checker validation (kind enforcement, duplicate/unreachable detection, immutable bindings)**

## Performance

- **Duration:** 6 min
- **Started:** 2026-02-26T08:38:02Z
- **Completed:** 2026-02-26T08:44:01Z
- **Tasks:** 2
- **Files modified:** 7

## Accomplishments
- Added TOKEN_DIG and TOKEN_BONE keywords with trie restructuring for bool/bone and dict/dig disambiguation
- Implemented parse_dig handling all 7 bone arm variants: value, multi-value, type, type-with-binding, binding, binding-with-guard, wildcard
- Implemented check_dig with full pattern matching validation: one-kind-per-dig enforcement, duplicate value detection (across arms and within multi-value), unreachable breed type detection, immutable binding registration, bool guard validation

## Task Commits

Each task was committed atomically:

1. **Task 1: Add TOKEN_DIG/TOKEN_BONE keywords, NODE_DIG AST node, implement parse_dig** - `c77724a` (feat)
2. **Task 2: Implement check_dig with pattern-kind enforcement, duplicate/unreachable detection, binding/guard validation** - `40cbf0c` (feat)

## Files Created/Modified
- `src/lexer/token.h` - Added TOKEN_DIG and TOKEN_BONE to TokenType enum
- `src/lexer/token.c` - Added "dig" and "bone" to token_names array
- `src/lexer/lexer.c` - Restructured 'b' and 'd' trie branches for new keywords
- `src/parser/ast.h` - Added NODE_DIG, BonePatternKind enum, dig_stmt union member with parallel arrays
- `src/parser/ast.c` - Added NODE_DIG case to AST printer with all bone arm variants
- `src/parser/parser.c` - Implemented parse_dig with all arm parsing, added to synchronize and parse_declaration
- `src/checker/checker.c` - Implemented check_dig with all validation rules

## Decisions Made
- Lexer trie restructured using third-character dispatch for 'b' -> 'bo' -> 'oo' (bool) / 'on' (bone) and 'd' -> 'di' -> 'ic' (dict) / 'ig' (dig)
- Contextual keywords (is, as, when) stay as TOKEN_IDENTIFIER -- only recognized via check_identifier() in bone arm context, preserving backward compatibility
- BonePatternKind uses parallel arrays (not separate arm struct) matching existing AST patterns (if_stmt esniff arrays, breed_def members)
- Type validation in bone is patterns checks TOKEN_*_TYPE tokens for primitives and breeds table for user-defined types
- Duplicate detection uses token text comparison for literals and operand comparison for negated numbers

## Deviations from Plan

None - plan executed exactly as written.

## Issues Encountered
None

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- All lexer, parser, and checker infrastructure for dig/bone is complete
- Plan 13-02 can now implement compiler bytecode emission and VM execution
- check_dig validates all pattern rules so compiler can focus on jump/comparison opcodes

## Self-Check: PASSED

All 7 modified files verified on disk. Both task commits (c77724a, 40cbf0c) verified in git log. All 17 tests pass.

---
*Phase: 13-pattern-matching*
*Completed: 2026-02-26*
