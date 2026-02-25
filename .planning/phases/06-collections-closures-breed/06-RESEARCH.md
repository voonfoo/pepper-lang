# Phase 6: Collections, Closures & Breed - Research

**Researched:** 2026-02-25
**Domain:** Arrays, string operations, f-string interpolation, closures with upvalue capture, and breed (struct-like) types for a stack-based bytecode VM (C17)
**Confidence:** HIGH

## Summary

Phase 6 transforms Pepper from a toy language into one capable of expressing real programs. It adds five major features: (1) homogeneous typed arrays with push/pop/length/indexing, (2) string methods (length, indexing, slicing, contains, split, join, concatenation), (3) f-string interpolation compiled to concatenation chains, (4) closures that capture outer variables by reference via upvalue tracking, and (5) breed types with named fields, methods, and `paw` self-reference. Each feature touches all pipeline stages -- lexer (minimal changes), parser (already handles most AST nodes), type checker (major expansion from simple PepperType to compound types), compiler (new opcodes and emission patterns), and VM (new object types and runtime dispatch).

The parser already produces AST nodes for arrays (`NODE_ARRAY_LITERAL`), f-strings (`NODE_FSTRING`), indexing (`NODE_INDEX`), member access (`NODE_MEMBER`), and breed definitions (`NODE_BREED_DEF`). The lexer already tokenizes f-strings as `TOKEN_FSTRING`. The type checker currently passes these through with `TYPE_VOID_VAL` placeholders. The compiler's `emit_node` dispatch has a default error case for unhandled nodes. This means the parsing layer is mostly ready -- the heavy lifting is in the checker, compiler, and VM.

The most architecturally significant addition is closures (upvalue tracking), which requires the well-known clox ObjClosure + ObjUpvalue pattern: each closure wraps an ObjFunction with an upvalue array; upvalues start as pointers to stack slots ("open") and get "closed over" (heap-copied) when the enclosing scope exits. This is the standard pattern used by Lua, clox, and similar VMs. The breed type requires a new ObjInstance with a field table and method dispatch, plus the `paw` implicit parameter (analogous to `self`/`this`). Arrays require a new ObjArray with a DynArray of Values and runtime type tagging.

**Primary recommendation:** Implement in dependency order: (1) f-strings (no new types needed, just compilation of existing AST), (2) string operations (methods on existing ObjString), (3) arrays (new ObjArray + type checker expansion for `[T]` types), (4) closures (ObjClosure + ObjUpvalue, modifies function compilation and VM call dispatch), (5) breeds (ObjClass + ObjInstance + method dispatch). Each builds on the previous, with closures being the most complex single feature.

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions
- **Array behavior:** Mutable in-place (push/pop modify directly), homogeneous typed (all elements same type, declared at creation e.g. `[int]`), runtime error on out-of-bounds with clear error message and line number, no mixed-type arrays
- **Breed design:** Named argument construction (e.g. `Dog(name: "Rex", age: 3)`), all fields public (no access modifiers in v1), `paw` keyword for self-reference in methods (e.g. `paw.name`, `paw.age`), `paw` is an implicit parameter not declared in method signature
- **Closure semantics:** Capture by reference (closures see and can mutate outer variables), full mutation (read AND write captured variables), arrow syntax for function types `(int, int) -> int`, anonymous closures supported (lambda expressions)
- **String operations:** Immutable strings (all operations return new strings), method syntax (`name.length()`, `name.contains("dog")`, `name.split(",")`) , any expression allowed in f-string interpolation (`f"{x + 1}"`, `f"{dog.name.length()}"`)
- **UTF-8 aware indexing:** `name[0]` returns the first Unicode codepoint (correct, Python-like)

### Claude's Discretion
- Empty array creation syntax (type annotation required vs constructor syntax)
- Anonymous closure / lambda syntax design
- String slicing syntax
- Exact set of built-in string methods beyond the required ones (length, indexing, slicing, contains, split, join, concatenation)
- How method dispatch works on built-in types (strings, arrays) at the VM level
- Breed method definition syntax details beyond `paw` keyword

