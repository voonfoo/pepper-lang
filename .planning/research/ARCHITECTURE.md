# Architecture Research: v1.2 REPL Completeness

**Domain:** Compiled programming language REPL with persistent state (Pepper v1.2)
**Researched:** 2026-02-26
**Confidence:** HIGH

## Executive Summary

Pepper's REPL currently has three fundamental gaps: (1) the type checker is entirely skipped because its state is not preserved across inputs, (2) the compiler's state (breed registry, function defaults registry) is rebuilt from scratch each input, and (3) variables defined in one input are not accessible in the next because the VM resets its stack between calls to `vm_interpret()`.

The architecture challenge is that each REPL input goes through a fresh parse, fresh check, fresh compile cycle -- but the *results* of those phases need to accumulate. The VM already solves this partially (its `globals` table and object linked list persist), but the checker and compiler do not persist anything. Meanwhile, the compiler uses locals (stack slots) rather than globals for ALL top-level variables, which means variables literally vanish when `vm_interpret()` resets the stack.

The solution requires changes at three levels:

1. **Checker state persistence:** Create a `CheckerState` struct that lives across REPL inputs, accumulating the symbol table (global scope), function signature table, and breed info table. Each new input's check starts with this accumulated state as its global scope.

2. **Compiler state persistence:** The breed registry and function defaults registry are already module-level statics -- they just get freed at the end of each `compile()` call. Stop freeing them in REPL mode so they accumulate across inputs. Additionally, the compiler must emit `OP_DEFINE_GLOBAL` / `OP_SET_GLOBAL` for top-level declarations in REPL mode instead of treating them as locals.

3. **VM globals for REPL top-level:** Add `OP_DEFINE_GLOBAL` and `OP_SET_GLOBAL` opcodes so top-level `let`/`mut` declarations in REPL mode store values in `vm->globals` (which persists) rather than on the stack (which is reset). Functions and breeds already produce heap objects (ObjClosure, ObjClass) -- they just need to be stored in globals rather than locals.

The critical insight: **the existing locals-only model works perfectly for script mode** (single compilation, single execution) **but fundamentally cannot work for REPL** (many compilations, many executions sharing state). The REPL needs a globals layer.

## System Overview: Current vs. Target Pipeline

### Current REPL Pipeline (v1.1)

```
  REPL Input N
       |
       v
  +---------+   per-input arena
  |  Parse  | ─────────────────> AST (arena-allocated)
  +---------+
       |
       v
  [TYPE CHECK SKIPPED]       <-- Gap 1: no persistent checker state
       |
       v
  +---------+   fresh Compiler
  | Compile | ─────────────────> ObjFunction (heap)
  +---------+                    breed_registry freed, fn_defaults freed
       |
       v                                     <-- Gap 2: registries lost
  +---------+   stack reset
  |   VM    | ─────────────────> Execute
  +---------+   globals persist (natives only)
       |                                     <-- Gap 3: locals on stack, lost
       v
  Result displayed
  Arena destroyed
```

### Target REPL Pipeline (v1.2)

```
  REPL Input N
       |
       v
  +---------+   per-input arena
  |  Parse  | ─────────────────> AST (arena-allocated)
  +---------+
       |
       v
  +---------+   persistent CheckerState
  |  Check  | ─────────────────> CheckResult + accumulated state
  +---------+   (symbols, functions, breeds survive)
       |
       v
  +---------+   persistent registries
  | Compile | ─────────────────> ObjFunction (heap)
  +---------+   (breed_registry, fn_defaults survive in REPL mode)
       |        top-level decls emit OP_DEFINE_GLOBAL
       v
  +---------+   stack reset, globals persist
  |   VM    | ─────────────────> Execute
  +---------+   globals: natives + user vars/fns/breeds
       |
       v
  Result displayed
  Arena destroyed (AST gone, but CheckerState data is NOT arena-allocated)
```

## Component Responsibilities

