# Pepper Standard Library Reference

This document covers every built-in function and every built-in collection method available in Pepper. There are three categories:

1. **Global built-ins** — available everywhere without an import (`bark`, `input`).
2. **Standard library modules** — imported with `retrieve <name> from "<module>"`.
3. **Built-in collection methods** — called with dot notation directly on a value.

---

## Table of Contents

- [Global Built-ins](#global-built-ins)
- [Math Module](#math-module)
- [Str Module](#str-module)
- [IO Module](#io-module)
- [String Methods](#string-methods)
- [Array Methods](#array-methods)
- [Dict Methods](#dict-methods)
- [Set Methods](#set-methods)
- [Tuple Methods](#tuple-methods)
- [Matrix Methods](#matrix-methods)

---

## Global Built-ins

These two functions are always in scope. You do not need a `retrieve` statement to use them.

### `bark(value)`

Prints `value` to standard output followed by a newline. Accepts any type.

```poodle
bark("Hello, world!")
bark(42)
bark(true)
let nums: [int] = [1, 2, 3]
bark(nums)
```

`bark` is a language keyword compiled to a dedicated VM opcode, not an ordinary function. It cannot be stored in a variable or passed as a value.

---

### `input(prompt: str) -> str`

Prints `prompt` (with no trailing newline) and reads one line from standard input. Returns the line as a `str`, with the trailing newline stripped. Returns an empty string on EOF.

```poodle
let name: str = input("What is your name? ")
bark(f"Hello, {name}!")
```

---

### `assert(cond: bool)`

Aborts execution with a runtime error (including source location) when `cond` is `false` or not a `bool`. Does nothing when `cond` is `true`. Returns no value.

```poodle
assert(total >= 0)
assert(found != -1)
```

`assert` is compiled to a dedicated VM opcode like `bark`; it cannot be stored in a variable or passed as a value.

---

## Math Module

Import individual names from the `"math"` module:

```poodle
retrieve abs, sqrt, PI from "math"
```

You can retrieve as many names as you need in one statement, separated by commas. After importing, use the names directly — there is no module prefix.

### Constants

| Name | Type | Value |
|------|------|-------|
| `PI` | `float` | 3.14159265358979323846 |
| `E`  | `float` | 2.71828182845904523536 |

```poodle
retrieve PI, E from "math"
bark(f"pi = {PI}")
bark(f"e  = {E}")
```

---

### `abs(x: int | float) -> int | float`

Returns the absolute value of `x`. When `x` is an `int`, returns an `int`; when `x` is a `float`, returns a `float`.

```poodle
retrieve abs from "math"
bark(abs(-7))     # 7
bark(abs(-3.14))  # 3.14
```

---

### `min(a: int | float, b: int | float) -> int | float`

Returns the smaller of `a` and `b`. When both arguments are `int`, returns an `int`; otherwise returns a `float`.

```poodle
retrieve min from "math"
bark(min(3, 8))      # 3
bark(min(1.5, 2.5))  # 1.5
```

---

### `max(a: int | float, b: int | float) -> int | float`

Returns the larger of `a` and `b`. When both arguments are `int`, returns an `int`; otherwise returns a `float`.

```poodle
retrieve max from "math"
bark(max(3, 8))      # 8
bark(max(1.5, 2.5))  # 2.5
```

---

### `pow(base: int | float, exp: int | float) -> float`

Returns `base` raised to the power `exp`. Always returns a `float`.

```poodle
retrieve pow from "math"
bark(pow(2, 10))   # 1024.0
bark(pow(9, 0.5))  # 3.0
```

---

### `sqrt(x: int | float) -> float`

Returns the square root of `x`. Always returns a `float`. Raises a runtime error if `x` is negative.

```poodle
retrieve sqrt from "math"
bark(sqrt(25))   # 5.0
bark(sqrt(2.0))  # 1.4142135623730951
```

---

### `floor(x: int | float) -> int`

Returns the largest integer not greater than `x`. Always returns an `int`.

```poodle
retrieve floor from "math"
bark(floor(3.9))   # 3
bark(floor(-1.1))  # -2
```

---

### `ceil(x: int | float) -> int`

Returns the smallest integer not less than `x`. Always returns an `int`.

```poodle
retrieve ceil from "math"
bark(ceil(3.1))   # 4
bark(ceil(-1.9))  # -1
```

---

### `sin(x: int | float) -> float`

Returns the sine of `x` (angle in radians). Always returns a `float`.

```poodle
retrieve sin, PI from "math"
bark(sin(PI / 2))  # 1.0
```

---

### `cos(x: int | float) -> float`

Returns the cosine of `x` (angle in radians). Always returns a `float`.

```poodle
retrieve cos, PI from "math"
bark(cos(0))    # 1.0
bark(cos(PI))   # -1.0
```

---

### `tan(x: int | float) -> float`

Returns the tangent of `x` (angle in radians). Always returns a `float`.

```poodle
retrieve tan, PI from "math"
bark(tan(PI / 4))  # 1.0
```

---

### `clamp(value: int | float, lo: int | float, hi: int | float) -> int | float`

Returns `value` clamped to the range `[lo, hi]`. When all three arguments are `int`, returns an `int`; otherwise returns a `float`.

```poodle
retrieve clamp from "math"
bark(clamp(15, 0, 10))    # 10
bark(clamp(-5, 0, 10))    # 0
bark(clamp(7, 0, 10))     # 7
bark(clamp(1.5, 0.0, 1.0)) # 1.0
```

---

### `random() -> float`

Returns a pseudo-random `float` in the range `[0.0, 1.0)`. The random seed is set from the system clock on the first call. Takes no arguments.

```poodle
retrieve random from "math"
let r: float = random()
bark(f"random: {r}")
```

---

### `round(x: int | float) -> int`

Returns `x` rounded to the nearest integer (ties round away from zero).

```poodle
retrieve round from "math"
bark(round(3.7))   # 4
bark(round(2.4))   # 2
```

---

### `sign(x: int | float) -> int`

Returns `-1`, `0`, or `1` according to the sign of `x`.

```poodle
retrieve sign from "math"
bark(sign(-8.0))   # -1
bark(sign(0))      # 0
```

---

### `exp(x: int | float) -> float`

Returns `e` raised to the power `x`.

### `log(x: int | float) -> float`

Natural logarithm (base `e`). Requires `x > 0`.

### `log2(x: int | float) -> float`

Base-2 logarithm. Requires `x > 0`.

### `log10(x: int | float) -> float`

Base-10 logarithm. Requires `x > 0`.

```poodle
retrieve exp, log, log2 from "math"
bark(log2(8.0))    # 3.0
bark(exp(0.0))     # 1.0
```

---

### `asin(x: int | float) -> float`

Arc sine, in radians. Requires `-1 <= x <= 1`.

### `acos(x: int | float) -> float`

Arc cosine, in radians. Requires `-1 <= x <= 1`.

### `atan(x: int | float) -> float`

Arc tangent, in radians.

### `atan2(y: int | float, x: int | float) -> float`

Arc tangent of `y / x`, in radians, using the signs of both arguments to choose the correct quadrant.

```poodle
retrieve atan2, PI from "math"
bark(atan2(1.0, 1.0))   # ~0.785 (PI / 4)
```

---

### `gcd(a: int, b: int) -> int`

Greatest common divisor of two integers (sign-independent). `gcd(0, n)` is `n`.

```poodle
retrieve gcd from "math"
bark(gcd(48, 36))   # 12
```

---

### `lcm(a: int, b: int) -> int`

Least common multiple of two integers. Returns `0` if either argument is `0`;
raises a native error if the result overflows.

```poodle
retrieve lcm from "math"
bark(lcm(4, 6))   # 12
```

---

### `factorial(n: int) -> int`

`n!` for `n >= 0`. Raises a native error for negative `n` or on overflow.

```poodle
retrieve factorial from "math"
bark(factorial(6))   # 720
```

---

### `hypot(x: int | float, y: int | float) -> float`

Euclidean distance `sqrt(x*x + y*y)`, computed without intermediate overflow.

```poodle
retrieve hypot from "math"
bark(hypot(3.0, 4.0))   # 5.0
```

> `gcd`, `lcm`, and `factorial` require `int` arguments (a `float` is a
> compile-time error); `hypot` accepts `int` or `float` like the other numeric
> math functions.

---

## Str Module

Import individual functions from the `"str"` module:

```poodle
retrieve upper, lower, trim from "str"
```

All functions in this module take a `str` as their first argument and return a new string (strings are immutable).

---

### `trim(s: str) -> str`

Returns a copy of `s` with all leading and trailing whitespace removed.

```poodle
retrieve trim from "str"
bark(trim("  hello  "))  # "hello"
```

---

### `upper(s: str) -> str`

Returns a copy of `s` with every ASCII letter converted to uppercase.

```poodle
retrieve upper from "str"
bark(upper("hello"))  # "HELLO"
```

---

### `lower(s: str) -> str`

Returns a copy of `s` with every ASCII letter converted to lowercase.

```poodle
retrieve lower from "str"
bark(lower("WORLD"))  # "world"
```

---

### `contains(s: str, substr: str) -> bool`

Returns `true` if `substr` appears anywhere inside `s`, `false` otherwise.

```poodle
retrieve contains from "str"
bark(contains("hello world", "world"))  # true
bark(contains("hello world", "xyz"))    # false
```

---

### `starts_with(s: str, prefix: str) -> bool`

Returns `true` if `s` begins with `prefix`.

```poodle
retrieve starts_with from "str"
bark(starts_with("pepper", "pep"))  # true
bark(starts_with("pepper", "per"))  # false
```

---

### `ends_with(s: str, suffix: str) -> bool`

Returns `true` if `s` ends with `suffix`.

```poodle
retrieve ends_with from "str"
bark(ends_with("pepper", "per"))  # true
bark(ends_with("pepper", "pep"))  # false
```

---

### `replace(s: str, needle: str, replacement: str) -> str`

Returns a copy of `s` with every occurrence of `needle` replaced by `replacement`. If `needle` is an empty string, `s` is returned unchanged.

```poodle
retrieve replace from "str"
bark(replace("hello world", "world", "Pepper"))  # "hello Pepper"
bark(replace("aaa", "a", "b"))                   # "bbb"
```

---

### `repeat(s: str, count: int) -> str`

Returns a new string consisting of `s` repeated `count` times. If `count` is zero or negative, returns an empty string.

```poodle
retrieve repeat from "str"
bark(repeat("go", 3))  # "gogogo"
bark(repeat("-", 10))    # "----------"
```

---

### `to_int(s: str) -> int`

Parses `s` as a base-10 integer and returns the result. Raises a runtime error if `s` is not a valid integer string.

```poodle
retrieve to_int from "str"
let n: int = to_int("42")
bark(n + 1)  # 43
```

---

### `to_float(s: str) -> float`

Parses `s` as a floating-point number and returns the result. Raises a runtime error if `s` is not a valid float string.

```poodle
retrieve to_float from "str"
let x: float = to_float("3.14")
bark(x)  # 3.14
```

---

### `try_int(s: str) -> result[int]`

Like `to_int`, but returns a `result[int]` instead of raising on failure:
`ok(n)` when `s` parses as an integer, `err(message)` otherwise. Compose with
`snag` or `dig`.

```poodle
retrieve try_int from "str"
dig try_int("42"):
    bone ok(n):
        bark(n + 1)            # 43
    bone err(message):
        bark(message)
    else:
        bark("unreachable")
```

---

### `try_float(s: str) -> result[float]`

Like `to_float`, but returns `ok(x)` on success and `err(message)` on failure
instead of raising a runtime error.

```poodle
retrieve try_float from "str"
let r: result[float] = try_float("3.14")
```

---

### `is_numeric(s: str) -> bool`

Returns `true` if `s` can be parsed as a number (integer or float), `false` otherwise. Empty strings return `false`.

```poodle
retrieve is_numeric from "str"
bark(is_numeric("42"))    # true
bark(is_numeric("3.14"))  # true
bark(is_numeric("abc"))   # false
bark(is_numeric(""))      # false
```

---

### `pad_left(s: str, width: int, pad_char: str) -> str`

Returns `s` padded on the left with the first character of `pad_char` until the total length reaches `width`. If `s` is already at least `width` characters long, or `pad_char` is empty, returns `s` unchanged.

```poodle
retrieve pad_left from "str"
bark(pad_left("42", 6, "0"))     # "000042"
bark(pad_left("hello", 3, " "))  # "hello"  (already wider)
```

---

### `pad_right(s: str, width: int, pad_char: str) -> str`

Returns `s` padded on the right with the first character of `pad_char` until the total length reaches `width`. If `s` is already at least `width` characters long, or `pad_char` is empty, returns `s` unchanged.

```poodle
retrieve pad_right from "str"
bark(pad_right("hi", 5, "."))  # "hi..."
```

---

## Bytes Type

`bytes` is a fixed-length mutable buffer of raw bytes, designed for binary
serialization (bytecode emission, file formats). Construct it with `bytes(n)`
(zero-filled) or `bytes.from_array(values)`:

```poodle
let buf: bytes = bytes(4)
let buf2: bytes = bytes.from_array([72, 105, 33])
```

All multi-byte accessors are **little-endian**. Indices are byte offsets;
`get_u32(i)` requires `i + 4 <= length`, otherwise a runtime error occurs.

| Method | Description |
|---|---|
| `b.length(): int` | Number of bytes |
| `b.get(i): int` | Byte at index `i` (0..255); runtime error out of bounds |
| `b.set(i, v)` | Write byte `v` (must be 0..255); runtime error out of bounds |
| `b.slice(start, end): bytes` | New buffer with bytes `[start, end)`; bounds clamped |
| `b.concat(other): bytes` | New buffer with `b` followed by `other` |
| `b.to_array(): [int]` | New `[int]` array copy of the buffer |
| `b.get_u16(i) / get_u32(i) / get_u64(i) / get_i64(i): int` | LE integer read |
| `b.set_u16(i, v) / set_u32(i, v) / set_u64(i, v) / set_i64(i, v)` | LE integer write |
| `b.get_f64(i): float` | IEEE-754 double read (bit pattern) |
| `b.set_f64(i, v)` | IEEE-754 double write (bit pattern) |

`bytes` values compare by content with `==`/`!=` and are hashable, so they may
be used as dict keys or set members. `bark(b)` prints `<bytes N>` where `N` is
the length.

---

## IO Module

Import individual functions from the `"io"` module:

```poodle
retrieve read_file, write_file from "io"
retrieve open, read, write, close, read_line from "io"
```

> **Important:** The IO module maintains a process-global table of up to 64 open file handles. Always call `close()` when you are done with a handle. Handles are not reclaimed automatically and are shared across all imports within a session. A failure to close handles can exhaust the table.

The IO module provides two styles of file access:

- **Convenience functions** — `read_file` and `write_file` open, operate, and close the file in a single call.
- **Handle-based access** — `open` returns an `int` handle; use `read`, `write`, `read_line`, and `close` with that handle for finer control.

---

### `read_file(path: str) -> str`

Opens `path` for reading, reads the entire contents into a `str`, closes the file, and returns the string. Returns an empty string and raises a runtime error if the file cannot be opened.

```poodle
retrieve read_file from "io"
let contents: str = read_file("data.txt")
bark(contents)
```

---

### `write_file(path: str, content: str) -> bool`

Creates or overwrites the file at `path` with `content`. Returns `true` on success, `false` on failure.

```poodle
retrieve write_file from "io"
let wrote: bool = write_file("output.txt", "Hello from Pepper!\n")
bark(wrote)  # true
```

---

### `read_file_result(path: str) -> result[str]`

Like `read_file`, but returns `ok(contents)` on success and `err(message)` on
failure instead of raising a runtime error.

```poodle
retrieve read_file_result from "io"
dig read_file_result("config.txt"):
    bone ok(text):
        bark(text)
    bone err(message):
        bark(f"could not read: {message}")
    else:
        bark("unreachable")
```

---

### `write_file_result(path: str, content: str) -> result[bool]`

Like `write_file`, but returns `ok(true)` on success and `err(message)` on
failure instead of raising a runtime error.

```poodle
retrieve write_file_result from "io"
let r: result[bool] = write_file_result("out.txt", "data\n")
```

---

### `open(path: str, mode: str) -> int`

Opens the file at `path` using the C `fopen` mode string (`"r"`, `"w"`, `"a"`, `"rb"`, `"wb"`, etc.). Returns an `int` file handle on success, or `-1` on failure. The handle is used with `read`, `write`, `read_line`, and `close`.

```poodle
retrieve open, write, close from "io"
let fh: int = open("log.txt", "w")
write(fh, "first line\n")
close(fh)
```

---

### `read(handle: int) -> str`

Reads from the current file position to the end of the file and returns the content as a `str`. Raises a runtime error for an invalid handle.

```poodle
retrieve open, read, close from "io"
let fh: int = open("data.txt", "r")
let body: str = read(fh)
close(fh)
bark(body)
```

---

### `write(handle: int, content: str) -> bool`

Writes `content` to the file associated with `handle`. Returns `true` on success, `false` on failure.

```poodle
retrieve open, write, close from "io"
let fh: int = open("out.txt", "w")
write(fh, "line one\n")
write(fh, "line two\n")
close(fh)
```

---

### `close(handle: int) -> bool`

Closes the file associated with `handle` and releases the handle back to the table. Returns `true` on success, `false` if the handle is invalid. Always call `close` when you are finished with a file.

```poodle
retrieve open, close from "io"
let fh: int = open("file.txt", "r")
# ... read or write ...
close(fh)
```

---

### `read_line(handle: int) -> str`

Reads the next line from the file associated with `handle`. The trailing newline is stripped. Returns an empty string at end-of-file or on error.

```poodle
retrieve open, read_line, close from "io"
let fh: int = open("lines.txt", "r")
mut line: str = read_line(fh)
loop while line != "":
    bark(line)
    line = read_line(fh)
close(fh)
```

---

## OS Module

Import from the `"os"` module to access the environment and the command line:

```poodle
retrieve args, getenv, exit, clock from "os"
```

### `args() -> [str]`

Returns the program's command-line arguments (those after the script path; Pepper's own flags are excluded).

```poodle
retrieve args from "os"
let argv: [str] = args()
bark(f"got {argv.length()} argument(s)")
```

Run with `pepper run script.poodle alpha beta` to pass `["alpha", "beta"]`.

### `getenv(name: str) -> str`

Returns the value of the environment variable `name`, or `""` if it is not set.

```poodle
retrieve getenv from "os"
bark(getenv("HOME"))
```

### `exit(code: int)`

Terminates the process immediately with the given status code.

### `clock() -> float`

Returns the wall-clock time in seconds (with a sub-second fraction). Difference two readings to measure elapsed time.

```poodle
retrieve clock from "os"
let t0: float = clock()
# ... work ...
bark(f"elapsed: {clock() - t0} s")
```

---

## String Methods

These methods are called with dot notation on any `str` value. No import is required.

> **Note:** String indexing and these methods are Unicode-aware — `length()` and `slice()` operate on Unicode code points, not raw bytes.

---

### `s.length() -> int`

Returns the number of Unicode code points in `s`.

```poodle
let greeting: str = "hello"
bark(greeting.length())  # 5
```

---

### `s.contains(substr: str) -> bool`

Returns `true` if `substr` appears anywhere in `s`.

```poodle
let msg: str = "hello world"
bark(msg.contains("world"))  # true
bark(msg.contains("xyz"))    # false
```

---

### `s.slice(start: int, end: int) -> str`

Returns the substring from code-point index `start` (inclusive) to `end` (exclusive). Indices are clamped to the valid range.

```poodle
let word: str = "pepper"
bark(word.slice(0, 3))  # "pep"
bark(word.slice(3, 6))  # "per"
```

---

### `s.split(delim: str) -> [str]`

Splits `s` on every occurrence of `delim` and returns a `[str]` array of the parts. If `delim` is an empty string, splits into individual Unicode code points.

```poodle
let csv: str = "one,two,three"
let parts: [str] = csv.split(",")
bark(parts.length())  # 3
bark(parts[0])        # "one"
```

---

### `s.chars() -> [str]`

Returns one string per Unicode code point in `s`.

```poodle
bark("hé".chars())  # ["h", "é"]
```

---

### `s.count(sub: str) -> int`

Returns the number of non-overlapping occurrences of `sub` in `s`.

```poodle
bark("hello world".count("o"))  # 2
bark("aaa".count("aa"))         # 1 (non-overlapping)
```

---

### `s.reverse() -> str`

Returns `s` reversed by Unicode code point (multi-byte characters stay intact).

```poodle
bark("hello".reverse())   # "olleh"
bark("café".reverse())    # "éfac"
```

---

### `s.char_at(i: int) -> str`

Returns the `i`-th Unicode code point of `s` as a one-character string. Raises a
runtime error if `i` is out of range.

```poodle
bark("hello".char_at(1))  # "e"
bark("café".char_at(3))   # "é"
```

---

## Array Methods

These methods are called with dot notation on any `[T]` array value. No import is required.

---

### `arr.length() -> int`

Returns the number of elements in `arr`.

```poodle
let nums: [int] = [10, 20, 30]
bark(nums.length())  # 3
```

---

### `arr.push(val: T) -> [T]`

Appends `val` to the end of `arr`, mutates it in place, and returns the same
array for chaining.

```poodle
mut words: [str] = []
words.push("alpha")
words.push("bark")
bark(words.length())  # 2
```

---

### Additional mutating array methods

| Method | Behavior |
|---|---|
| `arr.sort_desc() -> [T]` | Sort `int`, `float`, `str`, or `bool` elements in place, descending; return `arr` |
| `arr.clear() -> [T]` | Remove every element; return `arr` |
| `arr.insert(index: int, val: T) -> [T]` | Insert before `index` (`0..length`); return `arr` |
| `arr.remove_at(index: int) -> T` | Remove and return the element at `index` |
| `arr.extend(other: [T]) -> [T]` | Append every element of `other`; return `arr` |

Invalid `insert` or `remove_at` indices raise a runtime error. Extending an
array with itself appends one copy of its original elements.

---

### `arr.pop() -> T`

Removes and returns the last element of `arr`. Raises a runtime error on an empty array.

```poodle
mut stack: [int] = [1, 2, 3]
let top: int = stack.pop()
bark(top)            # 3
bark(stack.length()) # 2
```

---

### `arr.join(delim: str) -> str`

Converts every element of `arr` to a string and concatenates them with `delim` between each pair.

```poodle
let parts: [str] = ["one", "two", "three"]
bark(parts.join(", "))  # "one, two, three"

let nums: [int] = [1, 2, 3]
bark(nums.join("-"))    # "1-2-3"
```

---

### `arr.elements() -> [T]`

Returns the array itself. This method exists for uniformity with other collection types (sets, tuples) that use `elements()` to produce an iterable array.

```poodle
let xs: [int] = [1, 2, 3]
let ys: [int] = xs.elements()
bark(ys[0])  # 1
```

---

## Dict Methods

These methods are called with dot notation on any `dict[K, V]` value. No import is required.

Dict literals use `{}` with `key: value` pairs. An empty dict is written as `{}` (the type must be declared explicitly when empty).

```poodle
mut scores: dict[str, int] = {"alice": 95, "bob": 87}
```

---

### `d.has(key: K) -> bool`

Returns `true` if `key` is present in `d`.

```poodle
mut d: dict[str, int] = {"x": 1}
bark(d.has("x"))  # true
bark(d.has("y"))  # false
```

---

### `d.get(key: K, default: V) -> V`

Returns the value associated with `key`, or `default` if the key is absent.

```poodle
mut d: dict[str, int] = {"a": 10}
bark(d.get("a", 0))  # 10
bark(d.get("z", 0))  # 0
```

---

### `d.find(key: K) -> maybe[V]`

Safe lookup with no default: returns `something(value)` when `key` is present
and `nothing` when absent. Pair with `or else` or `dig`.

```poodle
mut d: dict[str, int] = {"a": 10}
bark(d.find("a") or else -1)  # 10
bark(d.find("z") or else -1)  # -1
```

---

### `d.remove(key: K)`

Removes `key` (and its associated value) from `d`. If `key` is not present, the call is a silent no-op.

```poodle
mut d: dict[str, int] = {"a": 1, "b": 2}
d.remove("a")
bark(d.has("a"))  # false
```

---

### `d.length() -> int`

Returns the number of key-value pairs in `d`.

```poodle
mut d: dict[str, int] = {"a": 1, "b": 2, "c": 3}
bark(d.length())  # 3
```

---

### `d.keys() -> [K]`

Returns a new array containing all keys in `d`. The order of keys is not guaranteed.

```poodle
mut d: dict[str, int] = {"a": 1, "b": 2}
let ks: [str] = d.keys()
bark(ks.length())  # 2
```

---

### `d.values() -> [V]`

Returns a new array containing all values in `d`. The order corresponds to the internal hash-table order (not insertion order).

```poodle
mut d: dict[str, int] = {"a": 1, "b": 2}
let vs: [int] = d.values()
bark(vs.length())  # 2
```

---

### `d.merge(other: dict[K, V]) -> dict[K, V]`

Returns a new dict that combines `d` and `other`. Keys present in both dicts take the value from `other`.

```poodle
mut a: dict[str, int] = {"x": 1, "y": 2}
mut b: dict[str, int] = {"y": 99, "z": 3}
let c: dict[str, int] = a.merge(b)
bark(c.get("x", 0))  # 1
bark(c.get("y", 0))  # 99  (overwritten by b)
bark(c.get("z", 0))  # 3
```

---

## Set Methods

These methods are called with dot notation on any `set[T]` value. No import is required.

Set literals use `{value, value, ...}`. An empty set requires explicit construction: `set[T]()`.

```poodle
mut visited: set[int] = set[int]()
let primes: set[int] = {2, 3, 5, 7}
```

---

### `s.add(value: T)`

Adds `value` to `s`. If `value` is already present, the call is a no-op.

```poodle
mut s: set[int] = set[int]()
s.add(1)
s.add(2)
s.add(1)
bark(s.length())  # 2
```

---

### `s.remove(value: T)`

Removes `value` from `s`. If `value` is not present, the call is a silent no-op.

```poodle
mut s: set[int] = {1, 2, 3}
s.remove(2)
bark(s.has(2))  # false
```

---

### `s.has(value: T) -> bool`

Returns `true` if `value` is in `s`.

```poodle
let evens: set[int] = {2, 4, 6, 8}
bark(evens.has(4))  # true
bark(evens.has(5))  # false
```

---

### `s.length() -> int`

Returns the number of elements in `s`.

```poodle
let s: set[int] = {10, 20, 30}
bark(s.length())  # 3
```

---

### `s.union(other: set[T]) -> set[T]`

Returns a new set containing every element that is in `s` or `other` (or both).

```poodle
let a: set[int] = {1, 2, 3}
let b: set[int] = {3, 4, 5}
let u: set[int] = a.union(b)
bark(u.length())  # 5
```

---

### `s.intersect(other: set[T]) -> set[T]`

Returns a new set containing only the elements that are in both `s` and `other`.

```poodle
let a: set[int] = {1, 2, 3}
let b: set[int] = {2, 3, 4}
let i: set[int] = a.intersect(b)
bark(i.length())  # 2
```

---

### `s.diff(other: set[T]) -> set[T]`

Returns a new set containing the elements that are in `s` but not in `other` (set difference).

```poodle
let a: set[int] = {1, 2, 3, 4}
let b: set[int] = {3, 4, 5}
let d: set[int] = a.diff(b)
bark(d.length())  # 2  (contains 1 and 2)
```

---

### `s.elements() -> [T]`

Returns a new array containing all elements of `s`. The order is not guaranteed.

```poodle
let s: set[int] = {10, 20, 30}
let arr: [int] = s.elements()
bark(arr.length())  # 3
```

---

## Tuple Methods

Tuples are immutable, ordered, and may be heterogeneous. They are constructed with parentheses and accessed by integer index.

```poodle
let t = (42, "hello", true)
bark(t[0])  # 42
bark(t[1])  # "hello"
```

---

### `t.length() -> int`

Returns the number of elements in the tuple.

```poodle
let pair = (10, 20)
bark(pair.length())  # 2
```

---

### `t.elements() -> [T]`

Returns a new array containing the tuple elements in order. Because tuples can be heterogeneous, the returned array element type is determined from the first element.

```poodle
let t = (1, 2, 3)
let arr: [int] = t.elements()
bark(arr.length())  # 3
```

---

## Matrix Methods

Matrices are two-dimensional grids of `float` values. Create a matrix with a literal of nested arrays:

```poodle
let m: matrix = [[1, 2, 3], [4, 5, 6]]
```

All numeric values in a matrix are stored as `float` internally.

---

### `m.get(row: int, col: int) -> float`

Returns the element at zero-based row `row` and column `col`. Raises a runtime error for out-of-bounds indices.

```poodle
let m: matrix = [[1, 2], [3, 4]]
bark(m.get(0, 1))  # 2.0
bark(m.get(1, 0))  # 3.0
```

---

### `m.set(row: int, col: int, value: int | float)`

Sets the element at position `(row, col)` to `value`. Mutates the matrix in place. Raises a runtime error for out-of-bounds indices or non-numeric values.

```poodle
mut m: matrix = [[1, 2], [3, 4]]
m.set(0, 0, 99)
bark(m.get(0, 0))  # 99.0
```

---

### `m.rows() -> int`

Returns the number of rows in `m`.

```poodle
let m: matrix = [[1, 2, 3], [4, 5, 6]]
bark(m.rows())  # 2
```

---

### `m.cols() -> int`

Returns the number of columns in `m`.

```poodle
let m: matrix = [[1, 2, 3], [4, 5, 6]]
bark(m.cols())  # 3
```

---

### `m.transpose() -> matrix`

Returns a new matrix that is the transpose of `m` (rows and columns swapped).

```poodle
let m: matrix = [[1, 2, 3], [4, 5, 6]]
let t: matrix = m.transpose()
bark(t.rows())      # 3
bark(t.cols())      # 2
bark(t.get(0, 1))   # 4.0
```

---

### `m.dot(other: matrix) -> matrix`

Returns the matrix product `m * other`. The number of columns in `m` must equal the number of rows in `other`; otherwise a runtime error is raised.

```poodle
let a: matrix = [[1, 2], [3, 4]]
let b: matrix = [[5, 6], [7, 8]]
let c: matrix = a.dot(b)
bark(c.get(0, 0))  # 19.0   (1*5 + 2*7)
bark(c.get(0, 1))  # 22.0   (1*6 + 2*8)
```

---

### `m.trace() -> float`

Returns the sum of the main-diagonal elements. `m` must be a square matrix; otherwise a runtime error is raised.

```poodle
let m: matrix = [[1, 2], [3, 4]]
bark(m.trace())  # 5.0   (1 + 4)
```

---

### `m.determinant() -> float`

Returns the determinant of `m`. `m` must be a square matrix of size at most 10x10; otherwise a runtime error is raised.

```poodle
let m: matrix = [[1, 2], [3, 4]]
bark(m.determinant())  # -2.0   (1*4 - 2*3)
```

---

## Quick-Reference Tables

### Math module summary

| Function | Signature | Returns |
|----------|-----------|---------|
| `abs` | `abs(x)` | `int` if `x` is `int`, else `float` |
| `min` | `min(a, b)` | `int` if both `int`, else `float` |
| `max` | `max(a, b)` | `int` if both `int`, else `float` |
| `clamp` | `clamp(val, lo, hi)` | `int` if all `int`, else `float` |
| `pow` | `pow(base, exp)` | `float` |
| `sqrt` | `sqrt(x)` | `float` |
| `floor` | `floor(x)` | `int` |
| `ceil` | `ceil(x)` | `int` |
| `sin` | `sin(x)` | `float` |
| `cos` | `cos(x)` | `float` |
| `tan` | `tan(x)` | `float` |
| `random` | `random()` | `float` in `[0.0, 1.0)` |
| `PI` | constant | `float` |
| `E` | constant | `float` |

### Str module summary

| Function | Signature | Returns |
|----------|-----------|---------|
| `trim` | `trim(s)` | `str` |
| `upper` | `upper(s)` | `str` |
| `lower` | `lower(s)` | `str` |
| `contains` | `contains(s, substr)` | `bool` |
| `starts_with` | `starts_with(s, prefix)` | `bool` |
| `ends_with` | `ends_with(s, suffix)` | `bool` |
| `replace` | `replace(s, needle, replacement)` | `str` |
| `repeat` | `repeat(s, count)` | `str` |
| `to_int` | `to_int(s)` | `int` |
| `to_float` | `to_float(s)` | `float` |
| `is_numeric` | `is_numeric(s)` | `bool` |
| `pad_left` | `pad_left(s, width, pad_char)` | `str` |
| `pad_right` | `pad_right(s, width, pad_char)` | `str` |

### IO module summary

| Function | Signature | Returns |
|----------|-----------|---------|
| `read_file` | `read_file(path)` | `str` |
| `write_file` | `write_file(path, content)` | `bool` |
| `open` | `open(path, mode)` | `int` (handle, or `-1`) |
| `read` | `read(handle)` | `str` |
| `write` | `write(handle, content)` | `bool` |
| `close` | `close(handle)` | `bool` |
| `read_line` | `read_line(handle)` | `str` |

### Collection method summary

| Type | Method | Signature | Returns |
|------|--------|-----------|---------|
| `str` | `length` | `s.length()` | `int` |
| `str` | `contains` | `s.contains(substr)` | `bool` |
| `str` | `find` | `s.find(substr)` | `int` (code-point index, or -1) |
| `str` | `slice` | `s.slice(start, end)` | `str` |
| `str` | `split` | `s.split(delim)` | `[str]` |
| `str` | `chars` | `s.chars()` | `[str]` (one string per code point) |
| `[T]` | `length` | `arr.length()` | `int` |
| `[T]` | `push` | `arr.push(val)` | `[T]` (same array) |
| `[T]` | `pop` | `arr.pop()` | `T` |
| `[T]` | `sort` | `arr.sort()` | `[T]` (in place, ascending) |
| `[T]` | `sort_desc` | `arr.sort_desc()` | `[T]` (in place, descending) |
| `[T]` | `reverse` | `arr.reverse()` | `[T]` (in place) |
| `[T]` | `clear` | `arr.clear()` | `[T]` (same, now empty, array) |
| `[T]` | `insert` | `arr.insert(index, val)` | `[T]` (same array) |
| `[T]` | `remove_at` | `arr.remove_at(index)` | `T` |
| `[T]` | `extend` | `arr.extend(other)` | `[T]` (same array) |
| `[int]`/`[float]` | `sum` | `arr.sum()` | `int` / `float` |
| `[int]`/`[float]`/`[str]` | `min` / `max` | `arr.min()` | `T` |
| `[T]` | `index_of` | `arr.index_of(val)` | `int` (or -1) |
| `[T]` | `count` | `arr.count(val)` | `int` (occurrences of `val`) |
| `[T]` | `unique` | `arr.unique()` | `[T]` (duplicates removed, first-seen order) |
| `[T]` | `enumerate` | `arr.enumerate()` | `[(int, T)]` (each element paired with its index) |
| `[T]` | `join` | `arr.join(delim)` | `str` |
| `[T]` | `elements` | `arr.elements()` | `[T]` |
| `dict[K,V]` | `has` | `d.has(key)` | `bool` |
| `dict[K,V]` | `get` | `d.get(key, default)` | `V` |
| `dict[K,V]` | `remove` | `d.remove(key)` | (void) |
| `dict[K,V]` | `length` | `d.length()` | `int` |
| `dict[K,V]` | `keys` | `d.keys()` | `[K]` |
| `dict[K,V]` | `values` | `d.values()` | `[V]` |
| `dict[K,V]` | `items` | `d.items()` | `[(K, V)]` (key/value pairs) |
| `dict[K,V]` | `merge` | `d.merge(other)` | `dict[K,V]` |
| `set[T]` | `add` | `s.add(val)` | (void) |
| `set[T]` | `remove` | `s.remove(val)` | (void) |
| `set[T]` | `has` | `s.has(val)` | `bool` |
| `set[T]` | `length` | `s.length()` | `int` |
| `set[T]` | `union` | `s.union(other)` | `set[T]` |
| `set[T]` | `intersect` | `s.intersect(other)` | `set[T]` |
| `set[T]` | `diff` | `s.diff(other)` | `set[T]` |
| `set[T]` | `elements` | `s.elements()` | `[T]` |
| `tuple` | `length` | `t.length()` | `int` |
| `tuple` | `elements` | `t.elements()` | array |
| `matrix` | `get` | `m.get(row, col)` | `float` |
| `matrix` | `set` | `m.set(row, col, val)` | (void) |
| `matrix` | `rows` | `m.rows()` | `int` |
| `matrix` | `cols` | `m.cols()` | `int` |
| `matrix` | `transpose` | `m.transpose()` | `matrix` |
| `matrix` | `dot` | `m.dot(other)` | `matrix` |
| `matrix` | `trace` | `m.trace()` | `float` |
| `matrix` | `determinant` | `m.determinant()` | `float` |
