---
id: stdlib
title: Standard Library
description: Every built-in function and collection method in Pepper.
sidebar_position: 6
---

# Standard Library Reference

Every built-in function and collection method in Pepper, in three flavors:

1. **Global built-ins** — available everywhere without an import (`bark`, `input`).
2. **Modules** — imported with `retrieve <name> from "<module>"`.
3. **Collection methods** — called with dot notation directly on a value.

## Global built-ins

Always in scope, no `retrieve` needed.

### bark(value)

Prints `value` to standard output followed by a newline. Accepts any type.

```poodle
bark("Hello, world!")
bark(42)
bark(true)
let nums: [int] = [1, 2, 3]
bark(nums)
```

`bark` is a language keyword compiled to a dedicated VM opcode — it cannot be stored in a variable or passed as a value.

### input(prompt: str) -> str

Prints `prompt` (no trailing newline) and reads one line from stdin, newline stripped; empty string on EOF.

```poodle
let name: str = input("What is your name? ")
bark(f"Hello, {name}!")
```

## Math module

```poodle
retrieve abs, sqrt, PI from "math"
```

| Name | Signature | Returns / notes |
|---|---|---|
| `PI` | constant | 3.14159265358979323846 |
| `E` | constant | 2.71828182845904523536 |
| `abs` | `abs(x)` | int for int input, else float |
| `min` / `max` | `min(a, b)` | int if both int, else float |
| `clamp` | `clamp(val, lo, hi)` | Clamp val to [lo, hi] |
| `pow` | `pow(base, exp)` | float |
| `sqrt` | `sqrt(x)` | float; runtime error if x < 0 |
| `floor` / `ceil` | `floor(x)` | int |
| `round` | `round(x)` | int, ties away from zero |
| `sign` | `sign(x)` | -1, 0, or 1 |
| `sin cos tan` | `sin(x)` … | radians → float |
| `asin acos atan atan2` | `atan2(y, x)` … | radians → float |
| `exp log log2 log10` | `log(x)` … | float, requires x > 0 |
| `random` | `random()` | float in [0, 1), seeded from clock |
| `gcd` / `lcm` | `gcd(a, b)` | int-only args (compile error on float) |
| `factorial` | `factorial(n)` | n! for n ≥ 0; overflow-guarded |
| `hypot` | `hypot(x, y)` | √(x²+y²), overflow-safe |

```poodle
retrieve sqrt, pow, floor, clamp, gcd, hypot from "math"

bark(sqrt(25))          # 5.0
bark(pow(2, 10))        # 1024.0
bark(floor(3.9))        # 3
bark(clamp(15, 0, 10))  # 10
bark(gcd(48, 36))       # 12
bark(hypot(3.0, 4.0))   # 5.0
```

## Str module

All functions take a `str` first argument and return new strings (strings are immutable).

```poodle
retrieve upper, trim from "str"
```

| Function | Example | Result |
|---|---|---|
| `trim(s)` | `trim("  hi  ")` | `"hi"` |
| `upper(s)` / `lower(s)` | `upper("hello")` | `"HELLO"` |
| `contains(s, sub)` | `contains("hi world", "world")` | `true` |
| `starts_with(s, p)` / `ends_with(s, x)` | `starts_with("pepper", "pep")` | `true` |
| `replace(s, old, new)` | `replace("aaa", "a", "b")` | `"bbb"` |
| `repeat(s, n)` | `repeat("go", 3)` | `"gogogo"` |
| `to_int(s)` / `to_float(s)` | `to_int("42")` | parses; runtime error on failure |
| `try_int(s)` / `try_float(s)` | `try_int("42")` | `result[T]` — ok/err, never raises |
| `is_numeric(s)` | `is_numeric("3.14")` | `true` |
| `pad_left(s, w, c)` / `pad_right` | `pad_left("42", 6, "0")` | `"000042"` |

