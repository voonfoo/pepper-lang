# Phase 3: Type Checker - Research

**Researched:** 2026-02-25
**Domain:** Static type checking, symbol tables, type inference from initializers, error recovery with poison types, in C
**Confidence:** HIGH

## Summary

Phase 3 builds a static type checker that walks the AST produced by Phase 2 and validates all types at compile time. The type checker's core responsibilities are: (1) building a hierarchical symbol table that tracks variable types across nested scopes, (2) inferring types from initializers when annotations are missing, (3) validating operator type compatibility (e.g., `int + int` is valid, `int + str` is not), (4) validating function signatures at call sites (argument count, argument types, return type), and (5) reporting multiple independent type errors in a single compilation using a poison/error type that silently suppresses cascading errors.

The type checker operates as a tree-walking pass over the AST. It does NOT modify the AST -- it reads the AST, builds its own type information structures, and emits errors. The two-pass approach for functions (first collect all function signatures, then type-check bodies) enables forward references and mutual recursion without requiring forward declarations. The symbol table uses a stack of scope frames, where each frame is a hash table mapping variable names to their types. Scope entry pushes a new frame; scope exit pops it. Variable lookup walks from the innermost scope outward.

The type system for Phase 3 is deliberately simple: four primitive types (`int`, `float`, `str`, `bool`), a `void` type for functions with no return value, and a special `error` (poison) type. No generics, no type inference beyond local variable initializers, no implicit coercion. This simplicity means the entire type checker can be implemented in a single `checker.c` / `checker.h` module pair with well-understood patterns.

**Primary recommendation:** Implement a tree-walking type checker in `src/checker/checker.c` that takes a `ParseResult` and produces a `CheckResult` containing a list of type errors. Use a scope stack (array of Table pointers) for the symbol table. Represent types with a simple enum + struct. Use a two-pass approach for functions (collect signatures first, then check bodies). Propagate an `ERROR` poison type to suppress cascading errors.

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions
- Infer variable types from initializer when type annotation is missing (`let x = 5` infers int)
- Explicit type annotations also work (`let x: int = 5`)
- Every variable declaration MUST have an initializer -- `let x: int` with no value is a compile error
- Strict typing with NO implicit coercion -- `let x: float = 5` is a type error, must write `5.0`
- Conditions must be explicit booleans -- `sniff count:` is a type error, must write `sniff count > 0:`
- Literal types: integer literal -> int, float literal -> float, string literal -> str, `good`/`bad` -> bool
- Functional messages, no dog personality yet (Phase 7 adds personality polish)
- Reuse the parser's Rust-style error format: `error: message`, ` --> line N, column C`, source snippet with caret
- Error detail level: "expected vs got" style (e.g., "type error: expected int, got str")
- Poison/error type silently suppresses all downstream errors -- no cascading noise from a single mistake
- Missing return type annotation means void -- function returns nothing
- `fetch value` in a void function is a type error
- Functions with declared return type must return on ALL code paths -- missing return is a compile error
- Bare `fetch` (no value) is valid in void functions for early exit
- `bark()` is a built-in that accepts any type and returns void -- `let y = bark(x)` is a type error
- Variable shadowing allowed in nested scopes (inner `let x` hides outer `x`, can be different type)
- Re-declaration in the SAME scope is a compile error ("variable 'x' already declared in this scope")
- Function forward references allowed -- functions can be called before their definition (two-pass: collect signatures first, then type-check bodies)
- Type checker enforces immutability -- assignment to `let` variable is a compile error, only `mut` variables can be reassigned

### Claude's Discretion
- (None explicitly listed -- all major design decisions were locked in CONTEXT.md)

### Deferred Ideas (OUT OF SCOPE)
None -- discussion stayed within phase scope
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|-----------------|
| COMP-03 | Type checker validates all types at compile time with clear error messages | Tree-walking type checker with PepperType enum, scope-stack symbol table, poison type for error recovery, two-pass function handling, Rust-style error formatting reusing format_parse_error pattern, "expected vs got" error messages |
</phase_requirements>

## Standard Stack

### Core
| Component | Version | Purpose | Why Standard |
|-----------|---------|---------|--------------|
| Tree-walking type checker | N/A (hand-written) | Walk AST nodes, validate types, report errors | Standard approach for single-pass type checkers in compiled languages; each node kind has a corresponding check function |
| Scope-stack symbol table | N/A (hand-written) | Track variable types across nested scopes | Stack of hash tables is the standard textbook approach; O(1) lookup per scope, O(d) lookup for d nesting depth |
| Poison/error type | N/A (design pattern) | Suppress cascading type errors | Standard technique from GCC, Clang, Rust compiler -- once an expression is marked as error type, all operations on it silently produce error type |
| Arena allocator | Existing (Phase 1) | Type checker data allocation | All type checker structures share compilation lifetime; consistent with parser pattern |
| Table (hash table) | Existing (Phase 1) | Symbol table scope frames | Already available in `src/common/table.h` with string key lookup |
| DynArray | Existing (Phase 1) | Error collection, scope stack | ARRAY_PUSH/ARRAY_GET macros for type-safe dynamic arrays |
| Unity test framework | v2.6.1 (Phase 1) | Type checker test suite | Already configured with pepper_add_test CMake helper |

