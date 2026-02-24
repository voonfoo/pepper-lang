# Feature Research

**Domain:** Compiled programming language with custom bytecode VM (Pepper)
**Researched:** 2026-02-24
**Confidence:** HIGH (well-established domain with decades of prior art)

## Feature Landscape

This document maps what features a compiled, statically-typed programming language with a custom bytecode VM needs, categorized by criticality. The reference frame is "a language that compiles real programs end-to-end" -- not a toy, but also not competing with Rust/Go on production workloads.

Comparable prior art: Crafting Interpreters (Lox/clox), Nim, Lua, early Python, Wren.

---

### Table Stakes (Users Expect These)

Features users assume exist. Missing these = the language feels broken or unusable.

#### Core Language Primitives

| Feature | Why Expected | Complexity | Notes |
|---------|--------------|------------|-------|
| Integer arithmetic (`int`) | Cannot compute without it | LOW | 64-bit signed integers. Bytecode ops: ADD, SUB, MUL, DIV, MOD, NEG |
| Floating-point arithmetic (`float`) | Scientific/math use requires it | LOW | 64-bit IEEE 754 doubles. Same arithmetic ops with float variants |
| Boolean type (`bool` / `good`/`bad`) | Conditionals require truth values | LOW | `good` and `bad` keywords already designed |
| String type (`str`) | Every program needs text | MEDIUM | Immutable strings with length tracking. Heap-allocated. Needs string interning for performance |
| Null/None value | Absence representation | LOW | Use a sentinel value or dedicated type. Consider `none` keyword |
| Variable declaration (`let`, `mut`) | Programs need named storage | LOW | `let` for immutable, `mut` for mutable already designed. Type annotation required or inferred |
| Assignment and reassignment | Variables must be updatable (if mutable) | LOW | Enforce mutability -- assigning to `let` binding is a compile error |
| Arithmetic operators (`+`,`-`,`*`,`/`,`%`) | Universal math | LOW | Standard precedence. Integer division truncates |
| Comparison operators (`==`,`!=`,`<`,`>`,`<=`,`>=`) | Conditionals need comparisons | LOW | Type-checked: no comparing int to str |
| Logical operators (`and`, `or`, `not`) | Boolean logic | LOW | Short-circuit evaluation is expected |
| Comments | Code needs documentation | LOW | `#` for line comments. Block comments optional for v1 |

#### Control Flow

| Feature | Why Expected | Complexity | Notes |
|---------|--------------|------------|-------|
| Conditionals (`sniff`/`esniff`/`else`) | Branching is fundamental | LOW | Already designed. Compiles to jump instructions in bytecode |
| Loops (`loop ... in`) | Iteration is fundamental | MEDIUM | Range-based (`1..n`) and collection-based iteration. `sit` (break) and `stay` (continue) already designed |
| While-style loops | Condition-based repetition | LOW | Could be `loop while condition:` or similar syntax |
| Early return (`fetch`) | Functions need exit points | LOW | Already designed as `fetch` |
| Break/continue (`sit`/`stay`) | Loop control | LOW | Already designed |

#### Functions

| Feature | Why Expected | Complexity | Notes |
|---------|--------------|------------|-------|
| Function definitions (`fn`) | Abstraction is fundamental | MEDIUM | Parameter types and return type annotations. Compiles to bytecode chunks |
| Function calls | Must be able to invoke functions | MEDIUM | Call stack with frames. Argument count validation at compile time |
| Recursion | Expected by any programmer | LOW | Falls out naturally from call stack implementation. Watch for stack overflow |
| Default parameter values | Convenience expected in Python-like languages | MEDIUM | Optional for v1 but users from Python will expect it |
| Multiple return values or tuples | Returning compound data | MEDIUM | Could defer to v1.x if structs exist. Tuples are simpler to implement |

#### Type System

| Feature | Why Expected | Complexity | Notes |
|---------|--------------|------------|-------|
| Static type checking | Core language promise | HIGH | Type checker pass between parsing and bytecode generation. Must catch type mismatches at compile time |
| Type annotations on function signatures | Explicit contracts | LOW | `fn foo(x: int, y: str) -> bool:` -- already shown in examples |
| Type errors at compile time | Why static typing exists | MEDIUM | Clear error messages pointing to the mismatch location |
| Basic type coercion/casting | Practical necessity | LOW | Explicit casting: `int(x)`, `float(x)`, `str(x)`. No implicit coercion (keep it safe) |

