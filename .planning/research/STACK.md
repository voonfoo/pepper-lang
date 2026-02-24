# Stack Research

**Domain:** Compiled programming language with custom bytecode VM, bootstrapped from C
**Researched:** 2026-02-24
**Confidence:** HIGH

## Recommended Stack

### Core Technologies

| Technology | Version | Purpose | Why Recommended |
|------------|---------|---------|-----------------|
| C (C17 standard) | ISO/IEC 9899:2018 | Implementation language for compiler + VM | Maximum portability across all three target platforms. C17 is fully supported by GCC, Clang, and MSVC. C23 is too new (MSVC has no roadmap for it; GCC 15 support is experimental). C11 would also work but C17 fixes defects at zero cost. Use `-std=c17` everywhere. |
| CMake | 4.2.x (latest: 4.2.3) | Build system generator | De facto standard for cross-platform C projects. Generates native build files for MSVC, Make, and Ninja. Extensive ecosystem support, IDE integration (CLion, VS Code, Visual Studio). Meson is simpler but CMake's ecosystem dominance makes it the safer choice for a project that must build on Windows/Linux/macOS from day one. |
| Ninja | 1.12.x | Build executor (backend for CMake) | Significantly faster than Make for incremental builds. CMake generates Ninja files natively with `-G Ninja`. On Windows, avoids MSVC nmake quirks. Use Ninja on Linux/macOS, let CMake handle Visual Studio generator on Windows when IDE integration is needed. |
| GCC | 15.2 (Linux) | C compiler | Latest stable. Excellent C17 support, superior warnings (`-Wall -Wextra -Wpedantic -Werror`), AddressSanitizer and UndefinedBehaviorSanitizer built in. Use as primary development compiler on Linux. |
| Clang | 22.x (macOS/cross) | C compiler | Latest stable. Best-in-class static analysis (clang-tidy), formatting (clang-format), and sanitizer support. Default on macOS via Xcode. Also available on Linux and Windows. |
| MSVC | Latest (VS 2022/2026) | C compiler (Windows) | Required for native Windows builds. C17 support via `/std:c17`. Missing C11 atomics and `aligned_alloc` but neither is critical for a compiler/VM project. AddressSanitizer supported via `/fsanitize=address`. |

### Testing

| Library | Version | Purpose | Why Recommended |
|---------|---------|---------|-----------------|
| Unity (ThrowTheSwitch) | 2.6.1 | Unit testing framework | Pure ANSI C, single file + two headers, zero dependencies. Integrates with CMake via FetchContent or git submodule. Rich assertion macros (integers, floats, strings, arrays, memory). Portable across all target platforms and compilers. The standard choice for C-only projects -- simpler than Check (which requires fork/POSIX), lighter than Criterion (which pulls in more dependencies). |
| CTest | (bundled with CMake) | Test runner / orchestration | Built into CMake. Discovers and runs tests registered via `add_test()`. Integrates with CI pipelines. No additional installation needed. |

### Development Tools

| Tool | Purpose | Notes |
|------|---------|-------|
| clang-format | Code formatting | Enforce consistent style across the codebase. Use a `.clang-format` file in repo root. Style recommendation: `BasedOnStyle: LLVM` with project-specific overrides. Works on all platforms. |
| clang-tidy | Static analysis / linting | Catches bugs, style violations, and undefined behavior at source level. Use `compile_commands.json` from CMake (`-DCMAKE_EXPORT_COMPILE_COMMANDS=ON`). Run in CI. |
| AddressSanitizer (ASan) | Runtime memory error detection | Built into GCC, Clang, and MSVC. Detects use-after-free, buffer overflows, memory leaks. ~2x slowdown is acceptable for development/CI. Enable with `-fsanitize=address` (GCC/Clang) or `/fsanitize=address` (MSVC). |
| UndefinedBehaviorSanitizer (UBSan) | Undefined behavior detection | Catches signed integer overflow, null pointer dereference, type punning violations. Enable with `-fsanitize=undefined`. Critical for a C project -- UB is the #1 source of hard-to-find bugs. |
| Valgrind | Memory debugging (Linux only) | Valgrind 3.26.0. Does NOT support Windows. Use for deep memory analysis on Linux. On Windows, rely on ASan instead. Slower than ASan (~20x) but catches different classes of bugs. |
| GDB / LLDB | Debugging | GDB on Linux, LLDB on macOS (default with Xcode). Both work with VS Code via extensions. On Windows, use Visual Studio debugger or WinDbg. |
| Git | Version control | Standard. Use `.gitignore` for build artifacts. |

### Supporting Libraries

