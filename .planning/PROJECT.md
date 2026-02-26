# Pepper

## What This Is

Pepper is a statically-typed, compiled programming language with Python-like indentation-based syntax and selective dog-themed keywords. It compiles to custom bytecode running on a stack-based Pepper VM, with the compiler and VM bootstrapped from C. The language supports variables, functions with closures and default parameters, conditionals, loops, typed arrays, dictionaries, sets, tuples, matrices, breed (struct) types with single inheritance and pattern matching, a module system, standard library, and an interactive REPL. Cross-platform (Windows, Linux, macOS).

## Core Value

A working compiled language with dog-themed personality that can compile and run real programs — proving the full pipeline (lexer → parser → type checker → bytecode compiler → VM) works end-to-end.

## Requirements

### Validated

- ✓ Lexer that tokenizes Pepper source with dog-themed keywords — v1.0
- ✓ Parser that handles indentation-based scoping — v1.0
- ✓ Static type system with type checking at compile time — v1.0
- ✓ Bytecode compiler generating Pepper bytecode — v1.0
- ✓ Virtual machine executing Pepper bytecode — v1.0
- ✓ Cross-platform build (Windows, Linux, macOS) — v1.0
- ✓ Core language features: variables, functions, conditionals, loops — v1.0
- ✓ Dog-themed keyword set (bark, retrieve, fetch, sniff, etc.) — v1.0
- ✓ Basic standard library (I/O, math, string operations) — v1.0
- ✓ REPL and script execution mode — v1.0
- ✓ Default parameter values for functions — v1.1
- ✓ Dictionaries/maps with typed keys and values — v1.1
- ✓ Sets with typed elements — v1.1
- ✓ Tuples as immutable fixed-size heterogeneous collections — v1.1
- ✓ Matrices as 2D numeric arrays with math operations — v1.1
- ✓ Pattern matching (dig/bone) for value and type matching — v1.1
- ✓ Single inheritance for breed types with trick overriding and super — v1.1

### Active

(None — define in next milestone)

### Out of Scope

- Type inference — explicit static typing is a core design choice
- Self-hosting compiler — deferred until language is more mature
- Package manager — not needed until there's a community
- IDE/editor plugins — defer to v2+
- Tracing garbage collector — ref counting sufficient; manual free where needed
- Concurrency/async — single-threaded VM is fine; colored function problem adds huge complexity
- Macros/metaprogramming — years to stabilize
- Multiple inheritance — diamond problem complexity
- Implicit type conversions — require explicit casting
- "Did you mean?" suggestions — nice DX but not language completeness priority
- Built-in testing framework — defer to v2+
- Dict iteration with two-variable unpacking — v2+ (elements() workaround exists)
- Exhaustive pattern matching — v2+ (else arm required for now)
- Abstract methods / interfaces — v2+

## Context

**Current State (v1.1 shipped):**

28,771 lines of C (including vendored libs). Tech stack: C17, CMake, Ninja, Unity test framework. ASan/UBSan enabled from day one. Zero external dependencies beyond linenoise (vendored). 13 phases, 39 plans completed across 2 milestones.

**Language Design:**

Pepper uses selective dog theming — keywords that benefit from personality are dog-themed, while types and operators stay conventional for readability.

| Pepper | Meaning |
|--------|---------|
| `bark` | print |
| `retrieve` | import |
| `fetch` | return |
| `sit` | break |
| `stay` | continue |
| `loop` | loop |
| `sniff` | if |
| `esniff` | elif |
| `else` | else |
| `good` | true |
| `bad` | false |
| `fn` | function |
| `breed` | class/struct |

Conventional: type names (`int`, `float`, `str`, `bool`), operators (`+`, `-`, `*`, `/`, `==`, `!=`, `and`, `or`, `not`), variable binding (`let`, `mut`).

**Syntax Style:**

- Indentation-based scoping (like Python)
- Static types with annotations on function parameters and return types
- Range syntax (`1..n`) for loops

