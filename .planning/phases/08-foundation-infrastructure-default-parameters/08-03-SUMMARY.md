---
phase: 08-foundation-infrastructure-default-parameters
plan: 03
subsystem: language
tags: [default-parameters, parser, checker, compiler, named-args, breed-methods]

# Dependency graph
requires:
  - phase: 08-01
    provides: value hashing, ValueTable, value_retain/value_release, type_name_full
  - phase: 08-02
    provides: OP_INVOKE switch dispatch, method chaining
provides:
  - Default parameter support for fn and breed trick definitions
  - Call-site default filling in compiler (OP_CALL arg_count == arity invariant preserved)
  - Named argument + default parameter combination
  - Default value type mismatch detection at compile time
  - Non-default after default parameter rejection at parse time
affects: [09-collection-types-dicts, 10-collection-types-sets]

# Tech tracking
tech-stack:
  added: []
  patterns:
    - "Parallel defaults[] array in fn_def AST node for literal default values"
    - "FunctionDefaults registry in compiler for call-site default filling"
    - "Slot-based argument assembly: positional first, named by match, defaults for empty slots"

key-files:
  created: []
  modified:
    - src/parser/ast.h
    - src/parser/parser.c
    - src/checker/checker.c
    - src/compiler/compiler.c
    - tests/test_integration.c

key-decisions:
  - "Default type validation deferred to Pass 2 (check_fn_def/check_breed_def) since check_node not forward-declared during Pass 1 registration"
  - "Method defaults looked up by suffix match on '.methodName' key since compiler lacks type info for receiver"
  - "FunctionDefaultsInfo linked list registry with owns_name flag for proper memory management of breed method composite keys"

patterns-established:
  - "Default parameters: parallel defaults[] array in AST, FunctionSignature.required_param_count in checker, FunctionDefaults registry in compiler"
  - "Call-site filling: compiler emits missing default literals so OP_CALL arg_count always equals fn arity"

requirements-completed: [DPARM-01, DPARM-02, DPARM-03, DPARM-04, DPARM-05]

# Metrics
duration: 9min
completed: 2026-02-26
---

# Phase 8 Plan 03: Default Parameters Summary

**Full default parameter pipeline: parser (literal defaults with ordering enforcement), checker (type validation + arg count range), compiler (call-site filling preserving OP_CALL invariant) for functions and breed methods**

## Performance

- **Duration:** 9 min
- **Started:** 2026-02-26T00:49:15Z
- **Completed:** 2026-02-26T00:58:35Z
- **Tasks:** 2
- **Files modified:** 5

## Accomplishments
- Extended AST fn_def with parallel defaults[] array; parser enforces literal-only defaults and non-default-after-default ordering
- Checker validates default value types at compile time and accepts argument count range (required..total) for functions and breed methods
- Compiler fills missing arguments with default literals at call sites, maintaining OP_CALL arg_count == arity invariant
- Named arguments work with defaults: positional args fill left-to-right, named args match by parameter name, empty slots get defaults
- Breed methods (tricks) support default parameters with full type checking and call-site filling via OP_INVOKE
- Added 7 new integration tests covering basic usage, override, multiple defaults, named args, type errors, ordering errors, and breed methods

## Task Commits

Each task was committed atomically:

1. **Task 1: Extend AST and parser for default parameters** - `3b07bad` (feat)
2. **Task 2: Extend checker and compiler for default parameter semantics** - `ef63bb7` (feat)

## Files Created/Modified
- `src/parser/ast.h` - Added defaults[] parallel array and default_count to fn_def struct
- `src/parser/parser.c` - Extended parse_fn and parse_trick with default value parsing, seen_default enforcement, literal-only validation
- `src/checker/checker.c` - Added required_param_count and has_default to FunctionSignature; range-based arg count checking; default type validation in check_fn_def and check_breed_def
- `src/compiler/compiler.c` - Added FunctionDefaultsInfo registry; call-site default filling in emit_call and emit_invoke; method defaults lookup by suffix match
- `tests/test_integration.c` - 7 new tests: test_default_param_basic, _override, _multiple, _named, _type_error, _ordering_error, _breed_method

## Decisions Made
- Default type validation placed in Pass 2 (check_fn_def/check_breed_def) rather than Pass 1 (register_function_signature) because check_node is not yet forward-declared during registration -- this matches the existing two-pass architecture
- Method defaults keyed as "BreedName.methodName" and looked up by suffix match on ".methodName" since the compiler doesn't have receiver type info at compile time
- FunctionDefaultsInfo uses an owns_name flag to track whether the name string was malloc'd (breed method composite keys) vs pointing to source code (standalone function names)

## Deviations from Plan

None - plan executed exactly as written.

## Issues Encountered
None.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- Default parameters are fully functional for both standalone functions and breed methods
- Named arguments integrate correctly with defaults for flexible API patterns
- All 17 test suites pass (with 7 new default parameter tests)
- Phase 8 is complete: infrastructure (hashing, ValueTable, value lifetime), OP_INVOKE refactor, and default parameters all delivered

## Self-Check: PASSED

- FOUND: src/parser/ast.h
- FOUND: src/parser/parser.c
- FOUND: src/checker/checker.c
- FOUND: src/compiler/compiler.c
- FOUND: tests/test_integration.c
- FOUND: 3b07bad (Task 1 commit)
- FOUND: ef63bb7 (Task 2 commit)
- FOUND: defaults in ast.h (2 occurrences)
- FOUND: seen_default in parser.c (6 occurrences)
- FOUND: required_param_count in checker.c (7 occurrences)
- FOUND: FunctionDefaultsInfo in compiler.c (13 occurrences)
- FOUND: test_default_param in test_integration.c (14 occurrences)

---
*Phase: 08-foundation-infrastructure-default-parameters*
*Completed: 2026-02-26*