| Component | Current Responsibility | New/Changed for v1.2 |
|-----------|----------------------|---------------------|
| **Lexer** | Tokenize source | UNCHANGED |
| **Parser** | Build AST from tokens | UNCHANGED |
| **Checker** | Type-check one program, then discard all state | NEW: Accept `CheckerState*` for accumulated global symbols, functions, breeds |
| **Compiler** | Compile AST to bytecode, emit locals-only for top-level | NEW: In REPL mode, emit `OP_DEFINE_GLOBAL`/`OP_SET_GLOBAL` for top-level decls; preserve registries |
| **VM** | Execute bytecode; globals table holds only natives | NEW: `OP_DEFINE_GLOBAL`/`OP_SET_GLOBAL` opcodes; globals holds user variables too |
| **REPL** | Per-input: parse, skip check, compile, execute | NEW: Per-input: parse, check (with persistent state), compile (REPL mode), execute |

## New Components

### 1. CheckerState (new struct)

This is the central new component. It holds type information that must persist across REPL inputs.

```c
/* Persistent type-checker state for REPL mode.
 * Lives for the entire REPL session, NOT on a per-input arena. */
typedef struct {
    SymbolTable symbols;        /* Global scope: variable names -> Symbol */
    Table functions;            /* Function signatures: name -> FunctionSignature* */
    Table breeds;               /* Breed info: name -> BreedInfo* */
} CheckerState;

/* Initialize persistent checker state (call once at REPL start). */
void checker_state_init(CheckerState* state);

/* Free persistent checker state (call at REPL shutdown). */
void checker_state_free(CheckerState* state);

/* Type-check a parsed program in REPL mode.
 * Uses `state` for previously defined globals/functions/breeds.
 * New definitions are added to `state` after successful checking.
 * Arena is used for per-input temporaries (error messages, etc.).
 * Returns CheckResult (same as before). */
CheckResult check_repl(ASTNode* program, const char* source,
                        Arena* arena, CheckerState* state);
```

**Why a separate struct (not extending Checker):** The `Checker` struct is a per-invocation state machine (tracks `in_function`, `loop_depth`, `current_breed`, etc.). These transient fields must reset per input. The persistent data (accumulated globals, functions, breeds) is conceptually different and should be separate. `CheckerState` is the "session" while `Checker` is the "request."

**Memory management:** CheckerState data (Symbol, FunctionSignature, BreedInfo) must NOT be arena-allocated because the arena is destroyed after each input. Use `malloc` for persistent data, or maintain a separate long-lived arena specifically for CheckerState. A long-lived arena is cleaner (no individual frees needed) but means memory grows monotonically during the REPL session -- acceptable since the data is small and the session is bounded.

**Recommended approach:** Add a `repl_arena` field to `CheckerState` that persists for the session. All persistent Symbol/FunctionSignature/BreedInfo allocations go to this arena. It grows but never shrinks. For a REPL session this is fine -- even defining 1000 symbols uses only ~50KB.

```c
typedef struct {
    Arena repl_arena;           /* Long-lived arena for persistent allocations */
    SymbolTable symbols;        /* Global scope with arena-allocated Symbols */
    Table functions;            /* name -> FunctionSignature* (arena-allocated) */
    Table breeds;               /* name -> BreedInfo* (arena-allocated) */
} CheckerState;
```

### 2. New Opcodes: OP_DEFINE_GLOBAL, OP_SET_GLOBAL

```c
OP_DEFINE_GLOBAL,   /* Define global: [opcode][name_constant] -- pop value, store in globals */
OP_SET_GLOBAL,      /* Set global:   [opcode][name_constant] -- peek value, update globals */
```

**Why new opcodes instead of modifying locals:** The locals model uses stack slots indexed by position. When `vm_interpret()` resets the stack, those slots are gone. Globals are stored in `vm->globals` (a hash table), which persists across calls. The compiler already uses `OP_GET_GLOBAL` to read native functions from globals -- this extends the same mechanism to user-defined names.

**Only in REPL mode:** Script mode continues to use locals for everything at top level. The compiler needs a `repl_mode` flag (already exists as `compiler_repl_mode`) to decide whether to emit globals or locals for top-level declarations.

### 3. Compiler REPL Persistence

The compiler's breed registry and function defaults registry are currently module-level static linked lists that get freed at the end of `compile()`:

```c
/* Current (end of compile()): */
free_breed_registry();
free_fn_defaults_registry();
```

