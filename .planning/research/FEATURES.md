# Feature Research: v1.1 Language Completeness

**Domain:** Compiled programming language with custom bytecode VM (Pepper v1.1)
**Researched:** 2026-02-26
**Confidence:** HIGH (well-established domain; all seven features have extensive prior art in compiled languages)

## Scope

This document covers ONLY the seven features being added in v1.1. Everything from v1.0 (variables, functions, closures, arrays, strings, breeds, modules, REPL, etc.) is already shipped and not discussed here.

**Features under research:**
1. Dictionaries (typed maps)
2. Sets (typed sets)
3. Tuples (immutable heterogeneous collections)
4. Matrices (2D numeric arrays)
5. Default parameter values
6. Pattern matching (extending `sniff`)
7. Single inheritance with trick overriding (virtual dispatch)

---

## Feature Landscape

### Table Stakes (Users Expect These)

For a language advertising "rich data structures, pattern matching, and breed inheritance" (the v1.1 tagline), these are the operations users will try immediately and be confused if missing.

#### 1. Dictionaries

| Feature | Why Expected | Complexity | Notes |
|---------|--------------|------------|-------|
| Dict literal syntax `{key: value, ...}` | Every language with dicts has literal creation | MEDIUM | Requires new AST node, lexer already has `{`/`}` tokens. Type syntax: `dict[str, int]` |
| Get by key `d[key]` | Fundamental access pattern | LOW | Reuse existing `OP_INDEX_GET` opcode with dict-aware dispatch |
| Set by key `d[key] = value` | Fundamental mutation | LOW | Reuse existing `OP_INDEX_SET` opcode with dict-aware dispatch |
| Check key existence `d.has(key)` | Must test before access or handle missing keys | LOW | Method dispatch on dict object, returns bool |
| Delete key `d.remove(key)` | Collection must be shrinkable | LOW | Method returning removed value or void |
| Get keys `d.keys()` | Iteration over dicts requires key access | MEDIUM | Returns `[K]` array. Requires creating array from dict internals |
| Get values `d.values()` | Complement to keys() | MEDIUM | Returns `[V]` array |
| Length `d.length()` | Universal collection operation | LOW | Return count of live entries |
| Typed keys and values | Pepper is statically typed -- dict types must be checked | MEDIUM | Type annotation `dict[K, V]`. Key types limited to hashable: `int`, `float`, `str`, `bool` |
| Iteration `loop k, v in d:` | Dicts must be iterable | HIGH | Requires two-variable loop unpacking. Could defer to `loop k in d.keys():` as workaround |
| Default value on missing key | Avoid runtime error on missing key | LOW | `d.get(key, default)` method pattern (Python-style) |

#### 2. Sets

| Feature | Why Expected | Complexity | Notes |
|---------|--------------|------------|-------|
| Set literal syntax `{value, value, ...}` | Standard creation pattern | MEDIUM | Ambiguous with dict `{}` -- needs disambiguation. Empty set needs explicit `set[int]()` or similar |
| Add element `s.add(value)` | Fundamental mutation | LOW | Insert into hash set |
| Remove element `s.remove(value)` | Collection must be shrinkable | LOW | Delete from hash set |
| Membership test `s.has(value)` or `value in s` | Primary use case for sets | LOW | Hash lookup returning bool |
| Length `s.length()` | Universal collection operation | LOW | Return count of live entries |
| Set operations: union, intersection, difference | Mathematical set operations are the reason sets exist | MEDIUM | `s.union(other)`, `s.intersect(other)`, `s.diff(other)` -- each returns new set |
| Iteration `loop v in s:` | Sets must be iterable | MEDIUM | Iterate over occupied entries in hash table |
| Typed elements | Static typing requires element type annotation | LOW | `set[int]`, `set[str]`, etc. Element types limited to hashable |

#### 3. Tuples

