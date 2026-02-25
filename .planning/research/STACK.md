# Stack Research

**Domain:** v1.1 language completeness features for Pepper bytecode compiler + VM (C17)
**Researched:** 2026-02-26
**Confidence:** HIGH

This document covers the internal implementation techniques, data structures, and architectural patterns needed to add dictionaries, sets, tuples, matrices, default parameters, pattern matching, and single inheritance with virtual dispatch to Pepper's existing C-based bytecode compiler and stack-based VM. No external dependencies are added -- all changes are to Pepper's own source.

The existing toolchain (C17, CMake, Ninja, Unity, ASan/UBSan, linenoise) is validated and unchanged. See the v1.0 STACK.md for those decisions. This document focuses exclusively on what v1.1 adds.

## Recommended Stack

### New Internal Components

These are not external libraries. They are new modules or extensions within Pepper's own codebase.

| Component | Location | Purpose | Why This Approach |
|-----------|----------|---------|-------------------|
| `ObjDict` | `src/vm/object.{h,c}` | Heap-allocated dictionary type using Value-keyed hash table | Pepper's existing `Table` is string-keyed (`const char*`); dicts need `Value` keys (int, float, str, bool) for `dict[42]` or `dict["key"]` |
| `ObjSet` | `src/vm/object.{h,c}` | Heap-allocated set type as value-keyed hash table with no payload | Shares the Value-keyed hash table with ObjDict; set is dict-without-values |
| `ObjTuple` | `src/vm/object.{h,c}` | Heap-allocated immutable fixed-size heterogeneous collection | Lightweight: flat `Value[]` array with `count`, no DynArray overhead; immutable after construction |
| `ObjMatrix` | `src/vm/object.{h,c}` | Heap-allocated 2D numeric array with row-major `double[]` storage | Flat `double*` array avoids pointer chasing; row-major matches C memory layout and BLAS conventions |
| Value hash function | `src/vm/value.{h,c}` | Hash any `Value` for use as dict/set key | Needed because existing `fnv1a_hash` only hashes `const char*`; must hash int/float/str/bool |
| Value-keyed hash table | `src/common/value_table.{h,c}` | Open-addressing hash table with `Value` keys and `Value` values | Separate from string-keyed `Table` to avoid breaking existing code; same linear-probing design |
| Default param encoding | `src/compiler/compiler.c`, `src/vm/vm.c` | VM fills missing args from stored defaults at call time | Defaults stored in `ObjFunction`; VM checks arg count and pushes defaults for missing trailing params |
| Pattern match compilation | `src/compiler/compiler.c` | Compile extended `sniff` with pattern arms to cascading conditional jumps | Extends existing `emit_if` pattern; no decision tree needed for v1.1 value/type matching |
| Inheritance support | `src/vm/object.{h,c}`, `src/vm/vm.c` | Copy-down inheritance for breed methods | Proven by clox; single hash table lookup for inherited methods; zero runtime overhead vs. MRO walk |

### New Opcodes

| Opcode | Encoding | Purpose | Why Needed |
|--------|----------|---------|------------|
| `OP_DICT_NEW` | `[opcode][count]` | Pop `count*2` values (key,val pairs), push ObjDict | Mirrors `OP_ARRAY_NEW` pattern; single instruction for literal construction |
| `OP_SET_NEW` | `[opcode][count]` | Pop `count` values, push ObjSet | Same pattern as ARRAY_NEW/DICT_NEW |
| `OP_TUPLE_NEW` | `[opcode][count]` | Pop `count` values, push ObjTuple | Tuples are immutable; sealed after construction |
| `OP_MATRIX_NEW` | `[opcode][rows][cols]` | Pop `rows*cols` float values, push ObjMatrix | Dedicated opcode because matrix has fixed row/col dimensions known at compile time |
| `OP_INHERIT` | `[opcode]` | Pop superclass, peek subclass, copy methods down | Proven by clox; essential for single inheritance |
| `OP_GET_SUPER` | `[opcode][name_constant]` | Access superclass method for `super.method()` calls | Needed for explicit super calls in overriding tricks |
| `OP_SUPER_INVOKE` | `[opcode][name_constant][arg_count]` | Combined super method lookup + call | Optimization: avoids creating bound method object for `super.method(args)` |
| `OP_IS` | `[opcode][type_tag]` | Type test: pop value, push bool | For pattern matching `sniff x is int:` arms; runtime type checking |
| `OP_UNPACK` | `[opcode][count]` | Pop tuple, push `count` elements onto stack | For tuple destructuring in pattern matching and let bindings |

**Opcode encoding note:** All new opcodes follow the existing variable-length encoding scheme. `OP_DICT_NEW`, `OP_SET_NEW`, `OP_TUPLE_NEW` use `[opcode][uint8_t count]` (max 255 elements per literal). `OP_MATRIX_NEW` uses `[opcode][uint8_t rows][uint8_t cols]` (max 255x255). `OP_INHERIT` is a bare opcode (operands on stack). `OP_IS` uses `[opcode][uint8_t type_tag]` where the type tag maps to an internal enum.

