# Architecture Research: v1.1 Feature Integration

**Domain:** Compiled programming language with custom bytecode VM (Pepper v1.1)
**Researched:** 2026-02-26
**Confidence:** HIGH

## Executive Summary

Pepper v1.1 adds seven features -- dictionaries, sets, tuples, matrices, default parameters, pattern matching, and breed inheritance with virtual dispatch -- to an existing, well-structured compiler pipeline. The architecture is sound: lexer, parser, type checker, bytecode compiler, and stack-based VM all have clean boundaries. Every new feature touches 4-6 of these modules in predictable ways. This document specifies exactly what changes in each module, what new components are needed, and the correct build order.

The critical architectural insight: **dictionaries are foundational infrastructure**. The existing `Table` (string-keyed hash map used internally) cannot serve as the user-facing dictionary because it only accepts string keys and stores `void*` values. A new `ObjDict` with `Value`-keyed hashing is required, and this same hash infrastructure enables `ObjSet`. Build dictionaries first, then sets reuse the same hash machinery.

## System Overview: Integration Map

```
                    v1.1 FEATURE INTEGRATION MAP

  Each column shows which pipeline stages a feature touches.
  X = new code required, M = modification to existing code.

                     Lexer  Parser  Checker  Compiler  VM/Objects
  ---------------------------------------------------------------
  Dictionaries        X       X       X        X         X
  Sets                X       X       X        X         X
  Tuples              X       X       X        X         X
  Matrices            -       X       X        X         X
  Default Params      -       M       M        M         M
  Pattern Matching    X       X       X        X         X
  Breed Inheritance   X       M       M        M         M
```

## New Runtime Objects (object.h)

### ObjDict

```c
/* Add to ObjType enum: */
OBJ_DICT,

typedef struct {
    Obj obj;
    ElemTypeKind key_type;      /* Type tag for keys */
    ElemTypeKind value_type;    /* Type tag for values */
    int count;                  /* Number of live entries */
    int capacity;               /* Allocated capacity (power of 2) */
    DictEntry* entries;         /* Open-addressed hash table */
} ObjDict;

typedef struct {
    Value key;
    Value value;
    bool is_occupied;
    bool is_tombstone;
} DictEntry;
```

**Why this design:** The existing `Table` uses `const char*` keys and `void*` values -- it is an internal implementation detail for string interning and symbol tables. User-facing dictionaries need `Value`-keyed hashing. This means a `value_hash(Value)` function that hashes ints, floats, bools, and strings (using the already-cached `ObjString.hash`). The open-addressing with linear probing pattern matches the existing `Table` implementation, keeping the codebase consistent.

**Hashing strategy:** Primitives hash directly (int -> FNV-1a of bytes, float -> FNV-1a of bytes, bool -> 0/1). Strings use the cached `ObjString.hash`. Arrays, dicts, and instances are NOT hashable (runtime error if attempted). This follows Python's model: only immutable/value types are hashable.

### ObjSet

```c
/* Add to ObjType enum: */
OBJ_SET,

typedef struct {
    Obj obj;
    ElemTypeKind element_type;  /* Type tag for elements */
    int count;
    int capacity;
    SetEntry* entries;
} ObjSet;

typedef struct {
    Value value;
    bool is_occupied;
    bool is_tombstone;
} SetEntry;
```

**Why this design:** A set is a hash table with keys only, no values. Share the same `value_hash()` function from ObjDict. The SetEntry is simpler than DictEntry -- just a Value and occupancy flags. Same open-addressing, same load factor (0.75), same tombstone strategy.

### ObjTuple

```c
/* Add to ObjType enum: */
OBJ_TUPLE,

typedef struct {
    Obj obj;
    int length;                 /* Number of elements (fixed at creation) */
    Value* elements;            /* Heap-allocated array of Values */
} ObjTuple;
```

**Why this design:** Tuples are immutable fixed-size heterogeneous collections. Unlike arrays (homogeneous, resizable), tuples hold a fixed set of values of potentially different types determined at construction. The element array is allocated once and never resized. No `ElemTypeKind` -- tuples are heterogeneous, and the type checker validates element types at compile time.

**Hashability:** Tuples are hashable if all their elements are hashable. This enables tuples as dictionary keys. Hash by combining element hashes with FNV-1a chaining.

### ObjMatrix

```c
/* Add to ObjType enum: */
OBJ_MATRIX,

typedef struct {
    Obj obj;
    int rows;
    int cols;
    double* data;               /* Row-major flat array: data[row * cols + col] */
} ObjMatrix;
```

**Why this design:** Matrices are 2D numeric arrays for math operations. Use `double` storage (not `Value`) for performance -- matrices are always numeric. Row-major layout is the C convention and cache-friendly for row iteration. Store as a flat array with `[row * cols + col]` indexing rather than an array of arrays. This avoids pointer chasing and enables future SIMD optimization.

**Element type:** Always `double`. Integer matrices are out of scope (the user can use arrays of arrays for that). This simplifies the implementation enormously. If the user assigns an `int` to a matrix element, it is promoted to `double`.

## New Type System Extensions (checker.h)

