---
phase: 15-compiler-repl-globals-emission
plan: 02
subsystem: compiler
tags: [repl, globals, bytecode, fn-def, breed-def, retrieve, OP_DEFINE_GLOBAL]

# Dependency graph
requires:
  - phase: 15-compiler-repl-globals-emission
    plan: 01
    provides: CompilerGlobals, stage_pending_global, find_global_any, repl_globals pointer, compile_repl_persistent
provides:
  - REPL-mode emit_fn_def with OP_DEFINE_GLOBAL and repl_globals propagation to child compiler
  - REPL-mode emit_breed_def with OP_GET_LOCAL + OP_DEFINE_GLOBAL and repl_globals propagation to method child compilers
  - REPL-mode emit_retrieve with reverse-order OP_DEFINE_GLOBAL for correct stack-to-name mapping
  - Compile-time breed parent resolution against CompilerGlobals in REPL mode
affects: [15-03-PLAN, 16-persistent-type-checker]

# Tech tracking
tech-stack:
  added: []
  patterns: [repl-globals-propagation, reverse-stack-pop-emission, breed-dual-local-global]

key-files:
  created: []
  modified:
    - src/compiler/compiler.c

key-decisions:
  - "emit_fn_def child compiler gets repl_globals so function bodies can read REPL globals"
  - "emit_breed_def keeps add_local for method resolution AND emits OP_DEFINE_GLOBAL at end (dual local+global)"
  - "emit_retrieve uses reverse-order OP_DEFINE_GLOBAL to match LIFO stack pop order with name array"
  - "Breed parent resolution in REPL mode validated against CompilerGlobals with compile-time error on unknown parent"

patterns-established:
  - "repl_globals propagation: child.repl_globals = c->repl_globals after init_compiler for all child compilers"
  - "Dual local+global pattern: add_local for resolve_local, then OP_GET_LOCAL + OP_DEFINE_GLOBAL for persistence"
  - "Reverse-order emission: when OP_DEFINE_GLOBAL pops from stack, emit in reverse to match push order"

requirements-completed: [STATE-02, STATE-03, STATE-04, PARITY-02]

# Metrics
duration: 2min
completed: 2026-02-27
---

# Phase 15 Plan 02: REPL Globals Emission for fn/breed/retrieve Summary

**REPL-mode branches in emit_fn_def, emit_breed_def, and emit_retrieve emitting OP_DEFINE_GLOBAL with child compiler repl_globals propagation and reverse-order import handling**

## Performance

- **Duration:** 2 min
- **Started:** 2026-02-27T03:45:22Z
- **Completed:** 2026-02-27T03:46:54Z
- **Tasks:** 1
- **Files modified:** 1

## Accomplishments
- emit_fn_def emits OP_DEFINE_GLOBAL (immutable) at top level in REPL mode instead of add_local
- emit_breed_def keeps add_local for method resolution, then emits OP_GET_LOCAL + OP_DEFINE_GLOBAL at end in REPL mode
- emit_retrieve emits OP_DEFINE_GLOBAL per imported name in reverse stack order in REPL mode
- repl_globals propagated to child compilers in emit_fn_def and emit_breed_def (enables function/method bodies to read REPL globals)
- Breed parent resolution checked against CompilerGlobals in REPL mode with compile-time error on unknown parent
- All 17 existing tests pass unchanged (zero regressions)

## Task Commits

Each task was committed atomically:

1. **Task 1: Add REPL-mode branches to emit_fn_def, emit_breed_def, and emit_retrieve** - `ce98bb8` (feat)

## Files Created/Modified
- `src/compiler/compiler.c` - REPL-mode branches in emit_fn_def (OP_DEFINE_GLOBAL + child repl_globals), emit_breed_def (dual local+global + method child repl_globals + parent resolution), emit_retrieve (reverse-order OP_DEFINE_GLOBAL)

## Decisions Made
- emit_fn_def child compiler gets repl_globals so function bodies can read previously-defined REPL globals via emit_identifier's REPL branch
- emit_breed_def uses dual local+global pattern: add_local stays for method resolution (child compilers use resolve_local/resolve_upvalue), then OP_GET_LOCAL + OP_DEFINE_GLOBAL copies the breed into globals for cross-input persistence
- emit_retrieve uses reverse-order loop (N-1..0) for OP_DEFINE_GLOBAL since OP_IMPORT pushes values in order [name0..nameN-1] and OP_DEFINE_GLOBAL pops from top (LIFO)
- Breed parent resolution in REPL mode validated against CompilerGlobals with compile-time error for unknown parent breeds; script mode fallback preserved unchanged

## Deviations from Plan

None - plan executed exactly as written.

## Issues Encountered
None

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- All three declaration types (fn, breed, retrieve) now emit REPL globals correctly
- Ready for Plan 03 (REPL integration tests) which will exercise these emission paths end-to-end
- Child compiler repl_globals propagation enables function/method bodies to reference cross-input state

## Self-Check: PASSED

All files exist, all commits verified.

---
*Phase: 15-compiler-repl-globals-emission*
*Completed: 2026-02-27*
