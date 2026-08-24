---
id: tutorial
title: Tutorial
description: A hands-on walkthrough of the Pepper language.
sidebar_position: 2
---

# Tutorial

A hands-on walkthrough of the Pepper language. This is the friendly tour — for the precise spec, see the [language reference](./language-reference.md).

## 0. Build and run

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
build/pepper examples/hello.poodle
```

Run `build/pepper` with no arguments for an interactive REPL, or `build/pepper yourfile.poodle` to run a script. Source files end in `.poodle`.

## 1. Hello, world

```poodle
bark("Hello, world!")
```

`bark` is Pepper's print. Save it as `hello.poodle` and run it.

Line comments start with `#`. Nested block comments use `#| ... |#`:

```poodle
#| This whole block is ignored.
   #| Blocks can nest. |#
|#
```

## 2. Variables and types

Bindings are introduced with `let` (immutable) or `mut` (mutable). Their type may be written explicitly or inferred from the initializer:

```poodle
let name: str = "Rex"
mut age: int = 3
age = age + 1          # mut can be reassigned; let cannot

let pi: float = 3.14159
let happy: bool = true
let inferred = "Pepper"
```

Pepper remains statically typed when an annotation is omitted. Empty collection literals may need an explicit type because there is nothing to infer from. There is no implicit int/float conversion.

## 3. Talking with f-strings

```poodle
let name: str = "Ada"
let n: int = 4
bark(f"{name} has {n} tasks")       # Ada has 4 tasks
```

Anything inside `{...}` is an expression. Use `{{` and `}}` for literal braces.

## 4. Functions

`fn` declares a function with typed parameters and a return type. `fetch` returns a value.

```poodle
fn add(a: int, b: int): int:
    fetch a + b

bark(add(2, 3))        # 5
```

Parameters can have defaults, and you can pass arguments by name:

```poodle
fn greet(name: str, excited: bool = false): str:
    sniff excited:
        fetch f"Hi {name}!"
    fetch f"Hi {name}."

bark(greet("Sam"))
bark(greet("Sam", excited: true))
```

## 5. Making decisions

`sniff` / `esniff` / `else` are if / elif / else. Blocks are indented.

```poodle
fn sign_of(n: int): str:
    sniff n > 0:
        fetch "positive"
    esniff n < 0:
        fetch "negative"
    else:
        fetch "zero"
```

Strings support lexicographic ordering, and `**` is right-associative and binds tighter than unary minus:

```poodle
bark("apple" < "banana")  # true
bark(-2 ** 2)              # -4
bark(2 ** 3 ** 2)          # 512
```

Integer powers reject negative exponents and overflow at runtime. Use a float operand or `math.pow` when a fractional result is intended; mutable numeric bindings also support `**=`.

## 6. Loops

`loop` covers both counting and conditional loops. Ranges `a..b` are start-inclusive, end-exclusive.

```poodle
loop i in 1..4:
    bark(i)            # 1, 2, 3

loop i in 0..7 step 2:
    bark(i)            # 0, 2, 4, 6

loop i in 5..0 step -2:
    bark(i)            # 5, 3, 1

mut total: int = 0
loop n in 1..101:
    total += n         # compound assignment
bark(total)            # 5050

mut x: int = 8
loop while x > 1:
    x = x / 2
    bark(x)
```

`sit` breaks out of a loop; `stay` continues to the next iteration. Label a loop after `loop` when nested code must target it directly:

```poodle
loop outer i in 0..10:
    loop j in 0..10:
        sniff i + j == 12:
            sit outer
```

## 7. Collections

```poodle
mut nums: [int] = [3, 1, 2]
nums.push(4)
nums.sort()
bark(nums.join(", "))          # 1, 2, 3, 4
bark(f"sum={nums.sum()} max={nums.max()}")
nums.sort_desc()
nums.insert(1, 9)
bark(nums.remove_at(2))
nums.extend([7, 8])

let ages: dict[str, int] = {"Rex": 3, "Fido": 5}
bark(ages.get("Rex", 0))       # 3

let seen: set[int] = {1, 2, 2, 3}
bark(seen.length())            # 3

let point: (int, int) = (3, 4)
bark(point.length())           # 2

let letters: [str] = "hé".chars()
bark(letters)                  # ["h", "é"]
```

