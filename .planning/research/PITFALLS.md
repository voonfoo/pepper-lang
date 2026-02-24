# Pitfalls Research

**Domain:** Compiled programming language with custom bytecode VM, bootstrapped from C
**Project:** Pepper -- statically-typed, indentation-based, dog-themed keywords
**Researched:** 2026-02-24
**Confidence:** HIGH (well-documented domain with decades of compiler engineering literature)

---

## Critical Pitfalls

These are mistakes that cause rewrites, architectural dead ends, or project abandonment. Each one has ended real language projects.

---

### Pitfall 1: Indentation Lexer That Cannot Handle Edge Cases

**What goes wrong:**
The lexer emits INDENT/DEDENT tokens correctly for simple cases but fails on mixed tabs/spaces, blank lines within blocks, continuation lines, comments at various indentation levels, or files that do not end with a newline. These edge cases cause cascading parse errors that make the language unusable for real programs.

**Why it happens:**
Indentation-based lexing is not context-free -- it requires maintaining a stack of indentation levels. Developers prototype with simple "count leading spaces" logic and never formalize the algorithm. Python's own lexer spec is deceptively complex: before the first line, a zero is pushed on the stack; blank lines are ignored for indentation purposes; continuation lines (explicit via backslash, implicit inside brackets) bypass indentation entirely. Most toy implementations miss half of these rules.

**How to avoid:**
- Study Python's lexical analysis specification (https://docs.python.org/3/reference/lexical_analysis.html) as the reference implementation for indentation-based lexing
- Implement the indentation stack algorithm faithfully: push on increase, pop (emitting DEDENT for each level) on decrease, error on mismatch
- Decide early: tabs only, spaces only, or reject mixed (Python 3 rejects mixed -- follow this precedent)
- Handle these edge cases from day one: blank lines, comment-only lines, EOF requiring final DEDENT emissions, lines inside parentheses/brackets ignoring indentation
- Build a dedicated test suite of 30+ edge cases before writing the parser

**Warning signs:**
- Parser errors on programs that "look correct"
- Inconsistent behavior between files with trailing newlines and those without
- Users reporting "it works if I add a blank line at the end"
- DEDENT tokens not being emitted at EOF

**Phase to address:**
Phase 1 (Lexer). This must be rock-solid before any parser work begins. A buggy INDENT/DEDENT stream makes every subsequent phase unreliable.

---

### Pitfall 2: No Intermediate Representation Between AST and Bytecode

**What goes wrong:**
Compiling directly from AST to bytecode creates a monolithic code generator that is impossible to optimize, debug, or extend. Adding any new language feature requires modifying the bytecode emitter, and optimization passes cannot be inserted because there is no clean intermediate form to transform.

**Why it happens:**
For a "simple" language, developers think they can skip IR and go straight from AST to bytecode. This works for the first 5 features. By feature 20, the code generator is 3000+ lines of tangled switch statements where every case interacts with every other case. The authoritative gist "Every VM tutorial you ever studied is wrong" specifically calls out that missing intermediate artifacts prevent modular builds and cross-module optimization.

**How to avoid:**
- Design at minimum a simple three-address code or SSA-like IR between the AST and bytecode
- Even a simple linearized IR (list of typed instructions with virtual registers) is vastly better than direct AST-to-bytecode
- The IR does not need to be sophisticated -- it needs to exist as a clean boundary
- Structure the pipeline as: Source -> Tokens -> AST -> (Type-checked AST) -> IR -> Bytecode

**Warning signs:**
- Code generator function exceeds 500 lines
- Adding a new expression type requires changes in 5+ places in the emitter
- Cannot add constant folding or dead code elimination without rewriting the emitter
- Bytecode output changes unexpectedly when unrelated features are added

**Phase to address:**
Phase 3 (Bytecode Compiler design). Define the IR format before writing the first bytecode emission. Even if IR is initially a pass-through, having the boundary lets you insert optimization later.

---

### Pitfall 3: Conflating the Data Stack and the Call Stack in the VM

**What goes wrong:**
Using a single stack for both operand values and return addresses creates security vulnerabilities (stack smashing), makes debugging nearly impossible, and prevents implementing closures or exceptions correctly. The "Every VM tutorial" reference states explicitly: "A VM should NOT read the return location from the VM data stack. Use a separate stack just for call/return."

**Why it happens:**
Tutorials (including parts of Crafting Interpreters) use a single stack for simplicity. It works for trivial programs. Once you add nested function calls, error handling, or closures, the single-stack model becomes a liability. Return addresses on the data stack can be corrupted by buggy programs, and unwinding becomes a nightmare.