### New AST Node Types

| Node Type | Purpose | How It Feeds Compiler |
|-----------|---------|----------------------|
| `NODE_DICT_LITERAL` | `{"key": val, ...}` | Compiler emits key/val pairs then `OP_DICT_NEW` |
| `NODE_SET_LITERAL` | `{val, val, ...}` | Compiler emits values then `OP_SET_NEW` |
| `NODE_TUPLE_LITERAL` | `(val, val, ...)` | Compiler emits values then `OP_TUPLE_NEW` |
| `NODE_MATRIX_LITERAL` | `[[1.0, 2.0], [3.0, 4.0]]` | Compiler emits floats then `OP_MATRIX_NEW` |
| `NODE_MATCH_ARM` | Pattern arm inside extended `sniff` | Compiler emits test + conditional jump per arm |
| `NODE_DEFAULT_PARAM` | Extension of `NODE_PARAM` with default expr | Parser stores default AST expr; compiler stores evaluated constant in ObjFunction |

### New Type System Additions

| Type Kind | Checker Representation | Type Annotation Syntax | Notes |
|-----------|----------------------|----------------------|-------|
| `TYPE_DICT` | `PepperType.dict.{key_type, value_type}` | `dict[str, int]` | Both key and value types tracked; keys must be hashable (int, float, str, bool) |
| `TYPE_SET` | `PepperType.set.{element_type}` | `set[int]` | Element type must be hashable |
| `TYPE_TUPLE` | `PepperType.tuple.{element_types[], count}` | `(int, str, bool)` | Heterogeneous; each position has its own type |
| `TYPE_MATRIX` | `PepperType.matrix` (always float) | `matrix` | Single type; always `float` elements; rows/cols are runtime-only properties |

### New Token Types

| Token | Lexeme | Purpose |
|-------|--------|---------|
| `TOKEN_DICT_TYPE` | `dict` | Type annotation keyword for dictionaries |
| `TOKEN_SET_TYPE` | `set` | Type annotation keyword for sets |
| `TOKEN_MATRIX_TYPE` | `matrix` | Type annotation keyword for matrices |
| `TOKEN_IS` | `is` | Type test operator for pattern matching |
| `TOKEN_ARROW` | `=>` | Pattern arm result separator |
| `TOKEN_UNDERSCORE` | `_` | Wildcard pattern |
| `TOKEN_EXTENDS` | `extends` | Breed inheritance syntax |
| `TOKEN_SUPER` | `super` | Superclass method access in breed methods |

## Detailed Design Rationale

### 1. Value-Keyed Hash Table (for dict and set)

**Problem:** Pepper's existing `Table` (in `table.h/c`) uses `const char* key` with `int key_length` and `uint32_t hash`. This works for string interning, VM globals, ObjClass methods, ObjInstance fields, and module loading. But a user-facing dictionary type needs arbitrary `Value` keys: `my_dict[42]`, `my_dict[3.14]`, `my_dict["name"]`, `my_dict[good]`.

**Decision: New `ValueTable` alongside existing `Table`.**

Do NOT modify the existing `Table`. It is used in 6+ subsystems (VM globals, string interning, module table, ObjClass methods, ObjInstance fields, loaded_modules) and its `const char*` key type enables critical optimizations (pointer comparison for interned strings, direct `memcmp` without unpacking tagged unions). Changing `Table` risks cascading breakage across all of v1.0.

Instead, create `src/common/value_table.h` and `src/common/value_table.c`:

```c
typedef struct {
    Value key;
    Value value;
    bool is_occupied;
    bool is_tombstone;
} ValueEntry;

typedef struct {
    ValueEntry* entries;
    int count;
    int capacity;
} ValueTable;

void value_table_init(ValueTable* table);
void value_table_free(ValueTable* table);
bool value_table_set(ValueTable* table, Value key, Value value);
bool value_table_get(ValueTable* table, Value key, Value* out);
bool value_table_delete(ValueTable* table, Value key);
```

Same open-addressing linear-probing design as existing `Table`, same 0.75 load factor, same tombstone handling. The only difference is the key type.

**Value hashing** -- add `value_hash()` to `src/vm/value.h/c`:

```c
uint32_t value_hash(Value value) {
    switch (value.type) {
        case VAL_BOOL:
            return AS_BOOL(value) ? 1u : 0u;
        case VAL_INT: {
            // Splitmix64 finalizer for integer hashing
            uint64_t h = (uint64_t)AS_INT(value);
            h = (h ^ (h >> 30)) * 0xbf58476d1ce4e5b9ULL;
            h = (h ^ (h >> 27)) * 0x94d049bb133111ebULL;
            return (uint32_t)(h ^ (h >> 31));
        }
        case VAL_FLOAT: {
            double d = AS_FLOAT(value);
            if (d == 0.0) d = 0.0;  // Normalize -0.0 to +0.0
            uint64_t bits;
            memcpy(&bits, &d, sizeof(bits));
            return (uint32_t)(bits ^ (bits >> 32));
        }
        case VAL_OBJ: {
            if (OBJ_TYPE(value) == OBJ_STRING) {
                return AS_STRING(value)->hash;  // Reuse cached FNV-1a
            }
            return 0;  // Non-hashable obj types should be caught by type checker
        }
    }
    return 0;
}
```

**Why splitmix64 for integers:** FNV-1a (used for strings) is byte-oriented and designed for variable-length data. For 64-bit integers, splitmix64's bit-mixing avalanche is faster (3 multiplies vs. 8 byte iterations) and has better distribution properties for sequential keys (common in loop counters used as dict keys).

**Why `memcpy` for float hashing:** Type-punning `double` to `uint64_t` via pointer cast is undefined behavior in C. `memcpy` is the correct portable approach, and compilers optimize it to a register move.

**Why `values_equal` needs no changes:** The existing `values_equal` in `value.c` already does structural equality: int==int, float==float, bool==bool, string pointer equality (interned). This is exactly what dict key comparison needs. For non-interned strings, pointer equality would be wrong -- but Pepper interns all strings, so pointer equality is correct.

### 2. ObjDict Runtime Representation

```c
typedef struct {
    Obj obj;
    ValueTable table;
    ElemTypeKind key_type;   // Runtime key type tag
    ElemTypeKind val_type;   // Runtime value type tag
} ObjDict;
```

**Why store key_type/val_type at runtime:** Matches the existing pattern where `ObjArray` stores `ElemTypeKind element_type`. The type checker enforces `dict[str, int]` at compile time, but the runtime tag provides defense-in-depth and enables meaningful runtime error messages ("expected str key, got int").

**ElemTypeKind extension:** Add `ELEM_DICT`, `ELEM_SET`, `ELEM_TUPLE`, `ELEM_MATRIX`, `ELEM_BREED` variants for nested container types. Or: switch to using `PepperTypeKind` directly (it already has all needed variants). Since `ElemTypeKind` currently mirrors `PepperTypeKind` with fewer variants, extending it is simpler for backward compatibility.

**Methods (dispatched through OP_INVOKE, like string/array methods):**
- `length()` -> int
- `contains(key)` -> bool
- `remove(key)` -> void
- `keys()` -> array of key type
- `values()` -> array of value type

**Dict literal syntax and compilation:**

```pepper
let ages: dict[str, int] = {"alice": 30, "bob": 25}
```

Parser produces `NODE_DICT_LITERAL` with key-value pairs. Compiler emits:
1. Push each key and value in order: `key0, val0, key1, val1, ...`
2. `OP_DICT_NEW` with count (number of key-value pairs)

VM handler for `OP_DICT_NEW`:
```c
case OP_DICT_NEW: {
    uint8_t count = READ_BYTE();
    ObjDict* dict = new_dict(/* key_type, val_type from constant pool or inferred */);
    for (int i = count - 1; i >= 0; i--) {
        Value val = pop(vm);
        Value key = pop(vm);
        value_table_set(&dict->table, key, val);
    }
    push(vm, OBJ_VAL(dict));
    break;
}
```

### 3. ObjSet Runtime Representation

```c
typedef struct {
    Obj obj;
    ValueTable table;       // Keys only; values stored as BOOL_VAL(true)
    ElemTypeKind elem_type;
} ObjSet;
```

**Why reuse ValueTable:** A set is a degenerate dictionary. Store `BOOL_VAL(true)` as the value for each entry. This avoids duplicating the hash table implementation. The minor space waste (one `Value` per entry for the unused value) is negligible vs. implementation simplicity. An alternative would be a dedicated `ValueSet` with entries that have no value field, saving 16 bytes per entry -- but this is premature optimization for v1.1.

**Methods:** `length()`, `contains(val)`, `add(val)`, `remove(val)`, `union(other)`, `intersection(other)`, `difference(other)`.

### 4. ObjTuple Runtime Representation

```c
typedef struct {
    Obj obj;
    Value* elements;   // Heap-allocated fixed-size array (sealed after construction)
    int count;
} ObjTuple;
```

**Why flat `Value*` (not `DynArray`):** Tuples are immutable and fixed-size. No need for DynArray's capacity tracking or growth logic. A bare `Value*` with `count` is the minimal representation. Sealed after `OP_TUPLE_NEW` -- no push/pop/resize. Attempting to mutate a tuple is caught by the type checker at compile time.

**Why no per-element type array at runtime:** The type checker tracks per-position types (e.g., `(int, str, bool)` knows position 0 is int, position 1 is str, etc.), but at runtime each `Value` already carries its `ValueType` tag in the tagged union. This matches Pepper's existing approach where the VM trusts the type checker and only does minimal runtime type validation.

