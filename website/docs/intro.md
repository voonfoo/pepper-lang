---
id: intro
title: Introduction
description: Pepper is a statically typed, compiled language with Python-like indentation and dog-themed keywords.
sidebar_position: 1
slug: /
---

# Pepper 🐕

Pepper is a statically typed, compiled programming language with Python-like indentation, a custom bytecode VM, and dog-themed keywords. It compiles to custom bytecode that runs on a stack-based Pepper VM written in C. The goal: a fully working compiled language with personality — proving the full pipeline (lexer → parser → type checker → bytecode compiler → VM) end-to-end.

File extension: `.poodle`.

## Hello, world

```poodle title="hello.poodle"
bark("Hello, world!")
```

## Why Pepper?

- **Fully compiled pipeline** — lexer → parser → type checker → bytecode → VM, all in C.
- **Python-style syntax** — significant indentation, no braces.
- **Statically typed** — errors caught at compile time, including in the REPL.
- **Batteries included** — arrays, dicts, sets, tuples, matrices, breeds, closures, lambdas.
- **Explicit errors** — no exceptions, no null; fallibility lives in `result[T]` and `maybe[T]`.
- **Personality** — you don't print, you `bark()`. You don't return, you `fetch`.

## Quick start

Requirements: C17 compiler (clang ≥ 14 or GCC ≥ 11), CMake ≥ 3.20, Ninja.

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
build/pepper examples/hello.poodle

# ...or try the interactive REPL
build/pepper
```

:::note macOS
On macOS 15 / AppleClang 17, the Debug build's AddressSanitizer deadlocks at startup due to a dyld shared cache incompatibility. Use **Release** for local development. See [CONTRIBUTING.md](https://github.com/voonfoo/pepper-lang/blob/main/CONTRIBUTING.md).
:::

## Interactive REPL

Run `build/pepper` with no arguments. Definitions persist across inputs:

```text
🐕 pepper> bark("woof!")
woof!
🐕 pepper> 2 + 2
=> 4
🐕 pepper> let x: int = 10
🐕 pepper> x * 3
=> 30
```

Exit with Ctrl+D or Ctrl+C. See the [REPL guide](./repl.mdx).

## Where next

- [Tutorial](./tutorial.md) — hands-on walkthrough
- [Language reference](./language-reference.md) — full spec
- [Standard library](./stdlib.md) — every function and method
- [Keyword cheat sheet](./keywords.md) — the dog-themed keywords
- [Examples](./examples.md) — runnable programs
