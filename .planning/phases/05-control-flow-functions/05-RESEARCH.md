# Phase 5: Control Flow & Functions - Research

**Researched:** 2026-02-25
**Domain:** Bytecode compilation of conditionals, loops, and functions for a stack-based VM (C17)
**Confidence:** HIGH

## Summary

Phase 5 extends the existing Pepper bytecode compiler and VM (completed in Phase 4) to support conditionals (`sniff`/`esniff`/`else`), loops (`loop i in 1..n`, `loop while`), loop control (`sit`/`stay`), function definitions (`fn`), function calls with typed parameters, early return (`fetch`), and recursion with stack overflow protection. The parser and type checker already handle all of these AST node types -- Phase 5's work is entirely in the **compiler** (AST-to-bytecode) and **VM** (execution), plus adding the `in_loop` tracking to the checker for `sit`/`stay` validation.

The existing codebase already provides all the infrastructure needed: jump/loop opcodes (OP_JUMP, OP_JUMP_IF_FALSE, OP_LOOP), call/return opcodes (OP_CALL, OP_RETURN), the CallFrame structure with a 256-frame call stack, and the value stack. The parser already produces NODE_IF, NODE_LOOP_RANGE, NODE_LOOP_WHILE, NODE_BREAK, NODE_CONTINUE, NODE_RETURN, NODE_FN_DEF, and NODE_CALL nodes. The type checker already validates conditions are bool, range bounds are int, function signatures, argument counts/types, all-paths-return, and fetch-in-void-function. The main work is: (1) compile these AST nodes into bytecode sequences, (2) introduce ObjFunction to hold per-function chunks, (3) make the VM execute function calls via its call frame stack, and (4) add `sit`/`stay` loop context validation in the checker.

**Primary recommendation:** Follow the clox pattern -- each function gets its own Chunk compiled by a Compiler instance; the VM pushes/pops CallFrames for calls; jump patching implements conditionals/loops. The FizzBuzz example is the acceptance test.

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions
- Range `1..n` is **exclusive** (1 to n-1, Python-style). No separate inclusive range syntax -- use `1..n+1` for inclusive
- Loop variable (`i` in `loop i in 1..n`) is **immutable** inside the loop body -- reassigning it is a compile error
- `sit` (break) and `stay` (continue) affect the **innermost enclosing loop only** -- no labeled loop support in v1
- `sit`/`stay` used outside a loop is a **compile error** (detected by compiler, not parser, for better error messages)
- Call stack depth limit: **1024 frames** -- stack overflow produces a clear runtime error
- Functions **without a return type annotation default to void** -- `fn greet(name: str):` is valid and implicitly void
- `fetch` (return) **with a value in a void function is a compile error** -- type checker catches this
- **Top-level code is allowed** -- scripts can have bare statements outside functions, consistent with Phase 4 behavior
- `sniff` conditions accept **bool values only** -- no truthiness coercion. `sniff x:` where x is int is a type error
- **Standalone `sniff` without `else` is valid** -- body is skipped if condition is false
- `sniff`/`esniff`/`else` are **statements only**, not expressions -- no `let x = sniff ... else ...`
- `and`/`or` **short-circuit** -- `and` stops on first false, `or` stops on first true (already implemented in Phase 4)
- **Unreachable code** (statements after `fetch`, `sit`) produces a **compile warning** (not error)
- Non-void functions that **don't return on all code paths** are a **compile error**
- Stack overflow error shows **last N frames + total depth** (e.g., "Stack overflow (1024 frames). Last 5 calls: ...")

### Claude's Discretion
- Exact bytecode instructions for control flow (jump opcodes, patching strategy)
- How function parameters are laid out on the stack
- Internal representation of call frames
- Specific unreachable code detection algorithm
- Number of "last N frames" to show in stack overflow (5-10 reasonable)

