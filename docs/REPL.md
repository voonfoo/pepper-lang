# Pepper REPL Guide

The Pepper REPL (Read-Eval-Print Loop) lets you write and run Pepper code
interactively, one input at a time. Everything that works in a `.poodle` script
works identically in the REPL.

---

## Starting the REPL

Run the `pepper` binary with no arguments:

```
build/pepper
```

You will see the welcome banner and branded prompt:

```
Pepper REPL v0.1.0 -- Type expressions to evaluate, Ctrl+D to exit
🐕 pepper>
```

Exit at any time by pressing **Ctrl+D** (sends EOF) or **Ctrl+C**.
When you exit, the REPL prints:

```
Goodbye!
```

---

## Expression Auto-Display

When the only thing on a line is an expression, the REPL evaluates it and
prints the result with a `=> ` prefix. No `bark()` needed:

```
🐕 pepper> 2 + 2
=> 4
🐕 pepper> "hello"
=> hello
🐕 pepper> 3.14 * 2.0
=> 6.28
🐕 pepper> true
=> true
```

Calls to `bark()` print their output directly without the `=> ` prefix, because
`bark` returns void:

```
🐕 pepper> bark("hello")
hello
```

---

## Persistent State

Variables, functions, breeds, and enums defined in one input remain available
in every subsequent input within the same session.

### Variables

```
🐕 pepper> let score: int = 100
🐕 pepper> score
=> 100
🐕 pepper> let name: str = "Rex"
🐕 pepper> bark(f"{name} scored {score} points")
Rex scored 100 points
```

Mutable variables can be updated across inputs:

```
🐕 pepper> mut counter: int = 0
🐕 pepper> counter = counter + 1
🐕 pepper> counter = counter + 1
🐕 pepper> counter
=> 2
```

### Functions

Define a function once; call it from any later input:

```
🐕 pepper> fn greet(name: str): str:
...>     fetch "Hello, " + name + "!"
...>
🐕 pepper> greet("world")
=> Hello, world!
🐕 pepper> bark(greet("Pepper"))
Hello, Pepper!
```

Functions can call other functions defined in earlier inputs:

```
🐕 pepper> fn double(n: int): int:
...>     fetch n * 2
...>
🐕 pepper> fn quadruple(n: int): int:
...>     fetch double(double(n))
...>
🐕 pepper> quadruple(5)
=> 20
```

### Breeds

Define a breed once; instantiate and use it in any later input:

```
🐕 pepper> breed Point:
...>     x: int
...>     y: int
...>     trick to_str(): str:
...>         fetch f"({paw.x}, {paw.y})"
...>
🐕 pepper> let p = Point(x: 3, y: 4)
🐕 pepper> p.to_str()
=> (3, 4)
🐕 pepper> p.x
=> 3
```

---

## Multi-Line Input

The REPL detects when more input is needed and shows a `...>` continuation
prompt. It tracks structure while ignoring delimiters and colons inside strings
and comments.

### Trailing Colon

Any line that ends with `:` opens a block. Type the body lines, then press
**Enter on an empty line** to close the block and execute:

```
🐕 pepper> fn fib(n: int): int:
...>     sniff n <= 1:
...>         fetch n
...>     fetch fib(n - 1) + fib(n - 2)
...>
🐕 pepper> fib(10)
=> 55
```

The same rule applies to `sniff`/`esniff`/`else`, `loop`, `breed`, and any
other construct that ends its first line with a colon.

### Unbalanced Brackets

If you open a parenthesis, bracket, or brace without closing it, the REPL
continues collecting input until the brackets balance:

```
🐕 pepper> let nums: [int] = [
...>     1, 2, 3,
...>     4, 5
...> ]
🐕 pepper> nums
=> [1, 2, 3, 4, 5]
```

### Triple-Quoted Strings and Block Comments

An open triple-quoted string or nestable `#| ... |#` block comment also keeps
the continuation prompt active until it closes. An empty line finishes a
colon-opened block only after these structures and all brackets are balanced.

```poodle
🐕 pepper> #| outer comment
...> #| nested comment |#
...> |# bark("done")
done
```

Unterminated regular, raw, and f-strings are submitted immediately so the REPL
can report their syntax error; only triple-quoted strings continue across lines.

---

## Type Checking

The REPL runs the same static type checker as script mode. Type errors are
reported before execution, with a source caret pointing to the problem:

```
🐕 pepper> let x: int = "hello"
<repl>:1:17: error: type mismatch: expected int, got str
```

The type checker remembers all types from previous inputs, so it can catch
errors that span inputs:

```
🐕 pepper> fn add(a: int, b: int): int:
...>     fetch a + b
...>
🐕 pepper> add("wrong", 2)
<repl>:1:5: error: argument 1: expected int, got str
```

---

## Error Recovery

A bad input — whether a type error, a parse error, or a runtime error — does
**not** end the session or corrupt the state. The REPL rolls back any partial
changes and resumes cleanly.

**Compile-time error:** the input is rejected before execution; the session
state is unchanged.

**Runtime error:** the REPL prints the error, then restores the state to
exactly what it was before that input was entered.

```
🐕 pepper> let x: int = 42
🐕 pepper> let bad: int = "oops"
<repl>:1:17: error: type mismatch: expected int, got str
🐕 pepper> x
=> 42
```

```
🐕 pepper> mut y: int = 10
🐕 pepper> bark(1 / 0)
<repl>:1:6: runtime error: division by zero
🐕 pepper> y
=> 10
```

In the division-by-zero example above, any variables defined in the same failed
input would also be rolled back, so the session is always in a consistent state
after an error.

---

## Module Imports

`retrieve` works in the REPL exactly as in scripts. Imported names remain
available for the rest of the session:

```
🐕 pepper> retrieve sqrt from "math"
🐕 pepper> sqrt(16.0)
=> 4
🐕 pepper> retrieve PI from "math"
🐕 pepper> PI
=> 3.141592653589793
```

Multiple names from one module can be imported in a single statement:

```
🐕 pepper> retrieve min, max from "math"
🐕 pepper> min(3, 7)
=> 3
```

---

## Tab Completion

Press **Tab** to complete the current word. The REPL completes:

- Language keywords: `let`, `mut`, `fn`, `bark`, `sniff`, `esniff`, `else`,
  `loop`, `while`, `in`, `step`, `fetch`, `sit`, `stay`, `breed`, `enum`,
  `trick`, `static`, `paw`, `extends`, `override`, `super`, `dig`, `bone`,
  `true`, `false`, `not`, `and`, `or`, `retrieve`, `from`, `input`, `ok`,
  `err`, `something`, `nothing`, `snag`
- Names of variables, functions, and breeds you have defined in the current session

---

## History

Press the **up arrow** to recall previous inputs within the session, and the
**down arrow** to move forward through history. History is kept for up to 256
entries but is not saved between sessions.

---

## Worked Session Transcript

The following transcript demonstrates a complete interactive session covering
variables, functions, a breed, cross-input usage, a type error, and error
recovery.

```
🐕 pepper> let greeting: str = "Hello"
🐕 pepper> greeting
=> Hello

🐕 pepper> fn shout(msg: str): str:
...>     fetch msg + "!"
...>
🐕 pepper> shout(greeting)
=> Hello!

🐕 pepper> breed User:
...>     name: str
...>     age: int
...>     trick describe(): str:
...>         fetch f"{paw.name} is {paw.age} years old"
...>
🐕 pepper> let user = User(name: "Ada", age: 36)
🐕 pepper> user.describe()
=> Ada is 36 years old

🐕 pepper> shout(user.describe())
=> Ada is 36 years old!

# --- Deliberate type error: rejected, state preserved ---
🐕 pepper> let bad: int = "not an int"
<repl>:1:17: error: type mismatch: expected int, got str

# --- Previous definitions are still intact ---
🐕 pepper> user.name
=> Ada
🐕 pepper> shout(greeting)
=> Hello!
```

---

## F-Strings

F-strings work in the REPL exactly as in scripts:

```
🐕 pepper> let x: int = 7
🐕 pepper> f"the answer is {x * 6}"
=> the answer is 42
```

---

## Limitations in This Version

The following features are planned for a future release and are not yet
available:

- **Variable redefinition** — you cannot redefine an existing variable with a
  new value or type in the same session. Define each name once.
- **Function redefinition** — a function name cannot be rebound to a new
  implementation in the same session.
- **`:type` introspection** — typing `:type expr` to inspect the type of an
  expression without executing it is not yet supported.
- **`_` last-result variable** — the result of the last evaluated expression is
  not automatically bound to `_`.
- **Session history persistence** — command history is not saved to disk; it
  is lost when you exit the REPL.