| Feature | Why Expected | Complexity | Notes |
|---------|--------------|------------|-------|
| Tuple literal syntax `(a, b, c)` | Standard creation pattern | MEDIUM | Parentheses already used for grouping -- need disambiguation. Single-element tuple needs trailing comma: `(5,)` |
| Index access `t[0]`, `t[1]` | Must access elements by position | LOW | Reuse `OP_INDEX_GET`. Index must be compile-time constant for type safety (or runtime-checked) |
| Immutability | Tuples are immutable by definition. `t[0] = x` must be a compile error | LOW | Type checker rejects assignment to tuple index |
| Length `t.length()` | Universal collection operation | LOW | Fixed at creation time |
| Heterogeneous types | The entire point of tuples vs arrays | HIGH | Type representation: `(int, str, bool)`. Each position has its own type. Significantly complicates the type checker |
| Tuple unpacking `let (x, y) = t` | Destructuring is table stakes for tuples | HIGH | Requires new parser/compiler support for destructuring patterns |
| Equality comparison | `(1, "a") == (1, "a")` should be true | LOW | Element-wise comparison |

#### 4. Matrices

| Feature | Why Expected | Complexity | Notes |
|---------|--------------|------------|-------|
| Matrix literal syntax `[[1, 2], [3, 4]]` | Natural nested array syntax | MEDIUM | Could be `matrix[[1, 2], [3, 4]]` for explicit typing |
| Element access `m[row][col]` or `m[row, col]` | Fundamental access pattern | LOW | Double-index or comma-separated index |
| Element assignment `m[row][col] = v` | Fundamental mutation | LOW | Same as access pattern |
| Dimensions `m.rows()`, `m.cols()` | Must know matrix shape | LOW | Simple field access |
| Matrix addition/subtraction | Basic linear algebra | MEDIUM | Element-wise ops. Both matrices must have same dimensions |
| Matrix multiplication | The defining matrix operation | MEDIUM | Standard O(n^3) algorithm. Dimension checking: A(m,n) * B(n,p) = C(m,p) |
| Scalar multiplication | Scale a matrix by a constant | LOW | Element-wise multiply |
| Transpose `m.transpose()` | Fundamental matrix operation | LOW | Swap rows and columns |
| Numeric type constraint | Matrices contain numbers only | LOW | Element type restricted to `int` or `float` |

#### 5. Default Parameter Values

| Feature | Why Expected | Complexity | Notes |
|---------|--------------|------------|-------|
| Trailing default values `fn f(a: int, b: int = 5):` | Standard in Python/C++/Kotlin | MEDIUM | Default values must be from rightmost parameters. Compile-time constant expressions only |
| Multiple defaults `fn f(a: int, b: int = 5, c: str = "hi"):` | Natural extension | LOW | Incremental on single default |
| Calling with omitted arguments `f(1)` instead of `f(1, 5)` | The entire point of defaults | MEDIUM | Compiler must emit default value pushes for missing arguments before OP_CALL |
| Type checking of defaults | Default value must match parameter type | LOW | Type checker validates default expression type equals parameter type |
| Non-default before default enforcement | `fn f(a: int = 5, b: int):` must be an error | LOW | Parser/checker validates parameter ordering |

#### 6. Pattern Matching (extending `sniff`)

| Feature | Why Expected | Complexity | Notes |
|---------|--------------|------------|-------|
| Value matching `sniff x: case 1: ... case 2: ...` | Switch/case is fundamental | MEDIUM | Compile to chained equality tests + jumps. More structured than `sniff x == 1:` chains |
| Wildcard/default `case _:` | Must handle unmatched cases | LOW | Compiles to unconditional jump (the else branch) |
| Multiple values per case `case 1, 2, 3:` | Grouping related values | LOW | OR-patterns: compile to multiple equality tests |
| Variable binding in patterns `case x:` | Capture matched value into variable | MEDIUM | Bind the scrutinee to a new local variable in the case body |
| Guard clauses `case x sniff x > 0:` | Conditional refinement | MEDIUM | Additional condition check after pattern match succeeds |
| Type matching `case int:` `case str:` | Discriminate by type at runtime | HIGH | Requires runtime type tags. Useful with inheritance. Pepper is statically typed so this is limited to situations with polymorphic values |

#### 7. Single Inheritance with Trick Overriding