**Example Program:**

```pepper
retrieve math

fn fizzbuzz(n: int):
    loop i in 1..n:
        sniff i % 15 == 0:
            bark("FizzBuzz")
        esniff i % 3 == 0:
            bark("Fizz")
        esniff i % 5 == 0:
            bark("Buzz")
        else:
            bark(i)

fizzbuzz(100)
```

**Bootstrap Strategy:**

1. ✓ Write initial compiler + VM in C (v1.0)
2. Prove the language works by compiling real programs
3. Future: rewrite the compiler in Pepper itself (self-hosting)

**Known Technical Debt:**
- REPL skips type checker (no cross-input state tracking for globals)
- UTF-8 codepoint indexing is O(n) per access
- String method dispatch uses name comparison (not vtable)
- IO module uses static file handle table (max 64 handles)
- Unchecked plan checkboxes in ROADMAP.md (phases 3-7 plans not ticked in Plans sections — cosmetic only, all have SUMMARYs)

## Constraints

- **Bootstrap language**: C — initial compiler and VM written in C for portability
- **Target**: Custom bytecode + VM — not LLVM, not transpiling
- **Platform**: Cross-platform from the start (Windows, Linux, macOS)
- **Type system**: Statically typed — all types known at compile time

## Key Decisions

| Decision | Rationale | Outcome |
|----------|-----------|---------|
| Custom bytecode + VM over LLVM | Full control over compilation pipeline, simpler dependency story, educational value | ✓ Good — clean 21k LOC implementation |
| Bootstrap from C | Maximum portability, no runtime dependencies for bootstrap compiler | ✓ Good — builds on all 3 platforms |
| Selective dog theming | Balance personality with usability — themed keywords for fun, conventional types/operators for clarity | ✓ Good — readable yet distinctive |
| Indentation-based scoping | Python-like feel, matches the "Python but dog-themed" vision | ✓ Good — INDENT/DEDENT token approach works well |
| Static typing | Catches errors at compile time, needed for efficient bytecode generation | ✓ Good — poison type prevents error cascades |
| Tagged union values over NaN-boxing | Debuggability over performance | ✓ Good — clear, correct implementation |
| void* DynArray with typed macros | Simpler than code-generating DECLARE_ARRAY | ✓ Good — single implementation, type-safe API |
| ObjFunction per-function Chunk (clox pattern) | Clean function compilation model | ✓ Good — closures and recursion work correctly |
| Linenoise vendored for REPL | Cross-platform line editing without heavy deps | ✓ Good — fgets fallback on Windows |
| Module execution in fresh temporary VM | Prevents corrupting caller execution state | ✓ Good — clean isolation |
| Call-site default filling (not VM-side) | Keeps OP_CALL arg_count == arity invariant simple | ✓ Good — no VM complexity |
| Copy-down inheritance (clox pattern) | Zero runtime dispatch overhead for breed methods | ✓ Good — simple and fast |
| ValueTable with open addressing | O(1) avg lookup for dict/set; SplitMix64/FNV-1a hashing | ✓ Good — clean hash table |
| Flat double* for ObjMatrix (not Value*) | No ref counting overhead for numeric arrays | ✓ Good — performant numerics |
| Cascading jumps for dig/bone | Reuses sniff/esniff compilation model for pattern matching | ✓ Good — consistent approach |
| Contextual keywords (is, as, when) | Stay as TOKEN_IDENTIFIER; only recognized in bone arm parsing | ✓ Good — no keyword pollution |

## Shipped Milestones

- **v1.0 MVP** — Full compilation pipeline, core language, stdlib, REPL (2026-02-26)
- **v1.1 Language Completeness** — Dicts, sets, tuples, matrices, inheritance, pattern matching (2026-02-26)

See `.planning/MILESTONES.md` for full details.

---
*Last updated: 2026-02-26 after v1.1 milestone*