In REPL mode, these should NOT be freed. They should accumulate across inputs so that:
- Breeds defined in input 1 can have their field order looked up in input 2
- Functions with defaults defined in input 1 can have their defaults filled at call sites in input 2

```c
CompileResult compile(ASTNode* program, const char* source, bool repl_mode) {
    // ... existing code ...

    if (!repl_mode) {
        free_breed_registry();
        free_fn_defaults_registry();
    }
    // In REPL mode: registries survive for next input

    // ... return result ...
}
```

## Data Flow: REPL Input Lifecycle (Target)

```
Input: "let x: int = 42"

1. PARSE
   Source string ──> Lexer ──> Tokens ──> Parser ──> AST
   AST: NODE_PROGRAM { NODE_LET_DECL { name="x", type=int, init=42 } }
   (allocated on per-input arena)

2. CHECK (with persistent CheckerState)
   CheckerState.symbols = { /* previously defined globals */ }
   CheckerState.functions = { "bark" -> sig, "input" -> sig, ... }
   CheckerState.breeds = { /* previously defined breeds */ }

   check_repl():
     - Push temporary scope for this input
     - check_var_decl("x", int, 42): OK
     - Promote "x: int, mutable=false" into CheckerState.symbols (global scope)
     - Pop temporary scope

3. COMPILE (REPL mode)
   Compiler sees NODE_LET_DECL at scope_depth 0 in REPL mode:
     - Emit initializer: OP_CONSTANT 42
     - Emit OP_DEFINE_GLOBAL with name constant "x"
     (NOT add_local -- would be lost on stack reset)

4. EXECUTE
   VM runs:
     OP_CONSTANT 42      -> stack: [42]
     OP_DEFINE_GLOBAL "x" -> pop 42, store in vm->globals["x"]
     OP_FALSE             -> stack: [false] (void return sentinel)
     OP_RETURN            -> stack reset

   vm->globals now contains: { ..natives.., "x" -> INT_VAL(42) }

5. CLEANUP
   Arena destroyed (AST freed)
   CheckerState persists with "x" in symbols
   vm->globals persists with "x" -> 42
   Compiler registries persist


Input: "bark(x)"

1. PARSE -> NODE_PROGRAM { NODE_EXPRESSION_STMT { NODE_CALL { "bark", [NODE_IDENTIFIER "x"] } } }

2. CHECK
   CheckerState.symbols has "x: int"
   CheckerState.functions has "bark: accepts_any -> void"
   check_call("bark", [x]): OK, x is int, bark accepts any -> void

3. COMPILE
   emit_identifier("x"):
     - resolve_local: not found (scope_depth 0, no locals)
     - resolve_upvalue: not found
     - REPL mode: emit OP_GET_GLOBAL "x"  (NEW path)
   emit_call("bark", 1 arg):
     - OP_GET_GLOBAL "bark"
     - OP_GET_GLOBAL "x"
     - OP_CALL 1

4. EXECUTE
   VM runs: loads bark from globals, loads x (42) from globals, calls bark
   Output: 42
```

## Detailed Integration Points

### Integration Point 1: Checker <-> CheckerState

**What changes in checker.c:**

The `check()` function currently creates a fresh Checker, initializes empty tables, runs `check_node`, then frees everything. The new `check_repl()` function:

1. Creates a fresh `Checker` (transient state: `in_function`, `loop_depth`, etc.)
2. Points `Checker.symbols` at `CheckerState.symbols` (shared global scope)
3. Points `Checker.functions` at `CheckerState.functions`
4. Points `Checker.breeds` at `CheckerState.breeds`
5. Uses `CheckerState.repl_arena` for persistent allocations (symbols, signatures)
6. Uses the per-input arena for temporaries (error messages)
7. Runs `check_node` on the program
8. Does NOT free the tables (they belong to CheckerState)

**Critical subtlety -- check_program two-pass:** The existing `check_program()` does a two-pass approach:
- Pass 1: Collect function signatures and breed definitions from ALL statements
- Pass 2: Type-check all statements

In REPL mode, the persistent CheckerState already has previously collected signatures/breeds. Pass 1 only needs to process the NEW input's statements, and the new signatures/breeds get added to the persistent tables. Pass 2 then type-checks with the combined knowledge.