| Feature | Why Expected | Complexity | Notes |
|---------|--------------|------------|-------|
| Inheritance syntax `breed Poodle(Dog):` | Standard single inheritance declaration | LOW | Parser extension for optional superclass name |
| Field inheritance | Subclass gets parent's fields | MEDIUM | Copy parent fields into subclass. Constructor must initialize parent fields |
| Method inheritance | Subclass gets parent's tricks | MEDIUM | Copy parent methods into subclass method table (clox approach: copy-down) |
| Method overriding | Subclass can redefine parent's tricks | LOW | Subclass method replaces parent method in its own table |
| `paw` (self) works in inherited methods | `paw` refers to actual instance, not declaring class | LOW | Already works via instance pointer on stack |
| Constructor inheritance/chaining | Subclass construction initializes parent | HIGH | Needs explicit parent constructor call or automatic field initialization |
| `super` keyword for parent method access | Call overridden parent method | HIGH | Requires tracking superclass reference at compile time. New opcode needed |
| Type compatibility (subclass is-a superclass) | `let d: Dog = Poodle(...)` must work | HIGH | Subtype relationship in type checker. Assignment compatibility check |
| Virtual dispatch | Calling a method on `Dog` variable holding a `Poodle` invokes Poodle's override | LOW (with copy-down) | Copy-down inheritance gets this for free: the instance's class table has the right methods |

---

### Differentiators (Competitive Advantage)

Features that go beyond what users minimally expect and make Pepper v1.1 feel polished.

| Feature | Value Proposition | Complexity | Notes |
|---------|-------------------|------------|-------|
| Dict comprehension `{k: v loop k, v in items}` | Python users love comprehensions. Significant productivity boost | HIGH | Requires new expression form in parser. Defer to v1.2 |
| Set operations as operators `s1 \| s2`, `s1 & s2` | Mathematical notation is intuitive | LOW | Map `\|` to union, `&` to intersection. Requires operator overloading for set type specifically |
| Named tuple fields `(name: str, age: int)` | Self-documenting tuples | MEDIUM | Blurs line with breed. Consider if this adds value beyond what breeds already provide |
| Pattern matching with destructuring `case (x, y):` | Decompose tuples in match arms | HIGH | Combines tuple unpacking with pattern matching. Very ergonomic but complex to compile |
| Matrix slicing `m[0:2, 1:3]` | NumPy-style submatrix extraction | HIGH | Range syntax in index position. Significant parser/compiler work |
| `is` type check operator | `x is Dog` returns bool for type testing | LOW | Simple opcode that checks instance's class chain |
| Exhaustiveness checking in pattern match | Compiler warns if cases don't cover all possibilities | HIGH | Requires tracking all possible values/types. Defer to v1.2+ |
| Dict/set literal in f-strings | `bark(f"scores: {scores}")` with nice formatting | LOW | Requires `value_to_string` support for new types. Already have the f-string machinery |

---

### Anti-Features (Commonly Requested, Often Problematic)

Features that seem useful for v1.1 but should be explicitly avoided.

| Feature | Why Requested | Why Problematic | Alternative |
|---------|---------------|-----------------|-------------|
| Ordered dicts (insertion order) | Python 3.7+ dicts are ordered | Significant implementation complexity. Open-addressing hash tables don't preserve order without extra bookkeeping (linked list or separate order array) | Unordered dicts for v1.1. If order needed, use `d.keys()` and sort. Consider ordered dicts for v1.2 |
| Frozen/immutable dicts | "I want a dict I can't modify" | Adds a second dict type, complicates type system, confuses users about when to use which | Use `let` binding. `let d: dict[str, int] = {...}` -- the variable is immutable but dict contents are mutable. True frozen dicts can come later |
| Hash protocol for user types | "I want my breed as a dict key" | Requires user-defined `hash()` and `eq()` methods, hash consistency guarantees, deep equality semantics | Restrict dict/set keys to primitive hashable types (`int`, `float`, `str`, `bool`) for v1.1. User-type keys in v1.2+ |
| Multiple inheritance | "breed Labradoodle(Labrador, Poodle):" | Diamond problem, MRO complexity. Already scoped out in PROJECT.md | Single inheritance only. Composition over inheritance. Consider interfaces/traits in v2 |
| Abstract methods / pure virtual | "Force subclasses to implement a method" | Requires compile-time enforcement across separate compilation units. Complicates module system | Runtime error if unimplemented method called. Document the pattern; add `abstract` modifier in v2 |
| Pattern matching on nested structures | `case {key: (x, y)}:` | Exponential compilation complexity. Decision tree compilation for nested patterns is research-grade | Support flat patterns only (value matching, type matching, variable binding). Nested patterns in v2 |
| Generic/parameterized collections | `dict[K, V]` where K and V are type parameters | Full generics is a v2 feature. The built-in collections have hard-coded type parameters | Dict, set, tuple, matrix have built-in type parameterization handled by the compiler, not a general generics system |
| Sparse matrices | "Most of my matrix is zeros" | Completely different data structure (CSR/CSC format). Two implementations to maintain | Dense matrices only. Pepper isn't a scientific computing language |
| Tuple mutation `t[0] = x` | "Why can't I update a tuple?" | Violates immutability contract. If you want mutation, use an array | Tuples are immutable. Create a new tuple with the changed value: `let t2 = (new_val, t[1], t[2])` |