### Deferred Ideas (OUT OF SCOPE)
- Labeled loops (`sit outer`) for nested loop control -- v2 consideration
- Inclusive range syntax (`1..=n`) -- v2 consideration
- Conditional expressions (`let x = sniff cond: a else: b`) -- v2 consideration
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|-----------------|
| FLOW-01 | Conditionals with `sniff`/`esniff`/`else` branching | Compiler emits OP_JUMP_IF_FALSE + OP_JUMP chains; VM already implements these opcodes. Parser already produces NODE_IF. Checker already validates conditions are bool. |
| FLOW-02 | Range-based loops with `loop i in 1..n` syntax | Compiler emits range init + OP_LESS comparison + OP_JUMP_IF_FALSE + body + increment + OP_LOOP. Exclusive semantics (user decision). Parser produces NODE_LOOP_RANGE with start/end. Checker validates int bounds. |
| FLOW-03 | While-style loops with `loop while condition:` syntax | Compiler emits loop-top label + condition + OP_JUMP_IF_FALSE + body + OP_LOOP. Parser produces NODE_LOOP_WHILE. Checker validates bool condition. |
| FLOW-04 | `sit` (break) and `stay` (continue) for loop control | Compiler tracks innermost loop boundaries for jump patching. Checker needs new `in_loop` / `loop_depth` tracking to error on sit/stay outside loops. |
| FLOW-05 | Early return from functions with `fetch` | Compiler emits OP_RETURN with value (or implicit void). Checker already validates fetch-with-value-in-void and fetch-outside-function. |
| FUNC-01 | Function definitions with `fn`, typed parameters, and return type annotations | ObjFunction object holds per-function Chunk. Compiler creates child Compiler per function. Parser already produces NODE_FN_DEF. Checker already validates signatures. |
| FUNC-02 | Function calls with compile-time argument count and type validation | Compiler emits argument pushes + OP_CALL. VM pushes new CallFrame. Checker already validates arg count/types. |
| FUNC-03 | Recursion via call stack with stack overflow protection | VM checks frame_count against 1024 limit. Stack overflow error shows last N frames + total depth. |
</phase_requirements>

## Standard Stack

### Core
| Library | Version | Purpose | Why Standard |
|---------|---------|---------|--------------|
| C17 (project codebase) | C17 | All implementation | Existing project language; zero external dependencies |
| Unity test framework | (vendored) | Unit and integration testing | Already used for all 16 existing test files |
| CMake + Ninja | 3.20+ | Build system | Already configured in CMakeLists.txt |

### Supporting
No new libraries needed. Phase 5 is entirely internal compiler/VM work within the existing codebase.

### Alternatives Considered
| Instead of | Could Use | Tradeoff |
|------------|-----------|----------|
| Per-function Chunk (clox pattern) | Single flat chunk with function offsets | Per-function chunks are simpler for locals indexing, cleaner for future closures (Phase 6), and match the existing CallFrame.chunk pointer design |
| ObjFunction as heap object | Stack-allocated function descriptors | Heap allocation needed because functions are first-class values (needed for Phase 6 closures); ObjFunction extends Obj base like ObjString |

## Architecture Patterns

### Recommended Project Structure
No new files needed. All changes are in existing files:
```
src/
├── compiler/
│   ├── compiler.h    # Add ObjFunction-aware Compiler struct
│   ├── compiler.c    # Add emit_if, emit_loop_range, emit_loop_while, emit_break,
│   │                 #   emit_continue, emit_return, emit_fn_def, emit_call (general)
│   └── opcode.h      # No new opcodes needed (all exist already)
├── vm/
│   ├── vm.h          # FRAMES_MAX stays 256 (but user decision says 1024 frames limit)
│   ├── vm.c          # Implement OP_CALL dispatch, OP_RETURN from functions,
│   │                 #   stack overflow protection with last-N-frames message
│   ├── value.h       # Add VAL_FUNCTION or use OBJ pattern
│   ├── value.c       # Print function values as "<fn name>"
│   └── object.h/c    # Add OBJ_FUNCTION type and ObjFunction struct
├── checker/
│   └── checker.c     # Add in_loop / loop_depth tracking for sit/stay validation
└── debug/
    └── debug.c       # Update disassembler if needed (OP_CALL already handled)
```

