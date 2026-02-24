# Pepper

## What This Is

Pepper is a statically-typed, compiled programming language with Python-like indentation-based syntax and selective dog-themed keywords. It compiles to custom bytecode running on a Pepper VM, with the initial compiler and VM bootstrapped from C. The language targets cross-platform support (Windows, Linux, macOS).

## Core Value

A working compiled language with dog-themed personality that can compile and run real programs — proving the full pipeline (lexer → parser → type checker → bytecode compiler → VM) works end-to-end.

## Requirements

### Validated

(None yet — ship to validate)

### Active

- [ ] Lexer that tokenizes Pepper source with dog-themed keywords
- [ ] Parser that handles indentation-based scoping
- [ ] Static type system with type checking at compile time
- [ ] Bytecode compiler generating Pepper bytecode
- [ ] Virtual machine executing Pepper bytecode
- [ ] Cross-platform build (Windows, Linux, macOS)
- [ ] Core language features: variables, functions, conditionals, loops
- [ ] Dog-themed keyword set (bark, retrieve, fetch, sniff, etc.)
- [ ] Basic standard library (I/O, math, string operations)
- [ ] REPL or script execution mode

### Out of Scope

- Self-hosting compiler — deferred to future milestone after v1 proves the pipeline
- Package manager — not needed until there's a community
- IDE/editor plugins — nice-to-have, not v1
- Garbage collector — manual memory or simple reference counting for v1
- Concurrency/async — complexity not justified for v1

## Context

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

1. Write initial compiler + VM in C
2. Prove the language works by compiling real programs
3. Future: rewrite the compiler in Pepper itself (self-hosting)

## Constraints

- **Bootstrap language**: C — initial compiler and VM written in C for portability
- **Target**: Custom bytecode + VM — not LLVM, not transpiling
- **Platform**: Cross-platform from the start (Windows, Linux, macOS)
- **Type system**: Statically typed — all types known at compile time

## Key Decisions

| Decision | Rationale | Outcome |
|----------|-----------|---------|
| Custom bytecode + VM over LLVM | Full control over compilation pipeline, simpler dependency story, educational value | — Pending |
| Bootstrap from C | Maximum portability, no runtime dependencies for bootstrap compiler | — Pending |
| Selective dog theming | Balance personality with usability — themed keywords for fun, conventional types/operators for clarity | — Pending |
| Indentation-based scoping | Python-like feel, matches the "Python but dog-themed" vision | — Pending |
| Static typing | Catches errors at compile time, needed for efficient bytecode generation | — Pending |

---
*Last updated: 2026-02-24 after initialization*
