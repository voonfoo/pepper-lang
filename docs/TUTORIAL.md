# Pepper Tutorial

A hands-on walkthrough of the Pepper language. If you want a precise reference,
see [LANGUAGE_REFERENCE.md](LANGUAGE_REFERENCE.md); this is a friendlier tour.

## 0. Build and run

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
build/pepper examples/hello.poodle
```

Run `build/pepper` with no arguments for an interactive REPL, or
`build/pepper yourfile.poodle` to run a script. Source files end in `.poodle`.

## 1. Hello, world

```poodle
bark("Hello, world!")
```

`bark` is Pepper's print. Save it as `hello.poodle` and run it.

Line comments start with `#`. Block comments use `#| ... |#`, may span lines,
and can nest.

## 2. Variables and types

Bindings are introduced with `let` (immutable) or `mut` (mutable). Their type
may be written explicitly or inferred from the initializer:

```poodle
let name: str = "Rex"
mut age: int = 3
age = age + 1          # mut can be reassigned; let cannot

let pi: float = 3.14159
let happy: bool = true
let inferred = "Pepper"
```

Pepper remains statically typed when an annotation is omitted. Empty collection
literals may need an explicit type because there is nothing to infer from.
There is no implicit int/float conversion.

Exponentiation is `**`: it is right-associative and binds tighter than unary
operators, so `2 ** 3 ** 2` is `512` and `-2 ** 2` is `-4`. Compound power
assignment is `**=`. Strings support lexicographic ordering with `<`, `<=`,
`>`, and `>=` as well as equality.

## 3. Talking with f-strings

```poodle
let name: str = "Ada"
let n: int = 4
bark(f"{name} has {n} tasks")       # Ada has 4 tasks
```

Anything inside `{...}` is an expression. Use `{{` and `}}` for literal braces.

## 4. Functions

`fn` declares a function with typed parameters and a return type. `fetch`
returns a value.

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

`sniff` / `esniff` / `else` are `if` / `elif` / `else`. Blocks are indented.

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

`loop` covers both counting and conditional loops. Ranges `a..b` are
start-inclusive, end-exclusive.

```poodle
loop i in 1..4:
    bark(i)            # 1, 2, 3

mut total: int = 0
loop n in 1..101:
    total += n         # compound assignment
bark(total)            # 5050

loop n in 10..0 step -2:
    bark(n)             # 10, 8, 6, 4, 2

mut x: int = 8
loop while x > 1:
    x = x / 2
    bark(x)
```

`step` accepts any nonzero `int` expression; its sign determines the direction.
`sit` breaks out of a loop; `stay` continues to the next iteration. Label a
loop as `loop outer i in 0..10:` and use `sit outer` or `stay outer` to target
it from a nested loop.

## 7. Collections

```poodle
mut nums: [int] = [3, 1, 2]
nums.push(4)
nums.sort()
bark(nums.join(", "))          # 1, 2, 3, 4
bark(f"sum={nums.sum()} max={nums.max()}")

nums.sort_desc()               # mutates and returns nums
nums.insert(1, 9)
bark(nums.remove_at(1))        # 9
nums.extend([7, 8])
nums.clear()

bark("hé".chars())             # ["h", "é"]

let ages: dict[str, int] = {"Rex": 3, "Fido": 5}
bark(ages.get("Rex", 0))       # 3

let seen: set[int] = {1, 2, 2, 3}
bark(seen.length())            # 3

let point: (int, int) = (3, 4)
bark(point.length())           # 2
```

## 8. Breeds (structs with methods)

A `breed` groups data and behavior. Methods are `trick`s, and `paw` is `self`.
Fields are written `name: type` (no `let`/`mut`).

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

`static trick` defines a breed-level method called as `Cat.method()`. Static
tricks have no `paw`; a static override is written `override static trick` and
may call its parent implementation with `super`.

## 9. Enums

Enums are distinct named types with implicit or explicit nonnegative decimal
values:

```poodle
enum Status:
    Pending              # 0
    Running = 4
    Done                 # 5

let status: Status = Status.Done
let labels: dict[Status, str] = {Status.Pending: "waiting"}
```

An enum may have at most 255 members. Member names and values are unique; enum
values are not interchangeable with plain integers or other enum types. They
are hashable for dicts and sets, and top-level enum references may appear before
their declaration.

## 10. Pattern matching

`dig` matches a value against `bone` arms. An `else` arm is required. All arms
in one `dig` use the same kind of pattern — either literal values or bindings.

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

## 11. Using the standard library

Import individual functions with `retrieve ... from`:

```poodle
retrieve sqrt, PI from "math"
bark(sqrt(2.0))                # 1.41421
bark(PI)                       # 3.14159

retrieve upper from "str"
bark(upper("pepper"))          # PEPPER

retrieve args from "os"
bark(f"got {args().length()} arguments")
```

See [STDLIB.md](STDLIB.md) for the full library.

Fallible operations use `result[T]`: `ok(value)` represents success and
`err(message)` failure. Match them with `bone ok(value)` / `bone err(message)`,
or use postfix `snag` to propagate an `err` from a function returning a result.

## 12. The REPL

Run `build/pepper` with no arguments. Definitions persist across inputs, you get
type errors immediately, and a bad input never corrupts your session:

Blocks, unclosed brackets, triple-quoted strings, and open `#| ... |#` comments
use the `...>` continuation prompt. Exiting prints `Goodbye!`.

```
🐕 pepper> let x: int = 21
🐕 pepper> bark(x * 2)
42
```

See [REPL.md](REPL.md) for more.

## Where next

- [LANGUAGE_REFERENCE.md](LANGUAGE_REFERENCE.md) — the full language spec
- [STDLIB.md](STDLIB.md) — every library function
- [KEYWORDS.md](KEYWORDS.md) — the keyword cheat sheet
- `examples/` — runnable programs, from FizzBuzz to A* pathfinding
