# Project Research Summary

**Project:** Pepper v1.1 — Language Completeness
**Domain:** Custom bytecode compiler + stack-based VM in C17
**Researched:** 2026-02-26
**Confidence:** HIGH

## Executive Summary

Pepper v1.1 adds seven features to an already-working compiler pipeline (lexer -> parser -> type checker -> compiler -> VM): dictionaries, sets, tuples, matrices, default parameters, pattern matching, and single inheritance with virtual dispatch. All four researchers agree that the architecture is sound and the build order is driven by hard infrastructure dependencies, not preference. The single most load-bearing decision is creating a new `ValueTable` with `Value`-keyed hashing before touching dictionaries or sets — the existing `Table` (string-keyed, used by 6+ internal subsystems) must not be modified.

The recommended approach is incremental, dependency-driven delivery: build foundational infrastructure first (`value_hash` + `ValueTable`), then default parameters (isolated, high value), then the four collection types in order (dict -> set -> tuple -> matrix), then breed inheritance, and finally pattern matching last because it benefits from all other features being stable. Each feature touches 4-6 pipeline stages in predictable ways. All three implementation-focused researchers (STACK, ARCHITECTURE, FEATURES) independently converged on the same build order.

The key risks are memory management and type system complexity. Reference counting without cycle detection will leak memory for cross-referencing containers — this is an accepted limitation that must be documented. The type system's `type_name_full` function uses a 256-byte static buffer that will overflow for nested compound types like `{str: [(int, float)]}` and must be fixed before any new compound type is added. Every new `ObjType` added requires updating at minimum three switch statements (`value_print`, `value_to_string`, `obj_free`); compiling with `-Wswitch-enum` enforces this at build time.

---

## Key Findings

### From STACK.md: Internal Components and Design Decisions

No external dependencies are added in v1.1. All changes are to Pepper's own source. The existing toolchain (C17, CMake, Ninja, Unity, ASan/UBSan) is unchanged and sufficient. The architectural additions are: a new `ValueTable` module (`src/common/value_table.{h,c}`), four new `ObjType` variants (OBJ_DICT, OBJ_SET, OBJ_TUPLE, OBJ_MATRIX) in `src/vm/object.{h,c}`, nine new opcodes, eight new tokens, and extensions to the type checker's `PepperType` union. The copy-down inheritance pattern from Crafting Interpreters (clox) applies directly to Pepper's existing `ObjClass` design.

**Core new components:**
- `value_hash()` in `value.c` — hashes any `Value` for dict/set keys; splitmix64 for int, memcpy-bit-cast for float, cached hash for strings
- `ValueTable` in `value_table.{h,c}` (new file) — `Value`-keyed open-addressing hash table, parallel to the existing string-keyed `Table`
- `ObjDict` — wraps `ValueTable`; stores key+value `ElemTypeKind` tags at runtime for defense-in-depth error messages
- `ObjSet` — wraps `ValueTable` with keys-only storage (sentinel values); shares `value_hash` with dict
- `ObjTuple` — flat `Value*` array sealed after `OP_TUPLE_NEW`; no DynArray overhead; immutable by construction
- `ObjMatrix` — flat `double*` row-major array; never `Value*` (halves memory, enables SIMD future)
- Copy-down inheritance via `OP_INHERIT` — copies parent method TABLE entries (pointers to closures, not closures themselves) into child at class declaration time; zero runtime dispatch overhead

**New opcodes (9 total):** `OP_DICT_NEW`, `OP_SET_NEW`, `OP_TUPLE_NEW`, `OP_MATRIX_NEW`, `OP_INHERIT`, `OP_GET_SUPER`, `OP_SUPER_INVOKE`, `OP_IS`, `OP_UNPACK`

**Component dependency order (from STACK.md):**
1. `value_hash()` + `ValueTable` — no deps; foundational
2. Default parameters — no deps; isolated ObjFunction + VM change
3. ObjTuple + `OP_TUPLE_NEW` — no deps; simplest new Obj type
4. ObjDict + `OP_DICT_NEW` — depends on ValueTable
5. ObjSet + `OP_SET_NEW` — depends on ValueTable; nearly identical to dict
6. ObjMatrix + `OP_MATRIX_NEW` — no deps; isolated
7. Pattern matching — benefits from tuple unpack; depends on `OP_IS`
8. Breed inheritance — most complex; touches most subsystems