```poodle
retrieve try_int, pad_left from "str"

# try_int returns result[int] -- pair with dig or snag
dig try_int("42"):
    bone ok(n):
        bark(n + 1)            # 43
    bone err(message):
        bark(message)
    else:
        bark("unreachable")

bark(pad_left("42", 6, "0"))   # 000042
bark(pad_right("hi", 5, "."))  # hi...
```

## IO module

Two styles of file access: convenience one-shot functions, and handle-based access.

| Function | Description |
|---|---|
| `read_file(path) -> str` | Read entire file; runtime error if it can't open |
| `write_file(path, content) -> bool` | Create/overwrite file; true on success |
| `read_file_result(path) -> result[str]` | Safe variant of read_file |
| `write_file_result(path, s) -> result[bool]` | Safe variant of write_file |
| `open(path, mode) -> int` | C fopen-style modes ("r", "w", "a"…); handle or −1 |
| `read(handle) -> str` | Read all remaining content from handle |
| `read_line(handle) -> str` | Read one line, newline stripped; "" at EOF |
| `write(handle, content) -> bool` | Write to handle |
| `close(handle) -> bool` | Release the handle |

:::warning Handle table
The IO module keeps a process-global table of up to **64 handles**, shared across imports. Always call `close()` — handles are not reclaimed automatically.
:::

```poodle
# convenience style
retrieve read_file, write_file from "io"
let written: bool = write_file("output.txt", "Hello from Pepper!\n")
bark(read_file("output.txt"))

# safe variant + dig
retrieve read_file_result from "io"
dig read_file_result("config.txt"):
    bone ok(text):
        bark(text)
    bone err(message):
        bark(f"could not read: {message}")
    else:
        bark("unreachable")

# handle style
retrieve open, read_line, close from "io"
let fh: int = open("lines.txt", "r")
mut line: str = read_line(fh)
loop while line != "":
    bark(line)
    line = read_line(fh)
close(fh)
```

## OS module

```bash
pepper run script.poodle alpha beta   # os.args() == ["alpha", "beta"]
```

