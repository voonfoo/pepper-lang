# Phase 8: Foundation Infrastructure + Default Parameters - Research

**Researched:** 2026-02-26
**Domain:** Compiler pipeline hardening for compound types + default parameter syntax
**Confidence:** HIGH

## Summary

Phase 8 has two distinct work streams that share no code but together prepare the compiler for v1.1's collection types. The **infrastructure stream** (INFRA-01 through INFRA-05) builds foundational capabilities that Phases 9-13 depend on: a `value_hash` function for dict/set keys, a `ValueTable` data structure for Value-keyed lookups, retain/release correctness for container element lifetimes, a dynamic-buffer `type_name_full` for nested compound type names, and a switch-on-type refactor of `OP_INVOKE` for extensible method dispatch. The **default parameters stream** (DPARM-01 through DPARM-05) adds user-facing syntax: literal-only trailing defaults on function and breed method parameters, call-site filling by the compiler, named argument resolution, and parse-time ordering enforcement.

Both streams touch the same pipeline modules (parser, checker, compiler, VM) but in non-overlapping areas. Infrastructure changes are internal plumbing; default parameters are user-visible syntax. They can be implemented in either order, though infrastructure-first is preferred because it unblocks Phase 9 sooner.

The critical architectural constraint: **default parameter filling happens at the call site, not inside the function body.** The compiler emits the default value constants at each call site where arguments are omitted. This preserves the invariant that `OP_CALL arg_count` always equals `function.arity`, keeping the VM's call convention unchanged. The type checker validates that omitted arguments have defaults and that named arguments resolve correctly.

**Primary recommendation:** Implement infrastructure first (value_hash, ValueTable, retain/release, type_name_full, OP_INVOKE refactor), then default parameters. Each infrastructure item is independent and can be verified in isolation.

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions
- Default values are **literals only** (int, float, str, bool) -- no constant references or expressions
- **Multiple trailing defaults** allowed: `fn greet(name: str, greeting: str = "Hi", punct: str = "!")`
- Non-default parameters cannot follow default parameters (enforced at parse time)
- **Named arguments** supported at call sites: `greet("world", punct: "?")` skips middle defaults
- Both standalone **functions and breed methods** support default parameters
- **Positional + named arg filling**: positional args fill left-to-right, named args fill by name
- **Friendly and helpful** error message tone (Rust/Elm style) -- not terse/technical
- Include **fix suggestions** where the compiler can guess intent: "Did you mean...?"
- **Full type names always** displayed -- no abbreviation of nested compound types like `dict[str, [int]]`
- Show **source code context with caret pointer**: display the offending line with `^^^^ expected str` underline
- **Primitives only** are hashable: int, float, str, bool
- **Simple float hashing** -- 1.0 and 1 are different types with different hashes, NaN follows IEEE 754
- **Compile-time error** when unhashable type used as dict key
- Hashability is an **internal concept** for now -- no user-facing trait
- **Consistent method names** across container types where behavior overlaps (.length(), .has(), etc.)
- Unknown method errors **list available methods**: "[int] has no method 'has'. Available methods: push, pop, length, at"
- **Chaining on mutators** -- mutating methods (.push(), .remove()) return self, enabling `mylist.push(1).push(2)`
- **No UFCS** -- methods are methods, functions are functions

### Claude's Discretion
- Hash function algorithm choice
- ValueTable implementation details (open addressing vs chaining, load factor)
- Retain/release implementation strategy
- Exact caret pointer formatting and color
- OP_INVOKE refactor approach (switch-on-type internals)

