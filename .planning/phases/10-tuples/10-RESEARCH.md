# Phase 10: Tuples - Research

**Researched:** 2026-02-26
**Domain:** Compiler/VM implementation of tuple type for a statically-typed bytecode language (C)
**Confidence:** HIGH

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions
- Single-element tuples use trailing comma: `(42,)` -- `(42)` remains grouping/parenthesization
- No empty tuples -- minimum 1 element (with trailing comma for single)
- Same parenthesized syntax for types and literals: type `(int, str, bool)`, literal `(42, "hello", good)`
- Trailing commas are always optional for 2+ element tuples: `(1, 2, 3,)` is valid
- Destructuring only in `let` bindings: `let (x, y) = t`
- Underscore wildcard supported: `let (x, _) = t` ignores the second element
- Must match all elements -- count mismatch is a compile-time error (use `_` to ignore positions)
- No nested destructuring -- `let ((a, b), c) = t` is not supported; use separate `let` bindings
- Shallow immutability (Python-style) -- tuple structure is frozen, but mutable contents (arrays, dicts inside a tuple) can still be mutated
- Both compile-time and runtime rejection of element assignment: `t[0] = 99` is rejected by type checker, with runtime guard as safety net
- Tuples containing non-hashable elements (e.g., arrays) are rejected at compile time as dict keys -- only fully-hashable tuples can be keys
- `var` allows rebinding: `var t = (1, 2)` then `t = (3, 4)` is OK (rebinding), but `t[0] = 3` is still rejected (mutation)
- No negative indices -- only 0-based positive integer indices
- Out-of-bounds constant index is a compile-time error: `t[5]` on a 3-element tuple is rejected by the type checker
- `.length()` method provided for runtime size query -- consistent with arrays, dicts, and sets
- Tuple bark format: `(42, "hello", true)` -- matching the literal syntax
- Type display in errors: `(int, str, bool)` -- same parenthesized format
- Hashability follows the same pattern as dict keys: only primitive + tuple-of-hashable types are hashable; arrays/dicts/sets are not

### Claude's Discretion
- Whether index access is constant-only (type-safe, compiler knows return type per position) or also allows runtime variable indices (requires union/any return type) -- choose what fits Pepper's type system best
- Error message wording for mutation attempts and bounds errors
- Internal representation of tuples in the VM (ObjTuple struct, value array, etc.)
- How tuple hashing combines element hashes

### Deferred Ideas (OUT OF SCOPE)
None -- discussion stayed within phase scope
</user_constraints>

## Summary

Phase 10 introduces tuples as a new immutable, fixed-size, heterogeneous collection type. The implementation follows the same architectural patterns established by Phase 8 (infrastructure) and Phase 9 (dicts/sets): new AST node types in the parser, a `TYPE_TUPLE` kind in the checker, a new `OBJ_TUPLE` runtime object in the VM, and a new `OP_TUPLE_NEW` opcode.

The key challenge is heterogeneity: tuples store elements of different types at each position. This means the type checker must track per-position types (similar to function parameter types), and index access on tuples must return a position-specific type. The recommended approach is constant-index-only access, which keeps Pepper's explicit static typing intact without introducing union types.

Tuple destructuring in `let` bindings is a new syntactic form that requires parser changes to `parse_let_or_mut` -- detecting `(` after `let` and parsing a pattern rather than a single variable name. The compiler desugars destructuring into sequential index-get operations.