**How to avoid:**
- Maintain two separate stacks from the start: a value/operand stack and a call frame stack
- The call frame stack stores: return address, base pointer into value stack, function metadata
- Intrinsic/native functions should NEVER call back into the VM interpreter loop -- this creates re-entrancy bugs
- Design the call convention before implementing function calls

**Warning signs:**
- Stack corruption when functions return incorrect numbers of values
- Mysterious crashes in nested function calls
- Cannot implement try/catch or error recovery
- Debugging the VM requires manually counting stack offsets

**Phase to address:**
Phase 4 (VM implementation). The VM's stack architecture must be decided before the first opcode is executed. Retrofitting separate stacks onto a single-stack VM is effectively a rewrite.

---

### Pitfall 4: Type Checker That Stops at First Error

**What goes wrong:**
The type checker finds one type error and halts compilation. Users must fix errors one at a time, recompiling after each fix. This makes the edit-compile cycle painfully slow and creates a terrible developer experience -- the single most common complaint about new language tooling.

**Why it happens:**
Type checking is naturally recursive, and the simplest implementation throws an exception on the first error. Building error recovery into a type checker is significantly harder than building the happy path. Developers defer it as "polish" but it is actually core usability.

**How to avoid:**
- Design the type checker to use an "error type" (sometimes called "poison" or "unknown" type) that propagates without generating further errors
- When a type error is found: record the error, assign the error type to the expression, continue checking
- The error type is compatible with all other types (it absorbs further errors rather than cascading them)
- Collect all errors into a list, report them all at the end
- Limit cascading: if an identifier is unresolved, do not report errors for every usage of that identifier

**Warning signs:**
- Users complain about "one error at a time" workflow
- Error messages refer to types that are themselves error artifacts
- "Fix one error, get 20 new ones" syndrome

**Phase to address:**
Phase 2 (Parser + Type Checker). Build the error type into the type system from the start. It is vastly harder to retrofit error recovery into an existing type checker than to design it in.

---

### Pitfall 5: Fixed-Size VM Stack Without Overflow Checking

**What goes wrong:**
The VM allocates a fixed-size stack (e.g., 256 slots). Deep recursion or large expressions overflow the stack with no error -- the VM writes past the end of the array, causing memory corruption, segfaults, or silent data corruption. Since the VM is written in C, this is undefined behavior that may appear to "work" in testing but crash in production.

**Why it happens:**
A fixed stack is the simplest implementation. Developers plan to "add overflow checking later" but never do, or they add it inconsistently (checking on PUSH but not on function call frame allocation). C gives no safety net -- there are no bounds checks.

**How to avoid:**
- Check stack bounds on EVERY push operation and EVERY call frame allocation
- Either grow the stack dynamically (realloc) or emit a clear runtime error: "stack overflow at line X"
- Set a configurable maximum stack depth (e.g., 1024 frames) to prevent runaway recursion
- In debug mode, initialize stack memory to a sentinel value (0xDEADBEEF) to detect corruption early

**Warning signs:**
- Tests pass with simple programs but segfault on recursive ones
- Valgrind/ASan reports out-of-bounds writes
- Programs produce different results on different platforms (undefined behavior manifesting differently)

**Phase to address:**
Phase 4 (VM implementation). Overflow checking must be present from the first version. Do not defer it.

---

### Pitfall 6: Memory Management Without a Clear Ownership Model

**What goes wrong:**
In a C codebase, every heap allocation (AST nodes, strings, tokens, bytecode chunks, VM objects) needs an owner responsible for freeing it. Without a clear model, the project accumulates memory leaks, use-after-free bugs, and double-free crashes. Since Pepper's PROJECT.md specifies "manual memory or simple reference counting for v1," this is an immediate concern.

**Why it happens:**
C has no destructors, no RAII, no garbage collector. Developers allocate freely during prototyping and plan to "clean up memory management later." But by the time the project is complex enough to need cleanup, ownership is tangled across 50 files and no one knows who frees what. String interning makes this worse: is the interned string owned by the intern table or by the token that references it?

**How to avoid:**
- Decide on one ownership model and document it before writing code:
  - **Arena allocation** for compiler phases (allocate everything during a phase, free the entire arena when the phase completes). This is the recommended approach for the compiler.
  - **Reference counting** for VM runtime objects (strings, arrays, structs). Accept that cycles will leak in v1 -- document this limitation.