### PepperTypeKind Additions

```c
typedef enum PepperTypeKind {
    /* ... existing types ... */
    TYPE_DICT,      /* dict[K, V] -- key_type and value_type */
    TYPE_SET,       /* set[T] -- element_type */
    TYPE_TUPLE,     /* tuple[T1, T2, ...] -- element_types array */
    TYPE_MATRIX,    /* matrix -- always float internally */
} PepperTypeKind;
```

### PepperType Union Extensions

```c
struct PepperType {
    PepperTypeKind kind;
    union {
        struct { PepperType* element_type; } array;
        struct { const char* name; int name_len; } breed;
        struct {
            PepperType* param_types;
            int param_count;
            PepperType* return_type;
        } function;
        /* NEW: */
        struct {
            PepperType* key_type;
            PepperType* value_type;
        } dict;
        struct { PepperType* element_type; } set;
        struct {
            PepperType** element_types;  /* Arena-allocated array */
            int element_count;
        } tuple;
        /* matrix has no inner type data -- always float */
    };
};
```

### Type Annotation Syntax

| Type | Annotation | Example |
|------|-----------|---------|
| Dict | `dict[K, V]` | `let ages: dict[str, int] = {}` |
| Set | `set[T]` | `let ids: set[int] = {}` |
| Tuple | `(T1, T2, ...)` | `let pair: (int, str) = (1, "hello")` |
| Matrix | `matrix` | `let m: matrix = matrix(3, 3)` |

**Parsing type annotations:** The `resolve_type` function in checker.c currently handles `int`, `float`, `str`, `bool`, `[T]` (array), `fn(...)`, and breed names. Add cases for:
- `dict` followed by `[K, V]` -- parse two inner types
- `set` followed by `[T]` -- parse one inner type
- `(T1, T2, ...)` -- parse parenthesized type list (new syntax in type_ann)
- `matrix` -- simple keyword, no parameters

### BreedInfo Inheritance Extension

```c
typedef struct {
    /* ... existing fields ... */
    const char* parent_name;     /* NULL if no parent */
    int parent_name_len;
    BreedInfo* parent;           /* Resolved pointer (set in pass 1.5) */
    /* Methods include inherited ones -- override replaces parent entry */
} BreedInfo;
```

### types_equal Extension

The `types_equal` function needs new cases:
- `TYPE_DICT`: both key_type and value_type must match
- `TYPE_SET`: element_type must match
- `TYPE_TUPLE`: element count must match AND each element type must match
- `TYPE_MATRIX`: always equal to another matrix

For breed inheritance, add subtype checking: `types_assignable(target, source)` where a child breed is assignable to a parent breed variable. This is a NEW function -- `types_equal` stays strict.

## New Tokens (token.h)

```c
/* New keyword tokens: */
TOKEN_DICT_TYPE,        /* dict */
TOKEN_SET_TYPE,         /* set */
TOKEN_MATRIX_TYPE,      /* matrix */
TOKEN_EXTENDS,          /* extends (breed Parent: extends Child:) */
TOKEN_SUPER,            /* super (parent method call in overridden tricks) */
TOKEN_ARROW,            /* => (pattern matching arm) */
TOKEN_PIPE,             /* | (pattern matching OR-pattern, if needed) */
TOKEN_UNDERSCORE,       /* _ (wildcard pattern) */
```

**Design decisions:**
- `extends` rather than a dog-themed keyword because it is a well-known OOP concept and Pepper uses conventional keywords for non-personality features.
- `super` for parent method dispatch, following the same logic.
- `=>` for pattern matching arms -- distinct from `=` (assignment) and `:` (block start).
- `_` as wildcard pattern -- universal convention across all languages with pattern matching.

## New AST Nodes (ast.h)

```c
typedef enum {
    /* ... existing node types ... */

    /* New literal/construction nodes: */
    NODE_DICT_LITERAL,      /* {key: value, key: value, ...} */
    NODE_SET_LITERAL,       /* {value, value, ...} (disambiguated by context/type) */
    NODE_TUPLE_LITERAL,     /* (expr, expr, ...) */
    NODE_MATRIX_LITERAL,    /* matrix(rows, cols) or matrix(rows, cols, init_val) */

    /* New pattern matching nodes: */
    NODE_MATCH,             /* sniff expr: with pattern arms */
    NODE_MATCH_ARM,         /* pattern => body */
    NODE_PATTERN_LITERAL,   /* literal value pattern */
    NODE_PATTERN_WILDCARD,  /* _ pattern */
    NODE_PATTERN_BINDING,   /* name pattern (binds matched value) */
    NODE_PATTERN_TYPE,      /* type-check pattern: name: Type */

    /* New type annotation node variant: */
    NODE_TUPLE_TYPE,        /* (T1, T2, ...) type annotation */
} NodeType;
```

### AST Node Union Members

