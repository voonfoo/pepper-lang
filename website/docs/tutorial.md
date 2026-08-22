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

## 2. Variables and types

Bindings are introduced with `let` (immutable) or `mut` (mutable), and carry an explicit type annotation:

```poodle
let name: str = "Rex"
mut age: int = 3
age = age + 1          # mut can be reassigned; let cannot

let pi: float = 3.14159
let happy: bool = true
```

Pepper is statically typed and does not infer types for bindings — write the type. There is no implicit int/float conversion.

## 3. Talking with f-strings

```poodle
let dog: str = "Rex"
let n: int = 4
bark(f"{dog} is {n} years old")     # Rex is 4 years old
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

## 6. Loops

`loop` covers both counting and conditional loops. Ranges `a..b` are start-inclusive, end-exclusive.

```poodle
loop i in 1..4:
    bark(i)            # 1, 2, 3

mut total: int = 0
loop n in 1..101:
    total += n         # compound assignment
bark(total)            # 5050

mut x: int = 8
loop while x > 1:
    x = x / 2
    bark(x)
```

`sit` breaks out of a loop; `stay` continues to the next iteration.

## 7. Collections

```poodle
mut nums: [int] = [3, 1, 2]
nums.push(4)
nums.sort()
bark(nums.join(", "))          # 1, 2, 3, 4
bark(f"sum={nums.sum()} max={nums.max()}")

let ages: dict[str, int] = {"Rex": 3, "Fido": 5}
bark(ages.get("Rex", 0))       # 3

let seen: set[int] = {1, 2, 2, 3}
bark(seen.length())            # 3

let point: (int, int) = (3, 4)
bark(point.length())           # 2
```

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
    trick speak(): str:
        fetch "..."

breed Cat extends Animal:
    override trick speak(): str:
        fetch "Meow"

let kitty: Cat = Cat(name: "Whiskers")
bark(kitty.speak())            # Meow
```

## 9. Pattern matching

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

## 10. Using the standard library

Import individual functions with `retrieve ... from`:

```poodle
retrieve sqrt, PI from "math"
bark(sqrt(2.0))                # 1.41421
bark(PI)                       # 3.14159

retrieve upper from "str"
bark(upper("woof"))            # WOOF

retrieve args from "os"
bark(f"got {args().length()} arguments")
```

See the [standard library](./stdlib.md) for the full list.

## 11. The REPL

Run `build/pepper` with no arguments. Definitions persist across inputs, you get type errors immediately, and a bad input never corrupts your session:

```text
🐕 pepper> let x: int = 21
🐕 pepper> bark(x * 2)
42
```

More in the [REPL guide](./repl.mdx).

## Where next

- [Language reference](./language-reference.md) — the full language spec
- [Standard library](./stdlib.md) — every library function
- [Keyword cheat sheet](./keywords.md) — the dog-themed keywords at a glance
- [Examples](./examples.md) — runnable programs, from FizzBuzz to A* pathfinding
