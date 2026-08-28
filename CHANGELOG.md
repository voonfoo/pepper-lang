# Changelog

All notable changes to Pepper are documented in this file.

Format follows [Keep a Changelog](https://keepachangelog.com/en/1.0.0/).
Version numbers follow [Semantic Versioning](https://semver.org/).

---

## [Unreleased]

### Added — Self-hosting Phase 0 gates

- `assert(cond)` built-in aborts with a full diagnostic (source location,
  caret span) when the condition is false or not a bool; compiles to a
  dedicated `OP_ASSERT` so failures report like ordinary runtime errors.
- `str` module gains code-point helpers for tooling and lexers:
  `chr(cp)`, `ord_at(s, i)`, `is_alpha(cp)`, `is_digit(cp)`,
  `is_ident_start(cp)`, `is_ident_char(cp)` (ASCII semantics, documented).
- New `bytes` type: fixed-length mutable byte buffer with LE integer/float
  accessors (`get_u16/u32/u64/i64/f64`, matching setters), `from_array`,
  `to_array`, `slice`, `concat`, equality, and hashing — the serialization
  substrate for self-hosted bytecode I/O.

### Release highlights

- Typed enums and static breed tricks add concise type-level APIs.
- Stepped/descending ranges, labeled loops, exponentiation, and nested block
  comments expand the core language without changing its indentation model.
- Result constructors are now `ok`/`err`; collections and strings gain practical
  mutation, ordering, and character helpers.

### Added — Enums and static tricks

- `enum Name:` declares a distinct integer-backed type. Variants auto-increment
  from zero, may set explicit integer values, compare by enum type, and are
  hashable for use in dictionaries and sets.
- `static trick` declares a method called on the breed type rather than an
  instance. Static tricks support defaults, inheritance, `override`, and
  `super`, while instance-only `paw` remains unavailable in static code.

### Added — Control flow, operators, and comments

- Range loops accept a non-zero integer step (`loop i in 10..0 step -2:`),
  enabling descending and strided iteration.
- Loops may be labeled (`loop outer i in ...:`), and `sit outer` / `stay outer`
  target an enclosing loop directly.
- `**` adds right-associative exponentiation and `**=` its compound-assignment
  form. Exponentiation binds more tightly than unary negation.
- Strings support lexical `<`, `<=`, `>`, and `>=` comparisons.
- Nestable block comments use `#| ... |#` and may span lines; `#` line comments
  are unchanged.

### Added — Collection and string methods

- Arrays gain `sort_desc()`, `insert(index, value)`, `remove_at(index)`,
  `extend(values)`, and `clear()`.
- `str.chars()` returns one string per Unicode code point.

### Changed — Result constructors and REPL

- `result[T]` now uses `ok(value)` and `err(message)` constructors and matching
  `bone ok(value)` / `bone err(message)` arms. The previous constructor names
  are ordinary identifiers rather than keywords.
- The REPL detects incomplete groups, suites, triple-quoted strings, and nested
  block comments for multiline input, while failed entries roll back function,
  breed, enum, and default-argument metadata atomically.
- Constant arithmetic is folded during bytecode compilation when evaluation is
  safe; invalid operations keep their existing runtime diagnostics.

### Added — Dict method `items`

- `d.items()` returns `[(K, V)]`, the dictionary's key/value pairs, so you can
  iterate both at once: `loop pair in d.items():` then `pair[0]`/`pair[1]`.

### Added — Array method `enumerate`

- `arr.enumerate()` returns `[(int, T)]`, pairing each element with its index, so
  you can iterate with both: `loop p in arr.enumerate():` then `p[0]`/`p[1]`.

### Added — Conditional expression

- `then sniff cond else otherwise` is an expression that evaluates to `then`
  when `cond` is true and `otherwise` when it is false (i.e. "then if cond else
  otherwise"). Both branches are single expressions and must have the same type;
  the condition must be `bool`. Chains are right-associative
  (`a sniff c1 else b sniff c2 else d`), so they read as if/elif/else. The
  statement form of `sniff` (`sniff cond:` … `else:`) is unchanged.

### Added — String methods `count`, `reverse`, `char_at`

- `s.count(sub)` returns the number of non-overlapping occurrences of `sub`.
  `s.reverse()` reverses `s` by Unicode code point (multi-byte characters stay
  intact). `s.char_at(i)` returns the `i`-th code point as a one-character string
  (runtime error if out of range).

### Added — Array methods `count` and `unique`

- `arr.count(x)` returns the number of elements equal to `x` (its argument must
  match the element type). `arr.unique()` returns a new array with duplicates
  removed, preserving first-seen order.

### Added — Arrow lambdas (anonymous functions)

- `fn(params): RetType => expr` is an anonymous function whose body is a single
  expression. Lambdas are first-class values — bind them, pass them to
  higher-order functions, and return them — and they capture surrounding
  variables (closures), reusing the existing closure/`OP_CLOSURE` machinery.
  Example: `examples/lambdas.poodle`.

### Added — Math module functions

- `math.gcd(a, b)`, `math.lcm(a, b)`, `math.factorial(n)` (int-typed, with
  overflow/domain guards), and `math.hypot(x, y)` (Euclidean distance). The
  integer functions reject `float` arguments at compile time, while the existing
  numeric functions continue to accept `int` or `float`.

### Added — "Did you mean?" diagnostics

- When an identifier (variable, function, or assignment target) is undefined, the
  type error now suggests the closest defined name by edit distance, e.g.
  `undefined variable 'cont' -- did you mean 'count'?`. Suggestions appear only
  for genuinely close names (within ~1/3 of the name's length) and are computed
  with a bounded Levenshtein distance over the in-scope variables and functions.

### Added — Pipe Operator

- **`|>`** threads a value into the next call as its first positional argument:
  `x |> f(a)` means `f(x, a)`, `x |> obj.m(a)` means `obj.m(x, a)` (the receiver
  is unchanged), and chains (`a |> f |> g`) are left-associative and read
  top-to-bottom. The right side must be a function call or a name. It desugars to
  an ordinary call in the parser, so it inherits all call semantics, and it
  composes with error handling (`path |> read_file_result snag |> try_int snag`).
  Bitwise `|` is unaffected. Example: `examples/pipeline.poodle`.

### Added — Error Handling

Value-based error handling with two first-class types and no exceptions:

- **`result[T]`** — `ok(value: T)` or `err(message: str)`; **`maybe[T]`** —
  `something(value: T)` or `nothing`. Both are parameterized types with full
  type-checker support (inference from declaration hints, REPL persistence).
- **`snag`** — a postfix operator that unwraps an `ok` result or propagates an
  `err` one to the caller (reusing the return path), valid only inside a
  `result[T]`-returning function.
- **`or else`** — unwraps a `maybe` with a fallback value.
- **`dig`/`bone`** gains exhaustive `bone ok(n)`/`bone err(m)` and
  `bone something(v)`/`bone nothing` arms, each binding the payload at its
  precise type.
- The type names `result` and `maybe` are *contextual* (recognized only in
  type position), so existing programs using them as identifiers are unaffected.
- Safe standard-library variants that return a `result` instead of raising:
  `str.try_int`, `str.try_float`, `io.read_file_result`, `io.write_file_result`.
- New `ok`, `err`, `something`, `nothing`, `snag` keywords; example program
  `examples/error_handling.poodle`.

### Fixed — Correctness Hardening

A batch of correctness fixes landed after v1.2, tightening the compiler,
parser, VM, and type checker against edge cases found during review.

**Integer literal parsing**
- `0b` and `0x` prefixes are now parsed with the correct explicit base.
  Previously `strtoll` with base 0 silently read `0b1010` as `0` and
  treated leading-zero decimals (e.g. `0755`) as octal. Out-of-range
  and malformed literals now produce a compile-time error.
- The constant pool deduplicates repeated names and literals, keeping
  single-byte constant operands clear of the 256-slot limit.

**Overflow guards in arithmetic, matrix, and string operations**
- Integer division (`/`, `%`) now rejects `INT64_MIN / -1`, which was
  `SIGFPE` on x86 and undefined behavior on ARM.
- The range-loop counter no longer overflows silently at `INT64_MAX`;
  an oversize step now raises a clean runtime error.
- Matrix construction validates `rows * cols` in 64-bit arithmetic
  with a size cap; an oversized allocation is a clean error rather
  than heap corruption.
- `str.repeat` and `str.replace` guard against 32-bit overflow
  producing an undersized `malloc`.

**Parser forward-progress and recursion limits**
- A breed body that begins with `let` or `mut` (a valid variable-binding
  keyword, not a field declaration) no longer spins an infinite loop
  causing an out-of-memory crash with no diagnostic; it now reports
  a clear error and recovers.
- Expression and type-annotation parsing are bounded by a nesting-depth
  limit; pathological input emits a clean error instead of overflowing
  the C call stack.

**f-string error handling**
- Sub-parse errors inside `f"...{expr}..."` interpolations are
  now propagated instead of silently dropped.
- Empty `{}` and `}}` (literal brace escape) are handled correctly;
  leftover tokens after an interpolation are rejected with a diagnostic.

**Type-checker subtyping and stdlib signature fixes**
- `fetch` (return) and breed field assignment now accept a subtype where
  a supertype is declared — consistent with construction semantics.
- `==` and `!=` on `dict`, `set`, and tuples require matching element
  types, not merely the same collection kind.
- `type_name_full()` rotates a ring of buffers so `expected X, got Y`
  diagnostics no longer print the same type string twice for compound types.
- Stdlib return types corrected: `floor` and `ceil` return `int`;
  `write_file`, `write`, and `close` return `bool`.
- Math functions (`abs`, `min`, `max`, `pow`, `sqrt`, `floor`, `ceil`,
  `sin`, `cos`, `tan`, `clamp`) now accept both `int` and `float`
  arguments in file mode as well as in the REPL.

**Breed method inheritance**
- `register_breed` no longer mutates the `functions` table while
  iterating it; a mid-scan rehash could previously skip ancestor
  methods silently. Inherited methods are now collected first, then
  inserted.

### Added

**Language**
- Bitwise operators on `int` values: `&`, `|`, `^`, `~` (unary), `<<`, `>>`.
  They bind tighter than comparison (so `a & b == c` parses as `(a & b) == c`),
  shift amounts must be in `0..63`, and `>>` is arithmetic (sign-preserving).
- Exponent notation in float literals: `1e10`, `1.5e-3`, `2E+8`.
- Whole-valued floats print with a trailing `.0` (e.g. `3.0`, not `3`),
  keeping `int` and `float` output distinct.

**Standard library**
- New math functions: `round`, `sign`, `exp`, `log`, `log2`, `log10`,
  `asin`, `acos`, `atan`, `atan2` (with domain guards).
- Array methods: `sort()` (ascending, in place), `reverse()`, `sum()`,
  `min()`, `max()`.
- String method: `find(sub)` returning the first code-point index, or `-1`.
- New `os` module: `args()`, `getenv(name)`, `exit(code)`, `clock()`.

**Tooling**
- `pepper --version` reports the version string injected from the CMake
  project version.
- `pepper check <file>` parses and type-checks a file without executing
  it — useful for CI and editor integrations.
- A CMake `install` target places the `pepper` binary in `<prefix>/bin`,
  a `PEPPER_ENABLE_SANITIZERS` option, and `CMakePresets.json`.
- A TextMate grammar and VS Code extension for `.poodle` syntax highlighting
  (`editors/`).
- macOS memory-safety checking via Guard Malloc (`scripts/memcheck-macos.sh`)
  and a CI job, since AppleClang's AddressSanitizer deadlocks on macOS 15.
- CI now also builds and tests the Release configuration and runs the
  example programs, with per-test timeouts.

---

## [1.2.0] — 2026-03-02 — REPL Completeness

This release makes the REPL a first-class execution environment: persistent
cross-input state, compile-time type checking, and atomic error recovery.

### Added

**Cross-input state persistence**
- Variables, functions, and breeds defined in one REPL input are
  available in all subsequent inputs. The VM now maintains a persistent
  globals table (using `OP_DEFINE_GLOBAL` / `OP_GET_GLOBAL` /
  `OP_SET_GLOBAL`) across calls.
- Module imports via `retrieve` persist across inputs — import once,
  use the names in every subsequent entry.

**Persistent type checking**
- The type checker now maintains a long-lived `CheckerState` across
  REPL inputs. Variables, functions, and breeds defined in earlier
  inputs are fully visible to the type checker for later inputs.
- Type errors in the REPL are reported with the same caret-pointing
  diagnostic quality as script mode (using `<repl>` as the filename).
- Function call signatures, breed field accesses, and trick calls are
  all validated against previously defined types.

**Atomic error recovery**
- A failed input — whether a compile-time type error or a runtime
  error — leaves the REPL state unchanged. The VM globals, compiler
  globals, and checker state are all snapshotted before execution and
  rolled back on failure.
- The snapshot is taken after a successful compile but before
  `vm_interpret()`, keeping the rollback window as narrow as possible.

**Script parity**
- All language features work identically in REPL and script mode:
  f-strings, pattern matching, breed instantiation, closures, and
  module imports all behave the same way interactively.
- Error message format and quality match script mode exactly.

### Developer Notes

- Default-parameter AST nodes are deep-copied when registering
  function defaults so they survive arena destruction between REPL
  inputs.
- The `compile_repl_persistent()` entry point is separate from
  `compile()` for zero-risk backward compatibility with script mode.

---

## [1.1.0] — 2026-02-26 — Language Completeness

Rich data structures, breed inheritance, and pattern matching.

### Added

**Dictionaries and sets**

```poodle
let scores: dict[str, int] = {"alice": 95, "bob": 87}
bark(scores.get("alice"))   # 95
bark(scores.has("carol"))   # false

let seen: set[int] = {1, 2, 3}
seen.add(4)
bark(seen.has(2))           # true
```

Methods: `dict` — `has`, `get`, `remove`, `keys`, `values`, `elements`,
`merge`. `set` — `add`, `remove`, `has`, `union`, `intersect`, `diff`.

**Tuples**

Immutable, heterogeneous, fixed-size sequences. Hashable, so they can
be used as dict keys. Support destructuring assignment.

```poodle
let point: (int, int) = (3, 4)
let (x, y) = point
bark(f"x={x} y={y}")       # x=3 y=4
```

**Matrices**

2D numeric arrays with arithmetic operators, transpose, dot product,
determinant, and a range of convenience constructors.

```poodle
let a: Matrix = [[1.0, 2.0], [3.0, 4.0]]
let b: Matrix = a.transpose()
bark(a.determinant())       # -2
```

Methods: `rows`, `cols`, `get`, `set`, `transpose`, `dot`, `trace`,
`determinant`. Arithmetic operators (`+`, `-`, `*`) apply element-wise.

**Default parameters**

Functions may declare trailing parameters with default values. Call sites
may omit them or supply them by name.

```poodle
fn greet(name: str, greeting: str = "Hello"): str:
    fetch f"{greeting}, {name}!"

bark(greet("world"))              # Hello, world!
bark(greet("world", "Hi"))        # Hi, world!
```

**Breed single inheritance**

```poodle
breed Animal:
    name: str
    trick speak(): str:
        fetch f"..."

breed Dog extends Animal:
    override trick speak(): str:
        fetch f"Woof! I am {paw.name}"

let d: Dog = Dog(name: "Rex")
bark(d.speak())             # Woof! I am Rex
```

- Fields are inherited; child constructor accepts all ancestor fields.
- `override trick` marks an overriding method explicitly.
- `super.method()` calls the parent implementation.
- Dispatch uses copy-down (zero runtime overhead).

**Pattern matching**

```poodle
let n: int = 15
dig n:
    bone 1:
        bark("one")
    bone n when n > 10:
        bark(f"big: {n}")
    else:
        bark("other")
# big: 15
```

Arm forms: value match (`bone 1:`), binding with guard
(`bone n when cond:`), type match (`bone is TypeName as binding:`),
wildcard (`bone _:`). The `else:` arm is required.

### Developer Notes

- Value hashing uses SplitMix64 (integers, floats) and FNV-1a (strings)
  via a shared `ValueTable` with open addressing.
- `retain`/`release` lifecycle functions manage element ownership across
  all collection types uniformly.
- Cascading-jump compilation for `dig`/`bone` reuses the same model as
  `sniff`/`esniff`.
- Matrix elements are stored as a flat `double*` array — no ref-counting
  overhead for numeric data.

---

## [1.0.0] — 2026-02-26 — MVP

Full compilation pipeline, core language, standard library, and interactive REPL.

### Added

**Compilation pipeline**

A complete pipeline from source text to execution:
lexer → parser → static type checker → bytecode compiler → stack-based VM.

- Indentation-aware lexer with INDENT/DEDENT token injection (Python-style).
- Recursive descent parser producing a typed AST.
- Static type checker with a poison-type strategy for error recovery and
  multi-error reporting; hierarchical symbol tables track scopes.
- Bytecode compiler emitting a flat instruction stream per function.
- Stack-based VM executing the bytecode; tagged-union `Value` type.
- Cross-platform build (Windows, Linux, macOS) via CMake + Ninja.

**Core language**

```poodle
# Variables — let (immutable), mut (mutable)
let answer: int = 42
mut counter: int = 0

# Functions with closures
fn make_adder(n: int): fn(int): int:
    fn adder(x: int): int:
        fetch x + n
    fetch adder

let add5 = make_adder(5)
bark(add5(3))               # 8

# Conditionals
sniff counter > 0:
    bark("positive")
esniff counter == 0:
    bark("zero")
else:
    bark("negative")

# Range loop and while loop
loop i in 1..6:
    bark(i)                 # 1 2 3 4 5

loop while counter < 3:
    counter = counter + 1

# For-each over an array
let names: [str] = ["alice", "bob"]
loop name in names:
    bark(name)

# sit (break), stay (continue)
loop i in 0..10:
    sniff i == 5:
        sit
```

**Dog-themed keyword set**

| Keyword | Meaning |
|---------|---------|
| `bark` | print |
| `retrieve` | import |
| `fetch` | return |
| `sit` | break |
| `stay` | continue |
| `loop` | for / while loop |
| `sniff` | if |
| `esniff` | elif |
| `else` | else |
| `fn` | function |
| `breed` | class / struct |
| `trick` | method |
| `paw` | self |
| `dig` | pattern match subject |
| `bone` | pattern match arm |
| `let` | immutable binding |
| `mut` | mutable binding |

Boolean literals are `true` and `false`. Type names (`int`, `float`,
`str`, `bool`) and operators (`and`, `or`, `not`, `+`, `-`, `*`, `/`,
`%`, `==`, `!=`, `<`, `>`, `<=`, `>=`) are conventional.

**Typed arrays and strings**

```poodle
let nums: [int] = [1, 2, 3]
nums.push(4)
bark(nums.length())         # 4
bark(nums.contains(2))      # true

let s: str = "hello"
bark(s.upper())             # HELLO
```

Array methods: `push`, `pop`, `join`, `length`, `contains`, `slice`, `split`.

**Breed types (structs with methods)**

```poodle
breed Point:
    x: int
    y: int
    trick distance_sq(other: Point): int:
        let dx: int = paw.x - other.x
        let dy: int = paw.y - other.y
        fetch dx * dx + dy * dy

let p: Point = Point(x: 0, y: 0)
let q: Point = Point(x: 3, y: 4)
bark(p.distance_sq(q))      # 25
```

**f-strings**

```poodle
let name: str = "Pepper"
let ver: int = 1
bark(f"Welcome to {name} v{ver}!")
```

**Module system**

```poodle
retrieve sqrt from "math"
retrieve PI from "math"
bark(sqrt(PI))
```

Syntax: `retrieve <name> from "<module>"`. Multiple names in one line:
`retrieve abs, min, max from "math"`. Circular imports are detected
and rejected at compile time. Modules are cached: each file executes
at most once per run.

**Standard library**

All functions are imported via `retrieve name from "module"`.

*math* module: `abs`, `min`, `max`, `pow`, `sqrt`, `floor`, `ceil`,
`sin`, `cos`, `tan`, `clamp`, `random`; constants `PI` and `E`.

*str* module: `trim`, `upper`, `lower`, `contains`, `starts_with`,
`ends_with`, `replace`, `repeat`, `to_int`, `to_float`, `is_numeric`,
`pad_left`, `pad_right`.

*io* module: `read_file`, `write_file`, `open`, `read`, `write`,
`close`, `read_line`.

Built-in functions (no import needed): `bark(expr)`, `input(prompt: str)`.

**Interactive REPL**

Run `build/pepper` with no arguments to start the interactive REPL.
The REPL uses [linenoise](https://github.com/antirez/linenoise) for
line editing with up/down history and tab completion for keywords.
Expressions auto-display their value prefixed with `=>`.

**CLI flags**

```
pepper [file.poodle]       run a script
pepper                     interactive REPL
pepper run <file>          explicit run subcommand
pepper check <file>        type-check only, no execution
pepper --disassemble       print bytecode after compiling
pepper --debug             trace VM execution
pepper --version           show version
pepper --help              show usage
```

### Build

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
build/pepper examples/hello.poodle
```

> **macOS 15 / AppleClang 17 note:** The Debug build enables
> AddressSanitizer, which deadlocks at startup on that toolchain due to
> a dyld shared cache incompatibility. This is a toolchain issue, not a
> Pepper bug. Use the Release build for local development on macOS.
> For sanitizer coverage, use a Linux toolchain.

---

[Unreleased]: https://github.com/voonfoo/pepper-lang/compare/v1.2.0...HEAD
[1.2.0]: https://github.com/voonfoo/pepper-lang/compare/v1.1.0...v1.2.0
[1.1.0]: https://github.com/voonfoo/pepper-lang/compare/v1.0.0...v1.1.0
[1.0.0]: https://github.com/voonfoo/pepper-lang/releases/tag/v1.0.0