**Indexing:** Tuples support `OP_INDEX_GET` with integer keys (extend the existing handler to check for `OBJ_TUPLE`). Return the `Value` at that position. Index out of bounds is a runtime error. Tuples do NOT support `OP_INDEX_SET` -- the type checker rejects mutation of immutable types.

**Tuple destructuring via `OP_UNPACK`:**

```pepper
let (x, y) = get_point()    # Destructuring assignment
```

`OP_UNPACK` pops a tuple from the stack and pushes its elements individually:
```c
case OP_UNPACK: {
    uint8_t count = READ_BYTE();
    Value val = pop(vm);
    if (!IS_OBJ(val) || OBJ_TYPE(val) != OBJ_TUPLE) {
        runtime_error(vm, "Ruh-roh! Can only unpack tuples, pup!");
        return INTERPRET_RUNTIME_ERROR;
    }
    ObjTuple* tuple = (ObjTuple*)AS_OBJ(val);
    if (tuple->count != count) {
        runtime_error(vm, "Ruh-roh! Expected %d values but tuple has %d, pup!",
                      count, tuple->count);
        return INTERPRET_RUNTIME_ERROR;
    }
    for (int i = 0; i < count; i++) {
        push(vm, tuple->elements[i]);
    }
    break;
}
```

### 5. ObjMatrix Runtime Representation

```c
typedef struct {
    Obj obj;
    double* data;    // Row-major flat array: data[row * cols + col]
    int rows;
    int cols;
} ObjMatrix;
```

**Why raw `double*` instead of `Value*`:** Matrices are always numeric (float). Storing raw `double` avoids the 16-byte `Value` tagged union overhead per element (down to 8 bytes per element). For a 100x100 matrix, this saves 80KB. It also enables future SIMD optimization (SSE/AVX operate on contiguous `double` arrays) and is compatible with BLAS/LAPACK conventions if ever needed.

**Why row-major:** C arrays are row-major by convention. `data[row * cols + col]` with no stride calculations. Matches the visual layout in Pepper source: `[[1, 2], [3, 4]]` where the first inner list is row 0.

**Matrix indexing:** Use `m.get(row, col)` / `m.set(row, col, value)` methods dispatched through `OP_INVOKE`. Alternatively, introduce `OP_MATRIX_GET` and `OP_MATRIX_SET` opcodes that pop `col`, `row`, and `matrix` from the stack. The method approach is simpler (reuses existing `OP_INVOKE` dispatch) and avoids new opcodes. The opcode approach is faster for hot loops but adds VM complexity.

**Recommendation:** Start with method dispatch (`m.get(row, col)`), add dedicated opcodes only if profiling shows matrix access is a bottleneck. This follows the existing pattern where string/array methods use `OP_INVOKE`.

**Operations (all as methods dispatched through `OP_INVOKE`):**
- `m.rows()` -> int, `m.cols()` -> int
- `m.get(row, col)` -> float, `m.set(row, col, value)` -> void
- `m.transpose()` -> matrix (returns new matrix)
- Arithmetic: overload `OP_ADD`/`OP_MULTIPLY` in the VM to handle matrix operands for element-wise and matrix multiplication

### 6. Default Parameters

**Problem:** Allow `fn greet(name: str, greeting: str = "Hello"):` where trailing parameters have default values.

**Decision: Store defaults in ObjFunction; VM fills missing args at call time.**

This is the cleanest separation of concerns. The compiler evaluates default expressions at function definition time and stores the resulting `Value` constants in the `ObjFunction`. At call time, the VM detects missing trailing arguments and pushes the stored defaults.

**ObjFunction changes:**

```c
typedef struct {
    Obj obj;
    int arity;             // Total parameter count (required + optional)
    int default_count;     // Number of trailing parameters with defaults
    Value* defaults;       // Array of default_count Values (NULL if 0)
    int upvalue_count;
    Chunk chunk;
    ObjString* name;
} ObjFunction;
```

**Invariant:** Defaults are always trailing. If a function has 5 params and 2 defaults, params 3 and 4 (0-indexed) have defaults. The first 3 are required.

**Parser changes:** `NODE_PARAM` gains an optional `default_value` field (`ASTNode*`, NULL if no default). The parser enforces that all default params come after all required params (no gaps).

**Type checker changes:** Validate that the default expression's type matches the parameter's declared type. Validate that no required param follows a default param.

**Compiler changes:** When compiling a `NODE_FN_DEF`:
1. Count params with defaults -> `fn->default_count`
2. Compile each default expression in the function compiler's scope (they must be constant-evaluable or at least evaluable at definition time)
3. Store the resulting `Value` constants in `fn->defaults[]`

**VM changes to OP_CALL:**

