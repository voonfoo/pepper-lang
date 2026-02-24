# Project Research Summary

**Project:** Pepper
**Domain:** Compiled programming language with custom bytecode VM, bootstrapped from C
**Researched:** 2026-02-24
**Confidence:** HIGH

## Executive Summary

Pepper is a statically-typed, indentation-based programming language with dog-themed keywords that compiles to custom bytecode running on a stack-based VM, with the initial compiler and VM bootstrapped from C. This is a well-understood domain with decades of prior art. The recommended approach follows the proven compilation pipeline pattern: Lexer (with INDENT/DEDENT token injection for indentation) -> Recursive Descent Parser (with Pratt parsing for expressions) -> AST -> Type Checker -> Bytecode Compiler -> Stack-Based VM. The entire system should be built in pure C17 with zero external runtime dependencies, using CMake for cross-platform builds, and the Unity framework for testing. Every data structure (hash tables, dynamic arrays, arena allocators, string interning) should be hand-written and purpose-built for compiler workloads.

Pepper's genuine differentiators are the combination of Python-like indentation syntax with static typing (only Nim does this well, and Nim compiles to C rather than bytecode) and the dog-themed keyword personality that makes the language memorable and shareable. The multi-pass compilation pipeline (as opposed to clox's single-pass approach) is mandatory because static typing requires a separate type-checking pass with forward reference resolution. Reference counting is the right memory management choice for v1, deferring tracing GC complexity to v2.

The primary risks are: (1) the indentation-based lexer, which is the single hardest parsing challenge and must handle dozens of edge cases before any parser work begins; (2) memory ownership in C, which requires an explicit ownership model (arenas for compiler phases, reference counting for VM runtime objects) decided before the first malloc; and (3) the type checker, which must be designed from the start with error recovery (an "error/poison type" that absorbs cascading errors) to avoid the "one error at a time" anti-pattern that kills developer experience. All three risks are well-documented with known solutions -- they require discipline, not invention.

## Key Findings

### Recommended Stack

Pure C17 with zero external runtime dependencies is the correct choice. C17 is supported by all three target compilers (GCC 15, Clang 22, MSVC 2022+), and C23 is too new for cross-platform use. CMake 4.x with Ninja as the build executor provides the best cross-platform build story. Unity (ThrowTheSwitch) v2.6.1 is the right test framework -- it is pure ANSI C, single-file, zero-dependency, and cross-platform (unlike Check which requires fork/POSIX).

**Core technologies:**
- **C17**: Implementation language -- maximum portability, all compilers support it, zero dependency bootstrap
- **CMake 4.x + Ninja**: Build system -- de facto standard for cross-platform C, generates native builds for all targets
- **Unity 2.6.1**: Testing -- pure C, single file, cross-platform, rich assertion macros
- **clang-format + clang-tidy**: Code quality -- enforce style consistency and catch bugs at source level
- **ASan + UBSan**: Memory and UB detection -- built into all three compilers, non-negotiable for a C project
- **No external libraries**: All data structures hand-written (hash tables, dynamic arrays, arenas, string interning) -- this is a compiler, not a web app

**Critical version requirements:** CMake minimum 3.20 (C17 standard support). GCC 13+ for solid sanitizer support. MSVC requires VS 2019 16.8+ for `/std:c17`.

### Expected Features

**Must have (table stakes -- the language does not work without these):**
- Full compilation pipeline: lexer, parser, type checker, bytecode compiler, VM
- Primitive types: `int`, `float`, `bool` (`good`/`bad`), `str`, `none`
- Variables: `let` (immutable) and `mut` (mutable) bindings with type annotations
- Control flow: `sniff`/`esniff`/`else` conditionals, `loop` with ranges, `sit` (break), `stay` (continue)
- Functions: `fn` definitions with typed parameters, `fetch` (return), recursion
- Output: `bark()` for printing to stdout
- Basic error messages with line numbers for compile-time and runtime errors
- Script execution mode: `pepper run file.pepper`

