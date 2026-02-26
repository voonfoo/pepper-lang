# Roadmap: Pepper

## Milestones

- ✅ **v1.0 MVP** — Phases 1-7 (shipped 2026-02-26)
- 🚧 **v1.1 Language Completeness** — Phases 8-13 (in progress)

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

### 🚧 v1.1 Language Completeness (In Progress)

**Milestone Goal:** Make Pepper feel like a complete language with rich data structures, pattern matching, and breed inheritance.

- [x] **Phase 8: Foundation Infrastructure + Default Parameters** — Value hashing, ValueTable, retain/release, type-name fix, OP_INVOKE refactor, default params (completed 2026-02-26)
- [x] **Phase 9: Dictionaries + Sets** — Full dict and set types with literal syntax, all methods, type checking, and opcodes (completed 2026-02-26)
- [x] **Phase 10: Tuples** — Immutable heterogeneous collections with destructuring, hashability, and structural equality (completed 2026-02-26)
- [x] **Phase 11: Matrices** — 2D numeric arrays with arithmetic, transpose, and dimension queries (completed 2026-02-26)
- [x] **Phase 12: Breed Inheritance** — Single inheritance with copy-down method dispatch, field inheritance, override, and super (completed 2026-02-26)
- [x] **Phase 13: Pattern Matching** — Extended sniff with case arms for value, type, wildcard, binding, and guard patterns (completed 2026-02-26)

## Phase Details

### Phase 8: Foundation Infrastructure + Default Parameters
**Goal**: The compiler pipeline is hardened for compound types and users can define functions with optional trailing parameters
**Depends on**: Phase 7 (v1.0 complete)
**Requirements**: INFRA-01, INFRA-02, INFRA-03, INFRA-04, INFRA-05, DPARM-01, DPARM-02, DPARM-03, DPARM-04, DPARM-05
**Success Criteria** (what must be TRUE):
  1. User can define `fn greet(name: str, greeting: str = "Hello")` and call it as `greet("world")` — compiler fills the missing argument
  2. Calling a function with a default whose type does not match the annotation is rejected at compile time with a clear error
  3. Placing a non-default parameter after a default parameter is rejected at parse time
  4. Nested compound type names like `dict[str, [int]]` display correctly in error messages without truncation or garbage
  5. All container insert/remove operations (including arrays) correctly retain and release heap objects with no memory leaks on basic round-trips
**Plans**: 4/4 Complete

Plans:
- [x] 08-01: Infrastructure — value_hash, ValueTable, retain/release, type_name_full (Wave 1)
- [x] 08-02: Infrastructure — OP_INVOKE switch refactor, method chaining, available-methods errors (Wave 1)
- [x] 08-03: Default Parameters — parser, checker, compiler with named args and call-site filling (Wave 2)
- [x] 08-04: Fix type_name_full static buffer aliasing — StringBuffer-based recursive implementation (Wave 1)

### Phase 9: Dictionaries + Sets
**Goal**: Users can create, query, mutate, and iterate over typed dictionaries and sets using literal syntax and method calls
**Depends on**: Phase 8
**Requirements**: DICT-01, DICT-02, DICT-03, DICT-04, DICT-05, DICT-06, DICT-07, DICT-08, SET-01, SET-02, SET-03, SET-04, SET-05, SET-06, SET-07
**Success Criteria** (what must be TRUE):
  1. User can write `let d: dict[str, int] = {"a": 1, "b": 2}`, access `d["a"]`, assign `d["c"] = 3`, and bark the dict — output shows correct contents
  2. User can call `d.has("a")`, `d.remove("b")`, `d.length()`, `d.keys()`, `d.values()`, and `d.get("x", 0)` — each returns the correct type and value
  3. Using a non-hashable type (e.g., an array) as a dict key is rejected by the type checker at compile time
  4. User can write `let s: set[int] = {1, 2, 3}`, call `s.add(4)`, `s.remove(1)`, `s.has(2)`, `s.length()`, and bark the set — output shows correct contents
  5. User can call `s.union(other)`, `s.intersect(other)`, `s.diff(other)` — each returns a new set with the correct elements; two sets with the same elements compare equal with `==`
**Plans**: TBD

Plans:
- [ ] 09-01: TBD
- [ ] 09-02: TBD

### Phase 10: Tuples
**Goal**: Users can create immutable fixed-size heterogeneous collections, destructure them, and use them as dictionary keys
**Depends on**: Phase 9
**Requirements**: TUPL-01, TUPL-02, TUPL-03, TUPL-04, TUPL-05, TUPL-06
**Success Criteria** (what must be TRUE):
  1. User can write `let t: (int, str, bool) = (42, "hello", good)` and access `t[0]`, `t[1]`, `t[2]` — each returns the correct typed value
  2. User can write `let (x, y) = t` and `x` and `y` are bound to the tuple's elements with correct types
  3. Attempting to assign to a tuple element (e.g., `t[0] = 99`) is rejected at compile time and at runtime
  4. User can use a tuple of hashable elements as a dict key: `let d: dict[(int, str), bool] = {(1, "a"): good}` compiles and `d[(1, "a")]` returns `good`
  5. Two tuples with the same elements compare equal with `==`; tuple barks as `(42, "hello", true)`
