# Phase 12: Breed Inheritance - Context

**Gathered:** 2026-02-26
**Status:** Ready for planning

<domain>
## Phase Boundary

Single inheritance for Pepper's breed system. Child breeds inherit fields and tricks from a parent breed, can override tricks with an explicit keyword, and call parent implementations via `super`. Covers: `extends` syntax, field inheritance, trick inheritance, override dispatch, super calls, subtype assignment, and cycle/error detection. Multi-breed composition (mixins, traits) and interfaces are out of scope.

</domain>

<decisions>
## Implementation Decisions

### Constructor design
- Auto-merge: child breed auto-inherits parent fields. Constructor takes parent fields first, then child fields — compiler generates this automatically
- No explicit `super()` call or `init` trick needed for field initialization
- Default values allowed on child fields (leveraging Phase 8 default parameters). Parent fields follow their own defaults if any
- Field-less child breeds are valid — a child can extend a parent with no new fields (useful for specialization via trick overrides only)
- Arbitrary inheritance depth supported — Animal → Dog → GoldenRetriever merges all ancestor fields in declaration order

### Dispatch semantics
- Runtime polymorphic dispatch: `let a: Animal = Dog(...)` then `a.speak()` calls Dog's version
- Dispatch mechanism: Claude's discretion (copy-down vs vtable — pick what fits Pepper's VM best)
- Override signature must exactly match parent (same parameter types, same return type) — mismatches are compile errors
- Explicit `override` keyword required: `override trick speak() -> str:` — defining a trick with same name as parent without `override` is a compile error

### Super call rules
- `super.method()` only valid inside an overriding trick — using it in a non-overriding trick is a compile error
- super refers to direct parent only — in GoldenRetriever, super.speak() calls Dog.speak(), not Animal.speak()
- super is for trick calls only — `super.name` (field access) is not supported; child accesses inherited fields via `self.name`
- No field shadowing — child cannot redeclare a field that parent already defines (compile error)

### Error messages
- Missing parent breed: helpful error with "did you mean?" suggestions for similar breed names
- Inheritance cycles: error shows the full cycle chain (e.g., "cycle: Dog → Animal → Dog")
- Missing override keyword: error names both the child and parent trick, suggests adding `override` keyword, points to parent's declaration location
- Signature mismatch on override: side-by-side comparison showing expected (from parent) vs found (in child), with line references to both

### Claude's Discretion
- Internal dispatch mechanism (copy-down method tables vs vtable pointers)
- Memory layout details for inherited fields
- How breed metadata is stored in the VM
- Exact error message formatting (following existing Pepper conventions)

</decisions>

<specifics>
## Specific Ideas

- Override keyword syntax: `override trick speak() -> str:` — keyword comes before `trick`
- Constructor auto-generation should feel invisible — user just lists fields, compiler handles merging ancestor chains
- Error messages should match Pepper's existing style with line/column pointers and `=` hint lines

</specifics>

<deferred>
## Deferred Ideas

None — discussion stayed within phase scope

</deferred>

---

*Phase: 12-breed-inheritance*
*Context gathered: 2026-02-26*
