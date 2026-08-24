# Pepper Language Reference

Pepper is a statically typed, compiled language with Python-style indentation
and a compact keyword set. Source files use the `.poodle` extension. The
compiler produces custom bytecode executed by a stack-based virtual machine.

**Version covered:** current development (Unreleased)

---

## Table of Contents

1. [Lexical Structure](#1-lexical-structure)
2. [Type System](#2-type-system)
3. [Variable Bindings](#3-variable-bindings)
4. [Operators and Expressions](#4-operators-and-expressions)
5. [Statements](#5-statements)
6. [Control Flow](#6-control-flow)
7. [Functions](#7-functions)
8. [Breeds (User-Defined Types)](#8-breeds-user-defined-types)
9. [Pattern Matching](#9-pattern-matching)
10. [Collections](#10-collections)
11. [Modules and Imports](#11-modules-and-imports)
12. [Built-in Functions](#12-built-in-functions)
13. [Standard Library](#13-standard-library)
14. [The REPL](#14-the-repl)
15. [CLI Reference](#15-cli-reference)
16. [Error Handling](#16-error-handling)

---

## 1. Lexical Structure

### 1.1 Comments

A `#` character begins a line comment. Everything from `#` to the end of the
line is ignored. Block comments use `#| ... |#`, may span lines, and nest.

```poodle
# This is a comment
let x: int = 42  # inline comment

#| This is a block comment.
   #| Nested block comment. |#
   Back in the outer comment. |#
```

### 1.2 Identifiers

Identifiers start with a letter or underscore and continue with letters,
digits, or underscores. Identifiers are case-sensitive.

```
identifier ::= [a-zA-Z_][a-zA-Z0-9_]*
```

### 1.3 Indentation

Pepper uses significant indentation (spaces only — tabs are a lexer error).
Each indentation level is **exactly 4 spaces**. The lexer emits synthetic
`INDENT` and `DEDENT` tokens when indentation increases or decreases. A
dedent must land on an existing indentation level; an inconsistent dedent is
a lexer error.

Inside parentheses `()`, brackets `[]`, or braces `{}`, newlines are ignored
and indentation is not tracked, so multi-line expressions can be written
freely inside those delimiters.

### 1.4 Integer Literals

```poodle
let a: int = 42          # decimal
let b: int = 0xFF        # hexadecimal (0x or 0X prefix)
let c: int = 0b1010      # binary (0b or 0B prefix)
```

`int` is a 64-bit signed integer. There is no implicit conversion between
`int` and `float`; use explicit math (`* 1.0`) or stdlib functions when
needed.

### 1.5 Float Literals

A float literal contains a decimal point, an exponent, or both:

```poodle
let pi: float = 3.14159
let e: float = 2.71828
let large: float = 1e10
let small: float = 2.5e-3
```

`float` is a 64-bit IEEE 754 double.

### 1.6 Boolean Literals

```poodle
let yes: bool = true   # true
let no:  bool = false    # false
```

`true` and `false` are the boolean literals.

### 1.7 String Literals

**Regular strings** are delimited by double quotes and support escape
sequences `\n`, `\t`, `\\`, `\"`, `\0`, `\r`, `\uXXXX`, `\UXXXXXXXX`.
Newlines inside a regular string are a lexer error.

```poodle
let greeting: str = "Hello, world!"
let tabbed:   str = "col1\tcol2"
```

**Raw strings** are prefixed with `r"..."`. No escape processing is
performed; every character is literal.

```poodle
let pattern: str = r"hello\nworld"  # literal backslash-n, not a newline
```

**Multiline strings** are delimited by triple double-quotes `"""..."""` and
may span multiple lines. Escape sequences are processed inside them.

```poodle
let message: str = """line one
line two
line three"""
```

### 1.8 F-Strings (Interpolated Strings)

An f-string is prefixed with `f"..."`. Expressions inside `{...}` are
evaluated at runtime and converted to strings. Nested strings and method
calls are allowed inside the braces. Use `{{` and `}}` to produce literal
brace characters.

```poodle
let name: str = "Pepper"
let n: int = 42
bark(f"Hello {name}, answer is {n}")    # Hello Pepper, answer is 42
bark(f"Literal braces: {{not interpolated}}")
```

F-strings in Pepper are tokenized as a single token; the parser splits the
token into its literal and expression parts.

### 1.9 Range Literals

The `..` operator constructs a half-open integer range `[start, end)` for
use in `loop` statements.

```poodle
loop i in 0..10:    # i = 0, 1, ..., 9
    bark(i)
```

---

## 2. Type System

Pepper is statically typed. Every binding and function parameter must be
assigned a type either explicitly or (in some contexts) by inference from the
initializer. There is **no implicit conversion** between `int` and `float`.

### 2.1 Primitive Types

| Type   | Description                              |
|--------|------------------------------------------|
| `int`  | 64-bit signed integer                    |
| `float`| 64-bit IEEE 754 double                   |
| `str`  | Immutable UTF-8 string                   |
| `bool` | Boolean — `true` or `false` |

### 2.2 Collection Types

| Type syntax      | Description                                          |
|------------------|------------------------------------------------------|
| `[T]`            | Typed, growable array with elements of type `T`      |
| `dict[K, V]`     | Hash map from keys of type `K` to values of type `V` |
| `set[T]`         | Unordered set of values of type `T`                  |
| `(T1, T2, ...)`  | Immutable heterogeneous tuple                        |
| `matrix`         | 2-D numeric matrix (stored as floats internally)     |

### 2.3 User-Defined Types (Breeds)

A `breed` declaration creates a named struct type. Breed names are used as
type annotations like any primitive type.

```poodle
breed Point:
    x: int
    y: int

let p: Point = Point(x: 3, y: 4)
```

### 2.4 Enum Types

An `enum` declaration defines a distinct, named type whose members have
nonnegative integer values:

```poodle
enum Status:
    Pending              # 0
    Running = 4
    Done                 # 5

let current: Status = Status.Done
```

Implicit values start at `0` and continue from the preceding member; explicit
values must be decimal integer literals. Member names and values must both be
unique, and an enum may contain at most 255 members. An enum is distinct from
`int` and from every other enum, supports same-enum comparisons, and is hashable,
so enum values can be dict keys and set elements. Top-level enum declarations
and member references may be used before the declaration appears in the file.

### 2.5 Function Types

First-class function values carry a type annotation of the form
`fn(T1, T2): R` (or `fn(T1): R` for one parameter, `fn(): R` for zero). Use
this when passing functions as arguments or storing them in variables.

```poodle
fn apply(f: fn(int): int, n: int): int:
    fetch f(n)
```

### 2.6 The `void` Type

Functions without an explicit return type implicitly return `void`. You
cannot assign or compare `void` values.

---

## 3. Variable Bindings

### 3.1 `let` — Immutable Binding

`let` declares an immutable binding. The bound name cannot be reassigned
after the initializer.

```poodle
let x: int = 42
let greeting: str = "hello"
```

### 3.2 `mut` — Mutable Binding

`mut` declares a mutable binding. The value may be reassigned using `=`.

```poodle
mut counter: int = 0
counter = counter + 1
```

### 3.3 Type Annotations

The `: type` annotation is written between the name and the `=`:

```poodle
let items: [int] = [1, 2, 3]
mut mapping: dict[str, int] = {}
```

In scripts and the REPL, a binding's type can be inferred from its initializer.
An explicit annotation is required when there is not enough context, such as an
empty array literal. Function parameters still require annotations.

### 3.4 Tuple Destructuring

A single `let` or `mut` statement can unpack a tuple into several names:

```poodle
let (a, b) = (10, "hello")
```

---

## 4. Operators and Expressions

### 4.1 Operator Precedence (Highest to Lowest)

| Level         | Operators                     | Associativity |
|---------------|-------------------------------|---------------|
| Call / Index  | `()`, `[]`, `.`               | left          |
| Power         | `**`                          | right         |
| Unary         | `-` (negate), `not`, `~`      | right         |
| Factor        | `*`, `/`, `%`                 | left          |
| Term          | `+`, `-`                      | left          |
| Range         | `..`                          | left          |
| Shift         | `<<`, `>>`                    | left          |
| Bitwise AND   | `&`                           | left          |
| Bitwise XOR   | `^`                           | left          |
| Bitwise OR    | `\|`                          | left          |
| Comparison    | `<`, `>`, `<=`, `>=`          | left          |
| Equality      | `==`, `!=`                    | left          |
| Logical AND   | `and`                         | left          |
| Pipe          | `\|>`                         | left          |
| Logical OR    | `or`, `or else`               | left          |

### 4.2 Arithmetic Operators

```poodle
let sum:  int   = 10 + 3     # 13
let diff: int   = 10 - 3     # 7
let prod: int   = 10 * 3     # 30
let quot: float = 10.0 / 3.0 # 3.333...
let rem:  int   = 10 % 3     # 1
let neg:  int   = -42        # -42
let power: int  = 2 ** 3 ** 2 # 512 (2 ** (3 ** 2))
```

Division `/` between two `int` values performs integer division (truncates
toward zero). Use `float` literals to get floating-point division.

Exponentiation `**` is right-associative and binds tighter than unary operators,
so `-2 ** 2` is `-(2 ** 2)`, or `-4`. `int ** int` returns `int` (a negative
integer exponent is a runtime error); an expression with a `float` operand
returns `float`.

### 4.3 String Concatenation

The `+` operator concatenates strings:

```poodle
let full: str = "Hello, " + "world!"
```

### 4.4 Comparison Operators

All comparison operators return `bool`:

```poodle
let lt:  bool = 3 < 5        # true
let ge:  bool = 5 >= 5       # true
let eq:  bool = "hi" == "hi" # true
let ne:  bool = 1 != 2       # true
```

Strings support all six comparison operators. Ordered comparisons are
lexicographic by Unicode code point; for example, `"apple" < "banana"` and
`"é" > "z"` are both `true`.

### 4.5 Logical Operators

```poodle
let both:   bool = true and false   # false
let either: bool = true or false    # true
let inv:    bool = not true       # false
```

`and` and `or` are short-circuit operators.

### 4.6 Range Operator

`..` builds a half-open range `[left, right)` and is primarily used as the
iterable in `loop i in start..end:` statements. Ranges can use arbitrary
integer expressions:

```poodle
let n: int = 10
loop i in 0..n:
    bark(i)           # 0 through 9

loop i in 1..n + 1:
    bark(i)           # 1 through 10
```

### 4.7 Bitwise Operators

Bitwise operators work on `int` values only and produce an `int`:

```poodle
bark(12 & 10)   # 8   (AND)
bark(12 | 10)   # 14  (OR)
bark(12 ^ 10)   # 6   (XOR)
bark(~0)        # -1  (NOT, unary)
bark(1 << 4)    # 16  (shift left)
bark(256 >> 2)  # 64  (shift right, arithmetic/sign-preserving)
```

Shift amounts must be in the range `0..63`; an out-of-range shift is a runtime
error. Bitwise operators bind tighter than the comparison operators, so
`a & b == c` parses as `(a & b) == c`.

### 4.8 Indexing

Arrays, dicts, tuples, and strings support indexing with `[expr]`:

```poodle
let arr: [int] = [10, 20, 30]
bark(arr[0])          # 10
bark(arr[2])          # 30

let t = (1, "two", true)
bark(t[1])            # two
```

Array and string indices are zero-based. Out-of-bounds access is a runtime
error.

### 4.8 Member Access

Fields and methods on breed instances are accessed with `.`:

```poodle
let p: Point = Point(x: 3, y: 4)
bark(p.x)              # 3
bark(p.y)              # 4
```

Collection methods are also accessed with `.`:

```poodle
let arr: [int] = [1, 2, 3]
bark(arr.length())     # 3
```

### 4.9 Pipe Operator `|>`

`x |> f` threads `x` into the next call as its **first positional argument**, so
deeply nested calls can be written as a straight left-to-right pipeline:

```poodle
x |> f              # f(x)
x |> f(a, b)        # f(x, a, b)
x |> obj.method(a)  # obj.method(x, a)   -- obj stays the receiver
a |> f |> g         # g(f(a))            -- left-associative
```

The right side must be a function call or a name (a bare name is a one-argument
call); anything else is a compile error. `|>` binds looser than every
arithmetic, comparison, and bitwise operator but tighter than `or`/`or else`, so
operators *before* the pipe bind into its left side and operators *after* the
target apply to the result:

```poodle
let a: int  = x + 1 |> f        # f(x + 1)
let matches: bool = (n |> double) == 10   # parenthesize: == is not part of the target
```

It composes with error handling — `snag` stays outermost, so a failure
propagates out of the pipeline:

```poodle
retrieve read_file_result from "io"
retrieve trim, try_int from "str"

fn read_count(path: str): result[int]:
    let raw: str = path |> read_file_result snag
    fetch raw |> trim |> try_int
```

Only `|` immediately followed by `>` forms the operator, so bitwise `|`
(`12 | 10`) is unaffected.

---

### 4.10 Conditional Expression `sniff` / `else`

`then sniff cond else otherwise` is an expression that evaluates to `then` when
`cond` is true and to `otherwise` otherwise — the expression form of an
if/else:

```poodle
let label: str = "even" sniff n % 2 == 0 else "odd"
bark(100 + (5 sniff n > 5 else 0))     # the branch value is an ordinary operand
```

Both branches are single expressions and **must have the same type**, which is
the type of the whole expression; `cond` must be `bool`. The operator is looser
than every arithmetic/comparison operator, and chains are **right-associative**,
so they read as if/elif/else:

```poodle
let sign: int = 1 sniff n > 0 else (-1 sniff n < 0 else 0)
```

This is distinct from the **statement** form `sniff cond:` … `else:` (§6.1); the
conditional expression appears wherever a value is expected. For multi-statement
branches, use the statement form.

---

## 5. Statements

### 5.1 `bark` — Print

`bark` is the print statement. It accepts a single expression and writes its
string representation followed by a newline to standard output.

```poodle
bark("Hello, world!")
bark(42)
bark(true)
bark(f"x = {x}")
```

`bark` is a built-in, not a user-defined function; it is available everywhere
without an import.

### 5.2 `fetch` — Return

`fetch` returns a value from a function. A bare `fetch` (with no expression)
returns `void`.

```poodle
fn double(n: int): int:
    fetch n * 2

fn greet():
    bark("hi")
    fetch           # void return
```

### 5.3 `sit` — Break

Without a label, `sit` exits the innermost `loop` immediately. `sit name`
targets an enclosing loop labeled `name` (see §6.6).

```poodle
loop i in 0..100:
    sniff i == 5:
        sit         # exits the loop
    bark(i)
```

### 5.4 `stay` — Continue

Without a label, `stay` skips the rest of the current loop body and jumps to
the next iteration. `stay name` targets an enclosing labeled loop.

```poodle
loop i in 0..10:
    sniff i % 2 == 0:
        stay        # skip even numbers
    bark(i)         # prints 1, 3, 5, 7, 9
```

### 5.5 Assignment

Mutable variables are updated with `=`:

```poodle
mut total: int = 0
total = total + 10
```

Compound assignment operators combine an operation with assignment —
`x op= e` is shorthand for `x = x op e`. They are available for every
arithmetic and bitwise operator (and `+=` concatenates strings):

```poodle
mut n: int = 10
n += 5      # 15
n *= 2      # 30
n <<= 1     # 60
n **= 2     # 3600

mut msg: str = "hello"
msg += ", world"
```

The forms are `+=`, `-=`, `*=`, `**=`, `/=`, `%=`, `&=`, `|=`, `^=`, `<<=`,
`>>=`. They work on variables, array/dict elements (`arr[i] += 1`), and breed
fields.

> Because `x op= e` expands to `x = x op e`, the target is evaluated twice. For
> a plain variable this is invisible, but an index target with a side-effecting
> subscript (e.g. `a[next()] += 1`) evaluates the subscript twice, and
> `d[k] += v` requires the key `k` to already exist (it is read before being
> written).

Fields of breed instances can also be assigned directly:

```poodle
paw.value += 1
```

---

## 6. Control Flow

### 6.1 `sniff` / `esniff` / `else`

These correspond to `if` / `elif` / `else`. Each condition is followed by
`:`. The body is an indented block.

```poodle
sniff x > 0:
    bark("positive")
esniff x < 0:
    bark("negative")
else:
    bark("zero")
```

Any number of `esniff` arms are allowed. The `else` arm is optional.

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

### 6.2 `loop` — Range Loop

Iterates over a half-open range with a named variable. `start` and `end` may be
any integer expressions. The optional `step` expression must be a nonzero
`int`; a positive step continues while the variable is below `end`, and a
negative step continues while it is above `end`. Omitting `step` uses `1`.

```poodle
loop i in 0..10:
    bark(i)          # 0 through 9

loop i in 1..n + 1:
    bark(i)          # 1 through n

loop i in 0..7 step 2:
    bark(i)          # 0, 2, 4, 6

loop i in 5..0 step -2:
    bark(i)          # 5, 3, 1
```

A literal zero step is a compile error; a computed step that evaluates to zero
is a runtime error. A step whose sign points away from the end produces no
iterations.

### 6.3 `loop while` — While Loop

Repeats while a boolean condition is true. The keyword `while` is written as
an identifier immediately after `loop`.

```poodle
mut i: int = 0
loop while i < 10:
    bark(i)
    i = i + 1
```

```poodle
# From primes.poodle
mut i: int = 3
loop while i * i <= n:
    sniff n % i == 0:
        fetch false
    i = i + 2
```

### 6.4 `loop` — For-Each Loop

Iterates over the elements of an array or set:

```poodle
let primes: [int] = [2, 3, 5, 7, 11]
loop p in primes:
    bark(p)
```

### 6.5 `loop` — Dict Destructuring Loop

Iterates over a dict's key-value pairs with a two-variable destructuring
pattern:

```poodle
let scores: dict[str, int] = {"alice": 90, "bob": 85}
loop (name, score) in scores:
    bark(f"{name}: {score}")
```

### 6.6 Nested Loops with `sit` and `stay`

Without an argument, `sit` and `stay` affect the **innermost** `loop`. A loop can
instead be labeled by placing its label after `loop`; pass that label to `sit`
or `stay` to target an enclosing loop directly:

```poodle
loop outer i in 0..10:
    loop j in 0..10:
        sniff i * 10 + j == 37:
            sit outer
```

Labels work on range, while, for-each, and destructuring loops, for example
`loop retry while pending:` and `loop rows (key, value) in table:`. A labeled
`stay rows` continues that enclosing loop.

---

## 7. Functions

### 7.1 Syntax

Functions are declared with `fn`. Parameters require type annotations.
Return type follows a second `:` after the parameter list. A function without
a return type annotation is implicitly `void`.

```poodle
fn add(a: int, b: int): int:
    fetch a + b

fn greet(name: str):
    bark(f"Hello, {name}!")
```

### 7.2 Default Parameters

Parameters may have default values (literals only). Parameters with defaults
must be at the end of the parameter list.

```poodle
fn power(base: int, exp: int = 2): int:
    mut result: int = 1
    loop i in 0..exp:
        result = result * base
    fetch result

bark(power(3))      # 9  (exp defaults to 2)
bark(power(3, 3))   # 27
```

Allowed default literal types: `int`, `float`, `str`, `bool` (`true`/`false`).

### 7.3 Named Arguments

At call sites, arguments can be named to improve readability. Named and
positional arguments may be mixed.

```poodle
fn greet_user(first: str, last: str):
    bark(f"{first} {last}")

greet_user(first: "Jane", last: "Doe")
```

### 7.4 Closures and Nested Functions

A function defined inside another function captures variables from the
enclosing scope (including mutable ones). Captured variables are shared: all
inner functions that capture the same variable see mutations.

```poodle
fn counter_demo(): int:
    mut count: int = 0
    fn increment(): int:
        count = count + 1
        fetch count
    bark(increment())   # 1
    bark(increment())   # 2
    bark(increment())   # 3
    fetch count

let final: int = counter_demo()
bark(f"final: {final}")   # final: 3
```

Transitive capture (grandchild accessing grandparent scope) is supported:

```poodle
fn deep_capture(): int:
    let secret: int = 42
    fn middle(): int:
        fn inner(): int:
            fetch secret
        fetch inner()
    fetch middle()
```

### 7.5 First-Class Functions

Functions are first-class values. The type annotation for a function value
is `fn(T1, T2): R`.

```poodle
fn apply(f: fn(int): int, n: int): int:
    fetch f(n)

fn double(x: int): int:
    fetch x * 2

bark(apply(double, 5))    # 10
```

### 7.5a Arrow Lambdas (Anonymous Functions)

An anonymous function is written `fn(params): RetType => expr`, where the body
is a **single expression**. The return type is required, as with named
functions. Lambdas are first-class values — bind them, pass them, return them —
and they capture surrounding variables (closures):

```poodle
let double: fn(int): int = fn(x: int): int => x * 2
bark(double(9))                              # 18

# passed inline to a higher-order function
bark(apply(fn(x: int): int => x + 1, 41))    # 42

# a closure: captures `base` from the enclosing scope
let base: int = 100
let shift: fn(int): int = fn(x: int): int => x + base
bark(shift(5))                               # 105

# returning a lambda (a closure factory)
fn multiplier(factor: int): fn(int): int:
    fetch fn(x: int): int => x * factor
let triple: fn(int): int = multiplier(3)
bark(triple(7))                              # 21
```

A lambda whose body doesn't match its declared return type is a compile error.
For multi-statement function values, use a named nested `fn` (see 7.4). Lambdas
appear only in expression position; a statement beginning with `fn` is a named
definition.

### 7.6 Recursion

Recursive calls work as expected. Mutual recursion is supported at the
top-level scope.

```poodle
fn fib(n: int): int:
    sniff n <= 1:
        fetch n
    fetch fib(n - 1) + fib(n - 2)
```

---

## 8. Breeds (User-Defined Types)

### 8.1 Defining a Breed

`breed Name:` introduces a named struct type. The body lists field
declarations (`name: type`) and method definitions (`trick`).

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
```

Fields do **not** use `let` or `mut`; they are declared as bare `name: type`
lines. The `let`/`mut` prefix inside a breed body is a syntax error.

### 8.2 Construction

Breed instances are created by calling the breed name as a function, passing
fields as **named arguments** in declaration order:

```poodle
let v: Vector2 = Vector2(x: 3, y: 4)
```

### 8.3 `trick` — Methods

Methods are declared with `trick` inside the breed body. An instance trick has
an implicit `paw` (the instance itself); additional parameters are declared
explicitly. Static tricks have no implicit instance (see §8.8).

```poodle
breed Counter:
    value: int
    trick increment(): int:
        paw.value = paw.value + 1
        fetch paw.value
    trick reset():
        paw.value = 0
```

Return type follows a `:` after the parameter list (same as `fn`). A trick
without a return type annotation returns `void`.

### 8.4 `paw` — Self Reference

Inside an instance `trick`, `paw` refers to the current instance. Field access
and mutation use `paw.fieldname`; `paw` is unavailable in a static trick:

```poodle
trick double_value():
    paw.value = paw.value * 2
```

### 8.5 Single Inheritance with `extends`

A breed can inherit from one parent breed using `extends`:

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

The child breed inherits all fields and methods of the parent. Fields from
both parent and child are present on the child's instances.

### 8.6 `override` — Method Override

A child breed method that replaces a parent method must be marked
`override`. Omitting `override` when a parent method of the same name
exists is a type error.

```poodle
breed Employee extends Person:
    override trick speak(): str:
        fetch "Ready."
```

### 8.7 `super` — Parent Method Calls

Inside an `override trick`, `super.method_name(args)` calls the parent's
implementation:

```poodle
breed Derived extends Base:
    extra: int
    override trick describe(): str:
        fetch super.describe() + "-derived"
```

### 8.8 Static Tricks

`static trick` declares a breed-level method, called as `BreedName.method()`
rather than through an instance. Static tricks are inherited, have no `paw`,
and may have parameters and defaults like other tricks.

```poodle
breed Animal:
    static trick kingdom(): str:
        fetch "animal"

bark(Animal.kingdom())
```

A static override is written `override static trick`. It must override a static
parent trick with the same signature; `super.method()` calls the parent static
implementation. Instance tricks likewise cannot override static tricks.

---

## 9. Pattern Matching

### 9.1 `dig` / `bone` Structure

`dig expr:` opens a pattern match on an expression. Each `bone` arm matches
a pattern. Every `dig` block must have a mandatory `else:` arm at the end.

```
dig <expr>:
    bone <pattern>:
        <body>
    ...
    else:
        <body>
```

### 9.2 Value Pattern

Matches when the subject equals a specific literal or one of several
comma-separated literals:

```poodle
let x: int = 2
dig x:
    bone 1:
        bark("one")
    bone 2:
        bark("two")
    bone 3, 4, 5:
        bark("three, four, or five")
    else:
        bark("other")
```

Value patterns support `int`, `float`, `str`, and `bool` literals, as well
as negative integer literals (written as `0 - n`).

### 9.3 Binding Pattern

Matches any value and binds it to a name. An optional `when` guard narrows
the match:

```poodle
let score: int = 87
dig score:
    bone n when n >= 90:
        bark(f"A — got {n}")
    bone n when n >= 80:
        bark(f"B — got {n}")
    bone n when n >= 70:
        bark(f"C — got {n}")
    else:
        bark("below C")
```

Without a `when` guard, the binding arm matches everything (equivalent to a
wildcard that also provides the value):

```poodle
dig x:
    bone 0:
        bark("zero")
    bone n:
        bark(f"nonzero: {n}")
    else:
        bark("never reached")
```

### 9.4 Type Pattern

`bone is Type:` matches when the subject is an instance of `Type`. An
optional `as name` clause binds the matched value to `name` within the body:

```poodle
# type patterns work with breed types and primitive type names
dig value:
    bone is int as n:
        bark(f"integer: {n}")
    bone is str as s:
        bark(f"string: {s}")
    else:
        bark("something else")
```

Supported type names: `int`, `float`, `str`, `bool`, and any user-defined
breed name.

### 9.5 Wildcard Pattern

`bone _:` matches anything without binding a name. Commonly used as a
catch-all arm before `else`:

```poodle
dig code:
    bone 200:
        bark("OK")
    bone 404:
        bark("Not Found")
    bone _:
        bark("Other HTTP code")
    else:
        bark("unreachable if _ matched above")
```

### 9.6 The `else` Arm Is Mandatory

Every `dig` block must end with `else:`. Omitting it is a parse error. The
`else` arm is executed when no `bone` arm matched.

---

## 10. Collections

### 10.1 Arrays `[T]`

**Construction:**

```poodle
let empty:   [int] = []
let numbers: [int] = [1, 2, 3, 4, 5]
let strings: [str] = ["a", "b", "c"]
```

**Indexing** (zero-based):

```poodle
bark(numbers[0])   # 1
bark(numbers[4])   # 5
numbers[0] = 99    # only allowed if numbers is declared with mut
```

**Built-in array methods:**

| Method                         | Description                                          |
|--------------------------------|------------------------------------------------------|
| `arr.length(): int`            | Number of elements                                   |
| `arr.push(val): [T]`           | Append `val`; return the same array                  |
| `arr.pop(): T`                 | Remove and return the last element                   |
| `arr.sort(): [T]`              | Sort in place ascending; return the array            |
| `arr.sort_desc(): [T]`         | Sort in place descending; return the array           |
| `arr.reverse(): [T]`           | Reverse in place; return the array                   |
| `arr.clear(): [T]`             | Remove all elements; return the array                |
| `arr.insert(index, val): [T]`  | Insert at `index`; return the array                  |
| `arr.remove_at(index): T`      | Remove and return the element at `index`             |
| `arr.extend(other): [T]`       | Append another `[T]`; return the array               |
| `arr.join(sep: str): str`      | Concatenate elements as strings with separator       |
| `arr.sum(): int\|float`        | Sum a numeric array                                  |
| `arr.min()` / `arr.max(): T`   | Smallest/largest element of a non-empty array        |
| `arr.index_of(val): int`       | First matching index, or `-1`                        |
| `arr.count(val): int`          | Number of matching elements                          |
| `arr.unique(): [T]`            | New array with duplicates removed                    |
| `arr.enumerate(): [(int, T)]`  | New array of `(index, value)` tuples                 |
| `arr.elements(): [T]`          | Return the array itself                              |

```poodle
mut nums: [int] = [3, 1, 2]
nums.push(4)
bark(nums.length())          # 4
nums.insert(1, 9)
bark(nums.remove_at(2))      # 1

let words: [str] = ["the", "quick", "fox"]
bark(words.join(", "))       # the, quick, fox
```

### 10.2 Dicts `dict[K, V]`

**Construction:**

```poodle
let empty: dict[str, int]   = {}
let scores: dict[str, int]  = {"alice": 90, "bob": 85}
let lookup: dict[int, str]  = {1: "one", 2: "two"}
```

**Indexing:**

```poodle
bark(scores["alice"])     # 90
scores["carol"] = 95      # insert or update (requires mut)
```

**Built-in dict methods:**

| Method                              | Description                                         |
|-------------------------------------|-----------------------------------------------------|
| `d.has(key): bool`                  | True if key is present                              |
| `d.get(key, default): V`            | Value for key, or default if absent                 |
| `d.remove(key)`                     | Delete a key (no-op if absent)                      |
| `d.keys(): [K]`                     | Array of all keys                                   |
| `d.values(): [V]`                   | Array of all values                                 |
| `d.elements(): [(K, V)]`            | Array of (key, value) tuples                        |
| `d.merge(other: dict[K,V]): dict[K,V]` | New dict with all entries from both dicts        |

```poodle
let dist: dict[int, int] = {}
dist[0] = 0
sniff not dist.has(3):
    dist[3] = dist.get(0, 0) + 1
bark(dist.get(3, 0 - 1))     # 1
```

### 10.3 Sets `set[T]`

**Construction:**

An empty set requires the explicit typed constructor `set[T]()`. A non-empty
set can use the brace literal `{val, val, ...}`.

```poodle
mut visited: set[int]  = set[int]()    # empty set
mut members: set[int]  = {1, 2, 3}    # set literal
```

**Built-in set methods:**

| Method                         | Description                           |
|--------------------------------|---------------------------------------|
| `s.add(val)`                   | Add a value (no-op if already present)|
| `s.remove(val)`                | Remove a value (no-op if absent)      |
| `s.has(val): bool`             | True if value is in the set           |
| `s.union(other): set[T]`       | New set containing elements from both |
| `s.intersect(other): set[T]`   | New set with elements in both         |
| `s.diff(other): set[T]`        | New set with elements only in `s`     |

```poodle
mut closed: set[int] = set[int]()
closed.add(5)
closed.add(10)
bark(closed.has(5))       # true
bark(closed.has(3))       # false
closed.remove(5)
bark(closed.has(5))       # false
```

### 10.4 Tuples

Tuples are immutable, heterogeneous, fixed-length sequences. They are
created with parentheses:

```poodle
let point = (3, 4)
let record = (1, "hello", true)
bark(record[1])    # hello
```

**Tuple destructuring:**

```poodle
let (a, b) = (10, "world")
bark(a)    # 10
bark(b)    # world
```

With an explicit type annotation:

```poodle
let (x, y): (int, int) = (3, 4)
```

Tuples are indexed with `[n]` (zero-based). Tuples are not growable and have
no mutation methods.

### 10.5 Matrices `matrix`

Matrices are 2-D grids of `float` values (numeric values are stored and
returned as floats).

**Construction:**

```poodle
let m: matrix = Matrix(rows, cols)     # zero-initialized
let id: matrix = Matrix.identity(3)   # 3x3 identity matrix
let m2: matrix = [[1, 2], [3, 4]]     # from nested array literal
```

**Built-in matrix methods:**

| Method                            | Description                              |
|-----------------------------------|------------------------------------------|
| `m.rows(): int`                   | Number of rows                           |
| `m.cols(): int`                   | Number of columns                        |
| `m.get(r, c): float`              | Value at row `r`, column `c`             |
| `m.set(r, c, val)`                | Set value at row `r`, column `c`         |
| `m.transpose(): matrix`           | New transposed matrix                    |
| `m.dot(other): matrix`            | Matrix multiplication                    |
| `m.trace(): float`                | Sum of diagonal elements (square only)   |
| `m.determinant(): float`          | Determinant (square only)                |

```poodle
let mat: matrix = Matrix(3, 3)
loop r in 0..3:
    loop c in 0..3:
        mat.set(r, c, (r + 1) * (c + 1))
bark(mat.get(1, 2))    # 6.0
```

### 10.6 String Methods

Strings have built-in methods callable with `.`:

| Method                          | Description                                |
|---------------------------------|--------------------------------------------|
| `s.length(): int`               | Number of characters                       |
| `s.contains(sub: str): bool`    | True if `sub` is a substring               |
| `s.slice(start, end): str`      | Sub-string `[start, end)`                  |
| `s.split(sep: str): [str]`      | Split by separator; `""` splits into chars |
| `s.chars(): [str]`              | Array of one-code-point strings            |

```poodle
let s: str = "hello world"
bark(s.length())              # 11
bark(s.contains("world"))     # true
bark(s.slice(0, 5))           # hello
let parts: [str] = s.split(" ")
bark(parts[0])                # hello
bark(parts[1])                # world
bark("hé".chars())            # ["h", "é"]
```

---

## 11. Modules and Imports

### 11.1 `retrieve` Syntax

Use `retrieve NAME from "module"` to import one name from a module. To
import multiple names, separate them with commas:

```poodle
retrieve sqrt from "math"
retrieve sin, cos, PI from "math"
retrieve trim, upper from "str"
retrieve read_file from "io"
```

The module name is a string literal (the path after `from`). Imported names
are callable without a module prefix:

```poodle
retrieve sqrt, PI from "math"

let r: float = sqrt(2.0)
bark(f"sqrt(2) = {r}")
bark(f"PI = {PI}")
```

### 11.2 Available Modules

| Module | Contents                                     |
|--------|----------------------------------------------|
| `math` | Mathematical functions and constants (`PI`, `E`) |
| `str`  | String manipulation functions                |
| `io`   | File I/O functions                           |

---

## 12. Built-in Functions

These are available everywhere without any import:

### `bark(expr)`

Prints `expr` to standard output followed by a newline. Accepts any type.

```poodle
bark("hello")
bark(42)
bark([1, 2, 3])
```

### `input(prompt: str): str`

Prints `prompt` to standard output (without a newline) and reads one line
from standard input, returning it as a `str`.

```poodle
let name: str = input("Enter your name: ")
bark(f"Hello, {name}!")
```

---

## 13. Standard Library

### 13.1 `math` Module

Import individual functions:

```poodle
retrieve abs, sqrt, sin, cos, PI from "math"
```

| Function / Constant           | Description                                   |
|-------------------------------|-----------------------------------------------|
| `abs(x: int|float): int|float`| Absolute value; preserves `int` type for `int` input |
| `min(a, b): int|float`        | Smaller of two numbers                        |
| `max(a, b): int|float`        | Larger of two numbers                         |
| `clamp(val, lo, hi): int|float` | Clamp `val` to `[lo, hi]`                   |
| `pow(base, exp): float`       | `base` raised to `exp`                        |
| `sqrt(x: int|float): float`   | Square root (error if `x < 0`)                |
| `floor(x: int|float): int`    | Floor to integer                              |
| `ceil(x: int|float): int`     | Ceiling to integer                            |
| `sin(x): float`               | Sine (radians)                                |
| `cos(x): float`               | Cosine (radians)                              |
| `tan(x): float`               | Tangent (radians)                             |
| `random(): float`             | Pseudo-random float in `[0, 1)`               |
| `PI`                          | Constant 3.14159265358979... (float)          |
| `E`                           | Constant 2.71828182845904... (float)          |

```poodle
retrieve sqrt, pow, floor, PI from "math"

bark(sqrt(16.0))    # 4.0
bark(pow(2.0, 10.0))# 1024.0
bark(floor(3.7))    # 3
bark(PI)            # 3.141592653589793
```

### 13.2 `str` Module

Import individual functions:

```poodle
retrieve trim, upper, lower, replace from "str"
```

| Function                              | Description                                           |
|---------------------------------------|-------------------------------------------------------|
| `trim(s: str): str`                   | Remove leading and trailing whitespace                |
| `upper(s: str): str`                  | Convert to upper case                                 |
| `lower(s: str): str`                  | Convert to lower case                                 |
| `contains(s: str, sub: str): bool`    | True if `sub` is in `s`                               |
| `starts_with(s: str, prefix: str): bool` | True if `s` starts with `prefix`                   |
| `ends_with(s: str, suffix: str): bool`   | True if `s` ends with `suffix`                     |
| `replace(s: str, old: str, new: str): str` | Replace all occurrences of `old` with `new`      |
| `repeat(s: str, n: int): str`         | Concatenate `s` with itself `n` times                 |
| `to_int(s: str): int`                 | Parse `s` as a decimal integer (runtime error on fail) |
| `to_float(s: str): float`             | Parse `s` as a float (runtime error on fail)           |
| `is_numeric(s: str): bool`            | True if `s` is parseable as a number                  |
| `pad_left(s: str, width: int, pad: str): str`  | Left-pad `s` to `width` using `pad[0]`    |
| `pad_right(s: str, width: int, pad: str): str` | Right-pad `s` to `width` using `pad[0]`   |

```poodle
retrieve trim, upper, replace, pad_left from "str"

bark(trim("  hello  "))          # hello
bark(upper("pepper"))            # PEPPER
bark(replace("foo bar", "bar", "baz")) # foo baz
bark(pad_left("5", 3, "0"))      # 005
```

### 13.3 `io` Module

Import individual functions:

```poodle
retrieve read_file, write_file from "io"
retrieve open, read, write, close, read_line from "io"
```

**Convenience functions (no handle):**

| Function                              | Description                              |
|---------------------------------------|------------------------------------------|
| `read_file(path: str): str`           | Read entire file as a string             |
| `write_file(path: str, content: str): bool` | Write string to file; returns `true` on success |

**Handle-based I/O:**

| Function                              | Description                              |
|---------------------------------------|------------------------------------------|
| `open(path: str, mode: str): int`     | Open file; returns an integer handle     |
| `read(handle: int): str`              | Read all remaining content from handle   |
| `read_line(handle: int): str`         | Read one line from handle                |
| `write(handle: int, content: str): bool` | Write string to handle                |
| `close(handle: int): bool`            | Close file and release handle            |

Mode strings follow C `fopen` conventions: `"r"`, `"w"`, `"a"`, `"rb"`,
etc.

> **Note:** The IO module uses a static table of 64 file handles. Always
> call `close()` when done; handles are not released automatically on error
> or program exit. Handles are process-global.

```poodle
retrieve read_file, write_file from "io"

write_file("out.txt", "Hello from Pepper!\n")
let content: str = read_file("out.txt")
bark(content)
```

---

## 14. The REPL

Run the Pepper REPL by invoking `pepper` with no arguments:

```
build/pepper
```

### 14.1 Expression Auto-Display

Any expression typed at the prompt is evaluated and displayed with a `=>`
prefix:

```
=> 2 + 2
=> 4
=> "hello".length()
=> 5
```

### 14.2 Persistent State

Variables, functions, breeds, and enums defined in one input persist to all
subsequent inputs in the same session:

```
=> let x: int = 42
=> x * 2
=> 84
```

### 14.3 Type Checking

The REPL performs the same static type checking as script mode. A type error
is reported with a source caret and does not end the session:

```
=> let y: int = "not an int"
error: type error: expected int, got str
 --> line 1, column 15
```

### 14.4 Error Recovery

A runtime error (e.g., out-of-bounds access) prints a diagnostic but does
not terminate the REPL. The session continues from the state before the
failed input.

### 14.5 Module Imports in the REPL

`retrieve` works in the REPL. Imported names persist for the rest of the
session:

```
=> retrieve sqrt from "math"
=> sqrt(16.0)
=> 4.0
```

### 14.6 Continuation Input

The `...>` prompt appears after a block-opening colon, an unclosed `(`, `[`, or
`{`, an open triple-quoted string, or an open `#| ... |#` block comment. The
scan ignores delimiters and colons inside strings and comments. Enter an empty
line to finish a colon-opened block once all other structures are balanced.

### 14.7 Exiting

Press `Ctrl-D` (EOF) or `Ctrl-C` to exit the REPL. It prints `Goodbye!` on exit.

---

## 15. CLI Reference

```
pepper [file.poodle] [--disassemble] [--debug]
pepper run <file>   [--disassemble] [--debug]
pepper check <file>
pepper              (REPL)
pepper --version
pepper --help
```

| Invocation                  | Effect                                          |
|-----------------------------|-------------------------------------------------|
| `pepper file.poodle`        | Compile and run `file.poodle`                   |
| `pepper run file.poodle`    | Same as above (explicit subcommand)             |
| `pepper check file.poodle`  | Parse and type-check only; do not execute       |
| `pepper`                    | Launch the interactive REPL                     |
| `pepper --disassemble`      | Print bytecode disassembly before running       |
| `pepper --debug`            | Trace each VM instruction during execution      |
| `pepper --version`          | Print version and exit                          |
| `pepper --help`             | Print usage and exit                            |

**Exit codes:**
- `0` — success
- `1` — runtime error
- `2` — parse or type error

---

## 16. Error Handling

Pepper makes fallibility explicit in the type system. There are no exceptions
and no `null`; a function that can fail returns a value that *encodes* the
failure, and the type checker forces the caller to handle it.

### 16.1 `result[T]` and `maybe[T]`

| Type | Success / present | Failure / absent |
|---|---|---|
| `result[T]` | `ok(value: T)` | `err(message: str)` |
| `maybe[T]`  | `something(value: T)` | `nothing` |

The error payload of a `result[T]` is always a `str`. `result` and `maybe` are
**contextual** type names — they are recognized only in `result[T]` / `maybe[T]`
annotation position, so they stay usable as ordinary identifiers everywhere else
(`mut result: [int] = []` is still valid).

```poodle
let r: result[int] = ok(42)
let e: result[int] = err("number expected")
let s: maybe[str]  = something("hi")
let n: maybe[str]  = nothing          # the surrounding maybe[T] supplies T
```

`ok`/`something` infer `T` from the declared type or from their argument;
`err`/`nothing` need a surrounding `result[T]`/`maybe[T]` (a `let` annotation, a
function return type, or a `fetch`) because their payload alone cannot determine
`T`.

### 16.2 Destructuring with `dig`

A `dig` over a `result[T]` must provide both a `bone ok(binding)` and a
`bone err(binding)` arm; over a `maybe[T]`, both `bone something(binding)` and
`bone nothing`. The binding takes the precise payload type (`T`, or `str` for
`err`). The `else` arm is still required.

```poodle
dig divide(10, 2):
    bone ok(q):
        bark(f"quotient: {q}")
    bone err(message):
        bark(f"error: {message}")
    else:
        bark("unreachable")
```

### 16.3 `snag` — propagate a failure

`expr snag` unwraps an `ok` result to its value, or — if the result is `err` —
returns it from the enclosing function immediately, exactly like an early
`fetch`. It is a postfix operator at call precedence, and may appear **only**
inside a function whose return type is `result[T]`.

```poodle
retrieve read_file_result from "io"
retrieve trim, try_float from "str"

fn read_temp(path: str): result[float]:
    let raw: str = read_file_result(path) snag   # propagate read failure
    fetch try_float(trim(raw))                   # return the parse result
```

### 16.4 `or else` — unwrap a `maybe` with a fallback

`maybe_expr or else default` evaluates to the contained value when present, or to
`default` (which must be a `T`) when `nothing`.

```poodle
let scores: dict[str, int] = {"ada": 10}
let n: int = scores.find("carol") or else 0         # 0 when absent
```

### 16.5 Safe standard-library variants

The fallible parsing and IO functions have companions that return a `result`
instead of raising a runtime error (the originals are unchanged):

| Original (raises) | Safe variant | Returns |
|---|---|---|
| `str.to_int` | `str.try_int` | `result[int]` |
| `str.to_float` | `str.try_float` | `result[float]` |
| `io.read_file` | `io.read_file_result` | `result[str]` |
| `io.write_file` | `io.write_file_result` | `result[bool]` |

See [`examples/error_handling.poodle`](../examples/error_handling.poodle) for a
complete, runnable walkthrough.

---

## Appendix A: Keyword Quick Reference

| Pepper keyword | Meaning                  |
|----------------|--------------------------|
| `bark`         | print                    |
| `fetch`        | return                   |
| `sniff`        | if                       |
| `esniff`       | elif                     |
| `else`         | else                     |
| `loop`         | for / while              |
| `sit`          | break                    |
| `stay`         | continue                 |
| `fn`           | function                 |
| `breed`        | class / struct           |
| `enum`         | enum declaration         |
| `trick`        | method                   |
| `paw`          | self                     |
| `extends`      | inherit from             |
| `override`     | mark method as override  |
| `super`        | parent method call       |
| `retrieve`     | import                   |
| `from`         | module path (with retrieve) |
| `dig`          | pattern match subject    |
| `bone`         | pattern match arm        |
| `let`          | immutable binding        |
| `mut`          | mutable binding          |
| `true`         | boolean true             |
| `false`        | boolean false            |
| `in`           | loop iteration (`loop x in ...`) |
| `and`          | logical and              |
| `or`           | logical or (`or else` unwraps a `maybe`) |
| `not`          | logical not              |
| `ok`           | `result` success constructor |
| `err`          | `result` failure constructor |
| `something`    | `maybe` present constructor |
| `nothing`      | `maybe` absent value     |
| `snag`         | propagate an `err` result |

Contextual (not reserved — usable as identifiers): `result`, `maybe` (type
names), `is`, `as`, `when` (in `dig`/`bone`), and `while`, `step`, `static` in
their loop or breed contexts.

---

## Appendix B: Type Annotation Syntax

```
type ::= "int" | "float" | "str" | "bool" | "matrix"
       | "[" type "]"                          # array
       | "dict" "[" type "," type "]"          # dict
       | "set" "[" type "]"                    # set
       | "(" type ("," type)+ ")"              # tuple (>= 2 elements)
       | "fn" "(" [type ("," type)*] ")" ":" type  # function type
       | "result" "[" type "]"                 # result (success T, failure str)
       | "maybe" "[" type "]"                  # maybe (present T, or nothing)
       | IDENTIFIER                             # breed or enum name
```

---

## Appendix C: Build and Run

**Prerequisites:** C17 compiler (clang >= 14 or GCC >= 11), CMake >= 3.20,
Ninja (recommended).

```sh
# Release build (recommended for macOS)
cmake -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-rel

# Run a program
build-rel/pepper examples/fizzbuzz.poodle

# Type-check only
build-rel/pepper check examples/sorting.poodle
```

> **macOS caveat:** On macOS 15 / AppleClang 17, Debug builds include
> AddressSanitizer which deadlocks at startup due to a dyld shared cache
> incompatibility. This is a toolchain issue, not a Pepper bug. Use a Release
> build for local macOS development; use a Linux toolchain to run sanitizers.
