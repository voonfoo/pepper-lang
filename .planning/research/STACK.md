# Stack Research

**Domain:** v1.2 REPL completeness -- incremental type checking, persistent state, multi-line input for Pepper bytecode compiler + VM (C17)
**Researched:** 2026-02-26
**Confidence:** HIGH

This document covers the internal implementation techniques, data structures, and architectural patterns needed to make Pepper's REPL a first-class execution environment with type checking, cross-input state persistence, and reliable multi-line input. No external dependencies are added -- all changes are to Pepper's own source.

The existing toolchain (C17, CMake, Ninja, Unity, ASan/UBSan, linenoise) is validated and unchanged. The v1.0 and v1.1 STACK.md documents cover those decisions. This document focuses exclusively on what v1.2 adds.

## Current State Analysis

Understanding the exact problem is critical before recommending solutions. The current REPL has three structural gaps:

### Gap 1: Type Checker is Skipped Entirely

In `repl.c:276`, the comment explicitly says:
```c
/* Skip type checking in REPL mode for v1.
 * The checker doesn't track cross-input state (previously defined globals),
 * so it would report false "undefined variable" errors. */
```

The `check()` function (checker.c:3619) creates a fresh `Checker` struct on the stack each call. The `SymbolTable`, `Table functions`, and `Table breeds` are all local to that call. When `check()` returns, everything is freed. There is no mechanism to carry type information from input N to input N+1.

### Gap 2: Variables Don't Persist Across REPL Inputs

`vm_interpret()` (vm.c:2886) resets the stack on every call: `vm->stack_top = vm->stack`. The compiler treats all top-level declarations as locals (slot-indexed), not as named globals in the VM's globals hash table. The globals table is only used for native C functions registered via `define_native()`.

When the user types `let x = 5` and then `bark(x)`, the second input has no way to find `x` -- it was a local in slot 0 of the first input's script function, and the stack was wiped.

### Gap 3: Multi-line Input is Heuristic-Based

The current `check_multiline()` function detects continuation needs by:
1. Counting unbalanced `()[]{}` brackets
2. Checking for trailing colons (block openers)

For blocks (trailing colon), it reads continuation lines until an empty line. This works for simple cases but does not handle:
- Nested blocks (e.g., `fn` containing `sniff` containing `loop`)
- Blocks that end by dedent rather than empty line
- Mixed bracket + block continuation
- Incomplete expressions split across lines

## Recommended Stack

### Technique 1: Promote REPL Top-Level Locals to Globals

**Problem:** Pepper's compiler emits `OP_GET_LOCAL`/`OP_SET_LOCAL` for all user variables. These are slot-indexed into the stack frame, which is destroyed after each REPL input.

**Solution: Emit `OP_DEFINE_GLOBAL`/`OP_GET_GLOBAL`/`OP_SET_GLOBAL` for top-level declarations in REPL mode.**

This is exactly what clox does. In Crafting Interpreters, the entire point of having globals stored in a hash table (rather than on the stack) is that they persist across REPL inputs. Pepper diverged from this pattern by treating everything as locals, which is fine for script mode but breaks REPL persistence.

| Change | Location | What | Why |
|--------|----------|------|-----|
| Add `OP_DEFINE_GLOBAL` | `opcode.h` | New opcode: `[opcode][name_constant]` -- pop value, store in globals table under name | Needed to store user-defined variables in the persistent globals table |
| Add `OP_SET_GLOBAL` | `opcode.h` | New opcode: `[opcode][name_constant]` -- pop value, update existing global | Needed for `mut` variable reassignment across inputs |
| Modify compiler REPL mode | `compiler.c` | When `compiler_repl_mode && scope_depth == 0`, emit global opcodes instead of local slot ops | The key behavioral change: top-level vars become globals in REPL |
| Implement in VM | `vm.c` | Handle `OP_DEFINE_GLOBAL`/`OP_SET_GLOBAL` by storing Value* in `vm->globals` | Globals table already exists and persists across `vm_interpret()` calls |
| Store Value not void* | `table.h` or new mechanism | Globals need to store `Value` (tagged union), not `void*` | Current `table_set` stores `void*`; for Values we need heap-allocated `Value*` or change the table |

