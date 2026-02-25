# Phase 6: Collections, Closures & Breed - Context

**Gathered:** 2026-02-25
**Status:** Ready for planning

<domain>
## Phase Boundary

Arrays, string operations, f-string interpolation, closures with upvalue capture, and breed (struct-like types with fields and methods). This phase takes Pepper from toy examples to supporting real programs. Requirements: FUNC-04, DATA-01, DATA-02, DATA-03, IO-03.

</domain>

<decisions>
## Implementation Decisions

### Array behavior
- Mutable in-place: push/pop modify the array directly
- Homogeneous typed: all elements must be the same type, declared at creation (e.g., `[int]`)
- Runtime error on out-of-bounds access with clear error message and line number
- No mixed-type arrays

### Breed design
- Named argument construction: e.g., `Dog(name: "Rex", age: 3)`
- All fields public: no access modifiers in v1
- `paw` keyword for self-reference in methods (e.g., `paw.name`, `paw.age`)
- `paw` is an implicit parameter, not declared in the method signature

### Closure semantics
- Capture by reference: closures see and can mutate outer variables
- Full mutation: closures can read AND write captured variables (enables counters, accumulators, stateful callbacks)
- Arrow syntax for function types: `(int, int) -> int`
- Anonymous closures supported (lambda expressions) — exact syntax at Claude's discretion

### String operations
- Immutable strings: all operations return new strings
- Method syntax for operations: `name.length()`, `name.contains("dog")`, `name.split(",")`
- Any expression allowed in f-string interpolation: `f"{x + 1}"`, `f"{dog.name.length()}"`
- UTF-8 aware indexing: `name[0]` returns the first Unicode codepoint (correct, Python-like)

### Claude's Discretion
- Empty array creation syntax (type annotation required vs constructor syntax)
- Anonymous closure / lambda syntax design
- String slicing syntax
- Exact set of built-in string methods beyond the required ones (length, indexing, slicing, contains, split, join, concatenation)
- How method dispatch works on built-in types (strings, arrays) at the VM level
- Breed method definition syntax details beyond `paw` keyword

</decisions>

<specifics>
## Specific Ideas

- Breed methods use `paw` as self-reference, giving Pepper a unique dog-themed identity: `paw.name`, `paw.age`
- Example breed usage:
  ```
  breed Dog
    name: str
    age: int

    trick greet() -> str
      return f"Woof! I'm {paw.name}"
  ```
- Arrays should feel natural: `let nums: [int] = [1, 2, 3]` then `nums.push(4)`
- F-strings should support full expressions like Python: `f"Found {bones.length()} bones"`

</specifics>

<deferred>
## Deferred Ideas

None — discussion stayed within phase scope

</deferred>

---

*Phase: 06-collections-closures-breed*
*Context gathered: 2026-02-25*