### Deferred Ideas (OUT OF SCOPE)
None -- discussion stayed within phase scope
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|-----------------|
| FUNC-04 | Closures that capture variables from enclosing scope via upvalue tracking | ObjClosure wraps ObjFunction + upvalue array; ObjUpvalue tracks open (stack pointer) and closed (heap-copied) state; compiler resolves upvalues during nested function compilation; VM replaces OP_CALL on ObjFunction with OP_CLOSURE creation + OP_CALL on ObjClosure |
| DATA-01 | Dynamic arrays with typed elements (`[int]`), indexing, push, pop, length | New ObjArray object type with DynArray of Values + element type tag; OP_ARRAY_NEW, OP_INDEX_GET, OP_INDEX_SET opcodes; built-in methods via OP_INVOKE or special-cased method dispatch; type checker expanded for `[T]` compound types |
| DATA-02 | String operations: length, indexing, slicing, contains, split, join, concatenation | Method dispatch on ObjString via NODE_MEMBER + NODE_CALL pattern; built-in method lookup table for strings; UTF-8 codepoint iteration for indexing/slicing; new ObjString-returning opcodes or VM-level method dispatch |
| DATA-03 | `breed` definitions with named fields, methods, and instantiation | ObjClass holds field names + method table; ObjInstance holds ObjClass pointer + field value table; `paw` binds to instance in method scope; named-argument construction at call site; type checker registers breed types and validates field access |
| IO-03 | String interpolation with f-string syntax (e.g., `bark(f"Found {count} bones")`) | Parser already produces NODE_FSTRING with parts; compiler emits value_to_string conversion + string concatenation chain; type checker already validates f-string part expressions; needs OP_TO_STRING or VM-level stringify instruction |
</phase_requirements>

## Standard Stack

### Core
| Library | Version | Purpose | Why Standard |
|---------|---------|---------|--------------|
| C17 (project codebase) | C17 | All implementation | Existing project language; zero external dependencies |
| Unity test framework | (vendored) | Unit and integration testing | Already used for all 16 existing test files |
| CMake + Ninja | 3.20+ | Build system | Already configured in CMakeLists.txt |

### Supporting
No new libraries needed. Phase 6 is entirely internal compiler/VM/checker work within the existing codebase. All data structures (DynArray, Table, StringBuffer, Arena) needed for arrays, string operations, and breed field tables already exist.

### Alternatives Considered
| Instead of | Could Use | Tradeoff |
|------------|-----------|----------|
| Upvalue-based closures (clox pattern) | Flat closure conversion (lambda lifting) | Upvalues are simpler to implement incrementally and handle mutation naturally; lambda lifting requires whole-program transformation |
| ObjClass + ObjInstance (two objects) | Single ObjStruct (fields-only, no methods) | Two-object design cleanly separates type metadata (methods, field names) from instance data (field values); needed for method dispatch |
| Built-in method dispatch via name matching | Generic vtable dispatch | Name matching is simpler for v1 with a small set of built-in methods on strings/arrays; vtable can be added in v2 for user-defined interfaces |
| UTF-8 codepoint indexing (Python-like) | Byte indexing (Rust-like) | User decision: Python-like indexing. Requires codepoint iteration but is more intuitive. Performance cost acceptable for v1 |

## Architecture Patterns

### Recommended Project Structure
No new source files strictly required, but recommended additions for organizational clarity:
```
src/
├── vm/
│   ├── object.h/c     # Add OBJ_CLOSURE, OBJ_UPVALUE, OBJ_ARRAY, OBJ_CLASS, OBJ_INSTANCE
│   ├── value.h/c       # Add print/equality for new object types
│   └── vm.c            # Add OP_CLOSURE, OP_CLOSE_UPVALUE, OP_GET_UPVALUE, OP_SET_UPVALUE,
│                        #   OP_ARRAY_NEW, OP_INDEX_GET, OP_INDEX_SET, OP_TO_STRING,
│                        #   OP_CLASS, OP_GET_PROPERTY, OP_SET_PROPERTY, OP_METHOD, OP_INVOKE
├── compiler/
│   ├── opcode.h         # Add new opcodes listed above
│   ├── compiler.h/c     # Add upvalue resolution, closure emission, array/breed/method emission
│   └── chunk.h/c        # No changes needed
├── checker/
│   └── checker.h/c      # Expand PepperType to compound types (array-of, breed), add method
│                         #   resolution, breed type registry, closure type checking
├── parser/
│   └── parser.c         # Minor additions: member call (method) pattern, lambda syntax
├── lexer/
│   └── lexer.c/token.h  # Add TOKEN_ARROW (->), TOKEN_PAW, TOKEN_TRICK if needed as keywords
└── debug/
    └── debug.c          # Add disassembly for new opcodes
```

### Pattern 1: Upvalue-Based Closures (clox Pattern)
**What:** Each closure wraps a function with an array of upvalue pointers. Upvalues start "open" (pointing to stack slots) and get "closed" (heap-copied) when the enclosing scope exits.
**When to use:** For FUNC-04 (closures capturing outer variables)
**Example:**
```c
// New object types
typedef struct ObjUpvalue ObjUpvalue;
struct ObjUpvalue {
    Obj obj;
    Value* location;     // Points to stack slot (open) or &closed (closed)
    Value closed;        // Heap-stored value after closing
    ObjUpvalue* next;    // Linked list for open upvalues (VM tracks these)
};

typedef struct {
    Obj obj;
    ObjFunction* function;
    ObjUpvalue** upvalues;   // Array of upvalue pointers
    int upvalue_count;
} ObjClosure;

// Compiler tracks upvalues per function
typedef struct {
    uint8_t index;    // Local slot (in enclosing) or upvalue index (in enclosing's enclosing)
    bool is_local;    // true = captured from immediately enclosing scope
} Upvalue;

// In Compiler struct, add:
Upvalue upvalues[256];
int upvalue_count;

// Resolution: when a variable is not found in locals, walk enclosing compilers
static int resolve_upvalue(Compiler* c, Token* name) {
    if (c->enclosing == NULL) return -1;

    // Check if it's a local in the immediately enclosing compiler
    int local = resolve_local(c->enclosing, name);
    if (local != -1) {
        c->enclosing->locals[local].is_captured = true;  // Mark for closing
        return add_upvalue(c, (uint8_t)local, true);
    }

    // Check if it's an upvalue in the enclosing compiler (transitive capture)
    int upvalue = resolve_upvalue(c->enclosing, name);
    if (upvalue != -1) {
        return add_upvalue(c, (uint8_t)upvalue, false);
    }

    return -1;
}
```

