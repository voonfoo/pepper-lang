---
id: language-reference
title: Language Reference
description: The full specification for the current Pepper language.
sidebar_position: 5
---

# Language Reference

Pepper is a statically typed, compiled language with Python-style indentation and a compact keyword set. Source files use the `.poodle` extension. The compiler produces custom bytecode executed by a stack-based virtual machine.

**Version covered: current development (Unreleased)**

## 1. Lexical Structure

### 1.1 Comments

A `#` character begins a line comment. Everything from `#` to the end of the line is ignored. `#|` and `|#` delimit block comments; block comments may span lines and nest.

```poodle
# This is a comment
let x: int = 42  # inline comment

#| Outer comment
   #| nested comment |#
   still ignored
|#
```

An unterminated block comment is a lexer error.

### 1.2 Identifiers

Identifiers start with a letter or underscore and continue with letters, digits, or underscores. Case-sensitive.

### 1.3 Indentation

Pepper uses significant indentation — spaces only (tabs are a lexer error). Each level is **exactly 4 spaces**. A dedent must land on an existing indentation level. Inside `()`, `[]`, or `{}`, newlines are ignored so multi-line expressions are written freely.

### 1.4 Integer literals

```poodle
let a: int = 42          # decimal
let b: int = 0xFF        # hexadecimal
let c: int = 0b1010      # binary
```

`int` is a 64-bit signed integer. No implicit conversion between int and float — use explicit math (`* 1.0`) or stdlib functions.

### 1.5 Floats and booleans

```poodle
let pi: float = 3.14159     # float is a 64-bit IEEE 754 double
let yes: bool = true
let no:  bool = false
```

### 1.6 String literals

**Regular strings** use double quotes and support escapes `\n \t \\ \" \0 \r \uXXXX \UXXXXXXXX`. Newlines inside are an error.

```poodle
let greeting: str = "Hello, world!"
let tabbed:   str = "col1\tcol2"
```

**Raw strings** are prefixed with `r"..."` — no escape processing:

```poodle
let pattern: str = r"hello\nworld"  # literal backslash-n, not a newline
```

**Multiline strings** use triple quotes and may span lines; escapes still work inside:

```poodle
let message: str = """line one
line two
line three"""
```

### 1.7 F-strings

An f-string is prefixed with `f"..."`. Expressions inside `{...}` are evaluated at runtime. Nested calls are allowed; use `{{`/`}}` for literal braces.

```poodle
let name: str = "Pepper"
let n: int = 42
bark(f"Hello {name}, answer is {n}")    # Hello Pepper, answer is 42
bark(f"Literal braces: {{not interpolated}}")
```

### 1.8 Range literals

The `..` operator constructs a half-open integer range `[start, end)`, used in loops:

```poodle
loop i in 0..10:    # i = 0, 1, ..., 9
    bark(i)
```

## 2. Type System

Bindings may infer their type from an initializer; function parameters require annotations. There is **no implicit conversion** between int and float.

### 2.1 Primitive types

| Type | Description |
|---|---|
| `int` | 64-bit signed integer |
| `float` | 64-bit IEEE 754 double |
| `str` | Immutable UTF-8 string |
| `bool` | Boolean — `true` or `false` |

### 2.2 Collection types

| Syntax | Description |
|---|---|
| `[T]` | Typed growable array |
| `dict[K, V]` | Hash map from K to V |
| `set[T]` | Unordered set of T |
| `(T1, T2, ...)` | Immutable heterogeneous tuple |
| `matrix` | 2-D numeric matrix (floats internally) |

### 2.3 Breeds, function types, void

A breed declaration creates a named struct type; function values annotate as `fn(T1, T2): R`:

```poodle
breed Point:
    x: int
    y: int

let p: Point = Point(x: 3, y: 4)

fn apply(f: fn(int): int, n: int): int:
    fetch f(n)
```

Functions without an explicit return type implicitly return `void`.

### 2.4 Enums

Enums are distinct, int-backed types. Members auto-number from `0`; an explicit value resets the next auto-number:

```poodle
bark(Status.Done)       # forward reference is valid; prints 5

enum Status:
    Pending
    Running = 4
    Done

let current: Status = Status.Done
let labels: dict[Status, str] = {Status.Pending: "pending"}
let active: set[Status] = {Status.Running, Status.Done}
```

Explicit values must be nonnegative decimal integer literals. Names and backing values must be unique, and an enum may have at most 255 members. A plain `int` or a member of another enum is not assignable to `Status`; enum members are nevertheless hashable, so they can be dict keys and set elements. Top-level enum references may appear before the declaration.

## 3. Variable Bindings

```poodle
let x: int = 42          # immutable
mut counter: int = 0     # mutable
counter = counter + 1

let items: [int] = [1, 2, 3]
mut mapping: dict[str, int] = {}

# tuple destructuring unpacks into several names
let (a, b) = (10, "hello")
```

In scripts and the REPL, annotations may be omitted when the initializer provides enough type information. Empty collection literals may still need an explicit type.

## 4. Operators and Expressions

### 4.1 Precedence (highest → lowest)

| Level | Operators | Assoc. |
|---|---|---|
| Call / Index | `() [] .` | left |
| Power | `**` | right |
| Unary | `- not ~` | right |
| Factor | `* / %` | left |
| Term | `+ -` | left |
| Range | `..` | left |
| Shift | `<< >>` | left |
| Bitwise AND / XOR / OR | `&`, then `^`, then `\|` | left |
| Comparison | `< > <= >=` | left |
| Equality | `== !=` | left |
| Logical AND | `and` | left |
| Pipe | `\|>` | left |
| Logical OR | `or`, `or else` | left |

### 4.2 Arithmetic and strings

```poodle
let sum:  int   = 10 + 3      # 13
let quot: float = 10.0 / 3.0  # 3.333...
let rem:  int   = 10 % 3      # 1
let pow:  int   = 2 ** 3 ** 2 # 512: 2 ** (3 ** 2)
let full: str   = "Hello, " + "world!"
```

Power binds tighter than unary, so `-2 ** 2` is `-(2 ** 2)`, or `-4`. `int ** int` returns `int`; a negative integer exponent and integer overflow are runtime errors. If either operand is `float`, the result is `float`. Nonnumeric operands are a type error. `**=` is the corresponding compound assignment.

Division between two ints truncates toward zero. Ordered comparisons work on matching `int`, `float`, and `str` operands; strings compare lexicographically by Unicode code point.

### 4.3 Logical, range and bitwise

```poodle
let both: bool = true and false    # false (short-circuit)
let inv:  bool = not true

loop i in 0..10:
    bark(i)            # half-open range

bark(12 & 10)   # 8   AND
bark(12 | 10)   # 14  OR
bark(12 ^ 10)   # 6   XOR
bark(~0)        # -1  NOT (unary)
bark(1 << 4)    # 16
bark(256 >> 2)  # 64  arithmetic shift
```

Shift amounts must be in range `0..63`; bitwise operators bind tighter than comparisons, so `a & b == c` parses as `(a & b) == c`.

### 4.4 Indexing and member access

```poodle
let arr: [int] = [10, 20, 30]
bark(arr[0])           # 10
let t = (1, "two", true)
bark(t[1])             # two

let p: Point = Point(x: 3, y: 4)
bark(p.x)              # 3

let nums: [int] = [1, 2, 3]
bark(nums.length())    # 3
```

Out-of-bounds access is a runtime error.

### 4.5 Pipe operator `|>`

`x |> f` threads `x` into the next call as its **first positional argument** — deeply nested calls read left-to-right:

```poodle
x |> f              # f(x)
x |> f(a, b)        # f(x, a, b)
x |> obj.method(a)  # obj.method(x, a)   -- obj stays the receiver
a |> f |> g         # g(f(a))            -- left-associative
```

The right side must be a call or bare name. Operators before the pipe bind into its left side; operators after the target apply to the result:

```poodle
retrieve read_file_result from "io"
retrieve trim, upper, try_int from "str"

let name: str = "  pepper  " |> trim |> upper   # "PEPPER"

# composes with error handling - snag stays outermost
fn read_count(path: str): result[int]:
    let raw: str = path |> read_file_result snag
    fetch raw |> trim |> try_int
```