```c
/* In ASTNode union: */
struct {
    ASTNode** keys;         /* Array of key expressions */
    ASTNode** values;       /* Array of value expressions */
    int entry_count;
} dict_literal;

struct {
    ASTNode** elements;
    int element_count;
} set_literal;

struct {
    ASTNode** elements;
    int element_count;
} tuple_literal;

struct {
    ASTNode* rows;          /* Integer expression */
    ASTNode* cols;          /* Integer expression */
    ASTNode* init_value;    /* Optional initial value expression */
} matrix_literal;

struct {
    ASTNode* subject;       /* The expression being matched */
    ASTNode** arms;         /* Array of NODE_MATCH_ARM */
    int arm_count;
} match_stmt;

struct {
    ASTNode* pattern;       /* The pattern to match */
    ASTNode* guard;         /* Optional guard expression (NULL if none) */
    ASTNode* body;          /* Block to execute on match */
} match_arm;

/* breed_def extension: */
struct {
    Token name;
    Token parent;           /* Parent breed name (zero-initialized if none) */
    ASTNode** members;
    int member_count;
} breed_def;

/* fn_def extension for default parameters: */
struct {
    Token name;
    ASTNode** params;
    int param_count;
    ASTNode** defaults;     /* Parallel array: defaults[i] is NULL or default expr for params[i] */
    ASTNode* return_type;
    ASTNode* body;
} fn_def;
```

## New Opcodes (opcode.h)

### Dictionary Operations

```c
OP_DICT_NEW,        /* Create dict from stack: [opcode][count] -- pop count*2 values (key,val pairs), push ObjDict */
OP_DICT_GET,        /* Pop key, pop dict, push value (runtime error if key missing) */
OP_DICT_SET,        /* Pop value, pop key, peek dict, set entry, push value */
```

### Set Operations

```c
OP_SET_NEW,         /* Create set from stack: [opcode][count] -- pop count values, push ObjSet */
```

### Tuple Operations

```c
OP_TUPLE_NEW,       /* Create tuple from stack: [opcode][count] -- pop count values, push ObjTuple */
```

### Matrix Operations

```c
OP_MATRIX_NEW,      /* Create matrix: [opcode] -- pop cols, pop rows, push ObjMatrix */
```

### Pattern Matching

```c
OP_MATCH_VALUE,     /* Compare TOS with subject: [opcode] -- pop pattern, peek subject, push bool */
OP_MATCH_TYPE,      /* Check type of subject: [opcode][type_tag] -- peek subject, push bool */
OP_MATCH_BIND,      /* Bind subject to local: [opcode][slot] -- peek subject, store to local */
```

### Inheritance

```c
OP_INHERIT,         /* Set up inheritance: [opcode] -- pop child class, pop parent class, copy methods, push child */
OP_GET_SUPER,       /* Resolve parent method: [opcode][name_constant] -- pop instance, push bound method from parent class */
```

**Design note:** Reuse existing opcodes where possible:
- `OP_INDEX_GET` / `OP_INDEX_SET` already exist and can be extended to handle dict `[]` access, tuple indexing, and matrix indexing (with row,col pair). The VM handler just adds new type checks.
- `OP_INVOKE` already does method dispatch. For inherited methods, the VM walks up the class hierarchy -- no new opcode needed. `OP_GET_SUPER` is only needed for explicit `super.method()` calls.
- Set operations (add, remove, contains) use `OP_INVOKE` -- they are methods, not special syntax.

## Module-by-Module Integration Details

### 1. Lexer (lexer.c)

**Modifications:**
- Add keyword recognition for `dict`, `set`, `matrix`, `extends`, `super`
- Add `=>` two-character token scanning (TOKEN_ARROW)
- Add `_` as TOKEN_UNDERSCORE when it appears as a standalone identifier (not part of a longer name)
- No changes to indentation handling

**Complexity:** LOW. The lexer is a straightforward scanner. Adding keywords means adding entries to the keyword table. Adding `=>` means adding a case in the two-character token scanner alongside `==`, `!=`, `<=`, `>=`.

### 2. Parser (parser.c)

**Modifications needed per feature:**

**Dictionaries:**
- Parse `{key: value, ...}` as NODE_DICT_LITERAL. Disambiguate from sets: if first element is followed by `:`, it is a dict. Empty `{}` requires type annotation context.
- Parse `dict[K, V]` type annotations in type_ann handler.

**Sets:**
- Parse `{value, value, ...}` as NODE_SET_LITERAL. If first element is NOT followed by `:`, it is a set.
- Parse `set[T]` type annotations.
- Empty `{}` with `set[T]` annotation -> empty set.

**Tuples:**
- Parse `(expr, expr, ...)` as NODE_TUPLE_LITERAL. Disambiguate from grouping: `(expr)` is grouping, `(expr,)` or `(expr, expr)` is a tuple. The trailing comma disambiguates single-element tuples.
- Parse `(T1, T2)` tuple type annotations -- extends the type_ann handler.

**Matrices:**
- Parse `matrix(rows, cols)` as NODE_MATRIX_LITERAL. This looks like a regular function call to `matrix` -- the parser can recognize it as a special constructor, OR it can be a regular call to a built-in function (simpler approach). **Recommendation:** Treat `matrix` as a built-in function, not special syntax. This avoids new parser rules.