**Builtins registration:** Currently `check_program()` registers `bark()` and `input()` on every call. In REPL mode, this should happen once during `checker_state_init()`. The persistent function table already has them for subsequent inputs.

```c
void checker_state_init(CheckerState* state) {
    state->repl_arena = arena_create(64 * 1024);  /* grows as needed */
    symtable_init(&state->symbols);
    table_init(&state->functions);
    table_init(&state->breeds);

    symtable_push_scope(&state->symbols);  /* global scope */

    /* Register builtins once */
    register_builtin_bark_to(state);
    register_builtin_input_to(state);
}
```

### Integration Point 2: Compiler <-> REPL Mode Globals

**What changes in compiler.c:**

The `emit_var_decl()` function currently always calls `add_local()`. In REPL mode, top-level declarations (scope_depth == 0 in the top-level compiler) must instead:

```c
static void emit_var_decl(Compiler* c, ASTNode* node) {
    /* Compile initializer */
    if (/* matrix literal check */) {
        emit_matrix_literal(c, node->var_decl.initializer);
    } else {
        emit_node(c, node->var_decl.initializer);
    }

    /* REPL mode: top-level vars are globals (persist across inputs) */
    if (compiler_repl_mode && c->scope_depth == 0 && c->enclosing == NULL) {
        ObjString* name = copy_string(node->var_decl.name.start,
                                       node->var_decl.name.length);
        int idx = chunk_add_constant(current_chunk(c), OBJ_VAL(name));
        emit_bytes(c, OP_DEFINE_GLOBAL, (uint8_t)idx,
                   node->line, node->column);
    } else {
        add_local(c, node->var_decl.name, node->var_decl.is_mutable);
    }
}
```

Similarly, `emit_fn_def()` must store the closure in globals at top level:
```c
static void emit_fn_def(Compiler* c, ASTNode* node) {
    /* ... compile function body, emit OP_CLOSURE ... */

    if (compiler_repl_mode && c->scope_depth == 0 && c->enclosing == NULL) {
        ObjString* name = copy_string(node->fn_def.name.start,
                                       node->fn_def.name.length);
        int idx = chunk_add_constant(current_chunk(c), OBJ_VAL(name));
        emit_bytes(c, OP_DEFINE_GLOBAL, (uint8_t)idx,
                   node->line, node->column);
    } else {
        add_local(c, node->fn_def.name, false);
    }
}
```

And `emit_identifier()` must check globals in REPL mode:
```c
static void emit_identifier(Compiler* c, ASTNode* node) {
    Token name = node->identifier.name;

    int local = resolve_local(c, &name);
    if (local != -1) {
        emit_bytes(c, OP_GET_LOCAL, (uint8_t)local, ...);
        return;
    }

    int upvalue = resolve_upvalue(c, &name);
    if (upvalue != -1) {
        emit_bytes(c, OP_GET_UPVALUE, (uint8_t)upvalue, ...);
        return;
    }

    if (is_native_builtin(name.start, name.length)) {
        /* existing path: OP_GET_GLOBAL */
        ...
        return;
    }

    /* NEW: In REPL mode, unresolved names are globals */
    if (compiler_repl_mode) {
        ObjString* str = copy_string(name.start, name.length);
        int idx = chunk_add_constant(current_chunk(c), OBJ_VAL(str));
        emit_bytes(c, OP_GET_GLOBAL, (uint8_t)idx, ...);
        return;
    }

    /* Script mode: error */
    c->had_error = true;
    fprintf(stderr, "error: undefined variable '%.*s' at line %d\n", ...);
}
```

**Assignment similarly needs a REPL global path:**
```c
static void emit_assign(Compiler* c, ASTNode* node) {
    /* ... compile value ... */

    int local = resolve_local(c, &name);
    if (local != -1) {
        emit_bytes(c, OP_SET_LOCAL, (uint8_t)local, ...);
        return;
    }

    /* upvalue path ... */

    /* NEW: REPL mode global assignment */
    if (compiler_repl_mode) {
        ObjString* str = copy_string(name.start, name.length);
        int idx = chunk_add_constant(current_chunk(c), OBJ_VAL(str));
        emit_bytes(c, OP_SET_GLOBAL, (uint8_t)idx, ...);
        return;
    }
}
```

