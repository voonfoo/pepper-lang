# Pitfalls Research

**Domain:** Adding incremental type checking and persistent REPL state to a batch-mode C bytecode compiler/VM
**Project:** Pepper v1.2 -- REPL Completeness milestone
**Researched:** 2026-02-26
**Confidence:** HIGH (Pepper codebase fully inspected; pitfalls verified against Crafting Interpreters global variable design, Scala REPL wrapper architecture, Lattice VM REPL persistence patterns, GHCi incremental compilation docs, and arena allocator best practices)

**Context:** Pepper v1.1 ships a complete pipeline (lexer -> parser -> checker -> compiler -> VM) in ~29k lines of C. The REPL currently SKIPS the type checker entirely (comment in `repl.c` line 273: "The checker doesn't track cross-input state"). All top-level REPL variables are compiled as locals (stack slots) using `add_local()`, not as globals in a hash table. The VM resets the stack on each `vm_interpret()` call (`vm->stack_top = vm->stack` at `vm.c` line 2886), so all locals from previous REPL inputs are wiped. Functions and breeds defined in one input are also compiled as locals and lost. Only native builtins (registered in `vm.globals`) survive across inputs.

The core challenge: the checker assumes a single-pass over a complete program (two-pass: collect signatures, then type-check). The compiler assumes all variables are either locals (stack) or upvalues (closures). Neither has any concept of "state from a previous REPL input." Making both work incrementally requires fundamental changes to how state is tracked, persisted, and shared across independently-compiled REPL inputs.

---

## Critical Pitfalls

Mistakes that cause architectural rewrites, state corruption, or fundamental incorrectness when adding REPL persistence.

---

### Pitfall 1: All Top-Level REPL Variables Are Compiled as Locals (Stack Slots) That Die Between Inputs

**What goes wrong:**
The compiler treats ALL top-level declarations (variables, functions, breeds) as locals via `add_local()` in `emit_var_decl()`. Locals live on the VM stack. But `vm_interpret()` resets `vm->stack_top = vm->stack` at the start of each call, destroying all locals from the previous input. This means `let x = 42` in one REPL input is gone by the next input. The variable `x` does not exist in any persistent storage.

This is THE fundamental blocker for REPL state persistence. Everything else depends on solving this.

**Why it happens:**
Pepper follows a pure-local compilation model (like clox for local variables). In batch mode, this is perfect: the entire program is one compilation unit, locals persist for the lifetime of the script. But in REPL mode, each input is an independent compilation unit with its own `ObjFunction` and bytecode chunk. There is no mechanism to carry locals forward.

The `vm.globals` table exists and persists across `vm_interpret()` calls, but only native builtins use it. User-defined variables never touch `vm.globals` because the compiler has no `OP_DEFINE_GLOBAL` or `OP_SET_GLOBAL` opcodes -- it resolved everything as local or upvalue at compile time.

**How to avoid:**
Two viable approaches, choose one:

**Option A: Promote REPL top-level variables to globals (hash table).** Add `OP_DEFINE_GLOBAL` and `OP_SET_GLOBAL` opcodes. In REPL mode, the compiler emits `OP_DEFINE_GLOBAL` instead of `add_local()` for top-level declarations, and `OP_GET_GLOBAL`/`OP_SET_GLOBAL` instead of `OP_GET_LOCAL`/`OP_SET_LOCAL` for top-level variable access. This is how clox handles globals and is the standard approach for REPL-compatible bytecode VMs. The `vm.globals` table already exists and persists.

**Option B: Export locals to globals after each input.** After `vm_interpret()` returns, walk the stack and copy surviving locals into `vm.globals`. Before the next input, emit code to load those globals back. This is the Lattice REPL approach but adds complexity and fragility.

**Recommendation: Option A.** It matches the clox design, requires fewer special cases, and keeps the VM's existing globals infrastructure in use. The performance cost (hash table lookup vs stack index) is negligible for REPL usage.

**Warning signs:**
- Variables defined in one REPL input cannot be accessed in the next
- Functions defined in one REPL input produce "undefined variable" errors in the next
- Tab completion shows natives but not user-defined variables (already partially the case, but the completion callback reads `vm.globals`)

**Phase to address:**
This must be the FIRST thing solved in the REPL milestone. Every other feature (type checking, breed persistence, multi-line) depends on state persistence working.

---

### Pitfall 2: Arena Lifetime Mismatch -- Per-Input Arena Destroys Type Information Needed Across Inputs

**What goes wrong:**
The REPL creates a per-input arena (`Arena arena = arena_create(64 * 1024)` in `repl_execute()` at line 247) and destroys it after each input. The checker allocates ALL its state on the caller's arena: `Symbol` structs, `PepperType` structs, `TypeErrorInfo` arrays, `FunctionSignature` structs, `BreedInfo` structs. When the arena is destroyed, all type information is gone.