**Default parameters:**
- Extend parameter parsing in `parse_fn_def`: after the type annotation, check for `= expr`. Store defaults in a parallel array. Only trailing parameters may have defaults (enforce in parser or checker).

**Pattern matching:**
- Extended `sniff` syntax. When `sniff` is followed by an expression and then `:` with pattern arms (not a boolean condition), parse as NODE_MATCH.
- Each arm: `pattern => body` or `pattern: body` (using `:` to be consistent with Pepper block syntax -- **recommend `:` not `=>`**).
- Patterns: literal values, `_` wildcard, identifier (binding), `name: Type` (type pattern).
- The parser must disambiguate between regular `sniff` (if-statement) and pattern match `sniff` based on whether the body contains pattern arms.

**Breed inheritance:**
- Extend breed_def parsing: after `breed Name`, check for `extends ParentName` before the colon.
- Parse `super.method()` as a member access on the `super` keyword.

**Complexity:** MEDIUM-HIGH. The parser is the most heavily modified module. Dict/set disambiguation and sniff/pattern-match disambiguation are the trickiest parts.

### 3. Type Checker (checker.c)

**New type checking functions needed:**

```
check_dict_literal()    -- verify all keys same type, all values same type
check_set_literal()     -- verify all elements same type, elements are hashable
check_tuple_literal()   -- record element types, verify against annotation if present
check_match()           -- verify pattern types compatible with subject type,
                           check exhaustiveness (optional, can defer)
check_matrix_literal()  -- verify rows/cols are int expressions
```

**Modifications to existing functions:**

- `resolve_type()`: Add cases for TYPE_DICT, TYPE_SET, TYPE_TUPLE, TYPE_MATRIX
- `types_equal()`: Add structural equality for new compound types
- `check_call()`: Handle default parameters -- allow fewer arguments than param count when defaults fill the gap
- `check_method_call()`: Walk inheritance chain to find methods
- `check_identifier()`: Handle `super` keyword (valid only inside methods of breeds with a parent)
- `register_breed()`: Record parent breed, copy parent fields and method signatures
- `check_breed_def()`: Verify overriding methods have compatible signatures
- `check_index_expr()`: Add dict indexing (key type must match dict key type), tuple indexing (index must be int literal for type resolution), matrix indexing

**New function: `types_assignable(target, source)`:**
- For non-breed types: delegates to `types_equal`
- For breed types: `source` is assignable to `target` if `source == target` or `source` is a descendant of `target` (walk parent chain)
- Used in assignment checking, function argument checking, and return type checking

**Inheritance-specific checking:**
- Pass 1 must register breeds in dependency order (parent before child). If forward references are needed, add a Pass 1.5 that resolves parent pointers after all breeds are registered.
- Method override checking: overriding method must have same parameter types and return type (invariant). Covariant return types are too complex for v1.1.
- `super` is valid only inside a breed method whose breed has a parent.

**Complexity:** HIGH. The type checker gets the most conceptual complexity. Inheritance subtyping, pattern match type narrowing, and compound type structural equality are all non-trivial.

### 4. Compiler (compiler.c)

**New emission functions:**

```
emit_dict_literal()     -- push keys and values interleaved, emit OP_DICT_NEW
emit_set_literal()      -- push elements, emit OP_SET_NEW
emit_tuple_literal()    -- push elements, emit OP_TUPLE_NEW
emit_match()            -- emit subject, then for each arm: emit pattern check,
                           conditional jump, arm body, jump to end
emit_default_params()   -- at function entry, check arg count and fill defaults
```

**Modifications to existing functions:**

- `emit_fn_def()`: Emit preamble code for default parameters. At function entry, check which arguments were not provided and push default values.
- `emit_breed_def()`: Emit OP_INHERIT after OP_CLASS if breed has parent. Copy parent methods before defining child methods (so overrides replace inherited ones).
- `emit_call()`: Extend call emission for functions with defaults -- always emit OP_CALL with actual arg count. The callee's bytecode fills in missing defaults.
- `emit_node()`: Add cases for NODE_DICT_LITERAL, NODE_SET_LITERAL, NODE_TUPLE_LITERAL, NODE_MATCH.

**Pattern matching compilation strategy:**
```
// sniff subject:
//     1: body1
//     2: body2
//     _: default_body

// Compiles to:
emit(subject)                    // push subject value
emit(OP_CONSTANT, 1)            // push pattern 1
emit(OP_MATCH_VALUE)            // compare, push bool
emit(OP_JUMP_IF_FALSE, arm2)   // skip if no match
emit(OP_POP)                    // pop bool
emit(body1)
emit(OP_JUMP, end)
// arm2:
emit(OP_POP)                    // pop bool
emit(OP_CONSTANT, 2)
emit(OP_MATCH_VALUE)
emit(OP_JUMP_IF_FALSE, default)
emit(OP_POP)
emit(body2)
emit(OP_JUMP, end)
// default:
emit(OP_POP)                    // pop bool
emit(default_body)
// end:
emit(OP_POP)                    // pop subject
```

