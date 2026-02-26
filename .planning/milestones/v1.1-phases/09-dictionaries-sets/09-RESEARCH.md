# Phase 9: Dictionaries + Sets - Research

**Researched:** 2026-02-26
**Domain:** Compiler pipeline extension — new collection types (dict, set) through lexer, parser, AST, checker, compiler, VM
**Confidence:** HIGH

## Summary

Phase 9 adds two new heap-allocated collection types (`ObjDict` and `ObjSet`) to the Pepper language. The implementation touches every layer of the compiler pipeline: new tokens (`dict`, `set`), new AST nodes for dict/set literals, new type kinds (`TYPE_DICT`, `TYPE_SET`), new object types (`OBJ_DICT`, `OBJ_SET`), new opcodes (`OP_DICT_NEW`, `OP_SET_NEW`), new VM method dispatch branches, and extensions to equality, printing, and f-string formatting.

The infrastructure required for this phase is already in place from Phase 8: `ValueTable` provides O(1) hash-table storage keyed by `Value`, `value_hash()` hashes int/float/str/bool, `value_is_hashable()` checks hashability, and `OP_INVOKE` uses switch-on-type dispatch ready for `OBJ_DICT`/`OBJ_SET` cases. The `type_name_to_buffer` function in the checker handles recursive compound type names and can be extended for `dict[K, V]` and `set[T]` display.

The major design challenge is literal parsing: `{key: value}` is a dict, `{value, ...}` is a set, and `{}` is an empty dict. The colon after the first expression disambiguates. For-each iteration over collections (`for x in arr`, `for (k,v) in d`, `for x in s`) requires a new `NODE_LOOP_EACH` AST node and corresponding checker/compiler support, since the existing `NODE_LOOP_RANGE` only handles integer ranges. Structural equality (`==`/`!=`) for dicts and sets requires extending `values_equal()` to compare collection contents element-by-element.

**Primary recommendation:** Build in three waves: (1) ObjDict/ObjSet runtime objects + opcodes + basic literal creation, (2) all methods + type checking + index access/assignment, (3) iteration + equality + bark/fstring + `.merge()`. Use the array implementation as the template for each pipeline layer.

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions
- `{key: value, ...}` is a dict literal; `{value, ...}` is a set literal
- The colon disambiguates: `{42}` is a set, `{"a": 1}` is a dict
- `{}` is always an empty dict (never an empty set)
- Empty set uses constructor syntax: `set[int]()` or `set()` with type annotation
- No comprehension syntax — literals with explicit elements only
- `for (k, v) in d` iterates key-value pairs directly (requires destructuring in for-loop)
- No insertion-order guarantee — iteration order is unspecified
- Sets are directly iterable: `for x in s` works like `for x in arr`
- `d.keys()` returns `[K]` array, `d.values()` returns `[V]` array (snapshots, not views)
- All three iteration modes: `for (k,v) in d`, `for k in d.keys()`, `for v in d.values()`
- `.length()` for count, `.has()` for membership — consistent with arrays
- Mutating methods (`.add()`, `.remove()`) return nothing
- Set operations (`.union()`, `.intersect()`, `.diff()`) return new sets — not mutators
- `.keys()` and `.values()` return plain arrays (snapshot at call time)
- `.merge(other)` included for dict — returns new dict, `other` wins on key conflicts
- Missing key access `d["x"]` throws a runtime error — use `.get(key, default)` for safe access
- `.remove()` on missing key/element is a silent no-op
- Type enforcement at both compile time (checker) and runtime (VM)
- `bark()` prints literal-like format: `{"a": 1, "b": 2}` for dicts, `{1, 2, 3}` for sets
- Dict bark output should look like the literal you'd write to create it
- Set bark output likewise: `{1, 2, 3}` not `set{1, 2, 3}`
- Method naming follows arrays: `.length()`, `.has()` — one convention for all collections

### Claude's Discretion
- VM opcode design and instruction encoding
- Hash table implementation details and growth strategy
- Internal memory layout of ObjDict and ObjSet
- How to handle for-loop destructuring integration with existing for-loop bytecode
- Exact error message wording