**Primary recommendation:** Follow the ObjArray/ObjDict pattern exactly -- add ObjTuple with a fixed-length Value array, constant-only index access for type safety, and FNV-1a hash combination for hashable tuples.

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|-----------------|
| TUPL-01 | User can create tuple literals with `(a, b, c)` syntax -- type is per-position `(int, str, bool)` | Parser: modify `grouping()` to detect commas and produce `NODE_TUPLE_LITERAL`. Checker: new `TYPE_TUPLE` kind with per-element types. Compiler: new `OP_TUPLE_NEW` opcode. VM: new `ObjTuple` struct. |
| TUPL-02 | User can access tuple elements by constant index `t[0]` | Checker: validate constant int index, return position-specific type. VM: extend `OP_INDEX_GET` handler for `OBJ_TUPLE`. |
| TUPL-03 | User can destructure tuples with `let (x, y) = t` binding each element to a variable | Parser: new `NODE_TUPLE_DESTRUCTURE` or extend `NODE_LET_DECL`. Checker: validate element count match and bind per-position types. Compiler: emit index-get for each position. |
| TUPL-04 | Tuples are immutable -- mutation rejected at compile time and runtime | Checker: reject `t[idx] = val` when target is tuple type. VM: reject `OP_INDEX_SET` on `OBJ_TUPLE`. |
| TUPL-05 | Tuples are hashable when all elements are hashable (can be used as dict keys) | Checker: extend `is_hashable_type` to accept `TYPE_TUPLE` when all element types are hashable. VM: extend `value_hash` and `value_is_hashable` for `OBJ_TUPLE`. |
| TUPL-06 | Tuples support `bark()`, f-string interpolation, and structural equality | VM: extend `value_print`, `value_to_string`, `values_equal` for `OBJ_TUPLE`. Format: `(42, "hello", true)`. |
</phase_requirements>

## Standard Stack

Not applicable -- this is a custom C language implementation with no external dependencies. All changes are to existing source files in `src/`.

### Files to Modify

| File | Purpose | Changes Needed |
|------|---------|----------------|
| `src/lexer/token.h` | Token types | No changes needed -- `TOKEN_LEFT_PAREN`, `TOKEN_COMMA`, `TOKEN_RIGHT_PAREN` already exist |
| `src/parser/ast.h` | AST node definitions | Add `NODE_TUPLE_LITERAL` and `NODE_TUPLE_DESTRUCTURE` node types, plus union members |
| `src/parser/parser.c` | Pratt parser | Modify `grouping()` prefix handler, modify `parse_let_or_mut()`, add tuple type annotation parsing |
| `src/checker/checker.h` | Type system | Add `TYPE_TUPLE` to `PepperTypeKind`, add tuple union member to `PepperType` |
| `src/checker/checker.c` | Type checking | Add tuple type resolution, literal checking, index checking, method checking, destructuring checking, hashability |
| `src/compiler/opcode.h` | Opcodes | Add `OP_TUPLE_NEW` |
| `src/compiler/compiler.c` | Bytecode emission | Add tuple literal compilation, destructuring compilation |
| `src/vm/object.h` | Object types | Add `OBJ_TUPLE` to `ObjType`, define `ObjTuple` struct, macros, constructor |
| `src/vm/object.c` | Object lifecycle | Implement `new_tuple()`, extend `obj_release`, `obj_free` |
| `src/vm/value.h` | Value operations | No changes to header |
| `src/vm/value.c` | Value operations | Extend `value_print`, `value_to_string`, `values_equal`, `value_hash`, `value_is_hashable` |
| `src/vm/vm.c` | VM execution | Add `OP_TUPLE_NEW` handler, extend `OP_INDEX_GET` for tuples, extend `OP_INDEX_SET` rejection, add `invoke_tuple_method`, extend `OP_INVOKE` dispatch |

## Architecture Patterns

### Pattern 1: ObjTuple Struct (follows ObjArray/ObjDict pattern)

**What:** A heap-allocated object with a fixed-length array of Values and element count.
**When to use:** Runtime tuple representation.

```c
// In object.h
typedef struct {
    Obj obj;            // Base object (must be first field)
    int count;          // Number of elements (fixed at creation)
    Value* elements;    // Heap-allocated array of Values (NOT DynArray -- fixed size)
} ObjTuple;

// Constructor
ObjTuple* new_tuple(Value* elements, int count);

// Macros
#define OBJ_TUPLE  /* add to ObjType enum */
#define IS_TUPLE(value)  (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_TUPLE)
#define AS_TUPLE(value)  ((ObjTuple*)AS_OBJ(value))
```

**Why fixed array, not DynArray:** Tuples are immutable and fixed-size. Using a plain `Value*` allocation (not DynArray) communicates immutability semantically and avoids the `capacity` overhead of DynArray. The `new_tuple()` constructor copies values into a freshly allocated array.

**Confidence:** HIGH -- follows the same Obj subtype pattern used by all existing heap objects.

### Pattern 2: TYPE_TUPLE in the Type System