### Integration Point 3: VM <-> New Opcodes

**New opcode handlers in vm.c:**

```c
CASE(OP_DEFINE_GLOBAL): {
    uint8_t name_idx = READ_BYTE();
    Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
    ObjString* name = AS_STRING(name_val);
    Value val = POP();
    /* Store as a tagged Value, not as Obj* */
    Value* heap_val = malloc(sizeof(Value));
    *heap_val = val;
    value_retain(val);
    table_set(&vm->globals, name->chars, name->length, heap_val);
    DISPATCH();
}

CASE(OP_SET_GLOBAL): {
    uint8_t name_idx = READ_BYTE();
    Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
    ObjString* name = AS_STRING(name_val);
    void* existing = table_get(&vm->globals, name->chars, name->length);
    if (existing == NULL) {
        runtime_error(vm, "Ruh-roh! Undefined variable '%s', pup!", name->chars);
        return INTERPRET_RUNTIME_ERROR;
    }
    Value* slot = (Value*)existing;
    value_release(*slot);
    *slot = PEEK(0);
    value_retain(*slot);
    DISPATCH();
}
```

**Complication -- globals table stores void*:** Currently `vm->globals` stores `Obj*` directly (native functions). The new REPL globals store `Value` (which can be int, float, bool, str, or obj). This type mismatch needs resolution.

**Two options:**

Option A: Store everything as `Value*` (heap-allocated Value). Modify `OP_GET_GLOBAL` to dereference the pointer and handle both old-style `Obj*` (natives) and new-style `Value*`.

Option B: Change globals table to a `Value`-typed table. Store natives as `OBJ_VAL(native)` directly.

**Recommendation: Option B.** Create a simple `GlobalsTable` or adapt the existing Table to store `Value` directly instead of `void*`. This eliminates the type ambiguity and avoids heap-allocating individual Values. The globals table becomes:

```c
typedef struct {
    const char* key;
    int key_length;
    uint32_t hash;
    Value value;
    bool is_occupied;
    bool is_tombstone;
} GlobalEntry;

typedef struct {
    GlobalEntry* entries;
    int count;
    int capacity;
} GlobalsTable;
```

Alternatively, since modifying the core Table affects many places, a simpler approach: wrap Value in a heap allocation and store the pointer. The overhead is negligible for globals (typically dozens, not thousands).

**Simplest correct approach:** Store `Value*` in the existing `void*` table. `define_native()` already stores `Obj*` -- change it to store `Value*` wrapping `OBJ_VAL(native)`. Then `OP_GET_GLOBAL` always dereferences to get a `Value`. This is a localized change.

```c
void define_native(VM* vm, const char* name, NativeFn function, int arity) {
    ObjNative* native = new_native(function, arity, name);
    ObjString* name_str = copy_string(name, (int)strlen(name));
    Value* val = malloc(sizeof(Value));
    *val = OBJ_VAL((Obj*)native);
    table_set(&vm->globals, name_str->chars, name_str->length, val);
}
```

### Integration Point 4: REPL Loop <-> All Components

**Updated `repl_execute()`:**

```c
static void repl_execute(VM* vm, CheckerState* checker_state, const char* input) {
    Arena arena = arena_create(64 * 1024);

    /* Parse */
    ParseResult pr = parse(input, &arena);
    if (pr.had_error) {
        print_errors(pr.errors, pr.error_count, sizeof(ParseError), input, "<repl>");
        arena_destroy(&arena);
        return;
    }

    /* Type check (NEW: was skipped before) */
    CheckResult cr = check_repl(pr.program, input, &arena, checker_state);
    if (cr.had_error) {
        for (int i = 0; i < cr.error_count; i++) {
            char buf[1024];
            format_type_error(&cr.errors[i], input, buf, sizeof(buf));
            fprintf(stderr, "%s\n", buf);
        }
        arena_destroy(&arena);
        return;
    }

    /* Compile (REPL mode: globals for top-level) */
    CompileResult comp = compile_repl(pr.program, input);
    arena_destroy(&arena);

    if (comp.had_error) return;

    /* Execute */
    InterpretResult result = vm_interpret(vm, comp.function, input, "<repl>");

    /* Display result ... (same as before) */
}
```