**Detailed design:**

```c
/* In opcode.h -- add two new opcodes */
OP_DEFINE_GLOBAL,   /* [opcode][name_constant] -- pop value, define new global */
OP_SET_GLOBAL,      /* [opcode][name_constant] -- pop value, update existing global */

/* In compiler.c -- emit_var_decl modification */
static void emit_var_decl(Compiler* c, ASTNode* node) {
    /* ... existing initializer emission ... */

    if (compiler_repl_mode && c->scope_depth == 0) {
        /* REPL top-level: define as global for cross-input persistence */
        ObjString* name = copy_string(node->var_decl.name.start,
                                       node->var_decl.name.length);
        int idx = chunk_add_constant(current_chunk(c), OBJ_VAL(name));
        emit_bytes(c, OP_DEFINE_GLOBAL, (uint8_t)idx, node->line, node->column);
    } else {
        /* Script mode or nested scope: use local slot as before */
        add_local(c, node->var_decl.name, node->var_decl.is_mutable);
    }
}
```

**Value storage approach:** Allocate `Value*` on the heap and store via `table_set(&vm->globals, name, len, heap_val)`. The `void*` in the existing `Table` can hold a `Value*`. This is the same pattern used by module exports (see vm.c:2728). On `OP_SET_GLOBAL`, look up the existing `Value*` and update in place.

**Why this approach over alternatives:**

| Alternative | Why Not |
|-------------|---------|
| Keep everything as locals, copy stack between inputs | Stack layout changes as new variables are declared; slot indices become stale; breeds/closures reference slot indices that shift |
| Use a separate persistent scope table alongside locals | Two lookup paths in the compiler; adds complexity for zero benefit over the proven globals pattern |
| NaN-box values into the globals table | Pepper chose tagged unions over NaN-boxing (see KEY_DECISIONS); maintain that consistency |

### Technique 2: Persistent Checker State (CheckerContext)

**Problem:** The `check()` function creates and destroys all type-checking state each call. For the REPL, previously declared variables, functions, and breeds must be visible to subsequent inputs.

**Solution: Extract a persistent `CheckerContext` struct that survives across REPL inputs.**

| Change | Location | What | Why |
|--------|----------|------|-----|
| New `CheckerContext` struct | `checker.h` | Holds persistent `SymbolTable`, `Table functions`, `Table breeds` | These three tables contain the cross-input state the checker needs |
| New `checker_context_init()` | `checker.h/c` | Initialize a reusable context with built-in signatures pre-seeded | Called once at REPL startup; avoids re-registering `bark`/`input` each input |
| New `checker_context_free()` | `checker.h/c` | Clean up the persistent context | Called at REPL shutdown |
| New `check_repl()` API | `checker.h/c` | `CheckResult check_repl(ASTNode* program, const char* source, Arena* arena, CheckerContext* ctx)` | Accepts external persistent state instead of creating fresh state |
| Keep `check()` unchanged | `checker.c` | Script mode continues to work identically | No regression risk to script execution |

**Detailed design:**

```c
/* In checker.h */
typedef struct {
    SymbolTable symbols;    /* Persistent global scope */
    Table functions;        /* Function signatures across inputs */
    Table breeds;           /* Breed definitions across inputs */
    bool initialized;       /* Guard for first-use initialization */
} CheckerContext;

void checker_context_init(CheckerContext* ctx);
void checker_context_free(CheckerContext* ctx);

CheckResult check_repl(ASTNode* program, const char* source,
                        Arena* arena, CheckerContext* ctx);
```

**Key invariant:** The `CheckerContext.symbols` table holds the global (outermost) scope. When `check_repl()` runs, it pushes this scope as the base, then processes the new input's declarations on top. Function-local scopes are still created and destroyed within each input (they are ephemeral by nature).