**What:** A new type kind with per-element type tracking.
**When to use:** Compile-time type checking.

```c
// In checker.h, add to PepperTypeKind:
TYPE_TUPLE,  // tuple type (int, str, bool) -- element_types gives per-position types

// In PepperType union, add:
struct { PepperType* element_types; int count; } tuple;  // For TYPE_TUPLE
```

The `element_types` array is arena-allocated (same as function parameter types). Each position has its own type, enabling position-aware type checking during index access.

**Confidence:** HIGH -- mirrors the existing `TYPE_FUNCTION` pattern which also stores an arena-allocated array of types.

### Pattern 3: Tuple Type Annotations via `(T1, T2, T3)` Syntax

**What:** Parse `(int, str, bool)` as a tuple type annotation.
**When to use:** In `parse_type_annotation()`.

The parser needs to handle `TOKEN_LEFT_PAREN` as the start of a tuple type annotation. The approach:

1. In `parse_type_annotation()`, add a check for `TOKEN_LEFT_PAREN`
2. Parse comma-separated inner type annotations
3. Require `TOKEN_RIGHT_PAREN` to close
4. Store using `TOKEN_LEFT_PAREN` as the name token (similar to how `TOKEN_LEFT_BRACKET` signals array type)
5. Use `fn_param_types` and `fn_param_count` to store the element types (reuse existing fields)

```c
// In parse_type_annotation():
if (check(p, TOKEN_LEFT_PAREN)) {
    advance(p);
    Token paren = p->previous;
    // Parse comma-separated types
    DynArray elem_types;
    ARRAY_INIT(elem_types, ASTNode*);
    ASTNode* first = parse_type_annotation(p);
    ARRAY_PUSH(elem_types, ASTNode*, first);
    while (match(p, TOKEN_COMMA)) {
        if (check(p, TOKEN_RIGHT_PAREN)) break;  // trailing comma
        ASTNode* t = parse_type_annotation(p);
        ARRAY_PUSH(elem_types, ASTNode*, t);
    }
    consume(p, TOKEN_RIGHT_PAREN, "expected ')' in tuple type");
    // Build NODE_TYPE_ANNOTATION with TOKEN_LEFT_PAREN name
    // fn_param_types = element types, fn_param_count = count
}
```

**Confidence:** HIGH -- reuses the existing `type_ann` AST structure by storing element types in `fn_param_types[]` just as `dict[K,V]` and `fn(T1,T2):R` do.

### Pattern 4: Tuple Literal Parsing (modifying `grouping()`)

**What:** Detect tuples by looking for comma after first expression.
**When to use:** The `grouping()` prefix handler for `TOKEN_LEFT_PAREN`.

Current `grouping()` parses a single expression and expects `)`. The modification:

1. Parse first expression
2. If next token is `TOKEN_COMMA`, this is a tuple literal
3. Continue parsing remaining expressions
4. Build `NODE_TUPLE_LITERAL` with all elements
5. If no comma follows the first expression, return `NODE_GROUPING` as before

Single-element tuples require trailing comma: `(42,)`. Two+ element tuples: comma after first element triggers tuple detection.

```c
static ASTNode* grouping(Parser* p) {
    int line = p->previous.line;
    int col = p->previous.column;
    ASTNode* expr = expression(p);

    if (match(p, TOKEN_COMMA)) {
        // This is a tuple literal
        DynArray elements;
        ARRAY_INIT(elements, ASTNode*);
        ARRAY_PUSH(elements, ASTNode*, expr);
        // Check for trailing comma on single-element: (42,)
        if (!check(p, TOKEN_RIGHT_PAREN)) {
            do {
                ARRAY_PUSH(elements, ASTNode*, expression(p));
            } while (match(p, TOKEN_COMMA) && !check(p, TOKEN_RIGHT_PAREN));
        }
        consume(p, TOKEN_RIGHT_PAREN, "expected ')' after tuple elements");
        // Build NODE_TUPLE_LITERAL
        ...
    }

    consume(p, TOKEN_RIGHT_PAREN, "expected ')' after expression");
    // Original grouping node
    ...
}
```

**Confidence:** HIGH -- this is the standard approach for distinguishing tuples from grouping in languages like Python, Rust, and Swift.