### Deferred Ideas (OUT OF SCOPE)
- Comprehension syntax (`{k: v for (k,v) in iter}`) — future phase or enhancement
- Ordered/sorted dicts — not needed now
- Live views from `.keys()`/`.values()` — too complex for initial implementation
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|-----------------|
| DICT-01 | User can create dict literals with `{key: value, ...}` syntax and type annotation `dict[K, V]` | New `NODE_DICT_LITERAL` AST node, `TYPE_DICT` type kind, `OBJ_DICT` object, `OP_DICT_NEW` opcode; parser disambiguation on `{` via lookahead for colon |
| DICT-02 | User can get values by key with `d[key]` and set values with `d[key] = value` | Extend `OP_INDEX_GET`/`OP_INDEX_SET` in VM to handle `OBJ_DICT`; extend checker's index/assign type checking for `TYPE_DICT` |
| DICT-03 | User can check key existence with `d.has(key)` returning bool | Add to `invoke_dict_method` in VM and `check_invoke` method checking in checker |
| DICT-04 | User can remove entries with `d.remove(key)` and get length with `d.length()` | Add to `invoke_dict_method`; `.remove()` is silent no-op on missing key |
| DICT-05 | User can retrieve all keys with `d.keys()` returning `[K]` and all values with `d.values()` returning `[V]` | Methods create new `ObjArray` snapshots; checker returns `TYPE_ARRAY` with appropriate element type |
| DICT-06 | User can safely access keys with `d.get(key, default)` returning default if key missing | Add to `invoke_dict_method`; checker validates default type matches value type |
| DICT-07 | Dict keys are restricted to hashable types (int, float, str, bool) — enforced by type checker | Checker rejects `TYPE_ARRAY`, `TYPE_DICT`, `TYPE_SET`, `TYPE_BREED` as key types using `is_hashable_type()` check |
| DICT-08 | Dicts support `bark()`, f-string interpolation, and structural equality (`==`/`!=`) | Extend `value_print`, `value_to_string`, `values_equal` for `OBJ_DICT` |
| SET-01 | User can create set literals with `{value, ...}` syntax and type annotation `set[T]` | New `NODE_SET_LITERAL` AST node, `TYPE_SET` type kind, `OBJ_SET` object, `OP_SET_NEW` opcode; parser: `{expr, ...}` without colons = set |
| SET-02 | User can add elements with `s.add(value)` and remove with `s.remove(value)` | Add to `invoke_set_method`; `.remove()` is silent no-op on missing element |
| SET-03 | User can test membership with `s.has(value)` returning bool | Add to `invoke_set_method` |
| SET-04 | User can get set size with `s.length()` | Add to `invoke_set_method` |
| SET-05 | User can perform set operations: `s.union(other)`, `s.intersect(other)`, `s.diff(other)` — each returns a new set | Each creates new `ObjSet`, iterates entries from both/either table; checker validates `other` is same `set[T]` |
| SET-06 | Set elements are restricted to hashable types — enforced by type checker | Same `is_hashable_type()` check on element type annotation |
| SET-07 | Sets support `bark()`, f-string interpolation, and structural equality | Extend `value_print`, `value_to_string`, `values_equal` for `OBJ_SET` |
</phase_requirements>

## Standard Stack

### Core (already in codebase — extend, don't replace)

| Component | File | Purpose | Why Standard |
|-----------|------|---------|--------------|
| ValueTable | `src/common/value_table.{h,c}` | Open-addressing hash table keyed by `Value` | Built in Phase 8; provides O(1) get/set/delete with Value keys — use as backing store for both ObjDict and ObjSet |
| value_hash / value_is_hashable | `src/vm/value.{h,c}` | Hash and hashability checks for int, float, str, bool | Built in Phase 8; ready to use for dict keys and set elements |
| DynArray | `src/common/array.{h,c}` | Generic dynamic array | Used for `.keys()`/`.values()` snapshot arrays and dict/set literal element lists during parsing |
| StringBuffer | `src/common/strings.h` | Dynamic string builder | Used for bark/fstring output of dict/set contents |
| Arena allocator | `src/common/arena.{h,c}` | Allocation pool for AST nodes and checker types | Standard for all AST/type allocations |

### New Structures to Create

| Structure | Location | Purpose |
|-----------|----------|---------|
| `ObjDict` | `src/vm/object.{h,c}` | Heap-allocated dict: `Obj` header + `ValueTable` + key/value type tags |
| `ObjSet` | `src/vm/object.{h,c}` | Heap-allocated set: `Obj` header + `ValueTable` (values unused/sentinel) + element type tag |
| `NODE_DICT_LITERAL` | `src/parser/ast.h` | AST node for `{k: v, ...}` literals |
| `NODE_SET_LITERAL` | `src/parser/ast.h` | AST node for `{v, ...}` literals |
| `NODE_LOOP_EACH` | `src/parser/ast.h` | AST node for `for x in collection:` and `for (k,v) in dict:` |
| `TYPE_DICT`, `TYPE_SET` | `src/checker/checker.h` | Type kinds for dict and set types |
| `OP_DICT_NEW`, `OP_SET_NEW` | `src/compiler/opcode.h` | Opcodes for constructing dict/set from stack values |