**Plans**: TBD

Plans:
- [ ] 10-01: TBD

### Phase 11: Matrices
**Goal**: Users can create 2D numeric arrays, perform arithmetic on them, and query their dimensions
**Depends on**: Phase 8
**Requirements**: MATR-01, MATR-02, MATR-03, MATR-04, MATR-05, MATR-06
**Success Criteria** (what must be TRUE):
  1. User can create a matrix with constructor syntax specifying rows and columns, set values with `m.set(r, c, v)`, and read them back with `m.get(r, c)`
  2. User can add two matrices with `+`, subtract with `-`, multiply element-wise with `*`, and multiply matrix-by-matrix — result is a new matrix with correct values
  3. User can call `m.transpose()` and get a new matrix with rows and columns swapped; `m.rows()` and `m.cols()` return correct integer dimensions
  4. Barking a matrix prints a formatted row-by-column layout (e.g., `[[1.0, 2.0], [3.0, 4.0]]`)
**Plans**: 3 plans

Plans:
- [ ] 11-01: Runtime foundation — ObjMatrix, TOKEN_MATRIX_TYPE, TYPE_MATRIX, OP_MATRIX_NEW, Matrix() constructor, get/set/rows/cols methods, bark output (Wave 1)
- [ ] 11-02: Arithmetic operators (+, -, * element-wise, scalar broadcasting), equality, transpose, dot, trace, determinant (Wave 2)
- [ ] 11-03: Matrix literal syntax `[[1, 2], [3, 4]]` and convenience constructors Matrix.identity(n), Matrix.zeros(r, c) (Wave 3)

### Phase 12: Breed Inheritance
**Goal**: Users can define breed hierarchies where child breeds inherit fields and tricks from parents, override tricks, and call parent implementations via super
**Depends on**: Phase 8
**Requirements**: INHR-01, INHR-02, INHR-03, INHR-04, INHR-05, INHR-06, INHR-07
**Success Criteria** (what must be TRUE):
  1. User can write `breed Dog extends Animal:` — Dog instances have all Animal fields (parent fields first in layout) and all Animal tricks are callable on Dog instances
  2. User can define a trick on Dog with the same name as an Animal trick — calling that trick on a Dog instance invokes the Dog version; calling it on an Animal instance invokes the Animal version
  3. Inside an overriding Dog trick, user can call `super.speak()` to invoke the Animal version and get the Animal's output
  4. User can write `let a: Animal = Dog(...)` — the assignment is accepted by the type checker; calling a shared trick on `a` dispatches to Dog's implementation at runtime
  5. Defining a breed that extends a non-existent breed, or a cycle (A extends B, B extends A), is rejected by the type checker with a clear error
**Plans**: 2/2 Complete

Plans:
- [x] 12-01: Checker infrastructure -- lexer keywords, parser AST, checker validation (types_assignable, override, super, cycles) (Wave 1)
- [x] 12-02: Compiler/VM -- OP_INHERIT copy-down, OP_SUPER_INVOKE, merged field emission, super call compilation (Wave 2)

### Phase 13: Pattern Matching
**Goal**: Users can write multi-arm `dig`/`bone` pattern matching statements that match on values, types, wildcards, and guard conditions — binding matched values to variables
**Depends on**: Phase 12
**Requirements**: PMTCH-01, PMTCH-02, PMTCH-03, PMTCH-04, PMTCH-05, PMTCH-06
**Success Criteria** (what must be TRUE):
  1. User can write a `dig x:` with `bone 1:`, `bone 2:` arms — the correct arm executes for each value; mandatory `else:` arm handles unmatched cases
  2. User can write `bone is int:` and `bone is Dog:` arms — the correct arm executes based on the runtime type of the subject; type patterns work across breed hierarchies (a Dog matches `bone is Animal:`)
  3. User can write `bone _:` as a wildcard arm — it matches any value not caught by earlier arms
  4. User can write `bone n:` (no literal) to bind the matched value to a new immutable variable `n` scoped to that arm's body
  5. User can add `when condition` guard clauses to a binding arm — the arm only matches when the guard is true, falling through to the next arm otherwise
**Plans**: 2 plans

Plans:
- [ ] 13-01: Lexer keywords (TOKEN_DIG/TOKEN_BONE), parser (NODE_DIG AST), checker (pattern-kind enforcement, duplicate/unreachable detection, binding/guard validation) (Wave 1)
- [ ] 13-02: Compiler (emit_dig cascading jumps), VM (OP_TYPE_CHECK opcode), debug disassembly (Wave 2)

## Progress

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
| 10. Tuples | 2/2 | Complete    | 2026-02-26 | - |
| 11. Matrices | 3/3 | Complete    | 2026-02-26 | - |
| 12. Breed Inheritance | v1.1 | Complete    | 2026-02-26 | 2026-02-26 |
| 13. Pattern Matching | 2/2 | Complete    | 2026-02-26 | - |
