---
phase: 12-breed-inheritance
plan: 01
subsystem: compiler
tags: [inheritance, breeds, type-checker, lexer, parser, extends, override, super]

# Dependency graph
requires:
  - phase: 08-default-params
    provides: "Default parameter filling for breed constructors"
provides:
  - "TOKEN_EXTENDS, TOKEN_OVERRIDE, TOKEN_SUPER keywords in lexer"
  - "Extended breed_def AST with parent_name and has_parent"
  - "Extended fn_def AST with is_override flag"
  - "BreedInfo with parent pointer and merged field arrays"
  - "types_assignable function for subtype assignment"
  - "Override validation, super call validation, cycle detection, field shadowing checks"
  - "Inherited method signature propagation in functions table"
affects: [12-breed-inheritance]

# Tech tracking
tech-stack:
  added: []
  patterns:
    - "types_assignable for subtype checks (separate from types_equal for exact match)"
    - "BreedInfo parent chain for inheritance hierarchy traversal"
    - "Inherited method signature copy with child prefix in functions table"

key-files:
  created: []
  modified:
    - "src/lexer/token.h"
    - "src/lexer/token.c"
    - "src/lexer/lexer.c"
    - "src/parser/ast.h"
    - "src/parser/ast.c"
    - "src/parser/parser.c"
    - "src/checker/checker.c"

key-decisions:
  - "types_assignable walks full parent chain for breed subtype assignment; types_equal unchanged for override signature matching"
  - "BreedInfo merges parent fields first then child fields; inherited method signatures copied to child prefix in functions table"
  - "super resolves to parent breed type in check_identifier; super.method() validated in check_call before general method dispatch"

patterns-established:
  - "types_assignable(target, source, breeds): used in var_decl, assign, call, method_call, and breed constructor contexts"
  - "Parent chain walk pattern: BreedInfo* cursor = bi->parent; while (cursor != NULL) for cycle detection, override lookup, subtype check"

requirements-completed: [INHR-01, INHR-02, INHR-03, INHR-04, INHR-05, INHR-06, INHR-07]

# Metrics
duration: 1min
completed: 2026-02-26
---

# Phase 12 Plan 01: Breed Inheritance Checker Infrastructure Summary

**Three new keywords (extends/override/super), extended AST nodes for inheritance, and full checker validation: parent resolution, cycle detection, field merging, override/super validation, and types_assignable for subtype assignment**

## Performance

- **Duration:** 1 min
- **Started:** 2026-02-26T07:09:45Z
- **Completed:** 2026-02-26T07:11:06Z
- **Tasks:** 2
- **Files modified:** 7

## Accomplishments
- Added TOKEN_EXTENDS, TOKEN_OVERRIDE, TOKEN_SUPER keywords to lexer with restructured trie branches for 'o' (or/override) and 's' (super)
- Extended breed_def AST with parent_name Token and has_parent bool; extended fn_def AST with is_override bool
- Parser handles `breed Dog extends Animal:`, `override trick speak():`, and `super.method()` syntax
- Checker implements full inheritance validation: parent resolution, cycle detection, field shadowing prevention, field merging (parent first), override signature matching, super call validation, and inherited method signature propagation
- Added types_assignable function for breed subtype assignment, used in var_decl, assign, call, method_call, and constructor contexts

## Task Commits

Each task was committed atomically:

1. **Task 1: Add three new keywords and extend AST nodes** - `65ae327` (feat)
2. **Task 2: Implement full checker infrastructure** - `2ca2f22` (feat)

**Plan metadata:** (pending)

## Files Created/Modified
- `src/lexer/token.h` - Added TOKEN_EXTENDS, TOKEN_OVERRIDE, TOKEN_SUPER to TokenType enum
- `src/lexer/token.c` - Added keyword names for new tokens
- `src/lexer/lexer.c` - Added trie entries; restructured 'o' branch for or/override disambiguation
- `src/parser/ast.h` - Extended breed_def with parent_name/has_parent; fn_def with is_override
- `src/parser/ast.c` - Updated AST printer for extends and override display
- `src/parser/parser.c` - Parse extends clause, override prefix, and super as identifier
- `src/checker/checker.c` - BreedInfo parent/merge, types_assignable, register_breed parent resolution/cycles/field merge, check_breed_def override/super validation, super call handling in check_call

## Decisions Made
- types_assignable is a separate function from types_equal -- types_equal stays exact for override signature matching and container element checks
- BreedInfo uses `struct BreedInfo` (named) instead of anonymous typedef for self-referential parent pointer
- Inherited method signatures are shallow-copied to child prefix in functions table, enabling check_method_call to find inherited methods via "ChildName.methodName" lookup
- super in check_identifier returns parent breed type for proper member resolution chain
- Super call validation placed early in check_call before general method dispatch

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Renamed shadowed variable 'param' in register_breed method registration**
- **Found during:** Task 2 (register_breed)
- **Issue:** Local variable `param` in method registration loop shadowed the outer scope `param` struct member name
- **Fix:** Renamed to `param_node` to avoid shadowing
- **Files modified:** src/checker/checker.c
- **Verification:** Clean build with no warnings
- **Committed in:** 2ca2f22 (Task 2 commit)

---

**Total deviations:** 1 auto-fixed (1 bug)
**Impact on plan:** Minor variable rename for correctness. No scope creep.

## Issues Encountered
None

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- Checker fully validates breed inheritance hierarchies
- Plan 12-02 can now implement compiler copy-down method tables and VM OP_SUPER_INVOKE opcode
- All 17 existing tests pass with zero regressions

## Self-Check: PASSED

- All 7 modified source files exist on disk
- Commit 65ae327 (Task 1) verified in git log
- Commit 2ca2f22 (Task 2) verified in git log
- 12-01-SUMMARY.md created successfully

---
*Phase: 12-breed-inheritance*
*Completed: 2026-02-26*