### From FEATURES.md: What Users Expect

All seven features are table stakes for "language completeness." Matrices are the only candidate to defer (P2 vs P1 for everything else).

**Must have (table stakes):**
- Dict literal `{k: v}`, `d[k]` access, `d[k]=v` mutation, `.has()`, `.remove()`, `.keys()`, `.values()`, `.length()` — dicts are the biggest gap in v1.0
- Set literal `{v, v}`, `.add()`, `.remove()`, `.has()`, `.length()`, `.union()`, `.intersect()`, `.diff()` — share hash infrastructure with dicts
- Tuple literal `(a, b, c)`, index access `t[0]`, destructuring `let (x, y) = t`, immutability enforced at both compiler and VM
- Default trailing parameters `fn f(a: int, b: int = 5)` with compile-time constant defaults for v1.1
- Pattern matching via extended `sniff` with `case` arms: value patterns, type patterns (`is int`), wildcard `_`, variable binding, guard clauses
- Breed inheritance `breed Dog extends Animal`, field+method inheritance, method override, `super.method()`, subtype assignment (`let a: Animal = Dog(...)`)

**Should have (differentiators):**
- `matrix` built-in type — rare for a small language; dense `double` storage, arithmetic ops, `transpose()`, `rows()`, `cols()`
- Structural equality for tuples and dicts (`(1, "a") == (1, "a")` is `good`)
- `value_print` / `value_to_string` for all new types (required for `bark` and f-strings to work)

**Defer to v2+:**
- Dict comprehensions, ordered dicts, frozen dicts, user-defined hash protocol for breed instances
- Nested/structural destructuring patterns (e.g., `case {key: (x, y)}`)
- Multiple inheritance, abstract methods, exhaustiveness checking in pattern match
- Sparse matrices, matrix slicing (`m[0:2, 1:3]`)

### From ARCHITECTURE.md: Module-by-Module Changes

Every v1.1 feature touches 4-6 pipeline stages. The integration is symmetric: dict/set/tuple/pattern-matching touch all five stages; matrices skip the lexer; default params and breed inheritance modify existing stages rather than adding new ones. The `value_hash` function is the single critical shared dependency.

**Integration map (X = new code, M = modification):**

```
                   Lexer  Parser  Checker  Compiler  VM/Objects
Dictionaries         X       X       X        X         X
Sets                 X       X       X        X         X
Tuples               X       X       X        X         X
Matrices             -       X       X        X         X
Default Params       -       M       M        M         M
Pattern Matching     X       X       X        X         X
Breed Inheritance    X       M       M        M         M
```

**Key architectural decisions:**
- `OP_INVOKE` must be refactored from an if/else chain to a `switch (OBJ_TYPE(receiver))` — the current 3-way dispatch grows to 7+ types
- `types_assignable(target, source)` is a new function distinct from `types_equal` — handles breed subtyping (Dog is assignable to Animal)
- Pattern match compilation uses sequential cascading jumps (same as existing `sniff`/`esniff`), not decision trees
- Default params fill at call site (compiler emits defaults); `OP_CALL` arg_count always equals function arity

**Five architecture anti-patterns to explicitly avoid:**
1. Reusing existing `Table` for user dict (string-key-only; breaks non-string keys)
2. Implementing sets as dicts with dummy values (conflates API, wastes memory per entry)
3. VM-side default parameter filling (breaks simple call convention; use call-site filling instead)
4. Deep-copying closures in `OP_INHERIT` (breaks upvalue sharing; copy TABLE entries, not closures)
5. Matrix as array-of-arrays (pointer chasing, cache-hostile; use flat `double*`)

### From PITFALLS.md: Critical Risks

**Critical pitfalls (cause rewrites or memory corruption if missed):**

1. **Reusing existing `Table` for user dict** — `Table` only accepts `const char*` keys. Using it for dicts requires serializing int/float/bool keys to strings, which breaks equality semantics. Build a separate `ValueTable` before any dict opcode work. This is the most common mistake in clox-derived dict implementations.