**Should have (differentiators -- what makes someone choose Pepper):**
- Dog-themed keywords with personality (already designed, zero extra implementation cost)
- Python-like indentation + static typing (rare combination, genuine differentiator)
- Excellent error messages with dog personality ("Ruh-roh! Expected int but got str")
- Arrays/lists with typed syntax (`[int]`)
- String interpolation (f-string style)
- Closures / first-class functions
- `breed` (struct/class) with methods
- REPL with interactive exploration
- Type inference for locals (`let x = 5` without annotation)

**Defer (v2+):**
- Dictionaries/maps, pattern matching, inheritance, generics, interfaces/traits
- Concurrency/async, macros/metaprogramming, operator overloading
- Full tracing GC, self-hosting compiler, package manager, IDE plugins

### Architecture Approach

The architecture follows the standard compiled-language-to-bytecode pipeline used by Java, Python, Lua, and Ruby. Each stage is a pure transformation consuming one IR and producing the next. The project should use a flat `src/` directory (~20 files), with one `.h/.c` pair per major component, enforcing component boundaries at the C include level. The build order follows six layers: Foundation (common types, memory, errors) -> Lexer -> Parser/AST -> Type Checker/Symbol Table -> Bytecode Compiler/Chunks -> VM/Objects/Built-ins.

**Major components:**
1. **Lexer** -- tokenizes source with INDENT/DEDENT injection for indentation-based scoping; uses Python's offside rule algorithm
2. **Parser** -- recursive descent with Pratt parsing for expressions; produces AST
3. **Type Checker** -- two-pass: collect declarations, then check usages; builds hierarchical symbol table with scope chain
4. **Bytecode Compiler** -- walks annotated AST, emits instructions into Chunk structures; manages constant pool and local variable slot assignments
5. **Virtual Machine** -- stack-based execution with separate value stack and call frame stack; tagged union value representation; switch-dispatch loop
6. **Error Reporter** -- shared across all phases; accumulates errors for batch reporting with source context

### Critical Pitfalls

1. **Indentation lexer edge cases** -- The lexer must handle blank lines, comment-only lines, EOF-triggered DEDENT, continuation lines inside brackets, mixed tabs/spaces (reject them), and files without trailing newlines. Study Python's lexical analysis spec. Build 30+ edge case tests before writing the parser. This is the single most likely source of cascading failures.

2. **Memory ownership chaos in C** -- Every heap allocation needs a clear owner. Use arena allocation for compiler phases (allocate during phase, free entire arena at phase end) and reference counting for VM runtime objects. Decide the ownership model before the first malloc. Run ASan and Valgrind in CI from day one.

3. **Type checker that stops at first error** -- Design an "error/poison type" from the start that propagates without generating further errors. Record all errors, report all at once. Limit cascading by not re-reporting errors for previously-unresolved identifiers. This is core usability, not polish.

4. **Conflating data stack and call stack in VM** -- Use two separate stacks from the start: a value/operand stack and a call frame stack. Native/intrinsic functions must never call back into the VM interpreter loop. Retrofitting separate stacks is effectively a VM rewrite.

5. **Fixed-size VM stack without overflow checking** -- Check bounds on every push and every call frame allocation. Emit a clear runtime error ("stack overflow at line X") instead of silently corrupting memory. Initialize stack memory to sentinel values in debug mode.

## Implications for Roadmap

Based on combined research, the project has a clear dependency chain that dictates phase ordering. The compilation pipeline is strictly sequential, and each phase depends on the previous one working correctly.

### Phase 1: Project Foundation and Lexer

