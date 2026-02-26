# Phase 12: Breed Inheritance - Research

**Researched:** 2026-02-26
**Domain:** Single inheritance for Pepper's breed system (lexer, parser, checker, compiler, VM)
**Confidence:** HIGH

## Summary

Phase 12 adds single inheritance to Pepper's existing breed system. The current breed system already supports field declarations, constructor calls (with named argument reordering), method (trick) definitions, method invocation via `OP_INVOKE`, field access via `OP_GET_PROPERTY`/`OP_SET_PROPERTY`, and self-reference via `paw`. The inheritance extension touches all compiler layers: lexer (3 new keywords: `extends`, `override`, `super`), parser (extended `breed_def` AST node with parent name, `override` prefix on tricks), checker (parent validation, cycle detection, field merging, method signature matching, subtype assignment via `types_assignable`), compiler (copy-down method tables, super call compilation), and VM (inherited field support in constructors).

The locked decision is **copy-down inheritance** (per STATE.md), where child breed classes get copies of all parent methods in their `ObjClass.methods` table at class creation time. This means `OP_INVOKE` already works for inherited methods without any runtime dispatch changes -- the child's method table simply contains entries for all parent methods. Override tricks replace the parent entry. Super calls require a new mechanism to invoke the specific parent version of a method.

**Primary recommendation:** Implement in layers: (1) lexer keywords + parser syntax, (2) checker validation (parent resolution, cycle detection, field/method inheritance, override/super rules, subtype assignment), (3) compiler copy-down + super call emission, (4) VM super call support. The copy-down approach keeps VM changes minimal -- only `super` needs a new opcode or mechanism.

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions
- Auto-merge: child breed auto-inherits parent fields. Constructor takes parent fields first, then child fields -- compiler generates this automatically
- No explicit `super()` call or `init` trick needed for field initialization
- Default values allowed on child fields (leveraging Phase 8 default parameters). Parent fields follow their own defaults if any
- Field-less child breeds are valid -- a child can extend a parent with no new fields (useful for specialization via trick overrides only)
- Arbitrary inheritance depth supported -- Animal -> Dog -> GoldenRetriever merges all ancestor fields in declaration order
- Runtime polymorphic dispatch: `let a: Animal = Dog(...)` then `a.speak()` calls Dog's version
- Dispatch mechanism: Claude's discretion (copy-down vs vtable -- pick what fits Pepper's VM best)
- Override signature must exactly match parent (same parameter types, same return type) -- mismatches are compile errors
- Explicit `override` keyword required: `override trick speak() -> str:` -- defining a trick with same name as parent without `override` is a compile error
- `super.method()` only valid inside an overriding trick -- using it in a non-overriding trick is a compile error
- super refers to direct parent only -- in GoldenRetriever, super.speak() calls Dog.speak(), not Animal.speak()
- super is for trick calls only -- `super.name` (field access) is not supported; child accesses inherited fields via `paw.name`
- No field shadowing -- child cannot redeclare a field that parent already defines (compile error)
- Missing parent breed: helpful error with "did you mean?" suggestions for similar breed names
- Inheritance cycles: error shows the full cycle chain (e.g., "cycle: Dog -> Animal -> Dog")
- Missing override keyword: error names both the child and parent trick, suggests adding `override` keyword, points to parent's declaration location
- Signature mismatch on override: side-by-side comparison showing expected (from parent) vs found (in child), with line references to both

### Claude's Discretion
- Internal dispatch mechanism (copy-down method tables vs vtable pointers) -- **RECOMMENDATION: copy-down** (already decided in STATE.md)
- Memory layout details for inherited fields
- How breed metadata is stored in the VM
- Exact error message formatting (following existing Pepper conventions)