`clear()` empties an array. Pepper has no separate `char` type; `chars()` returns one-code-point strings.

## 8. Breeds (structs with methods)

A `breed` groups data and behavior. Methods are `trick`s, and `paw` is self. Fields are written `name: type` — no `let`/`mut`.

```poodle
breed Counter:
    value: int
    trick increment(): int:
        paw.value += 1
        fetch paw.value

mut c: Counter = Counter(value: 0)
bark(c.increment())            # 1
bark(c.increment())            # 2
```

Breeds support single inheritance with `extends`, `override`, and `super`:

```poodle
breed Animal:
    name: str
    static trick category(): str:
        fetch "animal"
    trick speak(): str:
        fetch "..."

breed Cat extends Animal:
    override trick speak(): str:
        fetch "Meow"

let kitty: Cat = Cat(name: "Whiskers")
bark(kitty.speak())            # Meow
bark(Cat.category())           # animal
```

Static tricks are called on the breed, have no `paw`, and can be inherited or overridden with `override static trick`. Inside a matching override, `super.method()` calls the parent implementation.

## 9. Enums

An enum is a distinct int-backed type. Members start at `0` unless an explicit nonnegative decimal value is supplied:

```poodle
enum Status:
    Pending
    Running = 4
    Done

let current: Status = Status.Done
let labels: dict[Status, str] = {Status.Pending: "pending"}
bark(current)                  # 5
```

Enums can be referenced before their top-level declaration and used as dict keys or set elements. They do not implicitly convert to or from `int` or another enum. Names and values must be unique, and each enum is limited to 255 members.

## 10. Pattern matching

`dig` matches a value against `bone` arms. An `else` arm is required. All arms in one `dig` use the same kind of pattern — either literal values or bindings.

Matching literal values:

```poodle
fn describe(n: int): str:
    dig n:
        bone 0:
            fetch "zero"
        bone 1, 2, 3:            # one arm, several values
            fetch "small"
        else:
            fetch "some number"
```

Binding the value to a name with a guard (`when`):

```poodle
fn size(n: int): str:
    dig n:
        bone x when x > 100:
            fetch "huge"
        bone x when x > 0:
            fetch "positive"
        else:
            fetch "non-positive"
```

## 11. Using the standard library

Import individual functions with `retrieve ... from`:

```poodle
retrieve sqrt, PI from "math"
bark(sqrt(2.0))                # 1.41421
bark(PI)                       # 3.14159

retrieve upper from "str"
bark(upper("pepper"))          # PEPPER

retrieve args from "os"
bark(f"got {args().length()} arguments")
```

See the [standard library](./stdlib.md) for the full list.

## 12. Results and optional values

Fallible functions return `result[T]`, built with `ok(value)` or `err(message)`. `snag` unwraps an `ok` or returns the `err` from the current `result`-returning function:

```poodle
retrieve try_int from "str"

dig try_int("42"):
    bone ok(n):
        bark(n + 1)
    bone err(message):
        bark(message)
    else:
        bark("unreachable")
```

Optional values use `maybe[T]`, `something(value)`, and `nothing`; `or else` supplies a fallback.

## 13. The REPL

Run `build/pepper` with no arguments. Definitions persist across inputs, you get type errors immediately, and an invalid input never corrupts your session:

```text
🐕 pepper> let x: int = 21
🐕 pepper> bark(x * 2)
42
```

More in the [REPL guide](./repl.mdx).

## Where next

- [Language reference](./language-reference.md) — the full language spec
- [Standard library](./stdlib.md) — every library function
- [Keyword cheat sheet](./keywords.md) — Pepper's keywords at a glance
- [Examples](./examples.md) — runnable programs, from FizzBuzz to A* pathfinding