**Rationale:** Nothing works without the build system and the lexer. The indentation-based lexer is the single hardest front-end challenge and must be rock-solid before parser work begins. Memory model and error infrastructure must be established from the start because retrofitting either is extremely painful.
**Delivers:** Cross-platform build system (CMake + Ninja), test infrastructure (Unity + CTest), core data structures (dynamic arrays, hash tables, arena allocator), string interning, error reporting framework, and a fully-tested lexer with INDENT/DEDENT token injection handling all edge cases.
**Addresses features:** Build system setup, dog-themed token recognition, indentation handling
**Avoids pitfalls:** Indentation lexer edge cases (Pitfall 1), memory ownership chaos (Pitfall 6), no test suite from the start

### Phase 2: Parser and Type Checker

**Rationale:** The parser consumes lexer output and produces the AST, which the type checker annotates. These two components form the entire front-end. The type checker is mandatory for Pepper (unlike dynamically-typed Lox) because static types require a separate pass with forward reference resolution. The type checker must have error recovery designed in from the start.
**Delivers:** Recursive descent parser with Pratt parsing for expressions, AST node definitions, type representation, hierarchical symbol table with scope chain, two-pass type checker (collect declarations, then check usages) with error/poison type for recovery.
**Addresses features:** All grammar constructs (variables, functions, control flow, expressions), static type checking, type annotations, type errors at compile time
**Avoids pitfalls:** Type checker stops at first error (Pitfall 4), mixing indentation logic into parser (anti-pattern 2), skipping AST / single-pass compilation (anti-pattern 1)

### Phase 3: Bytecode Compiler

**Rationale:** With a typed AST in hand, the compiler can emit bytecode. The bytecode format must include versioning, a constant pool, and source line mapping from the start. Consider a simple linearized IR between AST and bytecode to keep the emitter maintainable and enable future optimization passes.
**Delivers:** Opcode definition, bytecode chunk format (with version header, constant pool, line number table), bytecode compiler that walks annotated AST and emits instructions, bytecode disassembler for debugging.
**Addresses features:** Bytecode generation for all language constructs, constant pool management, local variable slot assignment
**Avoids pitfalls:** No bytecode versioning/debug info (Pitfall 7), no IR between AST and bytecode (Pitfall 2), constant pool overflow (plan for OP_CONSTANT_LONG)

### Phase 4: Virtual Machine and Core Runtime

**Rationale:** The VM is the execution engine. It must have separate value and call frame stacks from the start, overflow checking on every operation, and a tagged union value representation. This phase produces the first end-to-end "hello world" -- connecting the entire pipeline from source to execution.
**Delivers:** Stack-based VM with fetch-decode-execute loop, separate value stack and call frame stack, tagged union values for primitives, heap-allocated objects (strings), reference counting for memory management, `bark()` built-in, script execution mode (`pepper run file.pepper`).
**Addresses features:** VM execution, primitive types (int, float, bool, str), variables (let, mut), `bark()` output, script execution, basic runtime error messages with stack traces
**Avoids pitfalls:** Conflated data/call stacks (Pitfall 3), fixed-size stack without overflow checking (Pitfall 5), memory management without ownership model (Pitfall 6)

### Phase 5: Control Flow, Functions, and Language Completeness

**Rationale:** With the basic pipeline proven end-to-end, this phase adds all remaining P1 (table-stakes) language features. Control flow requires jump instructions in bytecode. Functions require call frames, parameter passing, and return values. This phase delivers a language that can compile the FizzBuzz example from PROJECT.md.
**Delivers:** Conditionals (`sniff`/`esniff`/`else`), loops (`loop` with ranges, `sit`, `stay`), functions (`fn` with typed parameters, `fetch`), recursion, compound expressions.
**Addresses features:** All P1 control flow, all P1 function features, the FizzBuzz benchmark program
**Avoids pitfalls:** Zero-argument function handling, variable shadowing in nested scopes, temporary value cleanup on stack

### Phase 6: Collections, Closures, and Breed