### Deferred Ideas (OUT OF SCOPE)
- Explicit hashable trait/marker that users can implement on breeds -- future phase
- Named constants as default values -- could expand defaults later if literals feel limiting
- UFCS (Uniform Function Call Syntax) -- decided against, but could revisit
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|-----------------|
| INFRA-01 | Value hashing function (`value_hash`) supports int, float, str, and bool types for use as dict/set keys | Architecture pattern: value_hash in value.c; splitmix64 for ints, FNV-1a bytes for floats, cached hash for strings, 0/1 for bools. NaN: follow IEEE 754 (NaN != NaN, so NaN keys never match on lookup). -0.0 normalized to +0.0. |
| INFRA-02 | Value-keyed hash table (`ValueTable`) provides O(1) average lookup for any hashable Value | Architecture pattern: new ValueTable with open addressing, 0.75 load factor, tombstone deletion. DictEntry stores Value key + Value value + flags. Separate from internal Table. |
| INFRA-03 | Container operations properly retain/release heap objects on insert, remove, and overwrite (including ObjArray fix) | Pitfall fix: add `value_retain`/`value_release` helpers. Fix ObjArray push/pop/free. Audit all container mutation paths. |
| INFRA-04 | Type name display handles arbitrarily nested compound types without buffer overflow | Code fix: replace `static char buf[256]` in `type_name_full` with dynamic StringBuffer. Support recursive compound type names. |
| INFRA-05 | Method dispatch on containers uses switch-on-type for extensible multi-type dispatch (`OP_INVOKE` refactor) | Refactor pattern: replace if/else chain in OP_INVOKE with `switch (AS_OBJ(receiver)->type)`. Add OBJ_DICT/OBJ_SET/OBJ_TUPLE/OBJ_MATRIX placeholder cases. |
| DPARM-01 | User can define functions with trailing default parameter values using `fn f(a: int, b: int = 5)` syntax | Parser: extend parse_fn/parse_trick to parse `= literal` after type annotation. AST: add defaults array to fn_def. |
| DPARM-02 | Default values are compile-time constants (int, float, str, bool literals) | Parser: only allow literal tokens (TOKEN_INT_LITERAL, TOKEN_FLOAT_LITERAL, TOKEN_STRING, TOKEN_TRUE, TOKEN_FALSE) after `=` in param position. |
| DPARM-03 | Compiler fills missing arguments with defaults at call site -- `f(10)` compiles as `f(10, 5)` | Compiler: at call sites, look up function signature defaults; emit missing args as constants. OP_CALL arg_count always == arity. |
| DPARM-04 | Type checker validates default value types match parameter annotations | Checker: in register_function_signature, resolve default literal type and compare to parameter type annotation. |
| DPARM-05 | Non-default parameters cannot follow default parameters (enforced at parse time) | Parser: track `seen_default` flag during param parsing. Error immediately if non-default follows default. |
</phase_requirements>

## Standard Stack

### Core

| Component | Location | Purpose | Why Standard |
|-----------|----------|---------|--------------|
| value_hash | `src/vm/value.c` (new function) | Hash any hashable Value to uint32_t | Central to dict/set infrastructure; used by ValueTable |
| ValueTable | `src/vm/value.c` or new `src/common/value_table.c` | Open-addressed hash table with Value keys | Cannot reuse existing Table (string-keyed). Needed by ObjDict and ObjSet in Phase 9 |
| value_retain/value_release | `src/vm/object.c` (new helpers) | Retain/release a Value if it is a heap object | Eliminates scattered IS_OBJ checks; consistent container lifetime management |
| type_name_full | `src/checker/checker.c` (existing, rewrite) | Format type names dynamically | Current 256-byte static buffer truncates nested compound types |
| OP_INVOKE switch | `src/vm/vm.c` (refactor) | Switch-on-ObjType dispatch | Replaces if/else chain; scales to 7+ types cleanly |

### Supporting

| Component | Location | Purpose | When to Use |
|-----------|----------|---------|-------------|
| StringBuffer | `src/common/strings.h` (existing) | Dynamic string building | Use in type_name_full rewrite and error message formatting |
| FunctionSignature | `src/checker/checker.c` (existing, extend) | Track function metadata including defaults | Add default_count and default_types fields for default param checking |
| DynArray | `src/common/array.h` (existing) | Generic dynamic array | Used for ValueTable entries and defaults arrays |

### Alternatives Considered

| Instead of | Could Use | Tradeoff |
|------------|-----------|----------|
| Splitmix64 for int hashing | FNV-1a on int bytes | FNV-1a has poor distribution for sequential ints; splitmix64 is specifically designed for integer mixing |
| Open addressing (linear probing) | Chaining (linked lists) | Open addressing has better cache locality, less allocation overhead, matches existing Table pattern |
| Call-site default filling | Function-entry filling | Function-entry requires variable arity in VM, breaks OP_CALL invariant, adds runtime cost to every function call |
| Dynamic StringBuffer for type names | Larger static buffer (e.g. 4096) | Static buffer still overflows for deeply nested types; dynamic buffer handles arbitrary nesting |

