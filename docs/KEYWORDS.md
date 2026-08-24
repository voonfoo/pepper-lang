# Pepper Keyword Cheat Sheet

Pepper uses a compact keyword vocabulary for control-flow and declaration constructs. This cheat sheet maps every keyword to its conventional equivalent with a one-line example. All keywords are verified against `src/lexer/token.h` and `src/lexer/lexer.c`.

---

## Pepper Keywords

| Pepper keyword | Conventional equivalent | One-line example |
|---|---|---|
| `bark` | print | `bark("Hello, world!")` |
| `fetch` | return | `fetch paw.x * paw.x + paw.y * paw.y` |
| `sniff` | if | `sniff i % 15 == 0:` |
| `esniff` | elif | `esniff i % 3 == 0:` |
| `else` | else | `else:` |
| `loop` | for / while | `loop i in 1..n:` / `loop while swapped:` |
| `breed` | class / struct | `breed Vector2:` |
| `trick` | method | `trick magnitude_squared(): int:` |
| `paw` | self | `fetch paw.x + other.x` |
| `retrieve ... from` | import | `retrieve sqrt from "math"` |
| `sit` | break | `sit` |
| `stay` | continue | `stay` |
| `true` | true | `let active: bool = true` |
| `false` | false | `let done: bool = false` |
| `dig` | match (subject) | `dig x:` |
| `bone` | case / arm | `bone 1:` / `bone n when n > 10:` |
| `extends` | extends (inheritance) | `breed Cat extends Animal:` |
| `override` | override | `override trick speak(): str:` |
| `super` | super / parent | `fetch super.describe() + "-derived"` |
| `ok` | `result` success ctor | `fetch ok(42)` |
| `err` | `result` failure ctor | `fetch err("nope")` |
| `something` | `maybe` present ctor | `fetch something(x)` |
| `nothing` | `maybe` absent value | `fetch nothing` |
| `snag` | propagate an err result | `let v: int = parse(s) snag` |

> `result` and `maybe` are **not** reserved — they name types only in
> `result[T]` / `maybe[T]` position and remain valid identifiers elsewhere.

---

## Detailed Examples

### `bark` — print to stdout

```poodle
bark("Hello, world!")
bark(f"result = {42 * 2}")
```

### `fetch` — return a value from a function or method

```poodle
fn fib(n: int): int:
    sniff n <= 1:
        fetch n
    fetch fib(n - 1) + fib(n - 2)
```

### `sniff` / `esniff` / `else` — if / elif / else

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

### `loop` — for-range loop and while loop

Range loop (inclusive start, exclusive end):

```poodle
loop i in 1..11:
    bark(i)

loop i in 10..0 step -2:
    bark(i)  # 10, 8, 6, 4, 2
```

While-style loop:

```poodle
mut swapped: bool = true
loop while swapped:
    swapped = false
    # ... sort pass ...
```

Iterator loop over an array:

```poodle
let nums: [int] = [10, 20, 30]
loop item in nums:
    bark(item)
```

Loops may be labeled after `loop`; `sit label` and `stay label` target that
enclosing loop instead of the innermost one:

```poodle
loop outer i in 0..10:
    loop j in 0..10:
        sniff i + j > 12:
            sit outer
```

### `sit` — break out of a loop

```poodle
loop i in 0..100:
    sniff i == 5:
        sit
```

### `stay` — continue to next iteration

```poodle
loop i in 0..10:
    sniff i % 2 == 0:
        stay
    bark(i)   # prints odd numbers only
```

### `breed` / `trick` / `paw` — class, method, self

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

### `extends` / `override` / `super` — single inheritance

```poodle
breed Animal:
    name: str
    trick speak(): str:
        fetch "..."

breed Cat extends Animal:
    color: str
    override trick speak(): str:
        fetch "Meow!"
```

Call a parent method with `super`:

```poodle
breed Derived extends Base:
    override trick describe(): str:
        fetch super.describe() + "-derived"
```

Breed-level methods use contextual `static` and are called on the breed, not an
instance. They have no `paw`; static overrides preserve the modifier and may
call the parent implementation with `super`:

```poodle
breed Base:
    static trick name(): str:
        fetch "base"

breed Child extends Base:
    override static trick name(): str:
        fetch super.name() + " child"

bark(Child.name())
```

### `retrieve ... from` — import from a module or file

Import individual names from the standard library:

```poodle
retrieve sqrt from "math"
bark(sqrt(16.0))
```

Import multiple names in one statement:

```poodle
retrieve write_file, read_file from "io"
write_file("out.txt", "hello")
let content: str = read_file("out.txt")
bark(content)
```

Import from another `.poodle` file:

```poodle
retrieve double from "./utils.poodle"
bark(double(21))
```