### Pattern 2: ObjArray with Runtime Type Tag
**What:** Heap-allocated array object storing homogeneous typed values in a DynArray, with an element type tag for runtime enforcement.
**When to use:** For DATA-01 (typed arrays)
**Example:**
```c
typedef struct {
    Obj obj;
    PepperTypeKind element_type;  // TYPE_INT, TYPE_STR, etc.
    DynArray elements;            // DynArray of Value
} ObjArray;

ObjArray* new_array(PepperTypeKind elem_type);

// VM: OP_ARRAY_NEW [count] -- pop count values, create array
// VM: OP_INDEX_GET -- pop index, pop array, push array[index]
// VM: OP_INDEX_SET -- pop value, pop index, pop array, array[index] = value, push value

// Bounds checking in VM:
case OP_INDEX_GET: {
    Value index_val = pop(vm);
    Value array_val = pop(vm);
    if (!IS_ARRAY(array_val)) { runtime_error(vm, "..."); ... }
    ObjArray* arr = AS_ARRAY(array_val);
    if (!IS_INT(index_val)) { runtime_error(vm, "..."); ... }
    int64_t idx = AS_INT(index_val);
    if (idx < 0 || idx >= arr->elements.count) {
        runtime_error(vm, "Ruh-roh! Array index %lld out of bounds (length %d)", idx, arr->elements.count);
        return INTERPRET_RUNTIME_ERROR;
    }
    push(vm, ARRAY_GET(arr->elements, Value, (int)idx));
    break;
}
```

### Pattern 3: Method Dispatch on Built-in Types (Strings, Arrays)
**What:** When the compiler sees `obj.method(args)`, it emits OP_INVOKE which combines property lookup + call in one step. For built-in types (strings, arrays), the VM dispatches to C functions by method name.
**When to use:** For DATA-02 (string operations) and DATA-01 (array methods)
**Example:**
```c
// OP_INVOKE: [opcode][method_name_constant][arg_count]
// VM pops receiver + args, dispatches based on receiver type

case OP_INVOKE: {
    ObjString* method_name = AS_STRING(READ_CONSTANT_VAL());
    uint8_t arg_count = READ_BYTE();
    Value receiver = peek(vm, arg_count);

    if (IS_STRING(receiver)) {
        return invoke_string_method(vm, method_name, arg_count);
    } else if (IS_ARRAY(receiver)) {
        return invoke_array_method(vm, method_name, arg_count);
    } else if (IS_INSTANCE(receiver)) {
        return invoke_instance_method(vm, method_name, arg_count);
    }
    runtime_error(vm, "Type has no methods, pup!");
    return INTERPRET_RUNTIME_ERROR;
}

// String method implementations:
static InterpretResult invoke_string_method(VM* vm, ObjString* name, uint8_t arg_count) {
    Value receiver = peek(vm, arg_count);
    ObjString* str = AS_STRING(receiver);

    if (memcmp(name->chars, "length", 6) == 0 && name->length == 6) {
        // UTF-8 codepoint count
        if (arg_count != 0) { runtime_error(vm, "..."); ... }
        // Pop receiver, push length
        pop(vm); // receiver already peeked
        // Actually: adjust stack -- receiver is below args
        vm->stack_top -= arg_count + 1; // pop receiver + args
        int cp_count = utf8_codepoint_count(str->chars, str->length);
        push(vm, INT_VAL(cp_count));
        return INTERPRET_OK; // special: return OK to signal "handled, continue loop"
    }
    // ... contains, split, join, etc.
}
```