### Pattern 5: Constant-Only Index Access (Recommended Discretion Decision)

**What:** Only allow compile-time constant integer indices on tuples.
**Why recommended:** Pepper is explicitly statically typed. Variable indices would require a union/any return type, which doesn't exist in the type system and would violate the project's design principles. Constant-only access lets the checker return the exact type at each position.

**Implementation in checker:**
```c
// In check_index_expr:
if (obj_type.kind == TYPE_TUPLE) {
    if (idx_type.kind != TYPE_INT) {
        type_error(c, node, "tuple index must be int, got %s", ...);
        return TYPE_ERROR_VAL;
    }
    // Check if index is a constant literal
    ASTNode* idx_node = node->index_expr.index;
    if (idx_node->type != NODE_LITERAL || idx_node->literal.value.type != TOKEN_INT_LITERAL) {
        type_error(c, node, "tuple index must be a constant integer, pup!");
        return TYPE_ERROR_VAL;
    }
    int64_t idx = /* parse literal value */;
    if (idx < 0 || idx >= obj_type.tuple.count) {
        type_error(c, node, "tuple index %d out of bounds (tuple has %d elements)", ...);
        return TYPE_ERROR_VAL;
    }
    return obj_type.tuple.element_types[idx];
}
```

**Confidence:** HIGH -- fits Pepper's explicit typing philosophy. No union types needed.

### Pattern 6: Tuple Destructuring in `let` Bindings

**What:** Parse `let (x, y) = expr` as a destructuring binding that creates multiple locals.
**When to use:** In `parse_let_or_mut()`.

**Parser approach:**
After consuming `TOKEN_LET`, check if next token is `TOKEN_LEFT_PAREN`. If so, parse a destructuring pattern:
1. Consume `(`
2. Parse comma-separated identifiers (or `_` for wildcard)
3. Consume `)`
4. Parse optional type annotation (the tuple type)
5. Parse `= expr`
6. Create a new `NODE_TUPLE_DESTRUCTURE` node

```c
// New AST node:
struct {
    Token* names;        // Array of identifier tokens (or TOKEN_IDENTIFIER "_")
    int name_count;      // Number of bindings
    ASTNode* type_ann;   // Optional tuple type annotation
    ASTNode* initializer; // The tuple expression
} tuple_destructure;
```

**Checker approach:**
1. Type-check the initializer, expect TYPE_TUPLE
2. Validate name_count == tuple element count
3. For each non-wildcard name, bind it as a local with the corresponding tuple element type
4. Wildcard positions (`_`) are not bound

**Compiler approach:**
1. Emit the initializer (pushes tuple onto stack)
2. Store tuple in a hidden local
3. For each binding position:
   - Emit `OP_GET_LOCAL` for the hidden tuple
   - Emit constant index
   - Emit `OP_INDEX_GET`
   - Add as local variable
4. Pop hidden tuple if needed

**Confidence:** HIGH -- follows the same desugaring pattern as the existing for-each loop destructuring.

### Pattern 7: Tuple Hashing (FNV-1a Combination)

**What:** Hash tuples by combining element hashes using XOR + FNV mixing.
**When to use:** When tuples are used as dict keys.

```c
// In value_hash(), for OBJ_TUPLE:
if (IS_TUPLE(value)) {
    ObjTuple* tuple = AS_TUPLE(value);
    uint32_t hash = 2166136261u;  // FNV offset basis
    for (int i = 0; i < tuple->count; i++) {
        uint32_t elem_hash = value_hash(tuple->elements[i]);
        hash ^= elem_hash;
        hash *= 16777619u;  // FNV prime
    }
    return hash;
}
```

This uses the FNV-1a algorithm, which is already used throughout the codebase (`fnv1a_hash` in `table.c`). Applying FNV-1a over the element hashes (treating each element hash as 4 bytes) produces good distribution and is order-sensitive (important: `(1, 2)` must hash differently from `(2, 1)`).

**Confidence:** HIGH -- FNV-1a is the project's standard hash function.

### Anti-Patterns to Avoid