#### Data Structures

| Feature | Why Expected | Complexity | Notes |
|---------|--------------|------------|-------|
| Arrays/Lists | Every language needs ordered collections | HIGH | Dynamic arrays (resizable). Heap-allocated. Typed: `[int]` or `list[int]` |
| String operations | Text processing is universal | MEDIUM | Concatenation, length, indexing, slicing, contains, split, join |
| Indexing (`arr[i]`) | Standard access pattern | LOW | Bounds checking at runtime. Zero-based indexing |

#### I/O and Standard Library

| Feature | Why Expected | Complexity | Notes |
|---------|--------------|------------|-------|
| Print output (`bark`) | The first thing anyone does | LOW | Already designed. Must handle all types via automatic str conversion |
| Read input | Interactive programs need input | LOW | `input()` or similar. Reads a line from stdin, returns str |
| File I/O (basic) | Programs need to read/write files | MEDIUM | `open()`, `read()`, `write()`, `close()`. Can be minimal for v1 |
| String formatting/interpolation | Building output strings | MEDIUM | f-string style: `bark(f"Hello {name}")` or similar. Users from Python expect this |
| Math functions | Numeric computation | LOW | `abs()`, `min()`, `max()`, `pow()`. Basic math module |

#### Developer Experience

| Feature | Why Expected | Complexity | Notes |
|---------|--------------|------------|-------|
| Meaningful error messages | Users must understand what went wrong | HIGH | Both compile-time and runtime. Show line number, column, code snippet, and what was expected. Elm/Rust quality is the gold standard |
| Script execution mode | Run `.pepper` files from command line | LOW | `pepper run script.pepper` |
| Stack traces on runtime errors | Debugging requires knowing where the crash was | MEDIUM | Capture function names and line numbers in call frames |

#### Module System

| Feature | Why Expected | Complexity | Notes |
|---------|--------------|------------|-------|
| Import mechanism (`retrieve`) | Code must be split across files | HIGH | Already designed keyword. File-based modules (one file = one module). Must resolve circular imports |
| Standard library modules | Batteries included (minimal) | MEDIUM | `math`, `str`, `io` at minimum |

---

### Differentiators (Competitive Advantage)

Features that set Pepper apart. Not required for a functioning language, but these are what make someone choose Pepper over writing Yet Another Lox Clone.

| Feature | Value Proposition | Complexity | Notes |
|---------|-------------------|------------|-------|
| Dog-themed keywords with personality | The entire brand. Makes learning fun, memorable, shareable. "Look at this language where you `bark` to print" | LOW | Already designed. Zero additional implementation complexity -- it is just different lexer tokens mapping to the same semantics |
| Python-like indentation syntax + static typing | Combines Python's readability with compile-time safety. Rare combination (only Nim does this well) | HIGH | The indentation-based parser is the hardest part. But it is a genuine differentiator -- most bytecode VM languages use braces |
| Excellent error messages (Elm/Rust quality) | Makes the language approachable for beginners. Dog-themed errors: "Ruh-roh! Expected int but got str on line 5" | HIGH | Significant investment but massive DX payoff. Themed error messages align with the brand |
| REPL with dog personality | Interactive exploration with character. `>>> bark("hello")` -> prints with a prompt like `pepper>` or with ASCII dog art | MEDIUM | REPL for a bytecode VM compiled language requires compiling expressions on-the-fly. Worth it for the "fun language" positioning |
| First-class `breed` (struct/class) with methods | User-defined types with methods. `breed Dog:` with `fn bark(self):` | HIGH | Gives the language real modeling power. Dog-themed keyword fits perfectly |
| Pattern matching on types | Modern language feature that feels ergonomic. `sniff` could extend to pattern matching | HIGH | Defer to v1.x. Adds significant complexity to type checker and bytecode generation |
| String interpolation (f-strings) | Python users expect this. `bark(f"Found {count} bones")` | MEDIUM | Parse-time transformation of interpolated strings into concatenation. Very high user value for low-medium effort |
| Dictionaries/Maps built-in | Key-value data is universal. Syntax: `{str: int}` | HIGH | Requires hash table implementation in VM (which you need anyway for variable lookup). User-facing maps are a natural extension |
| Built-in testing (`sniff` as assertion?) | Make testing a first-class citizen from day one | MEDIUM | Could reuse `sniff` keyword for assertions. `sniff x == 5` in test context. Low friction testing |
| Closures / first-class functions | Pass functions as values, return them, capture variables | HIGH | Standard for modern languages. Requires upvalue tracking in VM (see Crafting Interpreters ch. 25). Significant but well-documented implementation |
| Iterators and for-each patterns | `loop item in collection:` over any iterable | HIGH | Requires an iterator protocol. Could start with arrays-only and generalize later |
| Type inference for locals | `let x = 5` instead of `let x: int = 5` | MEDIUM | Infer types from right-hand side of assignments. Keep explicit annotations on function signatures. Best of both worlds |
| Helpful "did you mean?" suggestions | `bark(nme)` -> "Did you mean `name`?" (Levenshtein distance) | MEDIUM | Small feature, huge impact on beginner experience. Fits the "friendly dog" personality |

