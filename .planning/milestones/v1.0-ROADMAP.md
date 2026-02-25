# Roadmap: Pepper

## Overview

Pepper is a statically-typed, compiled programming language with Python-like indentation syntax and dog-themed keywords, bootstrapped from C. The roadmap follows the compilation pipeline's natural dependency chain: each stage of the pipeline (lexer, parser, type checker, bytecode compiler, VM) must work before the next can begin. Phases 1-4 form the critical path to the first "hello world" end-to-end execution. Phases 5-6 add language completeness (control flow, functions, collections, closures). Phase 7 delivers the module system, standard library, REPL, and error message polish that make Pepper usable for real programs.

## Phases

**Phase Numbering:**
- Integer phases (1, 2, 3): Planned milestone work
- Decimal phases (2.1, 2.2): Urgent insertions (marked with INSERTED)

Decimal phases appear between their surrounding integers in numeric order.

- [x] **Phase 1: Foundation & Lexer** - Cross-platform build system, core infrastructure, and a fully-tested indentation-aware lexer
- [x] **Phase 2: Parser & AST** - Recursive descent parser producing a complete AST from all Pepper syntax constructs
- [x] **Phase 3: Type Checker** - Static type checking with error recovery, symbol table, and clear compile-time error messages (completed 2026-02-25)
- [x] **Phase 4: Bytecode Compiler & VM** - Bytecode generation and stack-based VM executing the first end-to-end Pepper programs
- [x] **Phase 5: Control Flow & Functions** - Conditionals, loops, function definitions/calls, recursion, and early return (completed 2026-02-25)
- [x] **Phase 6: Collections, Closures & Breed** - Arrays, string operations, closures with upvalue capture, and breed (struct) with methods (completed 2026-02-25)
- [x] **Phase 7: Modules, Standard Library & Polish** - Module system, standard library, REPL, stdin input, and Elm/Rust-quality error messages (completed 2026-02-25)

## Phase Details

### Phase 1: Foundation & Lexer
**Goal**: A developer can build the project on any platform and the lexer correctly tokenizes all Pepper source code including indentation-based scoping
**Depends on**: Nothing (first phase)
**Requirements**: COMP-01
**Success Criteria** (what must be TRUE):
  1. Project builds and tests pass on Windows, Linux, and macOS from a single CMake configuration
  2. Lexer produces correct token stream for all Pepper keywords, operators, literals, and identifiers
  3. Lexer emits INDENT and DEDENT tokens that correctly represent indentation-based scoping, including edge cases (blank lines, comment-only lines, EOF-triggered DEDENT, mixed tabs/spaces rejection)
  4. Lexer errors include line number, column number, and a descriptive message
**Plans**: 3 plans

Plans:
- [x] 01-01-PLAN.md -- Project scaffold, build system, CI, core data structures, token type definitions
- [x] 01-02-PLAN.md -- Core lexer scanner (keywords, operators, identifiers, literals, comments) via TDD
- [x] 01-03-PLAN.md -- INDENT/DEDENT indentation tokenization and error recovery via TDD

### Phase 2: Parser & AST
**Goal**: The parser consumes the lexer's token stream and produces a correct, complete AST for all Pepper syntax constructs
**Depends on**: Phase 1
**Requirements**: COMP-02
**Success Criteria** (what must be TRUE):
  1. Parser produces correct AST nodes for variable declarations, assignments, expressions, function definitions, control flow, and breed definitions
  2. Parser correctly handles indentation-based block scoping via INDENT/DEDENT tokens (no curly braces or explicit end markers)
  3. Expression parsing respects operator precedence and associativity for all arithmetic, comparison, and logical operators
  4. Parser errors include source location and meaningful descriptions (e.g., "expected expression, got 'sniff'")
**Plans**: 3 plans

Plans:
- [x] 02-01-PLAN.md -- AST node definitions, parser infrastructure, and Pratt expression parsing (TDD)
- [x] 02-02-PLAN.md -- Statement and declaration parsing with error recovery and f-string parsing (TDD)
- [x] 02-03-PLAN.md -- Top-level parse() entry point, AST debug printer, and integration tests

### Phase 3: Type Checker
**Goal**: The type checker validates all types at compile time, catching type errors before bytecode generation, with error recovery that reports multiple errors per compilation
**Depends on**: Phase 2
**Requirements**: COMP-03
**Success Criteria** (what must be TRUE):
  1. Type checker catches type mismatches (e.g., adding int to str) and reports clear errors with source location
  2. Type checker validates function signatures: parameter types, return types, and argument count at call sites
  3. Type checker uses an error/poison type that prevents cascading errors -- multiple independent type errors are all reported in a single compilation
  4. Type checker builds a hierarchical symbol table that resolves variable references across nested scopes
**Plans**: 2 plans

Plans:
- [x] 03-01-PLAN.md -- Type system infrastructure, symbol table, expression/variable type checking (TDD)
- [ ] 03-02-PLAN.md -- Two-pass function handling, control flow checking, return analysis, bark() built-in, integration tests (TDD)

### Phase 4: Bytecode Compiler & VM
**Goal**: Users can write, compile, and execute simple Pepper programs end-to-end -- the first working "bark('Hello, world!')" from source to output
**Depends on**: Phase 3
**Requirements**: COMP-04, COMP-05, PRIM-01, PRIM-02, PRIM-03, PRIM-04, PRIM-05, PRIM-06, IO-01, DX-02, DX-03
**Success Criteria** (what must be TRUE):
  1. User can run `pepper run file.poodle` and see program output on stdout
  2. User can declare immutable (`let`) and mutable (`mut`) variables of all primitive types (int, float, bool, str) and perform arithmetic, comparison, and logical operations on them
  3. `bark()` prints any primitive type to stdout with automatic string conversion
  4. Runtime errors produce stack traces with function names and line numbers
  5. Comments with `#` are ignored by the compiler