- **Using DynArray for ObjTuple elements:** DynArray is for growable collections. Tuples are fixed-size. Use a simple `Value*` allocation.
- **Introducing union/any return types for variable index access:** This breaks Pepper's explicit typing. Stick with constant-only indices.
- **Modifying ObjArray to support immutability flags:** Tuples are fundamentally different from arrays (heterogeneous vs homogeneous, fixed vs dynamic). They deserve their own type.
- **Skipping runtime guards for immutability:** The user requires both compile-time and runtime rejection. Even though the checker catches it, the VM must also guard against `OP_INDEX_SET` on tuples.

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| Tuple element storage | Custom linked list or tagged union per element | Plain `Value*` array | Values already support heterogeneous types via the tagged union |
| Hash combining | Custom hash algorithm | FNV-1a (existing `fnv1a_hash` pattern) | Already used everywhere in the project |
| Type display | Manual string formatting | Extend `type_name_to_buffer()` with `TYPE_TUPLE` case | Existing recursive approach handles nesting automatically |
| Structural equality | Custom comparison protocol | Extend `values_equal()` with `OBJ_TUPLE` case | Same recursive pattern used by dicts and sets |

**Key insight:** The Pepper project has a very consistent pattern for adding new types. Every new type follows: ObjType enum entry -> struct definition -> macros -> constructor -> obj_release/obj_free -> value_print/value_to_string/values_equal -> checker type kind -> type resolution -> literal checking -> compilation -> VM execution. Following this pattern exactly minimizes risk.

## Common Pitfalls

### Pitfall 1: Parser Ambiguity Between Grouping and Single-Element Tuples
**What goes wrong:** `(42)` gets parsed as a tuple instead of a grouping expression, breaking existing code.
**Why it happens:** Both grouping and tuples start with `(`.
**How to avoid:** The user decision mandates `(42,)` for single-element tuples. The parser only switches to tuple mode when it sees a comma after the first expression. `(42)` remains `NODE_GROUPING`.
**Warning signs:** Existing tests for arithmetic grouping fail.

### Pitfall 2: Type Annotation Ambiguity Between Grouping and Tuple Type
**What goes wrong:** `(int)` in a type annotation position gets parsed as a tuple type with one element, but it should never appear (no empty or single-element types without comma).
**Why it happens:** Type annotations and expressions both use parentheses.
**How to avoid:** In `parse_type_annotation()`, a single type inside parens without a trailing comma should be an error or treated as grouping. For tuple types, require either 2+ types or a trailing comma: `(int,)` for single-element tuple type. This mirrors the literal syntax rule.
**Warning signs:** `fn foo(x: (int))` incorrectly treated as tuple type.

### Pitfall 3: Memory Management for ObjTuple Elements
**What goes wrong:** Heap-allocated elements (strings, nested tuples) in a tuple are freed while still referenced, or leak when the tuple is freed.
**Why it happens:** Ref counting requires explicit retain/release for contained Values.
**How to avoid:** Follow the ObjArray pattern exactly:
- On `new_tuple()`: retain all heap-valued elements after copying into the elements array
- On `obj_release()` (when refcount hits 0): release all elements before freeing
- On `obj_free()`: only free the elements array and struct (element release already done in obj_release)
**Warning signs:** Use-after-free crashes or memory leaks in valgrind.

### Pitfall 4: Tuple-as-Dict-Key Hashability Check Must Be Recursive
**What goes wrong:** `dict[(int, [int]), str]` passes the hashability check because the outer tuple looks hashable, but contains an array.
**Why it happens:** `is_hashable_type` only checks `PepperTypeKind`, not recursively.
**How to avoid:** Extend `is_hashable_type` (or create `is_hashable_type_deep`) to recursively check tuple elements. A tuple is hashable only if ALL its elements are hashable types (int, float, str, bool, or another hashable tuple).
**Warning signs:** Runtime crash when trying to hash a tuple containing an array.

### Pitfall 5: Underscore Wildcard in Destructuring Must Not Create a Binding
**What goes wrong:** `let (x, _) = t` creates a variable named `_` that shadows things or wastes a stack slot.
**Why it happens:** The parser treats `_` as a regular identifier.
**How to avoid:** In the compiler, skip `add_local()` for wildcard positions. Still emit the index-get (for side effects/bounds check at runtime), but then emit `OP_POP` to discard the value instead of storing it in a local.
**Warning signs:** `_` is accidentally accessible as a variable after destructuring.