- For string handling specifically: intern all strings into a single table. The intern table owns the memory. Everyone else holds pointers. Free the intern table when the compiler/VM exits.
- Use AddressSanitizer (ASan) and Valgrind in CI from day one -- they catch use-after-free and leaks automatically

**Warning signs:**
- Valgrind reports increasing leaks as test suite grows
- Intermittent crashes that cannot be reproduced
- Functions that take `char*` parameters where it is unclear if they own the string
- Multiple `free()` calls on the same pointer

**Phase to address:**
Phase 1 (project scaffolding / first compiler code). The memory model must be decided before the first `malloc`. Retrofitting arena allocation into an existing codebase is painful but possible; fixing tangled ownership is a near-rewrite.

---

### Pitfall 7: Bytecode Format Without Versioning or Debug Info

**What goes wrong:**
The bytecode format is designed for "just getting it working" with no version number, no source location mapping, and no debug metadata. When the format inevitably changes (new opcodes, changed operand widths), old .pepper bytecode files crash the VM silently. When runtime errors occur, the VM can only report "error at bytecode offset 0x3F" instead of "error at fizzbuzz.pepper:7:12."

**Why it happens:**
Bytecode format design feels like an internal detail. Developers assume they will always recompile from source. But even during development, stale bytecode files in test directories cause hours of debugging. And without source maps, every runtime error requires manually correlating bytecode back to source -- a massive productivity drain.

**How to avoid:**
- Include a magic number and version in every bytecode file header (e.g., `PEPR\x01\x00`)
- Store a source line number table: a parallel array mapping bytecode offsets to source line numbers. This is cheap (a few KB) and invaluable for error messages.
- When the VM loads bytecode, check the version. If mismatched, emit a clear error: "bytecode version 1 not compatible with VM version 2, please recompile"
- Consider storing the source file path in the bytecode for error messages

**Warning signs:**
- "It was working yesterday" -- stale bytecode from a previous format
- Runtime errors give bytecode offsets instead of line numbers
- Test failures after adding new opcodes that turn out to be stale .pepper.bc files

**Phase to address:**
Phase 3 (Bytecode Compiler). Design the bytecode format with a header before emitting the first instruction. The line number table should be part of the initial design, not added later.

---

## Technical Debt Patterns

Shortcuts that seem reasonable but create long-term problems.

| Shortcut | Immediate Benefit | Long-term Cost | When Acceptable |
|----------|-------------------|----------------|-----------------|
| Global mutable state for compiler context | Simpler function signatures | Cannot parallelize, cannot run multiple compilations, hard to test | Never -- pass a context struct from day one |
| String comparison instead of interning | No need for intern table | O(n) comparisons everywhere, duplicate strings consume memory | Only in the first week of prototyping |
| Hardcoded opcode numbers | Faster to write | Adding/removing opcodes breaks everything, no room for expansion | Never -- use an enum and a dispatch table |
| printf-based error reporting | Quick debugging | No structured errors, cannot test error output, no error codes | Only for the first prototype; replace by Phase 2 |
| No test suite | Ship features faster | Regressions pile up, refactoring becomes terrifying | Never -- write tests alongside every component |
| Single-pass compilation (no IR) | Fewer compiler phases | Cannot optimize, cannot add features without rewriting emitter | MVP only -- introduce IR by Phase 3 |

---

## Performance Traps

Patterns that work at small scale but fail as programs grow.

| Trap | Symptoms | Prevention | When It Breaks |
|------|----------|------------|----------------|
| Linear symbol table lookup | Slow compilation on files with many declarations | Use hash tables for symbol tables, not linked lists | 100+ symbols in scope |
| Naive string concatenation in VM | Quadratic time for repeated string appends | Use a rope/builder pattern or mutable string buffer type | Loops that build strings (any real program) |
| Unoptimized bytecode dispatch (switch in a loop) | VM runs 2-5x slower than necessary | Use computed goto (GCC extension) or threaded dispatch | Programs with tight inner loops |
| Copying entire stack frames on function call | Function call overhead dominates runtime | Use base pointer offset into shared stack, not frame copying | Recursive algorithms, deep call chains |
| Re-parsing source for every error message | Compilation slows as errors accumulate | Store source lines in memory or use source map | Files with many errors |

---

## Security Considerations

For a language runtime, security means sandboxing and preventing malicious or buggy programs from crashing the VM or accessing host resources unexpectedly.