**Default parameters compilation strategy:**
```
// fn greet(name: str, greeting: str = "Hello"):
//     bark(f"{greeting}, {name}!")

// Compiles to: (inside function body preamble)
// Check if arg_count < param_count, fill defaults
// This is handled at the call site OR at function entry:

// Option A (call-site): Compiler always pushes all arguments.
//   If caller omits an argument, compiler emits the default value.
//   Pro: Simple VM. Con: Compiler needs default values at call site.

// Option B (function-entry): Function checks arg_count and fills missing.
//   Pro: Default values live with the function definition.
//   Con: Need new opcode or convention for variable arg counts.

// RECOMMENDATION: Option A (call-site filling).
// The type checker already validates which arguments are missing.
// The compiler knows the default values from the AST.
// At each call site, emit the default expression for any missing argument.
// OP_CALL arg_count is always == param_count (all slots filled).
```

**Complexity:** MEDIUM. The compiler is mechanical -- once the AST and opcodes are defined, emission follows a consistent pattern. Pattern matching compilation is the most complex part.

### 5. VM (vm.c) and Objects (object.c)

**New in vm.c -- opcode handlers:**

- `OP_DICT_NEW`: Pop count*2 values (alternating key, value), create ObjDict, push.
- `OP_SET_NEW`: Pop count values, create ObjSet, push.
- `OP_TUPLE_NEW`: Pop count values, create ObjTuple, push.
- `OP_MATRIX_NEW`: Pop cols, pop rows, allocate ObjMatrix with zeros, push.
- `OP_DICT_GET`: Pop key, pop dict, lookup, push value or runtime error.
- `OP_DICT_SET`: Pop value, pop key, peek dict, set entry, push value.
- `OP_MATCH_VALUE`: Pop pattern, peek subject, push bool (values_equal comparison).
- `OP_MATCH_TYPE`: Read type tag byte, peek subject, push bool (type check).
- `OP_MATCH_BIND`: Read slot byte, peek subject, copy to local slot.
- `OP_INHERIT`: Pop child class, peek parent class, copy methods table, push child.
- `OP_GET_SUPER`: Read name constant, resolve method from parent class chain.

**Extend existing OP_INDEX_GET handler:**
```c
case OP_INDEX_GET: {
    Value index_val = pop(vm);
    Value object = pop(vm);

    /* Existing: string indexing */
    if (IS_STRING(object) && IS_INT(index_val)) { ... }
    /* Existing: array indexing */
    if (IS_ARRAY(object) && IS_INT(index_val)) { ... }

    /* NEW: dict indexing */
    if (IS_DICT(object)) {
        ObjDict* dict = AS_DICT(object);
        /* Use value_hash + value_equal to find entry */
        ...
    }
    /* NEW: tuple indexing */
    if (IS_TUPLE(object) && IS_INT(index_val)) {
        ObjTuple* tuple = AS_TUPLE(object);
        int64_t idx = AS_INT(index_val);
        if (idx < 0 || idx >= tuple->length) { runtime_error(...); }
        push(vm, tuple->elements[idx]);
        break;
    }
    /* NEW: matrix indexing -- requires (row, col) tuple or two indices */
    ...
}
```

**Extend existing OP_INVOKE handler:**
```c
case OP_INVOKE: {
    /* ... existing dispatch ... */

    if (IS_INSTANCE(receiver)) {
        ObjInstance* instance = AS_INSTANCE(receiver);
        /* Walk class hierarchy for method resolution */
        ObjClass* klass = instance->klass;
        ObjClosure* method = NULL;
        while (klass != NULL && method == NULL) {
            method = (ObjClosure*)table_get(&klass->methods, ...);
            klass = klass->parent;  /* NEW: walk up hierarchy */
        }
        /* ... rest of dispatch ... */
    }

    /* NEW: dict method dispatch */
    if (IS_DICT(receiver)) {
        return invoke_dict_method(vm, method_name, arg_count);
    }
    /* NEW: set method dispatch */
    if (IS_SET(receiver)) {
        return invoke_set_method(vm, method_name, arg_count);
    }
    /* NEW: tuple method dispatch (length only) */
    if (IS_TUPLE(receiver)) {
        return invoke_tuple_method(vm, method_name, arg_count);
    }
    /* NEW: matrix method dispatch */
    if (IS_MATRIX(receiver)) {
        return invoke_matrix_method(vm, method_name, arg_count);
    }
}
```

**New in object.c:**

- `new_dict()`, `new_set()`, `new_tuple()`, `new_matrix()` constructors
- `obj_free()` cases for OBJ_DICT, OBJ_SET, OBJ_TUPLE, OBJ_MATRIX
- `value_hash(Value v)` -- core hashing function for dict/set keys
- Dict/set internal operations: `dict_get()`, `dict_set()`, `dict_delete()`, `set_add()`, `set_contains()`, `set_remove()`

**ObjClass inheritance extension:**
```c
typedef struct {
    Obj obj;
    ObjString* name;
    Table methods;
    ObjString** field_names;
    int field_count;
    /* NEW: */
    struct ObjClass* parent;    /* NULL if no parent breed */
} ObjClass;
```