## Architecture Patterns

### Recommended Change Map

```
src/
  vm/
    value.h         # Add value_hash declaration
    value.c         # Add value_hash, value_retain, value_release implementations
    object.h        # No changes in Phase 8 (new ObjTypes come in Phase 9)
    object.c        # Fix ObjArray obj_free to release elements; add value_retain/release helpers
    vm.c            # Refactor OP_INVOKE to switch-on-type
  common/
    value_table.h   # NEW: ValueTable struct, API (init, free, get, set, delete)
    value_table.c   # NEW: ValueTable implementation
  parser/
    ast.h           # Extend fn_def: add defaults array
    parser.c        # Extend parse_fn, parse_trick: parse default values
  checker/
    checker.h       # No changes to public API
    checker.c       # Fix type_name_full; extend FunctionSignature with defaults;
                    #   extend check_call for default params; extend register_function_signature
  compiler/
    compiler.c      # Extend emit_call: emit missing defaults at call site;
                    #   extend emit_fn_def to store default metadata
```

### Pattern 1: value_hash Implementation

**What:** A function that maps any hashable Value to a uint32_t hash, suitable for open-addressed hash tables.

**When to use:** Every dict/set key insertion and lookup.

**Design:**
```c
// In value.h:
uint32_t value_hash(Value value);
bool value_is_hashable(Value value);

// In value.c:
#include <string.h>

static uint32_t hash_int64(int64_t v) {
    // splitmix64 finalizer -- excellent distribution for sequential ints
    uint64_t x = (uint64_t)v;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    x = x ^ (x >> 31);
    return (uint32_t)(x & 0xFFFFFFFF);
}

static uint32_t hash_double(double v) {
    // Normalize -0.0 to +0.0
    if (v == 0.0) v = 0.0;
    // Hash the raw bytes with FNV-1a
    return fnv1a_hash((const char*)&v, sizeof(v));
}

uint32_t value_hash(Value value) {
    switch (value.type) {
        case VAL_BOOL:  return AS_BOOL(value) ? 1u : 0u;
        case VAL_INT:   return hash_int64(AS_INT(value));
        case VAL_FLOAT: return hash_double(AS_FLOAT(value));
        case VAL_OBJ: {
            if (IS_STRING(value)) return AS_STRING(value)->hash;
            return 0; // Unhashable -- caller must check
        }
    }
    return 0;
}

bool value_is_hashable(Value value) {
    switch (value.type) {
        case VAL_BOOL:
        case VAL_INT:
        case VAL_FLOAT: return true;
        case VAL_OBJ:   return IS_STRING(value);
    }
    return false;
}
```

**Confidence:** HIGH. splitmix64 is a well-established integer mixing function. FNV-1a for float bytes is standard in clox-derived interpreters. String hash is already cached.

### Pattern 2: ValueTable (Open-Addressed, Value-Keyed)

**What:** A hash table that stores Value keys and Value values, using `value_hash` and `values_equal` for probing.

**Design:**
```c
// In value_table.h:
typedef struct {
    Value key;
    Value value;
    bool is_occupied;
    bool is_tombstone;
} ValueEntry;

typedef struct {
    ValueEntry* entries;
    int count;      // Live entries
    int capacity;   // Power-of-2 allocated slots
} ValueTable;

void value_table_init(ValueTable* table);
void value_table_free(ValueTable* table);
bool value_table_set(ValueTable* table, Value key, Value value);
bool value_table_get(ValueTable* table, Value key, Value* out_value);
bool value_table_delete(ValueTable* table, Value key);
```

**Key decisions:**
- Load factor 0.75 (matches existing Table)
- Linear probing (matches existing Table, cache-friendly)
- Tombstone deletion (matches existing Table)
- Capacity always power-of-2 for bitwise masking
- Does NOT do retain/release internally -- caller manages lifetimes (ObjDict/ObjSet wrapper will retain/release)

**Confidence:** HIGH. Direct mirror of existing Table implementation with Value keys instead of string keys.

### Pattern 3: Retain/Release Helpers

**What:** Helper functions that retain/release a Value if it contains a heap object.

