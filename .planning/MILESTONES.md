# Milestones

## v1.0 MVP (Shipped: 2026-02-26)

**Phases completed:** 7 phases, 23 plans
**Timeline:** 2 days (2026-02-25 → 2026-02-26)
**Commits:** 93
**Lines of code:** 21,028 C (22,904 including vendored libs)

**Delivered:** A fully working statically-typed programming language with dog-themed keywords, compiling from source to custom bytecode and executing on a stack-based VM.

**Key accomplishments:**
1. Full compilation pipeline: indentation-aware lexer → recursive descent parser → static type checker → bytecode compiler → stack-based VM
2. Complete type system with poison-type error recovery, multi-error reporting, and hierarchical symbol tables
3. All core language features: variables (let/mut), functions with closures, conditionals (sniff/esniff/else), loops (range + while), break/continue, early return
4. Data structures: typed arrays with methods, string operations with UTF-8 support, breed (struct) types with named fields and methods
5. Module system with `retrieve` imports, circular import detection, and file-based module caching
6. Standard library: math (14 functions + PI/E), str (12 functions), io (7 functions)
7. Interactive REPL with linenoise line editing and Elm/Rust-quality diagnostic messages with dog personality

**Git range:** Initial commit → 8eedb47

**Phase breakdown:**

| Phase | Name | Plans | Duration |
|-------|------|-------|----------|
| 1 | Foundation & Lexer | 3 | 30min |
| 2 | Parser & AST | 3 | 29min |
| 3 | Type Checker | 2 | 9min |
| 4 | Bytecode Compiler & VM | 4 | 24min |
| 5 | Control Flow & Functions | 2 | 18min |
| 6 | Collections, Closures & Breed | 4 | 38min |
| 7 | Modules, Standard Library & Polish | 5 | 104min |

---


## v1.1 Language Completeness (Shipped: 2026-02-26)

**Phases completed:** 6 phases, 16 plans
**Timeline:** 2 days (2026-02-25 → 2026-02-26)
**Commits:** 59
**Lines of code:** 28,771 C (+7,743 from v1.0)

**Delivered:** Rich data structures (dicts, sets, tuples, matrices), breed inheritance with virtual dispatch, and pattern matching — making Pepper feel like a complete language.

**Key accomplishments:**
1. Foundation infrastructure: value hashing (SplitMix64/FNV-1a), ValueTable, retain/release lifecycle, dynamic type_name_full with StringBuffer
2. Default parameters with trailing optional params and call-site filling
3. Full dict[K,V] and set[T] types with literal syntax, all methods, structural equality, and for-each iteration
4. Immutable tuple types with destructuring, hashability for dict keys, and structural equality
5. 2D matrix type with arithmetic operators, transpose, dot product, determinant, literal syntax, and convenience constructors
6. Single breed inheritance with copy-down dispatch, field inheritance, trick overriding, and super calls
7. Pattern matching (dig/bone) with value, type, wildcard, binding, and guard patterns compiled to cascading jumps

**Git range:** fa5a7a8 → 178a3d5

**Phase breakdown:**

| Phase | Name | Plans | Duration |
|-------|------|-------|----------|
| 8 | Foundation Infrastructure + Default Parameters | 4 | 28min |
| 9 | Dictionaries + Sets | 3 | 30min |
| 10 | Tuples | 2 | 15min |
| 11 | Matrices | 3 | 21min |
| 12 | Breed Inheritance | 2 | 11min |
| 13 | Pattern Matching | 2 | 12min |

---