### Pitfall 6: Index Literal Parsing in the Checker
**What goes wrong:** The checker needs to evaluate the literal value of the index to check bounds and determine return type, but the literal value is stored as a token string, not a parsed integer.
**Why it happens:** AST literal nodes store a `Token`, which is a string pointer into the source.
**How to avoid:** Parse the integer from the token in the checker. Use `strtoll(token.start, NULL, 10)` to get the int64_t value. This is the same approach used in the compiler for constant emission.
**Warning signs:** Index 10 treated as out of bounds on a tuple with 10+ elements because of single-digit assumption.

## Code Examples

### Example 1: ObjTuple Constructor (object.c)

```c
ObjTuple* new_tuple(Value* elements, int count) {
    ObjTuple* tuple = ALLOC(ObjTuple, 1);
    if (tuple == NULL) return NULL;

    tuple->obj.type = OBJ_TUPLE;
    tuple->obj.ref_count = 1;
    tuple->obj.next = objects;
    objects = (Obj*)tuple;

    tuple->count = count;
    tuple->elements = ALLOC(Value, count);
    for (int i = 0; i < count; i++) {
        tuple->elements[i] = elements[i];
        value_retain(elements[i]);  // Retain heap-allocated elements
    }

    return tuple;
}
```

### Example 2: OP_TUPLE_NEW Handler (vm.c)

```c
case OP_TUPLE_NEW: {
    uint8_t count = READ_BYTE();
    // Stack has: [elem0, elem1, ..., elemN-1] with elemN-1 on top
    // Collect elements into a temporary array
    Value temp[256];  // Max tuple size = 255 (uint8_t)
    for (int i = count - 1; i >= 0; i--) {
        temp[i] = peek(vm, count - 1 - i);
    }
    ObjTuple* tuple = new_tuple(temp, count);
    vm->stack_top -= count;
    if (!push(vm, OBJ_VAL(tuple))) return INTERPRET_RUNTIME_ERROR;
    break;
}
```

### Example 3: Tuple Type Resolution (checker.c)

```c
// In resolve_type(), add before the simple type switch:
if (name.type == TOKEN_LEFT_PAREN) {
    // Tuple type: (T1, T2, ..., TN)
    int param_count = type_ann->type_ann.fn_param_count;
    ASTNode** param_nodes = type_ann->type_ann.fn_param_types;

    PepperType* elem_types = arena_new(c->arena, PepperType, param_count);
    for (int i = 0; i < param_count; i++) {
        elem_types[i] = resolve_type(c, param_nodes[i]);
        if (elem_types[i].kind == TYPE_ERROR) return TYPE_ERROR_VAL;
    }

    PepperType result;
    result.kind = TYPE_TUPLE;
    result.tuple.element_types = elem_types;
    result.tuple.count = param_count;
    return result;
}
```

### Example 4: Tuple Structural Equality (value.c)

```c
// In values_equal(), add after the set equality check:
if (IS_TUPLE(a)) {
    ObjTuple* ta = AS_TUPLE(a);
    ObjTuple* tb = AS_TUPLE(b);
    if (ta->count != tb->count) return false;
    for (int i = 0; i < ta->count; i++) {
        if (!values_equal(ta->elements[i], tb->elements[i])) return false;
    }
    return true;
}
```

### Example 5: Tuple Destructuring Compilation (compiler.c)

```c
static void emit_tuple_destructure(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;

    // Emit the initializer (tuple value)
    emit_node(c, node->tuple_destructure.initializer);

    // Store in hidden local
    Token hidden;
    memset(&hidden, 0, sizeof(Token));
    hidden.start = "$tup";
    hidden.length = 4;
    hidden.line = line;
    hidden.column = col;
    add_local(c, hidden, false);
    int tup_slot = c->local_count - 1;

    // For each binding
    for (int i = 0; i < node->tuple_destructure.name_count; i++) {
        Token name = node->tuple_destructure.names[i];
        bool is_wildcard = (name.length == 1 && name.start[0] == '_');

        // Emit: hidden_tuple[i]
        emit_bytes(c, OP_GET_LOCAL, (uint8_t)tup_slot, line, col);
        emit_constant(c, INT_VAL(i), line, col);
        emit_byte(c, OP_INDEX_GET, line, col);

        if (is_wildcard) {
            emit_byte(c, OP_POP, line, col);  // Discard
        } else {
            add_local(c, name, false);  // Bind as immutable local
        }
    }
}
```

