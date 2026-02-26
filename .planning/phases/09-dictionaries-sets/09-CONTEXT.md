# Phase 9: Dictionaries + Sets - Context

**Gathered:** 2026-02-26
**Status:** Ready for planning

<domain>
## Phase Boundary

Implement two new collection types: `dict[K, V]` (key-value mappings) and `set[T]` (unique value collections). Includes literal syntax, all methods specified in requirements (DICT-01 through DICT-08, SET-01 through SET-07), type checking, VM opcodes, and for-loop iteration. Comprehensions, views, and ordered iteration guarantees are out of scope.

</domain>

<decisions>
## Implementation Decisions

### Literal syntax & parsing
- `{key: value, ...}` is a dict literal; `{value, ...}` is a set literal
- The colon disambiguates: `{42}` is a set, `{"a": 1}` is a dict
- `{}` is always an empty dict (never an empty set)
- Empty set uses constructor syntax: `set[int]()` or `set()` with type annotation
- No comprehension syntax — literals with explicit elements only

### Iteration & for-loops
- `for (k, v) in d` iterates key-value pairs directly (requires destructuring in for-loop)
- No insertion-order guarantee — iteration order is unspecified
- Sets are directly iterable: `for x in s` works like `for x in arr`
- `d.keys()` returns `[K]` array, `d.values()` returns `[V]` array (snapshots, not views)
- All three iteration modes: `for (k,v) in d`, `for k in d.keys()`, `for v in d.values()`

### Method naming & API
- `.length()` for count, `.has()` for membership — consistent with arrays
- Mutating methods (`.add()`, `.remove()`) return nothing
- Set operations (`.union()`, `.intersect()`, `.diff()`) return new sets — not mutators
- `.keys()` and `.values()` return plain arrays (snapshot at call time)
- `.merge(other)` included for dict — returns new dict, `other` wins on key conflicts

### Error behavior
- Missing key access `d["x"]` throws a runtime error — use `.get(key, default)` for safe access
- `.remove()` on missing key/element is a silent no-op
- Type enforcement at both compile time (checker) and runtime (VM)
- `bark()` prints literal-like format: `{"a": 1, "b": 2}` for dicts, `{1, 2, 3}` for sets

### Claude's Discretion
- VM opcode design and instruction encoding
- Hash table implementation details and growth strategy
- Internal memory layout of ObjDict and ObjSet
- How to handle for-loop destructuring integration with existing for-loop bytecode
- Exact error message wording

</decisions>

<specifics>
## Specific Ideas

- Dict bark output should look like the literal you'd write to create it
- Set bark output likewise: `{1, 2, 3}` not `set{1, 2, 3}`
- Method naming follows arrays: `.length()`, `.has()` — one convention for all collections

</specifics>

<deferred>
## Deferred Ideas

- Comprehension syntax (`{k: v for (k,v) in iter}`) — future phase or enhancement
- Ordered/sorted dicts — not needed now
- Live views from `.keys()`/`.values()` — too complex for initial implementation

</deferred>

---

*Phase: 09-dictionaries-sets*
*Context gathered: 2026-02-26*