| Function | Description |
|---|---|
| `args() -> [str]` | Command-line arguments after the script path (Pepper's own flags excluded) |
| `getenv(name) -> str` | Environment variable value, or "" if unset |
| `exit(code)` | Terminate immediately with status code |
| `clock() -> float` | Wall-clock seconds; diff two readings for elapsed time |

```poodle
retrieve args, getenv, clock from "os"

let argv: [str] = args()
bark(f"got {argv.length()} argument(s)")
bark(getenv("HOME"))

let t0: float = clock()
# ... work ...
bark(f"elapsed: {clock() - t0} s")
```

## String methods

Dot notation on any `str`, no import. Unicode-aware — lengths and slices count code points.

```poodle
let word: str = "pepper"
bark(word.length())            # 6
bark(word.contains("pep"))     # true
bark(word.slice(0, 3))         # pep

let csv: str = "one,two,three"
let parts: [str] = csv.split(",")
bark(parts[2])                 # three

bark("hello world".count("o")) # 2  (non-overlapping)
bark("café".reverse())         # éfac
bark("café".char_at(3))        # é
bark("hello world".find("world"))  # index, or -1 when absent
bark("hé".chars())             # ["h", "é"]
```

Pepper has no separate `char` type. `char_at()` returns a one-code-point `str`, and `chars()` returns `[str]`.

## Array methods

```poodle
mut nums: [int] = [3, 1, 2]
nums.push(4)                   # append in place
bark(nums.pop())               # 4, removed from the end
nums.sort()                    # ascending, in place
nums.reverse()
nums.sort_desc()               # descending, in place
nums.insert(1, 9)              # insert at index; index may equal length
bark(nums.remove_at(2))        # remove and return the indexed element
nums.extend([7, 8])            # append another [int]
nums.clear()                   # remove every element

let xs: [int] = [1, 2, 3]
bark(xs.sum())                 # 6
bark(xs.min())                 # 1   (max() too)
bark(xs.index_of(2))           # 1   (-1 when absent)
bark(xs.count(3))              # occurrences of a value
bark([1, 2, 1, 3].unique())    # [1, 2, 3], first-seen order

loop p in xs.enumerate():      # [(index, element)]
    bark(f"{p[0]}: {p[1]}")

bark(xs.join("-"))             # 1-2-3
```

`sort()` and `sort_desc()` accept arrays of `int`, `float`, `str`, or `bool`. `insert()` accepts indices from `0` through `length()`; `remove_at()` requires an existing index. Invalid indices are runtime errors, and `extend()` requires the same array element type (extending an array with itself is supported).

## Dict methods

```poodle
mut scores: dict[str, int] = {"alice": 95, "bob": 87}

bark(scores.has("alice"))          # true
bark(scores.get("zoe", 0))         # 0  (default when absent)

# find() returns maybe[V] -- safe lookup, pair with `or else`
bark(scores.find("alice") or else -1)   # 95
bark(scores.find("zoe") or else -1)     # -1

scores.remove("bob")
bark(scores.length())              # 1

let ks: [str] = scores.keys()
let vs: [int] = scores.values()
loop pair in scores.items():       # key/value pairs together
    bark(f"{pair[0]}={pair[1]}")

let merged: dict[str, int] = scores.merge({"carol": 99})  # other wins ties
```

## Set methods

```poodle
mut visited: set[int] = set[int]()   # empty set needs set[T]()
visited.add(1)
visited.add(2)
visited.add(1)
bark(visited.length())               # 2  (duplicates are no-ops)

let evens: set[int] = {2, 4, 6, 8}
bark(evens.has(4))                   # true
evens.remove(4)

let a: set[int] = {1, 2, 3}
bark(a.union({3, 4}).length())       # 4
bark(a.intersect({2, 3}).length())   # 2
bark(a.diff({3, 4, 5}).length())     # 2  (elements only in a)
let arr: [int] = a.elements()
```

## Tuple methods

```poodle
let t = (42, "hello", true)
bark(t.length())     # 3
bark(t[1])           # hello

let nums = (1, 2, 3)
let arr: [int] = nums.elements()   # tuple -> array
```

## Matrix methods

All values stored as floats internally.

```poodle
let m: matrix = [[1, 2, 3], [4, 5, 6]]
bark(m.rows())              # 2
bark(m.cols())              # 3
bark(m.get(0, 1))           # 2.0

mut m2: matrix = [[1, 2], [3, 4]]
m2.set(0, 0, 99)
bark(m2.trace())            # diagonal sum
bark(m2.determinant())      # square matrices up to 10x10

let t: matrix = m.transpose()
bark(t.rows())              # 3

let prod: matrix = m2.dot([[1, 0], [0, 1]])
bark(prod.get(0, 0))        # matrix product
```

## Quick-reference cheatsheets

### Math summary

| Returns | Functions |
|---|---|
| int if all-int inputs, else float | abs min max clamp |
| float | pow sqrt sin cos tan exp log log2 log10 asin acos atan atan2 random hypot |
| int | floor ceil round sign |
| int (int-typed args only) | gcd lcm factorial |
| float constants | PI E |

### Str summary

| Returns | Functions |
|---|---|
| str | trim upper lower replace repeat pad_left pad_right |
| bool | contains starts_with ends_with is_numeric |
| raises | to_int to_float |
| result[T] | try_int try_float |

### IO summary

| Function | Returns |
|---|---|
| `read_file(path)` | str |
| `write_file(path, content)` | bool |
| `read_file_result(path)` | result[str] |
| `write_file_result(path, s)` | result[bool] |
| `open(path, mode)` | int handle, or −1 |
| `read` / `read_line(handle)` | str |
| `write(handle, s)` / `close(handle)` | bool |

### Collections summary

| Type | Methods |
|---|---|
| `str` | length contains find slice split chars count reverse char_at |
| `[T]` | length push pop sort sort_desc reverse insert remove_at extend clear sum min max index_of count unique enumerate join elements |
| `dict[K,V]` | has get find remove length keys values items merge elements |
| `set[T]` | add remove has length union intersect diff elements |
| tuple | length elements |
| matrix | get set rows cols transpose dot trace determinant |