### Deferred Ideas (OUT OF SCOPE)
None -- discussion stayed within phase scope
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|-----------------|
| INHR-01 | User can define breed inheritance with `breed Dog extends Animal:` syntax | Lexer: TOKEN_EXTENDS keyword; Parser: extended breed_def with parent_name Token; see Architecture Patterns |
| INHR-02 | Child breed inherits all parent fields (parent fields come first in memory layout) | Checker: register_breed merges ancestor field chains; Compiler: emit merged field list in OP_CLASS; VM: OP_CALL constructor uses merged field_names array |
| INHR-03 | Child breed inherits all parent tricks (methods) -- accessible without redefinition | Compiler: copy-down pattern -- after compiling child's own OP_METHOD entries, copy all parent methods not already defined; VM: OP_INVOKE already works via method table lookup |
| INHR-04 | Child breed can override parent tricks -- child version called on child instances | Checker: validate override keyword + signature match; Compiler: child's OP_METHOD replaces parent entry in copy-down table |
| INHR-05 | User can call parent trick from child with `super.method()` syntax | Lexer: TOKEN_SUPER keyword; Checker: validate super only in overriding tricks; Compiler/VM: new OP_SUPER_INVOKE opcode or compile-time parent method resolution |
| INHR-06 | Subtype assignment works: `let a: Animal = Dog(...)` is valid | Checker: new `types_assignable(target, source)` function that checks breed inheritance chain; replace `types_equal` with `types_assignable` in var_decl/assign contexts |
| INHR-07 | Type checker validates extends references existing breed and prevents cycles | Checker: parent resolution in register_breed Pass 1; cycle detection via walk-up with visited set; "did you mean?" via Levenshtein on breed names |
</phase_requirements>

## Standard Stack

This phase is entirely within the existing Pepper compiler/VM codebase (C17). No external libraries needed.

### Core
| Component | File(s) | Purpose | Current State |
|-----------|---------|---------|---------------|
| Lexer | `src/lexer/lexer.c`, `token.h` | Keyword recognition via trie | Needs 3 new tokens: TOKEN_EXTENDS, TOKEN_OVERRIDE, TOKEN_SUPER |
| Parser | `src/parser/parser.c`, `ast.h` | AST node for breed_def | Needs parent_name field on breed_def, override prefix on tricks |
| Checker | `src/checker/checker.c`, `checker.h` | Type checking, breed registration | Needs BreedInfo.parent, types_assignable, override/super validation |
| Compiler | `src/compiler/compiler.c`, `opcode.h` | Bytecode emission | Needs copy-down method emission, OP_SUPER_INVOKE, merged field emission |
| VM | `src/vm/vm.c`, `object.h`, `object.c` | Runtime execution | Needs OP_SUPER_INVOKE handler, ObjClass.superclass pointer |
| Tests | `tests/test_integration.c` + others | Integration + unit tests | Needs breed inheritance test cases |

### No Installation Required
All changes are within the existing C codebase. Build with existing CMake/Ninja pipeline.

## Architecture Patterns

### Recommended Change Map

```
src/
├── lexer/
│   ├── token.h          # Add TOKEN_EXTENDS, TOKEN_OVERRIDE, TOKEN_SUPER
│   ├── token.c          # Add names for new tokens
│   └── lexer.c          # Add keyword trie entries for extends/override/super
├── parser/
│   ├── ast.h            # Extend breed_def union: add parent_name Token
│   │                    # Extend fn_def union: add is_override bool
│   └── parser.c         # parse_breed: handle 'extends' after breed name
│                        # parse_trick: handle 'override' prefix
├── checker/
│   ├── checker.h        # (no changes needed -- PepperType.breed already stores name)
│   └── checker.c        # BreedInfo: add parent pointer
│                        # register_breed: resolve parent, detect cycles, merge fields
│                        # check_breed_def: validate overrides, super usage
│                        # types_assignable: breed subtype check
│                        # check_var_decl/check_assign: use types_assignable
├── compiler/
│   ├── opcode.h         # Add OP_SUPER_INVOKE
│   └── compiler.c       # emit_breed_def: copy-down parent methods
│                        # emit_invoke for super: emit OP_SUPER_INVOKE
│                        # breed_registry: include parent fields in registration
├── vm/
│   ├── object.h         # ObjClass: add ObjClass* superclass pointer
│   ├── object.c         # new_class: initialize superclass=NULL
│   └── vm.c             # OP_CLASS: store superclass pointer
│                        # OP_SUPER_INVOKE: look up method in superclass
└── tests/
    └── test_integration.c  # Inheritance test cases
```

### Pattern 1: Copy-Down Method Tables (Locked Decision from STATE.md)

**What:** When a child breed is compiled, all parent methods are copied into the child's `ObjClass.methods` table. Override methods replace the parent entry. This gives O(1) method dispatch with zero runtime overhead -- `OP_INVOKE` already does `table_get(&instance->klass->methods, name)`.

**When to use:** Always -- this is the locked dispatch mechanism.