**Design:**
```c
// In object.h (or value.h):
static inline void value_retain(Value v) {
    if (IS_OBJ(v)) obj_retain(AS_OBJ(v));
}

static inline void value_release(Value v) {
    if (IS_OBJ(v)) obj_release(AS_OBJ(v));
}
```

**Fix ObjArray (existing bug):**
- `new_array`: no change (starts empty)
- Array `.push()` in vm.c: call `value_retain` on the pushed element
- Array `.pop()` in vm.c: the popped value is returned to the caller (on stack), so no release needed -- caller owns it
- `obj_free` for OBJ_ARRAY: iterate all elements and call `value_release` on each before freeing the DynArray
- OP_ARRAY_NEW: values come from the stack (already owned by the program), they are now owned by the array -- call `value_retain` on each

**Confidence:** HIGH. This is a well-understood ownership pattern. The existing code has a latent bug (no retain on push, no release on free) that is currently harmless because v1.0 arrays only hold primitives or interned strings.

### Pattern 4: Dynamic type_name_full

**What:** Replace the static-buffer `type_name_full` with a dynamic-buffer version.

**Current problem:** `type_name_full` uses a `static char buf[256]` and recursively calls itself. For nested types like `dict[str, [int]]`, the inner recursive call overwrites the same static buffer, causing garbled output. Additionally, deeply nested types can exceed 256 bytes.

**Design:**
```c
// Replace type_name_full with a StringBuffer-based version:
static void type_name_to_buffer(const PepperType* type, StringBuffer* buf) {
    switch (type->kind) {
        case TYPE_INT:   string_buffer_append(buf, "int", 3); break;
        case TYPE_FLOAT: string_buffer_append(buf, "float", 5); break;
        case TYPE_BOOL:  string_buffer_append(buf, "bool", 4); break;
        case TYPE_STR:   string_buffer_append(buf, "str", 3); break;
        case TYPE_VOID:  string_buffer_append(buf, "void", 4); break;
        case TYPE_ERROR: string_buffer_append(buf, "<error>", 7); break;
        case TYPE_ARRAY:
            string_buffer_append_char(buf, '[');
            if (type->array.element_type != NULL) {
                type_name_to_buffer(type->array.element_type, buf);
            }
            string_buffer_append_char(buf, ']');
            break;
        case TYPE_BREED:
            string_buffer_append(buf, type->breed.name, type->breed.name_len);
            break;
        case TYPE_FUNCTION:
            string_buffer_append(buf, "fn(", 3);
            for (int i = 0; i < type->function.param_count; i++) {
                if (i > 0) string_buffer_append(buf, ", ", 2);
                type_name_to_buffer(&type->function.param_types[i], buf);
            }
            string_buffer_append_char(buf, ')');
            if (type->function.return_type != NULL &&
                type->function.return_type->kind != TYPE_VOID) {
                string_buffer_append(buf, ": ", 2);
                type_name_to_buffer(type->function.return_type, buf);
            }
            break;
        // Future: TYPE_DICT, TYPE_SET, TYPE_TUPLE handled when added
    }
}

// Public API: returns pointer valid until next call (thread-local static buffer)
const char* type_name_full(const PepperType* type) {
    static StringBuffer buf = {0};
    if (buf.data != NULL) {
        buf.count = 0; // Reset without free
    } else {
        string_buffer_init(&buf);
    }
    type_name_to_buffer(type, &buf);
    return string_buffer_to_cstr(&buf);
}
```

**Confidence:** HIGH. The StringBuffer already exists and handles growth. The recursion pattern mirrors the current code but avoids the static-buffer aliasing problem.

### Pattern 5: OP_INVOKE Switch Refactor

**What:** Replace the if/else chain in the OP_INVOKE handler with a structured switch statement.

**Current code (vm.c:826-888):**
```c
if (IS_STRING(receiver)) { ... }
if (IS_ARRAY(receiver)) { ... }
if (IS_INSTANCE(receiver)) { ... }
runtime_error("Type has no methods");
```