### Pattern 4: Breed (ObjClass + ObjInstance)
**What:** ObjClass stores the breed's name, field names, and method closures. ObjInstance stores a pointer to its class and a Table mapping field names to Values. Construction uses named arguments.
**When to use:** For DATA-03 (breed types)
**Example:**
```c
typedef struct {
    Obj obj;
    ObjString* name;           // Breed name
    Table methods;             // Method name -> ObjClosure*
    ObjString** field_names;   // Ordered field names (for construction)
    int field_count;
} ObjClass;

typedef struct {
    Obj obj;
    ObjClass* klass;           // Pointer to the breed definition
    Table fields;              // Field name -> Value
} ObjInstance;

// Construction: breed Dog: name: str, age: int
// Call: Dog(name: "Rex", age: 3)
//
// Compiler emits: OP_CLASS (pushes ObjClass), then method definitions via OP_METHOD.
// When ObjClass is called, VM creates ObjInstance, initializes fields from named args.
//
// Method calls: dog.greet() -> OP_INVOKE dispatches to ObjInstance, looks up method
// in klass->methods, creates bound method with paw = instance.
```

### Pattern 5: F-String Compilation
**What:** The parser already produces NODE_FSTRING with alternating literal/expression parts. The compiler converts each non-string part to a string (OP_TO_STRING), then concatenates all parts with OP_ADD.
**When to use:** For IO-03 (f-string interpolation)
**Example:**
```c
static void emit_fstring(Compiler* c, ASTNode* node) {
    int line = node->line, col = node->column;

    if (node->fstring.part_count == 0) {
        // Empty f-string -> push empty string
        emit_constant(c, OBJ_VAL(copy_string("", 0)), line, col);
        return;
    }

    for (int i = 0; i < node->fstring.part_count; i++) {
        ASTNode* part = node->fstring.parts[i];
        emit_node(c, part);

        // If this part is not a string literal, convert to string
        if (part->type != NODE_LITERAL ||
            part->literal.value.type != TOKEN_STRING) {
            emit_byte(c, OP_TO_STRING, line, col);
        }

        // Concatenate with previous part (if not the first)
        if (i > 0) {
            emit_byte(c, OP_ADD, line, col);  // string + string concatenation
        }
    }
}

// VM: OP_TO_STRING converts top-of-stack to string
case OP_TO_STRING: {
    Value val = peek(vm, 0);
    if (IS_STRING(val)) break;  // Already a string, no-op
    StringBuffer buf;
    string_buffer_init(&buf);
    value_to_string(val, &buf);
    const char* cstr = string_buffer_to_cstr(&buf);
    pop(vm);
    ObjString* str = copy_string(cstr, buf.count);
    push(vm, OBJ_VAL(str));
    string_buffer_free(&buf);
    break;
}
```

### Pattern 6: Compound Type System Expansion
**What:** The checker's PepperType must expand from a simple enum to support array-of-T, function types, and breed types. This is the biggest checker change.
**When to use:** For type checking arrays, closures, and breeds
**Example:**
```c
// Expanded type representation
typedef enum {
    TYPE_INT, TYPE_FLOAT, TYPE_BOOL, TYPE_STR, TYPE_VOID, TYPE_ERROR,
    TYPE_ARRAY,      // Array type: element_type specifies inner type
    TYPE_FUNCTION,   // Function type: param_types + return_type
    TYPE_BREED,      // Breed type: name identifies the breed
} PepperTypeKind;

typedef struct PepperType PepperType;
struct PepperType {
    PepperTypeKind kind;
    union {
        struct { PepperType* element_type; } array;          // For TYPE_ARRAY
        struct {
            PepperType* param_types;
            int param_count;
            PepperType* return_type;
        } function;                                          // For TYPE_FUNCTION
        struct { const char* name; int name_len; } breed;    // For TYPE_BREED
    };
};

// Note: PepperType becomes a pointer-based type since it's now recursive.
// Arena-allocate all PepperType instances. The predefined constants
// (TYPE_INT_VAL etc.) can remain as stack-allocated values for simple types
// but must be accessed through pointers for compound types.
```

### Anti-Patterns to Avoid
- **Adding all new opcodes at once:** Each feature (f-strings, arrays, closures, breeds) should be added incrementally with tests at each step. Adding 15 opcodes at once makes debugging impossible.
- **Skipping the type checker for new features:** Every new construct must be type-checked before compilation. Compiling unchecked NODE_INDEX or NODE_MEMBER leads to subtle runtime crashes.
- **Using global variables for upvalue state:** The VM must track open upvalues per-VM (not global), using a linked list threaded through ObjUpvalue->next. Global state breaks if multiple VMs exist (e.g., tests).
- **Heap-allocating ObjUpvalue at capture time:** Upvalues must be allocated when the closure is created, but they point to stack slots. The "closing" (heap copy) happens when the enclosing scope exits, not when the closure is created. Getting this order wrong causes dangling pointers.
- **Naively treating breed construction as a regular function call:** Breed construction uses named arguments (`Dog(name: "Rex", age: 3)`), which differs from positional function arguments. The compiler needs to validate argument names and reorder values to match field declaration order.

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| UTF-8 codepoint iteration | Custom byte-walking loop | Well-tested utf8_decode function (small inline helper) | UTF-8 edge cases (multi-byte sequences, BMP vs supplementary) are subtle; a tested decode function avoids off-by-one errors |
| String method dispatch table | Long if/else chain comparing names | Table (hash map) mapping method name to C function pointer | Already have Table infrastructure; hash lookup is O(1) vs O(n) string comparisons |
| Dynamic array for ObjArray elements | New custom array type | Existing DynArray with Value elements | DynArray already handles growth, push, get, and free -- just use it with Value elements |
| Field name tracking for breeds | Manual array management | Existing arena + DynArray for ordered field names, Table for fast lookup | Both data structures already exist and are proven |