---

### Anti-Features (Commonly Requested, Often Problematic)

Features to explicitly NOT build. These seem attractive but would derail Pepper v1 or compromise the language's identity.

| Feature | Why Requested | Why Problematic | Alternative |
|---------|---------------|-----------------|-------------|
| Garbage collector (full tracing GC) | "Real" languages have GC | Massive implementation complexity. Mark-and-sweep or generational GC is a project unto itself. Reference counting is simpler and sufficient for v1 | Use simple reference counting for v1. Defer cycle detection to v1.x. Manual `free` is too error-prone for Pepper's target audience |
| Concurrency/async/await | Modern languages "need" concurrency | Adds threading, synchronization, colored function problems. Way too complex for a v1 language with a single-threaded VM | Defer entirely. Single-threaded execution is fine for v1. If needed later, consider goroutine-style green threads |
| Exception-based error handling (try/catch) | Familiar from Python/Java | Creates hidden control flow. Complicates bytecode generation significantly. Stack unwinding is complex | Use Result/Option types or simple error returns. `sniff` conditionals for error checking. Align with modern language trends (Rust, Go) |
| Operator overloading | "I want `+` to work on my custom types" | Leads to confusing semantics, hard-to-read code, complex dispatch | Provide named methods: `breed` types get `.add()`, `.eq()` etc. Keep operators for built-in types only in v1 |
| Macros/metaprogramming | Power users want code generation | Massive complexity in parser and compiler. Nim's macros are powerful but took years to stabilize | Not for v1 or v1.x. If ever, consider hygienic macros only |
| Multiple inheritance | "breed Labradoodle(Labrador, Poodle):" | Diamond problem, method resolution order complexity, confusing semantics | Single inheritance with `breed`. Composition over inheritance. Consider interfaces/traits in v1.x |
| Generics/parametric polymorphism | "I want `list[T]`" | Type-erased vs monomorphized generics are both complex. Significantly complicates the type checker | Defer to v1.x. Built-in collections handle the common case. Functions can use concrete types for v1 |
| Self-hosting compiler | "A real language compiles itself" | Premature optimization of the project. Must prove the language works first | Already correctly scoped to "future milestone" in PROJECT.md |
| Package manager | "I need to install libraries" | No community exists yet. Package management is a massive infrastructure project | Defer until there are packages to manage. File-based imports are sufficient |
| IDE/editor plugins | Syntax highlighting, autocomplete | Significant investment with no language to highlight yet | Provide a TextMate grammar file for basic syntax highlighting. Full LSP is v2+ |
| Implicit type conversions | "Just let me add int and float" | Leads to subtle bugs (JavaScript's `"1" + 1 = "11"` problem) | Require explicit casting. `float(x) + y` is clear and safe |
| Unicode variable names | International identifier support | Complicates lexer significantly. Edge cases with normalization | ASCII identifiers only for v1. Strings support UTF-8 content |

---

## Feature Dependencies

```
[Lexer/Tokenizer]
    |-- requires --> [Nothing - this is the foundation]
    |
    v
[Parser (indentation-based)]
    |-- requires --> [Lexer]
    |
    v
[AST Representation]
    |-- requires --> [Parser]
    |
    v
[Type Checker]
    |-- requires --> [AST]
    |-- requires --> [Type System design]
    |
    v
[Bytecode Compiler]
    |-- requires --> [Type Checker]
    |-- requires --> [Bytecode format design]
    |
    v
[Virtual Machine]
    |-- requires --> [Bytecode Compiler]
    |-- requires --> [Value representation]
    |
    v
[Runtime: Primitives (int, float, bool, str)]
    |-- requires --> [VM]
    |
    v
[Variables (let, mut)]
    |-- requires --> [Runtime primitives]
    |
    v
[Control Flow (sniff/esniff/else, loop, sit, stay)]
    |-- requires --> [Variables]
    |-- requires --> [Jump instructions in bytecode]
    |
    v
[Functions (fn, fetch)]
    |-- requires --> [Control flow]
    |-- requires --> [Call stack / frames in VM]
    |
    v
[Closures]
    |-- requires --> [Functions]
    |-- requires --> [Upvalue tracking in VM]
    |
    v
[Breed (struct/class)]
    |-- requires --> [Functions]
    |-- requires --> [Hash tables for field storage]
    |
    v
[Module System (retrieve)]
    |-- requires --> [Functions]
    |-- requires --> [File I/O in compiler]
    |
    v
[Standard Library]
    |-- requires --> [Module system]
    |-- requires --> [All primitive types]

[Arrays/Lists]
    |-- requires --> [Runtime primitives]
    |-- requires --> [Memory management (ref counting)]

[Dictionaries/Maps]
    |-- requires --> [Hash tables in VM]
    |-- requires --> [Arrays]

[String Interpolation]
    |-- requires --> [String type]
    |-- requires --> [Parser support for f-strings]
    |-- requires --> [Type coercion to str]

[REPL]
    |-- requires --> [Full compiler pipeline]
    |-- requires --> [VM]

[Error Messages (quality)]
    |-- enhances --> [Every phase: lexer, parser, type checker, VM]
    |-- independent of feature order, but must be designed in from the start

[Memory Management]
    |-- required by --> [Strings, Arrays, Breeds, Closures]
    |-- implement early, before heap-allocated types
```

### Dependency Notes

- **Lexer -> Parser -> Type Checker -> Bytecode -> VM** is the critical path. Nothing works until this pipeline exists end-to-end.
- **Indentation parser requires the lexer** to emit INDENT/DEDENT tokens (like Python's tokenizer). This is the hardest parser challenge and must be solved first.
- **Memory management must be designed before strings/arrays** because these are heap-allocated. Reference counting should be the first thing in the VM after primitive values.
- **Hash tables are needed twice**: once internally for variable/field lookup, once as user-facing dictionaries. Build the internal version first.
- **Error messages are not a phase** -- they are a cross-cutting concern. Invest in error infrastructure from the lexer onward. Retrofitting good errors is painful.
- **Closures require functions** which require call frames, making closures a late addition. But they are critical for first-class functions.
- **The REPL requires the entire pipeline** working, making it a late-stage feature. But it is enormously valuable for testing during development.

---

## MVP Definition

### Launch With (v1) -- Prove the Pipeline

Minimum viable language -- what is needed to compile and run the FizzBuzz example from PROJECT.md.

- [ ] **Lexer with dog-themed tokens** -- tokenize all Pepper keywords, operators, literals
- [ ] **Indentation-based parser** -- handle INDENT/DEDENT, produce AST
- [ ] **Static type checker** -- validate types on function signatures and expressions
- [ ] **Bytecode compiler** -- generate Pepper bytecode from typed AST
- [ ] **Stack-based VM** -- execute bytecode with instruction pointer, call stack, operand stack
- [ ] **Primitive types** -- `int`, `float`, `bool`, `str` with standard operations
- [ ] **Variables** -- `let` (immutable) and `mut` (mutable) bindings
- [ ] **Control flow** -- `sniff`/`esniff`/`else`, `loop` with ranges, `sit`, `stay`
- [ ] **Functions** -- `fn` definitions with typed parameters, `fetch` return
- [ ] **Print** -- `bark()` outputting to stdout
- [ ] **Basic error messages** -- line numbers and error descriptions for compile and runtime errors
- [ ] **Script execution** -- `pepper run file.pepper`

### Add After Validation (v1.x) -- Make It Usable

Features to add once the core pipeline compiles real programs.

- [ ] **Arrays/lists** -- `[int]` type, indexing, iteration, push/pop
- [ ] **String interpolation** -- f-string style formatting
- [ ] **String operations** -- length, slicing, contains, split, join
- [ ] **Module system** -- `retrieve` for importing other Pepper files
- [ ] **Standard library** -- `math`, `str`, `io` modules
- [ ] **Closures** -- capture variables from enclosing scope
- [ ] **Breed (struct)** -- user-defined types with fields and methods
- [ ] **Input** -- read from stdin
- [ ] **File I/O** -- basic read/write
- [ ] **REPL** -- interactive Pepper shell
- [ ] **Type inference for locals** -- `let x = 5` without annotation
- [ ] **Improved error messages** -- Elm/Rust quality with suggestions
- [ ] **Default parameter values** -- `fn greet(name: str = "World"):`
- [ ] **Reference counting** -- automatic memory management for heap objects

### Future Consideration (v2+) -- Expand the Language

Features to defer until the core language is proven.

- [ ] **Dictionaries/maps** -- `{str: int}` built-in type
- [ ] **Pattern matching** -- extend `sniff` for type/value matching
- [ ] **Inheritance** -- `breed Poodle(Dog):` single inheritance
- [ ] **Iterators protocol** -- user-defined iterables
- [ ] **Generics** -- parameterized types `list[T]`
- [ ] **Interfaces/traits** -- behavioral contracts
- [ ] **Testing framework** -- built-in test runner
- [ ] **Self-hosting** -- rewrite compiler in Pepper
- [ ] **Debugger** -- step-through execution
- [ ] **Package manager** -- when there are packages to manage

---

## Feature Prioritization Matrix

| Feature | User Value | Implementation Cost | Priority |
|---------|------------|---------------------|----------|
| Lexer (dog-themed tokens) | HIGH | LOW | P1 |
| Indentation parser | HIGH | HIGH | P1 |
| Type checker | HIGH | HIGH | P1 |
| Bytecode compiler | HIGH | HIGH | P1 |
| VM execution | HIGH | HIGH | P1 |
| Primitive types (int, float, bool, str) | HIGH | MEDIUM | P1 |
| Variables (let, mut) | HIGH | LOW | P1 |
| Control flow (sniff, loop) | HIGH | MEDIUM | P1 |
| Functions (fn, fetch) | HIGH | MEDIUM | P1 |
| bark() print | HIGH | LOW | P1 |
| Script execution mode | HIGH | LOW | P1 |
| Basic error messages | HIGH | MEDIUM | P1 |
| Arrays/lists | HIGH | HIGH | P2 |
| String interpolation | HIGH | MEDIUM | P2 |
| Module system (retrieve) | HIGH | HIGH | P2 |
| Closures | MEDIUM | HIGH | P2 |
| Breed (struct/class) | HIGH | HIGH | P2 |
| REPL | MEDIUM | MEDIUM | P2 |
| Type inference for locals | MEDIUM | MEDIUM | P2 |
| Standard library | MEDIUM | MEDIUM | P2 |
| Quality error messages (Elm-level) | HIGH | HIGH | P2 |
| Dictionaries/maps | MEDIUM | HIGH | P3 |
| Pattern matching | MEDIUM | HIGH | P3 |
| Inheritance | LOW | HIGH | P3 |
| Generics | MEDIUM | HIGH | P3 |
| Testing framework | MEDIUM | MEDIUM | P3 |

**Priority key:**
- P1: Must have for launch -- the language does not work without these
- P2: Should have, add when possible -- makes the language usable for real programs
- P3: Nice to have, future consideration -- expands the language's reach

---

## Competitor Feature Analysis

| Feature | Lox (Crafting Interpreters) | Lua | Nim | Wren | Pepper (Our Approach) |
|---------|---------------------------|-----|-----|------|----------------------|
| Typing | Dynamic | Dynamic | Static | Dynamic | Static -- compile-time safety |
| Syntax | C-like braces | Lua-style | Indentation (Python-like) | C-like braces | Indentation (Python-like) with dog keywords |
| Bytecode VM | Yes (clox) | Yes (PUC-Rio) | Compiles to C | Yes | Yes -- custom bytecode |
| Classes/Structs | Classes with inheritance | Tables as objects | Objects + inheritance | Classes | `breed` keyword -- struct-first, single inheritance later |
| Closures | Yes | Yes | Yes | Yes | v1.x -- essential but not day-one |
| Modules | No (single file) | `require()` | `import` | `import` | `retrieve` -- file-based modules |
| Error handling | Runtime exceptions | pcall/xpcall | Exceptions + Result types | Fiber-based | Result-style returns (no exceptions) |
| GC | Mark-and-sweep | Incremental GC | Ref counting + GC | Mark-and-sweep | Reference counting (simpler) |
| REPL | No | Yes | No (compiled) | No | Yes -- interactive exploration |
| Personality/Theme | None | None | None | None | Dog-themed keywords -- the differentiator |
| Error message quality | Basic | Basic | Good | Basic | Target: Elm/Rust quality with personality |
| String interpolation | No | No | Yes (strformat) | Yes | Yes -- f-string style |
| Standard library | Minimal | Rich (for size) | Rich | Minimal | Minimal -- grow over time |
| Target audience | Education | Embedding | Production | Embedding/games | Education + fun + real programs |

### Key Takeaways from Competitors

1. **Lox** proves the pipeline is achievable but lacks modules, standard library, and static typing. Pepper improves on all three.
2. **Lua** shows that a small, embeddable language with a bytecode VM can be enormously successful. Pepper takes the bytecode VM approach but adds static typing.
3. **Nim** is the closest analogue (indentation + static typing) but compiles to C, not bytecode. Pepper's custom VM is both simpler to implement and more educational.
4. **Wren** demonstrates a clean class-based bytecode VM language. Pepper's `breed` system should learn from Wren's simplicity.
5. **No competitor has personality.** Dog-themed keywords with friendly error messages is genuinely unique and shareable.

---

## Sources

- [Crafting Interpreters - A Bytecode Virtual Machine](https://craftinginterpreters.com/a-bytecode-virtual-machine.html) -- reference implementation for bytecode VM features (HIGH confidence)
- [Crafting Interpreters - Closures](https://craftinginterpreters.com/closures.html) -- closure implementation details (HIGH confidence)
- [Crafting Interpreters - Garbage Collection](https://craftinginterpreters.com/garbage-collection.html) -- memory management approaches (HIGH confidence)
- [Required Features in Your New Programming Language](https://silverhammermba.github.io/blog/2022/07/22/language) -- comprehensive feature checklist for new languages (MEDIUM confidence)
- [Minimalism in Programming Language Design](https://pointersgonewild.com/2022/05/23/minimalism-in-programming-language-design/) -- what to include vs exclude (MEDIUM confidence)
- [Nim Programming Language](https://nim-lang.org/) -- closest comparable language (indentation + static typing) (HIGH confidence)
- [Comparing Compiler Errors in Go, Rust, Scala, Java, Kotlin, Python, Typescript, and Elm](https://www.amazingcto.com/developer-productivity-compiler-errors/) -- error message quality comparison (MEDIUM confidence)
- [Elm - Compiler Errors for Humans](https://elm-lang.org/news/compiler-errors-for-humans) -- gold standard for error messages (HIGH confidence)
- [Error Handling Patterns](https://andreabergia.com/blog/2023/05/error-handling-patterns/) -- error handling paradigm comparison (MEDIUM confidence)
- [Module Systems in Programming Languages](https://denisdefreyne.com/notes/zlc9l-nrkfw-wztwz/) -- module system design approaches (MEDIUM confidence)
- [Programming Language Platform Growth: Table Stakes or Deal Makes?](https://www.slideshare.net/EdBurns6/programming-language-platform-growth-table-stakes-or-deal-makes-123500038) -- feature criticality framework (LOW confidence)

---
*Feature research for: Pepper -- compiled programming language with custom bytecode VM*
*Researched: 2026-02-24*