```c
// In OP_CALL handler, after getting the closure:
int min_arity = fn->arity - fn->default_count;
if (arg_count < min_arity || arg_count > fn->arity) {
    runtime_error(vm, "Ruh-roh! '%s' expects %d to %d arguments but got %d, pup!",
                  fn->name->chars, min_arity, fn->arity, arg_count);
    return INTERPRET_RUNTIME_ERROR;
}

// Push missing defaults onto the stack
for (int i = arg_count; i < fn->arity; i++) {
    int default_idx = i - (fn->arity - fn->default_count);
    push(vm, fn->defaults[default_idx]);
}
// Now arg_count == fn->arity for the call frame setup
```

**Why not compiler-side expansion at call site:** That approach requires the compiler to know the callee's defaults when compiling the call, which requires cross-function analysis. Pepper's compiler is single-pass per function body. Storing defaults in `ObjFunction` and letting the VM fill them is simpler and works for closures, callbacks, and higher-order functions where the callee is not known at compile time.

**Restriction for v1.1:** Default values must be compile-time constants (int/float/str/bool literals, `good`, `bad`). Expressions like `fn foo(x: int = bar())` are deferred to a future version because they require compiling and executing arbitrary expressions at function definition time.

### 7. Pattern Matching Compilation

**Pepper syntax extension:** Extend `sniff` to support pattern arms.

```pepper
sniff value:
    is int:
        bark("It's an integer")
    is str:
        bark("It's a string")
    == 42:
        bark("The answer!")
    (a, b):
        bark("A tuple: " + str(a) + ", " + str(b))
    _:
        bark("Something else")
```

**Compilation strategy: Cascading conditional jumps (not decision trees).**

For v1.1, Pepper's pattern matching handles value equality and type testing, not full structural destructuring with nested patterns. The compiler generates code equivalent to an if/elif chain:

1. Evaluate the scrutinee once, store in a hidden local variable.
2. For each arm:
   - **Value pattern** (`== 42`): emit `OP_GET_LOCAL(scrutinee)`, `OP_CONSTANT(42)`, `OP_EQUAL`, `OP_JUMP_IF_FALSE(next_arm)`.
   - **Type pattern** (`is int`): emit `OP_GET_LOCAL(scrutinee)`, `OP_IS(TYPE_TAG_INT)`, `OP_JUMP_IF_FALSE(next_arm)`.
   - **Tuple destructure** (`(a, b)`): emit `OP_GET_LOCAL(scrutinee)`, `OP_UNPACK(2)`, which pushes elements as new locals `a` and `b`.
   - **Wildcard** (`_`): no test; always matches. Must be the last arm.
3. Each arm body is a block. After each body, `OP_JUMP` to end of entire match.
4. If no arm matches and no wildcard, emit runtime error.

**Why cascading jumps, not decision trees:** Decision trees (Maranget 2008) optimize multi-column pattern matching where each row tests multiple values simultaneously. Pepper v1.1 matches a single scrutinee against value/type tests -- this is structurally identical to an if/elif chain. Cascading jumps are trivial to implement (reuses the existing `emit_if` jump infrastructure), easy to debug, and have O(n) overhead in the number of arms, which is acceptable for typical match statements (5-20 arms). Decision trees can be added later if nested destructuring patterns are introduced.

**OP_IS implementation:**

```c
case OP_IS: {
    uint8_t type_tag = READ_BYTE();
    Value val = pop(vm);
    bool result = false;
    switch (type_tag) {
        case 0: result = IS_INT(val); break;
        case 1: result = IS_FLOAT(val); break;
        case 2: result = IS_BOOL(val); break;
        case 3: result = IS_STRING(val); break;
        case 4: result = IS_ARRAY(val); break;
        case 5: result = IS_OBJ(val) && OBJ_TYPE(val) == OBJ_DICT; break;
        case 6: result = IS_OBJ(val) && OBJ_TYPE(val) == OBJ_SET; break;
        case 7: result = IS_OBJ(val) && OBJ_TYPE(val) == OBJ_TUPLE; break;
        case 8: result = IS_OBJ(val) && OBJ_TYPE(val) == OBJ_MATRIX; break;
        case 9: result = IS_INSTANCE(val); break;
        // Breed-specific: case 10+ for named breeds (name stored as constant)
    }
    push(vm, BOOL_VAL(result));
    break;
}
```

For breed-specific type tests (`is Dog`), the compiler would emit `OP_IS` with a tag indicating "check instance breed name" followed by the breed name constant, or use a separate `OP_IS_BREED` opcode. The simpler approach is to always use `OP_IS` with a numeric tag and handle named breeds via a subsequent check.

### 8. Single Inheritance with Virtual Dispatch

**Decision: Copy-down inheritance (the clox pattern).**

When a subclass is declared, ALL methods from the superclass are copied into the subclass's method table. This means `OP_INVOKE` on an instance does a single hash table lookup in `instance->klass->methods` regardless of inheritance depth. No MRO chain walk, no vtable pointer indirection, no per-call overhead proportional to inheritance depth.