| Library | Version | Purpose | When to Use |
|---------|---------|---------|-------------|
| **None (standard library only)** | -- | -- | The compiler and VM should depend only on the C standard library (`<stdio.h>`, `<stdlib.h>`, `<string.h>`, `<stdint.h>`, `<stdbool.h>`, `<stdarg.h>`, `<assert.h>`, `<math.h>`, `<ctype.h>`, `<errno.h>`). This is deliberate: zero external runtime dependencies means the bootstrap compiler builds anywhere with a C17 compiler. Every data structure (hash table, dynamic array, arena allocator) should be hand-written -- this is a compiler project, not a web app. |

**Rationale for no external libraries:** The entire point of bootstrapping from C is minimal dependencies. Crafting Interpreters (clox) demonstrates that a full bytecode VM with garbage collection can be built with zero dependencies beyond libc. Every compiler-specific data structure (symbol tables, AST nodes, bytecode chunks, string interning pools) benefits from being purpose-built for the specific access patterns of a compiler. Generic libraries add abstraction overhead and API learning curves that exceed the cost of writing a 50-line hash table tuned for your symbol table's workload.

## Internal Data Structures to Implement

These are not external dependencies -- they are core infrastructure to build as part of the project.

| Structure | Purpose | Implementation Notes |
|-----------|---------|---------------------|
| Dynamic array (growable buffer) | Bytecode chunks, token lists, error lists | Generic via macros or `void*` + element size. Grow by factor of 2. |
| Hash table (open addressing) | Symbol tables, string interning, global variables | FNV-1a hash. Open addressing with linear probing or Robin Hood hashing. Load factor ~0.75. |
| Arena allocator | AST nodes, temporary compilation data | Bulk allocation, free all at once when compilation unit completes. Dramatically reduces malloc/free overhead and fragmentation. |
| String interning pool | Identifier deduplication | All identifiers stored once, compared by pointer equality. Backed by hash table. Huge performance win for type checking and symbol lookup. |
| Stack (value stack for VM) | VM operand stack | Fixed-size array with stack pointer. No dynamic allocation during execution. |
| Chunk (bytecode container) | Stores bytecode + constants + line info | Three parallel arrays: bytes, constants (value array), source lines (run-length encoded for space efficiency). |

## Compiler Architecture Decisions