2. **Missing retain/release inside container operations** — Every insert must `obj_retain`, every remove must `obj_release`, every overwrite must release old + retain new. The existing `ObjArray` has this bug too (no retain on element push). Must write `value_retain`/`value_release` helpers and fix `ObjArray` as part of v1.1.

3. **Reference counting cycles** — Accepted limitation. When freeing `ObjDict`, iterate entries and `obj_release` each contained Obj. Non-cyclic nesting (the common case) frees correctly. Cycles leak. Document it.

4. **`type_name_full` 256-byte buffer overflow** — Nested types like `{str: [(int, float)]}` overflow the static buffer. Fix with a dynamically growing `StringBuffer` before adding any new `PepperTypeKind`.

5. **`OP_METHOD` emitted before `OP_INHERIT`** — If subclass methods are compiled before `OP_INHERIT` copies parent methods, the inherited methods overwrite the overrides. Emit `OP_INHERIT` first, then `OP_METHOD`.

**Moderate pitfalls (cause bugs, recoverable):**

- `values_equal` not updated for new container types — tuples and dicts require structural equality, not pointer equality
- `value_print` / `value_to_string` / `obj_free` switch statements missing new ObjType cases — compile with `-Wswitch-enum` to catch at build time
- Tuple immutability enforced at only one layer — must reject mutation at BOTH type checker (compile error) and VM (`OP_INDEX_SET` runtime error)
- Hash function quality for int/float keys — FNV-1a on raw integer bytes clusters on sequential keys; use splitmix64 for ints
- `super` keyword requires upvalue trick — store superclass as synthetic local variable captured by method closures; without this, `super.method()` resolves the wrong class
- Global `breed_registry` in compiler is a linked list — replace with a `Table` for O(1) lookup and proper cleanup
- Existing `Obj*` linked list uses O(n) removal — add `Obj* prev` for doubly-linked O(1) removal before adding many small container objects

---

## Infrastructure Needed

Shared infrastructure that multiple features depend on — build before the features that need them:

| Infrastructure | Needed By | Location |
|----------------|-----------|----------|
| `value_hash(Value)` | Dict, Set, Tuple-as-dict-key | `src/vm/value.{h,c}` |
| `ValueTable` (Value-keyed hash table) | Dict, Set | `src/common/value_table.{h,c}` (new) |
| `value_retain` / `value_release` helpers | All containers, ObjArray fix | `src/vm/value.{h,c}` |
| `type_name_full` dynamic buffer fix | All new compound types in checker | `src/checker/checker.c` |
| `types_assignable()` (subtype check) | Inheritance, Pattern Matching type arms | `src/checker/checker.c` |
| `OP_INVOKE` refactor to switch-on-ObjType | Dict, Set, Tuple, Matrix methods | `src/vm/vm.c` |
| `ElemTypeKind` extension (ELEM_DICT, ELEM_SET, ELEM_TUPLE, ELEM_MATRIX) | Arrays containing new types | `src/vm/object.h` |
| `-Wswitch-enum` compiler flag | All new ObjType additions | `CMakeLists.txt` |
| `ObjClass.parent` pointer | Inheritance, Pattern Matching type arms | `src/vm/object.h` |
| `ObjArray` retain/release fix | Arrays of new types (latent bug today) | `src/vm/object.c` |

---

## Build Order Consensus

All four researchers agree on this dependency-driven order:

1. **`value_hash` + `ValueTable` infrastructure** — blocking dependency for dict and set; must come first
2. **Default parameters** — fully independent, high user value, easiest win; do in parallel with infrastructure
3. **Dictionaries** — highest-demand feature; requires ValueTable
4. **Sets** — share dict's hash infrastructure; nearly free once dict is done
5. **Tuples** — independent of hash infra; moderate checker complexity for per-position types
6. **Matrices** — most self-contained; no downstream dependencies; P2 (deferrable)
7. **Breed inheritance** — before pattern matching so type-based `case Dog:` arms are available
8. **Pattern matching** — last; benefits from all other features being stable; highest interference risk

---

## Critical Decisions