**New in value.c:**
- `value_print()`: Add cases for OBJ_DICT, OBJ_SET, OBJ_TUPLE, OBJ_MATRIX
- `values_equal()`: Extend OBJ comparison -- currently pointer-only. For tuples, structural equality (element-by-element). For dicts/sets, structural equality (all entries match). For matrices, element-by-element.
- `value_to_string()`: Add string representations for new types

**Complexity:** MEDIUM-HIGH. The VM modifications are numerous but individually straightforward. The `value_hash` function is the most architecturally significant new piece.

### 6. Debug (debug.c)

Add disassembly for every new opcode. Straightforward -- follows existing patterns:
- `OP_DICT_NEW`, `OP_SET_NEW`, `OP_TUPLE_NEW`: byte_instruction (count operand)
- `OP_MATRIX_NEW`: simple_instruction (no operands)
- `OP_DICT_GET`, `OP_DICT_SET`: simple_instruction
- `OP_MATCH_VALUE`: simple_instruction
- `OP_MATCH_TYPE`: byte_instruction (type tag)
- `OP_MATCH_BIND`: byte_instruction (slot)
- `OP_INHERIT`: simple_instruction
- `OP_GET_SUPER`: constant_instruction (name)

### 7. ElemTypeKind Extension

The existing `ElemTypeKind` enum in object.h is used by `ObjArray` to tag element types at runtime. Extend it:

```c
typedef enum {
    ELEM_INT,
    ELEM_FLOAT,
    ELEM_BOOL,
    ELEM_STR,
    /* NEW: */
    ELEM_DICT,
    ELEM_SET,
    ELEM_TUPLE,
    ELEM_MATRIX,
    ELEM_BREED,     /* For arrays of breed instances */
} ElemTypeKind;
```

This is needed for arrays containing new types (`[dict[str, int]]`), and for dict/set element type tagging at runtime.

## Shared Infrastructure: value_hash

The single most important new function, used by both ObjDict and ObjSet:

```c
uint32_t value_hash(Value value) {
    switch (value.type) {
        case VAL_BOOL:
            return AS_BOOL(value) ? 1 : 0;
        case VAL_INT: {
            /* Hash the 8 bytes of int64_t with FNV-1a */
            int64_t v = AS_INT(value);
            return fnv1a_hash((const char*)&v, sizeof(v));
        }
        case VAL_FLOAT: {
            /* Hash the 8 bytes of double with FNV-1a */
            double v = AS_FLOAT(value);
            if (v == 0.0) v = 0.0; /* Normalize -0.0 */
            return fnv1a_hash((const char*)&v, sizeof(v));
        }
        case VAL_OBJ: {
            if (IS_STRING(value)) {
                return AS_STRING(value)->hash; /* Already cached */
            }
            if (IS_TUPLE(value)) {
                /* Combine element hashes */
                ObjTuple* t = AS_TUPLE(value);
                uint32_t hash = 2166136261u;
                for (int i = 0; i < t->length; i++) {
                    hash ^= value_hash(t->elements[i]);
                    hash *= 16777619u;
                }
                return hash;
            }
            /* Other obj types: not hashable, runtime error */
            return 0; /* Caller must check hashability */
        }
    }
    return 0;
}
```

**Placement:** In `value.c`, alongside `values_equal`. Both are used by the dict/set implementations.

## Component Boundary Diagram