### Pattern 1: Conditional Compilation (sniff/esniff/else)
**What:** Compile sniff/esniff/else chains into a series of test-and-jump sequences
**When to use:** For NODE_IF compilation
**Example:**
```c
// sniff cond1:        --> emit cond1
//     body1           --> OP_JUMP_IF_FALSE to next_branch
// esniff cond2:       --> OP_POP (condition), emit body1, OP_JUMP to end
//     body2           --> patch next_branch here, OP_POP, emit cond2
// else:               --> OP_JUMP_IF_FALSE to next_branch, OP_POP, body2, OP_JUMP to end
//     body3           --> patch next_branch, OP_POP, emit body3

static void emit_if(Compiler* c, ASTNode* node) {
    // Compile condition
    emit_node(c, node->if_stmt.condition);
    int then_jump = emit_jump(c, OP_JUMP_IF_FALSE, line, col);
    emit_byte(c, OP_POP, line, col);  // Pop condition (true path)

    // Compile then block
    emit_block_body(c, node->if_stmt.then_block);
    int end_jump = emit_jump(c, OP_JUMP, line, col);

    // Patch then_jump to here (false path)
    patch_jump(c, then_jump);
    emit_byte(c, OP_POP, line, col);  // Pop condition (false path)

    // For each esniff: same pattern chained
    // ...

    // Else block (or end)
    patch_jump(c, end_jump);  // (patch all end_jumps)
}
```

### Pattern 2: Range Loop Compilation (loop i in start..end)
**What:** Compile range loops into init + comparison + body + increment + backward jump
**When to use:** For NODE_LOOP_RANGE compilation
**Example:**
```c
// Compiled as equivalent to:
//   let _start = start_expr
//   let i = _start
//   let _end = end_expr
//   loop_top:
//     if !(i < _end) goto loop_end
//     body
//     i = i + 1
//     goto loop_top
//   loop_end:

static void emit_loop_range(Compiler* c, ASTNode* node) {
    begin_scope(c);

    // Emit start value -> becomes loop variable slot
    emit_node(c, node->loop_range.start);
    add_local(c, node->loop_range.var, false);  // immutable loop var
    int var_slot = c->local_count - 1;

    // Emit end value -> hidden local
    emit_node(c, node->loop_range.end);
    Token end_token = synthetic_token("_end");
    add_local(c, end_token, false);
    int end_slot = c->local_count - 1;

    // Loop top
    int loop_start = current_offset(c);

    // Condition: i < end
    emit_bytes(c, OP_GET_LOCAL, var_slot, ...);
    emit_bytes(c, OP_GET_LOCAL, end_slot, ...);
    emit_byte(c, OP_LESS, ...);
    int exit_jump = emit_jump(c, OP_JUMP_IF_FALSE, ...);
    emit_byte(c, OP_POP, ...);  // pop condition

    // Body
    emit_block_body(c, node->loop_range.body);

    // Increment: i = i + 1
    emit_bytes(c, OP_GET_LOCAL, var_slot, ...);
    emit_constant(c, INT_VAL(1), ...);
    emit_byte(c, OP_ADD, ...);
    emit_bytes(c, OP_SET_LOCAL, var_slot, ...);
    emit_byte(c, OP_POP, ...);

    // Loop back
    emit_loop(c, loop_start, ...);

    // Exit
    patch_jump(c, exit_jump);
    emit_byte(c, OP_POP, ...);  // pop condition

    end_scope(c, ...);
}
```