**Refactored:**
```c
case OP_INVOKE: {
    uint8_t name_idx = READ_BYTE();
    uint8_t arg_count = READ_BYTE();
    Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
    ObjString* method_name = AS_STRING(name_val);
    Value receiver = peek(vm, arg_count);

    if (!IS_OBJ(receiver)) {
        runtime_error(vm, "Type '%s' has no methods, pup!",
                      IS_INT(receiver) ? "int" :
                      IS_FLOAT(receiver) ? "float" :
                      IS_BOOL(receiver) ? "bool" : "unknown");
        return INTERPRET_RUNTIME_ERROR;
    }

    switch (AS_OBJ(receiver)->type) {
        case OBJ_STRING:
            result = invoke_string_method(vm, method_name, arg_count);
            break;
        case OBJ_ARRAY:
            result = invoke_array_method(vm, method_name, arg_count);
            break;
        case OBJ_INSTANCE: {
            // Existing instance method dispatch (unchanged)
            ...
            break;
        }
        // Future Phase 9+:
        // case OBJ_DICT: ...
        // case OBJ_SET: ...
        default:
            runtime_error(vm, "Type has no methods, pup!");
            return INTERPRET_RUNTIME_ERROR;
    }
    if (result != INTERPRET_OK) return result;
    break;
}
```

**Confidence:** HIGH. Direct refactor with no semantic change. The switch is more efficient (compiler can generate a jump table) and extensible.

### Pattern 6: Default Parameter AST Extension

**What:** Extend the fn_def AST node to store default value expressions.

**AST changes (ast.h):**
```c
// Current fn_def union member:
struct {
    Token name; ASTNode** params; int param_count;
    ASTNode* return_type; ASTNode* body;
} fn_def;

// Extended:
struct {
    Token name; ASTNode** params; int param_count;
    ASTNode** defaults;   // Parallel array: defaults[i] = literal node or NULL
    int default_count;    // Number of params that have defaults (trailing)
    ASTNode* return_type; ASTNode* body;
} fn_def;
```

**Parser changes (parse_fn / parse_trick):**
```c
// After parsing type annotation:
ASTNode* default_val = NULL;
if (match(p, TOKEN_EQUAL)) {
    // Only allow literal tokens
    if (check(p, TOKEN_INT_LITERAL) || check(p, TOKEN_FLOAT_LITERAL) ||
        check(p, TOKEN_STRING) || check(p, TOKEN_TRUE) || check(p, TOKEN_FALSE)) {
        default_val = literal(p);  // Reuse existing literal parser
    } else {
        parse_error(p, "default parameter value must be a literal (int, float, str, bool)");
    }
}
```

**Enforcement of non-default-after-default (DPARM-05):**
```c
bool seen_default = false;
// In the param parsing loop:
if (default_val != NULL) {
    seen_default = true;
} else if (seen_default) {
    parse_error(p, "non-default parameter cannot follow a default parameter");
}
```

**Confidence:** HIGH. The TOKEN_EQUAL token already exists. The literal parser already handles all required token types. The parallel defaults array is a clean extension.

### Pattern 7: Call-Site Default Filling (Compiler)

**What:** When the compiler encounters a call to a function with defaults and fewer arguments than parameters, it emits the missing default values as constants.

**Approach:**
1. The checker stores default metadata in the FunctionSignature (which defaults exist, their types)
2. The compiler stores default values in a parallel structure (DefaultRegistry, keyed by function name)
3. At each call site, if `arg_count < param_count`, emit missing defaults from the registry

**Compiler changes (emit_call):**
```c
// After emitting explicit arguments:
FunctionDefaults* defs = find_function_defaults(callee_name);
if (defs != NULL && actual_arg_count < defs->param_count) {
    // Emit defaults for missing trailing params
    for (int i = actual_arg_count; i < defs->param_count; i++) {
        emit_constant(c, defs->default_values[i], line, col);
    }
    // OP_CALL with full arity
    emit_bytes(c, OP_CALL, (uint8_t)defs->param_count, line, col);
} else {
    emit_bytes(c, OP_CALL, (uint8_t)actual_arg_count, line, col);
}
```

**Named argument handling with defaults:**
When named arguments skip middle defaults (e.g., `greet("world", punct: "?")`), the compiler:
1. Emits positional args in order
2. For each remaining param not provided by a named arg, emits the default value
3. For each named arg, emits it in the correct position

The checker already resolves named argument positions. The compiler uses this resolution to know which slots need defaults filled.

**Confidence:** HIGH. Call-site filling is the simplest approach and is explicitly called out as the project decision in STATE.md. No VM changes needed.