**Why copy-down works for Pepper:**
- Pepper breeds are closed (methods are defined at declaration time; no monkey-patching)
- Single inheritance only (no diamond problem, no C3 linearization needed)
- Methods are already stored in `ObjClass.methods` Table with string keys
- `OP_INVOKE` already looks up methods in `instance->klass->methods` -- zero changes to method dispatch logic
- Method override happens naturally: when the subclass defines a method with the same name, `table_set` overwrites the copied parent method

**ObjClass changes:**

```c
typedef struct ObjClass {
    Obj obj;
    ObjString* name;
    struct ObjClass* superclass;   // NEW: pointer to parent breed (NULL if no parent)
    Table methods;                 // Inherited methods are copied down at declaration time
    ObjString** field_names;       // Concatenated: [super_fields..., own_fields...]
    int field_count;               // Total field count (inherited + own)
    int own_field_count;           // NEW: fields declared in this breed only
} ObjClass;
```

**Inherited fields:** When a subclass is constructed, its `field_names` array is the concatenation of the superclass's fields followed by its own fields: `[super_field_0, ..., super_field_n, own_field_0, ..., own_field_m]`. This means the ObjInstance fields table includes all fields. Construction requires arguments for ALL fields (inherited + own). The compiler reorders named arguments to match this combined field order.

**OP_INHERIT implementation:**

```c
case OP_INHERIT: {
    Value superclass_val = peek(vm, 1);
    Value subclass_val = peek(vm, 0);

    if (!IS_CLASS(superclass_val)) {
        runtime_error(vm, "Ruh-roh! Superclass must be a breed, pup!");
        return INTERPRET_RUNTIME_ERROR;
    }

    ObjClass* super = AS_CLASS(superclass_val);
    ObjClass* sub = AS_CLASS(subclass_val);

    // Copy all methods from super to sub (copy-down)
    for (int i = 0; i < super->methods.capacity; i++) {
        Entry* entry = &super->methods.entries[i];
        if (entry->is_occupied) {
            table_set(&sub->methods, entry->key, entry->key_length, entry->value);
        }
    }

    sub->superclass = super;
    pop(vm);  // Pop subclass, leaving superclass on stack for 'super' variable
    break;
}
```

**Super calls -- the "super" variable approach (from clox):**

The compiler creates a lexical scope around the subclass body that contains a hidden local variable named `super` holding the superclass reference. This variable is captured as an upvalue by methods that use `super.method()`. At runtime, `OP_GET_SUPER` looks up the method in the superclass's method table (not the subclass), enabling the overridden version to be called.

```c
case OP_GET_SUPER: {
    uint8_t name_idx = READ_BYTE();
    Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
    ObjString* method_name = AS_STRING(name_val);

    ObjClass* superclass = AS_CLASS(pop(vm));  // Pop the superclass
    ObjClosure* method = (ObjClosure*)table_get(
        &superclass->methods, method_name->chars, method_name->length);

    if (method == NULL) {
        runtime_error(vm, "Ruh-roh! Superclass '%s' has no method '%.*s', pup!",
                      superclass->name->chars, method_name->length, method_name->chars);
        return INTERPRET_RUNTIME_ERROR;
    }

    // Create a bound method (or just push the closure for OP_SUPER_INVOKE)
    push(vm, OBJ_VAL(method));
    break;
}
```

**OP_SUPER_INVOKE** combines the super lookup and method call into a single instruction (optimization to avoid creating a bound method object):

```c
case OP_SUPER_INVOKE: {
    uint8_t name_idx = READ_BYTE();
    uint8_t arg_count = READ_BYTE();
    Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
    ObjString* method_name = AS_STRING(name_val);

    ObjClass* superclass = AS_CLASS(pop(vm));
    ObjClosure* method = (ObjClosure*)table_get(
        &superclass->methods, method_name->chars, method_name->length);

    if (method == NULL) {
        runtime_error(vm, "Ruh-roh! Superclass '%s' has no method '%.*s', pup!",
                      superclass->name->chars, method_name->length, method_name->chars);
        return INTERPRET_RUNTIME_ERROR;
    }

    // Set up call frame (receiver is already on the stack below the args)
    CallFrame* new_frame = &vm->frames[vm->frame_count++];
    new_frame->closure = method;
    new_frame->chunk = &method->function->chunk;
    new_frame->ip = method->function->chunk.code;
    new_frame->slots = vm->stack_top - arg_count - 1;
    new_frame->fn_name = method->function->name ? method->function->name->chars : "?";
    new_frame->source = frame->source;
    new_frame->file_path = frame->file_path;
    frame = new_frame;
    break;
}
```

**Syntax:**

```pepper
breed Animal:
    name: str
    sound: str

    trick speak() -> str:
        fetch paw.name + " says " + paw.sound

breed Dog extends Animal:
    trick speak() -> str:
        fetch super.speak() + "!"
```

