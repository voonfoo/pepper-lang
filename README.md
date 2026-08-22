# Pepper

Pepper is a statically typed, compiled programming language with Python-like indentation, a custom bytecode VM, and dog-themed keywords. It compiles to custom bytecode that runs on a stack-based Pepper VM written in C. The goal: a fully working compiled language with personality — proving the full pipeline (lexer → parser → type checker → bytecode compiler → VM) end-to-end. File extension: `.poodle`.

---

## Quick start

**Requirements:** C17 compiler (clang ≥ 14 or GCC ≥ 11), CMake ≥ 3.20, Ninja.

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
build/pepper examples/hello.poodle
```

> **macOS note:** On macOS 15 / AppleClang 17, the Debug build's AddressSanitizer deadlocks at startup due to a dyld shared cache incompatibility. Use `Release` for local development. See [CONTRIBUTING.md](CONTRIBUTING.md) for details.

### Hello, world

```poodle
bark("Hello, world!")
```

### Interactive REPL

Run `build/pepper` with no arguments to enter the interactive REPL:

```
$ build/pepper
Pepper REPL v0.1.0 -- Type expressions to evaluate, Ctrl+D to exit
🐕 > bark("woof!")
woof!
🐕 > 2 + 2
=> 4
🐕 > let x: int = 10
🐕 > x * 3
=> 30
```

Variables, functions, and types defined in one input persist to the next. Exit with Ctrl+D or Ctrl+C.

---

## Keyword cheat sheet

Pepper uses dog-themed keywords for control flow and declarations. Types and operators stay conventional.

| Pepper keyword | Conventional equivalent | Example |
|---|---|---|
| `bark` | print | `bark("Hello!")` |
| `fetch` | return | `fetch paw.x + other.x` |
| `sniff` | if | `sniff i % 15 == 0:` |
| `esniff` | elif | `esniff i % 3 == 0:` |
| `else` | else | `else:` |
| `loop` | for / while | `loop i in 1..n:` / `loop while cond:` |
| `breed` | class / struct | `breed Vector2:` |
| `trick` | method | `trick add(other: Vector2): Vector2:` |
| `paw` | self | `fetch paw.x + other.x` |
| `retrieve ... from` | import | `retrieve sqrt from "math"` |
| `sit` | break | `sit` |
| `stay` | continue | `stay` |
| `dig` | match (subject) | `dig x:` |
| `bone` | case / arm | `bone 1:` / `bone n when n > 10:` |
| `extends` | inheritance | `breed Cat extends Animal:` |
| `override` | override | `override trick speak(): str:` |
| `super` | parent method call | `fetch super.describe() + "-derived"` |
| `good` / `bad` | result success / failure | `fetch good(42)` / `fetch bad("nope")` |
| `something` / `nothing` | maybe present / absent | `fetch something(x)` / `fetch nothing` |
| `snag` | propagate a bad result | `let v: int = parse(s) snag` |

Conventional (unchanged): `fn`, `let`, `mut`, `true`, `false`, `and`, `or`, `not`, `in`, `int`, `float`, `str`, `bool`.

The type names `result` and `maybe` are *contextual* — they name types only in
`result[T]` / `maybe[T]` position, so they remain usable as ordinary identifiers.

---

## FizzBuzz

A runnable showcase from [`examples/fizzbuzz.poodle`](examples/fizzbuzz.poodle):

```poodle
# FizzBuzz - the classic interview question

fn fizzbuzz(n: int):
    loop i in 1..n + 1:
        sniff i % 15 == 0:
            bark("FizzBuzz")
        esniff i % 3 == 0:
            bark("Fizz")
        esniff i % 5 == 0:
            bark("Buzz")
        else:
            bark(i)