Only `|` followed by `>` forms the operator; bitwise `|` is unaffected.

### 4.6 Conditional expression `sniff ... else ...`

`then sniff cond else otherwise` is the expression form of if/else. Both branches must be single expressions of the same type; chains are right-associative:

```poodle
let label: str = "even" sniff n % 2 == 0 else "odd"
bark(100 + (5 sniff n > 5 else 0))

# reads as if/elif/else when chained:
let sign: int = 1 sniff n > 0 else (-1 sniff n < 0 else 0)
```

Distinct from the statement form `sniff cond:` (§6); use that for multi-statement branches.

## 5. Statements

```poodle
bark("Hello!")       # print to stdout, newline appended
fetch n * 2          # return from a function (bare fetch returns void)
sit                  # break out of the innermost loop
stay                 # skip to the next iteration

# assignment & compound assignment
mut total: int = 0
total += 10
mut msg: str = "hello"
msg += ", world"
mut n: int = 8
n <<= 1              # += -= *= **= /= %= &= |= ^= <<= >>= all exist
arr[i] += 1          # works on elements and breed fields too
```

:::warning Watch out
`x op= e` expands to `x = x op e`, so a side-effecting subscript like `a[next()] += 1` evaluates the subscript twice, and `d[k] += v` requires key `k` to already exist.
:::

## 6. Control Flow

### 6.1 sniff / esniff / else

```poodle
# FizzBuzz excerpt
sniff i % 15 == 0:
    bark("FizzBuzz")
esniff i % 3 == 0:
    bark("Fizz")
esniff i % 5 == 0:
    bark("Buzz")
else:
    bark(i)
```

Any number of `esniff` arms; the `else` arm is optional.

### 6.2 loop forms, steps and labels

```poodle
# range loop: iterates over [start, end)
loop i in 0..10:
    bark(i)          # 0 through 9

# explicit steps support sparse and descending ranges
loop i in 0..7 step 2:
    bark(i)          # 0, 2, 4, 6
loop i in 5..0 step -2:
    bark(i)          # 5, 3, 1

# while loop
mut i: int = 0
loop while i < 10:
    bark(i)
    i = i + 1

# for-each over arrays, sets, or strings
let primes: [int] = [2, 3, 5, 7, 11]
loop p in primes:
    bark(p)

# dict destructuring loop over key-value pairs
let scores: dict[str, int] = {"alice": 90, "bob": 85}
loop (name, score) in scores:
    bark(f"{name}: {score}")
```

The default step is `1`. A step must be an `int` and must not be zero (literal zero is a compile error; a computed zero is a runtime error). A positive step with descending bounds, or a negative step with ascending bounds, produces zero iterations.

### 6.3 Nested loops with sit/stay

Without a label, `sit` and `stay` affect the innermost loop. Put a label after `loop` to target an enclosing loop directly:

```poodle
loop outer i in 0..10:
    loop j in 0..10:
        sniff i * 10 + j == 37:
            sit outer       # break the labeled range loop

loop rows i in 0..3:
    loop j in 0..3:
        sniff j == 1:
            stay rows      # continue the labeled range loop
```

Labels also work on `loop label while ...` and collection loops. A label cannot cross a function boundary, and an unknown label is a type error.

## 7. Functions

### 7.1 Syntax, defaults and named args

```poodle
fn add(a: int, b: int): int:
    fetch a + b

fn greet(name: str):
    bark(f"Hello, {name}!")

# defaults (literals only, must come last)
fn power(base: int, exp: int = 2): int:
    mut result: int = 1
    loop i in 0..exp:
        result = result * base
    fetch result

bark(power(3))      # 9  (exp defaults to 2)
bark(power(3, 3))   # 27

# named arguments at call sites
greet_user(first: "Jane", last: "Doe")
```

### 7.2 Closures and nested functions

Inner functions capture enclosing variables (including mutable ones), shared across captures; transitive capture works too:

```poodle
fn counter_demo(): int:
    mut count: int = 0
    fn increment(): int:
        count = count + 1
        fetch count
    bark(increment())   # 1
    bark(increment())   # 2
    fetch count

fn deep_capture(): int:
    let secret: int = 42
    fn middle(): int:
        fn inner(): int:
            fetch secret      # grandchild reaches grandparent scope
        fetch inner()
    fetch middle()
```