**Compiler changes for breed declaration with `extends`:**
1. Parse `extends SuperName` after breed name
2. Look up superclass local variable (must be declared before subclass)
3. Emit `OP_CLASS` for the subclass
4. Emit `OP_GET_LOCAL` for the superclass
5. Emit `OP_INHERIT` (copies methods, stores superclass reference)
6. Create hidden `super` local variable bound to the superclass
7. Compile subclass methods as closures (overrides naturally replace copied methods via `table_set`)
8. Methods that reference `super` capture it via the upvalue mechanism

### 9. Type Checker Extensions

**PepperTypeKind additions:**

```c
typedef enum PepperTypeKind {
    // ... existing types ...
    TYPE_DICT,      // dict[K, V]
    TYPE_SET,       // set[T]
    TYPE_TUPLE,     // (T1, T2, ...)
    TYPE_MATRIX,    // matrix (always float elements)
} PepperTypeKind;
```

**PepperType union extensions:**

```c
struct PepperType {
    PepperTypeKind kind;
    union {
        struct { PepperType* element_type; } array;
        struct { const char* name; int name_len; } breed;
        struct { PepperType* param_types; int param_count; PepperType* return_type; } function;
        // NEW:
        struct { PepperType* key_type; PepperType* value_type; } dict;
        struct { PepperType* element_type; } set;
        struct { PepperType* element_types; int count; } tuple;
        // matrix needs no extra data (always float)
    };
};
```

**`types_equal` extensions:**

```c
case TYPE_DICT:
    return types_equal(a->dict.key_type, b->dict.key_type) &&
           types_equal(a->dict.value_type, b->dict.value_type);
case TYPE_SET:
    return types_equal(a->set.element_type, b->set.element_type);
case TYPE_TUPLE:
    if (a->tuple.count != b->tuple.count) return false;
    for (int i = 0; i < a->tuple.count; i++) {
        if (!types_equal(&a->tuple.element_types[i], &b->tuple.element_types[i]))
            return false;
    }
    return true;
case TYPE_MATRIX:
    return true;  // All matrices have the same type (float elements)
```

**Inheritance in type checker:**
- `BreedInfo` gains `superclass_name` and `superclass_name_len` fields
- **Subtype compatibility:** A `Dog` value is assignable where `Animal` is expected (parameter passing, variable assignment). `types_equal` is extended: for `TYPE_BREED`, if names do not match, walk up the superclass chain to check for compatibility.
- **Method override checking:** An overriding trick must have a compatible signature: same parameter types and same (or covariant) return type. Violations are type errors.
- **Field inheritance:** Subclass `BreedInfo.field_*` arrays concatenate super's fields then own fields.

## Alternatives Considered

| Recommended | Alternative | When to Use Alternative |
|-------------|-------------|-------------------------|
| New `ValueTable` for dict/set | Modify existing `Table` to accept `Value` keys | Never for v1.1; `Table` is used in 6+ subsystems (globals, string interning, methods, fields, modules, loaded_modules); changing it risks cascading breakage |
| Copy-down inheritance | MRO walk (Python C3 linearization) | Only if Pepper adds multiple inheritance (explicitly out of scope per PROJECT.md) |
| Copy-down inheritance | Vtable with indexed slots (C++ style) | Only if breeds have hundreds of methods; vtable gives O(1) by index but requires stable slot assignment and recompilation when parent methods change |
| Cascading jumps for pattern matching | Decision tree compilation (Maranget 2008) | When Pepper adds nested structural destructuring patterns in a future version; overkill for value/type testing |
| Flat `double*` for matrix | `Value*` (tagged union) per element | Never; 2x memory overhead, prevents SIMD, no type tags needed when all elements are float |
| VM-side default filling | Compiler-side default expansion at call site | Compiler-side would work for direct calls but breaks for closures/callbacks where callee defaults are unknown at the call site |
| `OP_DICT_GET`/`OP_SET_NEW` etc. dedicated opcodes | Overload existing `OP_INDEX_GET`/`OP_INDEX_SET` | Overloading is viable but makes each opcode handler bigger, slower, and harder to debug; dedicated opcodes keep handlers focused |
| `m.get(row, col)` method for matrix | Dedicated `OP_MATRIX_GET` opcode | Start with method; add opcode only if matrix access proves to be a bottleneck |

## What NOT to Use