---

## Standard Operations by Feature

### Dictionary Operations (Complete API)

```
# Creation
let d: dict[str, int] = {"alice": 90, "bob": 85}
let empty: dict[str, int] = {}

# Access
d["alice"]           # 90 (runtime error if missing)
d.get("alice", 0)    # 90 (returns default if missing)
d.has("alice")       # good (true)

# Mutation
d["carol"] = 95      # insert
d["alice"] = 92      # update
d.remove("bob")      # delete, returns removed value

# Inspection
d.length()           # number of entries
d.keys()             # [str] array of keys
d.values()           # [int] array of values

# Iteration
loop k in d.keys():
    bark(f"{k}: {d[k]}")
```

**Implementation notes:**
- Underlying data structure: open-addressing hash table (Pepper already has `Table` in `common/table.h`)
- The existing `Table` stores `const char*` keys with `void*` values -- a new `ObjDict` needs `Value` keys and `Value` values
- Hashing: reuse FNV-1a for strings, direct hash for int/bool, bit-cast hash for float
- Key type restriction: `int`, `float`, `str`, `bool` only (hashable primitives)
- New ObjType: `OBJ_DICT`
- New AST node: `NODE_DICT_LITERAL`
- New type kind: `TYPE_DICT` with `key_type` and `value_type`

### Set Operations (Complete API)

```
# Creation
let s: set[int] = {1, 2, 3}
let empty: set[str] = set[str]()     # explicit empty set (avoids {} ambiguity)

# Mutation
s.add(4)             # insert element
s.remove(2)          # remove element

# Query
s.has(3)             # good (true)
s.length()           # number of elements

# Set algebra
let a: set[int] = {1, 2, 3}
let b: set[int] = {2, 3, 4}
a.union(b)           # {1, 2, 3, 4}
a.intersect(b)       # {2, 3}
a.diff(b)            # {1}

# Iteration
loop v in s:
    bark(v)
```

**Implementation notes:**
- A set is a dict with dummy/sentinel values (classic approach). Internally, `ObjSet` wraps a hash table storing only keys
- Alternatively, `ObjSet` can share the same hash table implementation as `ObjDict` with a flag indicating "set mode"
- New ObjType: `OBJ_SET`
- New AST node: `NODE_SET_LITERAL`
- New type kind: `TYPE_SET` with `element_type`
- Literal syntax disambiguation: `{1, 2}` is a set, `{"a": 1}` is a dict, `{}` defaults to empty dict (require `set[T]()` for empty set)

### Tuple Operations (Complete API)

```
# Creation
let t: (int, str, bool) = (42, "hello", good)
let single: (int,) = (5,)          # trailing comma for single-element

# Access
t[0]                 # 42 (int)
t[1]                 # "hello" (str)
t[2]                 # good (bool)

# Destructuring
let (x, y, z) = t   # x=42, y="hello", z=good

# Properties
t.length()           # 3

# Equality
(1, "a") == (1, "a")  # good

# Immutability
t[0] = 99            # COMPILE ERROR: cannot assign to tuple element
```

**Implementation notes:**
- Tuples are fixed-size, immutable, heap-allocated arrays of Values with per-position type information
- New ObjType: `OBJ_TUPLE`
- New AST node: `NODE_TUPLE_LITERAL`
- New type kind: `TYPE_TUPLE` with `element_types` array and `element_count`
- The type checker must track the type of EACH position: `(int, str)` is different from `(str, int)`
- Index access type depends on the index value: `t[0]` has type `int`, `t[1]` has type `str` -- only works with compile-time constant indices for full type safety. Runtime indices would require returning a union type (avoid this -- just require constant indices)
- Destructuring requires new AST pattern: `NODE_TUPLE_PATTERN` as target of `let`/`mut`

