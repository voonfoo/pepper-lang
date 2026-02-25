# Requirements: Pepper

**Defined:** 2026-02-24
**Core Value:** A working compiled language with dog-themed personality that can compile and run real programs end-to-end.

## v1 Requirements

Requirements for initial release. Each maps to roadmap phases.

### Compiler Pipeline

- [x] **COMP-01**: Lexer tokenizes all Pepper keywords, operators, literals, and indentation (INDENT/DEDENT tokens)
- [x] **COMP-02**: Parser produces AST from indentation-based syntax with INDENT/DEDENT tokens
- [x] **COMP-03**: Type checker validates all types at compile time with clear error messages
- [x] **COMP-04**: Bytecode compiler generates Pepper bytecode from typed AST
- [x] **COMP-05**: Stack-based VM executes Pepper bytecode with separate value and call stacks

### Primitives

- [x] **PRIM-01**: User can declare immutable variables with `let` and mutable variables with `mut`
- [x] **PRIM-02**: Language supports `int` (64-bit signed), `float` (64-bit IEEE 754), `bool` (`good`/`bad`), and `str` (immutable, heap-allocated) types
- [x] **PRIM-03**: Arithmetic operators (`+`, `-`, `*`, `/`, `%`) work on numeric types with type checking
- [x] **PRIM-04**: Comparison operators (`==`, `!=`, `<`, `>`, `<=`, `>=`) work with type checking
- [x] **PRIM-05**: Logical operators (`and`, `or`, `not`) with short-circuit evaluation
- [x] **PRIM-06**: Line comments with `#`

### Control Flow

- [x] **FLOW-01**: Conditionals with `sniff`/`esniff`/`else` branching
- [x] **FLOW-02**: Range-based loops with `loop i in 1..n` syntax
- [x] **FLOW-03**: While-style loops with `loop while condition:` syntax
- [x] **FLOW-04**: `sit` (break) and `stay` (continue) for loop control
- [x] **FLOW-05**: Early return from functions with `fetch`

### Functions

- [x] **FUNC-01**: Function definitions with `fn`, typed parameters, and return type annotations
- [x] **FUNC-02**: Function calls with compile-time argument count and type validation
- [x] **FUNC-03**: Recursion via call stack with stack overflow protection
- [x] **FUNC-04**: Closures that capture variables from enclosing scope via upvalue tracking

### Data Structures

- [x] **DATA-01**: Dynamic arrays with typed elements (`[int]`), indexing, push, pop, length
- [x] **DATA-02**: String operations: length, indexing, slicing, contains, split, join, concatenation
- [x] **DATA-03**: `breed` definitions with named fields, methods, and instantiation

### I/O & Standard Library

- [x] **IO-01**: `bark()` prints any type to stdout with automatic string conversion
- [x] **IO-02**: Input function reads a line from stdin and returns `str`
- [x] **IO-03**: String interpolation with f-string syntax (e.g., `bark(f"Found {count} bones")`)
- [x] **IO-04**: Module system with `retrieve` for importing other Pepper files (file-based modules)
- [x] **IO-05**: Standard library modules: `math` (abs, min, max, pow), `str` (utilities), `io` (file read/write)

### Developer Experience

- [x] **DX-01**: Elm/Rust-quality error messages with dog personality, source snippets, and line/column info
- [x] **DX-02**: Script execution mode via `pepper run file.pepper`
- [x] **DX-03**: Stack traces on runtime errors showing function names and line numbers
- [x] **DX-04**: Interactive REPL for expression evaluation and exploration

## v2 Requirements

Deferred to future release. Tracked but not in current roadmap.

### Advanced Type System

- **TYPE-01**: Type inference for local variables (`let x = 5` without annotation)
- **TYPE-02**: Default parameter values for functions
- **TYPE-03**: Generics/parametric polymorphism

### Advanced Data Structures

- **ADVD-01**: Dictionaries/maps with typed keys and values (`{str: int}`)
- **ADVD-02**: Pattern matching extending `sniff` for type/value patterns
- **ADVD-03**: Single inheritance for `breed` types

### Advanced DX

- **ADVX-01**: "Did you mean?" suggestions using Levenshtein distance
- **ADVX-02**: Built-in testing framework
- **ADVX-03**: Bytecode disassembler (`--disassemble` flag)

### Self-Hosting

- **SELF-01**: Pepper compiler rewritten in Pepper, compiling itself

## Out of Scope

| Feature | Reason |
|---------|--------|
| Garbage collector (tracing GC) | Massive complexity -- reference counting sufficient for v1 |
| Concurrency/async | Single-threaded VM is fine for v1; colored function problem adds huge complexity |
| Exception-based error handling | Hidden control flow, complex stack unwinding -- use Result-style returns |
| Operator overloading | Confusing semantics -- named methods on `breed` types instead |
| Macros/metaprogramming | Years to stabilize -- not appropriate for v1 |
| Multiple inheritance | Diamond problem complexity -- single inheritance only if needed |
| Implicit type conversions | Subtle bugs -- require explicit casting |
| Unicode variable names | Complicates lexer -- ASCII identifiers, UTF-8 string content |
| Package manager | No community yet -- file-based imports sufficient |
| IDE/editor plugins | No language to highlight yet -- defer to v2+ |
| Mobile/embedded targets | Cross-platform desktop is sufficient scope |

## Traceability

Which phases cover which requirements. Updated during roadmap creation.

| Requirement | Phase | Status |
|-------------|-------|--------|
| COMP-01 | Phase 1 | Complete |
| COMP-02 | Phase 2 | Complete |
| COMP-03 | Phase 3 | Complete |
| COMP-04 | Phase 4 | Complete |
| COMP-05 | Phase 4 | Complete |
| PRIM-01 | Phase 4 | Complete |
| PRIM-02 | Phase 4 | Complete |
| PRIM-03 | Phase 4 | Complete |
| PRIM-04 | Phase 4 | Complete |
| PRIM-05 | Phase 4 | Complete |
| PRIM-06 | Phase 4 | Complete |
| FLOW-01 | Phase 5 | Complete |
| FLOW-02 | Phase 5 | Complete |
| FLOW-03 | Phase 5 | Complete |
| FLOW-04 | Phase 5 | Complete |
| FLOW-05 | Phase 5 | Complete |
| FUNC-01 | Phase 5 | Complete |
| FUNC-02 | Phase 5 | Complete |
| FUNC-03 | Phase 5 | Complete |
| FUNC-04 | Phase 6 | Complete |
| DATA-01 | Phase 6 | Complete |
| DATA-02 | Phase 6 | Complete |
| DATA-03 | Phase 6 | Complete |
| IO-01 | Phase 4 | Complete |
| IO-02 | Phase 7 | Complete |
| IO-03 | Phase 6 | Complete |
| IO-04 | Phase 7 | Complete |
| IO-05 | Phase 7 | Complete |
| DX-01 | Phase 7 | Complete |
| DX-02 | Phase 4 | Complete |
| DX-03 | Phase 4 | Complete |
| DX-04 | Phase 7 | Complete |

**Coverage:**
- v1 requirements: 32 total
- Mapped to phases: 32
- Unmapped: 0

---
*Requirements defined: 2026-02-24*
*Last updated: 2026-02-25 after 07-03 plan completion*
