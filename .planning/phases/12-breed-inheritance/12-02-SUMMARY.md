---
phase: 12-breed-inheritance
plan: 02
subsystem: compiler
tags: [inheritance, breeds, compiler, vm, opcodes, copy-down, super, polymorphism]

# Dependency graph
requires:
  - phase: 12-breed-inheritance
    provides: "Plan 12-01: lexer keywords, parser AST extensions, checker validation for inheritance"
  - phase: 08-default-params
    provides: "Default parameter filling for breed constructors and method calls"
provides:
  - "OP_INHERIT opcode for copy-down method dispatch at class creation time"
  - "OP_SUPER_INVOKE opcode for parent method invocation"
  - "ObjClass.superclass pointer with reference counting"
  - "Merged field emission (parent fields first, then child) in OP_CLASS"
  - "super.method() compilation to OP_GET_LOCAL 0 + args + OP_SUPER_INVOKE"
  - "Inherited method defaults copied to child prefix in defaults registry"
  - "Full end-to-end breed inheritance: extends, override, super, polymorphic dispatch"
affects: []

# Tech tracking
tech-stack:
  added: []
  patterns:
    - "OP_INHERIT copy-down: emit after OP_CLASS, before child OP_METHOD calls -- parent methods copied, then child overrides replace"
    - "OP_SUPER_INVOKE mirrors OP_INVOKE but looks up in superclass->methods table"
    - "Merged field arrays in breed_registry enable named-arg reordering for inherited fields"
    - "copy_inherited_defaults propagates parent method defaults to child prefix for call-site filling"

key-files:
  created: []
  modified:
    - "src/compiler/opcode.h"
    - "src/debug/debug.c"
    - "src/vm/object.h"
    - "src/vm/object.c"
    - "src/vm/vm.c"
    - "src/compiler/compiler.c"

key-decisions:
  - "OP_INHERIT is a simple opcode (no operands) -- reads parent and child from stack, copies parent methods into child table"
  - "Stack layout for OP_INHERIT: [child_class, parent_class(top)] -- pops parent, leaves child"
  - "ObjClass uses named struct (struct ObjClass) for self-referential superclass pointer"
  - "Superclass reference counted: obj_retain on set, obj_release in obj_free before freeing methods table"
  - "copy_inherited_defaults iterates fn_defaults_registry for parent-prefixed entries and registers under child prefix"

patterns-established:
  - "Breed inheritance emission order: OP_CLASS -> push parent -> OP_INHERIT -> add_local -> OP_CLOSURE+OP_METHOD for each trick"
  - "Super call compilation: detect super identifier in NODE_MEMBER callee, emit OP_GET_LOCAL 0 for receiver, OP_SUPER_INVOKE for dispatch"

requirements-completed: [INHR-01, INHR-02, INHR-03, INHR-04, INHR-05]

# Metrics
duration: 10min
completed: 2026-02-26
---

# Phase 12 Plan 02: Breed Inheritance Compiler/VM Summary

**OP_INHERIT copy-down method dispatch, OP_SUPER_INVOKE parent method calls, merged field emission for constructors, and ObjClass.superclass pointer -- full end-to-end breed inheritance working with polymorphic dispatch**

## Performance

- **Duration:** 10 min
- **Started:** 2026-02-26T07:14:56Z
- **Completed:** 2026-02-26T07:24:30Z
- **Tasks:** 2
- **Files modified:** 6

## Accomplishments
- Added OP_INHERIT and OP_SUPER_INVOKE opcodes with VM handlers for copy-down inheritance and parent method invocation
- Extended ObjClass with superclass pointer, properly reference counted (retain on set, release on free)
- Compiler emits merged field lists (parent first, then child) for OP_CLASS and breed_registry, enabling named-arg reordering for inherited fields
- Super call compilation detects `super.method()` pattern and emits OP_GET_LOCAL 0 + args + OP_SUPER_INVOKE
- Full end-to-end inheritance verified: basic inheritance, override, super calls, polymorphic dispatch, multi-level (3+ levels), named arguments

## Task Commits

Each task was committed atomically:

1. **Task 1: Add OP_INHERIT/OP_SUPER_INVOKE opcodes, extend ObjClass, implement VM handlers** - `cd5a9a4` (feat)
2. **Task 2: Wire inheritance through compiler -- merged fields, OP_INHERIT emission, super compilation** - `0ce25b5` (feat)

**Plan metadata:** (pending)

## Files Created/Modified
- `src/compiler/opcode.h` - Added OP_INHERIT and OP_SUPER_INVOKE to OpCode enum
- `src/debug/debug.c` - Added disassembly for OP_INHERIT (simple) and OP_SUPER_INVOKE (invoke format)
- `src/vm/object.h` - Extended ObjClass with struct ObjClass* superclass pointer
- `src/vm/object.c` - Initialize superclass=NULL in new_class; release superclass in obj_free
- `src/vm/vm.c` - OP_INHERIT handler (copy-down + superclass set); OP_SUPER_INVOKE handler (parent method dispatch)
- `src/compiler/compiler.c` - Merged field building, OP_INHERIT emission, super call detection, copy_inherited_defaults helper

## Decisions Made
- OP_INHERIT uses simple stack protocol: [child, parent(top)], pops parent, leaves child -- cleanest approach
- Superclass reference counted in obj_free (not obj_release) since class objects are long-lived
- copy_inherited_defaults shares ASTNode* default values (compile-time constants, no independent lifetimes needed)
- Super call detected by checking if NODE_MEMBER callee's object is NODE_IDENTIFIER with name "super" -- placed before general invoke path

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] Fixed -Werror=unused-parameter in copy_inherited_defaults**
- **Found during:** Task 2 (first build attempt)
- **Issue:** copy_inherited_defaults had unused `ASTNode* node` parameter from plan template
- **Fix:** Removed the unused parameter from function signature and call site
- **Files modified:** src/compiler/compiler.c
- **Verification:** Clean build with -Werror
- **Committed in:** 0ce25b5 (Task 2 commit)

---

**Total deviations:** 1 auto-fixed (1 blocking)
**Impact on plan:** Minor signature cleanup. No scope creep.

## Issues Encountered
- CMake build system on WSL2 did not detect file changes due to Windows filesystem timestamp propagation; required full rebuild via `cmake --build build` (without `--target`) to pick up changes

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- Breed inheritance is fully implemented end-to-end: lexer, parser, checker, compiler, and VM
- Phase 12 is complete -- all inheritance requirements satisfied
- Phase 13 (Pattern Matching) can proceed independently

## Self-Check: PASSED

- All 6 modified source files exist on disk
- Commit cd5a9a4 (Task 1) verified in git log
- Commit 0ce25b5 (Task 2) verified in git log
- 12-02-SUMMARY.md created successfully

---
*Phase: 12-breed-inheritance*
*Completed: 2026-02-26*