If you naively try to make the checker persistent by keeping its state between inputs, every pointer inside the checker becomes dangling as soon as `arena_destroy(&arena)` is called. The checker's `SymbolTable`, `functions` table, and `breeds` table all contain pointers into arena-allocated memory that no longer exists.

**Why it happens:**
The arena pattern works brilliantly for batch compilation: allocate everything on one arena, use it during checking, compile the result, destroy the arena. The AST and type information have identical lifetimes. But REPL mode breaks this assumption: type information from input N must survive into input N+1 so the checker knows that `x` is an `int` and `foo` is a function taking `(int): str`.

**How to avoid:**
1. **Separate long-lived arena from per-input arena.** Create a "REPL session arena" that lives for the entire REPL session, and use it for persistent checker state (symbols, function signatures, breed info). Continue using per-input arenas for transient AST and error data.
2. **The checker needs a new initialization path.** Instead of `check()` creating and destroying all state internally, add a `CheckerState` struct that persists across calls. The REPL creates this once and passes it into a new `check_repl(program, source, arena, state)` function.
3. **Be explicit about which allocations go where.** Symbols, function signatures, and breed info go on the session arena. AST nodes, error messages, and temporary type computations go on the per-input arena.
4. **Never store pointers from the per-input arena in the session state.** This is the most dangerous bug: if a `Symbol.type` contains a pointer to a `PepperType` allocated on the per-input arena, the symbol survives but the type becomes garbage. All types stored in persistent symbols must be cloned onto the session arena.

**Warning signs:**
- Segfaults or garbage type names when accessing variables defined in previous inputs
- ASan reports use-after-free in checker functions
- Type errors reference source lines from previous inputs with garbled text

**Phase to address:**
Must be designed at the same time as Pitfall 1 (state persistence). The checker state persistence and the globals migration are two halves of the same architectural change.

---

### Pitfall 3: Checker Two-Pass Design Assumes Complete Program -- Breaks on Single-Statement REPL Inputs

**What goes wrong:**
The checker's `check_program()` function (checker.c line 3413) does two passes over the ENTIRE program:
- Pass 1: Collect all function signatures and breed definitions
- Pass 2: Type-check all statements including function bodies

This two-pass design allows forward references: a function can call another function defined later in the file. But in REPL mode, each input is typically a single statement or a small group of statements. Pass 1 collects signatures only from the CURRENT input, not from previous inputs. So if input 1 defines `fn foo(x: int): int:` and input 2 defines `fn bar(): int:` that calls `foo(42)`, the checker in input 2 will report "undefined function 'foo'" because foo's signature was collected in input 1's pass and discarded.

**Why it happens:**
The two-pass approach is standard for batch compilers handling mutual recursion and forward references. But REPL inputs are incremental: you cannot re-scan previous inputs on every new input (the source text is gone). The checker needs to accumulate signatures from ALL previous inputs.

**How to avoid:**
1. **Persist the `functions` table across REPL inputs.** The checker's `Table functions` (keyed by function name, holding `FunctionSignature*`) must survive between calls. When checking input N, start with the accumulated functions table from inputs 1..N-1, then run Pass 1 on input N to add any new signatures, then run Pass 2 on input N.
2. **Persist the `breeds` table across REPL inputs.** Same logic: breed definitions from previous inputs must be visible.
3. **Persist the global scope of the symbol table.** Variable types from previous inputs must be visible. The symbol table's bottom scope (global scope) must survive; only inner scopes are transient.
4. **Re-register builtins only once.** Currently `register_builtin_bark()` and `register_builtin_input()` are called inside `check_program()` on every invocation. In REPL mode, they should be registered once at session start, not on every input.
5. **Handle forward references within a single input.** Pass 1 still runs on the current input to handle forward references within that input. The accumulated state handles cross-input references.

**Warning signs:**
- Functions defined in input 1 are "undefined" in input 2
- Breeds defined in input 1 cannot be instantiated in input 2
- Variables from input 1 produce "undefined variable" errors in input 2's checker

**Phase to address:**
Core checker incremental phase. This is the central intellectual challenge of the milestone.

---

### Pitfall 4: Variable Redefinition Semantics -- Batch Rejects What REPL Must Allow

**What goes wrong:**
The checker's `symtable_define()` function (checker.c line 238) returns `false` if a name already exists in the current scope, and the calling code reports a "variable already declared" error. In batch mode this is correct: redeclaring `let x = 1` twice in the same scope is a bug. But in a REPL, redefinition is essential: users iteratively refine their code by redefining variables and functions with different types and values.

If the REPL checker rejects redefinition, users cannot fix mistakes without restarting the session. If it silently allows redefinition, the old type information must be REPLACED, not appended, in the symbol table.

