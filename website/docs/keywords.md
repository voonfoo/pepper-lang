---
id: keywords
title: Keyword Cheat Sheet
description: Every Pepper keyword mapped to its conventional equivalent.
sidebar_position: 3
---

# Keyword Cheat Sheet

Pepper uses a compact keyword vocabulary for control-flow and declaration constructs — every keyword mapped to its conventional equivalent, with one-line examples.

## Pepper keywords

| Pepper | Equivalent | One-line example |
|---|---|---|
| `bark` | print | `bark("Hello, world!")` |
| `fetch` | return | `fetch paw.x * paw.x + paw.y * paw.y` |
| `sniff` | if | `sniff i % 15 == 0:` |
| `esniff` | elif | `esniff i % 3 == 0:` |
| `else` | else | `else:` |
| `loop` | for / while | `loop i in 1..n:` / `loop while swapped:` |
| `sit` | break | `sit` |
| `stay` | continue | `stay` |
| `breed` | class / struct | `breed Vector2:` |
| `trick` | method | `trick magnitude_squared(): int:` |
| `paw` | self | `fetch paw.x + other.x` |
| `extends` | inheritance | `breed Cat extends Animal:` |
| `override` | override | `override trick speak(): str:` |
| `super` | parent call | `fetch super.describe() + "-derived"` |
| `retrieve ... from` | import | `retrieve sqrt from "math"` |
| `dig` | match (subject) | `dig x:` |
| `bone` | case / arm | `bone 1:` / `bone n when n > 10:` |
| `ok` | result success ctor | `fetch ok(42)` |
| `err` | result failure ctor | `fetch err("nope")` |
| `something` | maybe present ctor | `fetch something(x)` |
| `nothing` | maybe absent value | `fetch nothing` |
| `snag` | propagate err result | `let v: int = parse(s) snag` |
| `true` / `false` | booleans | `let active: bool = true` |

:::note Contextual names
`result` and `maybe` are **not reserved** — they name types only in `result[T]`/`maybe[T]` position and remain valid identifiers elsewhere.

`static`, `step`, and `while` are also recognized contextually in their grammar positions. The retired constructor names `good` and `bad` are ordinary identifiers.
:::

## Detailed examples

### bark — print to stdout

```poodle
bark("Hello, world!")
bark(f"result = {42 * 2}")
```

### fetch — return a value

```poodle
fn fib(n: int): int:
    sniff n <= 1:
        fetch n
    fetch fib(n - 1) + fib(n - 2)
```

### sniff / esniff / else — if / elif / else

```poodle
sniff i % 15 == 0:
    bark("FizzBuzz")
esniff i % 3 == 0:
    bark("Fizz")
esniff i % 5 == 0:
    bark("Buzz")
else:
    bark(i)
```

### loop — ranges, collections, while, and labels

```poodle
# range loop (inclusive start, exclusive end)
loop i in 1..11:
    bark(i)

# stepped and descending ranges
loop i in 0..7 step 2:
    bark(i)            # 0, 2, 4, 6
loop i in 5..0 step -2:
    bark(i)            # 5, 3, 1

# while loop
mut swapped: bool = true
loop while swapped:
    swapped = false
    # ... sort pass ...

# iterator loop over a collection
let nums: [int] = [10, 20, 30]
loop item in nums:
    bark(item)

# label any loop; target it from a nested loop
loop outer i in 0..10:
    loop j in 0..10:
        sniff i + j == 12:
            sit outer
```

### sit / stay — break and continue

```poodle
loop i in 0..100:
    sniff i == 5:
        sit              # break

loop i in 0..10:
    sniff i % 2 == 0:
        stay             # continue
    bark(i)              # odd numbers only
```

### breed / trick / paw — class, method, self

```poodle
breed Vector2:
    x: int
    y: int
    trick add(other: Vector2): Vector2:
        fetch Vector2(x: paw.x + other.x, y: paw.y + other.y)
    trick to_str(): str:
        fetch f"({paw.x}, {paw.y})"

let a: Vector2 = Vector2(x: 3, y: 4)
bark(a.to_str())
```

Use `static trick` for a breed-level method called as `Vector2.origin()`. Static tricks have no `paw`.

### extends / override / super — single inheritance

```poodle
breed Animal:
    name: str
    trick speak(): str:
        fetch "..."

breed Cat extends Animal:
    color: str
    override trick speak(): str:
        fetch "Meow!"

breed Derived extends Base:
    override trick describe(): str:
        fetch super.describe() + "-derived"
```