Decisions that must be made during planning before implementation begins:

| Decision | Options | Recommendation |
|----------|---------|---------------|
| Default param filling location | (A) Call-site: compiler emits defaults | (A) Call-site — keeps OP_CALL arg_count always == arity; simpler VM |
| | (B) VM-side: ObjFunction stores defaults, VM fills at call time | ARCHITECTURE.md explicitly lists (B) as an anti-pattern |
| Dict/set literal disambiguation | `{}` = empty dict; `{1, 2}` = set; `{"a": 1}` = dict | Agreed across all files; empty set requires `set[T]()` syntax |
| Pattern match arm syntax | `case x:` (colon, consistent with Pepper blocks) | ARCHITECTURE.md recommends `:` for block consistency |
| | `case x =>` (arrow, distinct from assignment) | STACK.md shows `=>` in examples — pick ONE before Phase 6 |
| Matrix indexing | `m[r, c]` (requires parser change for comma-in-index) | Start with `m.get(r, c)` method; add dedicated syntax only if profiling demands |
| | `m.get(r, c)` method dispatch (reuses OP_INVOKE) | |
| Tuple hashability | Tuples are hashable if all elements hashable (enables tuple as dict key) | Yes — both STACK.md and ARCHITECTURE.md agree |
| Breed instance equality | Pointer identity (two Dog instances with same fields are not equal) | Yes — structural equality for instances is explicitly out of scope |
| Copy-down vs MRO | Copy-down (clox pattern) | Unanimous; MRO only if multiple inheritance added (explicitly out of scope) |

---

## Risk Areas

| Risk | Severity | Phase | Mitigation |
|------|----------|-------|------------|
| Reusing `Table` for dict keys | CRITICAL | Dict | New `ValueTable` before any dict opcodes |
| Missing retain/release in containers | CRITICAL | All containers | `value_retain`/`value_release` helpers; ObjArray audit |
| `type_name_full` buffer overflow | CRITICAL | Any new compound type | Fix to dynamic buffer before Phase 2 |
| `OP_METHOD` before `OP_INHERIT` ordering | CRITICAL | Inheritance | Emit `OP_INHERIT` first in breed compilation |
| Ref counting cycles (accepted) | HIGH | All containers | Document; ensure non-cyclic frees correctly |
| `values_equal` not updated for new types | HIGH | Each container | Update immediately when adding each ObjType |
| Pattern match code size explosion | HIGH | Pattern matching | Sequential jumps only; no decision trees in v1.1 |
| `super` upvalue trick missed | HIGH | Inheritance | Synthetic local `"super"` captured by method closures |
| Hash clustering for sequential int keys | MEDIUM | Dict/Set | Use splitmix64 for ints, not raw FNV-1a on bytes |
| `OP_INVOKE` dispatch chain becomes unwieldy | MEDIUM | Dict (first container) | Refactor to switch-on-ObjType when adding first new container |
| `value_print`/`obj_free` switch missing cases | MEDIUM | Each new ObjType | `-Wswitch-enum` flag; treat "can be printed" as done-condition |
| Matrices: row-major vs column-major mismatch | LOW | Matrix | Document `data[row * cols + col]` invariant; bound-check all access |

---

## Implications for Roadmap

Based on research, suggested phase structure:

### Phase 1: Foundation Infrastructure + Default Parameters
**Rationale:** `value_hash` and `ValueTable` are blocking dependencies for dict and set. The type system buffer fix and retain/release helpers unblock all compound types. Default parameters are fully independent and high value — no reason to delay while building infrastructure.
**Delivers:** `value_hash()`, `ValueTable`, `value_retain`/`value_release` helpers, `type_name_full` dynamic buffer, `ObjArray` element retain/release fix, `breed_registry` Table replacement, `-Wswitch-enum` in CMake, full default parameter support (parser, checker, compiler, VM).
**Avoids:** Pitfall 1 (Table reuse), Pitfall 2 (missing retain/release), Pitfall 4 (type_name_full overflow).