```
                    EXISTING                          NEW/MODIFIED
               +-----------------+
               |    token.h      |  Add: TOKEN_DICT_TYPE, TOKEN_SET_TYPE,
               |                 |        TOKEN_MATRIX_TYPE, TOKEN_EXTENDS,
               |                 |        TOKEN_SUPER, TOKEN_ARROW, TOKEN_UNDERSCORE
               +-----------------+
                       |
               +-----------------+
               |    lexer.c      |  Add: keyword recognition for new tokens
               |                 |  Add: => scanning
               +-----------------+
                       |
               +-----------------+
               |     ast.h       |  Add: NODE_DICT_LITERAL, NODE_SET_LITERAL,
               |                 |        NODE_TUPLE_LITERAL, NODE_MATRIX_LITERAL,
               |                 |        NODE_MATCH, NODE_MATCH_ARM,
               |                 |        NODE_PATTERN_*
               |                 |  Modify: breed_def (add parent), fn_def (add defaults)
               +-----------------+
                       |
               +-----------------+
               |    parser.c     |  Add: parse_dict_literal, parse_set_literal,
               |                 |        parse_tuple_literal, parse_match,
               |                 |        parse_pattern
               |                 |  Modify: parse_breed_def, parse_fn_def,
               |                 |           parse_primary (new literal forms)
               +-----------------+
                       |
               +-----------------+
               |   checker.h     |  Add: TYPE_DICT, TYPE_SET, TYPE_TUPLE, TYPE_MATRIX
               |   checker.c     |  Add: check_dict_literal, check_set_literal,
               |                 |        check_tuple_literal, check_match,
               |                 |        types_assignable()
               |                 |  Modify: resolve_type, types_equal,
               |                 |           register_breed, check_call,
               |                 |           check_method_call, check_index_expr
               +-----------------+
                       |
               +-----------------+
               |   opcode.h      |  Add: OP_DICT_NEW, OP_SET_NEW, OP_TUPLE_NEW,
               |                 |        OP_MATRIX_NEW, OP_DICT_GET, OP_DICT_SET,
               |                 |        OP_MATCH_*, OP_INHERIT, OP_GET_SUPER
               +-----------------+
                       |
               +-----------------+
               |  compiler.c     |  Add: emit_dict_literal, emit_set_literal,
               |                 |        emit_tuple_literal, emit_match
               |                 |  Modify: emit_breed_def, emit_fn_def,
               |                 |           emit_call, emit_node
               +-----------------+
                       |
               +-----------------+
               |   object.h      |  Add: OBJ_DICT, OBJ_SET, OBJ_TUPLE, OBJ_MATRIX
               |   object.c      |  Add: ObjDict, ObjSet, ObjTuple, ObjMatrix structs
               |                 |        new_dict(), new_set(), new_tuple(), new_matrix()
               |                 |        obj_free cases, value_hash()
               |                 |  Modify: ObjClass (add parent pointer)
               +-----------------+
                       |
               +-----------------+
               |   value.c       |  Add: value_hash(), print/equal cases for new types
               |                 |  Modify: value_print, values_equal, value_to_string
               +-----------------+
                       |
               +-----------------+
               |     vm.c        |  Add: OP handlers for all new opcodes
               |                 |        invoke_dict_method, invoke_set_method,
               |                 |        invoke_tuple_method, invoke_matrix_method
               |                 |  Modify: OP_INVOKE (inheritance walk),
               |                 |           OP_INDEX_GET/SET (new type cases),
               |                 |           OP_CALL (breed construction with inheritance)
               +-----------------+
                       |
               +-----------------+
               |    debug.c      |  Add: disassembly for all new opcodes
               +-----------------+
```

## Suggested Build Order

Build order is driven by feature dependencies. Each step should produce a testable, working increment.

### Phase 1: value_hash + ObjDict + ObjSet Infrastructure

**Rationale:** Dict and set both need `value_hash()`. Build the hashing infrastructure first, then dict (more complex), then set (reuses hash infra).

1. Add `value_hash()` to value.c
2. Add ObjDict to object.h/c (struct, constructor, free, internal operations)
3. Add ObjSet to object.h/c (struct, constructor, free, internal operations)
4. Add ElemTypeKind extensions
5. Extend value_print, values_equal, value_to_string for new types
6. Unit test: create dicts/sets in C, verify hash/insert/lookup/delete

### Phase 2: ObjTuple + ObjMatrix Infrastructure

**Rationale:** Tuples are simpler than dict/set (no hashing needed for the tuple itself, only if used as dict keys). Matrices are self-contained.

1. Add ObjTuple to object.h/c
2. Add ObjMatrix to object.h/c
3. Extend value_print, values_equal, value_to_string
4. Unit test: create tuples/matrices in C, verify operations

### Phase 3: Lexer + Token Extensions

**Rationale:** All features need new tokens. Do this as one batch.

1. Add all new token types to token.h
2. Add keyword recognition to lexer.c
3. Add `=>` and `_` scanning
4. Unit test: verify new tokens are recognized

### Phase 4: Parser + AST Extensions

**Rationale:** All features need AST nodes. Parse all new syntax.

1. Add new NodeType values to ast.h
2. Add union members for new node data
3. Extend breed_def and fn_def AST nodes
4. Implement parse_dict_literal, parse_set_literal (with disambiguation)
5. Implement parse_tuple_literal (with grouping disambiguation)
6. Extend parse_breed_def (extends clause)
7. Extend parse_fn_def (default parameters)
8. Implement parse_match (pattern matching syntax)
9. Unit test: parse new syntax, verify AST structure

### Phase 5: Type Checker Extensions

**Rationale:** Type safety before code generation.

1. Add TYPE_DICT, TYPE_SET, TYPE_TUPLE, TYPE_MATRIX to PepperTypeKind
2. Extend PepperType union
3. Extend resolve_type for new type annotations
4. Extend types_equal for new types
5. Add types_assignable for breed subtyping
6. Add check functions for new literal forms
7. Extend register_breed for inheritance
8. Add check_match for pattern matching
9. Extend check_call for default parameters
10. Unit test: type check programs with new features

### Phase 6: Opcode + Compiler Extensions

**Rationale:** Emit bytecode for everything the type checker approves.

1. Add all new opcodes to opcode.h
2. Add emit functions for new literal forms
3. Implement pattern match compilation
4. Implement default parameter call-site filling
5. Extend emit_breed_def for inheritance (OP_INHERIT)
6. Extend debug.c for new opcodes
7. Unit test: compile and disassemble, verify bytecode correctness

### Phase 7: VM Execution

**Rationale:** Run everything.