### 7.3 First-class functions and arrow lambdas

Functions are first-class values annotated as `fn(T): R`. Anonymous functions use arrow syntax with a required return type; the body is a single expression:

```poodle
fn apply(f: fn(int): int, n: int): int:
    fetch f(n)

fn double(x: int): int:
    fetch x * 2

bark(apply(double, 5))                        # 10

# arrow lambdas
let double2: fn(int): int = fn(x: int): int => x * 2
bark(double2(9))                              # 18

bark(apply(fn(x: int): int => x + 1, 41))     # 42, passed inline

# a closure: captures `base` from the enclosing scope
let base: int = 100
let shift: fn(int): int = fn(x: int): int => x + base
bark(shift(5))                                # 105

# returning a lambda (closure factory)
fn multiplier(factor: int): fn(int): int:
    fetch fn(x: int): int => x * factor
let triple: fn(int): int = multiplier(3)
bark(triple(7))                               # 21
```

Lambdas appear only in expression position; a statement starting with `fn` is a named definition. Recursion and top-level mutual recursion work as expected.

## 8. Breeds (User-Defined Types)

```poodle
breed Vector2:
    x: int
    y: int
    trick magnitude_squared(): int:
        fetch paw.x * paw.x + paw.y * paw.y
    trick add(other: Vector2): Vector2:
        fetch Vector2(x: paw.x + other.x, y: paw.y + other.y)
    trick to_str(): str:
        fetch f"({paw.x}, {paw.y})"

let v: Vector2 = Vector2(x: 3, y: 4)   # named args, in declaration order
```

- Fields are declared as bare `name: type` lines — no `let`/`mut`.
- Methods are declared with `trick`; `paw` refers to the current instance.
- A trick without a return annotation returns `void`.

### 8.1 Inheritance, static tricks and super

Single inheritance uses `extends`. Overriding a parent method requires `override`; omitting it when a same-name parent method exists is a type error. `static trick` declares a breed-level method called as `BreedName.method(...)`:

```poodle
breed Animal:
    name: str
    static trick category(): str:
        fetch "animal"
    trick speak(): str:
        fetch "..."

breed Cat extends Animal:
    color: str
    override static trick category(): str:
        fetch super.category() + "/cat"
    override trick speak(): str:
        fetch "Meow!"

bark(Cat.category())
```

A static trick has no instance receiver, so `paw` is unavailable and calling it through an instance is a type error. Instance tricks must be called on instances. `super.method()` is valid only inside an overriding trick; the parent and override must both be static or both be instance tricks.

## 9. Pattern Matching

`dig expr:` opens a match; each `bone` arm matches a pattern; a final `else:` arm is **mandatory** (exhaustiveness check).

```poodle
# value patterns (int, float, str, bool literals)
dig x:
    bone 1:
        bark("one")
    bone 2:
        bark("two")
    bone 3, 4, 5:               # several values on one arm
        bark("three, four, or five")
    else:
        bark("other")

# binding patterns with `when` guards
dig score:
    bone n when n >= 90:
        bark(f"A — got {n}")
    bone n when n >= 80:
        bark(f"B — got {n}")
    else:
        bark("below C")

# type patterns with optional `as` binding
dig value:
    bone is int as n:
        bark(f"integer: {n}")
    bone is str as s:
        bark(f"string: {s}")
    else:
        bark("something else")

# wildcard
dig code:
    bone 200:
        bark("OK")
    bone _:
        bark("Other HTTP code")
    else:
        bark("unreachable if _ matched above")
```

## 10. Collections

### 10.1 Arrays `[T]`

```poodle
let numbers: [int] = [1, 2, 3, 4, 5]
bark(numbers[0])        # 1
numbers[0] = 99         # only if declared with mut

mut nums: [int] = [3, 1, 2]
nums.push(4)
bark(nums.length())     # 4
bark(nums.index_of(2))  # index of 2

let words: [str] = ["the", "quick", "fox"]
bark(words.join(", "))  # the, quick, fox
```