### Pattern 3: Function Compilation (Per-Function Chunk)
**What:** Each function is compiled into its own Chunk held by an ObjFunction. The top-level script is also an ObjFunction.
**When to use:** For NODE_FN_DEF compilation and the compile() entry point
**Example:**
```c
// ObjFunction holds the compiled bytecode
typedef struct {
    Obj obj;           // Base object (must be first)
    int arity;         // Number of parameters
    Chunk chunk;       // Function's bytecode
    ObjString* name;   // Function name (for stack traces)
} ObjFunction;

// Compiler becomes a linked list for nested compilation
typedef struct Compiler Compiler;
struct Compiler {
    Compiler* enclosing;     // Parent compiler (for nested functions)
    ObjFunction* function;   // Function being compiled
    Local locals[MAX_LOCALS];
    int local_count;
    int scope_depth;
    const char* source;
    bool had_error;
    // Loop context for sit/stay
    int loop_depth;
    int* break_jumps;        // Pending break jump offsets to patch
    int break_count;
    int loop_start;          // Offset for continue jumps
};
```

### Pattern 4: VM Function Call Dispatch
**What:** When the VM encounters OP_CALL, it looks up the function value on the stack, creates a new CallFrame, and continues execution in the function's chunk
**When to use:** For OP_CALL implementation in vm.c
**Example:**
```c
case OP_CALL: {
    uint8_t arg_count = READ_BYTE();
    Value callee = peek(vm, arg_count);  // Function is below args on stack

    if (!IS_FUNCTION(callee)) {
        runtime_error(vm, "Can only call functions, pup!");
        return INTERPRET_RUNTIME_ERROR;
    }

    ObjFunction* fn = AS_FUNCTION(callee);
    if (vm->frame_count >= 1024) {
        // Stack overflow with last N frames
        runtime_error_overflow(vm, fn);
        return INTERPRET_RUNTIME_ERROR;
    }

    CallFrame* new_frame = &vm->frames[vm->frame_count++];
    new_frame->chunk = &fn->chunk;
    new_frame->ip = fn->chunk.code;
    new_frame->slots = vm->stack_top - arg_count - 1;  // -1 for fn value itself
    new_frame->fn_name = fn->name ? fn->name->chars : "script";
    new_frame->source = frame->source;
    new_frame->file_path = frame->file_path;

    break;
}

case OP_RETURN: {
    Value result = pop(vm);  // Return value (or discard for void)
    vm->frame_count--;

    if (vm->frame_count == 0) {
        // Returning from top-level script
        return INTERPRET_OK;
    }

    // Discard all locals + function value from caller's stack
    vm->stack_top = frame->slots;
    push(vm, result);

    // Restore caller's frame
    frame = &vm->frames[vm->frame_count - 1];
    break;
}
```

### Pattern 5: Break/Continue Jump Patching
**What:** Compiler tracks pending break jumps in a dynamic list; continue jumps directly to loop_start offset
**When to use:** For sit (break) and stay (continue) compilation
**Example:**
```c
// Break: emit OP_JUMP with placeholder, record for later patching
static void emit_break(Compiler* c, ASTNode* node) {
    // Pop locals down to loop scope level
    // emit_pops_to_scope(c, loop_scope_depth);
    int jump = emit_jump(c, OP_JUMP, line, col);
    record_break_jump(c, jump);  // Will be patched when loop ends
}

// Continue: emit OP_LOOP to jump back to loop_start
static void emit_continue(Compiler* c, ASTNode* node) {
    // Pop locals down to loop scope level
    emit_loop_instruction(c, c->loop_start, line, col);
}
```

