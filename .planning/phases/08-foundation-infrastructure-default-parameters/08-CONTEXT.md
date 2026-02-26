# Phase 8: Foundation Infrastructure + Default Parameters - Context

**Gathered:** 2026-02-26
**Status:** Ready for planning

<domain>
## Phase Boundary

Harden the compiler pipeline for compound types (value hashing, ValueTable, retain/release, type name display, OP_INVOKE refactor) and add default parameters with named arguments to functions and breed methods. This is infrastructure + user-facing syntax. Dictionaries, sets, tuples, matrices, inheritance, and pattern matching are separate phases.

</domain>

<decisions>
## Implementation Decisions

### Default Parameter Syntax & Rules
- Default values are **literals only** (int, float, str, bool) — no constant references or expressions
- **Multiple trailing defaults** allowed: `fn greet(name: str, greeting: str = "Hi", punct: str = "!")`
- Non-default parameters cannot follow default parameters (enforced at parse time)
- **Named arguments** supported at call sites: `greet("world", punct: "?")` skips middle defaults
- Both standalone **functions and breed methods** support default parameters
- **Positional + named arg filling**: positional args fill left-to-right, named args fill by name

### Error Message Style
- **Friendly and helpful** tone (Rust/Elm style) — not terse/technical
- Include **fix suggestions** where the compiler can guess intent: "Did you mean...?"
- **Full type names always** displayed — no abbreviation of nested compound types like `dict[str, [int]]`
- Show **source code context with caret pointer**: display the offending line with `^^^^ expected str` underline

### Hashability Rules
- **Primitives only** are hashable: int, float, str, bool
- **Simple float hashing** — 1.0 and 1 are different types with different hashes, NaN follows IEEE 754 (not equal to itself)
- **Compile-time error** when an unhashable type is used as a dict key: "[int] is not hashable and cannot be used as a dict key"
- Hashability is an **internal concept** for now — no user-facing trait or marker. Revisit in a future phase.

### Method Dispatch Behavior
- **Consistent method names** across container types where behavior overlaps (.length(), .has(), etc.)
- Unknown method errors **list available methods**: "[int] has no method 'has'. Available methods: push, pop, length, at"
- **Chaining on mutators** — mutating methods (.push(), .remove(), etc.) return self, enabling `mylist.push(1).push(2)`
- **No UFCS** — methods are methods, functions are functions. Clear distinction.

### Claude's Discretion
- Hash function algorithm choice
- ValueTable implementation details (open addressing vs chaining, load factor)
- Retain/release implementation strategy
- Exact caret pointer formatting and color
- OP_INVOKE refactor approach (switch-on-type internals)

</decisions>

<specifics>
## Specific Ideas

- Error messages should feel like Rust/Elm — the compiler is a helpful teacher, not a cryptic oracle
- Named args use colon syntax: `greet("world", punct: "?")` — familiar from Python/Swift
- Method chaining enables fluent container manipulation without intermediate variables

</specifics>

<deferred>
## Deferred Ideas

- Explicit hashable trait/marker that users can implement on breeds — future phase
- Named constants as default values — could expand defaults later if literals feel limiting
- UFCS (Uniform Function Call Syntax) — decided against, but could revisit

</deferred>

---

*Phase: 08-foundation-infrastructure-default-parameters*
*Context gathered: 2026-02-26*
