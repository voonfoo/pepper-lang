# Future Directions: Ideas From Across the Language Landscape

The documents in this folder address the obvious gaps in Pepper — bugs, missing error handling, missing lambdas, missing enums, documentation, and tooling. This document goes further: it surveys how other languages solve hard problems and asks what Pepper could learn, then filters each idea through Pepper's design identity (selective dog theming, explicit static typing, simple ref-counted stack VM, single-threaded, educational clarity). Not every idea here will ship. The goal is a concrete, honest catalogue of well-grounded possibilities — specific enough to debate, sketched enough to estimate — so future contributors can evaluate them against the language's evolving priorities rather than starting from scratch. Ideas are organized by theme, each with a clear "why it fits" argument and an honest assessment of complexity.

---

## Prioritized Summary Table

| Idea | Inspired By | Effort | Priority |
|------|-------------|--------|----------|
| `result[T]` + `snag` propagation operator | Rust `Result<T,E>` + `?`, Zig error unions | Large | **High** |
| `maybe[T]` built-in optional type | Swift `Optional`, Kotlin `?.`, Rust `Option<T>` | Medium | **High** |
| Tagged variants via `scent` + exhaustive `dig/bone` | Rust enums, OCaml/Haskell ADTs, Swift enums | Medium | **High** |
| Array comprehension literals | Python list comprehensions, Haskell list comprehensions | Medium | **High** |
| Pipe operator `\|>` | Elixir `\|>`, F# pipeline, Hack | Small | **High** |
| Labeled `sit`/`stay` for nested loops | Rust labeled loops, Java labeled break/continue | Small | **High** |
| `if`-as-expression (`sniff`-expression) | Kotlin, Rust, OCaml if-as-expression | Small | **High** |
| `did you mean?` identifier diagnostics | Rust compiler, Elm, Clang typo correction | Small | **High** |
| `##` doc-comment convention + `pepper docs` | Rustdoc, Go godoc, Python pdoc3 | Medium | **High** |
| `pepper test` runner with `nose()` assertion | Go `go test`, Zig `zig test`, pytest | Medium | **High** |
| Generator functions via `wag` keyword | Python generators, Lua coroutines, Rust `Iterator` | Medium | **High** |
| `@const` compile-time constant folding | Zig `comptime`, C++ `constexpr`, Rust `const fn` | Medium | **High** |
| Breed `@wag`/`@bark_self`/`@sniff_hash` derive annotations | Rust `#[derive]`, Python `@dataclass` | Medium | **High** |
| `heel` defer statement (guaranteed cleanup) | Go `defer`, Zig `defer`, Swift `defer` | Medium | **Medium** |
| `woof` scoped panic containment blocks | Zig `errdefer`, Go `defer`, Python `try` (inverted) | Large | **Medium** |
| `sniff`-expression (inline ternary) | Python ternary, Kotlin if-expression, Rust if-expression | Small | **Medium** |
| Structural protocols via `pact` declarations | Go interfaces, Rust traits, Swift protocols | Medium | **Medium** |
| `pepper lsp` stdio JSON-RPC diagnostics server | gopls, clangd, rust-analyzer | Medium | **Medium** |
| Exhaustive `dig` without mandatory `else` | Rust `match`, Swift `switch`, Elm `case` | Small | **Medium** |
| `sniff_type_str()` compile-time type introspection | Zig `@TypeOf`, Go `reflect`, Rust `type_name` | Small | **Medium** |
| `@config` build-time configuration flags | Zig comptime build options, Go build tags, C `#ifdef` | Medium | **Medium** |
| Breed field reflection (`paw.field_names()`, `paw.fields()`) | Go `reflect`, Java `Field[]`, Python `vars()` | Small | **Medium** |
| Coroutine objects with `heel`/`wag` cooperative multitasking | Lua coroutines, Python generators, Ruby Fiber | Large | **Medium** |
| Vtable-based breed method dispatch | JVM `invokevirtual`, V8 hidden classes | Medium | **Medium** |
| Inline field array for breed instances | V8 fast properties, PyPy map-dict | Medium | **Medium** |
| Monomorphized breed generics via `breed Name[T]` | Rust generics (monomorphization), Go generics 1.18+ | Large | **Medium** |
| Typed error tags via `faults` sets | Zig error sets, Go sentinel errors, Rust custom Error | Medium | **Low** |
| Partial application via `_` wildcard placeholder | Scala `_`, Kotlin `it`, Haskell sections | Medium | **Low** |
| WASM playground via `pepper export --html` | Rust Playground, Elm Reactor, Kotlin Playground | Large | **Medium** |
| NaN-boxing the `Value` representation | LuaJIT, JavaScriptCore | Large | **Low** |
| Deferred cycle collection via periodic mark-sweep | CPython cycle collector, Swift weak references | Medium | **Medium** |
| Cached codepoint count in `ObjString` | CPython `ob_hash` caching, PHP `strlen` caching | Small | **High** |
| Pack scheduler (cooperative actor model) | Erlang process model, Elixir, Node.js event loop | Epic | **Experimental** |

---

## Theme 1: Error Handling and Failure Models

*Languages surveyed: Rust, Go, Swift, Zig, Haskell, Python*

Pepper currently has no error-handling mechanism. Every runtime failure — out-of-bounds array access, division by zero, bad dict key, failed file open — aborts the program. This is appropriate for early learning but blocks any non-trivial program. The ideas below range from a minimal built-in type to a richer typed-error taxonomy, each additive on top of the previous.

---

### 1a. Built-in `result[T]` with `dig/bone` destructuring and the `snag` propagation operator

