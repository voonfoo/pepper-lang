# Phase 5: Control Flow & Functions - Context

**Gathered:** 2026-02-25
**Status:** Ready for planning

<domain>
## Phase Boundary

Conditionals (`sniff`/`esniff`/`else`), loops (`loop i in 1..n`, `loop while`), loop control (`sit`/`stay`), function definitions with typed parameters and return types, function calls with compile-time validation, recursion with stack overflow protection, and early return (`fetch`). The FizzBuzz example from PROJECT.md must compile and produce correct output. Closures, arrays, breed types, and module imports are separate phases.

</domain>

<decisions>
## Implementation Decisions

### Loop semantics
- Range `1..n` is **exclusive** (1 to n-1, Python-style). No separate inclusive range syntax — use `1..n+1` for inclusive
- Loop variable (`i` in `loop i in 1..n`) is **immutable** inside the loop body — reassigning it is a compile error
- `sit` (break) and `stay` (continue) affect the **innermost enclosing loop only** — no labeled loop support in v1
- `sit`/`stay` used outside a loop is a **compile error** (detected by compiler, not parser, for better error messages)

### Function call mechanics
- Call stack depth limit: **1024 frames** — stack overflow produces a clear runtime error
- Functions **without a return type annotation default to void** — `fn greet(name: str):` is valid and implicitly void
- `fetch` (return) **with a value in a void function is a compile error** — type checker catches this
- **Top-level code is allowed** — scripts can have bare statements outside functions, consistent with Phase 4 behavior

### Conditional behavior
- `sniff` conditions accept **bool values only** — no truthiness coercion. `sniff x:` where x is int is a type error
- **Standalone `sniff` without `else` is valid** — body is skipped if condition is false
- `sniff`/`esniff`/`else` are **statements only**, not expressions — no `let x = sniff ... else ...` (expression-if deferred to v2)
- `and`/`or` **short-circuit** — `and` stops on first false, `or` stops on first true (consistent with Phase 4 PRIM-05)

### Error handling & diagnostics
- **Unreachable code** (statements after `fetch`, `sit`) produces a **compile warning** (not error) — helps catch bugs without blocking compilation
- Non-void functions that **don't return on all code paths** are a **compile error** — all branches must return a value
- Stack overflow error shows **last N frames + total depth** (e.g., "Stack overflow (1024 frames). Last 5 calls: ...") — avoids flooding the terminal

### Claude's Discretion
- Exact bytecode instructions for control flow (jump opcodes, patching strategy)
- How function parameters are laid out on the stack
- Internal representation of call frames
- Specific unreachable code detection algorithm
- Number of "last N frames" to show in stack overflow (5-10 reasonable)

</decisions>

<specifics>
## Specific Ideas

- The FizzBuzz example from PROJECT.md is the acceptance test — it must compile and run correctly:
  ```pepper
  fn fizzbuzz(n: int):
      loop i in 1..n:
          sniff i % 15 == 0:
              bark("FizzBuzz")
          esniff i % 3 == 0:
              bark("Fizz")
          esniff i % 5 == 0:
              bark("Buzz")
          else:
              bark(i)

  fizzbuzz(100)
  ```
- Note: FizzBuzz uses `1..n` which is exclusive, so `fizzbuzz(101)` would be needed for 1-100 output. Alternatively the example may need updating to match the exclusive range decision.

</specifics>

<deferred>
## Deferred Ideas

- Labeled loops (`sit outer`) for nested loop control — v2 consideration
- Inclusive range syntax (`1..=n`) — v2 consideration
- Conditional expressions (`let x = sniff cond: a else: b`) — v2 consideration

</deferred>

---

*Phase: 05-control-flow-functions*
*Context gathered: 2026-02-25*