**How it works in the compiler:**
```c
// In emit_breed_def, after compiling child's own OP_METHOD entries:
// 1. The VM's OP_CLASS handler creates the ObjClass
// 2. Child's own OP_METHOD calls add methods to child's table
// 3. After all child OP_METHODs, emit OP_INHERIT which copies
//    parent methods that aren't already in child's table

// Alternative (simpler): do copy-down entirely in OP_CLASS or a new
// OP_INHERIT opcode that copies parent->methods into child->methods
// for any key not already present in child.
```

**Key insight:** The copy-down happens at class creation time (when OP_CLASS/OP_INHERIT runs), not at instance creation time. All instances of the child breed share the same ObjClass with the full method table.

### Pattern 2: Super Call via OP_SUPER_INVOKE

**What:** A new opcode `OP_SUPER_INVOKE` that looks up a method in the *superclass's* method table instead of the instance's class's table. The receiver is still the current instance (`paw`).

**Encoding:** `[OP_SUPER_INVOKE][name_constant][arg_count]` -- same format as `OP_INVOKE`.

**How it works:**
```c
// In the VM handler for OP_SUPER_INVOKE:
// 1. Get the method name constant
// 2. Get the receiver (instance) from stack
// 3. Look up the method in instance->klass->superclass->methods (NOT instance->klass->methods)
// 4. Set up call frame with the found closure, receiver as slot[0]
```

**Compiler side:** When compiling `super.method(args)`:
1. Detect that `super` is the object in a NODE_MEMBER that is a call target
2. Emit the receiver (paw/slot 0 -- the current instance)
3. Emit arguments
4. Emit `OP_SUPER_INVOKE` with the method name constant

**Why not compile-time resolution:** We need the actual parent ObjClosure at runtime. The compiler knows the parent *breed name*, but the ObjClosure is created at runtime when OP_CLOSURE runs. Copy-down means the parent's method table has the right closure. OP_SUPER_INVOKE simply indexes into the superclass's table.

### Pattern 3: Subtype Assignment via types_assignable

**What:** A new function `types_assignable(target, source)` that returns true when `source` can be assigned to `target`. For non-breed types, this is identical to `types_equal`. For breed types, it walks up the source breed's parent chain looking for a match with the target breed name.

**Where used:**
- `check_var_decl`: replace `!types_equal(&var_type, &init_type)` with `!types_assignable(&var_type, &init_type)`
- `check_assign`: same replacement for assignment target type checking
- `check_call` (function arguments): same replacement for argument type vs parameter type
- Method invocation argument checking

**What stays as types_equal:**
- Override signature matching (exact match required per locked decision)
- Container element type checks (an `[Animal]` should only accept `[Animal]`, not `[Dog]` -- covariant generics are out of scope)

### Pattern 4: Merged Field Chain for Constructors

**What:** When a child breed inherits from a parent, the child's `ObjClass.field_names` and `ObjClass.field_count` include ALL ancestor fields (parent first, then child). The constructor (`OP_CALL` on a class) already uses `field_names` to map positional arguments to named fields.

**How it works in the checker/compiler:**
```c
// In register_breed (checker Pass 1):
// 1. Resolve parent BreedInfo
// 2. Check no field name conflicts (no shadowing)
// 3. Build merged field arrays: parent fields first, then child fields
// 4. Store in BreedInfo: merged field_types, field_names, field_name_lens, field_count

// In emit_breed_def (compiler):
// 1. Emit OP_CLASS with merged field count and merged field name constants
// 2. breed_registry also gets merged field info for named-arg reordering
```

**Constructor call example:**
```pepper
breed Animal:
    name: str
    age: int

breed Dog extends Animal:
    breed_name: str

let d = Dog(name="Rex", age=3, breed_name="Labrador")
# Compiler reorders to: "Rex", 3, "Labrador" (parent fields first, child fields last)
```

### Pattern 5: OP_INHERIT Opcode for Copy-Down at Runtime

**What:** A new opcode `OP_INHERIT` emitted after child's `OP_CLASS` and before child's `OP_METHOD` entries. It copies parent methods into the child class table. Then child `OP_METHOD` entries overwrite as needed.

**Encoding:** `[OP_INHERIT]` -- no operands. Stack: `[parent_class][child_class]` with child on top.