**Arena strategy for persistent types:** The per-input arena (created in `repl_execute`) is destroyed after each input. But `PepperType` values in the persistent `CheckerContext` must outlive any single input. Solution: the `CheckerContext` owns a separate long-lived arena for persistent type data. Simple types (TYPE_INT, TYPE_BOOL, etc.) are stack constants and need no arena. Compound types (TYPE_ARRAY of TYPE_INT, TYPE_DICT, breed types, function types) need arena allocation -- use the context's own arena.

```c
typedef struct {
    SymbolTable symbols;
    Table functions;
    Table breeds;
    Arena persistent_arena;  /* Long-lived arena for cross-input type data */
    bool initialized;
} CheckerContext;
```

**Why a separate long-lived arena rather than malloc:**
- The arena pattern is already established in the codebase
- Compound types reference sub-types (e.g., `[int]` has a pointer to `TYPE_INT_VAL`)
- A long-lived arena means these pointers remain valid across inputs
- At REPL shutdown, `arena_destroy()` frees everything at once -- no per-type cleanup needed
- The arena will grow slowly (one allocation per unique declared type) and never needs to be large

**What gets seeded at initialization:**

```c
void checker_context_init(CheckerContext* ctx) {
    ctx->persistent_arena = arena_create(16 * 1024);  /* 16 KB -- ample for type data */
    symtable_init(&ctx->symbols);
    symtable_push_scope(&ctx->symbols);  /* Global scope -- never popped */
    table_init(&ctx->functions);
    table_init(&ctx->breeds);
    ctx->initialized = true;

    /* Seed built-in function signatures using persistent arena */
    /* bark, input, type conversion functions, etc. */
    seed_builtin_functions(ctx);
}
```

**Handling redefinition in REPL:** When a user redefines a variable (`let x = 5` then later `let x = "hello"`), the checker should update the symbol's type in the persistent scope rather than erroring. This matches the REPL convention (Python, Lox, etc.) where redefinition is allowed at the top level.

### Technique 3: Compiler State Persistence for REPL

**Problem:** The compiler has two pieces of state that need to persist across REPL inputs:

1. **Breed field registry** (`breed_registry` linked list) -- needed so breed constructors with named args work across inputs
2. **Function defaults registry** (`fn_defaults_registry` linked list) -- needed so calls with default parameters work across inputs

Currently, both are freed at the end of `compile()` via `free_breed_registry()` and `free_fn_defaults_registry()`.

**Solution: In REPL mode, do not free these registries. Instead, let them accumulate across inputs.**

| Change | Location | What | Why |
|--------|----------|------|-----|
| Skip registry cleanup in REPL | `compiler.c` | When `repl_mode`, don't call `free_breed_registry()` / `free_fn_defaults_registry()` | Entries from prior inputs are needed for subsequent compilation |
| Add `compiler_repl_cleanup()` | `compiler.h/c` | Explicit cleanup function called at REPL shutdown | Avoids memory leak; called from `run_repl()` cleanup path |
| Handle breed redefinition | `compiler.c` | When registering a breed that already exists, replace the entry | Allows iterative breed development in REPL |

**Detailed design:**

```c
/* In compiler.h */
void compiler_repl_cleanup(void);  /* Free accumulated REPL registries */

/* In compiler.c -- modify compile() */
CompileResult compile(ASTNode* program, const char* source, bool repl_mode) {
    /* ... existing code ... */

    if (!repl_mode) {
        free_breed_registry();
        free_fn_defaults_registry();
    }
    /* In REPL mode, registries persist for next input */

    /* ... return result ... */
}

/* New cleanup function */
void compiler_repl_cleanup(void) {
    free_breed_registry();
    free_fn_defaults_registry();
}
```

**Why not a full `CompilerContext` struct like the checker?** The compiler's persistent state is minimal -- just two linked lists. A full context struct would be over-engineering. The static variables work fine; we just need to control their lifetime.

### Technique 4: Functions and Breeds as Globals in REPL

**Problem:** Functions (`fn foo():`) and breeds (`breed Dog:`) also need to persist across REPL inputs. In script mode, `fn foo` compiles to a closure pushed onto a local slot. In REPL mode, that slot is gone after the input finishes.