### retrieve ... from — import

```poodle
retrieve sqrt from "math"
bark(sqrt(16.0))

retrieve write_file, read_file from "io"
write_file("out.txt", "hello")

# import from another .poodle file too
retrieve double from "./utils.poodle"
bark(double(21))
```

The import form is always `retrieve <name> from "<module>"`. You can import multiple names in a comma-separated list.

### dig / bone — pattern matching

```poodle
# value patterns
dig x:
    bone 1:
        bark("one")
    bone 2:
        bark("two")
    bone 3, 4, 5:
        bark("three through five")
    else:
        bark("other")     # else is required (exhaustiveness check)

# guard patterns with `when`
dig x:
    bone n when n > 10:
        bark("big")
    else:
        bark("small")

# type patterns combine `is`, `as`, and `when`
dig value:
    bone is int as n when n > 0:
        bark(f"positive int: {n}")
    else:
        bark("something else")
```

## Conventional keywords

| Keyword | Meaning |
|---|---|
| `fn` | function definition |
| `let` / `mut` | immutable / mutable binding |
| `enum` | distinct int-backed enum declaration |
| `and` / `or` / `not` | logical operators |
| `in` | membership / loop iteration |
| `as`, `is`, `when` | pattern-arm binding, type check, guard |
| `int` `float` `str` `bool` | primitive types |

```poodle
fn greet(name: str): str:
    fetch f"Hello, {name}!"

let message: str = greet("world")   # immutable
mut counter: int = 0                # mutable
counter = counter + 1
```

## Type syntax

| Syntax | Meaning |
|---|---|
| `[T]` | Typed array, e.g. `[int]` |
| `dict[K, V]` | Dictionary, e.g. `dict[str, int]` |
| `set[T]` | Set, e.g. `set[int]` |
| `(T1, T2, ...)` | Tuple, e.g. `(int, str, bool)` |
| `matrix` | 2-D numeric matrix |
| `fn(T): R` | Function type annotation |
| `result[T]` / `maybe[T]` | Fallible / optional values |
| enum name | Distinct enum type, e.g. `Status` |

```poodle
let scores: dict[str, int] = {}
let tags: set[str] = set[str]()
let nums: [int] = [1, 2, 3]
let pair: (int, str) = (42, "answer")
```

## Built-in functions (no import needed)

| Function | Description |
|---|---|
| `bark(expr)` | Print a value to stdout (equivalent to `print`) |
| `input(prompt: str): str` | Read a line of text from stdin |

```poodle
let name: str = input("What is your name? ")
bark(f"Hello, {name}!")
```

## Standard library modules

Import individual names with `retrieve <name> from "<module>"`.

| Module | Sample names |
|---|---|
| `"math"` | abs min max pow sqrt floor ceil sin cos tan clamp random gcd lcm factorial hypot PI E |
| `"str"` | trim upper lower contains starts_with ends_with replace repeat to_int try_int pad_left … |
| `"io"` | read_file write_file open read write close read_line |
| `"os"` | args getenv exit clock |

```poodle
retrieve PI, sin, cos from "math"
bark(PI)            # 3.14159...
bark(sin(0.0))      # 0
bark(cos(0.0))      # 1
```

## Quick reference card

```text
bark(expr)                    # print
fetch expr                    # return
sniff cond: / esniff cond: / else:   # if / elif / else
loop i in start..end:         # range loop
loop i in start..end step n:  # stepped/descending range
loop outer i in start..end:   # labeled loop
loop while cond:              # while loop
loop item in collection:      # iterator loop
sit                           # break
stay                          # continue
sit outer / stay outer        # target an enclosing labeled loop
fn name(p: T): R:             # function
let x: T = val                # immutable binding
mut x: T = val                # mutable binding
breed Name:                   # class/struct
    field: T                  # field declaration
    trick method(...): R:     # method (paw = self)
    static trick make(): R:   # breed-level method (no paw)
breed Child extends Parent:   # single inheritance
    override trick method():  # override a parent method
    super.method()            # call parent method
dig expr:                     # pattern match
    bone value:               # value arm
    bone n when cond:         # guard arm
    bone is Type as binding:  # type arm
    else:                     # fallthrough (required)
retrieve name from "module"   # import
enum Name:                    # distinct int-backed enum
    First                     # 0
    Next = 4                  # explicit nonnegative decimal value
```