| Mistake | Risk | Prevention |
|---------|------|------------|
| No bytecode verification before execution | Malformed bytecode can crash the VM or corrupt memory | Validate bytecode on load: check opcode ranges, operand bounds, stack effect consistency |
| Unbounded allocation in VM | A Pepper program can OOM the host by allocating infinite strings/arrays | Set configurable memory limits; track total VM allocation |
| Stack overflow via infinite recursion | Crashes the host process (C stack overflow = segfault) | Track call depth; limit to configurable maximum (default 1000 frames) |
| Buffer overflow in string operations (C side) | Classic C vulnerability in the VM implementation | Use bounded string functions (snprintf, not sprintf); fuzz the VM with random bytecode |

---

## Developer Experience Pitfalls

Common UX mistakes that make the language painful to use, separate from correctness issues.

| Pitfall | User Impact | Better Approach |
|---------|-------------|-----------------|
| Error messages that say "unexpected token" with no context | Users cannot figure out what is wrong; they abandon the language | Show the line, point to the error location with a caret, suggest what was expected |
| No REPL or interactive mode | Users cannot experiment; learning curve is steep | Build a minimal REPL early (even before all features work) |
| Dog-themed keywords in error messages without explanation | "Expected BARK statement" is confusing for new users | Error messages should include both the Pepper keyword and its meaning: "expected 'bark' (print) statement" |
| Inconsistent behavior between REPL and file execution | Users lose trust in the language | Use the same compilation pipeline for both; REPL wraps each line in a compilation unit |
| No way to see generated bytecode | Users and developers cannot debug compilation | Add a --disassemble flag from Phase 3 onward |

---

## "Looks Done But Isn't" Checklist

Things that appear complete but are missing critical pieces.

- [ ] **Lexer:** Often missing EOF-triggered DEDENT emission -- verify that `fn foo():\n    bark("hi")` without trailing newline still parses
- [ ] **Parser:** Often missing operator precedence for all combinations -- verify that `1 + 2 * 3` produces `1 + (2 * 3)`, not `(1 + 2) * 3`
- [ ] **Type Checker:** Often missing type checking inside loop bodies and conditional branches -- verify that `sniff good:\n    let x: int = "hello"` is caught
- [ ] **Bytecode Compiler:** Often missing proper cleanup of temporary values -- verify that `bark(1 + 2)` does not leave `3` on the stack after the call
- [ ] **VM:** Often missing stack cleanup on error -- verify that after a runtime error, the REPL can continue executing
- [ ] **Cross-platform:** Often missing Windows line endings (\r\n) -- verify that files saved on Windows compile on all platforms
- [ ] **String handling:** Often missing escape sequences beyond \n -- verify \t, \\, \", and eventually \uXXXX
- [ ] **Functions:** Often missing handling of zero-argument functions -- verify that `fn greet():\n    bark("hello")` and `greet()` both work
- [ ] **Scope:** Often missing variable shadowing in nested scopes -- verify that `let x: int = 1` inside a block does not clobber outer `x`

---

## Recovery Strategies

When pitfalls occur despite prevention, how to recover.

| Pitfall | Recovery Cost | Recovery Steps |
|---------|---------------|----------------|
| Indentation lexer edge cases | LOW | Add failing test case; fix lexer state machine; run full test suite |
| No IR (direct AST to bytecode) | HIGH | Design IR format; write IR emitter from AST; rewrite bytecode emitter to consume IR; update all tests |
| Single-stack VM | HIGH | Design call frame struct; split stack into value stack + frame stack; update all opcodes that touch frames; re-test everything |
| Type checker stops at first error | MEDIUM | Add error type to type system; modify each check to catch/record/continue; add test for multi-error reporting |
| No bytecode versioning | LOW | Add header to format; update emitter and loader; invalidate all existing bytecode files |
| Memory leaks / ownership chaos | HIGH | Profile with Valgrind; identify ownership for each allocation type; introduce arenas or explicit free points; likely a multi-week effort |
| Poor error messages | MEDIUM | Add source location tracking to AST nodes and IR; propagate through to runtime; redesign error formatting |

---

## Pitfall-to-Phase Mapping

How roadmap phases should address these pitfalls.

