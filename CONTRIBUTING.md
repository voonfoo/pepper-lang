# Contributing to Pepper

Welcome, and thanks for your interest in contributing to Pepper — a statically-typed, compiled language with Python-like indentation, dog-themed keywords, and a custom bytecode VM written in C.

This guide covers how to build from source, run the test suite, navigate the codebase, and understand the architecture well enough to make changes confidently.

---

## Table of Contents

1. [Prerequisites](#prerequisites)
2. [Building from Source](#building-from-source)
   - [Release build (recommended for macOS)](#release-build)
   - [Debug build with sanitizers (Linux preferred)](#debug-build)
   - [macOS 15 / AppleClang 17 caveat](#macos-caveat)
3. [Running the Test Suite](#running-the-test-suite)
4. [Running Examples](#running-examples)
5. [Project Layout](#project-layout)
6. [Architecture Overview](#architecture-overview)
7. [Coding Standards](#coding-standards)
8. [Contribution Workflow](#contribution-workflow)
9. [Further Reading](#further-reading)

---

## Prerequisites

| Tool | Minimum version | Notes |
|------|----------------|-------|
| C compiler | clang 14+ or GCC 11+ | MSVC 2019+ is supported on Windows |
| CMake | 3.20 | Required; the build system |
| Ninja | any | Optional but strongly recommended |
| Git | any | For cloning and branching |

The build has zero external runtime dependencies. The only vendored library is [linenoise](https://github.com/antirez/linenoise) (line editing for the REPL) and the [Unity](https://github.com/ThrowTheSwitch/Unity) test framework, which CMake fetches automatically at configure time.

---

## Building from Source

Clone the repository first:

```bash
git clone https://github.com/<your-org>/pepper-lang.git
cd pepper-lang
```

### Release build

The Release build omits sanitizers and enables `-O2`. This is the right choice for running programs locally on any platform, especially macOS (see the [caveat below](#macos-caveat)).

```bash
cmake -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-rel
```

The resulting binary is `build-rel/pepper`.

Quick smoke test:

```bash
build-rel/pepper examples/hello.poodle
# Hello, world!
```

### Debug build

The Debug build enables `-fsanitize=address,undefined` and `-fno-omit-frame-pointer` for all non-MSVC compilers. This is the preferred configuration for catching memory errors and undefined behavior during development.

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER=clang
cmake --build build
```

> **Recommended platform for Debug builds: Linux.** ASan and UBSan run cleanly under GCC and Clang on Linux. See the macOS caveat below before attempting a Debug build on macOS 15.

### macOS caveat

> **macOS 15 / AppleClang 17 — ASan startup deadlock**
>
> On macOS 15 (Darwin 25.x) with the AppleClang 17 toolchain, Debug builds that include `-fsanitize=address` deadlock at process startup inside ASan's own initializer (`AsanInitInternal`) before `main()` is reached. This is a known incompatibility between the ASan runtime and the macOS 15 dyld shared cache — it is **not a Pepper bug**.
>
> **Build workaround:** build a sanitizer-free Debug build (assertions stay on) with the `debug-nosan` preset, or pass `-DPEPPER_ENABLE_SANITIZERS=OFF`:
> ```bash
> cmake --preset debug-nosan && cmake --build --preset debug-nosan
> ```
>
> **Memory-safety checking on macOS — Guard Malloc.** You do not need ASan (or Linux) to catch memory bugs on a Mac. Apple's Guard Malloc (`/usr/lib/libgmalloc.dylib`) places every allocation on its own page and makes freed pages inaccessible, so use-after-free, double-free, and buffer overruns fault immediately. Run the bundled checker against any build:
> ```bash
> scripts/memcheck-macos.sh build-debug-nosan
> ```
> It runs every test binary and example program under Guard Malloc and fails if any memory error is detected. To check a single program manually:
> ```bash
> DYLD_INSERT_LIBRARIES=/usr/lib/libgmalloc.dylib MallocScribble=1 build-debug-nosan/pepper yourfile.poodle
> ```
> Apple's `leaks` tool (`leaks --atExit -- build-debug-nosan/pepper yourfile.poodle`) complements this for leak detection.
>
> For full ASan/UBSan coverage you can still use a Linux toolchain (the CI Linux jobs do this), or install a non-Apple LLVM (`brew install llvm`) whose ASan runtime does not hit the startup deadlock.

---

## Running the Test Suite

Pepper uses [Unity](https://github.com/ThrowTheSwitch/Unity) and CTest. There are 17 test suites covering the lexer, parser, type checker, compiler, VM, stdlib, and end-to-end integration.

Run against the Release build:

```bash
ctest --test-dir build-rel --output-on-failure
```

Run against the Debug build (Linux):

```bash
ctest --test-dir build --output-on-failure
```

To run a single test suite by name, use `-R`:

```bash
ctest --test-dir build-rel -R test_integration --output-on-failure
```

All 17 suites must pass before a pull request is merged.

---

## Running Examples

Pass a `.poodle` file directly to the binary:

```bash
build-rel/pepper examples/fizzbuzz.poodle
build-rel/pepper examples/fibonacci.poodle
build-rel/pepper examples/breeds.poodle
```

Available CLI flags:

| Flag | Effect |
|------|--------|
| `--disassemble` | Print the compiled bytecode chunk before execution |
| `--debug` | Trace each VM instruction as it executes |
| `--help` | Print usage and exit |

The `run` subcommand is also accepted for compatibility:

```bash
build-rel/pepper run examples/hello.poodle --disassemble
```

**Interactive REPL:** Run `build-rel/pepper` with no arguments. Type expressions to evaluate them; exit with Ctrl-D or Ctrl-C.

```
Pepper REPL v0.1.0 -- Type expressions to evaluate, Ctrl+D to exit
🐕 pepper> 2 + 2
=> 4
🐕 pepper> let x: int = 10
🐕 pepper> bark(f"x is {x}")
x is 10
```

---

## Project Layout

```
pepper-lang/
├── CMakeLists.txt          # Top-level build configuration
├── src/
│   ├── main.c              # CLI entry point and script runner
│   ├── lexer/              # Tokenizer: source text -> token stream
│   ├── parser/             # Recursive-descent parser: tokens -> AST
│   ├── checker/            # Static type checker: AST -> type-annotated AST
│   ├── compiler/           # Bytecode compiler: AST -> ObjFunction chunks
│   ├── vm/                 # Stack-based virtual machine: executes bytecode
│   ├── stdlib/             # Standard library modules (math, str, io)
│   ├── repl/               # Interactive REPL loop with linenoise
│   ├── common/             # Shared utilities: arena allocator, hash table,
│   │                       #   dynamic arrays, string interning, file utils
│   ├── debug/              # Bytecode disassembler (--disassemble flag)
│   └── diagnostic/         # Error formatting with source carets
├── tests/                  # CTest suites (one file per component)
├── examples/               # Runnable .poodle programs and stress tests
└── .planning/              # Design documents and research notes (see below)
```

### Source subdirectory roles

| Directory | Role |
|-----------|------|
| `lexer/` | Converts raw source text into a flat token stream. Handles indentation tracking and emits `INDENT`/`DEDENT` tokens for scope boundaries. |
| `parser/` | Recursive-descent parser. Consumes tokens, builds an arena-allocated AST. Handles Python-style indentation scoping, Pratt-based expression parsing, and all statement forms. |
| `checker/` | Static type checker. Traverses the AST and enforces type rules. Reports errors with source positions. In REPL mode, maintains a `CheckerState` that accumulates symbols, function signatures, and breed definitions across inputs. |
| `compiler/` | Walks the type-checked AST and emits bytecode into `ObjFunction` chunks. In REPL mode, emits `OP_DEFINE_GLOBAL`/`OP_SET_GLOBAL` for top-level declarations so they persist across inputs. |
| `vm/` | Stack-based interpreter for Pepper bytecode. Manages the value stack, call frames, globals table, and garbage-collected object heap. |
| `stdlib/` | Native C implementations of the `math`, `str`, and `io` standard library modules, plus built-in methods for arrays, dicts, sets, and matrices. |
| `repl/` | REPL loop using linenoise for line editing, history, and tab completion. Manages persistent `CheckerState` and `VM` across inputs, and rolls back state after errors. |
| `common/` | Arena allocator, open-addressing hash table, resizable arrays, string interning, and file utilities used across all components. |
| `debug/` | Bytecode disassembler invoked by `--disassemble`. |
| `diagnostic/` | Rust-style error formatting: file path, line/column, source line, and caret pointer. |

---

## Architecture Overview

Every Pepper source file (and each REPL input) passes through this pipeline:

```
Source text
    |
    v
  Lexer                  src/lexer/
    Tokenizes source, tracks indentation,
    emits INDENT/DEDENT tokens.
    |
    v
  Parser                 src/parser/
    Recursive-descent + Pratt expression parsing.
    Produces an arena-allocated AST.
    |
    v
  Type Checker           src/checker/
    Walks the AST, enforces static type rules.
    Emits Rust-style diagnostics on type errors.
    Uses a "poison" error type to suppress cascading errors.
    |
    v
  Bytecode Compiler      src/compiler/
    Walks the type-checked AST, emits opcodes into
    ObjFunction chunks (one per function + top-level).
    |
    v
  Stack VM               src/vm/
    Interprets the ObjFunction.
    Manages a value stack, call frames, and a globals
    table (natives + user globals in REPL mode).
```

**Script mode** runs the pipeline once and exits. **REPL mode** runs the pipeline on each input line, but persists the `CheckerState`, the compiler's breed/function-defaults registries, and the VM's globals table across inputs so variables and definitions accumulate across the session.

**Key data structures:**

- `ObjFunction` — a compiled function, contains a `Chunk` (bytecode + constant pool) and metadata.
- `ObjClosure` — a runtime closure wrapping an `ObjFunction` with captured upvalue cells.
- `ObjClass` / `ObjInstance` — runtime representation of `breed` types and their instances.
- `Value` — tagged union holding `int`, `float`, `bool`, or a pointer to a heap object.
- `Arena` — bump allocator used for AST nodes; freed after compilation completes (the VM operates on heap-allocated objects, not arena memory).
- `CheckerState` — persistent type-checker state for REPL; holds symbols, function signatures, and breed info across inputs using malloc-allocated tables (not arena-allocated).

---

## Coding Standards

- **Language standard:** C17 (`-std=c17`, extensions disabled).
- **Warning flags:** `-Wall -Wextra -Werror -Wpedantic` on all Pepper source targets (the Unity test framework is excluded). All warnings are errors — fix them, don't suppress them.
- **Sanitizers:** Debug builds automatically compile with `-fsanitize=address,undefined`. All new code must be ASan/UBSan-clean on Linux. See the [macOS caveat](#macos-caveat) if you develop on macOS.
- **Memory:** Use the arena allocator for AST-lifetime data. Use `malloc`/`free` for VM-lifetime objects (and track them in the object linked list for eventual reclamation). Never mix the two for the same allocation.
- **Error handling:** Use the "poison type" pattern (`TYPE_ERROR`) in the checker to continue type-checking after the first error, rather than aborting early.
- **Formatting:** The codebase uses 4-space indentation and K&R-style braces. Match the style of the file you're editing.
- **Tests:** Add a test case to the relevant `tests/test_*.c` file for any new language feature, opcode, stdlib function, or bug fix. Tests run under CTest and use the Unity assertion macros.

---

## Contribution Workflow

1. Fork the repository and create a feature branch off `master`.
2. Make your changes, following the coding standards above.
3. Run the full test suite against a Release build (`ctest --test-dir build-rel`). All 17 suites must pass.
4. If you have a Linux toolchain available, also run against a Debug build to catch sanitizer errors.
5. Open a pull request against `master`. Include a short description of what changed and why.

**Before adding a new keyword:** The lexer (`src/lexer/lexer.c`) uses a hand-written trie for keyword recognition. New keywords need entries in `token.h` (the `TokenType` enum), `lexer.c` (the trie), and `token.c` (the name table). Then add parsing support in `parser.c`, type-checking in `checker.c`, and compilation in `compiler.c`.

**Before adding a new stdlib function:** Add the native C implementation in `src/stdlib/<module>_mod.c`, register it in `src/stdlib/stdlib.c`, and add a test in `tests/test_integration.c` using the `retrieve <name> from "<module>"` import form. For example:

```poodle
retrieve sqrt from "math"
bark(sqrt(16.0))
# 4.0
```

---

## Further Reading

The `.planning/` directory contains design documents and research notes that go deeper than this guide:

| Path | Contents |
|------|----------|
| `.planning/research/ARCHITECTURE.md` | Detailed pipeline diagrams, component responsibilities, and the REPL persistence model |
| `.planning/research/STACK.md` | Implementation technique specifications (value representation, arena, hash table, closure upvalues) |
| `.planning/research/FEATURES.md` | Feature-level design notes for the type system, pattern matching, and breed inheritance |
| `.planning/research/PITFALLS.md` | Known implementation pitfalls and the rationale for key design choices |
| `.planning/PROJECT.md` | Project overview, keyword table, and key design decisions with outcomes |

These files are written for contributors and provide the context needed to understand non-obvious design decisions in the source.
