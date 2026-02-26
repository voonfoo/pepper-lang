# Phase 10: Tuples - Context

**Gathered:** 2026-02-26
**Status:** Ready for planning

<domain>
## Phase Boundary

Implement immutable, fixed-size, heterogeneous tuple type with literal syntax, type annotations, index access, destructuring, hashability (when elements are hashable), structural equality, and bark/f-string support. Tuples can be used as dict keys when all elements are hashable.

</domain>

<decisions>
## Implementation Decisions

### Tuple syntax & literals
- Single-element tuples use trailing comma: `(42,)` — `(42)` remains grouping/parenthesization
- No empty tuples — minimum 1 element (with trailing comma for single)
- Same parenthesized syntax for types and literals: type `(int, str, bool)`, literal `(42, "hello", good)`
- Trailing commas are always optional for 2+ element tuples: `(1, 2, 3,)` is valid

### Destructuring behavior
- Destructuring only in `let` bindings: `let (x, y) = t`
- Underscore wildcard supported: `let (x, _) = t` ignores the second element
- Must match all elements — count mismatch is a compile-time error (use `_` to ignore positions)
- No nested destructuring — `let ((a, b), c) = t` is not supported; use separate `let` bindings

### Immutability semantics
- Shallow immutability (Python-style) — tuple structure is frozen, but mutable contents (arrays, dicts inside a tuple) can still be mutated
- Both compile-time and runtime rejection of element assignment: `t[0] = 99` is rejected by type checker, with runtime guard as safety net
- Tuples containing non-hashable elements (e.g., arrays) are rejected at compile time as dict keys — only fully-hashable tuples can be keys
- `var` allows rebinding: `var t = (1, 2)` then `t = (3, 4)` is OK (rebinding), but `t[0] = 3` is still rejected (mutation)

### Index access & bounds
- No negative indices — only 0-based positive integer indices
- Out-of-bounds constant index is a compile-time error: `t[5]` on a 3-element tuple is rejected by the type checker
- `.length()` method provided for runtime size query — consistent with arrays, dicts, and sets

### Claude's Discretion
- Whether index access is constant-only (type-safe, compiler knows return type per position) or also allows runtime variable indices (requires union/any return type) — choose what fits Pepper's type system best
- Error message wording for mutation attempts and bounds errors
- Internal representation of tuples in the VM (ObjTuple struct, value array, etc.)
- How tuple hashing combines element hashes

</decisions>

<specifics>
## Specific Ideas

- Tuple bark format: `(42, "hello", true)` — matching the literal syntax
- Type display in errors: `(int, str, bool)` — same parenthesized format
- Hashability follows the same pattern as dict keys: only primitive + tuple-of-hashable types are hashable; arrays/dicts/sets are not

</specifics>

<deferred>
## Deferred Ideas

None — discussion stayed within phase scope

</deferred>

---

*Phase: 10-tuples*
*Context gathered: 2026-02-26*