### Pattern 8: Checker Extensions for Default Parameters

**What:** The type checker must validate default parameter types, track defaults in signatures, and accept calls with fewer arguments when defaults fill the gap.

**FunctionSignature extension:**
```c
typedef struct {
    // ... existing fields ...
    int required_param_count;  // Params without defaults (min args for a valid call)
    bool* has_default;         // Parallel array: true if param[i] has a default
    PepperType* default_types; // Types of default values (for type checking)
} FunctionSignature;
```

**check_call modification:**
```c
// Current: if (node->call.arg_count != sig->param_count) { error }
// New:
int min_args = sig->required_param_count;
int max_args = sig->param_count;
if (node->call.arg_count < min_args || node->call.arg_count > max_args) {
    type_error(c, node, "'%.*s' expects %d to %d argument(s), got %d", ...);
}
```

**Named argument resolution in checker:**
The checker validates named arguments by:
1. Checking that all named arg names match parameter names
2. Checking that positional args + named args + defaulted args == total params
3. Checking that no parameter is provided both positionally and by name
4. Type-checking each resolved argument against its parameter type

**Confidence:** HIGH. The existing named argument infrastructure (for breed construction) provides the pattern. Extending it to functions follows the same logic.

### Anti-Patterns to Avoid

- **Function-entry default filling**: Do NOT have the function body check arg_count at runtime. This breaks the OP_CALL invariant and adds complexity to the VM. Call-site filling is simpler and already decided.
- **Reusing Table for ValueTable**: Do NOT build ValueTable on top of the existing string-keyed Table. The key types are fundamentally different.
- **Static buffer for type_name_full**: Do NOT increase the buffer size as a fix. Use StringBuffer for unlimited growth.
- **Expression defaults**: Do NOT allow arbitrary expressions as defaults. Literals only, as decided. This avoids evaluation timing issues (define-time vs call-time).
- **Modifying OP_CALL semantics**: Do NOT change arg_count to mean "actual args provided" with the VM filling defaults. Keep arg_count == arity.

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| Integer hashing | Custom bit manipulation | splitmix64 finalizer | Proven excellent distribution for sequential integers; well-studied |
| Dynamic string building | Manual realloc/snprintf | Existing StringBuffer in strings.h | Already tested, handles growth, avoids off-by-one errors |
| Open-addressed hash table | Novel hash table design | Mirror existing Table pattern with Value keys | Consistent codebase; proven load factor and tombstone strategy |
| Named argument resolution | Custom algorithm | Extend existing breed named-arg pattern | The parser already stores arg_names array; the checker already resolves them for breeds |

**Key insight:** Most of Phase 8's work extends existing patterns in the codebase. The ValueTable mirrors Table. The default parameter parser mirrors the existing parameter parser with one extra clause. The checker extension mirrors the existing call-checking logic with an expanded arg count range.

## Common Pitfalls

### Pitfall 1: type_name_full Static Buffer Aliasing

**What goes wrong:** The current `type_name_full` recursively calls itself, but each recursive call overwrites the same `static char buf[256]`. For `[int]`, the inner call writes "int" to buf, then the outer call writes "[" + inner + "]" -- but "int" was already overwritten.

**Why it happens:** The current code works for one level of nesting because `memcpy` copies the inner result before the outer write. But for two levels (e.g., `[[int]]`), the intermediate result is lost.

**How to avoid:** Replace with StringBuffer-based approach (Pattern 4 above). Never use a static buffer for recursive functions.

**Warning signs:** Garbled type names in error messages for nested types.

### Pitfall 2: ObjArray Elements Not Retained on Push

**What goes wrong:** The current `invoke_array_method` for `.push()` does `ARRAY_PUSH(arr->elements, Value, val)` without calling `obj_retain`. If the pushed value is a string that gets freed elsewhere, the array holds a dangling pointer.

**Why it happens:** v1.0 arrays mostly hold primitives (int, float, bool). Strings are interned and effectively immortal during program execution. But in v1.1, arrays can hold other arrays, instances, and containers -- these are not interned and can be freed.

**How to avoid:** Add `value_retain(val)` before `ARRAY_PUSH` in the push method. Add `value_release` for each element in `obj_free(OBJ_ARRAY)`.