**What it is.** `result[T]` is a first-class VM-native two-variant value carrying either a success value of type T or a string error message. A postfix `snag` operator (dog-themed analogue to Rust's `?`) either unwraps the success value or propagates the failure up the call stack. The existing `dig/bone` pattern-matching syntax handles exhaustive destructuring without new keywords. Functions that can fail declare their return type as `result[T]`, making fallibility visible in the signature.

**Inspired by.** Rust `Result<T,E>` + `?` operator; Zig error unions + `try`.

**Why it fits Pepper.** Pepper already has `dig/bone` pattern matching, generic-looking bracket type syntax (`dict[K,V]`, `set[T]`, `[T]` arrays), and the `TYPE_ERROR` poison type in the checker. `result[T]` follows the same bracket-parameterized convention, so it looks native and consistent. The `snag` keyword fits the dog theme. Static typing means the type checker can enforce that `result[T]` is never silently ignored — using a `result[T]` in a non-result context is a type error. No exceptions, no hidden control flow: the model is value-based and explicit.

```poodle
# Function signature — fallibility is in the return type
fn parse_age(s: str): result[int]
    let v = str.to_int(s)  # returns result[int]
    fetch v

# Propagation with 'snag': unwrap or propagate failure upward
fn load_user_age(path: str): result[int]
    let raw = io.read_file(path) snag  # unwraps or propagates
    let trimmed = str.strip(raw)
    fetch parse_age(trimmed) snag

# Exhaustive handling with dig/bone
let age_result = load_user_age("age.txt")
dig age_result:
    bone good(n):
        bark(f"Age is {n}")
    bone bad(msg):
        bark(f"Ruh-roh: {msg}")

# Safe index variants
let arr: [int] = [1, 2, 3]
dig arr.get(10):
    bone good(v): bark(v)
    bone bad(_):  bark("index out of range")

# Constructing result[T] from user code
let ok_val: result[int] = good(42)
let err_val: result[int] = bad("not a number")
```

**Implementation notes.** VM layer: add `OBJ_RESULT` to `ObjType`. `ObjResult` holds `{ Obj obj; bool is_ok; Value payload; }`. Add `OP_SNAG` opcode: pop TOS; if `is_ok`, push payload; if not, convert to failure propagation (same mechanism as `OP_RETURN` but carries the error result). `snag` outside a `result[T]`-returning function is a compile-time error. Checker layer: add `TYPE_RESULT` with inner type T. Check `dig/bone` exhaustiveness for `result` — both `good` and `bad` arms required. Stdlib: change `str.to_int`, `str.to_float`, `io.read_file`, `io.open` to return `OBJ_RESULT` instead of calling `native_error()`. Add `arr.get(i) -> result[T]` and `dict.get(k) -> result[V]` as safe-access methods alongside the existing panicking variants. Lexer/parser: `snag` is a new postfix unary expression. `good` and `bad` are new bone-arm type names recognized in pattern matching.

**Effort:** Large. **Priority:** High.

---

### 1b. `maybe[T]` — a null-safety layer that makes absence explicit

**What it is.** A companion to `result[T]` for the simpler case of presence vs absence without an error message. `maybe[T]` holds either `something(v)` or `nothing`. This addresses `dict.find()`, array searches, breed fields that may not be set, and any "return -1 as sentinel" pattern. An `or else` expression provides short-circuit unwrapping: `expr or else default_expr`. `dig/bone` handles the exhaustive case. `nothing` is NOT a universal null — it only exists as `maybe[T]`, preserving static typing.

**Inspired by.** Swift `Optional` with `if let` and `guard let`; Haskell `Maybe`; Rust `Option<T>`.

**Why it fits Pepper.** Swift's `if let` proved optional unwrapping with dedicated syntax is learnable and safe. The `or else` form reads as natural English in Pepper's style. `maybe[T]` follows the same parameterized-bracket convention as `result[T]` and `[T]` arrays. Because Pepper is educational, having two distinct types — `maybe[T]` for absence, `result[T]` for failure-with-reason — teaches the distinction that Python and Java blur.

```poodle
let scores: dict[str, int] = {"alice": 95, "bob": 87}
let carol_score: maybe[int] = scores.find("carol")

# 'or else' for quick unwrap with default
let score = carol_score or else 0      # evaluates to 0

# dig/bone for exhaustive handling
dig carol_score:
    bone something(s):
        bark(f"Carol scored {s}")
    bone nothing:
        bark("Carol has no score yet")

# Constructing maybe[T] in user code
fn safe_head(arr: [int]): maybe[int]
    sniff arr.length() == 0:
        fetch nothing
    fetch something(arr[0])
```

**Implementation notes.** `OBJ_MAYBE` with `{ Obj obj; bool has_value; Value payload; }`. `nothing` as a singleton (like `OBJ_NOTHING`) avoids repeated allocation. Checker: `TYPE_MAYBE` with inner type T. `or else` is a binary expression where LHS must be `maybe[T]` and RHS must be `T`. `dig/bone` for `maybe`: enforce both `something(x)` and `nothing` arms. `OP_OR_ELSE` opcode: if TOS is maybe with `has_value`, pop and push payload; else pop and evaluate RHS (short-circuit via conditional jump). Dict gets `.find(key) -> maybe[V]` alongside existing `.get(key, default) -> V`.

**Effort:** Medium. **Priority:** High.

---

### 1c. `woof` blocks — scoped failure containment without exceptions

**What it is.** A `woof` block is a scoped expression that converts any runtime panic within the scope into a `result[T]` value rather than aborting the program. The block's last expression determines T; any runtime error (out-of-bounds, division by zero, `native_error`) caught inside becomes `bad(msg)`. This is NOT exception handling: control does not jump to a handler elsewhere — the `woof` block simply evaluates to `result[T]`. A companion `heel` clause runs cleanup code whether the block succeeded or failed, making resource release safe.

**Inspired by.** Zig `errdefer` + error unions at block scope; Go `defer`; Swift `defer`.

**Why it fits Pepper.** Zig's approach of making errors explicit values without dynamic dispatch is the closest philosophical match. `woof` blocks make the "what can go wrong here?" question visually explicit. Beginners start with panics; intermediate programmers learn `woof` for targeted containment; advanced use requires `result[T]` + `snag`. This progression mirrors how real languages teach error handling in layers. The dog metaphor: `woof` is what a dog does when alarmed; `heel` is the command to stay close during cleanup.

```poodle
# Basic woof block: wraps a risky computation, evaluates to result[T]
let parse_result: result[int] = woof:
    let s = io.read_file("data.txt")
    str.to_int(str.strip(s))   # last expression is the success value

# 'heel' inside woof: runs cleanup regardless of success or failure
let data: result[str] = woof:
    let handle = io.open("log.txt", "r")
    heel:
        io.close(handle)     # guaranteed to run even if body panics
    io.read_all(handle)

# Using the result with dig/bone
dig parse_result:
    bone good(n): bark(f"Parsed: {n}")
    bone bad(e):  bark(f"Woof! Failed: {e}")

# woof evaluates to result[T], usable anywhere an expression is expected
fn safe_divide(a: int, b: int): result[int]
    fetch woof:
        a / b           # division by zero becomes bad("Division by zero")
```

**Implementation notes.** VM layer: before entering the `woof` block's bytecode, push a woof-frame marker onto a separate error-catch stack. When `runtime_error()` is called, check for a live woof frame — if yes, pop the operand stack to the woof frame's saved depth, construct `new_result_err(msg)`, push it, and jump to the instruction after the `woof` block. If no woof frame, existing abort behavior is preserved. `OP_WOOF_ENTER` and `OP_WOOF_EXIT` opcodes. `heel` clause compiles to a deferred instruction list emitted after the main block body. Checker: `woof` block's type is `result[T]` where T is the last expression's type. `heel` clause must be void-only. Lexer/parser: two new keywords `TOKEN_WOOF` and `TOKEN_HEEL`. Depends on `result[T]` (1a) existing first.

**Effort:** Large. **Priority:** Medium.

---

### 1d. Typed error tags via `faults` sets

**What it is.** Extends `result[T]` with an optional second type parameter E: `result[T, E]` where E is an error-tag set declared with the `faults` keyword. A `faults` declaration creates a named set of identifiers (not a breed, not a full enum) whose only values are the named tags. `bone` pattern matching can then match on specific tags. Fault sets compose: `faults FileParseFaults = IOFaults | ParseFaults`. When E is omitted (`result[T]`), the error payload is always `str` — backward compatible.

**Inspired by.** Zig error sets; Go sentinel error values; Rust custom `Error` enum variants.

**Why it fits Pepper.** Zig's error sets are minimal and compositional. In Pepper's context, `faults` declarations live at the module level (like `breed` declarations) and require zero new VM object types: a fault tag is just an interned string at runtime but a distinct named type at the checker level. This solves the "stringly-typed errors" problem without requiring a full enum/sum-type system. Educational value: teaches the distinction between "errors as strings for humans" and "errors as types for programs."

```poodle
faults IOFaults:
    NotFound
    PermissionDenied
    IOError

faults ParseFaults:
    InvalidFormat
    Overflow

# Compose fault sets
faults FileParseFaults = IOFaults | ParseFaults

fn read_int_from_file(path: str): result[int, FileParseFaults]
    # ... implementation using woof + dig

# Exhaustive matching on fault tags
let r = read_int_from_file("count.txt")
dig r:
    bone good(n): bark(f"Count: {n}")
    bone bad(FileParseFaults.NotFound): bark("File missing")
    bone bad(FileParseFaults.InvalidFormat): bark("Bad format")
    bone bad(_): bark("other error")
```

**Implementation notes.** Type system: add `TYPE_FAULT_SET` to `PepperTypeKind`. A `FaultSetInfo` in the checker holds the set name and tag name strings. Fault tags at runtime are interned `ObjString` values — no new `ObjType` needed. `result[T, E]` in the checker is `TYPE_RESULT` with both an inner type T and a fault-set pointer. Composition: `faults C = A | B` creates a new `FaultSetInfo` whose tags are the union. Lexer: `TOKEN_FAULTS`. This feature depends on `result[T]` (1a) existing first.

**Effort:** Medium. **Priority:** Low.

---

## Theme 2: Type System — Enums, Sum Types, Generics, Traits, Optionals

*Languages surveyed: Rust, Haskell, OCaml, Swift, Kotlin, Go, Java*

---

### 2a. Tagged variants (sum types) via `scent` + exhaustive `dig/bone`

**What it is.** A new top-level `scent Name` declaration that defines a discriminated union. Each variant is an indented line and may carry payload fields like a single-field anonymous breed. The type checker knows the full closed set of variants, enabling exhaustiveness checking in `dig`. The VM represents a variant instance as a tagged `ObjInstance`. Variant constructors (`Shape.Circle(...)`) are synthesized as functions.

**Inspired by.** Rust enums with data payloads; OCaml/Haskell algebraic data types; Swift `enum` with associated values.

**Why it fits Pepper.** Pepper already has `dig/bone is T as binding` — a bone arm can already match on a breed type and bind it. `scent` is the natural closed-world complement: instead of open-world inheritance, a `scent` declares exactly which variants exist, unlocking exhaustiveness. The dog theme: a scent is a distinctive, identifiable signal — how dogs identify individuals by smell, just as code identifies value variants by tag. No new VM opcodes are required: variant values are `ObjInstance` objects keyed by their `ObjClass`, and the existing `OP_TYPE_CHECK` already handles runtime dispatch.

```poodle
# Declaration
scent Shape:
    Circle(radius: float)
    Rect(width: float, height: float)
    Point

# Construction
let s: Shape = Shape.Circle(radius: 3.14)

# Exhaustive pattern match — no else required when all variants covered
dig s:
    bone is Shape.Circle as c:
        bark(f"circle r={c.radius}")
    bone is Shape.Rect as r:
        bark(f"rect {r.width}x{r.height}")
    bone is Shape.Point:
        bark("just a point")

# Compiler error if an arm is missing:
# Woof! Shape.Rect is unhandled in dig.
```

**Implementation notes.** Lexer/parser: add `scent` as a new keyword; parse body as a list of variant lines. Store as `NODE_SCENT_DEF`. Checker: register the scent type in the breeds table with the full list of variant names and payload types. Each variant (`Shape.Circle`) becomes a synthetic `BreedInfo` sub-entry. Add an exhaustiveness check in `check_dig`: when the subject is a scent type, collect all covered variant names from `bone is T` arms and report an error for each uncovered variant. Compiler: emit an `OP_CLASS` per variant. VM: no new opcodes — existing `OP_TYPE_CHECK` handles dispatch. Main effort: checker exhaustiveness analysis and synthesized constructors.

**Effort:** Medium. **Priority:** High.

---

### 2b. Structural protocols via `pact` declarations

**What it is.** A `pact` declaration names a set of required `trick` (method) signatures. Any breed that defines all those tricks automatically satisfies the pact — structural satisfaction, no `implements` declaration needed. A variable declared as `let x: Drawable = ...` accepts any breed instance whose breed satisfies `Drawable`. Pacts can compose: `pact DrawableSizeable` requires both `Drawable` and `Sizeable`.

**Inspired by.** Go interfaces (implicit satisfaction); Rust traits; Swift protocols.

**Why it fits Pepper.** Pepper's design resists full type inference but embraces explicit annotations. A pact annotation is explicit: `fn render(shape: Drawable)` clearly documents the contract. Unlike adding a second inheritance hierarchy, pacts are orthogonal to `extends` — they specify behavior, not lineage. Structural satisfaction avoids the Java problem of retroactive `implements` declarations. The `pact` keyword is thematically dog-themed (a solemn agreement) and short. For the VM, pact dispatch on concrete types resolves to a direct method call — the same `OP_INVOKE` already in place. Only polymorphic pact variables need an indirection layer.

```poodle
pact Drawable:
    trick draw(): str

pact Sizeable:
    trick size(): int

breed Circle:
    radius: float
    trick draw(): str:
        fetch f"circle(r={paw.radius})"

fn print_all(items: [Drawable]):
    loop item in items:
        bark(item.draw())

# Type checker error if breed does not satisfy:
# Woof! Circle does not satisfy Sizeable: missing trick size(): int
```

**Implementation notes.** Lexer/parser: add `pact` and `requires` keywords. Checker: maintain a `pacts` table mapping pact names to `PactInfo` structs (list of required method signatures). Add `satisfies_pact(BreedInfo*, PactInfo*)` function. Pact types become `TYPE_PACT`. Compiler/VM: for monomorphic dispatch (breed known at compile time), compile to existing `OP_INVOKE` — zero overhead. For polymorphic dispatch (`let d: Drawable = ...`), the stored value IS just an `ObjInstance`; a pact variable stores `ObjInstance` values directly and runtime dispatch reads from `instance->klass->methods`. No new VM object type needed — pact type annotations are erased at compile time.

**Effort:** Medium. **Priority:** Medium.

---

### 2c. Monomorphized breed generics via `breed Name[T]` notation

**What it is.** Allow a `breed` or `fn` to declare type parameters in square brackets. At each use site with concrete type arguments, the checker and compiler produce a monomorphized copy. This is purely a compile-time expansion — the VM sees only concrete types. Type parameters can be constrained by pacts (2b): `fn draw_all[T: Drawable](shapes: [T])`.

**Inspired by.** Rust generics with monomorphization; Go generics 1.18+.

**Why it fits Pepper.** Pepper already uses parametric notation (`[T]`, `dict[K,V]`) for built-in types — users already read generic type syntax in annotations. Letting them write it for their own breeds is the natural next step. Monomorphization fits Pepper's architecture: the VM has no type metadata at runtime beyond `ObjClass` pointers, so each `Pair[int,str]` is just a concrete breed with int and str fields. The explicit `Pair[int, str]` syntax aligns with Pepper's no-inference policy.

```poodle
breed Stack[T]:
    items: [T]
    trick push(val: T):
        paw.items.push(val)
    trick size(): int:
        fetch paw.items.length()

# Instantiation (type argument required)
let s: Stack[int] = Stack[int](items: [])
s.push(1)
s.push(2)
bark(s.size())   # 2

# Generic function
fn first[T](items: [T]): T:
    fetch items[0]

let x: int = first[int]([1, 2, 3])

# Constrained type parameter (requires pact from 2b)
fn draw_all[T: Drawable](shapes: [T]):
    loop s in shapes:
        bark(s.draw())
```

**Implementation notes.** Lexer/parser: extend `breed` and `fn` declarations to accept `[TypeParam, ...]` after the name. Extend type annotation parsing for `Name[T, U]`. Checker: maintain an `instantiations` table mapping `(BreedName, [ConcreteTypes])` to a concrete `BreedInfo`. On first encounter of `Stack[int]`, instantiate by substituting T->int everywhere in field and method types. Compiler: emit a unique class name per instantiation (e.g. `Stack__int`). VM: `Stack__int` is a normal `ObjClass`. Restrict to one or two type parameters for v1 — no higher-kinded types, no variance, no recursive generics. Main effort: checker monomorphization logic with correct substitution, cycle detection, and error messages.

**Effort:** Large. **Priority:** Medium.

---

## Theme 3: Functional Features, Iterators, and Comprehensions

*Languages surveyed: Python, Elixir, F#, Haskell, Kotlin, Rust, JavaScript, Scala*

---

### 3a. Array comprehension literals with inline guard

**What it is.** A new primary expression form that produces a `[T]` array from a declarative transform-and-filter specification. Syntax: `[expr loop x in collection]` and `[expr loop x in collection sniff pred]`. The `loop` and `sniff` keywords are already in the language, so no new keywords are needed; the bracketed form distinguishes it from a statement-level loop. The compiler desugars to: allocate a new array, loop over the iterable, conditionally push filtered/transformed elements. Range forms (`[expr loop i in start..end]`) are also supported.

**Inspired by.** Python list comprehensions; Haskell list comprehensions.

**Why it fits Pepper.** Comprehensions compose two existing concepts (loop, array literal) into an expression-level form without introducing heap-allocated lazy objects or new runtime types. The syntax reuses existing dog-vocabulary keywords and produces an eagerly evaluated `[T]` array, which fits the static-typing philosophy: the result type is concrete and checkable. This is the single functional feature with the best expressiveness-to-complexity ratio.

```poodle
# Basic transform
let doubles: [int] = [x * 2 loop x in numbers]

# With filter guard
let evens: [int] = [x loop x in numbers sniff x % 2 == 0]

# Range comprehension
let squares: [int] = [i * i loop i in 0..10]

# Nested
let pairs: [int] = [a + b loop a in row loop b in col sniff a != b]
```

**Implementation notes.** Parser: extend the `TOKEN_LEFT_BRACKET` prefix rule — if after the first expression the next non-newline token is `TOKEN_LOOP`, switch to comprehension parsing. New `NODE_ARRAY_COMPREHENSION` with fields: `body_expr`, `loop_var`, `iterable`, optional `guard`, optional second loop clause. Checker: infer element type from the body expression type (the one acceptable point of local type inference here — the result type flows directly into the enclosing declaration). Compiler: desugar to the same bytecode pattern as `emit_loop_each` plus an `OP_ARRAY_PUSH`. No new opcodes needed. Total approximately 150 lines.

**Effort:** Medium. **Priority:** High.

---

### 3b. Pipe operator `|>` for left-to-right function composition

**What it is.** A new infix binary operator `|>` that desugars to a function call. `x |> f` means `f(x)`. `x |> f(a, b)` means `f(x, a, b)` — the left side is prepended as the first argument. Left-associative, lower precedence than comparison. This allows chaining: `numbers |> filter_positive |> sorted |> bark` where each step is a named function. Unlike `map`/`filter` methods, pipe works purely with named functions that already exist.

**Inspired by.** Elixir `|>`, F# pipeline, Hack `|>`, TC39 pipeline proposal.

**Why it fits Pepper.** Deeply nested calls like `bark(sort(filter(map(numbers, double), positive)))` are a readability anti-pattern in educational contexts. The pipe operator inverts this to left-to-right dataflow without requiring lambdas, closures, or lazy objects. The type checker can validate each step. Using `|>` (two-character token) reserves `|` for potential future bitwise OR.

```poodle
fn double(x: int): int:
    fetch x * 2

fn is_positive(x: int): bool:
    fetch x > 0

# Pipe chain — left-to-right data flow
let result: int = 5 |> double |> double
# equivalent to: double(double(5)) = 20

# Multi-arg: LHS becomes first argument
let msg: str = numbers |> arr_join(", ")
# equivalent to: arr_join(numbers, ", ")

# Chain
let processed: [int] = raw_data |> filter_positive |> sort_asc
```

**Implementation notes.** Lexer: add `TOKEN_PIPE_ARROW` (two-char `|>`, checked after seeing `|`). Parser: add infix parse rule at `PREC_PIPE` (new level between `PREC_OR` and `PREC_EQUALITY`). The infix handler: if RHS is a `NODE_CALL`, prepend LHS as the first argument; if RHS is a bare identifier, wrap as single-arg call with LHS. Checker: confirm LHS type matches the first parameter type; result type is the function's return type. Compiler: desugared `NODE_CALL` emits exactly the same code as a regular call — no new opcodes. Total approximately 120 lines.

**Effort:** Small. **Priority:** High.

---

### 3c. Generator functions via `wag` keyword

**What it is.** A function containing at least one `wag` statement is a generator function. Calling it returns an `ObjGenerator` heap object rather than executing the body immediately. Each iteration step resumes the body from where it last suspended, runs until the next `wag expr`, emits the yielded value, and suspends again. When the body `fetch`es without a value, the generator is exhausted. The type is `gen[T]`. Callers iterate with `loop x in gen_value:` using existing loop-each machinery extended to handle `OBJ_GENERATOR`. The keyword `wag` is dog-themed: a dog wags its tail repeatedly, back-and-forth, like a generator yielding values one at a time.

**Inspired by.** Python generators (PEP 255/342), Lua coroutines, Rust `Iterator` trait.

**Why it fits Pepper.** Pepper already has `OBJ_CLOSURE` with captured upvalues. Extending `OBJ_CLOSURE` to carry a saved PC, a snapshot of the value stack frame segment, and an exhausted flag is a natural addition. No separate coroutine scheduler, no green threads, no heap scanning needed. Students can write infinite sequences, pipeline stages, and custom iterators without allocating giant intermediate arrays.

```poodle
# Generator function: return type is gen[int]
fn fibonacci(): gen[int]:
    mut a: int = 0
    mut b: int = 1
    loop while good:
        wag a          # yield current value
        let t: int = a + b
        a = b
        b = t

# Consume with existing loop syntax
loop n in fibonacci():
    sniff n > 1000:
        sit
    bark(n)

# Generator with range
fn evens(limit: int): gen[int]:
    loop i in 0..limit:
        sniff i % 2 == 0:
            wag i

# Compose with comprehension
let small_evens: [int] = [x loop x in evens(100) sniff x < 20]
```

**Implementation notes.** Lexer: add `TOKEN_WAG`. Parser: `NODE_YIELD` statement. Checker: when any `NODE_YIELD` is found during walk, mark the function as a generator; declared return type must be `gen[T]` where T matches the yield expression type. Add `TYPE_GENERATOR` to `PepperTypeKind`. VM: add `OP_YIELD`. At `OP_YIELD`, copy the current call frame's stack window + IP into the `ObjGenerator` heap object, pop the call frame, push the yielded value to the caller's stack. On resume, restore the saved frame. Add `OBJ_GENERATOR` struct: `ObjClosure* closure`, `Value* saved_stack`, `uint8_t* saved_ip`, `int saved_frame_count`, `enum { GEN_CREATED, GEN_SUSPENDED, GEN_DONE } state`. Trickiest part: open upvalues pointing into the suspended stack must be patched to the generator's heap copy, as in `OP_CLOSE_UPVALUE`. Effort concentrated in frame-save/restore (~250 lines in vm.c).

**Effort:** Medium. **Priority:** High.

---

### 3d. Inline `sniff`-expression (ternary-style conditional expression)

**What it is.** Allow `sniff/else` as an expression (not just a statement) when both branches produce a value of the same type. The expression form uses a new keyword `then` as the delimiter: `sniff cond then value_a else value_b`. This avoids the whitespace-sensitivity problem: a multiline `sniff` block requires indentation, but the expression form is inline and unambiguous.

**Inspired by.** Python conditional expression; Kotlin `if`-as-expression; Rust `if`-as-expression.

**Why it fits Pepper.** Without an inline conditional, transforming elements conditionally in a comprehension requires either a named helper function or abandoning comprehensions entirely. This feature also improves readability in pipe chains. It is consistent with Pepper's static typing because both branches must have the same type. Using `sniff`/`else` (existing keywords) and adding only `then` keeps Pepper's vocabulary coherent.

```poodle
# Inline conditional expression
let abs_x: int = sniff x >= 0 then x else 0 - x

# Inside a comprehension
let clamped: [int] = [sniff x > 100 then 100 else x loop x in values]

# Nested (right-associative)
let grade: str = sniff score >= 90 then "A" else sniff score >= 80 then "B" else "C"
```

**Implementation notes.** Lexer: add `TOKEN_THEN` to the keyword table. Parser: add `TOKEN_SNIFF` as a prefix rule in the Pratt table. The prefix handler: parse condition, consume `TOKEN_THEN`, parse then-branch at `PREC_OR`, consume `TOKEN_ELSE`, parse else-branch at `PREC_OR`. Emit `NODE_TERNARY` or reuse `NODE_IF` with an `is_expression` flag. Checker: both branches must have equal types. Compiler: emit `OP_JUMP_IF_FALSE` for condition, then-branch value, `OP_JUMP` over else, else-branch value — standard ternary desugar, no new opcodes. Total approximately 100 lines.

**Effort:** Small. **Priority:** Medium.

---

### 3e. Partial application via `_` wildcard placeholder

**What it is.** Allow `_` as a wildcard expression that, inside an argument position of a function call or an infix expression, produces a partial application — a new `fn` value with `_` replaced by its parameter. `double(_)` produces `fn(int): int`. `_ * 2` produces `fn(int): int`. Multiple `_` create multiple parameters. The type of each `_` parameter is inferred from the called function's signature — a bounded, well-scoped use of inference.

**Inspired by.** Scala `_` placeholder; Kotlin `it`; Haskell sections.

**Why it fits Pepper.** The `_` form is shorter than a full anonymous function and infers parameter types from context — but only in a single constrained syntactic position, keeping the inference scope minimal. Students see exactly what type `_` has because it is forced by the called function's parameter type. Extends naturally to the pipe operator: `numbers |> arr_map(double(_))`.

```poodle
# Partial application of a named function
let double_it: fn(int): int = double(_)

# Infix section
let add_ten: fn(int): int = _ + 10
let half: fn(float): float = _ / 2.0

# Combine with pipe operator
let result: int = data |> arr_map(double(_)) |> arr_filter(_ > 10) |> arr_sum
```

**Implementation notes.** Lexer: add `TOKEN_UNDERSCORE` for bare `_` (identifiers starting with `_` remain valid). Parser: `TOKEN_UNDERSCORE` as prefix produces `NODE_WILDCARD`. When a `NODE_CALL` contains `NODE_WILDCARD` arguments, rewrite to `NODE_PARTIAL_APPLICATION` with the callee and a bitmask of wildcard positions. Checker: for `NODE_PARTIAL_APPLICATION`, look up callee type; wildcard positions get the callee's parameter type at that index; result type is a function type over the wildcard parameter types. Compiler: emit a synthetic `ObjFunction` whose body calls the callee with wildcards as locals and fixed args as upvalues. No new VM opcodes. Depends on anonymous functions (`02-LANGUAGE-IMPROVEMENTS.md §18`) existing first. Main complexity is the checker's partial-type inference and synthetic closure emission (~200 lines).

**Effort:** Medium. **Priority:** Low.

---

## Theme 4: Concurrency and Parallelism (Lightweight Options for a Single-Threaded Language)

*Languages surveyed: Python, Lua, Elixir, Erlang, Go, Rust, JavaScript/Node.js, Swift, F#, Kotlin, Haskell, Ruby*

Pepper's single-threaded guarantee is not a limitation here — it is a feature. These ideas teach concurrency concepts without non-determinism, data races, or runtime schedulers.

---

### 4a. Pipeline operator `|>` (data-flow composition)

*(Covered above in §3b — also the entry point for this theme educationally.)*

---

### 4b. Coroutine objects with `heel`/`wag` (cooperative multitasking)

**What it is.** Generators (§3c) only yield values outward. True coroutines are symmetric: they can yield a value to their caller AND receive a value from their caller on resumption. `litter(fn)` creates an `ObjCoroutine` wrapping a closure without starting it. `wag(coro, value)` resumes the coroutine, passing `value` in; the coroutine receives it as the result of the `heel` expression that suspended it. `heel expr` suspends the coroutine, passing `expr` back to the `wag` caller. This is Lua's exact model, which is the cleanest single-threaded coroutine design. Unlike async/await, there is no "colored function" problem — `heel` is just an expression inside a function wrapped into a coroutine with `litter`.

**Inspired by.** Lua coroutines (`coroutine.create/resume/yield`); Python generator-based coroutines; Ruby Fiber.

**Why it fits Pepper.** Lua coroutines are the gold-standard proof that single-threaded cooperative multitasking is practical with a small VM primitive set. Pepper's ref-counted VM is structurally similar to Lua 5.x's VM. `heel` is an obvious dog-themed keyword: "heel" means "stop and wait at my side." `wag` means "show enthusiasm and resume." `litter` means "create/spawn." Together they form a coherent vocabulary. The feature enables: cooperative task simulation, producer/consumer patterns, state machines with complex internal state.

```poodle
fn counter(start: int): int:
    mut n: int = start
    loop good:
        let step: int = heel n   # suspend, yield n, receive step back
        n = n + step

# Create a coroutine (does not execute yet)
let c: coro[int, int] = litter(counter)

# Resume the coroutine
let v1: int = wag(c, 0)      # runs until first heel; v1 = 0
let v2: int = wag(c, 1)      # v2 = 1
let v3: int = wag(c, 5)      # v3 = 6
```

**Implementation notes.** Add `OBJ_COROUTINE` to `ObjType`. `ObjCoroutine` stores: `ObjClosure* closure`, `Value* stack_base` (heap-allocated copy of the stack window), `uint8_t* saved_ip`, `CallFrame saved_frames[]`, `int saved_frame_count`, `Value pending_send`, and a state enum (`CORO_CREATED/SUSPENDED/RUNNING/DEAD`). New opcodes `OP_HEEL` and `OP_CORO_RESUME`. Trickiest correctness concern: open upvalues pointing into the coroutine's stack window must be closed before saving, exactly as `OP_CLOSE_UPVALUE` does today. The checker adds `TYPE_CORO` with yield type and send type parameters. Depends on generator functions (§3c) conceptually but can be implemented independently. Approximately 300 lines of careful C in the VM plus frame-save/restore logic.

**Effort:** Large. **Priority:** Medium.

---

### 4c. Single-threaded cooperative pack scheduler (educational actor model)

**What it is.** A `pack` is a first-class single-threaded scheduler that owns a set of coroutines and drives them cooperatively to completion. `pack()` creates an empty scheduler. `p.add(coro)` enqueues a coroutine. `p.run()` executes a round-robin loop. For inter-coroutine communication, each coroutine can have an `inbox: [T]` queue; `send(coro, msg)` enqueues a message; `receive(inbox)` yields until a message arrives. This is a single-threaded simulation of the Erlang/Elixir actor model — no OS threads, no data races, no non-determinism — teaching exactly the same mental model: isolated state, message passing, cooperative scheduling.

**Inspired by.** Erlang process model and mailboxes; Elixir Task/GenServer; Node.js event loop; Swift structured concurrency.

**Why it fits Pepper.** Pepper's single-threaded guarantee is the feature: the deterministic, reproducible, inspectable execution of a pack scheduler is pedagogically superior to real threads. The structured lifetime (`pack.run()` is a barrier) maps directly to Swift Concurrency's `TaskGroup` or Kotlin's `coroutineScope`. `pack` is a perfect dog-themed keyword: a pack of dogs working together, each taking turns.

```poodle
fn downloader(url: str): void:
    bark(f"Fetching {url}...")
    heel 0   # cooperatively yield
    bark(f"Done with {url}")

fn main(): void:
    let p: pack = pack()
    p.add(litter(fn(): void: downloader("http://a.com")))
    p.add(litter(fn(): void: downloader("http://b.com")))
    p.run()   # runs all cooperatively until all finish
```

**Implementation notes.** Depends entirely on coroutines (§4b). `ObjPack` wraps a dynamic array of `ObjCoroutine*`. `p.run()` is a native function implementing the scheduler loop in C. `receive(inbox)` checks if the inbox array is non-empty: if yes, pop and return; if no, call `OP_HEEL` to yield. `send(inbox, msg)` appends to a plain `[T]` array. No new opcodes beyond what coroutines provide. Approximately 150 lines of C in a new stdlib module. Mark as v2.0 target.

**Effort:** Epic. **Priority:** Experimental.

---

## Theme 5: Metaprogramming and Compile-Time Features

*Languages surveyed: Rust, Zig, C++, Elixir, Go, Java, Python, Lisp, C*

---

### 5a. Compile-time constant folding via `@const` declarations

**What it is.** A `@const` annotation on a `let` declaration whose initializer is a pure compile-time expression: integer/float arithmetic, string concatenation of literals, and calls to a small allowlist of pure built-ins (`abs`, `min`, `max`). The compiler evaluates these at compile time and emits them as `OP_CONSTANT` entries rather than runtime computation. No new VM opcodes needed.

**Inspired by.** Zig `comptime`; C++ `constexpr`; Rust `const fn`.

**Why it fits Pepper.** Pepper already resolves all string/int/float literals as `OP_CONSTANT` entries. The jump from "literal" to "pure compile-time expression" requires only a constexpr evaluator in the compiler pass. Students can define `PI`, `MAX_SIZE`, `GRAVITY` as named constants without worrying about runtime overhead. This is the lowest-complexity entry point into the metaprogramming space.

```poodle
@const let MAX_SIZE: int = 1024
@const let SQRT2: float = 1.41421356237
@const let GREETING: str = "Hello, " + "Pepper"
@const let AREA: float = 3.14159 * 5.0 * 5.0

# Error: @const with non-pure RHS
@const let x: int = input()  # compile error: @const initializer must be a pure constant expression

# Allowed: other @const names
@const let DOUBLE_MAX: int = MAX_SIZE * 2
```

**Implementation notes.** Lexer/parser: add `TOKEN_AT`, parse `@const` as a pre-annotation on `NODE_LET_DECL` setting `is_comptime = true`. Checker: new `validate_comptime_expr()` that walks the initializer AST and accepts only literals, binary ops with `+/-/*/÷`, unary `-`, identifiers referring to other `@const` lets, and whitelisted call nodes. Compiler: new `eval_comptime_expr()` that mirrors the checker but produces a `Value`, then `emit_constant(c, result)`. No VM changes. Total approximately 250 lines.

**Effort:** Medium. **Priority:** High.

---

### 5b. Breed derive annotations for equality, hashing, and display

**What it is.** Compiler-synthesized `trick` methods injected into a breed based on annotations declared before the `breed` keyword. Three annotations: `@wag` synthesizes a structural equality trick `__eq__(other: T): bool`; `@bark_self` synthesizes a display trick `__str__(): str` formatted as `BreedName(field1=value1, ...)`; `@sniff_hash` synthesizes an integer hash trick `__hash__(): int`. The compiler generates the corresponding bytecode after parsing the breed's fields. Pure compile-time AST augmentation — no VM or type system changes.

**Inspired by.** Rust `#[derive(Debug, PartialEq, Hash)]`; Python `@dataclass`.

**Why it fits Pepper.** The dog-themed annotation names (`@wag` for equality — a dog wags in recognition; `@bark_self` for display — the breed barks about itself; `@sniff_hash` for hashing — a dog sniffs out identity) preserve the selective dog-theming identity. The feature solves a real pain point: every breed currently needs manual `to_str()` methods and equality comparisons. Visible in the existing codebase where `Vector2` has a manual `to_str()` trick. The implementation is purely a compiler transformation generating the same AST a user could have written.

```poodle
@wag         # synthesize structural equality trick
@bark_self   # synthesize __str__ display trick
@sniff_hash  # synthesize integer hash trick
breed Point:
    x: int
    y: int

# Compiler synthesizes:
# trick __eq__(other: Point): bool:
#     fetch paw.x == other.x and paw.y == other.y
# trick __str__(): str:
#     fetch f"Point(x={paw.x}, y={paw.y})"
# trick __hash__(): int:
#     fetch paw.x * 2654435761 + paw.y

let a: Point = Point(x: 1, y: 2)
let b: Point = Point(x: 1, y: 2)
bark(a.__eq__(b))   # good (true)
bark(a.__str__())   # Point(x=1, y=2)
```

**Implementation notes.** Parser: parse `@wag`, `@bark_self`, `@sniff_hash` before `breed` keyword; attach a `derive_flags` bitmask to `NODE_BREED_DEF` in `ast.h`. Checker: after breed fields are resolved, if `DERIVE_EQ` is set, register `__eq__` signature; if `DERIVE_STR`, register `__str__`; if `DERIVE_HASH`, register `__hash__`. Compiler: after emitting user-written trick methods, if `derive_flags` is set, emit hardcoded bytecode for the synthesized methods — field-by-field comparison for `@wag`, f-string construction for `@bark_self`, multiply-add hash for `@sniff_hash`. No VM changes. Main challenge: `@bark_self` bytecode with variable N fields.

**Effort:** Medium. **Priority:** High.

---

### 5c. Compile-time type introspection: `sniff_type_str(expr)`

**What it is.** A compile-time-evaluated built-in that returns a `str` constant with the human-readable type name of its argument's static type (`"int"`, `"[str]"`, `"Point"`, etc.). The expression is type-checked but not executed; the result is an `OP_CONSTANT` string. The primary use case is educational and diagnostic: `bark(sniff_type_str(my_var))` prints the static type of a variable without running the program in a debugger.

**Inspired by.** Zig `@TypeOf` comptime builtin; Go `reflect`; Rust `std::any::type_name`.

**Why it fits Pepper.** Pepper is explicitly educational. A student who writes a complex function and gets a type error benefits from being able to `bark(sniff_type_str(suspicious_value))` to see exactly what the type system thinks the value is. The feature requires no VM changes — it emits an `OP_CONSTANT` string. The compiler already has the static type of every expression from the checker phase.

```poodle
let x: [int] = [1, 2, 3]
bark(sniff_type_str(x))            # prints "[int]"
bark(sniff_type_str(42))           # prints "int"
bark(sniff_type_str(Point(x:1, y:2)))  # prints "Point"
```

**Implementation notes.** Treat `sniff_type_str` as a built-in name in the checker's symbol table (zero lexer changes). Checker: detect callee name `== "sniff_type_str"`, validate one argument, check its static type, mark the call node with `comptime_type_query = true` and store the resolved `PepperType`. Compiler: detect `comptime_type_query` flag, call `type_name_full()` on the stored type, emit `OP_CONSTANT` of that string. Do NOT emit the argument expression's bytecode. Approximately 100 lines total.

**Effort:** Small. **Priority:** Medium.

---

### 5d. Build-time configuration flags: `@config` variables

**What it is.** Named boolean/integer/string configuration values passed into a Pepper compilation from the CLI via `--define NAME=VALUE` flags. In source, `@config let DEBUG: bool = false` declares a configuration variable with a default. Code inside `sniff @config(DEBUG): ...` blocks is either compiled or entirely elided. The CLI flag overrides the default.

**Inspired by.** Zig comptime build options; Go build tags; C preprocessor `#ifdef`.

**Why it fits Pepper.** Without any mechanism for conditional compilation, students must manually comment out `bark()` calls for debug vs submission builds. The `@config` feature solves this with a minimal mental model: "the compiler knows about these flags; code inside `sniff @config(DEBUG):` is removed if DEBUG is false." No VM changes. The conditional block dead-code-elimination path is the main implementation complexity.

```poodle
@config let DEBUG: bool = false
@config let LOG_LEVEL: int = 1

# Compile-time conditional block (elided if condition is false)
sniff @config(DEBUG):
    bark(f"debug: entered main loop")

# CLI usage:
# pepperc --define DEBUG=true program.poodle
```

**Implementation notes.** CLI: add `--define NAME=VALUE` parsing in `main.c`, building a `Table<string, Value>` passed into `compile()` via a new `CompileConfig*` parameter. Parser: parse `@config` before `let` as a pre-annotation. Checker: look up the name in the CLI defines table first; if found, validate type matches and use the CLI value. Register the resolved value in the `@const` symbol table. Compiler: emit `emit_constant(c, config_value)`. Compile-time conditional: in `emit_if()`, detect a single `@config(X)` condition, evaluate at compile time, emit only the taken branch. Total approximately 200 lines.

**Effort:** Medium. **Priority:** Medium.

---

### 5e. Breed field reflection: `paw.field_names()` and `paw.fields()`

**What it is.** Two built-in trick methods available on all breed instances (compiler-injected, not user-defined): `paw.field_names()` returns `[str]` of the breed's field names in declaration order; `paw.fields()` returns `dict[str, str]` mapping each field name to its value as a string. Implemented in the VM as special cases of `OP_INVOKE` that branch on the method name before checking the instance's method table.

**Inspired by.** Go `reflect.TypeOf/ValueOf`; Java `Field[]`; Python `vars()`/`dir()`.

**Why it fits Pepper.** This is 95% already implemented: `ObjClass.field_names` is populated by the compiler for named-argument reordering, and `value_to_string` already handles all value types. Students can write generic pretty-printers, CSV serializers, and debug dumps without needing `@bark_self` on every breed. Deliberately stops short of full reflection — no method enumeration, no dynamic dispatch by string.

```poodle
breed Dog:
    name: str
    age: int
    weight: float

let d: Dog = Dog(name: "Rex", age: 3, weight: 12.5)

let names: [str] = d.field_names()
bark(names)   # ["name", "age", "weight"]

let info: dict[str, str] = d.fields()
bark(info)   # {"name": "Rex", "age": "3", "weight": "12.5"}

# Generic breed printer (works for ANY breed)
fn describe(data: dict[str, str]):
    loop k, v in data:
        bark(f"  {k}: {v}")

describe(d.fields())
```

**Implementation notes.** No lexer or parser changes — `field_names` and `fields` are just method names the VM intercepts. Checker: add `field_names` and `fields` to the method dispatch table for `TYPE_BREED`. VM: in the `OP_INVOKE` handler, before looking up the method name in `ObjClass.methods`, check if the name is the interned string `"field_names"` or `"fields"`. Cache those interned strings in the VM struct at `vm_init()` to avoid rehashing. `field_names` iterates `klass->field_names[0..field_count-1]` and builds an `ObjArray`. `fields` iterates field names, calls `table_get` on `instance->fields`, calls `value_to_string`, builds a `dict[str,str]`. Approximately 140 lines total. No new opcodes.

**Effort:** Small. **Priority:** Medium.

---

## Theme 6: Memory Management and Performance

*Languages surveyed: Rust, Swift, CPython, LuaJIT/JavaScriptCore, V8/HotSpot, Zig, PHP 5*

---

### 6a. Cached codepoint count in `ObjString`

**What it is.** Add a `int codepoint_count` field (value `-1` = uncached) to `ObjString`. The first call to `utf8_codepoint_count()` populates it; all subsequent calls — `str.length()`, `str.slice()`, `str.split("")`, `OP_GET_INDEX` string path, REPL display — return the cached value in O(1). Because `ObjString` is immutable and interned, the cached count is always valid for the lifetime of the object.

**Inspired by.** CPython caches `ob_hash` on first computation; PHP 5 caches `strlen`; Swift `String` caches a count alongside storage.

**Why it fits Pepper.** Pepper already caches the FNV-1a hash in `ObjString.hash`. The codepoint-count cache is the exact same pattern applied to the other expensive lazy attribute. Zero language-level changes, zero new keywords, touches only `object.h`/`object.c`/`vm.c`. The before/after diff directly illustrates "cache expensive invariants on immutable data" — a high-value lesson in the educational codebase itself.

**Implementation notes.** Add `int codepoint_count` (initialized to -1 in `allocate_string`) to `ObjString` — 4 bytes that fit in existing padding after `int length` on LP64, so no struct size change. Add helper `obj_string_codepoint_count(ObjString* s)`. Replace all 9 `utf8_codepoint_count(str->chars, str->length)` call sites in `vm.c` with the cached helper. Approximately 10 lines changed.

**Effort:** Small. **Priority:** High.

---

### 6b. Vtable-based breed method dispatch

**What it is.** Replace the per-call `table_get(&instance->klass->methods, name->chars, name->length)` hash lookup in `OP_INVOKE` with a slot-indexed lookup into a flat array on `ObjClass`. At compile time, each method name is assigned a monotonically increasing integer slot index stored in `ObjClass.vtable` (an `ObjClosure*[]`). `OP_INVOKE` for breed instances emits a vtable slot index rather than a name-constant index. The lookup becomes `instance->klass->vtable[slot]` — a single array dereference with no hashing.

**Inspired by.** JVM `invokevirtual`; V8 hidden classes; CPython C-level function-pointer slot arrays.

**Why it fits Pepper.** Pepper is statically typed: the checker knows the breed type of every receiver at compile time, so the method slot can be resolved once and baked into the bytecode. The existing fast-path for `array.length`/`push` (pointer-equality checks against `vm->str_length`) is a manual approximation of this; the vtable generalises it cleanly. Superclass overrides use the same slot index in both parent and child vtables, preserving the standard vtable invariant.

**Implementation notes.** Add `ObjClosure** vtable` and `int vtable_size` to `ObjClass`. Build vtable at `OP_METHOD` time: iterate the methods table, assign sequential slot indices, build the vtable array. Inherit parent slot assignments for overrides. In the checker/compiler, when emitting `OP_INVOKE` on a known breed receiver, emit the precomputed slot index instead of a name-constant index. New `OP_INVOKE_SLOT` opcode (or a mode bit on existing `OP_INVOKE`). The `methods` Table is retained for reflection but is no longer on the hot dispatch path. Approximately 85 lines total.

**Effort:** Medium. **Priority:** High.

---

### 6c. Inline field array for breed instances

**What it is.** Replace `ObjInstance.fields` (a `Table` — a heap-allocated hash map) with a flat `Value[]` array indexed by field slot. `OP_GET_PROPERTY` and `OP_SET_PROPERTY` emit a field-slot index (resolved statically by the checker) instead of a name-constant index. The result is a direct array access: `instance->fields[slot]` — no hash lookup.

**Inspired by.** V8 "fast properties"; PyPy map-dict; Lua tables' array part for sequential keys.

**Why it fits Pepper.** Pepper's type checker knows the breed type of every instance at every use site — field access is 100% monomorphic. The current per-instance hash-table design is the most expensive possible layout for what is essentially a C struct. For a 3-field breed, the current layout allocates 1 Table + 3 Entry structs + 3 `Value*` heap allocs = 7 heap objects; the proposed layout is 1 contiguous `Value fields[3]` inside `ObjInstance` = 0 additional heap objects.

**Implementation notes.** Change `new_instance()` to malloc a single block: `sizeof(ObjInstance) + field_count * sizeof(Value)`, initialize all fields to `INT_VAL(0)`. Compiler: at `OP_GET_PROPERTY`/`OP_SET_PROPERTY` sites where the receiver type is a known breed, look up the field name in `klass->field_names[]` and emit the integer index. VM: `OP_GET_PROPERTY` reads `inst->fields[slot]`; `OP_SET_PROPERTY` calls `value_release` on old + `value_retain` on new. Ref-counting: `obj_free(OBJ_INSTANCE)` iterates `fields[0..field_count]` releasing each. Approximately 90 lines total.

**Effort:** Medium. **Priority:** Medium.

---

### 6d. Deferred cycle collection via periodic mark-sweep

**What it is.** A lightweight, opt-in mark-sweep pass that runs when the total live object count exceeds a threshold or when `vm_free()` is called. The pass piggybacks on the existing `Obj* objects` intrusive linked list. It does NOT replace reference counting — it only collects objects whose `ref_count > 0` but are not reachable from the VM root set (stack, globals, open upvalues). A `gc_mark` bit is added to the `Obj` header.

**Inspired by.** CPython's generational cycle collector on top of reference counting; Swift weak/unowned references; Zig arena allocators.

**Why it fits Pepper.** Pepper's ref-counted VM has a known gap: a breed instance that stores a closure that captures the instance creates a reference cycle that will never be freed. The existing `Obj` linked list is already the "gray/white set" needed for the sweep. The mark-sweep runs only infrequently and does NOT require a tracing GC in the main dispatch loop — ref counting handles 99% of objects; the cycle collector is a safety net. This respects Pepper's "no tracing GC" identity by keeping the collector off the hot path.

**Implementation notes.** Phase 1: add `bool gc_mark` bit to `Obj` header (fits in padding next to `int ref_count`). Add `void vm_collect_cycles(VM* vm)`: (a) clear all `gc_mark` bits by walking `vm->objects`; (b) mark from roots transitively; (c) sweep: call `obj_free()` on any `Obj` where `gc_mark == false && ref_count > 0` (these are cycles). Call `vm_collect_cycles()` at `vm_free()` and every N allocations (default 1000). The mark traversal needs `mark_value(Value v)` and `mark_object(Obj* o)` that recurse into arrays, dicts, tuples, instances. Approximately 100 lines. No parser/checker changes for Phase 1. Phase 2 (optional `leash` weak references — dog-themed: a leash loosely connects without ownership): add an `OBJ_WEAK_REF` wrapper or a flag on `Obj` that skips retain/release and clears when the target is freed.

**Effort:** Medium. **Priority:** Medium.

---

### 6e. NaN-boxing the `Value` representation

**What it is.** Replace the current 16-byte tagged-union `Value` struct with a NaN-boxed 64-bit representation. A quiet NaN has 51 payload bits; a 48-bit pointer, a 32-bit integer, or a small tag all fit in this space. The value stack shrinks from 16 bytes/slot to 8 bytes/slot; the eval loop eliminates one struct-member access per arithmetic op.

**Inspired by.** LuaJIT and JavaScriptCore's NaN-boxing.

**Why it fits Pepper.** With a 16,384-slot stack, the stack alone is 256 KB. NaN-boxing reduces it to 128 KB and doubles effective stack cache reuse. This technique was specifically designed for single-threaded, stack-based bytecode interpreters. The tradeoff: integers must fit in 32 bits rather than 64 bits, which is a real semantic change — acceptable for an educational language and worth documenting as a concrete trade-off lesson. The change is entirely confined to `value.h` and macro call sites.

**Implementation notes.** Define `typedef uint64_t Value`. Define `QNAN_BASE`, tag constants, and all `IS_/AS_/BOOL_VAL/INT_VAL/FLOAT_VAL/OBJ_VAL` macros as bit operations. Update all approximately 150 macro usages across `vm.c`, `object.c`, `compiler.c`, stdlib. Decide on integer width: 32-bit payload is simpler; 48-bit preserves more range. Add `static_assert` that user-space pointers fit in 48 bits. Approximately 200-250 lines changed. Recommend as a single atomic commit with thorough test run.

**Effort:** Large. **Priority:** Low.

---

## Theme 7: Tooling, Packaging, and Developer Experience

*Languages surveyed: Rust, Go, Python, JavaScript/Node, Deno, Elm, Zig, Haskell*

---

### 7a. `##` doc-comment convention + `pepper docs` generator

**What it is.** Introduce `##` as a doc-comment token, distinct from the `#` line comment already skipped by the lexer. Any `##` line immediately preceding an `fn`, `breed`, or `trick` declaration is attached to that declaration's AST node. A new `pepper docs` subcommand walks the parsed AST, collects doc-comment nodes, and emits a self-contained HTML file (or Markdown) listing all public functions and breeds with their signatures, type annotations, and prose descriptions.

**Inspired by.** Rustdoc (`///` triple-slash); Go godoc (plain `//` immediately before a decl); Python pdoc3 (docstrings).

**Why it fits Pepper.** Pepper's value is educational clarity — students and tutorial-writers need inline documentation to go with examples. The `##` convention is visually distinct from `#` (mirrors `//` vs `///` in Rust) and requires no new syntax keywords. The generated HTML page can use dog-themed section headers ("Functions in this pack," "Breeds in this kennel") that reinforce the language's personality without causing code-writing friction.

```poodle
## Returns the nth Fibonacci number iteratively.
## Example:
##   bark(fib(10))  # => 55
fn fib(n: int): int:
    # ...

## A two-dimensional point with integer coordinates.
breed Point:
    x: int
    y: int
    ## Computes the squared Euclidean distance from the origin.
    trick dist_sq(): int:
        fetch paw.x * paw.x + paw.y * paw.y
```

**Implementation notes.** Lexer: when `#` is seen, peek at the next character; if also `#`, scan to end of line and return `TOKEN_DOC_COMMENT` with payload after the two hashes. Parser: at the top of `parse_fn`, `parse_breed`, and `parse_trick`, collect pending `TOKEN_DOC_COMMENT` tokens and attach concatenated text to the new AST node via a `char* doc_comment` field. New module `src/docgen/docgen.c` (~400 lines): recursive AST walker collecting fn/breed/trick nodes, formatting type signatures using existing `type_name_full()` API, emitting HTML. New `pepper docs` subcommand in `main.c`. No compiler or VM changes.

**Effort:** Medium. **Priority:** High.

---

### 7b. `pepper test` — file-based test runner with dog-report output

**What it is.** A `pepper test` subcommand that discovers all files matching `*_test.poodle`, executes each function whose name begins with `test_`, and reports results in dog-themed output. A new built-in function `nose(condition: bool, message: str)` — a dog's nose is its primary verification organ — records assertion results without aborting (unlike a panic). A `sniff_snap(name: str, value: str)` function enables snapshot testing: records on first run, diffs on subsequent runs. The runner is the framework — no imports, no base classes, no configuration files.

**Inspired by.** Go `go test` (convention-over-config, `Test*` prefix); pytest (autodiscovery, per-test pass/fail); Zig `zig test` (built-in `std.testing.expect`).

**Why it fits Pepper.** An educational language needs zero-setup, one-command, instant feedback testing. The dog-themed output (`WOOF` / `RUH-ROH` / "Good dog!" / "Bad dog!") is uniquely Pepper's and makes test output genuinely delightful for students.

```poodle
# math_test.poodle
retrieve math

fn test_abs_positive():
    nose(math.abs(5) == 5, "abs(5) should be 5")

fn test_abs_negative():
    nose(math.abs(-3) == 3, "abs(-3) should be 3")
```

```
  sniffing math_test.poodle...
    WOOF  test_abs_positive  (0.001s)
    WOOF  test_abs_negative  (0.001s)

Good dog! 2/2 tests passed.
```

**Implementation notes.** Register `nose(condition: bool, message: str): void` as a builtin native in `vm.c` alongside `bark`. Store `(pass_count, fail_count, last_failure_message)` in a test context struct attached to the VM. Register `sniff_snap()` with a sidecar file reader/writer. New `src/testrunner/testrunner.c` (~250 lines): walk directory tree collecting `*_test.poodle` files, parse and check each, find `fn test_*` nodes, compile and execute each test function, collect results, print. New `pepper test` subcommand in `main.c`. No new opcodes or VM changes.

**Effort:** Medium. **Priority:** High.

---

### 7c. LSP MVP via `pepper lsp` stdio JSON-RPC — diagnostics only

**What it is.** A `pepper lsp` subcommand speaking JSON-RPC 2.0 over stdin/stdout, implementing only the four message types needed for inline diagnostics: `initialize`, `textDocument/didOpen`, `textDocument/didChange`, and `textDocument/publishDiagnostics`. When an editor sends `didOpen` or `didChange`, the server runs Pepper's existing parse + type-check pipeline on the in-memory document content, collects the `ParseError` and `TypeErrorInfo` arrays, and sends `publishDiagnostics`. No execution path is involved.

**Inspired by.** gopls (started as a minimal pass-diagnostics-on-save server); clangd; rust-analyzer.

**Why it fits Pepper.** Pepper's `Diagnostic` struct already has exact line/column/length fields and a `suggestion` field — everything the LSP `Diagnostic` object needs. An educational language that shows type errors inline as students type is dramatically more accessible than one that requires a compile-run cycle. The entire server is a JSON-RPC dispatcher (~400 lines of C) plus a translation layer (~100 lines). No new language features, no new AST nodes, no new opcodes.

**Implementation notes.** New `src/lsp/lsp.c`: minimal hand-rolled JSON emitter (~80 lines) and reader for the four message types (~120 lines). Server main loop: read Content-Length header, read JSON body, dispatch by `method`. For `didOpen`/`didChange`: extract `text`, run `parse + check`, collect errors, emit `publishDiagnostics`. LSP `Diagnostic` mapping: `ParseError.line → range.start.line - 1` (0-indexed), `ParseError.length → range.end.character offset`, `Diagnostic.suggestion → relatedInformation`. No compiler or VM execution — parse + check only. Test by piping JSON-RPC messages via a shell script.

**Effort:** Medium. **Priority:** Medium.

---

### 7d. Single-binary WASM playground: `pepper export --html`

**What it is.** A `pepper export --html program.poodle > program.html` subcommand that produces a self-contained HTML file embedding a WASM build of the Pepper interpreter (compiled with Emscripten, with `io_mod.c` replaced by a stub) and running entirely in the browser, offline, shareable as an email attachment or link. The UI is dog-themed: the Run button labeled "Fetch!", the output area labeled "Bark output:", the error area labeled "Ruh-roh!".

**Inspired by.** The Rust Playground; Elm Reactor; Kotlin Playground.

**Why it fits Pepper.** The single highest barrier to educational adoption is setup friction. A shareable HTML file eliminates that barrier entirely. Emscripten targets C17 with full POSIX emulation; Pepper's VM has no OS-level dependencies except in `io_mod.c`. The WASM export also doubles as a distribution story: a single HTML file that runs Pepper programs is a compelling demo artifact for a language README.

**Implementation notes.** Emscripten build target: new CMake option `PEPPER_WASM=ON`. Export a C function `pepper_eval(const char* source, char* stdout_buf, int stdout_size, char* stderr_buf, int stderr_size)`. New `src/export/export.c` (~200 lines): reads a `.poodle` source file and a baked-in HTML template (stored as a C string via `configure_file`), substitutes `WASM_BASE64` and `SOURCE_CONTENT`, writes to stdout. WASM blob baked into the `pepper` binary at build time as a static byte array (via `xxd -i` or CMake `file(READ ...)`). The `pepper export` subcommand does not require Emscripten at export time — the WASM is compiled once and bundled. No changes to the Pepper language, parser, checker, compiler, or VM.

**Effort:** Large. **Priority:** Medium.

---

## Theme 8: Syntax and Semantic Niceties

*Languages surveyed: Rust, Swift, Go, Python, Kotlin, Java, Elixir, Elm, OCaml, Zig*

---

### 8a. Labeled `sit`/`stay` for nested loops

**What it is.** Allow a `loop` to be prefixed with a label (an identifier followed by `:`), and allow `sit` and `stay` to name a label to target an outer loop directly. Without a label, `sit`/`stay` behave exactly as today (innermost loop). Without labels, Pepper already forces programmers to use `mut should_break: bool` flag patterns for nested-loop break-out.

**Inspired by.** Rust labeled loops (`'outer: loop { break 'outer; }`); Java labeled `break`/`continue`; Kotlin `@label` syntax.

**Why it fits Pepper.** The pain point is documented in Pepper's own `stress_control_flow.poodle`. This is a common pattern in algorithmic programs — graph search, matrix scanning, puzzle solving. Labels are identifiers without dog-theming, consistent with Pepper's convention (types, operators, labels stay conventional; only action keywords are themed). No new opcodes needed.

```poodle
# Label a loop with 'name:' prefix
outer:
    loop i in 0..10:
        loop j in 0..10:
            sniff i * 10 + j == 37:
                sit outer      # exits the 'outer' loop entirely

# stay with label: skip to next iteration of labeled loop
search:
    loop row in 0..HEIGHT:
        loop col in 0..WIDTH:
            sniff grid[row][col] == wall:
                stay search   # skip to next row
```

**Implementation notes.** Lexer: labels are `TOKEN_IDENTIFIER` followed by `TOKEN_COLON` at the statement level — unambiguous with dict literals and named arguments because those only appear in expression context. Parser: detect `IDENTIFIER COLON loop` pattern in `parse_statement()`, store the label name on the loop node (add a `label` Token field to loop structs in `ast.h`). For `sit`/`stay`, parse an optional `IDENTIFIER` after the token. Checker: verify the label name refers to an enclosing loop in the current function scope (not crossing function boundaries). Add a label stack to the `Checker` struct, push on loop entry, pop on loop exit. Compiler: extend the loop stack (already maintained for `sit`/`stay` patching) with an optional label. No new opcodes needed.

**Effort:** Small. **Priority:** High.

---

### 8b. `sniff`-as-expression (if-expression)

**What it is.** Allow a `sniff`/`else` chain to appear in expression position (inside parentheses) yielding the value of the taken branch. Both branches must be present and produce the same type. Syntax: `(sniff cond: value_a else: value_b)`. Multi-arm form with `esniff` is also allowed inside parens.

**Inspired by.** Kotlin `if`-as-expression; Rust `if`-as-expression; OCaml `if/then/else` expression.

**Why it fits Pepper.** Today, computing a value conditionally requires 4-6 lines: declare a `mut` binding with a dummy value, then `sniff`/`else` to overwrite it. A `sniff`-expression eliminates that `mut` noise and makes the intent clear. No VM changes: the `OP_JUMP_IF_FALSE`/`OP_JUMP` pairs already leave values on the stack.

```poodle
# Inline conditional expression (parenthesized)
let grade: str = (sniff score >= 90: "A" else: "B")
let abs_val: int = (sniff n >= 0: n else: 0 - n)
bark(f"result: {(sniff x > 0: x else: 0 - x)}")

# Multi-arm form
let category: str = (
    sniff score >= 90: "A"
    esniff score >= 80: "B"
    esniff score >= 70: "C"
    else: "F"
)
```

**Implementation notes.** Parser: in `parse_primary()`, when `TOKEN_LEFT_PAREN` is followed by `TOKEN_SNIFF`, enter `sniff`-expression parsing mode. Inside parens, parse `sniff expr: expr` then optional `esniff expr: expr` arms then `else: expr`. Return `NODE_IF_EXPR`. Checker: both branches must have the same non-void type. Compiler: reuse existing if/else compile path — difference is that branch bodies emit an expression result onto the stack rather than a statement block. `else` is required, ensuring a value is always produced. VM: no changes.

**Effort:** Small. **Priority:** High.

---

### 8c. `heel` — guaranteed cleanup on scope exit (defer)

**What it is.** A `heel` statement schedules a void expression-statement to execute when the enclosing function scope exits, whether via a normal `fetch`, a `sit` in an enclosing loop, or a runtime error unwind. Multiple `heel` statements execute in reverse registration order (LIFO). `heel` is dog-themed: a heeling dog follows reliably at your side until dismissed, then releases — exactly what defer does. Pepper's io module explicitly warns "Always call `close()` when done" — `heel` is the missing mechanism.

**Inspired by.** Go `defer`; Zig `defer`; Swift `defer`.

**Why it fits Pepper.** Without defer, every file-handling function needs multiple exit paths that each manually call `close()`. The pattern applies to: releasing IO handles, resetting global state in tests, and any "undo" operation. `heel` is the best available dog-themed word for this concept.

```poodle
fn process_file(path: str): str:
    let handle: int = open(path, "r")
    heel close(handle)      # runs when process_file exits, no matter how
    let content: str = read(handle)
    fetch content           # close(handle) executes here, after content is read

# Multiple heels execute in reverse order
fn multi_cleanup():
    heel bark("cleanup 3")  # runs third
    heel bark("cleanup 2")  # runs second
    heel bark("cleanup 1")  # runs first
    bark("working")
    # Output: working / cleanup 1 / cleanup 2 / cleanup 3

# Works with early fetch
fn validated_read(path: str): str:
    let handle: int = open(path, "r")
    heel close(handle)          # guaranteed even if we fetch early
    sniff handle == 0 - 1:
        fetch ""                # close() still runs
    fetch read(handle)
```

**Implementation notes.** Keyword: add `TOKEN_HEEL`. Add `NODE_HEEL` to `ast.h` with a single `expr` child. Parser: `parse_statement()` recognizes `TOKEN_HEEL`, parses a single void expression-statement as the deferred body. Checker: verify the deferred expression is void-typed; deferred expressions cannot contain `fetch`/`sit`/`stay`. Compiler: introduce a per-function "deferred list" in the compiler state. At each `OP_RETURN` site, emit deferred calls in reverse order (inline the deferred call bytecode at each return site for v1 simplicity). `heel` inside a generator or coroutine body requires care to handle suspension points. Main effort: compiler frame infrastructure for deferred-list tracking and emission at all return sites.

**Effort:** Medium. **Priority:** Medium.

---

### 8d. Exhaustive `dig` without mandatory `else` (when statically provable)

**What it is.** Phase 1: a checker-level warning when `else:` is unreachable — i.e., a `bone _:` wildcard arm already covers all remaining cases. Phase 2: accept `dig` blocks that end with `bone _:` in place of `else:`, making `else:` optional when a wildcard is the terminal arm. This preserves educational explicitness while eliminating dead-code noise.

**Inspired by.** Rust `match` exhaustiveness; Swift `switch` exhaustiveness; Elm `case` expressions.

**Why it fits Pepper.** Today, writing `bone _: bark("other")` followed by `else: bark("unreachable")` produces dead code with no warning. Teaching "the compiler knows when your match is complete" is a more powerful lesson than "always write else." Phase 1 is entirely additive — no grammar change.

```poodle
# Phase 1: checker warning on unreachable else
dig code:
    bone 200:
        bark("OK")
    bone _:
        bark("other")     # wildcard covers everything
    else:
        bark("unreachable") # WARNING: this else is unreachable

# Phase 2: optional else when bone _ is final arm
dig code:
    bone 200:
        bark("OK")
    bone _:
        bark("other")     # no else: needed
```

**Implementation notes.** Phase 1 (checker warning, no parser change): in `check_node()` for `NODE_DIG`, after validating all bone arms, check if the last bone arm is `BONE_WILDCARD` or `BONE_BINDING` without a guard. If so and `else_body` exists and is non-empty, emit `DIAG_WARNING`: "else arm is unreachable — bone _ already covers all remaining cases." Entirely additive. Phase 2 (optional else): in `parse_dig_statement()`, after parsing all bone arms, if current token is not `TOKEN_ELSE` but the last bone arm is a wildcard or unconditional binder, synthesize a `NULL` else_body instead of raising a parse error. Phase 1 is "small" effort; Phase 2 adds another small increment.

**Effort:** Small. **Priority:** Medium.

---

### 8e. "Did you mean?" identifier diagnostics via edit distance

**What it is.** When the checker encounters an undefined identifier, it computes the Levenshtein distance between the unknown name and all names in scope (locals, globals, functions, breed names, keywords). If the closest match is within edit distance 2 and meaningfully closer than the second-best, it appends "Did you mean `<name>`?" to the existing diagnostic `suggestion` field. For member access errors, the candidate set is the method name list for that type.

**Inspired by.** Rust compiler (`did you mean 'fetch'?`); Elm's famously friendly error messages; Clang's typo correction; Python 3.10+ `NameError` suggestions.

**Why it fits Pepper.** Pepper's diagnostic system already has a `suggestion` field in the `Diagnostic` struct and already uses it in `pick_type_suggestion()` — but that function only handles a handful of hardcoded type-mismatch patterns. It produces no suggestions for undefined names or misspelled keywords. For an educational language where learners are frequently making typos, this gap is highly visible. The implementation is self-contained in the checker's error reporting path, requires no new AST nodes or VM changes.

```
# Example error output with did-you-mean:
error: undefined variable 'fecth'
 --> demo.poodle:3:12
 = help: Did you mean `fetch`?

# Wrong method name on array:
# arr.lenght()  -->  error: 'lenght' is not a method on [int]
#  = help: Did you mean `length`?
```

**Implementation notes.** Add a static `levenshtein(a, alen, b, blen)` function in `checker.c` (or a new `src/common/editdist.c`). Classic O(m×n) DP algorithm with a stack-allocated matrix — adequate for names up to 64 chars. In the checker's error-emission path for "undefined variable" and "unknown method" errors: collect candidate names by iterating the active symbol tables, functions table, and breeds table; compute Levenshtein distance to each; pick best candidate if distance ≤ 2 and strictly better than second-best; format as "Did you mean `%s`?" and assign to the `Diagnostic.suggestion` field. The `pick_type_suggestion()` function can fall through to this general mechanism after existing hardcoded checks fail. Approximately 80 lines total.

**Effort:** Small. **Priority:** High.

---

## Recommended Next Bets

These six ideas have the best combination of educational value, identity preservation, and feasibility for near-term implementation. They sequence naturally from lowest to highest implementation complexity.

### Bet 1: Compile-time niceties (small, high payoff)

Start with **`@const` constant folding** (§5a), **cached codepoint count** (§6a), **"did you mean?" diagnostics** (§8e), and **labeled `sit`/`stay`** (§8a). Each is self-contained, touches ≤250 lines, requires no new language concepts, and delivers immediate quality-of-life improvements. The diagnostic improvements directly serve Pepper's educational mission: a learner whose typo gets a helpful suggestion is less likely to give up.

### Bet 2: Tooling that multiplies all other work

**`pepper docs`** (§7a) and **`pepper test`** (§7b) are the highest-leverage tooling investments because they make every other feature easier to learn and verify. `pepper test` with `nose()` creates a feedback loop that motivates better language features; `pepper docs` with `##` makes the stdlib and examples self-documenting. Neither requires any language changes. They can ship in parallel with language work.

### Bet 3: Array comprehensions + pipe operator + `sniff`-expression (functional ergonomics, no new types)

**Array comprehensions** (§3a), the **pipe operator `|>`** (§3b), and **`sniff`-as-expression** (§8b) form a cluster that dramatically improves expressiveness without introducing any new types, any new VM objects, or any new memory management concerns. They compose: `[sniff x > 0 then x else 0 - x loop x in vals] |> arr_sum`. All three desugar at the compiler level with no new opcodes. The pipe operator in particular is a <120 line change that unlocks a fundamentally different programming style.

### Bet 4: `scent` tagged variants + exhaustive `dig` (sum types, natural next step from `dig/bone`)

**Tagged variants via `scent`** (§2a) is the natural completion of what `dig/bone` already does. Pepper already has `bone is T` dispatch and the open-world inheritance model; `scent` adds the closed-world exhaustiveness that makes `dig` as powerful as Rust's `match`. This is the single feature that does the most to close the expressiveness gap with other statically-typed languages, requires no new VM opcodes, and teaches a high-value concept (algebraic data types and exhaustive pattern matching) that transfers directly to Rust, OCaml, and Haskell.

### Bet 5: `result[T]` + `snag` (error handling, the most-requested gap)

**`result[T]` with `dig/bone` destructuring and the `snag` propagation operator** (§1a) is identified in `02-LANGUAGE-IMPROVEMENTS.md` as the single most critical language gap. It is large effort but the design is well-grounded (Rust's `?` operator and Zig's error unions are proven), fits the existing type syntax conventions exactly, and makes the entire stdlib safer. It should follow `scent` (§2a) because the `good`/`bad` bone arms in `result[T]` are conceptually easier to explain once students already understand tagged variant exhaustiveness.

### Bet 6: `wag` generator functions (lazy sequences, educational and composable)

**Generator functions via `wag`** (§3c) deliver the biggest educational payoff in the functional theme: students can write infinite sequences (Fibonacci, primes), pipeline stages, and custom iterators without allocating giant intermediate arrays. The implementation is concentrated in the VM's frame-save/restore mechanism (~250 lines), but the external API is just `loop x in fibonacci():` — exactly the existing loop syntax. Once generators exist, they compose naturally with array comprehensions (§3a), the pipe operator (§3b), and the `result[T]` pattern (§1a), making them a high-leverage building block for the language's long-term expressiveness.

---

*Ideas marked Experimental (§4c) or with effort Large and priority Low (§6e NaN-boxing) are worth revisiting only after the core language gaps in `02-LANGUAGE-IMPROVEMENTS.md` are fully closed. The concurrency ideas (§4b coroutines, §4c pack scheduler) are intellectually compelling and achievable in a single-threaded VM, but they require generators first and should be deferred until the language's type system and error-handling story are complete.*