### Alternatives Considered

| Instead of | Could Use | Tradeoff |
|------------|-----------|----------|
| ValueTable for ObjSet | Bit-set or sorted array | Only viable for small integer sets; ValueTable is generic and already tested |
| Separate ObjDict hash table | Inline two parallel DynArrays (keys[], values[]) | O(n) lookup; defeats purpose of hash-based dict |
| Reusing NODE_LOOP_RANGE for for-each | Extending with nullable end | Would work but makes code confusing; dedicated node is clearer |

## Architecture Patterns

### Recommended Changes by File

```
src/
├── lexer/
│   ├── lexer.c          # Add TOKEN_DICT_TYPE, TOKEN_SET_TYPE keyword recognition
│   └── token.h          # Add TOKEN_DICT_TYPE, TOKEN_SET_TYPE enum values
├── parser/
│   ├── ast.h            # Add NODE_DICT_LITERAL, NODE_SET_LITERAL, NODE_LOOP_EACH
│   ├── ast.c            # Add debug printing for new nodes
│   └── parser.c         # Add dict/set literal prefix parse fn on TOKEN_LEFT_BRACE,
│                        #   extend parse_type_annotation for dict[K,V] / set[T],
│                        #   extend parse_loop for for-each
├── checker/
│   └── checker.h        # Add TYPE_DICT, TYPE_SET to PepperTypeKind; add dict/set union fields to PepperType
│   └── checker.c        # Add resolve_type for dict/set annotations,
│                        #   check_dict_literal, check_set_literal,
│                        #   extend check_invoke for dict/set methods,
│                        #   extend check_assign for dict index assignment,
│                        #   add check_loop_each,
│                        #   extend type_name_to_buffer for TYPE_DICT/TYPE_SET,
│                        #   add is_hashable_type() utility
├── compiler/
│   ├── opcode.h         # Add OP_DICT_NEW, OP_SET_NEW
│   └── compiler.c       # Add emit_dict_literal, emit_set_literal,
│                        #   extend emit_loop for for-each,
│                        #   (OP_INVOKE, OP_INDEX_GET/SET reused for method dispatch)
├── vm/
│   ├── object.h         # Add OBJ_DICT, OBJ_SET to ObjType; define ObjDict, ObjSet structs;
│   │                    #   add new_dict(), new_set() constructors; add IS_DICT, AS_DICT macros
│   ├── object.c         # Implement new_dict(), new_set(), extend obj_free(), obj_release()
│   ├── value.c          # Extend value_print, value_to_string, values_equal for OBJ_DICT/OBJ_SET
│   └── vm.c             # Add invoke_dict_method, invoke_set_method,
│                        #   extend OP_INVOKE switch,
│                        #   extend OP_INDEX_GET/SET for dicts,
│                        #   add OP_DICT_NEW/OP_SET_NEW handlers
├── debug/
│   └── debug.c          # Add disassembly for OP_DICT_NEW, OP_SET_NEW
```

### Pattern 1: ObjDict Internal Layout

**What:** ObjDict wraps a ValueTable where keys and values are both `Value`. Includes `ElemTypeKind` tags for key and value types to enable runtime type checking.

**Structure:**
```c
typedef struct {
    Obj obj;                   /* Base object (must be first field) */
    ElemTypeKind key_type;     /* Runtime type tag for keys */
    ElemTypeKind value_type;   /* Runtime type tag for values */
    ValueTable table;          /* Backing hash table */
} ObjDict;
```

**Why this layout:** Mirrors ObjArray's pattern (Obj header + type tag + storage). The ValueTable already handles hashing, open addressing, tombstones, and growth — no need to re-implement. Key/value type tags enable runtime type checking for dynamically typed operations.

### Pattern 2: ObjSet Internal Layout

**What:** ObjSet wraps a ValueTable where only keys are meaningful. Values are set to a sentinel (e.g., `BOOL_VAL(true)`) and ignored.

**Structure:**
```c
typedef struct {
    Obj obj;                   /* Base object (must be first field) */
    ElemTypeKind element_type; /* Runtime type tag for elements */
    ValueTable table;          /* Backing hash table (values are sentinels) */
} ObjSet;
```