### Matrix Operations (Complete API)

```
# Creation
let m: matrix = [[1.0, 2.0, 3.0], [4.0, 5.0, 6.0]]
let z: matrix = matrix(3, 3)        # 3x3 zero matrix
let id: matrix = matrix.identity(3) # 3x3 identity

# Element access
m[0, 1]              # 2.0 (row 0, col 1)
m[0, 1] = 7.0        # set element

# Properties
m.rows()             # 2
m.cols()             # 3

# Arithmetic
let c: matrix = m + m     # element-wise addition
let d: matrix = m * 2.0   # scalar multiplication
let e: matrix = a * b     # matrix multiplication (dimensions must match)
let f: matrix = m - m     # element-wise subtraction

# Operations
m.transpose()        # returns new transposed matrix

# Display
bark(m)              # pretty-printed matrix
```

**Implementation notes:**
- Stored as flat `float` array (row-major) with rows/cols metadata: `ObjMatrix { float* data; int rows; int cols; }`
- `float`-only (no int matrices -- convert on input). Simplifies implementation significantly
- New ObjType: `OBJ_MATRIX`
- New type kind: `TYPE_MATRIX` (no parameterization -- always float)
- Matrix multiplication operator overloading: `*` between two matrices does matrix multiply, `*` between matrix and scalar does element-wise
- Comma-separated index `m[r, c]` requires parser change -- currently `NODE_INDEX` takes single expression
- Alternatively use `m[r][c]` (double index) but this creates intermediate row arrays -- less efficient
- Consider: `m.get(r, c)` and `m.set(r, c, v)` method approach avoids parser changes

### Default Parameter Operations

```
# Single default
fn greet(name: str = "World"):
    bark(f"Hello, {name}!")

greet()              # "Hello, World!"
greet("Pepper")      # "Hello, Pepper!"

# Multiple defaults (must be trailing)
fn range_sum(start: int, end: int, step: int = 1):
    mut total: int = 0
    loop i in start..end:
        total = total + step
    fetch total

range_sum(1, 10)     # step defaults to 1
range_sum(1, 10, 2)  # step = 2

# Error: non-default after default
fn bad(a: int = 5, b: int):   # COMPILE ERROR
    bark(a + b)
```

**Implementation notes:**
- Parser stores default expression in `NODE_PARAM` (extend `param` AST union with optional `default_expr`)
- Type checker validates default expression type matches parameter type
- Compiler strategy: at call site, if fewer arguments than parameters, emit code to push default values for missing trailing parameters before `OP_CALL`
- Alternative compiler strategy (simpler): at function entry, check arity, push defaults for missing slots. This approach uses a new opcode like `OP_DEFAULT_ARG` or checks at `OP_CALL` time
- Best approach for Pepper: have the compiler emit the default value loading at the CALL SITE. The compiler knows the function's defaults (from the AST or a default-value table). Before emitting `OP_CALL`, pad with default values. This avoids any VM changes -- just more bytecode at call sites
- Default expressions should be compile-time constants (int/float/string/bool literals) for v1.1. Arbitrary expressions as defaults add significant complexity

### Pattern Matching Operations

```
# Value matching
sniff x:
    case 1:
        bark("one")
    case 2:
        bark("two")
    case 3, 4, 5:
        bark("three to five")
    case _:
        bark("other")

# Variable binding
sniff compute(x):
    case 0:
        bark("zero result")
    case result:
        bark(f"got {result}")

# Type matching (with inheritance)
sniff animal:
    case Dog:
        bark("woof!")
    case Cat:
        bark("meow!")
    case _:
        bark("unknown animal")

# Guard clauses
sniff score:
    case s sniff s >= 90:
        bark("A")
    case s sniff s >= 80:
        bark("B")
    case _:
        bark("below B")
```