### Supporting
| Component | Version | Purpose | When to Use |
|-----------|---------|---------|-------------|
| format_parse_error() | Existing (Phase 2) | Reference for Rust-style error formatting | Type checker error formatter should produce identical visual format |
| StringBuffer | Existing (Phase 1) | Building error message strings | When composing "expected X, got Y" type error messages |
| token_type_name() | Existing (Phase 1) | Token names in error messages | When reporting operator type mismatches |
| ParseResult | Existing (Phase 2) | Input to type checker | Type checker takes ParseResult.program (the AST root) |

### Alternatives Considered
| Instead of | Could Use | Tradeoff |
|------------|-----------|----------|
| Scope stack (array of Tables) | Single flat table with scope IDs | Scope stack is simpler, matches lexical scoping directly, O(1) push/pop vs. needing to filter by scope ID |
| Simple PepperType enum | Structural type objects with pointers | Enum is sufficient for Phase 3's four primitives + void + error; structural types needed later for arrays/breed but not now |
| Tree-walking pass | Annotating AST nodes in-place | Separate pass keeps AST immutable (parser output unchanged), cleaner separation of concerns; annotation approach would require modifying ast.h |
| Two-pass for functions | Topological sorting of function dependencies | Two-pass is simpler and handles mutual recursion naturally; topological sort adds complexity with no benefit when all signatures are available |

## Architecture Patterns

### Recommended Project Structure
```
src/
├── common/           # Existing infrastructure (arena, array, table, strings, memory)
├── lexer/            # Existing lexer (token.h, token.c, lexer.h, lexer.c)
├── parser/           # Existing parser (ast.h, ast.c, parser.h, parser.c)
└── checker/          # NEW: Type checker
    ├── checker.h     # Public API: CheckResult, TypeErrorInfo, check() function
    └── checker.c     # Type checker implementation: tree walk, symbol table, type validation
```

### Pattern 1: PepperType Representation
**What:** A simple enum representing the Pepper type system, with a struct wrapping it for future extensibility.
**When to use:** Every type checking operation uses this.
**Example:**
```c
typedef enum {
    TYPE_INT,       // int (64-bit signed integer)
    TYPE_FLOAT,     // float (64-bit IEEE 754)
    TYPE_BOOL,      // bool (good/bad)
    TYPE_STR,       // str (immutable string)
    TYPE_VOID,      // void (no value -- functions without return type)
    TYPE_ERROR,     // poison type -- suppresses cascading errors
} PepperTypeKind;

typedef struct {
    PepperTypeKind kind;
} PepperType;

// Predefined type singletons (compare by kind, not pointer)
static const PepperType TYPE_INT_VAL   = { TYPE_INT };
static const PepperType TYPE_FLOAT_VAL = { TYPE_FLOAT };
static const PepperType TYPE_BOOL_VAL  = { TYPE_BOOL };
static const PepperType TYPE_STR_VAL   = { TYPE_STR };
static const PepperType TYPE_VOID_VAL  = { TYPE_VOID };
static const PepperType TYPE_ERROR_VAL = { TYPE_ERROR };

// Human-readable type name for error messages
const char* type_name(PepperTypeKind kind);
// Returns: "int", "float", "bool", "str", "void", "<error>"
```