> The import form is always `retrieve <name> from "<module>"`. You can import multiple names in a comma-separated list.

### `dig` / `bone` — pattern matching

Value patterns:

```poodle
let x: int = 2
dig x:
    bone 1:
        bark("one")
    bone 2:
        bark("two")
    else:
        bark("other")
```

Guard patterns (`when`):

```poodle
dig x:
    bone n when n > 10:
        bark("big")
    else:
        bark("small")
```

The `else` arm is required as a fallthrough (exhaustiveness check).

---

## Conventional Keywords (unchanged)

These keywords look the same as in most other languages.

| Keyword | Meaning |
|---|---|
| `fn` | function definition |
| `let` | immutable binding |
| `mut` | mutable binding |
| `enum` | enum declaration |
| `and` | logical AND |
| `or` | logical OR |
| `not` | logical NOT |
| `in` | membership / loop iteration |
| `as` | binding alias in pattern arms |
| `is` | type check in pattern arms |
| `when` | guard condition in pattern arms |
| `int` | integer type |
| `float` | floating-point type |
| `str` | string type |
| `bool` | boolean type |

`as`, `is`, `when`, `while`, `step`, and `static` are contextual words rather
than reserved keywords. They take on their special meanings only in pattern,
loop, or breed contexts.

### `fn` / `let` / `mut` — functions and bindings

```poodle
fn greet(name: str): str:
    fetch f"Hello, {name}!"

let message: str = greet("world")   # immutable
mut counter: int = 0                 # mutable
counter = counter + 1
```

### `is` / `as` / `when` — used inside `bone` arms

```poodle
dig value:
    bone is int as n when n > 0:
        bark(f"positive int: {n}")
    else:
        bark("something else")
```

---

## Type Syntax

| Syntax | Meaning |
|---|---|
| `int` | Integer |
| `float` | Float |
| `str` | String |
| `bool` | Boolean (`true` or `false`) |
| `[T]` | Typed array, e.g. `[int]`, `[str]` |
| `dict[K, V]` | Dictionary, e.g. `dict[str, int]` |
| `set[T]` | Set, e.g. `set[int]` |
| `(T1, T2, ...)` | Tuple, e.g. `(int, str, bool)` |
| `matrix` | 2-D numeric matrix |
| `fn(T): R` | Function type annotation |
| `Name` | User-defined breed or enum type |

```poodle
let scores: dict[str, int] = {}
let tags: set[str] = set[str]()
let nums: [int] = [1, 2, 3]
let pair: (int, str) = (42, "answer")
```

---

## Built-in Functions (no import needed)

| Function | Description |
|---|---|
| `bark(expr)` | Print a value to stdout (equivalent to `print`) |
| `input(prompt: str): str` | Read a line of text from stdin |

```poodle
let name: str = input("What is your name? ")
bark(f"Hello, {name}!")
```

---

## Standard Library Modules

Import individual names with `retrieve <name> from "<module>"`.

| Module | Sample names |
|---|---|
| `"math"` | `abs`, `min`, `max`, `pow`, `sqrt`, `floor`, `ceil`, `sin`, `cos`, `tan`, `clamp`, `random`, `PI`, `E` |
| `"str"` | `trim`, `upper`, `lower`, `contains`, `starts_with`, `ends_with`, `replace`, `repeat`, `to_int`, `to_float`, `is_numeric`, `pad_left`, `pad_right` |
| `"io"` | `read_file`, `write_file`, `open`, `read`, `write`, `close`, `read_line` |

```poodle
retrieve PI, sin, cos from "math"
bark(PI)            # 3.14159...
bark(sin(0.0))      # 0
bark(cos(0.0))      # 1
```

---

## Quick Reference Card

```
bark(expr)                    # print
fetch expr                    # return
sniff cond: / esniff cond: / else:   # if / elif / else
loop i in start..end:         # range loop
loop i in start..end step n:  # stepped/descending range (n must be nonzero)
loop label item in values:    # labeled loop
loop while cond:              # while loop
loop item in collection:      # iterator loop
sit                           # break
stay                          # continue
sit label / stay label        # target an enclosing labeled loop
fn name(p: T): R:             # function
let x: T = val                # immutable binding
mut x: T = val                # mutable binding
breed Name:                   # class/struct
  field: T                    # field declaration
  trick method(...): R:       # method (paw is implicit self)
  static trick method(): R:   # breed-level method (no paw)
breed Child extends Parent:   # single inheritance
  override trick method():    # override a parent method
  super.method()              # call parent method
enum Name:                    # distinct int-backed enum type
  Member / Other = 4          # implicit or explicit decimal value
dig expr:                     # pattern match
  bone value:                 # value arm
  bone n when cond:           # guard arm
  bone is Type as binding:    # type arm
  else:                       # fallthrough (required)
retrieve name from "module"   # import
```