**Why it happens:**
Batch compilers see the entire program at once and can enforce strict uniqueness. REPLs are iterative and must be forgiving. This is a well-documented tension in statically-typed REPLs (Scala, Haskell GHCi, Julia all handle this differently).

**How to avoid:**
1. **In REPL mode, allow redefinition at the global scope.** When `symtable_define()` encounters an existing name in the global (outermost) scope AND we are in REPL mode, OVERWRITE the old symbol instead of rejecting. This means updating the type, mutability, and declaration location.
2. **Allow type changes on redefinition.** `let x = 42` followed by `let x = "hello"` should work in REPL mode. The new type replaces the old type in the symbol table. This is what GHCi and Scala REPL do.
3. **Reject redefinition inside inner scopes.** Inside function bodies, blocks, and loops, redefinition remains an error. Only the REPL's top-level scope gets lenient treatment.
4. **Update the compiler globals too.** When a variable is redefined, the compiler should emit `OP_SET_GLOBAL` (overwrite) not `OP_DEFINE_GLOBAL` (which might reject duplicates depending on implementation). Or make `OP_DEFINE_GLOBAL` always overwrite (the clox approach).
5. **Handle function redefinition.** Redefining a function should update its signature in the persistent `functions` table. The old signature is replaced, not kept alongside the new one.
6. **Handle breed redefinition carefully.** Redefining a breed is more complex because existing instances of the old breed definition may still be live in the VM. For v1.2, either forbid breed redefinition (simpler) or document that existing instances keep the old layout.

**Warning signs:**
- "Variable already declared" errors when iterating in the REPL
- Old type information leaking through after redefinition (checker reports type error based on old definition)
- Functions cannot be corrected after a typo without restarting the REPL

**Phase to address:**
Must be addressed alongside Pitfall 3 (checker persistence). The redefinition policy is a design decision that affects every persistent data structure.

---

### Pitfall 5: Error Recovery -- One Bad Input Poisons the Entire REPL Session

**What goes wrong:**
If the checker encounters a type error in input N, and that error leaves the checker state corrupted or inconsistent, ALL subsequent inputs (N+1, N+2, ...) may fail or produce incorrect results. For example: if the user writes `let x = foo(` (syntax error in parser), the parser fails and the checker never runs. Fine. But if the user writes `let x: int = "hello"` (type error), the checker runs, partially adds `x` to the symbol table (with type `int` from the annotation), reports the error, and the variable is now in the symbol table but was never actually created in the VM. Future inputs that reference `x` will type-check successfully (checker thinks it exists with type `int`) but crash at runtime (VM has no global `x`).

**Why it happens:**
The batch checker can afford to abort on error: the program will not be executed. But the REPL must continue after errors. If the checker has already modified its persistent state before discovering the error, that state is now wrong. The checker was never designed for rollback -- it mutates state as it goes.

**How to avoid:**
1. **Two-phase commit for checker state.** Check the entire input against a TEMPORARY copy of the state. If checking succeeds, merge the temporary state into the persistent state. If checking fails, discard the temporary state. This prevents partial state corruption.
2. **Alternatively: checkpoint and rollback.** Before checking each input, take a snapshot of the relevant persistent tables (symbol count, function table state, breed table state). If checking fails, rollback to the snapshot. This is cheaper than copying but more error-prone.
3. **Alternatively: separate "proposed" scope.** Push a new scope for the current input. If checking fails, pop the scope (discarding all new symbols). If checking succeeds, merge the scope's contents into the persistent global scope. This leverages the existing scope stack mechanism.
4. **Ensure the compiler also does not emit globals on error.** If the checker passes but the compiler fails, the globals should not be partially defined. The VM should only see the effects of a fully successful compile+execute cycle.
5. **Test the sequence: bad input, good input, good input.** Verify that a type error in input 2 does not prevent correct execution of input 3.

**Warning signs:**
- After a type error, variables from that input appear in tab completion but crash when used
- After a parse error, subsequent valid inputs fail with mysterious checker errors
- The REPL becomes "stuck" after an error, requiring restart

**Phase to address:**
Error recovery phase, after basic checker persistence works. This is a refinement that makes the REPL usable in practice.

---

### Pitfall 6: Compiler and Checker State Desynchronization -- Checker Knows About a Variable the Compiler Does Not, or Vice Versa

**What goes wrong:**
The checker and compiler maintain SEPARATE representations of the program's state. The checker has: `SymbolTable` (variable names + types), `Table functions` (function signatures), `Table breeds` (breed definitions). The compiler has: `Compiler.locals[]` (local variables by stack slot), `breed_registry` (breed field info). The VM has: `vm.globals` (runtime values by name). If these three representations disagree, chaos ensues.

Example: the checker thinks `x` is an `int` (from its symbol table), but the compiler emitted `OP_DEFINE_GLOBAL "x"` with a `float` value, and the VM's globals table stores a `float`. The checker will approve `x + 1` (int arithmetic) but the VM will perform float arithmetic at runtime. Or worse: the checker allows an operation that the VM cannot perform.