**Updated `run_repl()`:**

```c
void run_repl(void) {
    printf("Pepper REPL v0.2.0 -- ...\n");

    intern_table_init();

    VM vm;
    vm_init(&vm);
    register_builtin_natives(&vm);
    register_all_stdlib();

    /* NEW: Initialize persistent checker state */
    CheckerState checker_state;
    checker_state_init(&checker_state);

    /* ... linenoise setup ... */

    while ((line = linenoise(prompt)) != NULL) {
        /* ... multiline handling ... */
        repl_execute(&vm, &checker_state, full_input);
        free(full_input);
    }

    /* Cleanup */
    checker_state_free(&checker_state);  /* NEW */
    free_breed_registry();               /* NEW: clean up compiler registries at session end */
    free_fn_defaults_registry();         /* NEW */
    vm_free(&vm);
    intern_table_free();
}
```

## Architectural Patterns

### Pattern 1: Session State vs. Request State

**What:** Separate long-lived session state from per-request transient state. The `CheckerState` (session) accumulates across inputs. The `Checker` (request) handles one input's checking logic.

**When to use:** Any REPL or incremental compilation scenario where state must persist but processing is stateless per-invocation.

**Trade-offs:** Session state grows monotonically (cannot GC unused symbols easily). Acceptable for REPL sessions. Would need compaction for long-running language servers.

### Pattern 2: Global-First Resolution in REPL Mode

**What:** In REPL mode, the compiler treats unresolved identifiers at top level as globals (emitting `OP_GET_GLOBAL`) rather than errors. The type checker validates they exist in CheckerState, so only valid names reach the compiler.

**When to use:** When the compilation model (locals-only) doesn't match the execution model (persisted state across invocations).

**Trade-offs:** Slightly slower than locals (hash table lookup vs. stack slot index). Negligible in practice -- REPL inputs are short. Inner scopes (function bodies, loops, blocks) still use locals for their own variables.

### Pattern 3: Registry Persistence via Conditional Cleanup

**What:** The compiler's breed registry and function defaults registry are module-level linked lists. In script mode, `compile()` frees them. In REPL mode, it does not. They accumulate naturally.

**When to use:** When existing static registries need to become persistent without major refactoring.

**Trade-offs:** Module-level statics are not thread-safe (but Pepper is single-threaded). The registries are append-only; redefinition of a function/breed in the REPL prepends a new entry, and lookup finds the newest first (naturally correct shadowing). Memory grows but at trivial scale.

## State Management

### What Persists Across REPL Inputs

| State | Location | Persistence Mechanism |
|-------|----------|----------------------|
| Variable values | `vm->globals` | Hash table (existing, extended) |
| Function closures | `vm->globals` | Stored as OBJ_VAL in globals |
| Class objects | `vm->globals` | Stored as OBJ_VAL in globals |
| Heap objects (strings, arrays, etc.) | `vm->objects` linked list | Existing ref-counting |
| Interned strings | Global intern table | Existing persistence |
| Variable types | `CheckerState.symbols` | NEW: persistent symbol table |
| Function signatures | `CheckerState.functions` | NEW: persistent function table |
| Breed definitions | `CheckerState.breeds` | NEW: persistent breed table |
| Breed field order | `breed_registry` (compiler) | Existing static, stop freeing |
| Function defaults | `fn_defaults_registry` (compiler) | Existing static, stop freeing |

### What Resets Per Input

| State | Location | Reason |
|-------|----------|--------|
| VM stack | `vm->stack` | Reset in `vm_interpret()` -- fresh execution context |
| Call frames | `vm->frames` | Reset per execution |
| AST | Per-input arena | Destroyed after compile |
| Checker transient state | `Checker` struct | Per-input: `in_function`, `loop_depth`, etc. |
| Compiler | Stack `Compiler` struct | Per-input compilation state |
| Per-input arena | Local in `repl_execute` | Freed after each input |

## Feature Integration Map