### Pattern 2: Scope-Stack Symbol Table
**What:** A stack of scope frames. Each frame is a Table mapping variable names to Symbol entries (containing the variable's type and mutability). Entering a new block pushes a frame; leaving pops it.
**When to use:** Variable declarations, variable lookups, function bodies, loop bodies, if branches.
**Example:**
```c
typedef struct {
    PepperType type;       // The variable's type
    bool is_mutable;       // true for 'mut', false for 'let'
    int decl_line;         // Where it was declared (for error messages)
    int decl_column;
} Symbol;

typedef struct {
    Table* scopes;     // Array of Table (stack)
    int scope_count;   // Current depth
    int scope_capacity;
} SymbolTable;

// Push a new scope (entering block/function)
void symtable_push_scope(SymbolTable* st);

// Pop the top scope (leaving block/function)
void symtable_pop_scope(SymbolTable* st);

// Define a variable in the CURRENT (top) scope
// Returns false if variable already exists in current scope
bool symtable_define(SymbolTable* st, const char* name, int name_len, Symbol symbol);

// Lookup a variable, searching from innermost scope outward
// Returns NULL if not found in any scope
Symbol* symtable_lookup(SymbolTable* st, const char* name, int name_len);

// Check if variable exists in the CURRENT scope only (for re-declaration check)
bool symtable_exists_in_current(SymbolTable* st, const char* name, int name_len);
```

### Pattern 3: Function Signature Registry
**What:** A separate Table that stores function signatures (name -> parameter types, return type). Populated in Pass 1 before type-checking bodies in Pass 2.
**When to use:** Function definitions (Pass 1 to register, Pass 2 to check body), function calls (to validate arguments).
**Example:**
```c
typedef struct {
    const char* name;
    int name_len;
    PepperType* param_types;   // Arena-allocated array of parameter types
    int param_count;
    PepperType return_type;
    int decl_line;
    int decl_column;
} FunctionSignature;

// Pass 1: Walk all top-level statements, register function signatures
// Pass 2: Walk all statements again, type-check function bodies and all expressions
```

### Pattern 4: Type Checker State
**What:** The main type checker struct that holds all state during checking.
**When to use:** Initialized once per check() call, passed to all check_* functions.
**Example:**
```c
typedef struct {
    ASTNode* program;           // The AST root from ParseResult
    const char* source;         // Original source (for error formatting)
    Arena* arena;               // For allocating type checker data
    SymbolTable symbols;        // Scope-stack symbol table
    Table functions;            // Function signature registry
    DynArray errors;            // DynArray of TypeErrorInfo
    int error_count;
    bool had_error;
    PepperType current_fn_return; // Return type of function being checked (TYPE_VOID at top-level)
    bool in_function;           // Whether we're inside a function body
} Checker;
```

### Pattern 5: Tree-Walking Check Functions
**What:** One `check_*` function per AST node kind, returning the PepperType of the expression (or TYPE_VOID for statements). Follows the Visitor pattern adapted for C with a switch dispatch.
**When to use:** Core of the type checker.
**Example:**
```c
// Main dispatch -- returns the type of the expression/statement
static PepperType check_node(Checker* c, ASTNode* node) {
    if (node == NULL) return TYPE_ERROR_VAL;

    switch (node->type) {
        case NODE_PROGRAM:         return check_program(c, node);
        case NODE_LITERAL:         return check_literal(c, node);
        case NODE_IDENTIFIER:      return check_identifier(c, node);
        case NODE_UNARY:           return check_unary(c, node);
        case NODE_BINARY:          return check_binary(c, node);
        case NODE_CALL:            return check_call(c, node);
        case NODE_LET_DECL:
        case NODE_MUT_DECL:        return check_var_decl(c, node);
        case NODE_ASSIGN:          return check_assign(c, node);
        case NODE_IF:              return check_if(c, node);
        case NODE_LOOP_RANGE:      return check_loop_range(c, node);
        case NODE_LOOP_WHILE:      return check_loop_while(c, node);
        case NODE_RETURN:          return check_return(c, node);
        case NODE_FN_DEF:          return check_fn_def(c, node);
        case NODE_BLOCK:           return check_block(c, node);
        case NODE_EXPRESSION_STMT: return check_node(c, node->expr_stmt.expr);
        case NODE_BREAK:
        case NODE_CONTINUE:        return TYPE_VOID_VAL;
        // ...
        default:                   return TYPE_ERROR_VAL;
    }
}
```

### Pattern 6: Poison Type Propagation
**What:** When any operand of an expression has TYPE_ERROR, the result is TYPE_ERROR with NO additional error message. This prevents cascading errors from a single root mistake.
**When to use:** Every binary/unary operator check, every function call argument check.
**Example:**
```c
static PepperType check_binary(Checker* c, ASTNode* node) {
    PepperType left_type = check_node(c, node->binary.left);
    PepperType right_type = check_node(c, node->binary.right);

    // Poison propagation: if either side is error, silently propagate
    if (left_type.kind == TYPE_ERROR || right_type.kind == TYPE_ERROR) {
        return TYPE_ERROR_VAL;
    }

    // Now validate the actual operation
    TokenType op = node->binary.op;
    switch (op) {
        case TOKEN_PLUS:
        case TOKEN_MINUS:
        case TOKEN_STAR:
        case TOKEN_SLASH:
        case TOKEN_PERCENT:
            // Arithmetic: both must be same numeric type
            if (left_type.kind == TYPE_INT && right_type.kind == TYPE_INT)
                return TYPE_INT_VAL;
            if (left_type.kind == TYPE_FLOAT && right_type.kind == TYPE_FLOAT)
                return TYPE_FLOAT_VAL;
            // String concatenation with +
            if (op == TOKEN_PLUS && left_type.kind == TYPE_STR && right_type.kind == TYPE_STR)
                return TYPE_STR_VAL;
            // Type mismatch
            type_error(c, node, "type error: operator '%s' not supported for %s and %s",
                       token_type_name(op), type_name(left_type.kind), type_name(right_type.kind));
            return TYPE_ERROR_VAL;
        // ... comparisons return TYPE_BOOL, etc.
    }
}
```

### Pattern 7: Two-Pass Function Handling
**What:** Pass 1 iterates all top-level statements, registering function signatures (name, parameter types, return type) into the function registry. Pass 2 walks the full AST and type-checks everything, including function bodies. This enables calling functions before their definition.
**When to use:** The check_program function.
**Example:**
```c
static PepperType check_program(Checker* c, ASTNode* node) {
    // Pass 1: Collect all function signatures
    for (int i = 0; i < node->program.stmt_count; i++) {
        ASTNode* stmt = node->program.stmts[i];
        if (stmt->type == NODE_FN_DEF) {
            register_function_signature(c, stmt);
        }
    }

    // Register built-in: bark() accepts any type, returns void
    register_builtin_bark(c);

    // Pass 2: Type-check all statements (including function bodies)
    for (int i = 0; i < node->program.stmt_count; i++) {
        check_node(c, node->program.stmts[i]);
    }

    return TYPE_VOID_VAL;
}
```

### Pattern 8: CheckResult Public API
**What:** The type checker's public API mirrors the parser's ParseResult pattern -- a single function that takes the AST and returns a result struct with errors.
**When to use:** Called from the main compilation pipeline.
**Example:**
```c
typedef struct {
    const char* message;   // "type error: expected int, got str"
    int line;
    int column;
} TypeErrorInfo;

typedef struct {
    bool had_error;         // true if any type errors found
    int error_count;        // number of type errors
    TypeErrorInfo* errors;  // arena-allocated array of errors
} CheckResult;

// Public API: type-check a parsed program
CheckResult check(ASTNode* program, const char* source, Arena* arena);

// Format a type error into Rust-style diagnostic string
// Reuses the same visual format as format_parse_error
int format_type_error(const TypeErrorInfo* error, const char* source,
                      char* buf, int buf_size);
```

### Anti-Patterns to Avoid
- **Modifying AST nodes during type checking:** The type checker should NOT add type annotations to AST nodes. It reads the AST and produces errors. If type information is needed later (Phase 4 bytecode generation), it should be stored in a separate data structure (e.g., a type map keyed by node pointer or node ID).
- **Reporting errors on poison-typed expressions:** If an operand is TYPE_ERROR, the operation result must be TYPE_ERROR with NO new error. This is the entire point of poison types.
- **Single flat symbol table:** Without scope nesting, shadowing and block-local variables fail. The symbol table MUST be hierarchical (stack of scopes).
- **Checking function bodies during signature collection (Pass 1):** Pass 1 must ONLY collect signatures. If you try to check bodies in Pass 1, forward-referenced functions are not yet registered and produce false "undefined function" errors.
- **Using pointer equality for type comparison:** Types should be compared by their `kind` enum value, not by pointer identity. This is because PepperType values may be stack-allocated or arena-allocated in different places.

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| Hash table for symbol scopes | Custom hash map | Existing Table from `src/common/table.h` | Already tested, handles collisions, tombstone deletion, string key lookup |
| Dynamic error list | Custom linked list | Existing DynArray with ARRAY_PUSH | Type-safe macros, automatic growth, consistent with parser error collection |
| Error message formatting | Custom sprintf chain | Existing format_parse_error pattern + StringBuffer | Identical visual format as parser errors, dynamic string building |
| Memory management | Manual malloc/free per Symbol | Existing Arena allocator | All type checker data shares compilation lifetime |
| Type name strings | Manual switch-case every time | Single type_name() utility function | Called from every error message; one function, one place to maintain |

**Key insight:** Phase 1 and Phase 2 built substantial infrastructure. The type checker should reuse Table for scope frames, DynArray for error collection, Arena for all allocations, StringBuffer for error messages, and the Rust-style error format. The type checker adds only type-checking logic on top of existing patterns.

## Common Pitfalls

### Pitfall 1: Forgetting Poison Propagation in One Operator
**What goes wrong:** Most binary operators correctly propagate TYPE_ERROR, but one operator (e.g., `%` or `..`) was missed. That one operator produces a "type mismatch" error even when an operand is already in error state, causing a cascade of confusing errors.
**Why it happens:** Each operator handler is written separately, and it is easy to forget the poison check in one of them.
**How to avoid:** Extract the poison check into the top of `check_binary` and `check_unary` BEFORE the operator-specific switch. A single check handles all operators uniformly.
**Warning signs:** Multiple error messages for a single typo; errors on lines that look correct; "expected int, got <error>" in error messages.

### Pitfall 2: Scope Stack Off-by-One on Function Bodies
**What goes wrong:** Function parameters are not visible inside the function body, or they leak into the outer scope after the function ends.
**Why it happens:** The scope push happens at the wrong time -- either after parameters are defined (so parameters are in the outer scope) or the pop happens before the body is fully checked.
**How to avoid:** Push a new scope BEFORE defining function parameters. Pop the scope AFTER checking the entire function body. Sequence: push scope -> define params -> check body -> pop scope.
**Warning signs:** "undefined variable" errors for function parameters inside the function; parameters visible at module scope after function definition.

### Pitfall 3: Type Annotation Resolution Mismatch
**What goes wrong:** The type checker does not correctly resolve `NODE_TYPE_ANNOTATION` tokens to PepperType values, especially for array types or user-defined types.
**Why it happens:** The parser stores type annotations as AST nodes with a Token containing the type name text. The type checker must match this text to its internal type representation.
**How to avoid:** Implement a clear `resolve_type_annotation(ASTNode* type_ann)` function that maps token text ("int", "float", "str", "bool") to PepperTypeKind values. For Phase 3, only these four types plus void are valid. Any other type name is an error ("unknown type 'X'").
**Warning signs:** "unknown type 'int'" errors; type annotations accepted by parser but rejected by type checker.

### Pitfall 4: Missing Return Path Analysis Complexity
**What goes wrong:** The "all code paths must return" check is too simplistic (e.g., only checks if the last statement is `fetch`) and misses paths through `sniff`/`esniff`/`else` branches.
**Why it happens:** Return path analysis requires checking that every possible execution path through the function ends with a return statement.
**How to avoid:** Implement a recursive `all_paths_return(ASTNode* block)` function. A block returns if its last statement is a `fetch`, or if it contains an `if/esniff/else` where ALL branches return (including the else branch -- if there is no else branch, the if does NOT satisfy the requirement). Keep this function focused and well-tested.
**Warning signs:** Functions that obviously miss returns compiling without error; false positives on functions where all if-branches return.

### Pitfall 5: bark() Type Checking Edge Cases
**What goes wrong:** `bark()` is treated as a regular function, but it has special semantics (accepts ANY type, returns void). Treating it like a normal function requires a special-case in the function registry or call checker.
**Why it happens:** bark is parsed as TOKEN_BARK which acts as an identifier in expression context. The type checker needs to recognize it specially.
**How to avoid:** Register `bark` as a built-in function in the function registry during initialization with a special flag (e.g., `is_variadic` or `accepts_any`). When checking a call to bark, validate that exactly one argument is provided, and return TYPE_VOID. Assigning bark's result to a variable is a type error.
**Warning signs:** "undefined function 'bark'" errors; bark accepting wrong argument count; `let x = bark(5)` not producing a type error.

### Pitfall 6: Loop Variable Scoping for loop-range
**What goes wrong:** The loop variable `i` in `loop i in 1..n:` is not properly scoped -- it either leaks into the enclosing scope or is not available inside the loop body.
**Why it happens:** The loop variable needs to be defined in the loop body's scope, but the body scope may not exist yet when the variable is being processed.
**How to avoid:** When checking a loop-range: push a new scope, define the loop variable as an immutable `int` in that scope, then check the loop body within that scope, then pop. The loop variable is NOT a `mut` variable -- `i = 10` inside a range loop is a compile error.
**Warning signs:** Loop variable accessible after the loop ends; "undefined variable 'i'" inside loop body; assignment to loop variable succeeding.

### Pitfall 7: Table Value Storage for Symbol Entries
**What goes wrong:** The existing `Table` stores `void*` values. Storing a `Symbol` struct (which is larger than a pointer) requires careful handling -- you cannot cast a `Symbol` to `void*` directly.
**Why it happens:** The Table was designed for pointer-sized values. A Symbol struct contains a PepperType, bool, and two ints.
**How to avoid:** Arena-allocate each Symbol and store the `Symbol*` pointer in the Table. This works naturally with `void*` storage and arena lifetime management. Alternative: use a separate DynArray of Symbols and store the index as a cast-to-pointer integer in the Table.
**Warning signs:** Crashes on symbol lookup; corrupted type information; works on some platforms but not others due to alignment issues.

## Code Examples

Verified patterns adapted from compiler implementation literature and the existing Pepper codebase:

### Type Resolution from Annotation
```c
// Resolve a NODE_TYPE_ANNOTATION to a PepperType
static PepperType resolve_type(Checker* c, ASTNode* type_ann) {
    if (type_ann == NULL) return TYPE_VOID_VAL;  // No annotation = void (for functions)

    Token name = type_ann->type_ann.name;
    if (name.length == 3 && memcmp(name.start, "int", 3) == 0)   return TYPE_INT_VAL;
    if (name.length == 5 && memcmp(name.start, "float", 5) == 0) return TYPE_FLOAT_VAL;
    if (name.length == 3 && memcmp(name.start, "str", 3) == 0)   return TYPE_STR_VAL;
    if (name.length == 4 && memcmp(name.start, "bool", 4) == 0)  return TYPE_BOOL_VAL;

    type_error(c, type_ann, "unknown type '%.*s'", name.length, name.start);
    return TYPE_ERROR_VAL;
}
```

### Variable Declaration Checking
```c
static PepperType check_var_decl(Checker* c, ASTNode* node) {
    Token name = node->var_decl.name;

    // Every variable MUST have an initializer
    if (node->var_decl.initializer == NULL) {
        type_error(c, node, "variable '%.*s' must have an initializer",
                   name.length, name.start);
        return TYPE_ERROR_VAL;
    }

    // Check the initializer expression
    PepperType init_type = check_node(c, node->var_decl.initializer);

    // Determine the variable's type
    PepperType var_type;
    if (node->var_decl.type_ann != NULL) {
        // Explicit type annotation -- initializer must match exactly
        var_type = resolve_type(c, node->var_decl.type_ann);
        if (var_type.kind != TYPE_ERROR && init_type.kind != TYPE_ERROR &&
            var_type.kind != init_type.kind) {
            type_error(c, node, "type error: expected %s, got %s",
                       type_name(var_type.kind), type_name(init_type.kind));
            return TYPE_ERROR_VAL;
        }
    } else {
        // No annotation -- infer from initializer
        var_type = init_type;
    }

    // Check for re-declaration in current scope
    if (symtable_exists_in_current(&c->symbols, name.start, name.length)) {
        type_error(c, node, "variable '%.*s' already declared in this scope",
                   name.length, name.start);
        return TYPE_ERROR_VAL;
    }

    // Define in symbol table
    Symbol* sym = arena_new(c->arena, Symbol, 1);
    sym->type = var_type;
    sym->is_mutable = node->var_decl.is_mutable;
    sym->decl_line = node->line;
    sym->decl_column = node->column;
    symtable_define(&c->symbols, name.start, name.length, *sym);

    return TYPE_VOID_VAL;
}
```

### Assignment Checking (Immutability Enforcement)
```c
static PepperType check_assign(Checker* c, ASTNode* node) {
    // The target must be an identifier (for Phase 3)
    if (node->assign.target->type != NODE_IDENTIFIER) {
        type_error(c, node, "invalid assignment target");
        return TYPE_ERROR_VAL;
    }

    Token name = node->assign.target->identifier.name;
    Symbol* sym = symtable_lookup(&c->symbols, name.start, name.length);

    if (sym == NULL) {
        type_error(c, node, "undefined variable '%.*s'", name.length, name.start);
        return TYPE_ERROR_VAL;
    }

    // Enforce immutability: let variables cannot be reassigned
    if (!sym->is_mutable) {
        type_error(c, node, "cannot assign to immutable variable '%.*s'",
                   name.length, name.start);
        return TYPE_ERROR_VAL;
    }

    // Check the assigned value's type matches the variable's type
    PepperType value_type = check_node(c, node->assign.value);
    if (value_type.kind != TYPE_ERROR && sym->type.kind != TYPE_ERROR &&
        value_type.kind != sym->type.kind) {
        type_error(c, node, "type error: expected %s, got %s",
                   type_name(sym->type.kind), type_name(value_type.kind));
    }

    return TYPE_VOID_VAL;
}
```

### Function Call Checking
```c
static PepperType check_call(Checker* c, ASTNode* node) {
    // Get function name from callee
    if (node->call.callee->type != NODE_IDENTIFIER) {
        type_error(c, node, "expression is not callable");
        return TYPE_ERROR_VAL;
    }

    Token fn_name = node->call.callee->identifier.name;
    FunctionSignature* sig = lookup_function(c, fn_name.start, fn_name.length);

    if (sig == NULL) {
        type_error(c, node, "undefined function '%.*s'", fn_name.length, fn_name.start);
        return TYPE_ERROR_VAL;
    }

    // Check argument count
    if (node->call.arg_count != sig->param_count) {
        type_error(c, node, "'%.*s' expects %d argument(s), got %d",
                   fn_name.length, fn_name.start,
                   sig->param_count, node->call.arg_count);
        return TYPE_ERROR_VAL;
    }

    // Check each argument type
    bool any_error = false;
    for (int i = 0; i < node->call.arg_count; i++) {
        PepperType arg_type = check_node(c, node->call.args[i]);
        if (arg_type.kind == TYPE_ERROR) {
            any_error = true;
            continue;  // Don't report additional errors for poisoned args
        }
        if (sig->param_types[i].kind != TYPE_ERROR &&
            arg_type.kind != sig->param_types[i].kind) {
            type_error(c, node->call.args[i],
                       "argument %d of '%.*s': expected %s, got %s",
                       i + 1, fn_name.length, fn_name.start,
                       type_name(sig->param_types[i].kind),
                       type_name(arg_type.kind));
            any_error = true;
        }
    }

    if (any_error) return TYPE_ERROR_VAL;
    return sig->return_type;
}
```

### All-Paths-Return Analysis
```c
// Returns true if all execution paths through this node end with a return
static bool all_paths_return(ASTNode* node) {
    if (node == NULL) return false;

    switch (node->type) {
        case NODE_RETURN:
            return true;

        case NODE_BLOCK: {
            // A block returns if its last statement returns
            if (node->block.stmt_count == 0) return false;
            return all_paths_return(node->block.stmts[node->block.stmt_count - 1]);
        }

        case NODE_IF: {
            // An if/esniff/else returns ONLY if:
            // 1. There IS an else branch
            // 2. The then branch returns
            // 3. ALL esniff branches return
            // 4. The else branch returns
            if (node->if_stmt.else_block == NULL) return false;
            if (!all_paths_return(node->if_stmt.then_block)) return false;
            for (int i = 0; i < node->if_stmt.esniff_count; i++) {
                if (!all_paths_return(node->if_stmt.esniff_blocks[i])) return false;
            }
            return all_paths_return(node->if_stmt.else_block);
        }

        default:
            return false;
    }
}
```

### Error Reporting Utility
```c
static void type_error(Checker* c, ASTNode* node, const char* fmt, ...) {
    c->had_error = true;
    c->error_count++;

    // Format message into arena-allocated string
    char buf[256];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    // Copy message to arena for stable storage
    int len = (int)strlen(buf);
    char* msg = arena_alloc(c->arena, len + 1, 1);
    memcpy(msg, buf, len + 1);

    TypeErrorInfo err;
    err.message = msg;
    err.line = node->line;
    err.column = node->column;
    ARRAY_PUSH(c->errors, TypeErrorInfo, err);
}
```

## Operator Type Rules

Summary of type-checking rules for all operators (derived from CONTEXT.md decisions and REQUIREMENTS.md):

### Arithmetic Operators (+, -, *, /, %)
| Left | Right | Result | Notes |
|------|-------|--------|-------|
| int | int | int | All arithmetic operators |
| float | float | float | All arithmetic operators |
| str | str | str | Only `+` (concatenation); `-`, `*`, `/`, `%` on str is a type error |
| int | float | ERROR | No implicit coercion -- must write explicit literals |
| any other combination | - | ERROR | Type mismatch |

### Comparison Operators (==, !=, <, >, <=, >=)
| Left | Right | Result | Notes |
|------|-------|--------|-------|
| int | int | bool | All comparison operators |
| float | float | bool | All comparison operators |
| str | str | bool | Only `==`, `!=`; `<`, `>`, `<=`, `>=` on str is a type error for Phase 3 |
| bool | bool | bool | Only `==`, `!=`; ordering on bool is a type error |
| mismatched types | - | ERROR | Cannot compare int to str, etc. |

### Logical Operators (and, or, not)
| Operand(s) | Result | Notes |
|------------|--------|-------|
| bool (and/or) bool | bool | Both operands must be bool |
| not bool | bool | Operand must be bool |
| non-bool operand | ERROR | `not 5` is a type error; `5 and 3` is a type error |

### Range Operator (..)
| Left | Right | Result | Notes |
|------|-------|--------|-------|
| int | int | range (int..int) | Only valid in loop context for Phase 3 |

### Unary Minus (-)
| Operand | Result | Notes |
|---------|--------|-------|
| int | int | Numeric negation |
| float | float | Numeric negation |
| any other | ERROR | Cannot negate str, bool, etc. |

## State of the Art

| Old Approach | Current Approach | When Changed | Impact |
|--------------|------------------|--------------|--------|
| Type check during parsing (single pass) | Separate type checking pass over AST | Standard practice in modern compilers | Clean separation; AST remains parser-only concern; type checker can do multiple passes |
| Single error then stop | Error recovery with poison types | GCC/Clang/Rust compiler practices | Users see all independent type errors at once, dramatically improving the edit-compile-fix cycle |
| Flat symbol table with manual scope tracking | Scope-stack (stack of hash tables) | Standard textbook approach | Automatic scope management, correct shadowing, clean push/pop semantics |
| Type annotations required everywhere | Type inference from initializers | Mainstream since Kotlin/Swift/Rust | `let x = 5` is sufficient; explicit annotations optional but supported |

**Deprecated/outdated:**
- Single-error-stop: Stopping at the first type error was common in early compilers but is now considered poor UX. Modern compilers always try to report multiple errors.

## Open Questions

1. **How to handle `void` expressions in statement context**
   - What we know: `bark(x)` returns void. Writing `bark(x)` as an expression statement is fine (it is a statement-level call). But `let y = bark(x)` should be a type error.
   - What's unclear: Whether to check this in `check_var_decl` (initializer type is void -> error) or in `check_call` (special-case bark).
   - Recommendation: Check in `check_var_decl` -- if the initializer's type is `TYPE_VOID`, report "cannot use void expression as value". This is more general and handles any void-returning function, not just bark.

2. **Return type checking at top-level scope**
   - What we know: `fetch` (return) outside a function should be an error.
   - What's unclear: Whether to detect this in the type checker or consider it a syntax error caught by the parser.
   - Recommendation: Handle in the type checker using the `in_function` flag. When `check_return` is called and `c->in_function` is false, report "cannot use 'fetch' outside of a function".

3. **Breed type checking depth**
   - What we know: `breed` definitions are parsed. Phase 3 focuses on primitive types, functions, and scope.
   - What's unclear: How deeply to type-check breed definitions in Phase 3 vs. deferring to Phase 6.
   - Recommendation: In Phase 3, validate breed member declarations (type annotations, initializers) as normal variable declarations. Do NOT implement method dispatch, field access type-checking, or breed instantiation. Those are Phase 6 concerns. For Phase 3, a breed body is just a block of let/mut/fn declarations to validate.

4. **f-string expression type checking**
   - What we know: F-strings contain embedded expressions. The parser produces a NODE_FSTRING with alternating literal and expression parts.
   - What's unclear: Whether f-string expressions need type-checking in Phase 3 or defer to Phase 6 (when f-strings become functional).
   - Recommendation: Type-check the embedded expressions in Phase 3 -- they are valid expressions that reference variables in scope and should be validated. Each interpolated expression can be any type (it will be converted to string at runtime). The f-string overall has type `str`.

## Sources

### Primary (HIGH confidence)
- Existing codebase: `src/parser/ast.h` (ASTNode definitions), `src/parser/parser.h` (ParseResult), `src/common/table.h` (hash table for symbol table scopes), `src/common/arena.h` (arena allocator), `src/common/array.h` (DynArray) -- all directly inspected
- Existing codebase: `src/parser/parser.c` (format_parse_error, error recovery patterns, two-pass precedent) -- directly inspected
- Existing codebase: `tests/test_parser_integration.c` (test patterns, Unity framework usage) -- directly inspected
- [Crafting Interpreters - Resolving and Binding](https://craftinginterpreters.com/resolving-and-binding.html) - Scope stack pattern, variable resolution across nested scopes, environment chain
- [Crafting Interpreters - Local Variables](https://craftinginterpreters.com/local-variables.html) - Stack-based local variable tracking, scope depth

### Secondary (MEDIUM confidence)
- Engineering a Compiler (Cooper & Torczon), Chapter 4 - Type checking algorithms, attribute grammar evaluation, type equivalence
- Compiler design textbook patterns for poison/error type propagation - well-established technique used in GCC, Clang, and Rust compiler

### Tertiary (LOW confidence)
- None -- all findings verified against existing codebase or well-established compiler construction literature

## Metadata

**Confidence breakdown:**
- Standard stack: HIGH - All infrastructure exists from Phases 1-2; type checking is a well-understood compiler phase with minimal ambiguity
- Architecture: HIGH - Tree-walking type checker with scope-stack symbol table is the standard textbook approach; every decision is supported by existing codebase patterns (arena allocation, Table-based hash maps, DynArray error collection, Rust-style error formatting)
- Pitfalls: HIGH - Identified from direct codebase analysis (Table stores void*, arena lifetime management, format_parse_error pattern) and standard compiler construction knowledge (poison propagation, scope push/pop ordering, all-paths-return analysis)

**Research date:** 2026-02-25
**Valid until:** 2026-03-25 (stable domain -- type checking techniques are well-established and do not change)