**Plans**: 4 plans

Plans:
- [x] 04-01-PLAN.md -- Bytecode infrastructure: opcodes, chunk, value system, ObjString, disassembler (TDD)
- [x] 04-02-PLAN.md -- AST-walking bytecode compiler for expressions, operators, variables, bark (TDD)
- [x] 04-03-PLAN.md -- Stack-based VM execution engine with runtime error handling (TDD)
- [x] 04-04-PLAN.md -- CLI entry point (pepper run), full pipeline integration, end-to-end tests

### Phase 5: Control Flow & Functions
**Goal**: Users can write Pepper programs with conditionals, loops, and functions -- the language can compile and run the FizzBuzz example from PROJECT.md
**Depends on**: Phase 4
**Requirements**: FLOW-01, FLOW-02, FLOW-03, FLOW-04, FLOW-05, FUNC-01, FUNC-02, FUNC-03
**Success Criteria** (what must be TRUE):
  1. User can write `sniff`/`esniff`/`else` conditionals that branch correctly based on boolean expressions
  2. User can write `loop i in 1..n` range-based loops and `loop while condition:` while-style loops, with `sit` (break) and `stay` (continue) working correctly
  3. User can define functions with `fn`, typed parameters, and return type annotations, call them with compile-time validation of argument count and types, and use `fetch` for early return
  4. Recursive functions work correctly with stack overflow protection (clear error on deep recursion)
  5. The FizzBuzz example program from PROJECT.md compiles and produces correct output
**Plans**: 2 plans

Plans:
- [ ] 05-01-PLAN.md -- ObjFunction, compiler restructure, checker loop_depth, control flow bytecode emission (conditionals, loops, break/continue, return)
- [ ] 05-02-PLAN.md -- Function definition compilation, VM call/return dispatch, stack overflow protection, FizzBuzz integration

### Phase 6: Collections, Closures & Breed
**Goal**: Users can work with arrays, rich string operations, first-class functions with closures, and user-defined data types -- the language supports real programs beyond toy examples
**Depends on**: Phase 5
**Requirements**: FUNC-04, DATA-01, DATA-02, DATA-03, IO-03
**Success Criteria** (what must be TRUE):
  1. User can create typed arrays (`[int]`), access elements by index, and use push, pop, and length operations
  2. User can perform string operations: length, indexing, slicing, contains, split, join, and concatenation
  3. User can use string interpolation with f-string syntax (e.g., `bark(f"Found {count} bones")`)
  4. User can define closures that capture variables from enclosing scopes, and pass functions as values
  5. User can define `breed` types with named fields and methods, and create instances of them
**Plans**: 4 plans

Plans:
- [ ] 06-01-PLAN.md -- F-string interpolation, string operations (length, contains, slice, indexing), OP_INVOKE method dispatch infrastructure
- [ ] 06-02-PLAN.md -- Arrays: ObjArray type, compound PepperType, array methods (push, pop, length), split/join
- [ ] 06-03-PLAN.md -- Closures: ObjClosure/ObjUpvalue, upvalue capture by reference, all functions become closures
- [ ] 06-04-PLAN.md -- Breed types: ObjClass/ObjInstance, named-argument construction, trick methods, paw self-reference

### Phase 7: Modules, Standard Library & Polish
**Goal**: Users have a complete, polished language with a module system, standard library, REPL, and error messages that are genuinely helpful and fun
**Depends on**: Phase 6
**Requirements**: IO-02, IO-04, IO-05, DX-01, DX-04
**Success Criteria** (what must be TRUE):
  1. User can import other Pepper files with `retrieve` and use their exported definitions
  2. User can use standard library modules: `math` (abs, min, max, pow), `str` (utilities), `io` (file read/write)
  3. User can read a line from stdin using an input function
  4. User can launch an interactive REPL for expression evaluation and exploration
  5. Compile-time and runtime error messages include source snippets, line/column info, and dog-themed personality (e.g., "Ruh-roh! Expected int but got str on line 7")
**Plans**: 5 plans

Plans:
- [ ] 07-01-PLAN.md -- ObjNative infrastructure, input() built-in, native function dispatch in VM
- [ ] 07-02-PLAN.md -- Shared diagnostic module with ANSI color, dog-themed error prefixes, Rust-style source snippets
- [ ] 07-03-PLAN.md -- Module system: retrieve/from syntax, OP_IMPORT, file module loading, circular import detection
- [ ] 07-04-PLAN.md -- Standard library modules: math (14 functions + PI/E), str (12 functions), io (7 functions)
- [ ] 07-05-PLAN.md -- Interactive REPL with linenoise, expression display, multi-line input, updated CLI invocation

## Progress

**Execution Order:**
Phases execute in numeric order: 1 -> 2 -> 3 -> 4 -> 5 -> 6 -> 7

| Phase | Plans Complete | Status | Completed |
|-------|----------------|--------|-----------|
| 1. Foundation & Lexer | 3/3 | Complete | 2026-02-24 |
| 2. Parser & AST | 3/3 | Complete | 2026-02-25 |
| 3. Type Checker | 2/2 | Complete | 2026-02-25 |
| 4. Bytecode Compiler & VM | 4/4 | Complete | 2026-02-25 |
| 5. Control Flow & Functions | 2/2 | Complete | 2026-02-25 |
| 6. Collections, Closures & Breed | 4/4 | Complete    | 2026-02-25 |
| 7. Modules, Standard Library & Polish | 5/5 | Complete    | 2026-02-25 |