**Key insight:** The existing infrastructure (DynArray, Table, Arena, StringBuffer, Obj system with ref counting, intern table) provides most of the building blocks. The new work is primarily wiring these together with new object types and opcodes.

## Common Pitfalls

### Pitfall 1: Upvalue Closing Order
**What goes wrong:** Closures reference stack slots that have been popped. The captured variable's value is garbage or a different variable's value.
**Why it happens:** When a scope exits (end_scope emits OP_POP), if a local was captured by a closure, it must be "closed" (copied to the heap) before popping. If OP_POP runs before OP_CLOSE_UPVALUE, the stack slot is gone.
**How to avoid:** In end_scope, instead of emitting OP_POP for captured locals, emit OP_CLOSE_UPVALUE. The VM's OP_CLOSE_UPVALUE handler copies the stack value to the ObjUpvalue's `closed` field and updates the `location` pointer. Track `is_captured` on each Local in the compiler.
**Warning signs:** Closures return stale/wrong values. Works in simple cases, breaks when closure outlives the scope.

### Pitfall 2: Type System Expansion Breaking Existing Code
**What goes wrong:** Changing PepperType from a simple `{kind}` struct to a compound union-based type breaks all existing comparison code that uses `.kind` directly.
**Why it happens:** The predefined constants (TYPE_INT_VAL etc.) are `static const` in the header. Adding a union member changes the struct layout. All existing `type.kind == TYPE_INT` comparisons would still work, but the struct size changes and any code that copies PepperType by value may behave differently.
**How to avoid:** Keep the simple types working as-is. Only add the union for new type kinds (TYPE_ARRAY, TYPE_FUNCTION, TYPE_BREED). Use pointer-based PepperType* for compound types while keeping value-based for simple types. Alternatively, use a two-level design: PepperType has a `kind` and an optional `extra` pointer for compound type data.
**Warning signs:** Segfaults in existing checker tests. Unexpected type mismatches in previously-working programs.

### Pitfall 3: Method Calls vs Function Calls Ambiguity
**What goes wrong:** `arr.push(5)` is parsed as member access (NODE_MEMBER) + call (NODE_CALL). The compiler must recognize this pattern and emit OP_INVOKE (combined property lookup + call), not separate OP_GET_PROPERTY + OP_CALL.
**Why it happens:** The Pratt parser handles `.` as an infix operator producing NODE_MEMBER, and `(` as an infix operator producing NODE_CALL. `arr.push(5)` becomes `CALL(MEMBER(arr, "push"), [5])`. The compiler sees NODE_CALL whose callee is NODE_MEMBER.
**How to avoid:** In emit_call, check if the callee is NODE_MEMBER. If so, emit OP_INVOKE (receiver, method name, arg count) instead of the normal callee-push + OP_CALL sequence. This is the standard clox "invoke optimization."
**Warning signs:** Method calls crash because the compiler tries to push a "method" value that doesn't exist on the stack.

### Pitfall 4: String Literal Parts in F-strings Have No Surrounding Quotes
**What goes wrong:** F-string literal parts are raw text segments from inside the f-string (e.g., "Found " from `f"Found {count} bones"`). The existing emit_literal for TOKEN_STRING strips surrounding quotes (`val.start + 1, val.length - 2`). F-string literal parts don't have surrounding quotes.
**Why it happens:** The parser creates f-string literal parts with TOKEN_STRING type but pointing into the f-string content (no surrounding quotes). The compiler's emit_literal assumes all TOKEN_STRING values have quotes.
**How to avoid:** In the f-string compilation path, handle literal parts specially -- don't route through emit_literal. Instead, directly create ObjString from the raw chars/length without quote stripping. Or introduce a distinct token type for f-string text segments.
**Warning signs:** Missing first/last character in f-string literal output. Empty strings where text was expected.

### Pitfall 5: Named Argument Construction for Breeds
**What goes wrong:** Breed construction uses named arguments (`Dog(name: "Rex", age: 3)`) which must be matched to field declaration order, not call-site order. If the user writes `Dog(age: 3, name: "Rex")`, the fields must still be stored correctly.
**Why it happens:** Regular function calls use positional arguments. Breed construction needs name-based argument mapping, which the parser/compiler don't currently support.
**How to avoid:** Two options: (1) The parser recognizes `Name(key: value, ...)` as a special breed construction call and produces a distinct AST node (e.g., NODE_BREED_INIT), or (2) the compiler detects when a call target is a breed (by checking the callee type) and reorders arguments by name. Option 1 is cleaner.
**Warning signs:** Field values are swapped or misassigned when arguments are provided in non-declaration order.

