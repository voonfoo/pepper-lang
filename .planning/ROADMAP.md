# Roadmap: Pepper

## Milestones

- ✅ **v1.0 MVP** — Phases 1-7 (shipped 2026-02-26)
- ✅ **v1.1 Language Completeness** — Phases 8-13 (shipped 2026-02-26)
- **v1.2 REPL Completeness** — Phases 14-19 (in progress)

## Phases

<details>
<summary>✅ v1.0 MVP (Phases 1-7) — SHIPPED 2026-02-26</summary>

- [x] Phase 1: Foundation & Lexer (3/3 plans) — completed 2026-02-24
- [x] Phase 2: Parser & AST (3/3 plans) — completed 2026-02-25
- [x] Phase 3: Type Checker (2/2 plans) — completed 2026-02-25
- [x] Phase 4: Bytecode Compiler & VM (4/4 plans) — completed 2026-02-25
- [x] Phase 5: Control Flow & Functions (2/2 plans) — completed 2026-02-25
- [x] Phase 6: Collections, Closures & Breed (4/4 plans) — completed 2026-02-25
- [x] Phase 7: Modules, Standard Library & Polish (5/5 plans) — completed 2026-02-25

Full details: `.planning/milestones/v1.0-ROADMAP.md`

</details>

<details>
<summary>✅ v1.1 Language Completeness (Phases 8-13) — SHIPPED 2026-02-26</summary>

- [x] Phase 8: Foundation Infrastructure + Default Parameters (4/4 plans) — completed 2026-02-26
- [x] Phase 9: Dictionaries + Sets (3/3 plans) — completed 2026-02-26
- [x] Phase 10: Tuples (2/2 plans) — completed 2026-02-26
- [x] Phase 11: Matrices (3/3 plans) — completed 2026-02-26
- [x] Phase 12: Breed Inheritance (2/2 plans) — completed 2026-02-26
- [x] Phase 13: Pattern Matching (2/2 plans) — completed 2026-02-26

Full details: `.planning/milestones/v1.1-ROADMAP.md`

</details>

### v1.2 REPL Completeness (In Progress)

**Milestone Goal:** Make the REPL a first-class execution environment that supports the full language with type checking and persistent state.

- [x] **Phase 14: VM Globals Infrastructure** - Add OP_DEFINE_GLOBAL/OP_SET_GLOBAL opcodes and VM handlers so values can persist across REPL inputs (completed 2026-02-27)
- [x] **Phase 15: Compiler REPL Globals Emission** - Teach the compiler to emit global opcodes for top-level REPL declarations, delivering cross-input state persistence (completed 2026-02-27)
- [x] **Phase 16: Persistent Type Checker** - Add CheckerState with long-lived arena so the type checker works across REPL inputs (completed 2026-03-01)
- [x] **Phase 17: Error Recovery and Script Parity** - Atomic input processing so failed inputs leave state unchanged, plus full script-mode parity (completed 2026-03-02)
- [ ] **Phase 18: Multi-line Input** - Reliable multi-line input for all block constructs via enhanced indent-depth heuristic
- [ ] **Phase 19: Redefinition and Introspection** - Variable/function redefinition and REPL introspection commands

## Phase Details

### Phase 14: VM Globals Infrastructure
**Goal**: The VM has the machinery to store and retrieve named global values that persist across vm_interpret() calls
**Depends on**: Phase 13 (v1.1 complete)
**Requirements**: None (infrastructure enabling phase — no user-facing requirements complete here alone)
**Success Criteria** (what must be TRUE):
  1. OP_DEFINE_GLOBAL and OP_GET_GLOBAL and OP_SET_GLOBAL opcodes exist and the VM dispatch loop handles them correctly
  2. A global defined via OP_DEFINE_GLOBAL survives across separate vm_interpret() calls (verifiable via unit test)
  3. The disassembler in debug.c prints human-readable output for the new global opcodes
  4. Existing script-mode behavior is completely unchanged (all existing tests pass)
**Plans**: 2 plans
Plans:
- [ ] 14-01-PLAN.md — GlobalEntry struct + refactor define_native/OP_GET_GLOBAL/vm_free for uniform storage
- [ ] 14-02-PLAN.md — Add OP_DEFINE_GLOBAL + OP_SET_GLOBAL opcodes, dispatch, disassembler, unit tests

### Phase 15: Compiler REPL Globals Emission
**Goal**: Users can define variables, functions, and breeds in one REPL input and use them in subsequent inputs
**Depends on**: Phase 14
**Requirements**: STATE-01, STATE-02, STATE-03, STATE-04, PARITY-02
**Success Criteria** (what must be TRUE):
  1. User can type `let x = 42` in one REPL input and `bark(x)` in the next input and see 42 printed
  2. User can define `fn add(a: int, b: int): int` in one input and call `add(1, 2)` in the next input and see 3
  3. User can define a breed with fields and tricks in one input and instantiate it and call tricks in subsequent inputs
  4. User can `retrieve math` in one input and call `math.sqrt(4.0)` in the next input
  5. All existing script-mode tests continue to pass unchanged
**Plans**: 3 plans
Plans:
- [ ] 15-01-PLAN.md — CompilerGlobals infrastructure + emit_var_decl/emit_identifier/emit_assign REPL branches + REPL integration
- [ ] 15-02-PLAN.md — emit_fn_def + emit_breed_def + emit_retrieve REPL branches
- [ ] 15-03-PLAN.md — End-to-end REPL multi-input integration tests (10 tests covering all success criteria)