**Rationale:** These are the P2 features that make the language usable for real programs beyond toy examples. Arrays require the reference counting system to be solid. Closures require upvalue tracking (well-documented in Crafting Interpreters ch. 25). `breed` requires hash tables for field storage. These all depend on the core pipeline being stable.
**Delivers:** Arrays/lists with typed syntax, string operations and interpolation, closures with upvalue capture, `breed` (struct) with fields and methods, type inference for locals.
**Addresses features:** Arrays, string interpolation, closures, breed, type inference for locals
**Avoids pitfalls:** Reference cycle leaks (known limitation for v1, document it), string concatenation performance (use builder pattern)

### Phase 7: Module System, Standard Library, and Polish

**Rationale:** The module system (`retrieve`) requires file I/O in the compiler and separate compilation per module. The standard library requires the module system. REPL requires the entire pipeline working. Quality error messages are a cross-cutting improvement best done after all features exist. This is the launch-readiness phase.
**Delivers:** Module system (`retrieve` for importing Pepper files), standard library modules (`math`, `str`, `io`), REPL, Elm/Rust-quality error messages with dog personality, "did you mean?" suggestions, input from stdin, basic file I/O.
**Addresses features:** Module system, standard library, REPL, quality error messages, input, file I/O, default parameter values
**Avoids pitfalls:** Circular import resolution, inconsistent behavior between REPL and file execution, dog-themed keyword confusion in error messages

### Phase Ordering Rationale

- **Phases 1-4 form the critical path** to a working "hello world" and must be sequential -- each layer depends on the previous.
- **Phase 5 is separated from Phase 4** because the VM and core runtime should be proven working with simple expressions before adding the complexity of jumps, calls, and frames.
- **Phase 6 groups features by shared infrastructure** -- arrays, closures, and breeds all depend on solid reference counting and hash tables.
- **Phase 7 is last because modules, stdlib, and REPL all require the entire pipeline** to be feature-complete.
- **Error message quality is invested incrementally** -- basic errors from Phase 1, improving through every phase, with a dedicated polish pass in Phase 7.

### Research Flags

Phases likely needing deeper research during planning:
- **Phase 1 (Lexer):** The indentation lexer has known complexity. Study Python's lexical analysis spec in detail. Plan for 30+ edge case tests. Consider the CPython tokenizer source as reference.
- **Phase 2 (Type Checker):** Type checking with error recovery and forward references is non-trivial. Research how Elm and Rust handle error propagation in their type checkers. The two-pass approach (collect then check) needs careful design.
- **Phase 3 (Bytecode Compiler):** The IR design decision (whether to insert a linearized IR between AST and bytecode) needs evaluation. Starting without IR is acceptable if the emitter stays under 500 lines; plan the boundary for when complexity grows.
- **Phase 6 (Closures):** Upvalue tracking is well-documented but subtle. Crafting Interpreters ch. 25 is the authoritative reference.

Phases with standard patterns (skip deeper research):
- **Phase 4 (VM):** Stack-based bytecode VMs are thoroughly documented. Crafting Interpreters provides a near-complete reference implementation. Follow the pattern.
- **Phase 5 (Control Flow / Functions):** Jump instructions and call frames are standard compiler patterns with no ambiguity in implementation.

## Confidence Assessment

| Area | Confidence | Notes |
|------|------------|-------|
| Stack | HIGH | All tools verified with current versions. C17 + CMake + Unity is a proven combination. Zero ambiguity in technology choices. |
| Features | HIGH | Well-established domain with decades of prior art (Lox, Lua, Nim, Wren). Feature priorities are clear. MVP definition is concrete (FizzBuzz example). |
| Architecture | HIGH | The pipeline pattern (Lexer -> Parser -> Type Checker -> Compiler -> VM) is the industry standard. Source material includes Crafting Interpreters, CPython internals, and academic papers. |
| Pitfalls | HIGH | Every pitfall identified has been encountered and documented by multiple compiler projects. Prevention strategies are proven. The "Every VM tutorial" gist and Crafting Interpreters cover the critical ones. |

**Overall confidence:** HIGH