### Anti-Patterns to Avoid
- **Single monolithic chunk for everything:** Functions need their own chunks because local variable slots are indexed from 0 within each function's stack window. A single chunk would require complex global slot offset tracking.
- **Patching breaks with absolute addresses:** Use relative jump offsets (already the pattern for OP_JUMP/OP_LOOP). Break jumps should be forward jumps patched when the loop ends.
- **Forgetting to pop the condition value:** OP_JUMP_IF_FALSE peeks (does not pop) in the current VM. The compiler must emit OP_POP after conditionals to clean up the stack. This is critical for correct stack discipline.
- **Not handling void vs non-void returns in OP_RETURN:** Void functions need to push a sentinel or simply not push a return value. The cleanest approach: always emit OP_FALSE (or OP_CONSTANT nil) before OP_RETURN for void functions so OP_RETURN always has a value to pop/discard.

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| Jump patching | Custom linked-list jump tracking | Simple DynArray of int offsets | DynArray already exists, proven, handles growth automatically |
| Function object allocation | Manual malloc without Obj tracking | Extend existing ObjFunction through Obj system | Object tracking already works for ObjString, same pattern for ObjFunction |
| Stack overflow detection | Complex frame counting logic | Simple `frame_count >= 1024` check in OP_CALL | Already have frame_count; just need to check and format error message |

**Key insight:** The existing VM infrastructure (CallFrame, value stack, jump opcodes, object system) already provides 90% of what's needed. Phase 5 is primarily about wiring the compiler to emit the right bytecode sequences for control flow and function nodes, and making the VM's OP_CALL actually work.

## Common Pitfalls

### Pitfall 1: Stack Discipline in Conditionals
**What goes wrong:** Off-by-one stack effects in if/esniff/else chains where condition values are not properly popped on both true and false branches.
**Why it happens:** OP_JUMP_IF_FALSE peeks (does not pop) the condition. The compiler must emit OP_POP on both the true path (after the jump-if-false) and the false path (after patching the jump target).
**How to avoid:** Draw out the stack state at each instruction for a sample sniff/else program. Every control flow path must leave the stack at the same depth. Add a debug assertion that checks stack depth after each statement.
**Warning signs:** Stack corruption, wrong values printed, segfaults after conditional blocks.

### Pitfall 2: Break/Continue Scope Cleanup
**What goes wrong:** sit/stay inside nested scopes (e.g., sit inside a sniff inside a loop) leave local variables on the stack because the scope cleanup (end_scope pops) is skipped.
**Why it happens:** Break jumps directly to after the loop, bypassing end_scope's OP_POP emissions for locals.
**How to avoid:** Before emitting the break/continue jump, emit OP_POP instructions for all locals between the current scope depth and the loop's scope depth. Track the loop's scope depth when entering the loop.
**Warning signs:** Stack grows unboundedly in loops with conditionals that break.

### Pitfall 3: Function Locals Slot 0
**What goes wrong:** In clox, slot 0 is reserved for the function itself (or closure). If Pepper follows this pattern, parameters start at slot 1, not slot 0.
**Why it happens:** The CallFrame's slots pointer points to the function value on the stack, and parameters sit above it.
**How to avoid:** When compiling a function body, add the function itself (or a placeholder) as local 0 before parameters. Or adjust slots to point one below the parameters if the function value isn't needed at runtime.
**Warning signs:** Parameters have wrong values, first parameter seems to be the function object.

### Pitfall 4: FRAMES_MAX vs User Decision (1024)
**What goes wrong:** Current FRAMES_MAX is 256 in vm.h, but the user decision specifies 1024 frames as the stack depth limit.
**Why it happens:** FRAMES_MAX was set conservatively in Phase 4 as a placeholder.
**How to avoid:** Update FRAMES_MAX to 1024 in vm.h to match the user's decision. Also check that STACK_MAX (currently 1024) is sufficient -- with 1024 frames each potentially having locals, we may need to increase STACK_MAX. A reasonable value: 1024 frames * ~8 locals average = 8192 stack slots, so STACK_MAX should be at least 8192 or higher (e.g., 16384).
**Warning signs:** Stack overflow at shallow recursion depths, or value stack overflow before frame limit is hit.

### Pitfall 5: OP_RETURN Behavior Change
**What goes wrong:** Currently OP_RETURN in the VM simply prints debug info and returns INTERPRET_OK. For functions, OP_RETURN must pop the frame, restore the caller's frame, and continue execution.
**Why it happens:** Phase 4 only had script-level OP_RETURN (end of program).
**How to avoid:** OP_RETURN should check `frame_count == 1` to detect script-level return (end program) vs function return (pop frame, continue). This is the standard clox pattern.
**Warning signs:** Calling a function exits the entire program instead of returning to the caller.

