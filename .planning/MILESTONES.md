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