**Why:** Reuses existing ValueTable infrastructure. The sentinel value costs one `Value` per entry but avoids creating a separate key-only hash table. Standard approach in language implementations (Python's set is backed by a dict internally).

### Pattern 3: Dict/Set Literal Parsing with Disambiguation

**What:** When the parser encounters `{`, it must determine whether this is a dict literal or set literal by looking ahead.

**Algorithm:**
```
On TOKEN_LEFT_BRACE:
  1. If next token is TOKEN_RIGHT_BRACE → empty dict ({})
  2. Parse first expression
  3. If next token is TOKEN_COLON → dict literal (continue parsing key: value pairs)
  4. If next token is TOKEN_COMMA or TOKEN_RIGHT_BRACE → set literal
```

**AST union fields needed:**
```c
struct { ASTNode** keys; ASTNode** values; int count; } dict_literal;
struct { ASTNode** elements; int element_count; } set_literal;
```

### Pattern 4: For-Each Loop (NODE_LOOP_EACH)

**What:** A new AST node for iterating over collections. Supports single variable (`for x in arr/set`) and destructured pair (`for (k, v) in dict`).

**AST structure:**
```c
struct {
    Token var;          /* Single loop variable (for arrays/sets) */
    Token var2;         /* Second variable for dict k,v destructuring (or empty) */
    bool is_destructured; /* true for (k,v) form */
    ASTNode* iterable;  /* The collection expression */
    ASTNode* body;      /* Loop body block */
} loop_each;
```

**Compilation strategy for `for x in collection:`:**
1. Emit iterable expression (pushes collection onto stack)
2. Push index counter = 0 as hidden local
3. Loop start: compare index < collection.length
4. If false, jump to exit
5. Get element at index (for arrays/sets: iterate via index; for dicts: iterate entries)
6. Set loop variable
7. Execute body
8. Increment index
9. Loop back
10. Exit: pop hidden locals

**Compilation strategy for `for (k, v) in dict:`:**
- Similar to above but uses a hidden iteration index over the ValueTable entries
- Requires `OP_DICT_ITER_NEXT` or equivalent to advance through occupied entries (skipping tombstones and empty slots)
- Alternative: Use `OP_INVOKE` to call an internal `__next_entry` method that returns the next key-value pair

**Recommended approach:** Add `OP_ITER_INIT` and `OP_ITER_NEXT` opcodes for generic collection iteration. This avoids exposing internal hash table slot indices in the for-loop bytecode:
- `OP_ITER_INIT`: Push iteration state (int index = 0 for arrays, slot scanner for dicts/sets)
- `OP_ITER_NEXT [var_slots]`: Advance iterator, push next element(s) into loop variable slots, push bool (has_next) for the condition check

**Simpler alternative:** Compile `for x in collection:` by converting to `for i in 0..collection.length(): body using collection[i]` at the compiler level. This avoids new opcodes but doesn't work for dicts (no integer indexing). For dicts: compile `for (k,v) in d:` as `let keys = d.keys(); for i in 0..keys.length(): let k = keys[i]; let v = d[k]; body`. This is less efficient (creates snapshot arrays) but much simpler to implement and relies entirely on existing infrastructure.

### Pattern 5: Type Checking for Dict/Set Types

**What:** Extend the checker's type system with `TYPE_DICT` and `TYPE_SET`.

```c
/* In PepperType union: */
struct { PepperType* key_type; PepperType* value_type; } dict;  /* For TYPE_DICT */
struct { PepperType* element_type; } set;                        /* For TYPE_SET */
```

**Hashability enforcement (DICT-07, SET-06):**
```c
static bool is_hashable_type(PepperTypeKind kind) {
    return kind == TYPE_INT || kind == TYPE_FLOAT ||
           kind == TYPE_STR || kind == TYPE_BOOL;
    /* TYPE_ARRAY, TYPE_DICT, TYPE_SET, TYPE_BREED are NOT hashable */
}
```

Check at type annotation resolution time for `dict[K, V]` and `set[T]`.

### Pattern 6: Structural Equality for Dicts and Sets

**What:** `values_equal()` must compare dicts/sets by content, not by pointer.

**Dict equality:** Two dicts are equal iff they have the same key-value pairs. Algorithm:
1. Same count check (fast rejection)
2. For each entry in dict A, look up key in dict B → compare values with `values_equal()`
3. All matched → equal

**Set equality:** Two sets are equal iff they have the same elements. Algorithm:
1. Same count check
2. For each element in set A, check `value_table_get` in set B's table
3. All present → equal

**Extend `values_equal()` in `value.c`:**
```c
case VAL_OBJ:
    if (AS_OBJ(a)->type != AS_OBJ(b)->type) return false;
    if (IS_STRING(a)) return AS_OBJ(a) == AS_OBJ(b);  /* Interned strings */
    if (IS_ARRAY(a)) { /* element-by-element comparison */ }
    if (IS_DICT(a)) { /* dict structural equality */ }
    if (IS_SET(a)) { /* set structural equality */ }
    return AS_OBJ(a) == AS_OBJ(b);  /* Default: pointer equality */
```

Note: Array equality is currently pointer-only (`AS_OBJ(a) == AS_OBJ(b)`). Dict/set structural equality naturally requires extending this. Consider whether to also extend arrays to structural equality (not required by this phase, but would be consistent).

### Pattern 7: Empty Set Constructor Syntax

**What:** `{}` is always an empty dict. Empty sets use `set[int]()` or `set()` with type annotation.

**Implementation:** The `set[T]()` syntax looks like a function call on a type expression. Two approaches:

1. **Parsing approach:** When the parser sees `set` followed by `[`, parse as a type annotation, then expect `()`. Create a special `NODE_SET_CONSTRUCTOR` or reuse `NODE_SET_LITERAL` with 0 elements plus a type hint.

2. **Simpler approach:** Treat `set` as an identifier. When the checker sees a call node where the callee resolves to a set type annotation, emit `OP_SET_NEW` with count 0. This requires extending the call compilation path.

**Recommended:** Parse `set[T]()` as a special expression in the parser. When we see identifier `set` followed by `[`, parse the generic type parameter, then consume `()`. Generate `NODE_SET_LITERAL` with element_count=0 and attach the resolved type. This parallels how empty arrays with type annotations work (`let s: set[int] = set[int]()`).

### Anti-Patterns to Avoid

- **Don't create separate hash table for ObjSet:** Reuse ValueTable with sentinel values. Avoids duplicating hash table code and bugs.
- **Don't add dict/set tokens to the keyword list if they conflict with identifiers:** `dict` and `set` should be type keywords like `int`, `str`, `bool` — recognized by the lexer, not as identifiers.
- **Don't implement for-each iteration over dicts by exposing ValueTable slot indices:** The internal hash table structure (capacity, tombstones) should not leak into bytecode. Use snapshot-based iteration or dedicated iterator opcodes.
- **Don't forget retain/release on dict/set contents:** Every value_table_set that overwrites must release the old value; every value_table_delete must release both key and value. Follow the ObjArray pattern from Phase 8 (INFRA-03).

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| Hash table for dict/set | Custom hash table | Existing `ValueTable` | Already tested with open addressing, tombstones, growth; handles Value keys |
| Value hashing | New hash functions | Existing `value_hash()` | Covers int, float, str, bool; handles -0.0 and NaN normalization |
| Dynamic arrays for keys()/values() | Custom list | Existing `DynArray` / `ObjArray` | Well-tested dynamic array with typed macros |
| String building for bark/fstring | Manual snprintf chains | Existing `StringBuffer` | Handles dynamic growth, used throughout codebase |
| Type name display | Manual buffer management | Existing `type_name_to_buffer` | Recursive StringBuffer-based; just add TYPE_DICT/TYPE_SET cases |

**Key insight:** Phase 8 built all the infrastructure this phase needs. The ValueTable, value_hash, retain/release patterns, and OP_INVOKE switch dispatch are specifically designed to support dict/set. The implementation is primarily about wiring these existing pieces into each pipeline layer.

## Common Pitfalls

### Pitfall 1: Retain/Release on Dict/Set Mutation

**What goes wrong:** Memory leaks or use-after-free when inserting, overwriting, or removing entries.
**Why it happens:** `ValueTable` does NOT auto-retain/release (by design — caller manages lifetimes). Every `value_table_set` that overwrites an existing entry must release the old key and value. Every `value_table_delete` must release the key and value being removed.
**How to avoid:** Wrap ValueTable operations in ObjDict/ObjSet helper functions that handle retain/release:
```c
/* In dict set: */
bool is_new = value_table_set(&dict->table, key, val);
if (is_new) {
    value_retain(key);
    value_retain(val);
} else {
    /* Key is logically the same, but still retain new val, release old val */
    value_retain(val);
    value_release(old_val);
}
```
**Warning signs:** ASan use-after-free, growing memory usage on repeated insert/delete cycles.

### Pitfall 2: obj_release Cascading Frees

**What goes wrong:** Releasing dict/set contents in `obj_free()` instead of `obj_release()` causes crashes during `intern_table_free` bulk cleanup.
**Why it happens:** `intern_table_free` iterates the objects linked list and calls `obj_free` on each. If `obj_free` releases contained Values, those releases may free other objects in the list being iterated, corrupting the iteration.
**How to avoid:** Follow the ObjArray pattern exactly: release contained Values in `obj_release()` (when ref_count hits 0, before list removal), NOT in `obj_free()`. In `obj_free()`, only free the ValueTable backing memory.
**Warning signs:** Crash in `intern_table_free`, double-free reports from ASan.

### Pitfall 3: Dict Literal Parsing Ambiguity

**What goes wrong:** Parser can't distinguish `{expr}` as set literal vs block or other construct.
**Why it happens:** `{` token could start a dict literal, set literal, or (in future languages) a block. Need lookahead after first expression.
**How to avoid:** After parsing the first expression inside `{`, check for `:` (dict) vs `,`/`}` (set). The user-locked decision makes `{}` always empty dict, so the edge case is handled.
**Warning signs:** Parse errors on valid set literals, dicts being parsed as sets or vice versa.

### Pitfall 4: type_name_full Aliasing for Compound Types

**What goes wrong:** Error messages show wrong type when two `type_name_full()` calls appear in the same printf/snprintf.
**Why it happens:** `type_name_full` uses a static `StringBuffer`. Two calls in the same expression overwrite each other.
**How to avoid:** Phase 8's fix already handles this: simple types return string literals (no aliasing), compound types use the static buffer. Since dict/set are compound types, error messages with two dict/set types in the same format string will alias. Solution: for error messages comparing two compound types, call `type_name_full` once, copy the result, then call again.
**Warning signs:** Error messages like "expected dict[str, int], got dict[str, int]" when types actually differ.

### Pitfall 5: For-Each Dict Iteration Exposing Internal Slots

**What goes wrong:** For-each loop over dict skips entries or visits tombstones.
**Why it happens:** Iterating ValueTable entries by raw index encounters empty slots and tombstones that must be skipped.
**How to avoid:** Use the snapshot approach for simplicity: compile `for (k,v) in d:` as snapshot iteration using `d.keys()` array. Or if using direct iteration, always check `is_occupied && !is_tombstone` for each slot.
**Warning signs:** Loop body never executes, or executes with garbage values, or loop count doesn't match dict.length().

### Pitfall 6: Empty Set Type Inference

**What goes wrong:** `set[int]()` doesn't parse because `set` isn't recognized as a keyword.
**Why it happens:** If `set` is only a type keyword in annotations but not in expression position, the parser won't recognize `set[int]()` as an expression.
**How to avoid:** Either (a) make `set` a lexer keyword and handle it in expression parsing, or (b) make the parser recognize identifier `set` followed by `[` as a set constructor expression. Option (a) is cleaner and consistent with how `dict` works in type annotations.
**Warning signs:** Parse error on `set[int]()`, or it being parsed as a function call on variable `set`.

## Code Examples

### Example 1: ObjDict Constructor (object.c pattern)

```c
ObjDict* new_dict(ElemTypeKind key_type, ElemTypeKind val_type) {
    ObjDict* dict = ALLOC(ObjDict, 1);
    if (dict == NULL) return NULL;

    dict->obj.type = OBJ_DICT;
    dict->obj.ref_count = 1;
    dict->obj.next = objects;
    objects = (Obj*)dict;

    dict->key_type = key_type;
    dict->value_type = val_type;
    value_table_init(&dict->table);

    return dict;
}
```

### Example 2: OP_DICT_NEW Handler (vm.c pattern)

```c
case OP_DICT_NEW: {
    uint8_t count = READ_BYTE();  /* Number of key-value pairs */

    /* Determine types from first key-value pair */
    ElemTypeKind key_type = ELEM_INT;
    ElemTypeKind val_type = ELEM_INT;
    if (count > 0) {
        Value first_key = peek(vm, count * 2 - 1);
        Value first_val = peek(vm, count * 2 - 2);
        /* Map Value type to ElemTypeKind */
        key_type = value_to_elem_type(first_key);
        val_type = value_to_elem_type(first_val);
    }

    ObjDict* dict = new_dict(key_type, val_type);

    /* Stack has: [k0, v0, k1, v1, ..., kN-1, vN-1] with kN-1 deepest */
    for (int i = count - 1; i >= 0; i--) {
        Value key = peek(vm, i * 2 + 1);
        Value val = peek(vm, i * 2);
        value_retain(key);
        value_retain(val);
        value_table_set(&dict->table, key, val);
    }
    vm->stack_top -= count * 2;

    if (!push(vm, OBJ_VAL(dict))) return INTERPRET_RUNTIME_ERROR;
    break;
}
```

### Example 3: invoke_dict_method Pattern (vm.c)

```c
static InterpretResult invoke_dict_method(VM* vm, ObjString* method_name, uint8_t arg_count) {
    Value receiver = peek(vm, arg_count);
    ObjDict* dict = AS_DICT(receiver);

    /* has(key) -> bool */
    if (method_name->length == 3 && memcmp(method_name->chars, "has", 3) == 0) {
        if (arg_count != 1) {
            runtime_error(vm, "has() takes exactly 1 argument, pup!");
            return INTERPRET_RUNTIME_ERROR;
        }
        Value key = peek(vm, 0);
        bool found = value_table_get(&dict->table, key, NULL);
        vm->stack_top -= arg_count + 1;
        push(vm, BOOL_VAL(found));
        return INTERPRET_OK;
    }

    /* length() -> int */
    if (method_name->length == 6 && memcmp(method_name->chars, "length", 6) == 0) {
        if (arg_count != 0) {
            runtime_error(vm, "length() takes no arguments, pup!");
            return INTERPRET_RUNTIME_ERROR;
        }
        vm->stack_top -= arg_count + 1;
        push(vm, INT_VAL(dict->table.count));
        return INTERPRET_OK;
    }

    /* ... more methods ... */

    runtime_error(vm, "Dict has no method '%.*s', pup!",
                  method_name->length, method_name->chars);
    return INTERPRET_RUNTIME_ERROR;
}
```

### Example 4: Type Checker Dict Method Checking (checker.c pattern)

```c
if (recv_type.kind == TYPE_DICT) {
    /* has(key) -> bool */
    if (method_name.length == 3 && memcmp(method_name.start, "has", 3) == 0) {
        if (node->call.arg_count != 1) {
            type_error(c, node, "has() takes exactly 1 argument, pup!");
            return TYPE_ERROR_VAL;
        }
        PepperType arg_type = check_node(c, node->call.args[0], NULL);
        if (arg_type.kind != TYPE_ERROR && recv_type.dict.key_type != NULL &&
            !types_equal(&arg_type, recv_type.dict.key_type)) {
            type_error(c, node->call.args[0],
                       "has() argument must be %s, got %s",
                       type_name_full(recv_type.dict.key_type),
                       type_name_full(&arg_type));
            return TYPE_ERROR_VAL;
        }
        return TYPE_BOOL_VAL;
    }
    /* ... more methods ... */
}
```

### Example 5: Structural Equality for Dicts (value.c)

```c
/* Inside values_equal, after OBJ type check: */
if (IS_DICT(a) && IS_DICT(b)) {
    ObjDict* da = AS_DICT(a);
    ObjDict* db = AS_DICT(b);
    if (da->table.count != db->table.count) return false;
    /* Check every entry in A exists with equal value in B */
    for (int i = 0; i < da->table.capacity; i++) {
        ValueEntry* entry = &da->table.entries[i];
        if (!entry->is_occupied) continue;
        Value found_val;
        if (!value_table_get(&db->table, entry->key, &found_val)) return false;
        if (!values_equal(entry->value, found_val)) return false;
    }
    return true;
}
```

## State of the Art

| Old Approach | Current Approach | When Changed | Impact |
|--------------|------------------|--------------|--------|
| String-keyed Table for all uses | Value-keyed ValueTable for collections | Phase 8 | ObjDict/ObjSet can use Value keys directly; no string conversion needed |
| Static char buffer for type names | StringBuffer-based type_name_to_buffer | Phase 8 (plan 04) | dict[K,V] / set[T] type names render correctly without buffer overflow |
| Per-type if/else chain in OP_INVOKE | Switch-on-ObjType dispatch | Phase 8 (plan 02) | New OBJ_DICT/OBJ_SET cases slot directly into existing switch |
| Manual retain/release | Established pattern in obj_release | Phase 8 (plan 01) | Dict/set follow same pattern; release contents in obj_release, not obj_free |

## Open Questions

1. **For-each iteration implementation strategy**
   - What we know: User wants `for x in arr`, `for (k,v) in d`, `for x in s` syntax
   - What's unclear: Whether to implement via new opcodes (OP_ITER_INIT/OP_ITER_NEXT) or via desugaring to snapshot-based range loops
   - Recommendation: Start with **snapshot desugaring** (compile `for (k,v) in d` as `let _keys = d.keys(); for i in 0.._keys.length(): let k = _keys[i]; let v = d[k]; body`). This is simpler, uses existing infrastructure, and matches the "no insertion-order guarantee" constraint. Defer dedicated iterator opcodes to a future optimization phase. For arrays and sets, similarly desugar via index-based iteration.

2. **ElemTypeKind expansion for ObjDict/ObjSet**
   - What we know: ObjArray uses `ElemTypeKind` (ELEM_INT, ELEM_FLOAT, ELEM_BOOL, ELEM_STR) for runtime type tagging
   - What's unclear: Whether ObjDict/ObjSet need the same tags or can rely solely on compile-time type checking
   - Recommendation: Include ElemTypeKind tags on ObjDict (key_type, value_type) and ObjSet (element_type) for consistency with ObjArray and for better runtime error messages. The existing ELEM_* values suffice since dict keys and set elements must be hashable (int/float/str/bool only).

3. **`set[T]()` constructor syntax parsing**
   - What we know: Empty set requires constructor syntax since `{}` is an empty dict
   - What's unclear: Exactly how to parse `set[int]()` — is `set` a keyword or identifier? How does `[int]` get parsed as a type parameter?
   - Recommendation: Add `TOKEN_SET_TYPE` and `TOKEN_DICT_TYPE` as lexer keywords. In expression position, when the parser sees `TOKEN_SET_TYPE` followed by `[`, parse a type parameter, expect `]`, then expect `()`. This creates a `NODE_SET_LITERAL` with 0 elements and a type annotation. This is analogous to how `TOKEN_LEFT_BRACKET` signals array type in annotations.

4. **Stack layout for OP_DICT_NEW/OP_SET_NEW count limit**
   - What we know: OP_ARRAY_NEW uses a uint8_t count operand (max 255 elements)
   - What's unclear: Is 255 sufficient for dict/set literals? Could someone write a 256+ element literal?
   - Recommendation: Use uint8_t for now (matches array pattern). Literal dicts/sets with 255+ entries are extremely rare. Can upgrade to 16-bit count if needed later.

5. **Mutating method return values in checker**
   - What we know: `.add()` and `.remove()` return nothing (void). `.push()` on arrays returns the array for method chaining.
   - What's unclear: Should the checker type these as TYPE_VOID or return the collection type for consistency?
   - Recommendation: Return TYPE_VOID for mutating dict/set methods (`.add()`, `.remove()`), matching the user decision that they "return nothing." This differs from array `.push()` which returns the array, but is the explicit locked decision.

## Sources

### Primary (HIGH confidence)
- Codebase analysis of `src/vm/object.{h,c}` — ObjArray pattern for new collection types
- Codebase analysis of `src/common/value_table.{h,c}` — Backing store for dict/set
- Codebase analysis of `src/vm/value.{h,c}` — value_hash, value_is_hashable, values_equal
- Codebase analysis of `src/checker/checker.{h,c}` — TYPE_ARRAY pattern, resolve_type, check_invoke, type_name_to_buffer
- Codebase analysis of `src/compiler/compiler.c` — OP_ARRAY_NEW, OP_INVOKE, OP_INDEX_GET/SET compilation patterns
- Codebase analysis of `src/vm/vm.c` — invoke_array_method, OP_INVOKE switch dispatch, OP_INDEX_GET/SET handlers
- Codebase analysis of `src/parser/parser.c` — array_lit, parse_type_annotation, parse_loop, Pratt parser rules table
- Phase 8 summaries and CONTEXT.md decisions

### Secondary (MEDIUM confidence)
- Standard language implementation patterns for hash-based dict/set (Python dict/set, Lua tables, clox hash tables)

## Metadata

**Confidence breakdown:**
- Standard stack: HIGH - All infrastructure exists in codebase from Phase 8; extending, not creating
- Architecture: HIGH - Every pattern follows existing array/string implementation templates
- Pitfalls: HIGH - Retain/release and iteration pitfalls based on concrete codebase analysis of existing patterns
- For-each iteration: MEDIUM - Multiple viable approaches; snapshot desugaring is safe but may need refinement during planning

**Research date:** 2026-02-26
**Valid until:** 2026-03-26 (stable — internal codebase, no external dependencies)
