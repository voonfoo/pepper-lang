# Requirements: Pepper v1.1

**Defined:** 2026-02-26
**Core Value:** A working compiled language with dog-themed personality that can compile and run real programs end-to-end.

## v1.1 Requirements

Requirements for v1.1 Language Completeness milestone. Each maps to roadmap phases.

### Infrastructure

- [x] **INFRA-01**: Value hashing function (`value_hash`) supports int, float, str, and bool types for use as dict/set keys
- [x] **INFRA-02**: Value-keyed hash table (`ValueTable`) provides O(1) average lookup for any hashable Value
- [x] **INFRA-03**: Container operations properly retain/release heap objects on insert, remove, and overwrite (including ObjArray fix)
- [x] **INFRA-04**: Type name display handles arbitrarily nested compound types without buffer overflow
- [x] **INFRA-05**: Method dispatch on containers uses switch-on-type for extensible multi-type dispatch (`OP_INVOKE` refactor)

### Default Parameters

- [x] **DPARM-01**: User can define functions with trailing default parameter values using `fn f(a: int, b: int = 5)` syntax
- [x] **DPARM-02**: Default values are compile-time constants (int, float, str, bool literals)
- [x] **DPARM-03**: Compiler fills missing arguments with defaults at call site — `f(10)` compiles as `f(10, 5)`
- [x] **DPARM-04**: Type checker validates default value types match parameter annotations
- [x] **DPARM-05**: Non-default parameters cannot follow default parameters (enforced at parse time)

### Dictionaries

- [x] **DICT-01**: User can create dict literals with `{key: value, ...}` syntax and type annotation `dict[K, V]`
- [x] **DICT-02**: User can get values by key with `d[key]` and set values with `d[key] = value`
- [x] **DICT-03**: User can check key existence with `d.has(key)` returning bool
- [x] **DICT-04**: User can remove entries with `d.remove(key)` and get length with `d.length()`
- [x] **DICT-05**: User can retrieve all keys with `d.keys()` returning `[K]` and all values with `d.values()` returning `[V]`
- [x] **DICT-06**: User can safely access keys with `d.get(key, default)` returning default if key missing
- [x] **DICT-07**: Dict keys are restricted to hashable types (int, float, str, bool) — enforced by type checker
- [x] **DICT-08**: Dicts support `bark()`, f-string interpolation, and structural equality (`==`/`!=`)

### Sets

- [x] **SET-01**: User can create set literals with `{value, ...}` syntax and type annotation `set[T]`
- [x] **SET-02**: User can add elements with `s.add(value)` and remove with `s.remove(value)`
- [x] **SET-03**: User can test membership with `s.has(value)` returning bool
- [x] **SET-04**: User can get set size with `s.length()`
- [x] **SET-05**: User can perform set operations: `s.union(other)`, `s.intersect(other)`, `s.diff(other)` — each returns a new set
- [x] **SET-06**: Set elements are restricted to hashable types — enforced by type checker
- [x] **SET-07**: Sets support `bark()`, f-string interpolation, and structural equality

### Tuples

- [x] **TUPL-01**: User can create tuple literals with `(a, b, c)` syntax — type is per-position `(int, str, bool)`
- [x] **TUPL-02**: User can access tuple elements by constant index `t[0]`
- [x] **TUPL-03**: User can destructure tuples with `let (x, y) = t` binding each element to a variable
- [x] **TUPL-04**: Tuples are immutable — mutation rejected at compile time and runtime
- [x] **TUPL-05**: Tuples are hashable when all elements are hashable (can be used as dict keys)
- [x] **TUPL-06**: Tuples support `bark()`, f-string interpolation, and structural equality

### Matrices

- [x] **MATR-01**: User can create matrices with constructor syntax specifying rows and cols
- [x] **MATR-02**: User can access elements with `m.get(row, col)` and set with `m.set(row, col, value)`
- [x] **MATR-03**: User can perform element-wise arithmetic (`+`, `-`, `*`) and matrix multiplication
- [x] **MATR-04**: User can transpose matrices and query dimensions with `m.rows()`, `m.cols()`
- [x] **MATR-05**: Matrices store dense `float` values in flat row-major layout
- [x] **MATR-06**: Matrices support `bark()` with formatted row/column output

### Breed Inheritance

- [x] **INHR-01**: User can define breed inheritance with `breed Dog extends Animal:` syntax
- [x] **INHR-02**: Child breed inherits all parent fields (parent fields come first in memory layout)
- [x] **INHR-03**: Child breed inherits all parent tricks (methods) — accessible without redefinition
- [x] **INHR-04**: Child breed can override parent tricks — child version called on child instances
- [x] **INHR-05**: User can call parent trick from child with `super.method()` syntax
- [x] **INHR-06**: Subtype assignment works: `let a: Animal = Dog(...)` is valid
- [x] **INHR-07**: Type checker validates `extends` references an existing breed and prevents cycles

### Pattern Matching