Built-in methods: `length()`, `push(val)`, `pop()`, `join(sep)`, `sort()`, `sort_desc()`, `reverse()`, `insert(index, val)`, `remove_at(index)`, `extend(other)`, `clear()`, `sum()`, `min()`/`max()`, `index_of(val)`, `count(val)`, `unique()`, `enumerate()`, `elements()`. Full list in the [standard library](./stdlib.md).

### 10.2 Dicts `dict[K, V]`

```poodle
let scores: dict[str, int] = {"alice": 90, "bob": 85}
bark(scores["alice"])     # 90
scores["carol"] = 95      # insert or update (requires mut)

let dist: dict[int, int] = {}
dist[0] = 0
sniff not dist.has(3):
    dist[3] = dist.get(0, 0) + 1
bark(dist.get(3, 0 - 1))  # 1
```

Methods: `has(key)`, `get(key, default)`, `find(key)` (returns `maybe[V]`), `remove(key)`, `keys()`, `values()`, `items()`/`elements()`, `merge(other)`, `length()`.

### 10.3 Sets `set[T]`

An empty set needs the typed constructor; non-empty sets can use brace literals:

```poodle
mut closed: set[int] = set[int]()   # empty set
let primes: set[int]  = {2, 3, 5, 7}

closed.add(5)
closed.add(10)
bark(closed.has(5))       # true
closed.remove(5)

let a: set[int] = {1, 2, 3}
let b: set[int] = {3, 4, 5}
bark(a.union(b).length())       # 5
bark(a.diff(b).length())        # 2  (contains only elements unique to a)
```

### 10.4 Tuples

```poodle
let point = (3, 4)
let record = (1, "hello", true)
bark(record[1])            # hello

let (a, b) = (10, "world")       # destructuring
let (x, y): (int, int) = (3, 4)  # with annotation
```

### 10.5 Matrices `matrix`

```poodle
let m: matrix  = Matrix(rows, cols)      # zero-initialized
let id: matrix = Matrix.identity(3)      # identity
let m2: matrix = [[1, 2], [3, 4]]        # from nested array literal

mat.set(r, c, val)
m.transpose()
m.dot(other)      # matrix product
m.trace()
m.determinant()   # square matrices up to 10x10
```

### 10.6 String methods

No import needed: `s.length()`, `s.contains(sub)`, `s.slice(start, end)`, `s.split(sep)`, `s.chars()`, plus `s.count(sub)`, `s.reverse()`, `s.char_at(i)`, `s.find(sub)`.

```poodle
let s: str = "hello world"
bark(s.length())              # 11
bark(s.contains("world"))     # true
bark(s.slice(0, 5))           # hello
let parts: [str] = s.split(" ")
bark(parts[1])                # world
bark("hé".chars())           # ["h", "é"]
```

Strings are Unicode-aware: `length()`, `slice()`, `char_at()`, and `chars()` operate on code points. Pepper has no separate `char` type; a character is a one-code-point `str`, and `chars()` returns `[str]`.

## 11. Modules and Imports

```poodle
retrieve sqrt from "math"
retrieve sin, cos, PI from "math"
retrieve trim, upper from "str"
retrieve read_file from "io"
```

Imported names are used without a module prefix. Available modules: `"math"`, `"str"`, `"io"`, `"os"` — see the [standard library](./stdlib.md).

## 12. Built-in Functions

```poodle
bark("hello")                       # print any value + newline
let name: str = input("Your name? ")  # prompt, read one line
bark(f"Hello, {name}!")
```

## 13. Standard Library

Highlights here; every function lives in the [standard library reference](./stdlib.md).

```poodle title="math"
retrieve sqrt, pow, floor, PI from "math"

bark(sqrt(16.0))     # 4.0
bark(pow(2.0, 10.0)) # 1024.0
bark(floor(3.7))     # 3
bark(PI)             # 3.141592653589793
```

```poodle title="str"
retrieve trim, upper, replace, pad_left from "str"

bark(trim("  hello  "))                 # hello
bark(upper("pepper"))                   # PEPPER
bark(replace("foo bar", "bar", "baz"))  # foo baz
bark(pad_left("5", 3, "0"))             # 005
```