### Pitfall 6: Loop Variable Increment and Hidden End Local
**What goes wrong:** Range loop compilation needs hidden locals for the end value and must increment the loop variable despite it being "immutable" (from the user's perspective).
**Why it happens:** The loop variable is user-immutable (no reassignment in user code), but the compiler must increment it internally.
**How to avoid:** Mark the loop variable as immutable in the type checker's symbol table (already done), but in the compiler, the increment uses OP_SET_LOCAL directly (bypassing the mutability check, which only exists in the checker). The hidden `_end` local can use an internal-only name that won't conflict with user code.
**Warning signs:** Infinite loops (no increment), or "cannot assign to immutable variable" errors from the compiler.

### Pitfall 7: Forgetting to Pop Function Value After Call
**What goes wrong:** When a void function returns, the function value itself is still on the stack. If the calling code is a statement (not using the return value), it needs to pop the result.
**Why it happens:** The call pushes function + args, OP_RETURN replaces them with the return value. For void functions, the "return value" is still pushed. Expression statements already emit OP_POP.
**How to avoid:** Follow the existing pattern: emit_expr_stmt already emits OP_POP after non-bark calls. Bark is special-cased but general calls should pop normally.
**Warning signs:** Stack grows by 1 per void function call at statement level.

## Code Examples

### ObjFunction Structure (to add to object.h)
```c
// Source: clox pattern adapted for Pepper
typedef struct {
    Obj obj;           // Base (must be first for C struct trick)
    int arity;         // Number of parameters
    Chunk chunk;       // Function's bytecode
    ObjString* name;   // Function name (interned, for traces/debug)
} ObjFunction;

// Constructor
ObjFunction* new_function(void);

// Type check macros
#define OBJ_TYPE(value)      (AS_OBJ(value)->type)
#define IS_FUNCTION(value)   (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_FUNCTION)
#define AS_FUNCTION(value)   ((ObjFunction*)AS_OBJ(value))
```

### Compiler Restructure for Per-Function Compilation
```c
// Compiler becomes function-aware
typedef struct Compiler Compiler;
struct Compiler {
    Compiler* enclosing;         // Enclosing compiler (NULL for script)
    ObjFunction* function;       // Function being compiled
    Local locals[MAX_LOCALS];
    int local_count;
    int scope_depth;
    const char* source;
    bool had_error;

    // Loop context for break/continue
    int innermost_loop_start;    // Bytecode offset of loop condition
    int innermost_loop_scope;    // Scope depth at loop entry
    int break_jumps[256];        // Pending break jump offsets
    int break_count;             // Number of pending breaks
};
```

### Stack Overflow Error with Last N Frames
```c
// In vm.c, when frame_count hits 1024:
static void runtime_error_overflow(VM* vm) {
    fprintf(stderr, "runtime error: Stack overflow! (1024 frames)\n");
    fprintf(stderr, "Last 5 calls:\n");
    int start = vm->frame_count > 5 ? vm->frame_count - 5 : 0;
    for (int i = vm->frame_count - 1; i >= start; i--) {
        CallFrame* f = &vm->frames[i];
        int off = (int)(f->ip - f->chunk->code - 1);
        int ln = f->chunk->lines[off >= 0 ? off : 0];
        const char* name = f->fn_name ? f->fn_name : "script";
        fprintf(stderr, "  at %s (line %d)\n", name, ln);
    }
}
```

### Checker Loop Depth Tracking (for sit/stay validation)
```c
// In Checker struct, add:
int loop_depth;  // 0 = not in loop, >0 = nested loop depth

// In check_loop_range and check_loop_while:
c->loop_depth++;
// ... check body ...
c->loop_depth--;

// In check_node for NODE_BREAK / NODE_CONTINUE:
case NODE_BREAK:
case NODE_CONTINUE:
    if (c->loop_depth == 0) {
        type_error(c, node, "'%s' can only be used inside a loop",
                   node->type == NODE_BREAK ? "sit" : "stay");
    }
    return TYPE_VOID_VAL;
```

## State of the Art

| Old Approach | Current Approach | When Changed | Impact |
|--------------|------------------|--------------|--------|
| Global function table (lookup by name at runtime) | Functions as first-class values (ObjFunction on stack) | Standard in modern VMs (Lua, clox, CPython) | Simpler call dispatch, enables closures in Phase 6 |
| Flat bytecode with function offsets | Per-function chunks | Standard in clox, Lua | Each function has independent local slot numbering |
| Special-cased bark() in compiler | bark() remains special-cased + general OP_CALL for user functions | Phase 5 | bark() stays as OP_BARK for efficiency; user calls use OP_CALL |

**Key observation:** The current codebase special-cases `bark()` by name in both the compiler (`is_bark_call()`) and the checker (`accepts_any` flag). This should be preserved -- bark stays as OP_BARK, and general user function calls go through the new OP_CALL path.

## Open Questions

1. **FizzBuzz example range semantics**
   - What we know: The CONTEXT.md notes that `1..n` is exclusive, so `fizzbuzz(100)` with `loop i in 1..n` iterates 1..99. The PROJECT.md example uses `fizzbuzz(100)`.
   - What's unclear: Should the example be updated to `fizzbuzz(101)` or keep `fizzbuzz(100)` and accept output 1-99?
   - Recommendation: The CONTEXT.md specifics section already flags this. Follow the user's exclusive range decision. For the FizzBuzz acceptance test, use `fizzbuzz(101)` to get output for 1-100 (matching typical FizzBuzz expectations). Alternatively, accept that `fizzbuzz(100)` produces 1-99 and document this.

2. **STACK_MAX sizing**
   - What we know: STACK_MAX is currently 1024 values. With 1024 call frames, deep recursion with even a few locals per frame would exceed this.
   - What's unclear: Exact STACK_MAX needed.
   - Recommendation: Increase STACK_MAX to at least 8192 (8K values). The stack is a fixed array of Value (16 bytes each on 64-bit), so 8192 values = 128KB -- very reasonable.

3. **Void function return value on the stack**
   - What we know: OP_RETURN always pops a value and pushes it back at the caller. Void functions don't have a meaningful return value.
   - What's unclear: What to push for void return.
   - Recommendation: Emit `OP_FALSE` before `OP_RETURN` as a sentinel for void functions (or add a `OP_NIL` opcode). The caller's expression statement OP_POP will discard it. This is simpler than special-casing void returns in the VM.

## Sources

### Primary (HIGH confidence)
- Existing Pepper codebase (all source files in `src/`) -- direct code analysis of compiler.c, vm.c, checker.c, parser.c, object.h, value.h, opcode.h
- Phase 4 implementation decisions from STATE.md -- verified against actual code
- CONTEXT.md (05-CONTEXT.md) -- user decisions for Phase 5

### Secondary (MEDIUM confidence)
- clox (Crafting Interpreters by Robert Nystrom) -- standard reference for stack-based bytecode VM design. The Pepper VM already follows this architecture (CallFrame, tagged union values, Obj* linked list, emit/patch jump pattern).

### Tertiary (LOW confidence)
- None. All findings based on direct codebase analysis.

## Metadata

**Confidence breakdown:**
- Standard stack: HIGH - No new libraries; all work in existing C codebase
- Architecture: HIGH - Direct analysis of existing compiler/VM code; patterns well-established from clox
- Pitfalls: HIGH - Identified from actual code analysis (OP_JUMP_IF_FALSE peeks-not-pops, FRAMES_MAX mismatch, missing in_loop checker tracking)

**Research date:** 2026-02-25
**Valid until:** 2026-03-25 (stable -- no external dependency changes)