This is a well-trodden domain. The fundamental patterns are proven across hundreds of language implementations. The risk is not in choosing the wrong approach -- it is in execution discipline: following through on the ownership model, writing tests from day one, handling edge cases in the lexer, and designing error recovery into the type checker.

### Gaps to Address

- **IR design between AST and bytecode:** Research recommends it but the exact format is not specified. Decision can be deferred to Phase 3 planning -- start without IR if the emitter stays simple, introduce it when complexity demands.
- **Reference counting cycle handling:** Known limitation for v1 (cycles will leak). Document which language constructs can create cycles (closures capturing each other, circular breed references) and whether to warn users or defer entirely.
- **Exact bytecode instruction set:** The opcode set needs detailed design during Phase 3. Start with the clox instruction set as a baseline and extend for static types, ranges, and indentation-related constructs.
- **Module compilation model:** Whether modules compile independently or as part of a single compilation unit affects architecture. Decide during Phase 7 planning.
- **REPL compilation strategy:** Compiling expressions on-the-fly in a bytecode-compiled language requires wrapping each input in a compilation unit. The exact approach (re-compile global scope vs incremental) needs design during Phase 7.

## Sources

### Primary (HIGH confidence)
- [Crafting Interpreters](https://craftinginterpreters.com/) -- bytecode VM architecture, Pratt parsing, closures, garbage collection
- [Python 3 Lexical Analysis Specification](https://docs.python.org/3/reference/lexical_analysis.html) -- authoritative reference for indentation-based lexing
- [Every VM tutorial you ever studied is wrong (GitHub Gist)](https://gist.github.com/o11c/6b08643335388bbab0228db763f99219) -- VM design pitfalls, stack separation
- [CMake Official Documentation](https://cmake.org/download/) -- CMake 4.2.3 verified as latest stable
- [ThrowTheSwitch Unity v2.6.1](https://github.com/ThrowTheSwitch/Unity/releases) -- test framework verified
- [GCC 15 Release Series](https://gcc.gnu.org/gcc-15/) -- compiler version verified
- [Clang/LLVM 22.1.0](https://github.com/llvm/llvm-project/releases) -- compiler version verified
- [MSVC C17 Support Documentation](https://learn.microsoft.com/en-us/cpp/overview/install-c17-support) -- Windows compiler constraints verified
- [Elm - Compiler Errors for Humans](https://elm-lang.org/news/compiler-errors-for-humans) -- error message quality standard

### Secondary (MEDIUM confidence)
- [Register-Based vs Stack-Based VMs (Simek 2025)](https://onlinelibrary.wiley.com/doi/full/10.1002/spe.70014) -- stack-based VMs execute ~47% more instructions but are dramatically simpler to compile to
- [Principled Parsing for Indentation-Sensitive Languages](https://michaeldadams.org/papers/layout_parsing/) -- academic treatment of offside rule
- [CPython Compiler Architecture](https://tenthousandmeters.com/blog/python-behind-the-scenes-2-how-the-cpython-compiler-works/) -- multi-pass compilation with symbol table
- [Pratt Parsers: Expression Parsing Made Easy (Bob Nystrom)](https://journal.stuffwithstuff.com/2011/03/19/pratt-parsers-expression-parsing-made-easy/) -- Pratt parsing reference
- [Bytecode Patterns - Game Programming Patterns](https://gameprogrammingpatterns.com/bytecode.html) -- practical bytecode design
- [Automatic Syntax Error Recovery (Laurence Tratt)](https://tratt.net/laurie/blog/2020/automatic_syntax_error_recovery.html) -- parser error recovery

### Tertiary (LOW confidence)
- [awesome-compilers on GitHub](https://github.com/aalhour/awesome-compilers) -- ecosystem survey, curated list
- [Programming Language Platform Growth (SlideShare)](https://www.slideshare.net/EdBurns6/programming-language-platform-growth-table-stakes-or-deal-makes-123500038) -- feature criticality framework

---
*Research completed: 2026-02-24*
*Ready for roadmap: yes*
