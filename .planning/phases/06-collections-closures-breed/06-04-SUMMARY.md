---
phase: 06-collections-closures-breed
plan: 04
subsystem: compiler, vm, types
tags: [breed, struct, class, named-arguments, methods, paw, trick, ObjClass, ObjInstance]

# Dependency graph
requires:
  - phase: 06-02
    provides: "Array types with ObjArray, OP_ARRAY_NEW, index operations"
  - phase: 06-03
    provides: "Closures with ObjClosure, OP_CLOSURE, upvalue capture"
provides:
  - "ObjClass and ObjInstance heap types for breed definitions and instances"
  - "TOKEN_PAW and TOKEN_TRICK keywords for breed method syntax"
  - "TYPE_BREED compound type with checker breed registry (BreedInfo)"
  - "Named-argument construction with compile-time reordering"
  - "OP_CLASS, OP_METHOD, OP_GET_PROPERTY, OP_SET_PROPERTY opcodes"
  - "Breed method dispatch via OP_INVOKE with paw (slot 0) self-reference"
affects: [phase-07, inheritance, traits, breed-methods]

# Tech tracking
tech-stack:
  added: []
  patterns: [breed-field-registry, named-arg-reorder, slot0-self-reference]

key-files:
  created: []
  modified:
    - src/lexer/token.h
    - src/lexer/lexer.c
    - src/parser/parser.c
    - src/parser/ast.h
    - src/vm/object.h
    - src/vm/object.c
    - src/vm/value.c
    - src/vm/vm.c
    - src/compiler/opcode.h
    - src/compiler/compiler.c
    - src/checker/checker.h
    - src/checker/checker.c
    - src/debug/debug.c
    - tests/test_compiler.c
    - tests/test_integration.c

key-decisions:
  - "Breed methods compiled as closures with slot 0 reserved for paw (instance), following clox this pattern"
  - "Named argument reordering done at compile time via breed field registry, VM receives args in declaration order"
  - "Instance fields stored as heap-allocated Value* in Table (not inline), enabling flexible field mutation"
  - "OP_CLASS carries inline field count and field name constant indices in bytecode stream"

patterns-established:
  - "Breed field registry: compiler maintains linked list of BreedFieldInfo for named-arg reordering"
  - "Method compilation: child compiler with paw as slot 0, method body compiled like fn_def"
  - "Instance creation: OP_CALL on ObjClass creates ObjInstance, maps positional args to named fields"
  - "Method dispatch: OP_INVOKE on IS_INSTANCE looks up klass->methods table, creates CallFrame with instance as slot 0"

requirements-completed: [DATA-03]

# Metrics
duration: 5min
completed: 2026-02-25
---

# Phase 6 Plan 4: Breeds Summary

**Breed struct types with named fields, trick methods, paw self-reference, named-argument construction, and full type checking**

## Performance

- **Duration:** 5 min
- **Started:** 2026-02-25T09:37:06Z
- **Completed:** 2026-02-25T09:42:27Z
- **Tasks:** 2
- **Files modified:** 15

## Accomplishments
- Full breed (struct) type system: definitions with named typed fields and trick methods
- Named-argument construction with compile-time reordering (`Dog(age: 3, name: "Rex")` works regardless of declaration order)
- Method dispatch with paw self-reference for instance field access in methods
- Field access (`dog.name`), field mutation (`c.value = 42`), and instance printing (`<Dog instance>`)
- Type checker validates breed construction (field names, types, completeness), field access, and method signatures
- 12 new tests (3 compiler + 9 integration) with zero regressions across all 16 test suites

## Task Commits

Each task was committed atomically:

1. **Task 1: ObjClass/ObjInstance types, breed keywords, parser updates, checker breed registry** - `5ad6147` (feat)
2. **Task 2: Breed compilation, VM execution, and integration tests** - `7734508` (feat)