**VM handler:**
```c
case OP_INHERIT: {
    Value child_val = peek(vm, 0);   // child class (top)
    Value parent_val = peek(vm, 1);  // parent class (below)
    ObjClass* child = AS_CLASS(child_val);
    ObjClass* parent = AS_CLASS(parent_val);

    // Copy all parent methods into child
    for (int i = 0; i < parent->methods.capacity; i++) {
        Entry* entry = &parent->methods.entries[i];
        if (entry->is_occupied && !entry->is_tombstone) {
            // Only copy if child doesn't already have this method
            if (table_get(&child->methods, entry->key, entry->key_length) == NULL) {
                table_set(&child->methods, entry->key, entry->key_length, entry->value);
            }
        }
    }

    child->superclass = parent;

    // Pop parent class, leave child on stack
    // (Actually: need to manage stack carefully -- see compiler emission order)
    break;
}
```

**Alternative (simpler):** Skip OP_INHERIT entirely. Instead, in the compiler's `emit_breed_def`, emit the parent's methods as OP_METHOD calls on the child class *before* the child's own methods. This requires the compiler to look up parent method closures, which is harder since they're compiled as separate functions. The OP_INHERIT approach is cleaner because the parent class object already has its methods populated by the time the child class is being set up.

### Anti-Patterns to Avoid

- **Vtable dispatch at runtime:** The user locked copy-down. Don't add vtable pointer indirection. Copy-down means the method is directly in the child's table.
- **Modifying types_equal for subtyping:** Don't change `types_equal` itself. Create a separate `types_assignable` function. `types_equal` is used for override signature validation where exact match is required.
- **Field shadowing tolerance:** The user explicitly wants a compile error if a child redeclares a parent field. Don't silently shadow.
- **Deep super chains (super.super):** Super refers to direct parent only. Don't implement multi-level super access.
- **Runtime type checks for field access:** Inherited fields are just part of the instance's fields table at construction time. No runtime type dispatch needed for field access.

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| Cycle detection | BFS/DFS graph traversal | Simple walk-up with visited set | Breed hierarchy is a tree (single parent), so cycle detection is O(n) walk-up checking for self |
| "Did you mean?" suggestions | Complex edit distance | Levenshtein distance on breed name list | Small number of breeds; simple O(n*m) comparison is sufficient |
| Method table copying | Manual entry-by-entry copy with custom logic | Iterate parent.methods.entries, call table_set on child | Table API already handles this |
| Subtype checking | Complex type lattice | Walk parent chain comparing breed names | Single inheritance means linear parent chain -- no lattice needed |

**Key insight:** Single inheritance simplifies everything to linear chains. No diamond problem, no method resolution order (MRO), no ambiguity. Every lookup is a simple walk-up.

## Common Pitfalls

### Pitfall 1: Parent Class Must Be Compiled Before Child
**What goes wrong:** If `breed Dog extends Animal:` appears before `breed Animal:` in source, the parent class doesn't exist yet when the compiler tries to set up inheritance.
**Why it happens:** Pepper uses a two-pass approach (Pass 1 registers signatures, Pass 2 checks bodies), but OP_CLASS is emitted in source order.
**How to avoid:** Pass 1 (register_breed) already collects all breed names. The checker validates parent existence in Pass 1. For the compiler, parent breed's OP_CLASS must have run before child's OP_INHERIT. Two options: (a) require parent definition before child in source (simplest), or (b) topologically sort breed definitions before emission (complex). **Recommend option (a)** -- require parent declaration before child, with a clear error message. This matches Python's behavior.
**Warning signs:** Runtime error "undefined variable" for parent class name.

### Pitfall 2: Merged Field Order in Named Argument Reordering
**What goes wrong:** The compiler's `breed_registry` (for named-arg reordering) only knows about the child's own fields, not inherited ones.
**How to avoid:** When registering breed fields in the compiler, include ALL ancestor fields in declaration order (parent first). The `register_breed_fields` function must receive the merged field list.
**Warning signs:** Named argument construction fails or assigns values to wrong fields for child breeds.

### Pitfall 3: Reference Counting for Superclass Pointer
**What goes wrong:** ObjClass stores a pointer to its superclass ObjClass. If the parent class is freed (ref_count hits 0), the child's superclass pointer dangles.
**How to avoid:** When setting `child->superclass = parent`, call `obj_retain((Obj*)parent)`. When freeing a class in obj_free for OBJ_CLASS, release the superclass if non-NULL: `if (klass->superclass) obj_release((Obj*)klass->superclass)`.
**Warning signs:** Use-after-free when calling super methods after parent class goes out of scope.

