# Phase 3: Type Checker - Context

**Gathered:** 2026-02-25
**Status:** Ready for planning

<domain>
## Phase Boundary

Static type checking that validates all types at compile time before bytecode generation. Builds a hierarchical symbol table, catches type mismatches, validates function signatures at call sites, and reports multiple independent errors per compilation using an error/poison type. Does NOT include runtime type behavior, type inference beyond local variables, or generics.

</domain>

<decisions>
## Implementation Decisions

### Type inference behavior
- Infer variable types from initializer when type annotation is missing (`let x = 5` infers int)
- Explicit type annotations also work (`let x: int = 5`)
- Every variable declaration MUST have an initializer -- `let x: int` with no value is a compile error
- Strict typing with NO implicit coercion -- `let x: float = 5` is a type error, must write `5.0`
- Conditions must be explicit booleans -- `sniff count:` is a type error, must write `sniff count > 0:`
- Literal types: integer literal → int, float literal → float, string literal → str, `good`/`bad` → bool

### Error message design
- Functional messages, no dog personality yet (Phase 7 adds personality polish)
- Reuse the parser's Rust-style error format: `error: message`, ` --> line N, column C`, source snippet with caret
- Error detail level: "expected vs got" style (e.g., "type error: expected int, got str")
- Poison/error type silently suppresses all downstream errors -- no cascading noise from a single mistake

### Function return types
- Missing return type annotation means void -- function returns nothing
- `fetch value` in a void function is a type error
- Functions with declared return type must return on ALL code paths -- missing return is a compile error
- Bare `fetch` (no value) is valid in void functions for early exit
- `bark()` is a built-in that accepts any type and returns void -- `let y = bark(x)` is a type error

### Scope & shadowing rules
- Variable shadowing allowed in nested scopes (inner `let x` hides outer `x`, can be different type)
- Re-declaration in the SAME scope is a compile error ("variable 'x' already declared in this scope")
- Function forward references allowed -- functions can be called before their definition (two-pass: collect signatures first, then type-check bodies)
- Type checker enforces immutability -- assignment to `let` variable is a compile error, only `mut` variables can be reassigned

</decisions>

<specifics>
## Specific Ideas

- Error format should match parser exactly so users see a consistent experience across compilation stages
- Two-pass approach for functions: first pass collects all function signatures into symbol table, second pass type-checks function bodies -- enables mutual recursion without forward declarations
- Poison type propagation: once an expression has error type, all operations on it silently produce error type (no additional error messages)

</specifics>

<deferred>
## Deferred Ideas

None -- discussion stayed within phase scope

</deferred>

---

*Phase: 03-type-checker*
*Context gathered: 2026-02-25*