### Phase 2: Dictionaries and Sets
**Rationale:** Dicts are the highest-priority missing feature in v1.0. Sets share the same hash infrastructure and are nearly free once dicts are done. Both should land together.
**Delivers:** Full dict and set types with literal syntax, indexing, all methods, type checker support, new opcodes, `OP_INVOKE` refactored to switch, structural equality, print support.
**Uses:** `ValueTable` and `value_hash` from Phase 1.
**Avoids:** Pitfall 10 (`values_equal` for new types), Pitfall 11 (`value_print` for new types), Pitfall 13 (`OP_INVOKE` dispatch refactor).

### Phase 3: Tuples
**Rationale:** Independent of dict/set hash infrastructure. Simpler to implement (flat `Value*` array, no hash table). Must precede pattern matching because `OP_UNPACK` is used in tuple destructuring match arms.
**Delivers:** Immutable tuple type with literal syntax, index access, destructuring assignment `let (x, y) = t`, structural equality, `OP_TUPLE_NEW`, `OP_UNPACK`, per-position type representation in checker.
**Avoids:** Pitfall 12 (immutability at both checker and VM layers).

### Phase 4: Matrices
**Rationale:** Most self-contained feature. No downstream dependencies. Deferrable (P2 feature) if schedule pressure hits — it is the cleanest cut point in the roadmap.
**Delivers:** `matrix` type with flat `double*` row-major storage, literal construction, `m.get(r, c)` / `m.set(r, c, v)`, arithmetic operators (`+`, `-`, `*` element-wise and matrix multiply), `transpose()`, `rows()`, `cols()`.
**Avoids:** Pitfall 9 (row-major consistency, no `float**`, use `double` not `float32`).

### Phase 5: Breed Inheritance
**Rationale:** Before pattern matching so type-based `case Dog:` arms work. Touches the most existing subsystems but patterns are well-documented (clox). Deserves its own phase because it modifies subtyping logic in ways that interact with pattern matching.
**Delivers:** `extends` syntax, copy-down method inheritance, field inheritance (parent fields first), method override, `super.method()` via upvalue trick, `types_assignable()` subtype checking, `OP_INHERIT`, `OP_GET_SUPER`, `OP_SUPER_INVOKE`.
**Avoids:** Pitfall 5 (`OP_METHOD` before `OP_INHERIT`), Pitfall 17 (`super` upvalue trick), Pitfall 6 (vtable — intentionally deferred).

### Phase 6: Pattern Matching
**Rationale:** Last because it benefits from all other features being stable: tuple destructuring in arms, type-based arms using the breed hierarchy, value patterns using equality infrastructure. Modifying the core conditional compilation path carries the highest interference risk.
**Delivers:** Extended `sniff` with `case` arms; value patterns, type patterns (`is int`, `is Dog`), wildcard `_`, variable binding, guard clauses; `OP_IS`, cascading jump compilation strategy.
**Avoids:** Pitfall 7 (sequential jump chains, not decision trees; no nested destructuring in v1.1).

### Phase Ordering Rationale

- **Infrastructure first** — `value_hash` is a hard dependency for dict/set; type system fixes unblock all compound types.
- **Default params in Phase 1** — fully isolated, high value, no reason to delay.
- **Dicts before sets** — sets reuse dict hash infrastructure and are nearly free in sequence.
- **Tuples before pattern matching** — `OP_UNPACK` is used in tuple destructuring match arms.
- **Inheritance before pattern matching** — `case Dog:` type patterns require the breed hierarchy.
- **Pattern matching last** — highest interference risk; benefits from all other features being stable.
- **Matrices as the deferral point** — only P2 feature; cleanest cut if schedule pressure appears.

### Research Flags

Phases with well-documented patterns (skip deeper research):
- **Phase 1 (Foundation + Default Params):** All design decisions fully specified across all four research files. `ValueTable` mirrors existing `Table` design exactly. Default param strategy is resolved (call-site filling).
- **Phase 2 (Dict/Set):** ObjDict and ObjSet structs, opcodes, and method APIs are fully specified in STACK.md and ARCHITECTURE.md.
- **Phase 3 (Tuples):** Design is straightforward and fully specified. `OP_UNPACK` VM handler has sample code in STACK.md.
- **Phase 4 (Matrices):** Most self-contained. Row-major `double*` design fully specified.
- **Phase 5 (Inheritance):** Copy-down pattern from Crafting Interpreters applies directly. `OP_INHERIT` VM handler has sample code in STACK.md.