```poodle title="io"
retrieve read_file, write_file from "io"

write_file("out.txt", "Hello from Pepper!\n")
let content: str = read_file("out.txt")
bark(content)
```

:::note Handle-based I/O
`open/read/write/read_line/close` give finer control with C `fopen`-style mode strings. The IO module keeps a static table of 64 process-global handles — always call `close()`.
:::

## 14. The REPL

```text
🐕 pepper> 2 + 2
=> 4
🐕 pepper> let x: int = 42
🐕 pepper> x * 2
=> 84
🐕 pepper> retrieve sqrt from "math"
🐕 pepper> sqrt(16.0)
=> 4.0
```

Persistent state, compile-time type checking, per-input rollback on errors. The native binary owns its terminal and process environment; the docs site's browser REPL runs the same parser/checker/compiler/VM in WebAssembly, with line editing in JavaScript and state scoped to the page. Details in the [REPL guide](./repl.mdx).

## 15. CLI Reference

| Invocation | Effect |
|---|---|
| `pepper file.poodle` | Compile and run |
| `pepper run file.poodle` | Same, explicit subcommand |
| `pepper check file.poodle` | Parse and type-check only; no execution |
| `pepper` | Launch the interactive REPL |
| `--disassemble` | Print bytecode disassembly before running |
| `--debug` | Trace each VM instruction during execution |
| `--version` / `--help` | Print version / usage and exit |

Exit codes: `0` success · `1` runtime error · `2` parse or type error. Arguments after the script reach `os.args()`.

## 16. Error Handling

Fallibility is explicit in the type system — no exceptions, no null. A function that can fail returns a value encoding the failure, and the checker forces callers to handle it.

| Type | Success / present | Failure / absent |
|---|---|---|
| `result[T]` | `ok(value: T)` | `err(message: str)` |
| `maybe[T]` | `something(value: T)` | `nothing` |

```poodle
let r: result[int] = ok(42)
let e: result[int] = err("number expected")
let s: maybe[str]  = something("hi")
let n: maybe[str]  = nothing    # surrounding maybe[T] supplies T

# dig must handle both arms of a result/maybe
dig divide(10, 2):
    bone ok(q):
        bark(f"quotient: {q}")
    bone err(message):
        bark(f"error: {message}")
    else:
        bark("unreachable")

# snag propagates a failure like an early return
retrieve read_file_result from "io"
retrieve trim, try_float from "str"

fn read_temp(path: str): result[float]:
    let raw: str = read_file_result(path) snag
    fetch try_float(trim(raw))

# or else unwraps a maybe with a fallback
let m: maybe[int] = nothing
bark(m or else -1)              # -1
```

`result` and `maybe` are contextual names — usable as ordinary identifiers elsewhere. `ok` and `err` are reserved constructors; the former names `good` and `bad` are ordinary identifiers. Safe stdlib variants: `try_int`, `try_float`, `read_file_result`, `write_file_result`.

## Appendix A: Keyword quick reference

See the dedicated [keyword cheat sheet](./keywords.md) for the full mapping and examples.

## Appendix B: Type annotation syntax

```text
type ::= "int" | "float" | "str" | "bool" | "matrix"
       | "[" type "]"                          # array
       | "dict" "[" type "," type "]"          # dict
       | "set" "[" type "]"                    # set
       | "(" type ("," type)+ ")"              # tuple (>= 2 elements)
       | "fn" "(" [type ("," type)*] ")" ":" type  # function type
       | "result" "[" type "]"                 # success T, failure str
       | "maybe" "[" type "]"                  # present T, or nothing
       | IDENTIFIER                             # breed or enum name
```

## Appendix C: Build and run

```bash
cmake -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-rel
build-rel/pepper examples/fizzbuzz.poodle
build-rel/pepper check examples/sorting.poodle
```

:::warning macOS caveat
On macOS 15 / AppleClang 17, Debug builds include AddressSanitizer which deadlocks at startup due to a dyld shared cache incompatibility. This is a toolchain issue, not a Pepper bug — use Release builds locally, and Linux toolchains for sanitizer runs.
:::