```
                   Lexer  Parser  Checker  Compiler  VM    REPL
  ------------------------------------------------------------------
  Checker state     -       -       X        -       -      M
  REPL globals      -       -       -        M       X      M
  Compiler persist  -       -       -        M       -      M
  Multi-line        -       -       -        -       -      M
```

X = new code, M = modification to existing code

## Suggested Build Order

Build order is driven by the dependency chain: you cannot type-check REPL inputs without persistent checker state, and the checker is useless without the compiler emitting globals.

### Phase 1: VM Global Variable Infrastructure

**Rationale:** This is the foundation everything else depends on. Without `OP_DEFINE_GLOBAL`/`OP_SET_GLOBAL`, variable values cannot persist.

1. Add `OP_DEFINE_GLOBAL` and `OP_SET_GLOBAL` to opcode.h
2. Add VM handlers for both opcodes
3. Modify `define_native()` and `OP_GET_GLOBAL` handler to use `Value*` storage
4. Add disassembly for new opcodes in debug.c
5. Test: manually create bytecode with the new opcodes, verify globals persist

### Phase 2: Compiler REPL Global Emission

**Rationale:** With VM globals working, teach the compiler to use them for REPL top-level.

1. Modify `emit_var_decl()`: in REPL mode at scope_depth 0, emit `OP_DEFINE_GLOBAL`
2. Modify `emit_fn_def()`: in REPL mode at scope_depth 0, emit `OP_DEFINE_GLOBAL`
3. Modify `emit_breed_def()`: in REPL mode at scope_depth 0, emit `OP_DEFINE_GLOBAL`
4. Modify `emit_identifier()`: in REPL mode, fall through to `OP_GET_GLOBAL` for unresolved names
5. Modify `emit_assign()`: in REPL mode, emit `OP_SET_GLOBAL` for global variables
6. Stop freeing breed_registry and fn_defaults_registry in REPL mode
7. Test: define a variable in one REPL input, use it in the next

### Phase 3: Persistent Checker State

**Rationale:** With globals working, add type checking to prevent runtime errors.

1. Create `CheckerState` struct with `repl_arena`, `symbols`, `functions`, `breeds`
2. Implement `checker_state_init()` with builtin registration
3. Implement `check_repl()` that uses CheckerState for global scope
4. Modify `check_program()` logic: when CheckerState provided, skip re-registering builtins, use persistent tables
5. After successful check, promote new definitions to CheckerState
6. Wire into `repl_execute()`: parse -> check_repl -> compile -> execute
7. Test: type errors caught in REPL, cross-input type consistency

### Phase 4: Multi-line Input Improvements

**Rationale:** With the pipeline complete, improve the input experience.

1. Improve multi-line detection for all block constructs (currently basic heuristic)
2. Handle `fn`, `breed`, `sniff`, `loop`, `dig` as block openers
3. Better indentation tracking for nested blocks
4. Test: multi-line function definitions, breed definitions, nested blocks

### Phase 5: Edge Cases and Parity

**Rationale:** Make REPL behavior match script mode for all features.

1. Module imports (`retrieve`) in REPL mode
2. Redefinition semantics (redefining a function/variable in a later input)
3. Error recovery (failed check should not corrupt CheckerState)
4. REPL-specific features: display expression types, better error messages

## Anti-Patterns

### Anti-Pattern 1: Persisting the Per-Input Arena

**What people do:** Try to keep the per-input arena alive so arena-allocated checker data persists.
**Why it is wrong:** Arenas grow monotonically and cannot selectively free. Keeping every input's arena means memory grows linearly with input count. Also, the arena contains the AST which is huge relative to the type info.
**Do this instead:** Use a separate long-lived `repl_arena` for persistent type data. Copy essential data (Symbol, FunctionSignature, BreedInfo) from the per-input arena to the repl_arena before destroying the per-input arena.

### Anti-Pattern 2: Re-checking All Previous Inputs

**What people do:** Concatenate all previous REPL inputs and re-check the whole thing.
**Why it is wrong:** O(n^2) in the number of inputs. The 100th input re-checks 99 previous inputs.
**Do this instead:** Persist the RESULT of checking (accumulated symbols/functions/breeds), not the inputs themselves. Each new input is checked incrementally against the accumulated state.