**Solution: Same as variables -- emit `OP_DEFINE_GLOBAL` for top-level function and breed definitions in REPL mode.**

| Change | Location | What | Why |
|--------|----------|------|-----|
| `emit_fn_def` REPL path | `compiler.c` | After compiling the closure, emit `OP_DEFINE_GLOBAL` instead of `add_local` when in REPL top-level | Function closures persist in globals table |
| `emit_breed_def` REPL path | `compiler.c` | After compiling class + methods, emit `OP_DEFINE_GLOBAL` for the class object | Breed classes persist in globals table |
| Identifier resolution REPL path | `compiler.c` | When resolving an identifier in REPL top-level and it's not a local/upvalue, try `OP_GET_GLOBAL` | Allows referencing variables/functions/breeds from prior inputs |

**Identifier resolution order in REPL mode:**
1. Check locals (current input's nested scopes)
2. Check upvalues (closures within current input)
3. If at top level in REPL mode: emit `OP_GET_GLOBAL` (will resolve at runtime from globals table)

This is the standard clox resolution order. The key change is step 3 -- currently Pepper errors at compile time if a name isn't found as local/upvalue. In REPL mode, it should fall through to a global lookup.

### Technique 5: Robust Multi-line Input Detection

**Problem:** The current heuristic (bracket counting + trailing colon) is fragile. It doesn't handle nested blocks, and the "empty line ends block" convention breaks for multi-level nesting.

**Solution: Use the lexer/parser to detect incomplete input, rather than character-level heuristics.**

| Approach | How | Tradeoff |
|----------|-----|----------|
| **A: Lexer-based indent tracking** | Run the lexer on accumulated input; count INDENT/DEDENT balance | Lightweight; catches most cases; doesn't need full parse |
| **B: Parse-attempt detection** | Try to parse; if parser fails with "unexpected EOF" style errors, input is incomplete | Most accurate; but parser errors are hard to distinguish from real syntax errors |
| **C: Enhanced heuristic with indent tracking** | Extend current heuristic to track indentation depth, not just brackets | Middle ground; no lexer/parser invocation; handles nested blocks |

**Recommendation: Approach C (enhanced heuristic), with Approach A as a follow-up if needed.**

Why C first:
- The current heuristic already works for brackets and single-level blocks
- Adding indent-level tracking to the heuristic is low-risk and low-complexity
- Approach A requires making the lexer callable without side effects (currently it's tightly coupled to parsing)
- Approach B has the "incomplete vs. invalid" ambiguity problem (same issue CPython's `codeop.compile_command` has)

**Enhanced heuristic design:**

```c
static char* check_multiline(char* first_line) {
    /* ... existing bracket counting ... */

    /* Track indentation depth for blocks */
    int indent_depth = 0;
    bool in_block = false;

    /* Check if line opens a block (trailing colon) */
    if (trailing_colon) {
        in_block = true;
        indent_depth = 1;
    }

    if (!needs_more && !in_block) {
        /* Single line: return copy */
        return copy_of(first_line);
    }

    /* Accumulate lines */
    int base_indent = measure_leading_spaces(first_line);

    while (true) {
        char* cont = linenoise("...> ");
        if (cont == NULL) break;

        int cont_len = strlen(cont);
        int cont_indent = measure_leading_spaces(cont);

        /* Block mode: track indent/dedent */
        if (in_block) {
            if (cont_len == 0) {
                /* Empty line: end block only if indent_depth would go to 0 */
                /* For nested blocks, empty line within body continues */
                if (indent_depth <= 1) {
                    linenoiseFree(cont);
                    break;
                }
                /* Otherwise, include the empty line and continue */
            } else if (cont_indent <= base_indent && !is_continuation_keyword(cont)) {
                /* Dedented back to or past base level: block is complete */
                /* Don't consume this line -- it's the next input */
                linenoiseFree(cont);
                break;
            }

            /* Check if this line opens a sub-block (trailing colon) */
            if (ends_with_colon(cont)) {
                indent_depth++;
            }
        }

        /* Append to buffer */
        append_line(result, cont);

        /* Re-check bracket balance if in bracket mode */
        if (!in_block) {
            recalculate_brackets(result);
            if (all_balanced()) break;
        }

        linenoiseFree(cont);
    }

    return result;
}
```

**Key improvement:** Track `indent_depth` (number of nested block openers) rather than treating all blocks as single-level. An empty line ends the block only when `indent_depth` would reach 0. Lines ending with `:` increment the depth. Lines whose indentation drops below the previous block level decrement the depth.

### Technique 6: REPL Integration Flow

**Problem:** The `repl_execute()` function needs to be updated to thread the new persistent state through the pipeline.

**Solution: Create persistent state structs at REPL startup, pass through pipeline.**

```c
/* In repl.c -- updated run_repl() */
void run_repl(void) {
    /* ... existing initialization ... */

    /* Initialize persistent checker context */
    CheckerContext checker_ctx;
    checker_context_init(&checker_ctx);

    /* Main loop */
    while ((line = linenoise(prompt)) != NULL) {
        /* ... existing multi-line handling ... */
        repl_execute(&vm, full_input, &checker_ctx);
        free(full_input);
    }

    /* Cleanup */
    checker_context_free(&checker_ctx);
    compiler_repl_cleanup();
    vm_free(&vm);
    intern_table_free();
}

/* In repl.c -- updated repl_execute() */
static void repl_execute(VM* vm, const char* input, CheckerContext* checker_ctx) {
    Arena arena = arena_create(64 * 1024);

    /* Parse */
    ParseResult pr = parse(input, &arena);
    if (pr.had_error) { /* ... */ arena_destroy(&arena); return; }

    /* Type check with persistent context */
    CheckResult cr = check_repl(pr.program, input, &arena, checker_ctx);
    if (cr.had_error) {
        print_type_errors(cr.errors, cr.error_count, input, "<repl>");
        arena_destroy(&arena);
        return;
    }

    /* Compile in REPL mode */
    CompileResult comp = compile_repl(pr.program, input);
    arena_destroy(&arena);

    if (comp.had_error) return;

    /* Execute (VM persists across calls) */
    InterpretResult result = vm_interpret(vm, comp.function, input, "<repl>");

    /* Display expression result */
    /* ... existing display logic ... */
}
```

## What NOT to Add

These are tempting but wrong for v1.2.

| Avoid | Why | What to Do Instead |
|-------|-----|-------------------|
| Full incremental type checking (Datalog-style) | Massive complexity for a REPL that processes one input at a time; academic approach designed for IDEs with continuous editing | Simple persistent context with append-only semantics |
| Serializing/deserializing checker state | REPL runs in one process; no need to persist to disk | In-memory structs that live for the session |
| Making the lexer fully re-entrant | Current lexer uses `Lexer` struct passed by pointer, which is already semi-reentrant; full reentrancy adds complexity for no REPL benefit | Keep lexer as-is; each input gets a fresh lexer invocation |
| Garbage collector for REPL globals | Reference counting handles object lifetimes; globals table holds Value* which ref-count their objects | Rely on existing ref counting + explicit cleanup at REPL exit |
| Undo/rollback for failed inputs | If type checking fails, don't update persistent state; if runtime fails, the globals table may have partial updates, but this matches Python/Node REPL behavior | Let failed type checks be a no-op on state; accept partial runtime updates |
| Custom allocator for persistent state | The existing arena + malloc patterns work fine | Use arena for type data (small, append-only), malloc for Table entries (existing pattern) |
| Modifying the `Table` struct to store `Value` directly | The `void*` approach (with heap-allocated `Value*`) already works for module exports and is proven | Use `Value*` allocated via `malloc`, same as module export pattern |
| Separate "REPL compiler" or "REPL VM" | The existing compiler and VM work correctly; they just need REPL-mode branches at a few decision points | Add `repl_mode` conditionals to existing functions |

## Alternatives Considered

| Recommended | Alternative | Why Not |
|-------------|-------------|---------|
| Promote top-level to globals via new opcodes | Keep locals, persist stack across calls | Stack persistence is fragile: new inputs add variables, shifting all slot indices. Functions compiled against old slot layouts would break. The globals approach is proven by clox and every major scripting language VM. |
| `CheckerContext` with persistent tables | Re-run checker on all prior inputs each time | O(n^2) in session length; would re-check function bodies unnecessarily; error messages would reference old inputs confusingly |
| Enhanced indent heuristic for multi-line | Full parser-based incomplete detection | Parser errors don't distinguish "incomplete" from "invalid"; would need parser modifications to return a tri-state (ok/incomplete/error). The heuristic approach handles 95% of cases. Can upgrade later. |
| `void*`-stored `Value*` in existing `Table` | New `Value`-keyed table for globals | Globals are always string-keyed (by variable name); no need for Value keys. The existing `Table` with `void*` payload is sufficient. |
| Long-lived arena for persistent types | `malloc` individual types | Arena is simpler for batch-free at shutdown; types are small and append-only during a session |
| Static-variable registries in compiler | Full `CompilerContext` struct | Only two linked lists need persistence; a full context struct is over-engineering for two pointer variables |

## Implementation Order

The techniques have clear dependencies:

```
Technique 1 (globals opcodes)   -- independent, foundational
Technique 2 (CheckerContext)    -- independent, foundational
Technique 3 (compiler registry) -- depends on Technique 1 (REPL mode flag)
Technique 4 (fn/breed globals)  -- depends on Technique 1 (uses same opcodes)
Technique 5 (multi-line input)  -- independent, can be done first or last
Technique 6 (integration)       -- depends on all above

Suggested order:
1. Technique 1 (globals opcodes) -- enables everything else
2. Technique 4 (fn/breed as globals) -- extends Technique 1
3. Technique 3 (compiler registry persistence) -- small change, big impact
4. Technique 2 (CheckerContext) -- enables type checking
5. Technique 5 (multi-line enhancement) -- independent polish
6. Technique 6 (integration) -- wire it all together
```

## Testing Strategy

| Area | Test Approach |
|------|---------------|
| Variable persistence | REPL script: `let x = 5\nbark(x)` across two inputs |
| Function persistence | Define `fn add(a: int, b: int): int` in one input, call in next |
| Breed persistence | Define `breed Dog:` in one input, create instance in next |
| Type checker state | Define `let x: int = 5` in one input, verify `x + "hello"` gives type error in next |
| Redefinition | Define `let x = 5`, then `let x = "hello"`, verify new type is tracked |
| Multi-line nested blocks | `fn foo():\n    sniff true:\n        bark("hi")\n\n` with proper indent tracking |
| Error isolation | Failed type check on input N should not corrupt state for input N+1 |

## Sources

- [Crafting Interpreters: Global Variables](https://craftinginterpreters.com/global-variables.html) -- proven pattern for REPL-persistent globals via hash table; clox's design directly informs the globals promotion approach
- [Crafting Interpreters: Local Variables](https://craftinginterpreters.com/local-variables.html) -- explains why locals are stack-slotted and cannot persist across calls
- [Kitten language REPL locals issue](https://github.com/evincarofautumn/kitten/issues/115) -- real-world example of the same problem; solutions include promoting to definitions or maintaining persistent frames
- [CPython codeop incomplete input detection](https://bugs.python.org/issue46502) -- documents the difficulty of distinguishing incomplete from invalid input in parser-based detection
- [Python REPL multi-line handling](https://realpython.com/python-repl/) -- Python's approach: secondary prompt on colon, double-enter to end block; Pepper's target behavior
- Direct source code analysis of `src/repl/repl.c`, `src/checker/checker.c`, `src/compiler/compiler.c`, `src/vm/vm.c`, `src/vm/vm.h` -- all findings verified against actual implementation

---
*Stack research for: v1.2 REPL Completeness*
*Researched: 2026-02-26*