**Warning signs:** Use-after-free crashes under ASan when programs push strings into arrays and then free the original variable.

### Pitfall 3: Default Parameter Ordering Enforcement Location

**What goes wrong:** If non-default-after-default is only enforced in the checker (not the parser), the AST will have an inconsistent defaults array, complicating all downstream consumers.

**Why it happens:** Developers defer validation to the checker because "that's where type checking happens." But parameter ordering is a syntactic constraint, not a type constraint.

**How to avoid:** Enforce at parse time with a `seen_default` flag. This produces a clear parse error at the exact line/column of the violation and keeps the AST well-formed.

**Warning signs:** Complex default array handling code in the checker and compiler that has to account for "holes" in the defaults array.

### Pitfall 4: Named Argument + Default Interaction Complexity

**What goes wrong:** When a call like `greet("world", punct: "?")` skips the middle parameter `greeting`, the compiler must:
1. Emit "world" (positional, slot 0)
2. Emit default for `greeting` (slot 1, from the function definition)
3. Emit "?" (named, slot 2)

If the compiler emits arguments in call order instead of parameter order, the function receives args in the wrong slots.

**Why it happens:** The existing named argument handling (for breeds) always has all arguments provided -- just in a different order. Default parameters introduce the concept of "missing" arguments that must be filled.

**How to avoid:** In the compiler, build a full argument array (size == param_count). Fill positional args left-to-right. Fill named args by name. Fill remaining empty slots with defaults. Emit in parameter order.

**Warning signs:** Arguments in wrong positions at runtime; functions get wrong values for parameters.

### Pitfall 5: Float Hash NaN Behavior

**What goes wrong:** IEEE 754 says NaN != NaN. If two NaN values hash differently (due to different NaN bit patterns), a NaN key stored in a dict can never be retrieved. If they hash the same but `values_equal` returns false, the entry exists but lookup always fails.

**Why it happens:** Float hashing typically hashes the raw bytes, but there are multiple NaN representations (signaling NaN, quiet NaN, different payloads).

**How to avoid:** The decision says "NaN follows IEEE 754 (not equal to itself)." This means: NaN keys can be inserted into a dict/set but can never be looked up or removed. This is consistent behavior (same as Python). Document this. Canonicalize all NaN bit patterns to a single value before hashing (e.g., always use 0x7FF8000000000000).

**Warning signs:** Dictionary entries with NaN keys that cannot be retrieved.

## Code Examples

### Example 1: Default Parameter Function Definition

```pepper
fn greet(name: str, greeting: str = "Hello", punct: str = "!"):
    bark(f"{greeting}, {name}{punct}")

greet("world")                    # prints: Hello, world!
greet("world", "Hi")              # prints: Hi, world!
greet("world", punct: "?")        # prints: Hello, world?
greet("world", "Hey", ".")        # prints: Hey, world.
```

### Example 2: Default Parameters on Breed Methods

```pepper
breed Logger:
    prefix: str

    trick log(msg: str, level: str = "INFO"):
        bark(f"[{level}] {paw.prefix}: {msg}")

let logger = Logger(prefix: "app")
logger.log("started")             # prints: [INFO] app: started
logger.log("error!", "ERROR")     # prints: [ERROR] app: error!
```

### Example 3: Parse Error for Non-Default After Default

```pepper
fn bad(a: int = 5, b: int):
    bark(a + b)
```
Expected parse error:
```
error: non-default parameter cannot follow a default parameter
 --> line 1, column 22
  |
1 | fn bad(a: int = 5, b: int):
  |                     ^ this parameter needs a default value
```

### Example 4: Type Mismatch in Default Value

```pepper
fn greet(name: str, count: int = "five"):
    bark(name)
```
Expected type error:
```
error: default value type mismatch: parameter 'count' is int, but default is str
 --> line 1, column 35
  |
1 | fn greet(name: str, count: int = "five"):
  |                                  ^^^^^^ expected int
```

## State of the Art