fizzbuzz(30)
```

```sh
build/pepper examples/fizzbuzz.poodle
```

---

## Language features

### Types

Primitive types: `int`, `float`, `str`, `bool`. Collections: typed arrays `[T]`, `dict[K, V]`, `set[T]`, tuples `(T1, T2, ...)`, `Matrix`. F-strings: `f"value is {expr}"`. Ranges: `1..n` (start inclusive, end exclusive).

```poodle
let scores: dict[str, int] = {}
let tags: set[str] = set[str]()
let nums: [int] = [1, 2, 3]
let pair: (int, str) = (42, "answer")
```

Arrays and strings carry useful methods, e.g. `arr.sort()`, `arr.sum()`,
`arr.min()`/`max()`, `arr.reverse()`, `arr.count(x)`, `arr.unique()`,
`arr.enumerate()`, `arr.join(sep)`, and `str.find(sub)`/`str.reverse()`.

### Operators

Arithmetic (`+ - * / %`), comparison (`== != < > <= >=`), and logical
(`and or not`) operators behave conventionally. In addition:

- **Bitwise** (on `int`): `&`, `|`, `^`, `~`, `<<`, `>>`.
- **Compound assignment**: `+=`, `-=`, `*=`, `/=`, `%=`, `&=`, `|=`, `^=`, `<<=`, `>>=`.
- **Pipe** `|>`: threads a value into the next call as its first argument —
  `x |> f(a)` means `f(x, a)`, and chains read top-to-bottom.
- **Conditional expression** `then sniff cond else otherwise`: evaluates to
  `then` if `cond` else `otherwise` (both branches same type) —
  `let label: str = "even" sniff n % 2 == 0 else "odd"`.

```poodle
mut flags: int = 0
flags |= 1 << 3      # set bit 3
flags <<= 1

let name: str = "  woof  " |> str.trim |> str.upper   # "WOOF"
```

### Functions and closures

```poodle
fn fib(n: int): int:
    sniff n <= 1:
        fetch n
    fetch fib(n - 1) + fib(n - 2)

# Closures: inner functions capture outer variables
fn make_counter(): fn(): int:
    mut count: int = 0
    fn increment(): int:
        count = count + 1
        fetch count
    fetch increment
```

Anonymous functions (arrow lambdas) are first-class values — bind them, pass
them, return them, and they capture surrounding variables:

```poodle
let double: fn(int): int = fn(x: int): int => x * 2

fn apply(f: fn(int): int, x: int): int:
    fetch f(x)

bark(apply(double, 21))          # 42
```

### Breeds (classes) and inheritance

```poodle
breed Animal:
    name: str
    trick speak(): str:
        fetch "..."

breed Cat extends Animal:
    color: str
    override trick speak(): str:
        fetch "Meow!"

let c: Cat = Cat(name: "Whiskers", color: "orange")
bark(c.speak())
```

Fields are declared as `name: type` (no `let`/`mut` prefix). Methods use `trick`; `paw` is `self`.

### Pattern matching

```poodle
let x: int = 2
dig x:
    bone 1:
        bark("one")
    bone 2:
        bark("two")
    bone n when n > 10:
        bark(f"big: {n}")
    else:
        bark("other")
```

The `else` arm is required (exhaustiveness check).

### Error handling

Fallibility is explicit in the type system — no exceptions, no `null`. A
`result[T]` is either `good(value)` or `bad(message: str)`; a `maybe[T]` is
either `something(value)` or `nothing`.

```poodle
retrieve try_int from "str"

fn sum_two(a: str, b: str): result[int]:
    let x: int = try_int(a) snag      # propagate bad(...) like an early return
    let y: int = try_int(b) snag
    fetch good(x + y)

dig sum_two("20", "22"):
    bone good(total):
        bark(f"sum is {total}")
    bone bad(err):
        bark(f"ruh-roh: {err}")
    else:
        bark("unreachable")

let m: maybe[int] = nothing
bark(m or else -1)                    # -1  (fallback when absent)
```

`snag` may only appear inside a `result[T]`-returning function. `dig` on a
`result`/`maybe` must handle both arms (`good`/`bad` or `something`/`nothing`).
See [`examples/error_handling.poodle`](examples/error_handling.poodle).

### Modules and standard library

```poodle
retrieve sqrt, PI from "math"
bark(sqrt(16.0))    # 4.0
bark(PI)            # 3.14159...

