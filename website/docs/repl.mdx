---
id: repl
title: REPL Guide
description: Writing and running Pepper code interactively.
sidebar_position: 7
---

# REPL Guide

The Pepper REPL (Read-Eval-Print Loop) lets you write and run Pepper code interactively, one input at a time. Everything that works in a `.poodle` script works identically in the REPL.

## Starting the REPL

Run the `pepper` binary with no arguments:

```text
$ build/pepper
Pepper REPL v0.1.0 -- Type expressions to evaluate, Ctrl+D to exit
🐕 pepper>
```

Exit at any time with **Ctrl+D** (EOF) or **Ctrl+C**. On exit the REPL prints:

```text
Goodbye! Woof!
```

## Expression auto-display

When the only thing on a line is an expression, the REPL evaluates it and prints the result with a `=>` prefix — no `bark()` needed:

```text
🐕 pepper> 2 + 2
=> 4
🐕 pepper> "hello"
=> hello
🐕 pepper> 3.14 * 2.0
=> 6.28
🐕 pepper> true
=> true
```

Calls to `bark()` print directly without the prefix, because bark returns void:

```text
🐕 pepper> bark("woof")
woof
```

## Persistent state

Variables, functions, and breeds defined in one input remain available in every subsequent input of the session.

### Variables

```text
🐕 pepper> let score: int = 100
🐕 pepper> score
=> 100
🐕 pepper> let name: str = "Rex"
🐕 pepper> bark(f"{name} scored {score} points")
Rex scored 100 points

🐕 pepper> mut counter: int = 0
🐕 pepper> counter = counter + 1
🐕 pepper> counter = counter + 1
🐕 pepper> counter
=> 2
```

### Functions

Define once; call from any later input — even calling functions defined in earlier inputs:

```text
🐕 pepper> fn greet(name: str): str:
...>     fetch "Hello, " + name + "!"
...>
🐕 pepper> greet("world")
=> Hello, world!

🐕 pepper> fn double(n: int): int:
...>     fetch n * 2
...>
🐕 pepper> fn quadruple(n: int): int:
...>     fetch double(double(n))
...>
🐕 pepper> quadruple(5)
=> 20
```

### Breeds

```text
🐕 pepper> breed Point:
...>     x: int
...>     y: int
...>     trick to_str(): str:
...>         fetch f"({paw.x}, {paw.y})"
...>
🐕 pepper> let p = Point(x: 3, y: 4)
🐕 pepper> p.to_str()
=> (3, 4)
🐕 pepper> p.x
=> 3
```

## Multi-line input

The REPL detects when more input is needed and shows a `...>` continuation prompt.

**Trailing colon:** any line ending with `:` opens a block. Type the body, then press Enter on an empty line to execute:

```text
🐕 pepper> fn fib(n: int): int:
...>     sniff n <= 1:
...>         fetch n
...>     fetch fib(n - 1) + fib(n - 2)
...>
🐕 pepper> fib(10)
=> 55
```

**Unbalanced brackets** also continue collecting until they balance:

```text
🐕 pepper> let nums: [int] = [
...>     1, 2, 3,
...>     4, 5
...> ]
🐕 pepper> nums
=> [1, 2, 3, 4, 5]
```

## Type checking

The REPL runs the same static type checker as script mode — errors are reported before execution, with a source caret:

```text
🐕 pepper> let x: int = "hello"
<repl>:1:17: error: type mismatch: expected int, got str
```

The checker remembers types from previous inputs, so it catches cross-input mistakes too:

```text
🐕 pepper> add("wrong", 2)
<repl>:1:5: error: argument 1: expected int, got str
```

## Error recovery

A bad input — type error, parse error, or runtime error — does **not** end the session or corrupt state. The REPL rolls back partial changes and resumes cleanly:

```text
# compile-time error: input rejected before execution
🐕 pepper> let x: int = 42
🐕 pepper> let bad: int = "oops"
<repl>:1:17: error: type mismatch: expected int, got str
🐕 pepper> x
=> 42

# runtime error: state restored to before the failed input
🐕 pepper> mut y: int = 10
🐕 pepper> bark(1 / 0)
<repl>:1:6: runtime error: division by zero
🐕 pepper> y
=> 10
```

Variables defined in the same failed input are rolled back too, so the session is always consistent.

## Module imports

`retrieve` works exactly as in scripts; imported names persist for the rest of the session:

```text
🐕 pepper> retrieve sqrt from "math"
🐕 pepper> sqrt(16.0)
=> 4.0
🐕 pepper> retrieve min, max from "math"
🐕 pepper> min(3, 7)
=> 3
```

## Tab completion and history

- **Tab** completes keywords (`let`, `bark`, `sniff`, `breed`, …) and every variable/function/breed you've defined this session.
- **↑ / ↓ arrows** recall previous inputs (up to 256 entries per session; not saved between sessions).

## Worked session transcript

A complete session covering variables, functions, a breed, cross-input usage, a type error, and recovery:

```text
🐕 pepper> let greeting: str = "Woof"
🐕 pepper> greeting
=> Woof

🐕 pepper> fn shout(msg: str): str:
...>     fetch msg + "!"
...>
🐕 pepper> shout(greeting)
=> Woof!

🐕 pepper> breed Dog:
...>     name: str
...>     age: int
...>     trick describe(): str:
...>         fetch f"{paw.name} is {paw.age} years old"
...>
🐕 pepper> let d = Dog(name: "Biscuit", age: 3)
🐕 pepper> d.describe()
=> Biscuit is 3 years old

🐕 pepper> shout(d.describe())
=> Biscuit is 3 years old!

# --- Deliberate type error: rejected, state preserved ---
🐕 pepper> let bad: int = "not an int"
<repl>:1:17: error: type mismatch: expected int, got str

# --- Previous definitions are still intact ---
🐕 pepper> d.name
=> Biscuit
🐕 pepper> shout(greeting)
=> Woof!
```

## F-strings

```text
🐕 pepper> let x: int = 7
🐕 pepper> f"the answer is {x * 6}"
=> the answer is 42
```

## Limitations in this version

Planned for future releases:

- **Variable redefinition** — each name can be defined once per session.
- **Function redefinition** — a function name cannot be rebound.
- **`:type` introspection** — inspecting an expression's type without executing it.
- **`_` last-result variable** — the last result isn't auto-bound to `_`.
- **Persistent history** — command history isn't saved to disk between sessions.
