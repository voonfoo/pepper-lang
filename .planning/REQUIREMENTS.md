# Requirements: Pepper

**Defined:** 2026-02-26
**Core Value:** A working compiled language with dog-themed personality that can compile and run real programs end-to-end.

## v1.2 Requirements

Requirements for REPL Completeness milestone. Each maps to roadmap phases.

### State Persistence

- [x] **STATE-01**: User can define a variable in one REPL input and use it in subsequent inputs
- [x] **STATE-02**: User can define a function in one REPL input and call it in subsequent inputs
- [x] **STATE-03**: User can define a breed in one REPL input and instantiate it in subsequent inputs
- [x] **STATE-04**: User can define a breed with tricks and call those tricks on instances across inputs

### Type Checking

- [x] **TYPE-01**: User receives compile-time type errors in the REPL identical to script mode
- [x] **TYPE-02**: Type checker recognizes variables, functions, and breeds from previous inputs
- [x] **TYPE-03**: Type checker validates function call signatures against previously defined functions
- [x] **TYPE-04**: Type checker validates breed field access and trick calls against previously defined breeds

### Multi-line Input

- [ ] **MULTI-01**: User can enter multi-line function definitions in the REPL
- [ ] **MULTI-02**: User can enter multi-line breed definitions with tricks in the REPL
- [ ] **MULTI-03**: User can enter nested blocks (sniff inside loop inside fn) in the REPL
- [ ] **MULTI-04**: User can enter dig/bone pattern matching blocks in the REPL

### Script Parity

- [x] **PARITY-01**: All language features work identically in REPL and script mode
- [x] **PARITY-02**: Module imports via `retrieve` work in the REPL
- [x] **PARITY-03**: Error messages in REPL match script mode quality and formatting

### Redefinition

- [ ] **REDEF-01**: User can redefine a variable with a new value of the same type
- [ ] **REDEF-02**: User can redefine a variable with a new value of a different type
- [ ] **REDEF-03**: User can redefine a function with a new implementation

### Introspection

- [ ] **INTRO-01**: User can type `:type expr` to see the type of an expression without executing it
- [ ] **INTRO-02**: `_` variable automatically holds the result of the last evaluated expression

## Future Requirements

### REPL Polish (v2+)

- **HIST-01**: REPL history persists across sessions via file
- **SYNTAX-01**: Syntax highlighting with ANSI colors in REPL input
- **INDENT-01**: Multi-line input auto-detects block completion by indentation level
- **METHOD-01**: Tab completion suggests methods on typed values
- **INFO-01**: `:info name` shows breed fields/methods or function signature
- **RESET-01**: `:reset` command clears all REPL state

## Out of Scope

| Feature | Reason |
|---------|--------|
| Full type inference in REPL | Pepper's design is explicit static typing; REPL-only inference creates two dialects |
| Hot-reloading script files | Module execution uses fresh temporary VM; merging state creates ownership issues |
| Debugger integration | Enormous scope (breakpoints, stepping, frame inspection); REPL itself is already a debug tool |
| Undo last input (`:undo`) | Requires heap snapshots with ref counting; redefinition serves the same need |
| Breed redefinition | Existing instances retain old field layout; complex semantics deferred |

## Traceability

| Requirement | Phase | Status |
|-------------|-------|--------|
| STATE-01 | Phase 15 | Complete |
| STATE-02 | Phase 15 | Complete |
| STATE-03 | Phase 15 | Complete |
| STATE-04 | Phase 15 | Complete |
| TYPE-01 | Phase 16 | Complete |
| TYPE-02 | Phase 16 | Complete |
| TYPE-03 | Phase 16 | Complete |
| TYPE-04 | Phase 16 | Complete |
| MULTI-01 | Phase 18 | Pending |
| MULTI-02 | Phase 18 | Pending |
| MULTI-03 | Phase 18 | Pending |
| MULTI-04 | Phase 18 | Pending |
| PARITY-01 | Phase 17 | Complete |
| PARITY-02 | Phase 15 | Complete |
| PARITY-03 | Phase 17 | Complete |
| REDEF-01 | Phase 19 | Pending |
| REDEF-02 | Phase 19 | Pending |
| REDEF-03 | Phase 19 | Pending |
| INTRO-01 | Phase 19 | Pending |
| INTRO-02 | Phase 19 | Pending |

**Coverage:**
- v1.2 requirements: 20 total
- Mapped to phases: 20
- Unmapped: 0

---
*Requirements defined: 2026-02-26*
*Last updated: 2026-03-02 after Phase 17 completion*