### Pitfall 4: Copy-Down Must Happen Before Child's Own Methods
**What goes wrong:** If OP_INHERIT runs after child's OP_METHOD calls, parent methods overwrite child overrides.
**How to avoid:** Emission order in compiler: OP_CLASS (child) -> push parent class -> OP_INHERIT -> child's OP_METHOD calls. This way, OP_INHERIT copies parent methods first, then child's OP_METHOD overwrites entries for overridden methods.
**Warning signs:** Child's overriding trick calls the parent version instead.

### Pitfall 5: types_assignable Must Walk the Full Chain
**What goes wrong:** `let a: Animal = GoldenRetriever(...)` fails because types_assignable only checks direct parent, not grandparent.
**How to avoid:** Walk the entire parent chain: `current = source_breed; while (current != NULL) { if matches target, return true; current = current->parent; }`.
**Warning signs:** Multi-level inheritance assignments rejected by type checker.

### Pitfall 6: Super Receiver Must Be Current Instance
**What goes wrong:** `super.speak()` uses wrong receiver, or creates a new instance.
**How to avoid:** OP_SUPER_INVOKE uses the same receiver (paw, slot 0) as the current method. The only difference from OP_INVOKE is which method table is consulted.
**Warning signs:** Super method sees wrong field values or modifies wrong instance.

### Pitfall 7: Override Keyword on New (Non-Override) Methods
**What goes wrong:** User writes `override trick newMethod()` where parent has no `newMethod`. Should be a compile error.
**How to avoid:** In check_breed_def, for each method marked `is_override`, verify that the parent breed (walking up chain) actually has a method with that name.
**Warning signs:** Silent acceptance of spurious override annotations.

### Pitfall 8: Constructor Argument Count Mismatch After Inheritance
**What goes wrong:** `Dog(name="Rex")` fails because Dog actually needs 3 fields (2 from Animal + 1 own) but user only provided 1.
**How to avoid:** The checker's breed construction validation uses `bi->field_count` which must already include inherited fields after merging.
**Warning signs:** Confusing "expects N fields" error where N doesn't match what's visible in the child breed definition.

## Code Examples

### Lexer: Adding New Keywords

```c
// token.h -- add after TOKEN_TRICK:
TOKEN_EXTENDS,          /* breed inheritance: breed Dog extends Animal: */
TOKEN_OVERRIDE,         /* method override marker */
TOKEN_SUPER,            /* parent method call: super.method() */

// lexer.c -- identifier_type trie additions:
// Under 'e' case (already has 'else', 'esniff'):
case 'x': return check_keyword(s, 1, 6, "xtends", TOKEN_EXTENDS);

// Under 'o' case (currently just 'or'):
// Need to add 'override' -- 'o' currently maps directly to check_keyword for "or"
// Must restructure: check word_len > 1, then switch on s->start[1]
case 'o':
    if (word_len > 1) {
        switch (s->start[1]) {
            case 'r': return check_keyword(s, 1, 1, "r", TOKEN_OR);
            case 'v': return check_keyword(s, 1, 7, "verride", TOKEN_OVERRIDE);
        }
    }
    break;

// Under 's' case, add 'super':
case 'u': return check_keyword(s, 1, 4, "uper", TOKEN_SUPER);
```

### Parser: Extended breed_def