1. Add opcode handlers for OP_DICT_NEW, OP_SET_NEW, OP_TUPLE_NEW, OP_MATRIX_NEW
2. Add OP_DICT_GET, OP_DICT_SET handlers
3. Extend OP_INDEX_GET/SET for dict, tuple, matrix
4. Add method dispatch: invoke_dict_method, invoke_set_method, invoke_tuple_method, invoke_matrix_method
5. Add pattern matching handlers
6. Extend OP_INVOKE for inheritance method resolution
7. Add OP_INHERIT, OP_GET_SUPER handlers
8. Extend OP_CALL for breed construction with inherited fields
9. Integration test: end-to-end .pepper programs for all features

## Feature Dependency Graph

```
                    value_hash()
                    /          \
                   v            v
              ObjDict -------> ObjSet
                |                |
                v                v
          dict syntax       set syntax
              |                |
              +-------+--------+
                      |
                      v
               Compound type checking
               (TYPE_DICT, TYPE_SET)
                      |
        +-------------+-------------+
        |             |             |
        v             v             v
    ObjTuple     ObjMatrix    Default Params
        |             |             |
        v             v             v
   tuple syntax  matrix syntax  fn_def extension
        |             |             |
        +------+------+------+-----+
               |              |
               v              v
        Pattern Matching   Breed Inheritance
               |              |
               v              v
        match compilation  OP_INHERIT + virtual dispatch
```

**Key dependency: value_hash must come first.** Everything else can proceed in parallel tracks after that, though dict before set is optimal (set reuses dict's hash infrastructure).

**Default parameters are independent** of all other features. They can be built at any point.

**Pattern matching depends on** having data types to match against (at minimum int/str literals, but richer with tuples and breed types).

**Breed inheritance is independent** of the new data structures but interacts with the type checker's subtyping logic.

## Anti-Patterns to Avoid

### Anti-Pattern 1: Reusing Table for User-Facing Dict

**What people do:** Wrap the existing `Table` (string-keyed) as the dict implementation.
**Why it is wrong:** `Table` only supports `const char*` keys. User dicts need `int`, `bool`, `str`, and tuple keys. The hash and equality functions are incompatible.
**Do this instead:** Build ObjDict with `Value`-keyed hashing from scratch. The internal structure can mirror Table's open-addressing design, but the key handling is fundamentally different.

### Anti-Pattern 2: Implementing Sets as Dicts with Dummy Values

**What people do:** `set = dict with value=true`.
**Why it is wrong:** It wastes memory (every entry stores an unused Value) and the API conflation makes the codebase confusing. It also makes set-specific operations (union, intersection) awkward.
**Do this instead:** ObjSet has its own entry type (SetEntry with just Value + flags). Share the hash function, not the data structure.

### Anti-Pattern 3: Function-Entry Default Parameter Filling

**What people do:** Have the function body check arg_count at runtime and fill missing parameters.
**Why it is wrong:** It requires the VM to support variable arity for user functions, which complicates the call convention. Currently `OP_CALL arg_count` must equal `function.arity` -- changing this affects every call path.
**Do this instead:** Fill defaults at the call site. The compiler knows which arguments are missing and emits the default expressions. The function always receives all its parameters. `OP_CALL arg_count` always equals `function.arity`.

### Anti-Pattern 4: Copying Parent Method Closures on Inheritance

**What people do:** When `OP_INHERIT` runs, deep-copy all parent method closures into the child class.
**Why it is wrong:** Closures may capture upvalues that should be shared, not copied. Deep copying breaks closure semantics.
**Do this instead:** Copy the method TABLE entries (pointers to closures), not the closures themselves. Child and parent share the same closure objects for inherited methods. Overrides simply replace the pointer in the child's table.

### Anti-Pattern 5: Matrix as Array-of-Arrays

**What people do:** Implement matrices as `ObjArray` containing `ObjArray` rows.
**Why it is wrong:** Pointer chasing kills cache performance. Each row is a separate heap allocation. Matrix operations become nested loops with indirection.
**Do this instead:** Flat `double*` array with row-major indexing. Single allocation. Cache-friendly. Enables future SIMD optimization.

## Sources

- Pepper v1.0 source code (PRIMARY SOURCE: direct code analysis of lexer.c, parser.c, checker.c, compiler.c, vm.c, object.c, value.c, table.c, ast.h, token.h, opcode.h, chunk.h) -- HIGH confidence
- [Crafting Interpreters - Superclasses](https://craftinginterpreters.com/superclasses.html) -- Reference for OP_INHERIT and virtual dispatch in clox (HIGH confidence)
- [Crafting Interpreters - Hash Tables](https://craftinginterpreters.com/hash-tables.html) -- Open-addressing hash table design applicable to ObjDict/ObjSet (HIGH confidence)
- [CPython dict implementation](https://github.com/python/cpython/blob/main/Objects/dictobject.c) -- Reference for Value-keyed hash table design (HIGH confidence)
- [Python data model: hashable types](https://docs.python.org/3/glossary.html#term-hashable) -- Only immutable types are hashable; mutable containers are not (HIGH confidence)
- [Pattern matching in Rust](https://doc.rust-lang.org/book/ch18-00-patterns.html) -- Pattern matching compilation strategy reference (HIGH confidence)

---
*Architecture research for: Pepper v1.1 language completeness features*
*Researched: 2026-02-26*