| Pitfall | Prevention Phase | Verification |
|---------|------------------|--------------|
| Indentation lexer edge cases | Phase 1: Lexer | Test suite of 30+ edge cases all passing; fuzz testing with random indentation |
| No IR between AST and bytecode | Phase 3: Bytecode Compiler | IR can be printed/inspected independently; adding constant folding requires zero changes to parser or VM |
| Single-stack VM | Phase 4: VM | Call frame stack is a separate data structure; recursive fibonacci runs to depth 100+ without corruption |
| Type checker stops at first error | Phase 2: Parser + Type Checker | A file with 5 type errors reports all 5 in a single compilation |
| Fixed-size stack without overflow checking | Phase 4: VM | Deliberate infinite recursion produces clean "stack overflow" error, not segfault |
| Memory management chaos | Phase 1: Project scaffolding | ASan enabled in CI; Valgrind reports zero leaks on test suite |
| No bytecode versioning/debug info | Phase 3: Bytecode Compiler | Runtime errors show source file and line number; changing bytecode format version triggers clear recompile message |
| Poor error messages | Phase 2: Parser + Type Checker | Every error message includes source location, context line, and caret pointing to the problem |
| Cross-platform build issues | Phase 1: Build system | CI runs on Windows, Linux, and macOS; all tests pass on all three |
| Dog-themed keyword confusion | Phase 2: Parser errors | Error messages include both Pepper keyword and English meaning |
| No test suite from the start | Phase 1: Scaffolding | Test framework chosen and first test written before first feature |
| String/scope edge cases | Phase 2-3 | Test coverage includes: shadowing, escape sequences, empty strings, nested scopes |

---

## Bonus: Pepper-Specific Pitfalls

These apply specifically to Pepper's unique design decisions.

### Dog-Themed Keyword Collisions

**What goes wrong:** Keywords like `fetch` collide with common programming concepts (JavaScript's fetch API, general "fetch data" naming). Users instinctively try to name variables or functions `fetch`, `bark`, `sit` and get confusing errors.

**How to avoid:** Ensure error messages for keyword-as-identifier are clear: "Cannot use 'fetch' as a variable name (it is a keyword meaning 'return'). Try 'fetch_data' instead." Consider whether the keyword set is final before building the parser -- changing keywords later requires updating every test and every example.

### Indentation + Dog Keywords = Doubled Learning Curve

**What goes wrong:** Users must learn both a non-standard keyword set AND indentation-based syntax simultaneously. This compounds confusion for beginners.

**How to avoid:** Provide a cheat sheet / quick reference that maps Pepper keywords to their conventional equivalents. Consider a "translation mode" in error messages that always shows the conventional equivalent. Build extensive examples and a tutorial before launch.

### `let` vs `mut` Semantics With Static Types

**What goes wrong:** The interaction between immutability (`let`), mutability (`mut`), and static types creates corner cases: Can you reassign a `let` binding? Can you mutate the contents of a `let` struct? What does `mut` mean for compound types?

**How to avoid:** Define the semantics precisely before implementing: `let` = immutable binding (cannot reassign), `mut` = mutable binding (can reassign). For v1, keep it simple -- no interior mutability, no const-correctness for struct fields. Document the exact rules.

---

## Sources

- [Every VM tutorial you ever studied is wrong (GitHub Gist)](https://gist.github.com/o11c/6b08643335388bbab0228db763f99219) -- HIGH confidence, comprehensive VM design pitfalls
- [Crafting Interpreters - A Bytecode Virtual Machine](https://craftinginterpreters.com/a-bytecode-virtual-machine.html) -- HIGH confidence, reference implementation
- [Crafting Interpreters - Garbage Collection](https://craftinginterpreters.com/garbage-collection.html) -- HIGH confidence, memory management for VMs
- [Python 3 Lexical Analysis Specification](https://docs.python.org/3/reference/lexical_analysis.html) -- HIGH confidence, authoritative reference for indentation lexing
- [5 Mistakes in Programming Language Design](https://beza1e1.tuxen.de/articles/proglang_mistakes.html) -- MEDIUM confidence, well-reasoned analysis
- [Principled Parsing for Indentation-Sensitive Languages](https://michaeldadams.org/papers/layout_parsing/LayoutParsing.pdf) -- HIGH confidence, academic paper on indentation parsing
- [Automatic Syntax Error Recovery (Laurence Tratt)](https://tratt.net/laurie/blog/2020/automatic_syntax_error_recovery.html) -- MEDIUM confidence, practical parser error recovery
- [A Survey of Compiler Testing](https://www.software-lab.org/publications/csur2019_compiler_testing.pdf) -- HIGH confidence, comprehensive testing strategies
- [Bootstrapping (compilers) - Wikipedia](https://en.wikipedia.org/wiki/Bootstrapping_(compilers)) -- MEDIUM confidence, good overview of bootstrap challenges
- [Bytecode Patterns - Game Programming Patterns](https://gameprogrammingpatterns.com/bytecode.html) -- MEDIUM confidence, practical bytecode design

---
*Pitfalls research for: Pepper compiled programming language*
*Researched: 2026-02-24*