```c
// ast.h -- extend breed_def:
struct {
    Token name;
    Token parent_name;      // Token for parent breed name (zero-init if no extends)
    bool has_parent;         // true if 'extends' was present
    ASTNode** members;
    int member_count;
} breed_def;

// ast.h -- extend fn_def (or breed_def members):
// Add is_override flag. Simplest: add to fn_def since tricks are stored as NODE_FN_DEF
struct {
    Token name; ASTNode** params; int param_count;
    ASTNode** defaults; int default_count;
    ASTNode* return_type; ASTNode* body;
    bool is_override;       // true if 'override trick ...'
} fn_def;

// parser.c -- parse_breed:
static ASTNode* parse_breed(Parser* p) {
    consume(p, TOKEN_IDENTIFIER, "expected breed name");
    Token name = p->previous;

    Token parent_name = {0};
    bool has_parent = false;
    if (match(p, TOKEN_EXTENDS)) {
        consume(p, TOKEN_IDENTIFIER, "expected parent breed name after 'extends'");
        parent_name = p->previous;
        has_parent = true;
    }

    consume(p, TOKEN_COLON, "expected ':' after breed name");
    // ... rest of parsing ...

    node->breed_def.parent_name = parent_name;
    node->breed_def.has_parent = has_parent;
}

// parser.c -- handle override prefix in breed body:
while (!check(p, TOKEN_DEDENT) && !check(p, TOKEN_EOF)) {
    bool is_override = false;
    if (match(p, TOKEN_OVERRIDE)) {
        is_override = true;
        if (!check(p, TOKEN_TRICK)) {
            error_at_current(p, "expected 'trick' after 'override'");
        }
    }
    if (match(p, TOKEN_TRICK)) {
        ASTNode* method = parse_trick(p);
        if (method != NULL) {
            method->fn_def.is_override = is_override;
            ARRAY_PUSH(members, ASTNode*, method);
        }
    }
    // ... fields ...
}
```

### Checker: BreedInfo with Parent + Cycle Detection

```c
// Extended BreedInfo:
typedef struct {
    const char* name;
    int name_len;
    PepperType* field_types;    // MERGED: parent fields first, then child fields
    const char** field_names;   // MERGED
    int* field_name_lens;       // MERGED
    int field_count;            // MERGED total
    int own_field_count;        // child's own fields only (for error messages)
    struct BreedInfo* parent;   // NULL if no parent
    // Method info stored in functions table with "BreedName.methodName" keys
} BreedInfo;

// In register_breed, after resolving parent:
if (node->breed_def.has_parent) {
    BreedInfo* parent_bi = table_get(&c->breeds,
        node->breed_def.parent_name.start, node->breed_def.parent_name.length);
    if (parent_bi == NULL) {
        type_error(c, node, "breed '%.*s' extends unknown breed '%.*s'",
                   name.length, name.start,
                   node->breed_def.parent_name.length, node->breed_def.parent_name.start);
        // "did you mean?" -- iterate breed table for Levenshtein matches
    }

    // Cycle detection: walk parent chain looking for self
    BreedInfo* cursor = parent_bi;
    while (cursor != NULL) {
        if (cursor->name_len == name.length &&
            memcmp(cursor->name, name.start, name.length) == 0) {
            type_error(c, node, "inheritance cycle: %.*s -> ... -> %.*s",
                       name.length, name.start, name.length, name.start);
            break;
        }
        cursor = cursor->parent;
    }

    bi->parent = parent_bi;
    // Merge fields: parent fields first, then child's own
}
```

### Checker: types_assignable

```c
// New function -- does NOT replace types_equal:
bool types_assignable(const PepperType* target, const PepperType* source,
                      const Table* breeds) {
    // Non-breed types: must be exactly equal
    if (target->kind != TYPE_BREED || source->kind != TYPE_BREED) {
        return types_equal(target, source);
    }

    // Same breed name: trivially assignable
    if (types_equal(target, source)) return true;

    // Walk source's parent chain looking for target
    BreedInfo* bi = table_get(breeds, source->breed.name, source->breed.name_len);
    if (bi == NULL) return false;

    BreedInfo* cursor = bi->parent;
    while (cursor != NULL) {
        if (cursor->name_len == target->breed.name_len &&
            memcmp(cursor->name, target->breed.name, cursor->name_len) == 0) {
            return true;
        }
        cursor = cursor->parent;
    }
    return false;
}
```

### Compiler: Copy-Down via OP_INHERIT

```c
// In emit_breed_def, after OP_CLASS for the child:
if (node->breed_def.has_parent) {
    // Push parent class onto stack (it's a local variable)
    // The parent breed is a local in the enclosing scope
    int parent_slot = resolve_local(c, &node->breed_def.parent_name);
    if (parent_slot != -1) {
        emit_bytes(c, OP_GET_LOCAL, (uint8_t)parent_slot, line, col);
    } else {
        // Try upvalue or global
        ObjString* parent_str = copy_string(node->breed_def.parent_name.start,
                                             node->breed_def.parent_name.length);
        int idx = chunk_add_constant(current_chunk(c), OBJ_VAL(parent_str));
        emit_bytes(c, OP_GET_GLOBAL, (uint8_t)idx, line, col);
    }
    emit_byte(c, OP_INHERIT, line, col);
}

// Then compile child's own methods as OP_METHOD (which overwrites inherited ones)
```