**Implementation notes:**
- Extends existing `sniff` keyword -- no new keyword needed
- Current `sniff` compiles to `OP_JUMP_IF_FALSE` chains. Pattern matching compiles to similar jump chains but with equality/type checks instead of boolean conditions
- Syntax: `sniff <scrutinee>:` followed by `case <pattern>:` blocks. Distinguish from current `sniff <condition>:` by whether the expression is followed by `:` + INDENT + `case` or `:` + INDENT + statements
- New AST node: `NODE_MATCH` with scrutinee, cases array
- New AST node: `NODE_CASE` with pattern, optional guard, body
- Compilation: evaluate scrutinee once (store in temp local), then for each case: emit equality check / type check, jump over body if no match, fall through on match
- Type matching requires runtime type checking: for breed instances, check the class chain. New opcode `OP_IS_TYPE` or reuse `OP_EQUAL` with class comparison
- Exhaustiveness checking is a differentiator, not table stakes. Defer to v1.2

### Inheritance Operations

```
# Base breed
breed Animal:
    name: str
    age: int

    trick speak() -> str:
        fetch "..."

    trick describe() -> str:
        fetch f"{paw.name} is {paw.age} years old"

# Derived breed
breed Dog(Animal):
    breed_name: str    # new field specific to Dog

    trick speak() -> str:    # override
        fetch "Woof!"

    trick fetch_ball() -> str:    # new method
        fetch f"{paw.name} fetches the ball!"

# Usage
let dog: Dog = Dog(name: "Rex", age: 5, breed_name: "Labrador")
bark(dog.speak())       # "Woof!" (overridden)
bark(dog.describe())    # "Rex is 5 years old" (inherited)
bark(dog.fetch_ball())  # "Rex fetches the ball!" (new method)

# Polymorphism
let animal: Animal = dog    # subtype assignment
bark(animal.speak())        # "Woof!" (virtual dispatch via copy-down)

# Super calls
breed GuideDog(Dog):
    trick speak() -> str:
        let base: str = super.speak()
        fetch f"{base} (friendly)"
```

**Implementation notes:**
- Method copying (copy-down) approach from Crafting Interpreters: when subclass is declared, copy all parent methods into subclass method table. Subclass methods overwrite parent entries. No vtable pointer chasing at runtime
- `ObjClass` needs a `superclass` pointer for: (a) `super` resolution, (b) field inheritance, (c) type checking
- Field inheritance: subclass constructor must accept parent fields + own fields. Field order: parent fields first, then subclass fields
- `super` keyword: new token `TOKEN_SUPER`. At compile time, resolve to the lexically enclosing class's superclass. Emit `OP_SUPER_INVOKE` with method name -- look up method in superclass's method table, not the instance's class table
- Type compatibility: in the type checker, `Dog` is assignable to `Animal`. Check by walking the superclass chain
- New opcodes: `OP_INHERIT` (copy parent methods into child table at class creation time), `OP_SUPER_INVOKE` (look up method in superclass)

---

## Feature Dependencies

```
[Hash Infrastructure] (value hashing for non-string keys)
    |
    |--- required by ---> [Dictionaries]
    |                          |
    |                          |--- shared hash table ---> [Sets]
    |
    v
[Dictionaries]
    |--- same ObjType pattern ---> [Sets]
    |--- key hashing reused by ---> [Sets]

[Default Parameters]
    |--- independent, no deps (extends existing function machinery)

[Tuples]
    |--- independent of dicts/sets
    |--- enhances ---> [Pattern Matching] (destructuring in match arms)

[Matrices]
    |--- independent of other features
    |--- benefits from ---> [Tuples] (returning dimensions as tuple)

[Pattern Matching]
    |--- benefits from ---> [Inheritance] (type-based matching on breed hierarchy)
    |--- benefits from ---> [Tuples] (tuple destructuring in patterns)
    |--- CONFLICTS with simultaneous implementation of ---> [Inheritance]
    |    (both modify sniff/conditional compilation, high risk of interference)

[Single Inheritance]
    |--- requires ---> [Existing breed system]
    |--- enhances ---> [Pattern Matching] (enables type-based case arms)
```

### Dependency Notes