retrieve upper, trim from "str"
bark(upper("hello"))   # HELLO

retrieve read_file, write_file from "io"
write_file("out.txt", "woof")
bark(read_file("out.txt"))
```

**Stdlib modules:**

| Module | Functions / constants |
|---|---|
| `"math"` | `abs`, `min`, `max`, `pow`, `sqrt`, `floor`, `ceil`, `round`, `sign`, `exp`, `log`, `log2`, `log10`, `sin`, `cos`, `tan`, `asin`, `acos`, `atan`, `atan2`, `clamp`, `random`, `gcd`, `lcm`, `factorial`, `hypot`, `PI`, `E` |
| `"str"` | `trim`, `upper`, `lower`, `contains`, `starts_with`, `ends_with`, `replace`, `repeat`, `to_int`, `to_float`, `try_int`, `try_float`, `is_numeric`, `pad_left`, `pad_right` |
| `"io"` | `read_file`, `write_file`, `read_file_result`, `write_file_result`, `open`, `read`, `write`, `close`, `read_line` |
| `"os"` | `args`, `getenv`, `exit`, `clock` |

**Built-in functions** (no import needed): `bark(expr)`, `input(prompt: str): str`.

---

## CLI flags

```
build/pepper file.poodle              # run a script
build/pepper run file.poodle          # explicit run subcommand
build/pepper file.poodle arg1 arg2    # arguments after the script reach os.args()
build/pepper file.poodle --disassemble  # print bytecode then run
build/pepper file.poodle --debug        # trace execution
build/pepper check file.poodle        # type-check only, no execution
build/pepper                          # interactive REPL
build/pepper --version
build/pepper --help
```

---

## Documentation

| Document | Description |
|---|---|
| [**Documentation website**](https://voonfoo.github.io/pepper-lang/) | Docusaurus docs site — tutorials, references, and examples with syntax highlighting ([source](website/)) |
| [docs/TUTORIAL.md](docs/TUTORIAL.md) | Hands-on getting-started walkthrough |
| [docs/LANGUAGE_REFERENCE.md](docs/LANGUAGE_REFERENCE.md) | Full language specification |
| [docs/STDLIB.md](docs/STDLIB.md) | Standard library reference |
| [docs/REPL.md](docs/REPL.md) | Interactive REPL guide |
| [docs/KEYWORDS.md](docs/KEYWORDS.md) | Keyword cheat sheet |
| [CONTRIBUTING.md](CONTRIBUTING.md) | Build guide and contributor workflow |
| [CHANGELOG.md](CHANGELOG.md) | Version history |

---

## Examples

The [`examples/`](examples/) directory contains runnable programs:

| File | Demonstrates |
|---|---|
| `hello.poodle` | Hello world |
| `fizzbuzz.poodle` | Loops, conditionals, functions |
| `fibonacci.poodle` | Recursion and iteration |
| `breeds.poodle` | `breed`, `trick`, `paw`, method chaining |
| `closures.poodle` | Nested functions, variable capture |
| `sorting.poodle` | Arrays, while loops |
| `astar.poodle` | Dicts, arrays, algorithms |
| `primes.poodle` | Sieve of Eratosthenes |
| `error_handling.poodle` | `result[T]`, `maybe[T]`, `snag`, `or else`, `dig` |
| `pipeline.poodle` | `\|>` pipe operator, left-to-right call threading |
| `lambdas.poodle` | arrow lambdas `fn(x): T => expr`, closures, higher-order fns |

---

## Build status

Pepper is v1.2 (REPL completeness). v1.0 shipped the full compilation pipeline, core language, stdlib, and REPL. v1.1 added dicts, sets, tuples, matrices, breed single inheritance, and pattern matching. v1.2 adds persistent REPL state, compile-time type checking in the REPL, and per-statement error recovery.