## Discretion Recommendations

### Index Access: Constant-Only (RECOMMENDED)

**Decision:** Use constant-only index access.

**Rationale:** Pepper has no union types, no `any` type, and explicit static typing is a core design principle (see Out of Scope in REQUIREMENTS.md: "Type inference -- Explicit static typing is a core design choice"). Variable index access would require returning some kind of "unknown" type, which doesn't exist in the type system. Constant-only access lets the checker resolve `t[0]` to `int`, `t[1]` to `str`, etc., maintaining full type safety.

**Impact:** Users who want dynamic access must destructure first: `let (x, y, z) = t` and then use the named variables. This is a reasonable pattern.

### Internal Representation: ObjTuple with Value* Array

**Decision:** Use `ObjTuple` with a plain `Value*` array (not DynArray).

**Rationale:** Tuples are immutable and fixed-size. DynArray carries capacity/growth overhead that's unnecessary. A simple `Value* elements` with `int count` is cleaner and communicates immutability.

### Hash Combination: FNV-1a Over Element Hashes

**Decision:** Use FNV-1a combination of element hashes.

**Rationale:** FNV-1a is already the project's hash function. XOR alone is commutative (would make `(1,2)` and `(2,1)` hash the same). FNV-1a's iterative hash^=elem; hash*=prime pattern is order-sensitive and well-distributed.

### Error Messages

**Decision:** Follow existing dog-themed style with "pup!" suffix.

Examples:
- Mutation: `"Ruh-roh! Tuples are immutable -- can't assign to tuple elements, pup!"`
- Bounds: `"Ruh-roh! Tuple index %d out of bounds (tuple has %d elements), pup!"`
- Type: `"tuple index must be a constant integer, pup!"`
- Destructure mismatch: `"tuple destructuring expects %d elements, got %d"`

## Open Questions

1. **Should `_` be a keyword or handled purely in the parser/compiler?**
   - What we know: The user wants `_` as a wildcard in destructuring patterns. Currently `_` is parsed as `TOKEN_IDENTIFIER`.
   - What's unclear: Whether to add `TOKEN_UNDERSCORE` or just check the identifier text `"_"`.
   - Recommendation: Check identifier text `"_"` -- simpler, no lexer changes needed. The checker can recognize `_` and skip type binding. The compiler can emit OP_POP instead of add_local.

2. **Should the hidden tuple local in destructuring be cleaned up?**
   - What we know: The for-each loop uses hidden locals (`$coll`, `$keys`, etc.) that are cleaned up by `end_scope`.
   - What's unclear: Whether the destructuring hidden local needs special handling.
   - Recommendation: Use the same scope approach -- the hidden local lives in the enclosing scope and is cleaned up normally. Or simpler: just leave the tuple on the stack temporarily and pop it after extracting all elements (no hidden local needed if we use peek instead of pop for each index).

## Metadata

**Confidence breakdown:**
- Architecture: HIGH -- directly follows established ObjArray/ObjDict/ObjSet pattern
- Type system: HIGH -- TYPE_TUPLE follows TYPE_FUNCTION pattern for per-element types
- Parser changes: HIGH -- grouping/tuple disambiguation is well-understood technique
- Memory management: HIGH -- follows existing retain/release patterns exactly
- Destructuring: MEDIUM -- new syntactic form, but desugars to well-understood operations
- Hash combination: HIGH -- uses existing FNV-1a approach

**Research date:** 2026-02-26
**Valid until:** 2026-03-28 (stable domain, internal project)

## Sources

### Primary (HIGH confidence)
- Direct codebase analysis of all source files in `src/` (lexer, parser, checker, compiler, VM, object system)
- Phase 9 implementation patterns (ObjDict, ObjSet, ValueTable, for-each loops)
- Phase 8 implementation patterns (value_hash, ValueTable, OP_INVOKE dispatch)
- CONTEXT.md locked decisions from user discussion
- REQUIREMENTS.md for TUPL-01 through TUPL-06
- STATE.md for project history and accumulated decisions