**Why it happens:**
In batch mode, the pipeline is sequential: parser -> checker -> compiler -> VM. Each stage trusts the previous one. There is no persistent state to desynchronize. But in REPL mode, all three stages maintain persistent state that must stay consistent across inputs. Any bug in synchronization creates silent type safety violations.

**How to avoid:**
1. **Single source of truth for names.** The globals table in the VM should be the authoritative record of what exists. The checker's persistent state should mirror it.
2. **Atomic input processing.** Process each REPL input as an atomic unit: parse -> check -> compile -> execute. Only commit persistent state (in checker, compiler, and VM) if ALL stages succeed.
3. **Do not add to the checker's persistent state until the VM successfully executes.** This means checking happens against a speculative state, and the actual commitment happens after `vm_interpret()` returns `INTERPRET_OK`.
4. **Use names, not slot indices, for cross-input references.** In REPL mode, variables are globals (name-based), not locals (index-based). This eliminates the possibility of slot index confusion between separately-compiled inputs.
5. **Test: define a function, check its type, redefine with a different signature, verify checker uses the new signature.**

**Warning signs:**
- Type checker approves code that crashes at runtime
- Runtime values have different types than what the checker recorded
- Redefinition updates the checker but not the VM, or vice versa

**Phase to address:**
Architecture design phase, before any implementation. The integration model between checker, compiler, and VM must be decided upfront.

---

### Pitfall 7: Source String Lifetime -- Checker and Error Reporter Hold Pointers Into Freed Input Buffers

**What goes wrong:**
Token `start` pointers in the AST, checker error messages, and diagnostic formatting all reference the original source string. In `repl_execute()`, the source string is the `full_input` parameter. After the function returns, `full_input` is freed (`free(full_input)` at line 348 in `repl.c`). If any persistent checker state (symbols, function signatures) holds Token values with `start` pointers into the freed source, future accesses to those symbols produce use-after-free.

The checker stores `FunctionSignature.name` (a `const char*` pointing into the source), `BreedInfo.name` and `BreedInfo.field_names` (same), and `Symbol.decl_line`/`decl_column` (safe, just integers). When these signatures persist across inputs, the name pointers dangle.

**Why it happens:**
In batch mode, the source string outlives all compilation phases -- it is read once and kept until the program finishes. In REPL mode, each input has its own short-lived source string. Persistent state that holds pointers into these strings must either copy the string data or reference interned strings that outlive the input.

**How to avoid:**
1. **Copy all name strings into the session arena.** When creating a persistent `FunctionSignature` or `BreedInfo`, copy the name string into the long-lived session arena: `sig->name = arena_strndup(session_arena, token.start, token.length)`.
2. **Or: use the string interning table.** Pepper already has `intern_table_init()` for string interning. Intern all persistent names: `sig->name = intern_string(token.start, token.length)`. Interned strings live until `intern_table_free()` at REPL exit.
3. **Audit every `const char*` in persistent checker state.** Any pointer that is stored past the lifetime of a single `check_repl()` call must reference copied or interned data, never the raw source buffer.
4. **Tokens in persistent data should store copied names.** Do NOT store `Token` structs in persistent data (their `start` pointer will dangle). Store `const char* name` + `int name_len` where the name points to interned/copied data.

**Warning signs:**
- ASan reports use-after-free when checking input N+1 and accessing function signatures from input N
- Garbled function names in error messages
- Crash when tab completion accesses function names from previous inputs

**Phase to address:**
Must be solved at the same time as checker state persistence (Pitfall 2). Every data structure that persists must use safe string storage.

---

## Moderate Pitfalls

Issues that cause significant bugs or degraded UX but are recoverable without architectural changes.

---

### Pitfall 8: Multi-Line Input Detection Fails for Breed Definitions, Pattern Matching, and Nested Blocks

**What goes wrong:**
The current `check_multiline()` function in `repl.c` uses a simple heuristic: trailing colon means "block continues until empty line," unbalanced brackets/parens/braces means "expression continues." This misses several cases:
- A breed definition (`breed Dog:`) with methods that themselves contain multi-line bodies (nested blocks)
- An `esniff` after a `sniff` block (the user enters an empty line to end the sniff block, but the esniff should continue)
- Pattern matching (`dig x:` / `bone ...`) with multiple arms
- A function defined inside a function (nested `fn`)

Users will enter partial definitions and get parse errors instead of continuation prompts.

**Why it happens:**
The multi-line detection is purely syntactic (character scanning). It has no knowledge of Pepper's grammar. A proper multi-line detection would need to attempt parsing and detect "incomplete" parse results, not just scan for colons and brackets.