### Pitfall 6: Reference Counting for New Object Types
**What goes wrong:** New object types (ObjArray, ObjClosure, ObjUpvalue, ObjClass, ObjInstance) are heap-allocated but never freed, causing memory leaks. Or they are freed while still referenced, causing use-after-free.
**Why it happens:** The current object system uses ref counting (obj_retain/obj_release) and a global linked list. New object types must be properly integrated into both.
**How to avoid:** Every `ALLOC(ObjXxx, 1)` must register the object in the global linked list (set obj.next = objects, objects = &obj). The obj_free function must handle all new OBJ_* types. For ObjArray, freeing must also release contained values. For ObjInstance, freeing must release field values. For ObjClosure, freeing must release upvalues.
**Warning signs:** ASan reports use-after-free or memory leaks. Crashes on VM shutdown.

### Pitfall 7: UTF-8 Codepoint Indexing Performance
**What goes wrong:** `name[i]` requires walking the string from the start to find the i-th codepoint, which is O(n). Repeated indexing in a loop becomes O(n^2).
**Why it happens:** UTF-8 is a variable-width encoding. There's no O(1) way to find the i-th codepoint without pre-built index tables.
**How to avoid:** For v1, accept O(n) indexing -- it matches Python's behavior and is acceptable for typical string lengths. Document this limitation. If performance becomes an issue later, can add codepoint offset caching.
**Warning signs:** Slow string processing in loops. Not a correctness issue, only performance.

## Code Examples

### New Opcodes Needed
```c
// In opcode.h, add:
typedef enum {
    // ... existing opcodes ...

    /* Closures */
    OP_CLOSURE,          /* Create closure: [opcode][constant_idx][upvalue_count x (is_local, index)] */
    OP_GET_UPVALUE,      /* Get captured variable: [opcode][upvalue_slot] */
    OP_SET_UPVALUE,      /* Set captured variable: [opcode][upvalue_slot] */
    OP_CLOSE_UPVALUE,    /* Close upvalue (heap-copy stack value): no operands */

    /* Arrays */
    OP_ARRAY_NEW,        /* Create array from N stack values: [opcode][count] */
    OP_INDEX_GET,        /* array[index]: pop index, pop array, push element */
    OP_INDEX_SET,        /* array[index] = value: pop value, pop index, peek array */

    /* String conversion */
    OP_TO_STRING,        /* Convert top of stack to string representation */

    /* Object property access */
    OP_GET_PROPERTY,     /* Get field: [opcode][name_constant] */
    OP_SET_PROPERTY,     /* Set field: [opcode][name_constant] */

    /* Method calls */
    OP_INVOKE,           /* Combined get+call: [opcode][name_constant][arg_count] */
    OP_METHOD,           /* Bind method to class: [opcode][name_constant] */

    /* Classes/Breeds */
    OP_CLASS,            /* Create class object: [opcode][name_constant] */
} OpCode;
```

### New Object Types
```c
// In object.h, add to ObjType enum:
typedef enum {
    OBJ_STRING,
    OBJ_FUNCTION,
    OBJ_CLOSURE,      // NEW
    OBJ_UPVALUE,      // NEW
    OBJ_ARRAY,        // NEW
    OBJ_CLASS,        // NEW
    OBJ_INSTANCE,     // NEW
} ObjType;

// ObjUpvalue
typedef struct ObjUpvalue {
    Obj obj;
    Value* location;         // Stack slot (open) or &closed (closed)
    Value closed;            // Heap copy after closing
    struct ObjUpvalue* next; // VM's open upvalue linked list
} ObjUpvalue;

// ObjClosure
typedef struct {
    Obj obj;
    ObjFunction* function;
    ObjUpvalue** upvalues;
    int upvalue_count;
} ObjClosure;

// ObjArray
typedef struct {
    Obj obj;
    PepperTypeKind element_type;
    DynArray elements;       // DynArray of Value
} ObjArray;

// ObjClass
typedef struct {
    Obj obj;
    ObjString* name;
    Table methods;           // Method name -> ObjClosure*
    ObjString** field_names; // Ordered array of field name strings
    int field_count;
} ObjClass;

// ObjInstance
typedef struct {
    Obj obj;
    ObjClass* klass;
    Table fields;            // Field name -> Value
} ObjInstance;
```