- **Dicts require value-based hashing**: The existing `Table` in `common/table.h` hashes `const char*` keys only. Dictionaries need hashing of `Value` (int, float, bool, string). A new `value_hash(Value v)` function is the foundation. Build this FIRST.
- **Sets depend on dict hash infrastructure**: A set is essentially a dict with sentinel values. Build dicts first, then sets share the hash machinery.
- **Tuples are independent**: No dependency on hashing or other new features. Can be built in any order.
- **Matrices are independent**: Self-contained numeric type. No dependency on other v1.1 features.
- **Default parameters are independent**: Only touches the existing function/call machinery. No dependency on other v1.1 features.
- **Pattern matching benefits from inheritance**: Type-based matching (`case Dog:`) requires the breed hierarchy. Build inheritance before pattern matching for full feature set. However, value-based matching works without inheritance.
- **Pattern matching and inheritance both modify the `sniff` / conditional compilation path**: Building them simultaneously risks merge conflicts and subtle interaction bugs. Sequence them.

---

## Implementation Priority (v1.1 Phasing)

### Phase 1: Foundation + Quick Wins

Build features with no dependencies first, plus the hash infrastructure that unlocks dicts/sets.

- [ ] **Default parameter values** -- Lowest risk, highest immediate user value. Touches only parser + compiler call-site emission. Independent of everything else
- [ ] **Value hashing infrastructure** -- `value_hash(Value v)` function. Foundation for dicts and sets. Small, testable unit

### Phase 2: Core Data Structures

Build the four new collection types.

- [ ] **Dictionaries** -- Highest user demand of any v1.1 feature. Requires value hashing (Phase 1), new ObjDict, new opcodes, type checker support
- [ ] **Sets** -- Shares hash infrastructure with dicts. Build immediately after dicts while context is fresh
- [ ] **Tuples** -- Independent. Requires new type representation (heterogeneous per-position types). Moderate type checker complexity
- [ ] **Matrices** -- Independent. Straightforward dense float array. Lowest language-design risk of the four

### Phase 3: Language Power Features

These features have the highest complexity and benefit from the data structures being stable.

- [ ] **Single inheritance** -- Build before pattern matching so type-based matching is available. Extends ObjClass with superclass pointer, adds method copying
- [ ] **Pattern matching** -- Build last. Benefits from inheritance (type patterns) and tuples (destructuring). Highest overall complexity. Modifies the core conditional compilation path

### Phase Ordering Rationale

1. **Default params first** because it is the simplest feature with the broadest usability impact. Every function benefits.
2. **Dicts before sets** because sets are a strict subset of dict hash machinery. Building dicts first means sets are nearly free.
3. **Tuples before pattern matching** because tuple destructuring in match arms is a natural combination.
4. **Inheritance before pattern matching** because `case Dog:` type patterns require the breed hierarchy to exist.
5. **Pattern matching last** because it interacts with the most other features and benefits from all of them being stable.

---

## Feature Prioritization Matrix

| Feature | User Value | Implementation Cost | Risk | Priority |
|---------|------------|---------------------|------|----------|
| Default parameter values | HIGH | LOW | LOW | P1 |
| Dictionaries | HIGH | HIGH | MEDIUM | P1 |
| Sets | MEDIUM | MEDIUM | LOW | P1 |
| Tuples | MEDIUM | HIGH | MEDIUM | P1 |
| Matrices | LOW | MEDIUM | LOW | P2 |
| Single inheritance | HIGH | HIGH | HIGH | P1 |
| Pattern matching | MEDIUM | HIGH | HIGH | P1 |

**Priority key:**
- P1: Core to v1.1 "language completeness" promise
- P2: Valuable but could slip to v1.2 without breaking the milestone

**Matrices are the only P2 feature.** They are a niche use case (numeric computing) compared to the other six features which are general-purpose language infrastructure. If time pressure hits, matrices can defer without undermining the "complete language" narrative.

---

## Competitor Feature Analysis (v1.1 Features Only)