**How to avoid:**
1. **Parse-based multi-line detection.** Instead of character scanning, attempt to parse the input. If the parser produces an "unexpected EOF" error (not a syntax error), the input is incomplete and needs continuation lines. This is how many production REPLs work (Python, Ruby).
2. **Add an "incomplete" result to the parser.** Extend `ParseResult` with an `is_incomplete` flag that the parser sets when it hits EOF while expecting more tokens (e.g., inside a block, after a colon, inside brackets). This distinguishes "incomplete input" from "syntax error."
3. **Preserve the trailing-colon heuristic as a fast path.** If the input ends with `:`, it is definitely incomplete. If brackets are unbalanced, it is definitely incomplete. For other cases, fall back to the parse-based check.
4. **Handle the empty-line terminator carefully.** Two consecutive empty lines should always end multi-line input, even if the parse is incomplete. This gives users an escape hatch from deeply nested blocks.

**Warning signs:**
- Breed definitions with methods produce parse errors in the REPL
- Nested if/else blocks cannot be entered
- Pattern matching blocks are rejected

**Phase to address:**
Multi-line input phase, after basic state persistence works.

---

### Pitfall 9: Breed Instance Fields From Previous Inputs Reference Stale Breed Metadata

**What goes wrong:**
A user defines `breed Dog:` with fields `name: str` and `age: int` in input 1. In input 2, they create `let d = Dog("Rex", 5)`. The compiler needs to know Dog's field count and field names to generate the correct `OP_CLASS` and `OP_SET_PROPERTY` opcodes. If the compiler's `breed_registry` was reset between inputs, it does not know about Dog.

Even worse: if the user redefines `breed Dog:` with different fields in input 3, existing instances created in input 2 still have the old field layout in the VM. Accessing field `age` on an old instance by index would read the wrong slot if the field order changed.

**Why it happens:**
The compiler's `breed_registry` is a compile-time data structure that maps breed names to field counts and names. Like the checker's tables, it was designed for single-program compilation and is not persisted. The VM stores breed instances with fields in a `Table` (name-based, not index-based), which is actually safer than slot-based access for this scenario.

**How to avoid:**
1. **Persist the breed registry across REPL inputs.** Like the checker's `breeds` table, the compiler's breed registry must survive between inputs.
2. **Use name-based field access (not index-based) for breeds.** Pepper already uses `OP_GET_PROPERTY`/`OP_SET_PROPERTY` with name constants, and the VM does `table_get` by name on the instance's field table. This means field reordering in a breed redefinition does NOT break existing instances -- they still have their named fields.
3. **Document that redefining a breed does not update existing instances.** If a user changes Dog's fields, old Dog instances keep their original fields. New instances get the new fields. This matches Python/Ruby class redefinition semantics.
4. **Consider forbidding breed redefinition in v1.2.** This simplifies the implementation significantly. If the user tries to redefine a breed, emit an error: "breed 'Dog' already defined in this session." They can restart the REPL to redefine breeds. This is a pragmatic restriction.

**Warning signs:**
- Creating an instance of a breed defined in a previous input crashes or produces "unknown breed" errors
- Breed method calls fail after the breed was defined in a different input
- Field access on an instance returns wrong values after breed redefinition

**Phase to address:**
Breed persistence phase, after basic variable and function persistence works.

---

### Pitfall 10: Object Lifetime Confusion -- ObjFunction From Previous Input Referenced by VM but ObjClosure Not Retained