## Files Created/Modified
- `src/lexer/token.h` - TOKEN_PAW and TOKEN_TRICK keyword tokens
- `src/lexer/lexer.c` - Keyword trie entries for paw and trick
- `src/parser/parser.c` - Breed field declarations, trick methods, named arguments, paw expression
- `src/parser/ast.h` - Extended NODE_CALL with optional arg_names for named arguments
- `src/vm/object.h` - ObjClass (name, methods, field_names) and ObjInstance (klass, fields) structs
- `src/vm/object.c` - new_class(), new_instance(), obj_free for OBJ_CLASS/OBJ_INSTANCE
- `src/vm/value.c` - Print/toString for breed classes and instances
- `src/vm/vm.c` - OP_CLASS, OP_METHOD, OP_GET_PROPERTY, OP_SET_PROPERTY handlers; breed construction in OP_CALL; method dispatch in OP_INVOKE
- `src/compiler/opcode.h` - OP_CLASS, OP_GET_PROPERTY, OP_SET_PROPERTY, OP_METHOD opcodes
- `src/compiler/compiler.c` - emit_breed_def, emit_get_property, breed field registry, named-arg reordering in emit_call, member assignment in emit_assign
- `src/checker/checker.h` - TYPE_BREED in PepperTypeKind, breed union member in PepperType
- `src/checker/checker.c` - BreedInfo registry, register_breed, check_breed_def, breed construction validation, paw type checking, field/method access checking
- `src/debug/debug.c` - Disassembly for OP_CLASS, OP_GET_PROPERTY, OP_SET_PROPERTY, OP_METHOD
- `tests/test_compiler.c` - 3 tests: breed def, breed construction, property access
- `tests/test_integration.c` - 9 tests: basic, named args reorder, method, method with params, field set, multiple methods, wrong field error, wrong type error, print

## Decisions Made
- Breed methods compiled as closures with slot 0 reserved for `paw` (the instance), following the clox `this` pattern. This means methods are regular closures that happen to receive the instance as their first implicit local.
- Named argument reordering handled at compile time: the compiler maintains a breed field registry and emits arguments in field-declaration order regardless of call-site order. The VM receives arguments already sorted.
- Instance fields stored as heap-allocated `Value*` in a hash table, enabling O(1) field access by name. Field names stored in ObjClass for positional mapping during construction.
- OP_CLASS instruction carries inline metadata (field count + field name constant indices) so the VM can populate ObjClass.field_names during class creation.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Fixed parse_breed_field identifier consumption**
- **Found during:** Task 1 (Parser updates)
- **Issue:** parse_breed_field expected the identifier already consumed in p->previous, but parse_breed only used check() without advance()
- **Fix:** Added advance(p) before calling parse_breed_field
- **Files modified:** src/parser/parser.c
- **Committed in:** 5ad6147

**2. [Rule 1 - Bug] Fixed unused variables in parser call() function**
- **Found during:** Task 1 (Parser updates)
- **Issue:** saved_current and saved_previous variables declared but unused in the named-argument parsing fallback path
- **Fix:** Removed unused variable declarations
- **Files modified:** src/parser/parser.c
- **Committed in:** 5ad6147

**3. [Rule 1 - Bug] Updated old breed tests to new field syntax**
- **Found during:** Task 1 (Parser updates)
- **Issue:** Existing parser tests used `let name: str` inside breed bodies but new parser expects bare `name: str` field declarations, causing infinite loops in test processes
- **Fix:** Updated test source to `name: str` syntax, changed expected node types from NODE_LET_DECL to NODE_PARAM
- **Files modified:** tests/test_parser_stmt.c, tests/test_parser_integration.c
- **Committed in:** 5ad6147

---

**Total deviations:** 3 auto-fixed (3 bug fixes)
**Impact on plan:** All auto-fixes necessary for correctness. No scope creep.

## Issues Encountered
- Hung test processes (test_parser_stmt.exe, test_parser_integration.exe) due to infinite loop caused by old breed syntax in tests. Resolved by killing processes with taskkill and updating tests.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- Phase 6 complete: all 4 plans (f-strings/methods, arrays, closures, breeds) implemented
- Breed type system provides foundation for future inheritance or trait features
- All existing features (primitives, control flow, functions, closures, arrays, f-strings) remain fully functional

## Self-Check: PASSED

- All 7 key files verified present on disk
- Commit 5ad6147 (Task 1) verified in git log
- Commit 7734508 (Task 2) verified in git log
- All 16 test suites pass (100% pass rate, 0 failures)

---
*Phase: 06-collections-closures-breed*
*Completed: 2026-02-25*