| Feature | Python | Lua | Nim | Wren | Pepper v1.1 Approach |
|---------|--------|-----|-----|------|---------------------|
| Dictionaries | `dict` built-in, literal `{}` | Tables ARE dicts | `Table[K,V]` | Maps via `Map.new()` | `dict[K, V]` with literal `{k: v}`. Typed keys/values |
| Sets | `set` built-in | No built-in | `HashSet[T]` | No built-in | `set[T]` with literal `{v, v}`. Typed elements |
| Tuples | `tuple` built-in, immutable | No built-in | Tuples via `(a, b)` | No built-in | `(T1, T2, ...)` with destructuring. Typed per-position |
| Matrices | NumPy (external) | No built-in | Via libraries | No built-in | `matrix` built-in. Dense float. Rare for a small language -- differentiator |
| Default params | Yes, any expression | No | Yes, any expression | No | Yes, compile-time constants only for v1.1 |
| Pattern matching | `match` (3.10+) | No | `case` statement | No | Extends `sniff` with `case` arms. Dog-themed pattern matching is unique |
| Inheritance | Multiple + MRO | Prototype-based | Single + interfaces | Single | Single with copy-down method dispatch |

### Key Takeaways

1. **Dictionaries are universal** -- every comparable language has them. Not having them is the biggest gap in Pepper v1.0.
2. **Sets are common but not universal** -- Lua and Wren skip them. Having them puts Pepper ahead of Wren/Lua.
3. **Built-in matrices are rare** -- this is a genuine differentiator. Even Nim relies on external libraries.
4. **Pattern matching via `sniff` extension** is unique branding. Python uses `match`, Nim uses `case`. Pepper reuses its existing keyword with new power.
5. **Copy-down inheritance** (from Crafting Interpreters) is the right approach -- no vtable pointer chasing, simple implementation, correct virtual dispatch semantics.

---

## Sources

- [Crafting Interpreters - Hash Tables](https://craftinginterpreters.com/hash-tables.html) -- FNV-1a hashing, open-addressing implementation (HIGH confidence)
- [Crafting Interpreters - Superclasses](https://craftinginterpreters.com/superclasses.html) -- copy-down inheritance, OP_INHERIT, super calls (HIGH confidence)
- [Crafting Interpreters - Methods and Initializers](https://craftinginterpreters.com/methods-and-initializers.html) -- method dispatch via class method tables (HIGH confidence)
- [Pattern Matching at the Bytecode Level - DockYard](https://dockyard.com/blog/2018/02/27/what-efficient-pattern-matching-looks-like-at-the-bytecode-level) -- BEAM VM select_val pattern, compilation strategy (MEDIUM confidence)
- [Compiling Pattern Matching to Good Decision Trees - Maranget](https://www.cs.tufts.edu/~nr/cs257/archive/luc-maranget/jun08.pdf) -- academic reference for decision tree compilation (HIGH confidence)
- [Tour of a Pattern Matcher: Decision Trees](https://crumbles.blog/posts/2025-11-28-extensible-match-decision-tree.html) -- practical decision tree approach with hash consing optimization (MEDIUM confidence)
- [Set (abstract data type) - Wikipedia](https://en.wikipedia.org/wiki/Set_(abstract_data_type)) -- standard set operations and complexity (HIGH confidence)
- [Introduction to Set Data Structure - GeeksforGeeks](https://www.geeksforgeeks.org/dsa/introduction-to-set-data-structure/) -- hash set operations and performance characteristics (MEDIUM confidence)
- [CPython Internals - Tuple](https://github.com/zpoint/CPython-Internals/blob/master/BasicObject/tuple/tuple.md) -- CPython tuple implementation details (HIGH confidence)
- [Kotlin Default Arguments - Medium](https://medium.com/codex/how-kotlin-supports-default-function-parameters-when-java-does-not-cd3b839b8089) -- compiler overload generation for default params (MEDIUM confidence)
- [Default Arguments in C++ - GeeksforGeeks](https://www.geeksforgeeks.org/cpp/default-arguments-c/) -- trailing-defaults-only constraint (HIGH confidence)
- [Matrix Operations in C - Vaia](https://www.vaia.com/en-us/explanations/computer-science/computer-programming/matrix-operations-in-c/) -- C matrix implementation patterns (MEDIUM confidence)
- Pepper codebase analysis: `src/common/table.c` (existing hash table), `src/vm/object.h` (ObjType enum, Obj hierarchy), `src/vm/value.h` (Value tagged union), `src/checker/checker.h` (PepperType system), `src/compiler/opcode.h` (bytecode instruction set) -- direct code inspection (HIGH confidence)

---
*Feature research for: Pepper v1.1 -- language completeness milestone*
*Researched: 2026-02-26*