| Decision | Choice | Why |
|----------|--------|-----|
| Parser type | Hand-written recursive descent + Pratt parsing for expressions | Industry standard for production compilers (GCC, Clang, V8 all use hand-written parsers). Pratt parsing elegantly handles operator precedence via a table of binding powers. Parser generators (flex/bison, ANTLR) add build complexity, limit error recovery, and are harder to debug. Walter Bright (D language creator): "Using a generator will take up about as much time as writing one by hand, and it will marry you to the generator." |
| Compilation strategy | Multi-pass (unlike clox's single-pass) | Pepper has static types, which benefit from a separate type-checking pass. Pipeline: Lexer -> Parser (AST) -> Type Checker -> Bytecode Compiler -> VM. Multi-pass enables better error messages, optimization passes later, and cleaner separation of concerns. |
| VM architecture | Stack-based | Simpler to compile to (no register allocation needed), more compact bytecode, well-proven model (JVM, CPython, CLR, Lua). Register-based VMs execute ~30% fewer instructions but require a register allocator in the compiler -- complexity not justified for v1. |
| Indentation handling | Lexer-level INDENT/DEDENT token injection | Handle indentation in the lexer (like CPython does), not the parser. Track indentation stack. Emit synthetic INDENT/DEDENT tokens at block boundaries. Parser then treats them like `{` and `}` -- standard recursive descent works unchanged. This is the proven approach used by Python, Haskell (partially), and CoffeeScript. |
| Memory management (VM) | Reference counting for v1 | Simpler than tracing GC. Handles most cases. Known weakness: reference cycles (mitigate by not having cycles in v1, or add cycle detection later). Tracing GC can be added in a future version. |
| String encoding | UTF-8 internally | Store all strings as UTF-8 byte arrays. Lengths in bytes, not codepoints. ASCII is a subset, so dog-themed keywords just work. |

## C Standard & Compiler Flags

### Recommended Compiler Flags

```bash
# GCC / Clang (development)
-std=c17 -Wall -Wextra -Wpedantic -Werror
-Wshadow -Wconversion -Wdouble-promotion -Wformat=2
-Wno-unused-parameter  # Common in compiler code with visitor patterns
-fsanitize=address,undefined -fno-omit-frame-pointer

# GCC / Clang (release)
-std=c17 -O2 -DNDEBUG -flto

# MSVC (development)
/std:c17 /W4 /WX /fsanitize=address

# MSVC (release)
/std:c17 /O2 /DNDEBUG /GL
```

### CMake Configuration

```cmake
cmake_minimum_required(VERSION 3.20)
project(pepper C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)  # No GNU extensions -- pure C17
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)  # For clang-tidy

# Sanitizers for debug builds
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    if(NOT MSVC)
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address,undefined)
    endif()
endif()

# Warning flags
if(MSVC)
    add_compile_options(/W4 /WX)
else()
    add_compile_options(
        -Wall -Wextra -Wpedantic -Werror
        -Wshadow -Wconversion -Wdouble-promotion
        -Wformat=2 -Wno-unused-parameter
    )
endif()
```

### Unity Test Integration (CMake FetchContent)

```cmake
include(FetchContent)
FetchContent_Declare(
    unity
    GIT_REPOSITORY https://github.com/ThrowTheSwitch/Unity.git
    GIT_TAG        v2.6.1
)
FetchContent_MakeAvailable(unity)

enable_testing()

# Example test
add_executable(test_lexer tests/test_lexer.c)
target_link_libraries(test_lexer PRIVATE unity pepper_lib)
add_test(NAME test_lexer COMMAND test_lexer)
```

## Project Directory Structure

```
pepper/
  CMakeLists.txt
  .clang-format
  .clang-tidy
  src/
    main.c                 # Entry point (REPL or file execution)
    common.h               # Shared types, macros, config
    memory.h / memory.c    # Arena allocator, dynamic arrays
    table.h / table.c      # Hash table implementation
    value.h / value.c      # Pepper value representation (tagged union)
    lexer.h / lexer.c      # Scanner with INDENT/DEDENT injection
    token.h                # Token types enum, Token struct
    ast.h / ast.c          # AST node definitions
    parser.h / parser.c    # Recursive descent + Pratt parsing
    typechecker.h / typechecker.c  # Static type verification
    compiler.h / compiler.c        # AST -> bytecode compilation
    chunk.h / chunk.c      # Bytecode chunk container
    vm.h / vm.c            # Virtual machine execution
    object.h / object.c    # Heap-allocated objects (strings, functions)
    debug.h / debug.c      # Bytecode disassembler, debug utilities
    stdlib/                # Built-in standard library functions
      io.c
      math_lib.c
      string_lib.c
  tests/
    test_lexer.c
    test_parser.c
    test_typechecker.c
    test_compiler.c
    test_vm.c
    test_integration.c     # End-to-end: source -> bytecode -> execution
    fixtures/               # .pepper test programs
  docs/
    bytecode_spec.md       # Bytecode format documentation
    language_spec.md       # Pepper language specification
```

## Alternatives Considered

| Recommended | Alternative | When to Use Alternative |
|-------------|-------------|-------------------------|
| C17 | C23 | When MSVC adds C23 support (no current roadmap). C23 has nice features (typeof, auto type inference, #embed) but cross-platform support is not there yet. |
| C17 | C11 | Never -- C17 is a strict superset of C11 (only defect fixes). No reason to target C11. |
| C17 | Rust | If you want memory safety guarantees in the compiler itself. Adds build complexity (cargo + cmake interop), larger learning curve. Not appropriate for a "bootstrapped from C" project. |
| CMake | Meson | If the project were Linux-only or you strongly prefer Python-like build syntax. Meson has better defaults and cleaner syntax, but smaller ecosystem, less IDE support, and weaker Windows integration. |
| CMake | Plain Makefiles | Never for cross-platform. Makefiles are not portable to Windows (without MSYS2/Cygwin). CMake generates platform-native build systems. |
| Unity | Check | If you need test isolation via fork(). Check forks each test into a subprocess so a crash doesn't kill the test runner. But fork() is POSIX-only -- does not work on Windows natively. Unity is fully cross-platform. |
| Unity | Criterion | If you want fancier output and parameterized tests. Criterion has more features but more dependencies and less portability. |
| Unity | GoogleTest | If you were writing C++. GoogleTest is C++ only. Not suitable for a pure C project. |
| Hand-written parser | flex/bison | Never for this project. Parser generators make error recovery harder, add build-time dependencies, generate hard-to-debug code, and the indentation-sensitive grammar would fight bison's LALR approach. |
| Stack-based VM | Register-based VM | If raw execution speed is the top priority and you are willing to implement a register allocator. Register VMs execute ~30% fewer instructions but the compiler complexity increase is substantial. Consider for v2 after the pipeline is proven. |
| Reference counting | Tracing GC (mark-and-sweep) | When reference cycles become a real problem (closures capturing each other, complex data structures). Plan for tracing GC in v2, but reference counting gets v1 shipped faster. |

## What NOT to Use

| Avoid | Why | Use Instead |
|-------|-----|-------------|
| LLVM as backend | Massive dependency (gigabytes), complex C++ API, defeats the purpose of "custom bytecode VM", build times measured in hours. The entire project goal is a self-contained bytecode VM. | Custom bytecode + stack-based VM |
| flex/bison (or yacc/lex) | Adds build-time code generation step, generated code is hard to debug, poor error messages, fights indentation-sensitive grammars, marries you to the tool. Walter Bright and Bob Nystrom both recommend against parser generators for real languages. | Hand-written recursive descent + Pratt parsing |
| External hash table libraries (uthash, etc.) | Adds dependency for something that takes ~100 lines to implement. Compiler hash tables have specific access patterns (mostly insert + lookup, rarely delete) that benefit from purpose-built implementations. | Hand-written hash table with FNV-1a + open addressing |
| C++ | Tempting for RAII and templates, but breaks the "bootstrapped from C" requirement, increases build complexity, and the eventual self-hosting compiler won't have C++ features anyway. | Pure C17 |
| Premake / Autotools | Premake has small ecosystem. Autotools is Unix-only and baroque. Neither matches CMake's cross-platform dominance. | CMake |
| GLib or APR (Apache Portable Runtime) | Massive frameworks that bring in far more than you need. GLib pulls in half of GNOME. These are for applications, not for a compiler that should have zero dependencies. | C standard library only |
| Boehm GC | External dependency for garbage collection. Appropriate for quick prototypes but wrong for a language VM where you need control over GC behavior, pause times, and integration with the runtime. | Hand-written reference counting (v1) or mark-and-sweep (v2) |

## Version Compatibility Matrix

| Component | Min Version | Tested With | Notes |
|-----------|-------------|-------------|-------|
| CMake | 3.20 | 4.2.3 | 3.20 adds C17 standard support via `CMAKE_C_STANDARD 17`. Use 3.20 as minimum for widest CI compatibility. |
| GCC | 13.x | 15.2 | GCC 13+ has solid C17 and good sanitizer support. GCC 15.2 is latest stable. |
| Clang | 18.x | 22.1 | Clang 18+ for best C17 and C23 experimental support. 22.x is latest stable. |
| MSVC | VS 2019 16.8+ | VS 2022/2026 | Minimum for C17 (`/std:c17`). Requires Windows SDK 10.0.20348.0+. |
| Unity | 2.6.x | 2.6.1 | Latest release (Jan 2025). Pin to v2.6.1 in FetchContent. |
| Ninja | 1.10+ | 1.12.x | Any recent version works. |

## Sources

- [CMake Official Downloads](https://cmake.org/download/) -- Verified CMake 4.2.3 as latest stable (HIGH confidence)
- [ThrowTheSwitch Unity Releases](https://github.com/ThrowTheSwitch/Unity/releases) -- Verified Unity v2.6.1 as latest (HIGH confidence)
- [GCC 15 Release Series](https://gcc.gnu.org/gcc-15/) -- Verified GCC 15.2 as latest stable (HIGH confidence)
- [LLVM Releases](https://github.com/llvm/llvm-project/releases) -- Verified Clang/LLVM 22.1.0 as latest stable (HIGH confidence)
- [MSVC C11/C17 Support](https://learn.microsoft.com/en-us/cpp/overview/install-c17-support?view=msvc-170) -- Verified C17 support with limitations (HIGH confidence)
- [Crafting Interpreters - Bytecode VM](https://craftinginterpreters.com/a-bytecode-virtual-machine.html) -- Architecture reference for clox (HIGH confidence)
- [Crafting Interpreters - Compiling Expressions](https://craftinginterpreters.com/compiling-expressions.html) -- Pratt parsing reference (HIGH confidence)
- [AddressSanitizer Wiki](https://github.com/google/sanitizers/wiki/addresssanitizer) -- Cross-platform sanitizer support (HIGH confidence)
- [Clang-Tidy Documentation](https://clang.llvm.org/extra/clang-tidy/) -- Static analysis tooling (HIGH confidence)
- [CMake Unity Integration Tutorial](https://honeytreelabs.com/posts/cmake-unity-integration/) -- FetchContent pattern (MEDIUM confidence)
- [Stack vs Register VM comparison (Simek 2025)](https://onlinelibrary.wiley.com/doi/full/10.1002/spe.70014) -- VM architecture tradeoffs (MEDIUM confidence)
- [Pratt Parsers: Expression Parsing Made Easy](https://journal.stuffwithstuff.com/2011/03/19/pratt-parsers-expression-parsing-made-easy/) -- Bob Nystrom on Pratt parsing (HIGH confidence)
- [Principled Parsing for Indentation-Sensitive Languages](https://michaeldadams.org/papers/layout_parsing/) -- Academic reference for offside rule (MEDIUM confidence)
- [awesome-compilers on GitHub](https://github.com/aalhour/awesome-compilers) -- Ecosystem survey (LOW confidence -- curated list, not authoritative)

---
*Stack research for: Pepper programming language (compiled, custom bytecode VM, bootstrapped from C)*
*Researched: 2026-02-24*