### Phase 16: Persistent Type Checker
**Goal**: Users receive compile-time type errors in the REPL that catch mistakes before execution, with the type checker aware of all previously defined symbols
**Depends on**: Phase 15
**Requirements**: TYPE-01, TYPE-02, TYPE-03, TYPE-04
**Success Criteria** (what must be TRUE):
  1. User typing `let x: int = "hello"` in the REPL sees a compile-time type error (not a runtime crash)
  2. User defines `fn greet(name: str): str` in one input, then `greet(42)` in the next input produces a type error citing the signature mismatch
  3. User defines a breed with typed fields in one input, then accesses a nonexistent field in the next input and gets a type error
  4. Type errors in the REPL display the same quality diagnostic messages as script mode (source line, caret, explanation)
**Plans**: 2 plans
Plans:
- [ ] 16-01-PLAN.md — CheckerState struct + check_repl() API with seed-and-harvest staging, stdlib signature tables, native pre-registration
- [ ] 16-02-PLAN.md — Wire check_repl() into REPL pipeline (repl.c + test infrastructure) + 13 integration tests covering all TYPE requirements

### Phase 17: Error Recovery and Script Parity
**Goal**: Failed REPL inputs leave all persistent state unchanged, and all language features work identically to script mode
**Depends on**: Phase 16
**Requirements**: PARITY-01, PARITY-03
**Success Criteria** (what must be TRUE):
  1. A type error or runtime error in one input does not corrupt state — the next valid input executes correctly with all previous state intact
  2. A sequence of good-input, bad-input, good-input works reliably without mysterious failures or "undefined variable" errors
  3. Error messages in the REPL match script-mode quality: source line display, caret positioning, dog-themed wording
  4. Every language feature (closures, arrays, dicts, sets, tuples, matrices, inheritance, pattern matching) works in the REPL identically to script mode
**Plans**: 2 plans
Plans:
- [x] 17-01-PLAN.md -- Runtime error rollback with GlobalsSnapshot for VM globals, CompilerGlobals, and CheckerState
- [x] 17-02-PLAN.md -- 34 REPL parity and recovery tests covering all language features + compiler defaults fix

### Phase 18: Multi-line Input
**Goal**: Users can enter any multi-line construct in the REPL and have it collected and executed as a single unit
**Depends on**: Phase 15 (independent of Phases 16-17; can be developed in parallel)
**Requirements**: MULTI-01, MULTI-02, MULTI-03, MULTI-04
**Success Criteria** (what must be TRUE):
  1. User can type a multi-line function definition in the REPL (continuation prompt appears) and it compiles and runs correctly
  2. User can type a multi-line breed definition with multiple tricks and it works correctly
  3. User can type deeply nested blocks (fn containing sniff containing loop) and the REPL collects all lines until the block is complete
  4. User can type dig/bone pattern matching blocks spanning multiple lines in the REPL
  5. An empty line at indent depth zero terminates multi-line collection (standard escape hatch)
**Plans**: TBD

### Phase 19: Redefinition and Introspection
**Goal**: Users can iteratively redefine variables and functions during a REPL session and inspect types without executing
**Depends on**: Phase 16
**Requirements**: REDEF-01, REDEF-02, REDEF-03, INTRO-01, INTRO-02
**Success Criteria** (what must be TRUE):
  1. User can redefine a variable with `let x = 5` then `let x = 10` and the new value is used in subsequent inputs
  2. User can redefine a variable with a different type: `let x = 5` then `let x = "hello"` and subsequent inputs see x as str
  3. User can redefine a function with a new implementation and subsequent calls use the new version
  4. User can type `:type 1 + 2` and see `int` without the expression being evaluated
  5. After evaluating an expression, the `_` variable holds the result and can be used in the next input
**Plans**: TBD

## Progress

**Execution Order:**
Phases execute in numeric order: 14 -> 15 -> 16 -> 17 -> 18 -> 19
Note: Phase 18 (Multi-line) is independent of Phases 16-17 and could be developed in parallel after Phase 15.

| Phase | Milestone | Plans Complete | Status | Completed |
|-------|-----------|----------------|--------|-----------|
| 1. Foundation & Lexer | v1.0 | 3/3 | Complete | 2026-02-24 |
| 2. Parser & AST | v1.0 | 3/3 | Complete | 2026-02-25 |
| 3. Type Checker | v1.0 | 2/2 | Complete | 2026-02-25 |
| 4. Bytecode Compiler & VM | v1.0 | 4/4 | Complete | 2026-02-25 |
| 5. Control Flow & Functions | v1.0 | 2/2 | Complete | 2026-02-25 |
| 6. Collections, Closures & Breed | v1.0 | 4/4 | Complete | 2026-02-25 |
| 7. Modules, Standard Library & Polish | v1.0 | 5/5 | Complete | 2026-02-25 |
| 8. Foundation Infrastructure + Default Parameters | v1.1 | 4/4 | Complete | 2026-02-26 |
| 9. Dictionaries + Sets | v1.1 | 3/3 | Complete | 2026-02-26 |
| 10. Tuples | v1.1 | 2/2 | Complete | 2026-02-26 |
| 11. Matrices | v1.1 | 3/3 | Complete | 2026-02-26 |
| 12. Breed Inheritance | v1.1 | 2/2 | Complete | 2026-02-26 |
| 13. Pattern Matching | v1.1 | 2/2 | Complete | 2026-02-26 |
| 14. VM Globals Infrastructure | 2/2 | Complete    | 2026-02-27 | - |
| 15. Compiler REPL Globals Emission | 3/3 | Complete    | 2026-02-27 | - |
| 16. Persistent Type Checker | v1.2 | Complete    | 2026-03-01 | 2026-03-01 |
| 17. Error Recovery and Script Parity | v1.2 | 2/2 | Complete | 2026-03-02 |
| 18. Multi-line Input | v1.2 | 0/0 | Not started | - |
| 19. Redefinition and Introspection | v1.2 | 0/0 | Not started | - |