| Old Approach | Current Approach | When Changed | Impact |
|--------------|------------------|--------------|--------|
| Static buffer for type names | Dynamic StringBuffer | Phase 8 | Enables arbitrarily nested compound type names for Phases 9-13 |
| if/else chain for OP_INVOKE | switch-on-ObjType | Phase 8 | Enables clean extension for dict/set/tuple/matrix methods |
| No retain/release on array elements | value_retain/value_release on all container ops | Phase 8 | Fixes latent memory bug; enables correct lifetime management for Phases 9+ |
| String-keyed Table only | ValueTable with Value keys | Phase 8 | Foundation for ObjDict and ObjSet in Phase 9 |
| Functions have fixed arity only | Functions with optional trailing defaults | Phase 8 | User-facing DX improvement; enables common patterns like optional config |

**Deprecated/outdated:**
- `type_name_full` with static buffer: replaced by StringBuffer-based version
- Direct `IS_STRING`/`IS_ARRAY` checks in OP_INVOKE: replaced by switch on ObjType

## Open Questions

1. **ValueTable file placement**
   - What we know: It cannot be part of `table.c` (different key type). It could be in `value.c` or a new file.
   - What's unclear: Whether to create a new `value_table.h`/`value_table.c` or add to existing files.
   - Recommendation: Create new `src/common/value_table.h` and `src/common/value_table.c` for clean separation. This mirrors the existing `table.h`/`table.c` structure.

2. **Default metadata storage in compiler**
   - What we know: The checker has default info in FunctionSignature. The compiler needs it at call sites.
   - What's unclear: Whether to use a global registry (like breed_registry) or pass info through the AST.
   - Recommendation: Store defaults in the AST (fn_def.defaults array). The compiler reads directly from the callee's AST node if available, or from a FunctionDefaults registry (similar to breed_registry) for cross-function calls. The registry approach is simpler since the compiler may not have access to the callee's AST at the call site.

3. **Chaining return type for array mutators**
   - What we know: User decision says mutating methods return self for chaining.
   - What's unclear: Currently `push()` returns void in the checker but returns the array in the VM. The checker type for push needs to change from TYPE_VOID to TYPE_ARRAY.
   - Recommendation: Change `check_method_call` for array `.push()` to return the array type (TYPE_ARRAY with same element_type). This enables `mylist.push(1).push(2)` to type-check correctly.

4. **Error message for available methods**
   - What we know: User wants "Available methods: push, pop, length, at" in unknown method errors.
   - What's unclear: Whether this is Phase 8 scope or deferred to Phase 9 when more methods exist.
   - Recommendation: Implement the pattern in Phase 8 for arrays/strings (existing types). The pattern extends naturally when new container types are added.

## Sources

### Primary (HIGH confidence)
- Pepper v1.0 source code: `src/vm/value.h`, `src/vm/value.c`, `src/vm/object.h`, `src/vm/object.c`, `src/vm/vm.h`, `src/vm/vm.c`, `src/common/table.h`, `src/common/table.c`, `src/parser/ast.h`, `src/parser/parser.c`, `src/compiler/compiler.h`, `src/compiler/compiler.c`, `src/compiler/opcode.h`, `src/checker/checker.h`, `src/checker/checker.c`, `src/diagnostic/diagnostic.h`, `src/common/strings.h`, `src/common/array.h`, `src/common/memory.h`, `src/lexer/token.h` -- direct codebase analysis
- `.planning/research/ARCHITECTURE.md` -- v1.1 architecture research (value_hash design, ValueTable design, default parameter call-site filling, OP_INVOKE refactor)
- `.planning/research/PITFALLS.md` -- v1.1 pitfalls (retain/release, type_name_full buffer, OP_INVOKE dispatch chain, ObjArray element lifetime, default evaluation timing)

### Secondary (MEDIUM confidence)
- [Crafting Interpreters - Hash Tables](https://craftinginterpreters.com/hash-tables.html) -- Open-addressing pattern, load factor, tombstone deletion
- [splitmix64](https://xoshiro.di.unimi.it/splitmix64.c) -- Integer mixing function design

### Tertiary (LOW confidence)
- None. All findings verified against the actual codebase.

## Metadata

**Confidence breakdown:**
- Standard stack: HIGH -- all components are direct extensions of existing codebase patterns
- Architecture: HIGH -- patterns verified against actual source code and prior research documents
- Pitfalls: HIGH -- each pitfall was identified by reading the actual source code and confirmed by PITFALLS.md research

**Research date:** 2026-02-26
**Valid until:** 2026-03-28 (stable -- infrastructure changes, not library-dependent)