- [x] **PMTCH-01**: User can pattern match using extended `sniff` with `case` arms for value patterns
- [x] **PMTCH-02**: User can match on type with `case is int:`, `case is Dog:` arms
- [x] **PMTCH-03**: User can use wildcard `_` pattern to match any value
- [x] **PMTCH-04**: User can bind matched values to variables in case arms
- [x] **PMTCH-05**: User can add guard clauses to case arms for conditional matching
- [x] **PMTCH-06**: Pattern matching compiles to sequential cascading jumps (same model as sniff/esniff)

## v2 Requirements

Deferred to future release. Tracked but not in current roadmap.

### Advanced Collections

- **ADVC-01**: Dict iteration with `loop k, v in d:` two-variable unpacking
- **ADVC-02**: Set iteration with `loop v in s:` syntax
- **ADVC-03**: Dict comprehensions
- **ADVC-04**: Ordered dicts preserving insertion order
- **ADVC-05**: User-defined hash protocol for breed instances as dict/set keys
- **ADVC-06**: Sparse matrices and matrix slicing (`m[0:2, 1:3]`)
- **ADVC-07**: `m[r, c]` direct matrix indexing syntax

### Advanced Pattern Matching

- **ADVP-01**: Nested/structural destructuring patterns (`case {key: (x, y)}`)
- **ADVP-02**: Exhaustiveness checking for pattern match arms
- **ADVP-03**: Decision tree compilation for performance-critical patterns

### Advanced Inheritance

- **ADVI-01**: Abstract methods on breed types
- **ADVI-02**: Interface/protocol types

## Out of Scope

| Feature | Reason |
|---------|--------|
| Type inference | Explicit static typing is a core design choice |
| Multiple inheritance | Diamond problem complexity — single inheritance only |
| Dict `{}` as empty set | Ambiguous — empty set requires `set[T]()` syntax |
| Runtime default evaluation | Compile-time constants only for v1.1 — late-bound defaults add complexity |
| VM-side default param filling | Breaks simple call convention — call-site filling keeps OP_CALL invariant |
| Frozen/immutable dicts | Defer to v2+ |
| Implicit type conversions | Subtle bugs — require explicit casting |
| "Did you mean?" suggestions | Nice DX but not language completeness priority |
| Built-in testing framework | Defer to v2+ |

## Traceability

Which phases cover which requirements. Updated during roadmap creation.

| Requirement | Phase | Status |
|-------------|-------|--------|
| INFRA-01 | Phase 8 | Complete |
| INFRA-02 | Phase 8 | Complete |
| INFRA-03 | Phase 8 | Complete |
| INFRA-04 | Phase 8 | Complete |
| INFRA-05 | Phase 8 | Complete |
| DPARM-01 | Phase 8 | Complete |
| DPARM-02 | Phase 8 | Complete |
| DPARM-03 | Phase 8 | Complete |
| DPARM-04 | Phase 8 | Complete |
| DPARM-05 | Phase 8 | Complete |
| DICT-01 | Phase 9 | Complete |
| DICT-02 | Phase 9 | Complete |
| DICT-03 | Phase 9 | Complete |
| DICT-04 | Phase 9 | Complete |
| DICT-05 | Phase 9 | Complete |
| DICT-06 | Phase 9 | Complete |
| DICT-07 | Phase 9 | Complete |
| DICT-08 | Phase 9 | Complete |
| SET-01 | Phase 9 | Complete |
| SET-02 | Phase 9 | Complete |
| SET-03 | Phase 9 | Complete |
| SET-04 | Phase 9 | Complete |
| SET-05 | Phase 9 | Complete |
| SET-06 | Phase 9 | Complete |
| SET-07 | Phase 9 | Complete |
| TUPL-01 | Phase 10 | Complete |
| TUPL-02 | Phase 10 | Complete |
| TUPL-03 | Phase 10 | Complete |
| TUPL-04 | Phase 10 | Complete |
| TUPL-05 | Phase 10 | Complete |
| TUPL-06 | Phase 10 | Complete |
| MATR-01 | Phase 11 | Complete |
| MATR-02 | Phase 11 | Complete |
| MATR-03 | Phase 11 | Complete |
| MATR-04 | Phase 11 | Complete |
| MATR-05 | Phase 11 | Complete |
| MATR-06 | Phase 11 | Complete |
| INHR-01 | Phase 12 | Complete |
| INHR-02 | Phase 12 | Complete |
| INHR-03 | Phase 12 | Complete |
| INHR-04 | Phase 12 | Complete |
| INHR-05 | Phase 12 | Complete |
| INHR-06 | Phase 12 | Complete |
| INHR-07 | Phase 12 | Complete |
| PMTCH-01 | Phase 13 | Complete |
| PMTCH-02 | Phase 13 | Complete |
| PMTCH-03 | Phase 13 | Complete |
| PMTCH-04 | Phase 13 | Complete |
| PMTCH-05 | Phase 13 | Complete |
| PMTCH-06 | Phase 13 | Complete |

**Coverage:**
- v1.1 requirements: 50 total (5 INFRA + 5 DPARM + 8 DICT + 7 SET + 6 TUPL + 6 MATR + 7 INHR + 6 PMTCH)
- Mapped to phases: 50
- Unmapped: 0 ✓

---
*Requirements defined: 2026-02-26*
*Last updated: 2026-02-26 after roadmap creation (traceability complete)*