**What goes wrong:**
When the REPL compiles a function definition, it creates an `ObjFunction` (heap-allocated, on the VM's object list). The VM executes it, and if the function is stored as a global, the `ObjClosure` wrapping it is stored in `vm.globals`. But if the function references objects from the compilation (constant pool strings, nested function objects), those objects must also survive.

The risk: the constant pool of a previous input's `ObjFunction` references `ObjString` objects. If those strings are freed (e.g., because no other reference holds them), the function's bytecode references dangling pointers. Since the REPL's per-input arena is destroyed, any arena-allocated data that the compiled function references is also gone.

**Why it happens:**
In batch mode, the entire object graph is freed together at program exit. In REPL mode, objects from different inputs coexist and have independent lifetimes. Pepper uses reference counting, so objects are freed when their ref count hits zero. But the constant pool of an `ObjFunction` is a `DynArray` of `Value` entries, and it is unclear whether each `Value` in the constant pool is retained.

**How to avoid:**
1. **Ensure all constants in an ObjFunction's chunk are properly retained.** When creating an `ObjFunction`, every `OBJ` value in its constant pool must be retained. When the function is freed, every `OBJ` constant must be released.
2. **The ObjFunction itself must be retained when stored as a global.** The `ObjClosure` wrapping it already holds a reference. Verify that storing a closure in `vm.globals` retains it.
3. **Do not store arena-allocated data in ObjFunction.** The `ObjFunction` and its chunk must be fully heap-allocated. The constant pool is already a `DynArray` (heap), and its `Value` entries contain heap objects (`ObjString*`). The source string referenced by the chunk for debugging must be copied to the heap, not left pointing at the per-input arena.
4. **Audit the `ObjFunction->name` pointer.** This is an `ObjString*` -- it is heap-allocated and reference counted, so it survives. Verify this for all function names.

**Warning signs:**
- Calling a function defined in a previous input produces garbled output or crashes
- ASan reports use-after-free in the VM's `run()` loop when executing code from previous inputs
- Disassembling a function shows corrupted constant pool entries

**Phase to address:**
Must be verified when implementing function persistence. Add tests that define a function in input 1 and call it in input 10 (with many intervening inputs to trigger memory pressure).

---

### Pitfall 11: REPL Expression Display (=> prefix) Interacts Poorly With Type Checking

**What goes wrong:**
The REPL currently detects "displayable expressions" by checking if the AST is a single expression statement (repl.c line 259). It then checks `vm->has_last_result` after execution to display `=> value`. When the type checker is enabled, expression statements that fail type checking should NOT display a result. But if the checker runs, reports an error, and the REPL still tries to display `=> `, it shows stale results from the previous successful input.

Additionally, the compiler's `compile_repl()` mode keeps expression values on the stack (no `OP_POP`). If the type checker rejects the expression but the REPL somehow continues to compilation, the stack may have unexpected values.

**Why it happens:**
The "skip on error" logic currently only checks `pr.had_error` (parse error) and `comp.had_error` (compile error). With the checker added, there is a new error pathway: type checking failure. The REPL flow must be updated to: parse -> check -> if check fails, skip compile/execute -> display errors.

**How to avoid:**
1. **Gate compilation on checker success.** After running the checker, check `cr.had_error`. If true, print type errors and skip compilation/execution entirely.
2. **Clear `vm->has_last_result` before each input.** Set `vm->has_last_result = false` at the start of `repl_execute()`, not just when `OP_RETURN` runs. This prevents stale results from displaying.
3. **Handle the "type error in expression" case.** If the user types `1 + "hello"`, the checker reports a type error. The REPL should display the error, show no `=> ` result, and wait for the next input.
4. **Test: type error followed by valid expression.** Verify `=> ` shows the correct value for the valid expression, not the stale value from before the error.

**Warning signs:**
- `=> <garbage>` displayed after a type error
- Expression results from previous inputs bleeding through after errors
- Type-checked expressions showing results that contradict the inferred type

**Phase to address:**
REPL integration phase, after checker is working but before final polish.

---

## Technical Debt Patterns

Shortcuts that seem reasonable but create long-term problems.

| Shortcut | Immediate Benefit | Long-term Cost | When Acceptable |
|----------|-------------------|----------------|-----------------|
| Skip type checking in REPL (current v1.0/v1.1 approach) | Avoids cross-input state tracking complexity | Users get runtime errors instead of compile-time errors; no type safety in REPL | Was acceptable for v1.0/v1.1; must be fixed in v1.2 |
| Copy entire checker state on every input (brute force persistence) | Simple rollback on error | O(n) memory growth per input; slow for sessions with many definitions | Never -- scales badly and masks the real design problem |
| Store type information as strings instead of structured PepperType | Avoids arena lifetime issues | Cannot do type comparisons, compound type nesting breaks, type errors are poor quality | Never -- defeats the purpose of a type checker |
| Allow unchecked execution after type errors (warn but run anyway) | User can see runtime behavior despite type issues | Undermines type safety guarantees; users learn to ignore type errors | Only for a temporary "lenient mode" flag, not as default behavior |
| Hard-code REPL-mode checks throughout the codebase (if repl_mode scattered everywhere) | Quick to implement each special case | Maintenance burden grows linearly with special cases; easy to miss a case | Acceptable for 2-3 cases; beyond that, use proper abstraction (separate REPL checker/compiler API) |

## Integration Gotchas

Common mistakes when connecting checker state, compiler state, and VM state for REPL persistence.

| Integration | Common Mistake | Correct Approach |
|-------------|----------------|------------------|
| Checker -> Compiler | Checker adds symbol to persistent table, compiler does not emit OP_DEFINE_GLOBAL | Checker and compiler must agree on what "defining a global" means; use same name registry or communicate via the AST |
| Compiler -> VM | Compiler emits OP_DEFINE_GLOBAL for a name that already exists in vm.globals from a previous input | OP_DEFINE_GLOBAL should overwrite (not error) in REPL mode, matching clox's lenient global semantics |
| VM -> Checker | VM successfully executes and stores a value, but checker never committed the type info because error recovery rolled back | Only commit checker state AFTER vm_interpret returns INTERPRET_OK |
| Checker -> Checker (across inputs) | New input's pass 1 re-registers builtins, overwriting previously accumulated signatures | Register builtins once at session start; skip in subsequent inputs |
| Compiler -> Compiler (across inputs) | breed_registry from previous inputs is gone; new input cannot compile breed instantiation | Persist breed_registry across inputs or use VM globals to reconstruct breed info |
| Arena -> Everything | Session arena grows without bound as more definitions accumulate | Either accept bounded growth (REPL sessions are short) or implement arena paging with a linked list of blocks |

## Performance Traps

Patterns that work for short sessions but degrade over time.

| Trap | Symptoms | Prevention | When It Breaks |
|------|----------|------------|----------------|
| Linear scan of checker symbol table for every identifier lookup | Slow type checking on inputs late in a long session | Use hash table for global symbols (already done via Table) | 1000+ accumulated definitions |
| Re-registering all builtins on every input | Constant overhead per input | Register once at session start | Noticeable with 20+ builtins and sub-millisecond input expectations |
| Accumulating constant pools across many ObjFunctions | Memory grows linearly with input count | Accept for REPL (sessions are finite); each ObjFunction already manages its own constants | 10,000+ inputs in a single session (unlikely) |
| String interning table grows monotonically | Memory for every unique string ever entered, never freed | Accept for REPL (sessions are finite); intern table freed at exit | Extremely long sessions generating many unique strings |

## UX Pitfalls

Common user experience mistakes specific to REPL type checking.

| Pitfall | User Impact | Better Approach |
|---------|-------------|-----------------|
| Type error message references source line that user can no longer see (from 20 inputs ago) | User cannot understand the error | Always show the current input's source in error messages; for cross-input errors, show the relevant symbol name and its definition location ("'x' was defined as int in a previous input") |
| Checker rejects valid-at-runtime code because persistent state is wrong | User loses trust in the type checker | Ensure persistent state is always consistent with VM state; never have checker reject code the VM would execute correctly |
| No way to inspect what the checker thinks the types are | User cannot debug type errors from previous definitions | Add a REPL command (e.g., `:type x`) that shows the checker's stored type for a name |
| Breed redefinition silently uses old definition | User confused why new fields are not working | Either reject redefinition with a clear message, or explicitly confirm "breed Dog redefined with N fields" |
| Long multi-line input fails at the very end due to type error, user must retype everything | Extremely frustrating for breed definitions and functions | Preserve the multi-line input in history so up-arrow recalls the full block for editing |

## "Looks Done But Isn't" Checklist

Things that appear complete but are missing critical pieces for REPL completeness.

- [ ] **Variable persistence:** Works for primitives but not for objects (closures, instances, arrays) -- verify heap objects survive across inputs
- [ ] **Function persistence:** Function can be called but its closure captures are wrong -- verify upvalue chain is valid across inputs
- [ ] **Breed persistence:** Breed can be instantiated but methods fail -- verify method closures are retained and callable
- [ ] **Type checking:** Checker runs without errors but gives wrong types -- verify checker state matches VM state after every successful input
- [ ] **Error recovery:** First error is caught but second input fails mysteriously -- test 3+ input sequences with errors at different positions
- [ ] **Multi-line input:** Simple blocks work but nested blocks fail -- test breed-with-methods, function-with-inner-function, if-inside-loop
- [ ] **Module imports in REPL:** `retrieve math` works but imported names are not visible in subsequent inputs -- verify module exports persist in VM globals
- [ ] **Tab completion:** Shows native builtins but not user-defined globals -- verify completion callback reads from the correct table after migration to globals

## Recovery Strategies

When pitfalls occur despite prevention, how to recover.

| Pitfall | Recovery Cost | Recovery Steps |
|---------|---------------|----------------|
| Arena lifetime mismatch (dangling pointers in checker state) | MEDIUM | Introduce session arena; copy all persistent data to it; audit every pointer in persistent structures |
| Locals-not-globals (stack wiped between inputs) | HIGH | Add OP_DEFINE_GLOBAL/OP_SET_GLOBAL opcodes; change compiler to emit globals for REPL top-level; update identifier resolution |
| Checker/VM state desynchronization | MEDIUM | Add assertion checks after each input: for every name in checker's symbol table, verify it exists in vm.globals; for every name in vm.globals (non-native), verify it exists in checker |
| Error recovery poisoning | LOW | Implement checkpoint/rollback for checker state; wrap each input's checking in a savepoint |
| Source string lifetime (dangling name pointers) | MEDIUM | Find-and-replace all raw source pointers in persistent state with interned or arena-copied strings |
| Multi-line detection failures | LOW | Replace character-scanning heuristic with parse-based incompleteness detection; keep heuristic as fast path |

## Pitfall-to-Phase Mapping

How roadmap phases should address these pitfalls.

| Pitfall | Prevention Phase | Verification |
|---------|------------------|--------------|
| 1: Locals die between inputs | Phase 1: State Persistence Architecture | Define variable in input 1, access in input 2 -- works |
| 2: Arena lifetime mismatch | Phase 1: State Persistence Architecture | Define function in input 1, call in input 100 -- no ASan errors |
| 3: Two-pass assumes complete program | Phase 2: Incremental Type Checking | Define function in input 1, call from input 2 -- type checks correctly |
| 4: Redefinition rejected | Phase 2: Incremental Type Checking | Redefine variable with different type in REPL -- no error |
| 5: Error poisons session | Phase 3: Error Recovery | Type error in input 2, valid input 3 -- input 3 works correctly |
| 6: Checker/compiler/VM desync | Phase 1 + Phase 2 (design upfront) | After every input, checker types match runtime values |
| 7: Source string dangling pointers | Phase 1: State Persistence Architecture | ASan clean after 50-input REPL session |
| 8: Multi-line detection failures | Phase 4: Multi-line Input | Enter breed with methods in REPL -- continuation prompt works |
| 9: Stale breed metadata | Phase 2: Incremental Type Checking | Define breed in input 1, instantiate in input 2 -- works |
| 10: ObjFunction lifetime | Phase 1: State Persistence Architecture | Define function in input 1, call in input 10 -- no crash |
| 11: Expression display with type checking | Phase 3: Error Recovery / Integration | Type error shows error, not stale `=> ` result |

## Sources

- [Crafting Interpreters - Global Variables](https://craftinginterpreters.com/global-variables.html) -- HIGH confidence, clox global variable design for REPL mode, OP_DEFINE_GLOBAL/OP_SET_GLOBAL/OP_GET_GLOBAL opcodes, lenient redefinition semantics
- [Crafting Interpreters - Local Variables](https://craftinginterpreters.com/local-variables.html) -- HIGH confidence, local vs global compilation model, stack-based variable resolution
- [Crafting Interpreters - Statements and State](https://craftinginterpreters.com/statements-and-state.html) -- HIGH confidence, REPL redefinition rationale ("it's nice to not have to mentally track which variables you've already defined")
- [From Tree-Walker to Bytecode VM: Compiling Lattice](https://tinycomputers.io/posts/from-tree-walker-to-bytecode-vm-compiling-lattice.html) -- MEDIUM confidence, REPL globals persistence pattern, compile_repl() differences from file compilation, enum/type registry persistence across REPL iterations
- [Secrets of the Scala REPL](https://www.russellspitzer.com/2018/03/27/Secrets-of-the-Scala-REPL/) -- MEDIUM confidence, Scala REPL wrapping each input, hidden constructor parameters from REPL context, pitfalls with reflection-based code
- [Scala REPL Overview](https://docs.scala-lang.org/overviews/repl/overview.html) -- MEDIUM confidence, compilation of each line independently, automatic import of previous results
- [Making GHCi Scale Better and Faster](https://wiki.haskell.org/Making_GHCi_scale_better_and_faster) -- MEDIUM confidence, incremental recompilation challenges, cross-module dependency issues
- [Untangling Lifetimes: The Arena Allocator (Ryan Fleury)](https://www.rfleury.com/p/untangling-lifetimes-the-arena-allocator) -- HIGH confidence, permanent vs scratch arena pattern, lifetime scope mismatches
- [Arena Allocator Tips and Tricks (Chris Wellons)](https://nullprogram.com/blog/2023/09/27/) -- HIGH confidence, arena design patterns for long-lived vs transient data
- [HN Discussion: Statically Typed REPLs](https://news.ycombinator.com/item?id=27060558) -- LOW confidence, community discussion on REPL-driven development in statically typed languages, type-change-on-redefinition challenges
- [Julia Variable Redefinition Discussion](https://discourse.julialang.org/t/how-to-re-define-a-variable-completely/100322/36) -- LOW confidence, real-world user frustration with inability to redefine variables in a statically typed REPL
- [Error Recovery Strategies in Compiler Design](https://www.geeksforgeeks.org/error-recovery-strategies-in-compiler-design/) -- LOW confidence, panic mode recovery, synchronization tokens
- Pepper source code inspection: `src/repl/repl.c`, `src/checker/checker.h`, `src/checker/checker.c` (lines 179-342 for internal state, 3413-3440 for check_program, 238-256 for symbol table), `src/compiler/compiler.h`, `src/compiler/compiler.c` (lines 428-562 for variable compilation, 489-514 for identifier resolution), `src/vm/vm.h`, `src/vm/vm.c` (lines 2881-2905 for vm_interpret, 1582-1612 for OP_RETURN, 1450-1461 for OP_GET_GLOBAL), `src/common/arena.h` -- HIGH confidence, direct codebase analysis

---
*Pitfalls research for: Pepper v1.2 REPL Completeness -- incremental type checking and persistent state*
*Researched: 2026-02-26*