### Compiler: Super Call Emission

```c
// When compiling super.method(args):
// The callee is NODE_MEMBER with object being NODE_IDENTIFIER "super"
// Detect this in emit_call or emit_invoke:

// 1. Push the receiver (paw = slot 0 of current method)
emit_bytes(c, OP_GET_LOCAL, 0, line, col);  // slot 0 = paw

// 2. Compile arguments
for (int i = 0; i < arg_count; i++) {
    emit_node(c, args[i]);
}

// 3. Emit OP_SUPER_INVOKE
ObjString* method_name = copy_string(...);
int name_idx = chunk_add_constant(current_chunk(c), OBJ_VAL(method_name));
emit_bytes(c, OP_SUPER_INVOKE, (uint8_t)name_idx, line, col);
emit_byte(c, (uint8_t)arg_count, line, col);
```

### VM: OP_SUPER_INVOKE Handler

```c
case OP_SUPER_INVOKE: {
    uint8_t name_idx = READ_BYTE();
    uint8_t arg_count = READ_BYTE();
    Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
    ObjString* method_name = AS_STRING(name_val);

    Value receiver = peek(vm, arg_count);
    if (!IS_INSTANCE(receiver)) {
        runtime_error(vm, "Ruh-roh! 'super' used outside breed method, pup!");
        return INTERPRET_RUNTIME_ERROR;
    }

    ObjInstance* instance = AS_INSTANCE(receiver);
    ObjClass* superclass = instance->klass->superclass;

    if (superclass == NULL) {
        runtime_error(vm, "Ruh-roh! Breed '%s' has no parent breed, pup!",
                      instance->klass->name->chars);
        return INTERPRET_RUNTIME_ERROR;
    }

    ObjClosure* method = (ObjClosure*)table_get(
        &superclass->methods, method_name->chars, method_name->length);

    if (method == NULL) {
        runtime_error(vm, "Ruh-roh! Parent breed has no method '%.*s', pup!",
                      method_name->length, method_name->chars);
        return INTERPRET_RUNTIME_ERROR;
    }

    // Set up call frame -- same as OP_INVOKE but with parent's closure
    ObjFunction* fn = method->function;
    if (arg_count != fn->arity) {
        runtime_error(vm, "Ruh-roh! Method '%.*s' expects %d arguments but got %d, pup!",
                      method_name->length, method_name->chars, fn->arity, arg_count);
        return INTERPRET_RUNTIME_ERROR;
    }

    CallFrame* new_frame = &vm->frames[vm->frame_count++];
    new_frame->closure = method;
    new_frame->chunk = &fn->chunk;
    new_frame->ip = fn->chunk.code;
    new_frame->slots = vm->stack_top - arg_count - 1;  // receiver at slots[0]
    new_frame->fn_name = fn->name ? fn->name->chars : method_name->chars;
    new_frame->source = frame->source;
    new_frame->file_path = frame->file_path;

    frame = new_frame;
    break;
}
```

### VM: ObjClass Superclass Pointer

```c
// object.h -- extend ObjClass:
typedef struct ObjClass {
    Obj obj;
    ObjString* name;
    Table methods;
    ObjString** field_names;
    int field_count;
    struct ObjClass* superclass;  // NULL if no parent
} ObjClass;

// object.c -- new_class:
klass->superclass = NULL;

// object.c -- obj_free for OBJ_CLASS:
case OBJ_CLASS: {
    ObjClass* klass = (ObjClass*)obj;
    if (klass->superclass != NULL) {
        obj_release((Obj*)klass->superclass);
    }
    table_free(&klass->methods);
    if (klass->field_names != NULL) {
        FREE(klass->field_names);
    }
    FREE(klass);
    break;
}
```

## State of the Art

| Old Approach | Current Approach | When Changed | Impact |
|--------------|------------------|--------------|--------|
| No inheritance | Copy-down single inheritance | Phase 12 | Breed methods inherited at class-creation time; zero dispatch overhead |
| types_equal only | types_equal + types_assignable | Phase 12 | Subtype assignment enabled for breed types |
| No override keyword | Explicit override required | Phase 12 | Prevents accidental method hiding; matches modern language best practices |