### Upvalue Resolution in Compiler
```c
// Add to Local struct:
typedef struct {
    Token name;
    int depth;
    bool is_mutable;
    bool is_captured;    // NEW: true if captured by a closure
} Local;

// Add to Compiler struct:
typedef struct {
    uint8_t index;
    bool is_local;
} CompilerUpvalue;

struct Compiler {
    // ... existing fields ...
    CompilerUpvalue upvalues[256];
    int upvalue_count;
};

// Resolve variable: check locals first, then upvalues
static void emit_identifier(Compiler* c, ASTNode* node) {
    Token name = node->identifier.name;
    int slot = resolve_local(c, &name);
    if (slot != -1) {
        emit_bytes(c, OP_GET_LOCAL, (uint8_t)slot, ...);
        return;
    }

    int upvalue = resolve_upvalue(c, &name);
    if (upvalue != -1) {
        emit_bytes(c, OP_GET_UPVALUE, (uint8_t)upvalue, ...);
        return;
    }

    // Error: undefined variable
    c->had_error = true;
    fprintf(stderr, "error: undefined variable '%.*s' at line %d\n", ...);
}
```

### UTF-8 Codepoint Helpers
```c
// Decode one UTF-8 codepoint. Returns number of bytes consumed (1-4).
static int utf8_decode(const char* s, int len, uint32_t* codepoint) {
    if (len <= 0) return 0;
    uint8_t c = (uint8_t)s[0];
    if (c < 0x80) {
        *codepoint = c;
        return 1;
    } else if ((c & 0xE0) == 0xC0 && len >= 2) {
        *codepoint = ((c & 0x1F) << 6) | (s[1] & 0x3F);
        return 2;
    } else if ((c & 0xF0) == 0xE0 && len >= 3) {
        *codepoint = ((c & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F);
        return 3;
    } else if ((c & 0xF8) == 0xF0 && len >= 4) {
        *codepoint = ((c & 0x07) << 18) | ((s[1] & 0x3F) << 12) |
                     ((s[2] & 0x3F) << 6) | (s[3] & 0x3F);
        return 4;
    }
    *codepoint = 0xFFFD; // Replacement character
    return 1;
}

// Count UTF-8 codepoints in a string.
static int utf8_codepoint_count(const char* s, int byte_len) {
    int count = 0;
    int i = 0;
    while (i < byte_len) {
        uint32_t cp;
        i += utf8_decode(s + i, byte_len - i, &cp);
        count++;
    }
    return count;
}

// Find byte offset of the nth codepoint (0-based).
static int utf8_offset_of(const char* s, int byte_len, int codepoint_index) {
    int offset = 0;
    for (int i = 0; i < codepoint_index && offset < byte_len; i++) {
        uint32_t cp;
        offset += utf8_decode(s + offset, byte_len - offset, &cp);
    }
    return offset;
}
```

### VM Method Dispatch on Strings
```c
// String method dispatch helper
static bool invoke_string_method(VM* vm, ObjString* str,
                                  const char* method_name, int method_len,
                                  int arg_count) {
    // length() -> int
    if (method_len == 6 && memcmp(method_name, "length", 6) == 0) {
        if (arg_count != 0) {
            runtime_error(vm, "length() takes no arguments, pup!");
            return false;
        }
        int count = utf8_codepoint_count(str->chars, str->length);
        // Replace receiver with result
        vm->stack_top -= 1;  // pop receiver
        push(vm, INT_VAL(count));
        return true;
    }

    // contains(substr) -> bool
    if (method_len == 8 && memcmp(method_name, "contains", 8) == 0) {
        if (arg_count != 1) { ... }
        Value arg = pop(vm);  // pop argument
        if (!IS_STRING(arg)) { ... }
        ObjString* substr = AS_STRING(arg);
        bool found = strstr(str->chars, substr->chars) != NULL;
        pop(vm);  // pop receiver
        push(vm, BOOL_VAL(found));
        return true;
    }

    // split(delimiter) -> [str]
    // join(delimiter) -- on arrays, not strings
    // ... similar for other methods
}
```

## State of the Art

| Old Approach | Current Approach | When Changed | Impact |
|--------------|------------------|--------------|--------|
| Functions as ObjFunction (not closures) | ObjClosure wrapping ObjFunction + upvalues | Phase 6 | OP_CALL must now accept ObjClosure (not ObjFunction); all existing function values become closures with 0 upvalues |
| Simple PepperType enum | Compound PepperType with array/function/breed kinds | Phase 6 | Type checker must handle recursive type structures; predefined constants still work for simple types |
| Only scalar values on stack | Array/instance object references on stack | Phase 6 | VM stack holds OBJ_VAL pointers to heap objects; pass-by-reference semantics for mutable arrays |
| bark() only built-in | bark() + string/array methods as built-in dispatch | Phase 6 | Method invocation pattern (OP_INVOKE) is new alongside the existing OP_BARK special case |

**Key transition:** After Phase 6, all user-defined functions are wrapped in ObjClosure (even if they capture nothing). This simplifies the VM: OP_CALL always expects an ObjClosure, never a raw ObjFunction. Functions that capture no variables simply have an empty upvalue array. This is the standard clox approach and avoids special-casing in the VM dispatch.