### Anti-Pattern 3: Making All Variables Globals in Script Mode Too

**What people do:** Switch the entire compiler to use globals for top-level, breaking the script mode optimization.
**Why it is wrong:** Script mode benefits from locals (stack-slot access is faster than hash lookup). The globals model is only needed for REPL because the stack resets between inputs.
**Do this instead:** Gate the globals behavior on `compiler_repl_mode`. Script mode continues with locals-only. REPL mode uses globals for top-level only. Inner scopes always use locals.

### Anti-Pattern 4: Storing the AST for Later Recompilation

**What people do:** Keep the AST around so functions can be recompiled with new context.
**Why it is wrong:** The AST is arena-allocated and references the source string. Keeping it alive means keeping every input's source string and arena. Functions don't need recompilation -- their bytecode is already on the heap as ObjFunction.
**Do this instead:** Compile once per input. The resulting ObjFunction/ObjClosure lives on the heap (ref-counted, tracked by VM). The checker state provides type info for future inputs. No recompilation needed.

### Anti-Pattern 5: Using a Monolithic "REPL State" Object

**What people do:** Create one massive struct holding VM, checker state, compiler state, input history, etc.
**Why it is wrong:** Conflates concerns. The VM is an execution engine. The checker state is type information. The compiler registries are compilation metadata. Coupling them makes testing, error recovery, and memory management harder.
**Do this instead:** Three separate persistent objects: `VM` (execution), `CheckerState` (types), compiler registries (module-level statics, already separated). The REPL loop coordinates them.

## Internal Boundaries

| Boundary | Communication | Change for v1.2 |
|----------|---------------|-----------------|
| REPL -> Parser | `parse(source, arena)` -> `ParseResult` | UNCHANGED |
| REPL -> Checker | `check(program, source, arena)` -> `CheckResult` | NEW: `check_repl(program, source, arena, state)` |
| REPL -> Compiler | `compile(program, source, repl_mode)` -> `CompileResult` | UNCHANGED API, internal behavior changes |
| REPL -> VM | `vm_interpret(vm, function, source, path)` -> `InterpretResult` | UNCHANGED API, new opcodes handled internally |
| Checker -> CheckerState | N/A (did not exist) | NEW: checker reads/writes persistent state |
| Compiler -> Registries | Module-level statics | CHANGED: not freed in REPL mode |

## Redefinition Semantics

A key REPL concern: what happens when the user redefines something?

```
pepper> let x: int = 5
pepper> let x: int = 10    # Redefinition
```

**Variables:** `OP_DEFINE_GLOBAL` should use `table_set()` which overwrites existing entries. The checker should allow redefinition at the global scope (update the Symbol's type). If the type changes, that is an error (Pepper is statically typed).

**Functions:** Redefining a function replaces the closure in globals. The old closure's ref count decrements. If nothing references it, it is freed. The checker updates the function signature.

**Breeds:** More complex -- existing instances of the old breed definition still reference the old ObjClass. Redefining a breed should be allowed but should warn that existing instances keep the old definition. The new definition creates a new ObjClass.

**Recommendation for v1.2:** Allow variable and function redefinition with same type. Disallow type-changing redefinition. Allow breed redefinition with a warning.

## Sources

- Pepper v1.1 source code (PRIMARY SOURCE: direct analysis of checker.c, compiler.c, vm.c, repl.c, object.h, opcode.h, arena.h, table.h) -- HIGH confidence
- [Crafting Interpreters - Global Variables](https://craftinginterpreters.com/global-variables.html) -- OP_DEFINE_GLOBAL / OP_SET_GLOBAL design pattern for clox (HIGH confidence)
- [Crafting Interpreters - Chunks of Bytecode](https://craftinginterpreters.com/chunks-of-bytecode.html) -- Opcode design patterns (HIGH confidence)
- CPython REPL implementation -- Reference for how an interpreted language persists state across REPL inputs (MEDIUM confidence, architectural patterns only)
- GHCi incremental compilation model -- Reference for type checker state accumulation across REPL inputs in a statically-typed language (MEDIUM confidence, conceptual reference)

---
*Architecture research for: Pepper v1.2 REPL completeness*
*Researched: 2026-02-26*