**Relevant prior art within Pepper:**
- Phase 8 added default parameters -- override tricks with defaults work because the default-filling mechanism already handles method calls via `BreedName.methodName` key
- Phase 11 added `OP_MATRIX_NEW` mode byte pattern -- similar opcode reuse pattern could apply if needed
- The `paw` self-reference mechanism already works correctly for inherited methods (slot 0 in method call frame)

## Open Questions

1. **Parent breed declaration order**
   - What we know: The checker's Pass 1 registers all breeds before Pass 2 checks bodies, so parent existence can be validated. However, the compiler emits OP_CLASS in source order.
   - What's unclear: Should we enforce "parent before child" in source, or topologically sort breed definitions?
   - Recommendation: Enforce source ordering (parent must appear before child). This is the simplest approach and matches Python's behavior. The checker already processes breeds in source order during Pass 1, so this is naturally validated. Emit a clear error: "breed 'Dog' extends 'Animal', but 'Animal' is defined later. Move 'Animal' before 'Dog'."

2. **Super in multi-level chains**
   - What we know: `super` in GoldenRetriever calls Dog's version. If Dog also has a super call, it calls Animal's version. This chain works naturally with OP_SUPER_INVOKE because each class's `superclass` pointer goes one level up.
   - What's unclear: Nothing -- this works out of the box with the design.
   - Recommendation: No special handling needed. Document in tests.

3. **Method lookup for override validation in checker**
   - What we know: Methods are stored in the `functions` table with `BreedName.methodName` keys. To check if a parent has a method, we need to look up `ParentName.methodName`.
   - What's unclear: For deep chains (GoldenRetriever overrides something from Animal, not Dog), do we walk the parent chain?
   - Recommendation: Walk the parent chain in the checker when validating override: for each `override trick`, find the method in the nearest ancestor. Compare signatures. For `super.method()`, validate against direct parent only (per locked decision).

4. **bark() output for inherited breeds**
   - What we know: Currently `bark(dog)` outputs `<Dog instance>`. With inheritance, a Dog is also an Animal.
   - What's unclear: Should the output change? Should it show the actual runtime type?
   - Recommendation: Keep current behavior (`<Dog instance>` for Dog instances, even when held in an `Animal` variable). The `klass` pointer on the instance always points to the actual type. No change needed.

5. **Handling of `super` as identifier vs keyword**
   - What we know: `super` needs to be a keyword token for the parser to recognize `super.method()` calls. But it could clash with user variables named `super`.
   - Recommendation: Make it a keyword (TOKEN_SUPER). This is the standard approach and matches `paw`. Users cannot use `super` as a variable name, which is acceptable.

## Sources

### Primary (HIGH confidence)
- **Pepper codebase** (direct inspection) -- all findings based on reading current source files:
  - `src/lexer/lexer.c`, `token.h` -- keyword trie structure, 87 token types
  - `src/parser/parser.c`, `ast.h` -- breed_def parsing, 53 AST node types
  - `src/checker/checker.c`, `checker.h` -- BreedInfo struct, types_equal, register_breed, check_breed_def
  - `src/compiler/compiler.c`, `opcode.h` -- emit_breed_def, OP_CLASS/OP_METHOD/OP_INVOKE, breed_registry
  - `src/vm/vm.c`, `object.h`, `object.c` -- ObjClass/ObjInstance, OP_CALL breed construction, OP_INVOKE dispatch
- **STATE.md** -- "Copy-down inheritance (clox pattern) for breed method dispatch -- zero runtime dispatch overhead"
- **CONTEXT.md** -- All locked decisions for Phase 12

### Secondary (MEDIUM confidence)
- **clox/Crafting Interpreters** (training data) -- Copy-down inheritance and OP_INHERIT pattern is well-documented in Bob Nystrom's book. Pepper's VM follows the clox pattern closely. The OP_SUPER_INVOKE approach matches clox's Chapter 29.

## Metadata

**Confidence breakdown:**
- Standard stack: HIGH -- this is all internal C code, fully inspected
- Architecture: HIGH -- copy-down is a locked decision from STATE.md, and the existing codebase structure is well understood
- Pitfalls: HIGH -- identified through direct code inspection of all affected components
- Code examples: HIGH -- based on direct reading of existing patterns in the codebase

**Research date:** 2026-02-26
**Valid until:** Indefinite (internal codebase research, no external dependency versions to track)