## Open Questions

1. **Anonymous closure / lambda syntax**
   - What we know: User wants anonymous closures supported. Arrow syntax `(int, int) -> int` is for type annotations.
   - What's unclear: What syntax to use for lambda expressions. Options: `|x, y| x + y` (Rust-like), `fn(x: int, y: int) -> int: x + y` (Python-lambda-ish), or `(x: int, y: int) -> x + y` (arrow function).
   - Recommendation: Use `fn(x: int, y: int) -> int: x + y` for consistency with existing fn syntax. The `fn` keyword without a name signals an anonymous function. This is closest to Pepper's existing style and avoids adding new punctuation. Single-expression body (after `:`) returns the expression value implicitly.

2. **Empty array creation syntax**
   - What we know: Arrays are homogeneous typed. User needs to create empty arrays.
   - What's unclear: `let nums: [int] = []` (type annotation required) vs `let nums = [int]()` (constructor syntax) vs something else.
   - Recommendation: Use `let nums: [int] = []` -- the type annotation on the variable provides the element type. An empty `[]` literal is inferred from context. This is the simplest approach and consistent with the existing `let x: int = 5` pattern.

3. **String slicing syntax**
   - What we know: User wants string slicing. Method syntax decided.
   - What's unclear: `name.slice(start, end)` vs `name[start..end]` (range-in-brackets) vs `name.substr(start, length)`.
   - Recommendation: Use `name.slice(start, end)` as a method -- consistent with the decision that all string operations use method syntax. `start` and `end` are codepoint indices (0-based, exclusive end), matching Python's `str[start:end]` semantics.

4. **How to handle `paw` keyword**
   - What we know: `paw` is the self-reference in breed methods. It's implicit (not declared).
   - What's unclear: Should `paw` be a new keyword token (TOKEN_PAW) or handled as a special identifier?
   - Recommendation: Add TOKEN_PAW as a keyword in the lexer. This prevents users from using `paw` as a variable name (which would be confusing in breed contexts) and makes parsing cleaner. In breed method compilation, `paw` resolves to slot 0 (where the instance is stored, similar to how clox puts `this` in slot 0).

5. **Breed method syntax: `trick` keyword or `fn`?**
   - What we know: CONTEXT.md shows `trick greet() -> str` for breed methods. This suggests `trick` as the method keyword.
   - What's unclear: Is `trick` confirmed as a method keyword, or should `fn` be reused?
   - Recommendation: The CONTEXT.md example uses `trick`, which fits the dog theme. Add TOKEN_TRICK as a keyword. Breed methods use `trick method_name(params) -> return_type:` while standalone functions use `fn`. This clearly distinguishes methods from functions.

6. **OP_INVOKE vs separate OP_GET_PROPERTY + OP_CALL for methods**
   - What we know: clox uses OP_INVOKE as an optimization that combines property lookup + call.
   - What's unclear: Whether to implement OP_INVOKE from the start or use the simpler two-instruction approach first.
   - Recommendation: Implement OP_INVOKE from the start. The two-instruction approach requires "bound methods" (ObjBoundMethod) as intermediate values, adding complexity. OP_INVOKE is actually simpler for Pepper because built-in methods (string/array) don't have first-class method values anyway.

## Sources

### Primary (HIGH confidence)
- Existing Pepper codebase (all source files in `src/`) -- direct code analysis of every .c and .h file
- Phase 5 implementation decisions from STATE.md -- verified against actual code
- CONTEXT.md (06-CONTEXT.md) -- user decisions for Phase 6
- REQUIREMENTS.md -- requirement definitions for FUNC-04, DATA-01, DATA-02, DATA-03, IO-03

### Secondary (MEDIUM confidence)
- clox (Crafting Interpreters by Robert Nystrom) -- standard reference for upvalue-based closures, ObjClosure/ObjUpvalue pattern, OP_INVOKE optimization. The Pepper VM already follows clox architecture (CallFrame, tagged union values, Obj* linked list, per-function chunks).
- Lua 5.x source -- upvalue implementation reference. Lua's upvalue design is the origin of the pattern clox uses. Confirmed by widespread use in language implementation literature.
- CPython -- reference for UTF-8 codepoint semantics of string indexing. Python's `str[i]` returns the i-th codepoint, which is the user's requested behavior.

### Tertiary (LOW confidence)
- None. All findings based on direct codebase analysis and well-established language implementation patterns.

## Metadata

**Confidence breakdown:**
- Standard stack: HIGH - No new libraries; all work in existing C codebase with existing data structures
- Architecture: HIGH - Direct analysis of all 17 source files; patterns well-established from clox/Lua
- Pitfalls: HIGH - Identified from actual code analysis (f-string literal quote stripping, PepperType expansion, upvalue closing order, method call dispatch pattern)

**Research date:** 2026-02-25
**Valid until:** 2026-03-25 (stable -- no external dependency changes)