Phases likely needing targeted research during planning:
- **Phase 6 (Pattern Matching):** The disambiguation between existing `sniff` (if-statement) and new pattern-match `sniff` (case arms) is the trickiest parser design problem. Syntax for arms (`case x:` vs `case x =>`) must be decided. Interaction between type patterns and multi-level breed inheritance needs validation. The parser look-ahead strategy for disambiguation needs a concrete design.

---

## Confidence Assessment

| Area | Confidence | Notes |
|------|------------|-------|
| Stack | HIGH | All design decisions verified against Pepper source code directly. No external libraries. Implementation strategies fully specified with sample C code. |
| Features | HIGH | Well-established domain with strong prior art (Python, Nim, clox). Feature APIs fully defined. Only open question is matrix indexing syntax (start with methods). |
| Architecture | HIGH | Pepper source was directly analyzed by all researchers. Module-by-module change lists are specific. Build order cross-validated across all four files. |
| Pitfalls | HIGH | Pitfalls are specific to Pepper's architecture. PITFALLS.md identifies exact function names and line numbers in Pepper's source where each issue lives. |

**Overall confidence:** HIGH

### Gaps to Address

- **Pattern match arm syntax:** ARCHITECTURE.md recommends `:` (block consistency), STACK.md shows `=>` in examples. Must pick one before Phase 6 planning.
- **Default param disagreement:** STACK.md recommends VM-side filling; ARCHITECTURE.md explicitly lists it as an anti-pattern. Call-site filling is the correct choice — it keeps `OP_CALL arg_count == arity` invariant intact.
- **Matrix indexing syntax:** `m[r, c]` vs `m.get(r, c)`. Both researchers recommend starting with methods. Validate this is acceptable to users before Phase 4.
- **ObjArray retain/release:** Latent bug in v1.0 that v1.1 makes critical. Must be audited and fixed in Phase 1 before adding new container types that can be stored in arrays.
- **Ref counting cycles:** Accepted limitation. Must be documented in user-facing docs and in code comments on all container `obj_free` implementations before v1.1 ships.

---

## Sources

### Primary (HIGH confidence)
- Pepper v1.0 source code — direct analysis of all pipeline stages; all design decisions verified against actual code
- [Crafting Interpreters — Hash Tables](https://craftinginterpreters.com/hash-tables.html) — open addressing, FNV-1a, load factor, tombstone handling
- [Crafting Interpreters — Superclasses](https://craftinginterpreters.com/superclasses.html) — copy-down inheritance, OP_INHERIT, super variable as upvalue
- [Crafting Interpreters — Inheritance](https://craftinginterpreters.com/inheritance.html) — breed declaration syntax and method resolution
- [CPython dict implementation](https://github.com/python/cpython/blob/main/Objects/dictobject.c) — Value-keyed hash table design
- [CPython Garbage Collector Design](https://devguide.python.org/garbage_collector/) — reference counting + cycle detection for containers
- [Maranget 2008 — Compiling pattern matching to good decision trees](https://www.cs.tufts.edu/~nr/cs257/archive/luc-maranget/jun08.pdf) — code size tradeoffs for sequential vs decision tree compilation

### Secondary (MEDIUM confidence)
- [Virtual method table — Wikipedia](https://en.wikipedia.org/wiki/Virtual_method_table) — vtable vs copy-down tradeoffs
- [Row-Major vs Column-Major Performance (Modular)](https://www.modular.com/blog/row-major-vs-column-major-matrices-a-performance-analysis-in-mojo-and-numpy) — matrix layout performance
- [PEP 671 — Late-bound function argument defaults](https://peps.python.org/pep-0671/) — call-time vs define-time default evaluation
- [DockYard — Pattern matching at the bytecode level](https://dockyard.com/blog/2018/02/27/what-efficient-pattern-matching-looks-like-at-the-bytecode-level) — BEAM VM compilation strategy reference

---

*Research completed: 2026-02-26*
*Ready for roadmap: yes*