| Avoid | Why | Use Instead |
|-------|-----|-------------|
| Modifying existing `Table` for Value keys | Would break string interning, VM globals, ObjClass methods, ObjInstance fields, module table | New `ValueTable` in `value_table.h/c` |
| NaN-boxing for ValueTable keys | PROJECT.md explicitly chose tagged unions for debuggability; NaN-boxing would create inconsistency | Tagged union `Value` with `value_hash()` |
| Dynamic MRO computation at method call time | O(n) per call where n = inheritance depth; unacceptable performance | Copy-down at class declaration (O(1) lookup) |
| Realloc-based tuple growth | Tuples are immutable by definition; allowing resize defeats purpose | Fixed-size `Value*`, sealed after `OP_TUPLE_NEW` |
| Storing matrix data as `Value*` | 2x memory (16 vs 8 bytes/element); prevents SIMD; needless type tags | Raw `double*` |
| Robin Hood or Swiss table hashing for ValueTable | Marginal improvement for small tables; adds implementation complexity | Linear probing (same as existing `Table`) |
| Separate `ElemTypeKind` parallel enum for new types | Already diverging from `PepperTypeKind`; extending both creates sync burden | Extend existing `ElemTypeKind` with new variants |

## Component Dependency Graph

Implementation order matters. Dependencies flow downward:

```
1. value_hash() + ValueTable     (no deps; foundational for dict/set)
2. Default parameters             (no deps; isolated ObjFunction + VM change)
3. ObjTuple + OP_TUPLE_NEW        (no deps; simplest new Obj type)
4. ObjDict + OP_DICT_NEW          (depends on ValueTable)
5. ObjSet + OP_SET_NEW             (depends on ValueTable; nearly identical to dict)
6. ObjMatrix + OP_MATRIX_NEW       (no deps; isolated)
7. Pattern matching                (benefits from tuple unpack; depends on OP_IS)
8. Breed inheritance               (most complex; no hard deps but benefits from stable type system)
```

Features 1-3 are independent and can be developed in parallel. Features 4-5 depend on 1. Feature 7 benefits from 3 (tuple destructuring) but does not strictly require it. Feature 8 is independent but touches the most subsystems (parser, checker, compiler, VM).

## Version Compatibility

| Component | Current State | Required Changes | Risk |
|-----------|--------------|-----------------|------|
| `value.h` ValueType enum | 4 variants (BOOL, INT, FLOAT, OBJ) | No changes; new types are all OBJ | None |
| `object.h` ObjType enum | 8 variants | Add 4: OBJ_DICT, OBJ_SET, OBJ_TUPLE, OBJ_MATRIX | Low -- every ObjType switch needs new cases but pattern is established |
| `opcode.h` OpCode enum | ~30 opcodes | Add ~9 new opcodes | Medium -- debug disassembler, compiler, VM dispatch all need updates |
| `checker.h` PepperTypeKind | 9 variants | Add 4: TYPE_DICT, TYPE_SET, TYPE_TUPLE, TYPE_MATRIX | Medium -- type resolution, comparison, and name formatting all grow |
| `ast.h` NodeType | ~20 variants | Add ~4-6 new variants | Low -- each node type is self-contained |
| `token.h` TokenType | ~50 variants | Add ~8 new tokens | Low -- lexer keyword table grows; no structural changes |
| `table.h/c` | String-keyed hash table | No changes; new ValueTable is separate | None |
| Existing tests | ~90+ test files | All must continue to pass unchanged | Low if existing APIs are not modified |

## Sources

- [Crafting Interpreters - Hash Tables](https://craftinginterpreters.com/hash-tables.html) -- open addressing, FNV-1a, load factor, tombstone handling (HIGH confidence; Pepper's Table is based on this design)
- [Crafting Interpreters - Superclasses](https://craftinginterpreters.com/superclasses.html) -- copy-down inheritance, OP_INHERIT, OP_GET_SUPER, super variable as upvalue (HIGH confidence; directly applicable to Pepper's clox-derived architecture)
- [Crafting Interpreters - Inheritance](https://craftinginterpreters.com/inheritance.html) -- inheritance declaration syntax and method resolution (HIGH confidence)
- [Maranget 2008 - Compiling pattern matching to good decision trees](http://moscova.inria.fr/~maranget/papers/ml05e-maranget.pdf) -- decision tree compilation for structural patterns (MEDIUM confidence; applicable for future versions, overkill for v1.1)
- [DockYard - Efficient pattern matching at bytecode level](https://dockyard.com/blog/2018/02/27/what-efficient-pattern-matching-looks-like-at-the-bytecode-level) -- BEAM's select_val for constant dispatch (MEDIUM confidence; informative but more complex than needed)
- [Virtual method table - Wikipedia](https://en.wikipedia.org/wiki/Virtual_method_table) -- vtable mechanics (HIGH confidence; copy-down is simpler and sufficient for single inheritance)
- [Optimizing Open Addressing](https://thenumb.at/Hashtables/) -- hash table design tradeoffs: linear probing vs Robin Hood vs Swiss (HIGH confidence; confirms linear probing is good default)
- Pepper codebase analysis: `src/vm/value.h`, `src/vm/object.h`, `src/vm/vm.c`, `src/compiler/compiler.c`, `src/checker/checker.c`, `src/common/table.h` (PRIMARY source; all design decisions verified against actual code)

---
*Stack research for: Pepper v1.1 language completeness features*
*Researched: 2026-02-26*
