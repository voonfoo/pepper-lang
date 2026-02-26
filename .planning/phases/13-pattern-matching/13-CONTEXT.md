# Phase 13: Pattern Matching - Context

**Gathered:** 2026-02-26
**Status:** Ready for planning

<domain>
## Phase Boundary

New `dig`/`bone` pattern matching construct with case arms for value patterns, type patterns, wildcard patterns, binding patterns, and guard clauses. Statement-only (not expression). Extends the language with two new keywords (`dig`, `bone`) and one new contextual keyword (`when`). Destructuring, tuple patterns, and nested patterns are separate phases.

</domain>

<decisions>
## Implementation Decisions

### Syntax design
- New keywords: `dig` (match subject) and `bone` (case arm) — distinct from `sniff`/`esniff` conditionals
- `dig x:` followed by indented `bone` arms — block-only bodies (no single-line arms)
- `else:` arm is **required** — compiler error if missing. Ensures no silent fall-through
- Statement-only — `let y = dig x: ...` is NOT allowed (expression form deferred)

### Match semantics
- **Auto-break** — only the first matching bone's body runs, no fall-through between arms
- **Duplicate literal detection** — `bone 1:` appearing twice in the same dig is a compile error
- **Multi-value bones** — `bone 1, 2, 3:` matches any of the listed values in one arm (comma-separated)
- **One pattern kind per dig** — a dig block is either all value bones, all type bones, or all binding bones. Cannot mix pattern kinds in one dig

### Binding & guards
- **Bare name binding** — `bone n:` where n is a non-literal identifier binds the matched value to `n`
- **Guard keyword is `when`** — `bone n when n > 0:` adds a condition to a binding bone
- **Bound variables are immutable** — reassigning a bound variable inside the arm body is a compile error
- **Guards only on binding bones** — `bone 1 when ...:` is a compile error; guards require a bound variable to test

### Type matching
- **Syntax: `bone is Type:`** — reuses the `is` keyword, reads naturally
- **Breed hierarchy respected** — `bone is Animal:` matches Dog if Dog inherits from Animal. Checked top-to-bottom, first match wins
- **Type binding with `as`** — `bone is Dog as d:` binds the matched value to `d` typed as Dog, enabling access to type-specific fields/methods
- **Unreachable type detection** — parent type bone before child type bone is a compile error (e.g., `bone is Animal:` before `bone is Dog:` makes Dog unreachable)

### Claude's Discretion
- Bytecode instruction design for dig/bone (jump tables vs sequential comparison)
- How to detect "one pattern kind per dig" (parser vs checker)
- Internal representation of bone arms in the AST
- Wildcard `_` implementation details
- Exact error message wording

</decisions>

<specifics>
## Specific Ideas

- Full syntax examples showing the decided design:
  ```pepper
  ~ Value matching
  dig x:
      bone 1:
          bark("one")
      bone 2, 3:
          bark("two or three")
      else:
          bark("other")

  ~ Type matching with binding
  dig pet:
      bone is Dog as d:
          bark(d.tricks)
      bone is Animal as a:
          bark(a.name)
      else:
          bark("not an animal")

  ~ Binding with guards
  dig x:
      bone n when n > 0:
          bark("positive")
      bone n when n < 0:
          bark("negative")
      else:
          bark("zero")
  ```

</specifics>

<deferred>
## Deferred Ideas

- Expression-form dig (let y = dig x: ...) — future phase
- Mixed pattern kinds in one dig block — future consideration
- Destructuring patterns (bone (a, b):) — separate phase
- Nested/compound patterns — separate phase

</deferred>

---

*Phase: 13-pattern-matching*
*Context gathered: 2026-02-26*
