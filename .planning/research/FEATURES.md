# Feature Research: REPL Completeness

**Domain:** Interactive REPL for statically-typed compiled language (Pepper v1.2)
**Researched:** 2026-02-26
**Confidence:** HIGH (primary sources: GHCi, Python, Scala, evcxr docs + Pepper source analysis)

## Scope

This document covers ONLY the features needed to make Pepper's REPL a first-class execution environment. Everything from v1.0/v1.1 (the language itself, the basic REPL loop, linenoise, history, tab completion, multi-line via trailing colon) is already shipped.

**Core problem:** The REPL currently skips type checking entirely and loses all user-defined state (variables, functions, breeds) between inputs because `vm_interpret()` resets the stack on every call and the compiler treats all top-level declarations as stack locals.

---

## Feature Landscape

### Table Stakes (Users Expect These)

Features users assume a "complete" REPL has. Missing these = REPL feels like a toy.

| Feature | Why Expected | Complexity | Notes |
|---------|--------------|------------|-------|
| **Cross-input variable persistence** | Defining `let x = 5` then using `x` on the next line is the fundamental REPL contract. Every REPL (Python, GHCi, Scala, Node, evcxr) does this. | HIGH | Currently broken: `vm_interpret()` resets `vm->stack_top = vm->stack` on each call (vm.c line 2886), destroying all locals. Top-level variables are compiled as stack locals via `add_local()` (not globals), so they vanish between inputs. Must promote top-level REPL locals to `vm->globals` table. Requires new `OP_SET_GLOBAL` opcode (currently only `OP_GET_GLOBAL` exists). |
| **Cross-input function persistence** | Defining `fn add(a: int, b: int): int` then calling `add(1, 2)` on the next input. | HIGH | Same root cause as variable persistence. Functions are `ObjClosure` values stored in stack-local slots. The closure *object* survives on the heap (tracked in `vm->objects` list) but the *reference* on the stack is wiped. Must store function references in `vm->globals`. |
| **Cross-input breed persistence** | Defining `breed Dog:` then instantiating `Dog("Rex")` on the next input. Breeds/structs/classes must persist like functions. | HIGH | Same mechanism as functions -- `ObjClass` lives on heap but stack reference is lost. Breeds also need field info tracked across inputs for the compiler's breed registry (currently a static linked list of `BreedFieldInfo` freed after each `compile()` call). |
| **Type checking in REPL mode** | A statically-typed REPL without type checking is a lie. GHCi, Scala REPL, Swift REPL, evcxr all type-check every input. Users expect compile-time errors for `let x: int = "hello"`. | HIGH | Currently `check()` is skipped entirely (repl.c line 276: "Skip type checking in REPL mode"). The `Checker` struct holds `SymbolTable`, `Table functions`, `Table breeds` -- all freed after each `check()` call. Need a persistent `CheckerState` that survives across inputs, tracking: (1) variable types in global scope, (2) function signatures, (3) breed definitions with fields and methods. |
| **Multi-line blocks: all constructs** | `fn`, `breed`, `sniff`, `loop`, `dig/bone` blocks entered interactively. Users paste or type multi-line code and expect it to work. | LOW | Current `check_multiline()` detects trailing colon and collects continuation lines until empty line. Also handles unbalanced brackets/parens. Works for most cases. Edge cases to test: nested blocks, multi-clause `dig/bone`, breed with multiple tricks. |
| **Expression result auto-display** | Typing `2 + 3` shows `=> 5`. Every REPL does this. | DONE | Already implemented: `is_displayable_expr` detection + `vm->last_result` + `value_print()`. |
| **Error recovery: continue after errors** | A parse error or type error on one input should not kill the session. | DONE | Already works: `repl_execute()` returns on error, REPL loop continues. |
| **History within session** | Up-arrow recalls previous inputs. | DONE | Already implemented via linenoise `linenoiseHistoryAdd()`. |
| **Tab completion of user definitions** | Tab-completing user-defined variable/function names. | PARTIAL | Currently reads from `vm->globals` table in `completion_callback()`. Once user definitions are promoted to globals, this will automatically work for all user definitions without additional code. |
| **Consistent behavior with script mode** | Anything that works in a `.pepper` file should work identically in the REPL. No "REPL dialect." | MEDIUM | Requires careful testing of all language features in REPL context. The key constraint is that the REPL processes one input at a time, but the language has constructs that span multiple lines (already handled by multi-line). Main gap: module imports (`retrieve`) and top-level declarations should behave the same. |

### Differentiators (Competitive Advantage)

Features that would make Pepper's REPL stand out. Not required for v1.2, but valuable.

| Feature | Value Proposition | Complexity | Notes |
|---------|-------------------|------------|-------|
| **Variable redefinition (shadowing)** | `let x = 5` then later `let x = "hello"` -- the new binding shadows the old with a new type. GHCi, Python, Scala, evcxr all allow this. Essential for iterative exploration. | MEDIUM | Overwrite the globals table entry with the new value and update the checker state's symbol type. GHCi keeps old bindings accessible via qualified names (e.g., `Ghci1.x`); Pepper can simply replace. This is the natural behavior when both the VM globals table and checker state are mutable. |
| **Function redefinition** | Redefine `fn add(...)` with a new implementation. GHCi, Scala, Clojure all support this. Critical for iterative development. | MEDIUM | Overwrite the function's entry in both `vm->globals` and checker's `functions` table. Previous callers that captured the old closure as a first-class value will still reference the old version (this is correct -- same behavior as Python/GHCi). |
| **Breed redefinition** | Redefine a breed with new fields/methods. | HIGH | Allow redefinition but existing instances retain old field layout. GHCi shadows old type definitions (old instances keep old type via qualified name). For Pepper: replace breed in checker's `breeds` table and `vm->globals`, but existing instances of the old breed remain as-is. Must also update compiler's persistent breed registry. |
| **`:type` introspection command** | Type `:type expr` to see the type without evaluating. GHCi's `:type` is beloved. For a statically-typed language, this is the killer REPL feature. | MEDIUM | Requires parsing the expression, running the persistent checker on it, and printing the resulting `PepperType` via `type_name_full()` instead of compiling/executing. Straightforward once the persistent checker state exists. |
| **`:info` definition introspection** | Type `:info Dog` to see breed fields, methods, parent type. Type `:info add` to see function signature. | MEDIUM | Query the persistent checker state's `breeds` and `functions` tables. Format and display the stored `BreedInfo` or `FunctionSignature`. |
| **Underscore (`_`) last-result variable** | `_` holds the last expression result. Node.js, IPython, GHCi, evcxr all have this. Convenient for chaining exploratory computations. | LOW | Already have `vm->last_result`. Add a synthetic variable `_` in both the globals table and checker state, updated after each expression evaluation. |
| **`:clear` / `:reset` command** | Reset all REPL state without restarting. Fresh start for a new exploration. | LOW | Re-initialize `vm->globals` (preserving native functions), clear persistent checker state, reset breed registry. |
| **Multi-line with indentation tracking** | Instead of requiring empty-line termination for blocks, detect block completion by indentation level returning to baseline (like Python 3.13+ REPL and MicroPython). | MEDIUM | Current approach: trailing colon triggers multi-line, empty line ends it. Enhanced approach: track indentation depth, block ends when indentation returns to column 0. This matches Pepper's indentation-based syntax more naturally. MicroPython uses "two consecutive blank lines" as termination signal. |

### Anti-Features (Commonly Requested, Often Problematic)

Features that seem good but create problems in a statically-typed compiled REPL.

| Feature | Why Requested | Why Problematic | Alternative |
|---------|---------------|-----------------|-------------|
| **Full type inference in REPL** | "I don't want to write types in the REPL, it's tedious" | Pepper's design choice is explicit static typing. Adding inference for REPL-only would create two dialects -- code that works in REPL but not in scripts. GHCi can do this because Haskell has inference everywhere. Mypy explicitly flags variable redefinition with type changes as an error. | Keep explicit types. The REPL should match script behavior exactly. `let x: int = 5` in REPL, same as in a script. |
| **Hot-reloading of script files** | "`:load file.pepper` and have it update the REPL state" | Module execution already runs in a fresh temporary VM (a key decision in PROJECT.md). Merging file-loaded state into REPL state creates complex ownership/lifetime issues. File-scoped names may conflict with REPL-scoped names. | Support `retrieve` (import) in REPL instead. Module system already works. Keep file execution and REPL as separate contexts. |
| **Persistent history across sessions** | "Save REPL history to disk and restore on startup" | Adds file I/O, XDG/AppData path resolution, file format concerns, corruption handling. Marginal value for a language REPL at this stage. | In-session history (already works) is sufficient for v1.2. Cross-session persistence is a v2+ nice-to-have. |
| **Syntax highlighting in REPL** | "Colorize keywords, strings, numbers in the input line" | Requires terminal capability detection, ANSI escape code handling, integration with linenoise (limited support), Windows compatibility concerns (fgets fallback has no color support). | Defer to v2+. Dog emoji prompt provides visual personality. |
| **Debugger integration** | "Set breakpoints, step through code in the REPL" | GHCi and Swift REPL (via LLDB) have this, but it is enormous scope. Requires debug info in bytecode, breakpoint opcodes, step/continue commands, variable inspection at arbitrary frames. | Out of scope for v1.2. The REPL itself is already a debugging tool (inspect values interactively). |
| **Undo last input (`:undo`)** | "Oops, I redefined x wrong, undo that" | Requires snapshotting VM state (globals table, heap objects) before each input. Heap snapshots with reference counting are expensive and error-prone. Clang-repl has `%undo` but it works because LLVM JIT can unload compiled code. | Just redefine the variable/function. The REPL is iterative by nature. Offer `:reset` for full cleanup instead. |
| **Autocompletion of methods on typed values** | "Type `x.` and see available methods for x's type" | Requires knowing the type of `x` at the cursor position, which means running the checker on partial, possibly invalid input. Partial-input checking is significant complexity and fragile. | Tab-complete variable/function names (already works). Method completion is a v2+ IDE-level feature. |

---

## How Other REPLs Solve These Problems

### State Persistence Mechanisms (Surveyed)

Every REPL stores top-level definitions in a persistent namespace that survives between inputs. The mechanism varies but the principle is universal.

| REPL | Persistence Mechanism | Type Tracking |
|------|----------------------|---------------|
| **Python** | `__main__.__dict__` (module globals dictionary). Each input compiled with `compile(code, "single")` and executed via `exec()` against the module dict. | Dynamic -- no type tracking needed at REPL level. |
| **GHCi** | Interactive context with shadowing. New bindings shadow old ones (old accessible via qualified name like `Ghci1.x`). Temporary bindings lost on `:load`/`:reload`. | Full Hindley-Milner type inference per input. Types displayed with `:type`. |
| **Scala REPL** | Each line compiled as method in synthetic object. Previous objects imported via auto-generated imports. `-Yrepl-class-based` switch controls wrapping in objects vs classes. | Full Scala type checking per input. Previous types available via import chain. |
| **evcxr (Rust)** | `HashMap<String, Box<Any>>` in runtime crate. Variables serialized into map after execution, deserialized before next execution. Each input compiled to `.so`, dynamically loaded. | Uses rust-analyzer for type inference. Falls back to asking user for explicit type annotation. Previously tried using compilation errors to discover types. |
| **Clang-Repl** | Incremental AST consumer. JIT-compiled functions accumulate in process memory. `LastValue` class member holds last expression result. | Full Clang type checker on incremental translation units. |
| **Swift REPL** | LLDB expression context. Variables persist in debugger memory space. | Full Swift type checker via compiler integration with LLDB. |

### Multi-Line Input Patterns (Surveyed)

| REPL | Multi-Line Mechanism |
|------|---------------------|
| **Python** | Colon triggers continuation prompt (`...`). Empty line terminates block. Python 3.13+ adds auto-indentation. |
| **GHCi** | `:{` / `:}` delimiters for explicit multi-line. `:set +m` enables auto-detection: incomplete statements continue, empty line terminates. |
| **Scala** | `:paste` command for multi-line entry. `:paste -raw` disables wrapping for package definitions. |
| **evcxr** | Automatic block detection via `syn` crate parsing. |
| **MicroPython** | Auto-indent; two consecutive all-whitespace lines terminate the block. |
| **Pepper (current)** | Trailing colon or unbalanced brackets trigger continuation (`...> ` prompt). Empty line terminates colon-triggered blocks. Bracket-triggered blocks end when brackets balance. |

### Expression Display Patterns (Surveyed)

| REPL | Display Behavior |
|------|-----------------|
| **Python** | Non-None expression results auto-printed via `repr()`. Assignments produce no output. `_` holds last result. |
| **GHCi** | Expression results printed via `Show` typeclass. `:set +t` shows type alongside value. |
| **Node.js** | All expression results auto-printed. `undefined` results shown. `_` holds last result. |
| **Scala** | Results printed with inferred name (`res0`, `res1`, ...) and type. |
| **Clang-Repl** | Expressions without trailing semicolon trigger "Automatic Printf" -- prints value and type. |
| **Pepper (current)** | Single expression statements display as `=> value`. `bark()` calls excluded (they print their own output). |

### Redefinition Behaviors (Surveyed)

| REPL | Redefinition Behavior |
|------|----------------------|
| **Python** | Overwrite. `x = 5; x = "hello"` -- dynamically typed, no conflict. |
| **GHCi** | Shadow. Old binding exists with qualified name (`Ghci1.x`). `:show bindings` shows only unshadowed. New binding can have different type. |
| **Scala** | Shadow via import chain. Each input is a new synthetic object. Previous definitions accessible but shadowed. |
| **evcxr** | Overwrite in HashMap. New type replaces old. If type inference fails, user must annotate. |
| **Clang-Repl** | `%undo` to reverse previous input. Redefinition behavior follows C++ rules (not directly supported -- new declaration in new TU). |

---

## Feature Dependencies

```
[OP_SET_GLOBAL opcode]
    |
    +--required by--> [Promote top-level locals to globals in REPL mode]
                          |
                          +--enables--> [Cross-input variable persistence]
                          +--enables--> [Cross-input function persistence]
                          +--enables--> [Cross-input breed persistence]
                          +--enables--> [Tab completion of user definitions] (automatic)
                          +--enables--> [_ last-result variable]

[Persistent CheckerState]
    |
    +--requires--> [Cross-input variable persistence in VM]
    |                  (checker must validate against what VM actually has)
    |
    +--enables--> [Type checking in REPL mode]
    +--enables--> [:type introspection command]
    +--enables--> [:info introspection command]
    +--enables--> [Variable redefinition with type change]
    +--enables--> [Function redefinition]
    +--enables--> [Breed redefinition]

[Persistent breed registry for compiler]
    |
    +--required by--> [Cross-input breed persistence]
    |                     (compiler needs field info to construct breeds from prior inputs)
    +--requires--> [Promote top-level locals to globals in REPL mode]

[Multi-line indentation tracking]
    +--independent-- (no dependency on checker/persistence work)

[:clear / :reset command]
    +--requires--> [Persistent CheckerState] (must know what to clear)
    +--requires--> [Cross-input persistence] (must know what to reset)
```

### Dependency Notes

- **Persistent CheckerState requires cross-input variable persistence:** The checker must know what variables/functions/breeds exist from prior inputs. The checker maintains its own parallel state with type information (not just existence), because the VM only stores values (not types). The checker state (`SymbolTable symbols`, `Table functions`, `Table breeds`) must be extracted from the per-call `Checker` struct into a long-lived `CheckerState` that persists across REPL inputs.
- **Cross-input persistence requires promoting locals to globals:** The fundamental architectural change. The compiler emits `OP_GET_LOCAL`/`OP_SET_LOCAL` for all top-level variables. In REPL mode, the compiler must emit `OP_GET_GLOBAL`/`OP_SET_GLOBAL` for top-level declarations, storing them in `vm->globals` instead of on the stack. This requires adding `OP_SET_GLOBAL` to the opcode set (currently missing).
- **Breed persistence requires breed registry persistence:** The compiler's `breed_registry` (a static linked list of `BreedFieldInfo`) is freed after each `compile()` call via `free_breed_registry()`. In REPL mode, breed field info must persist so that subsequent inputs can construct breed instances and access fields by name.
- **`:type` requires persistent checker state:** To type-check an expression, the checker needs to know the types of all previously defined variables, functions, and breeds. Without persistent checker state, `:type x` would fail with "undefined variable" even though `x` exists in the VM.
- **Variable/function redefinition requires both VM and checker updates:** The VM globals entry is overwritten with the new value, AND the checker state is updated with the new type/signature. Both must stay in sync.

---

## MVP Definition (v1.2)

### Must Have (Launch Criteria)

These are the four active requirements from PROJECT.md.

- [ ] **Cross-input variable persistence** -- `let x = 5` on one line, `bark(x)` on the next line works
- [ ] **Cross-input function persistence** -- `fn add(a: int, b: int): int` defined, then `add(1, 2)` callable on next input
- [ ] **Cross-input breed persistence** -- `breed Dog:` defined, then `Dog("Rex")` constructible on next input
- [ ] **Type checker enabled in REPL** -- Type errors caught at compile time, not just runtime. Checker state persists across inputs (knows about previously defined globals, functions, breeds)
- [ ] **Multi-line input for all constructs** -- Functions, breeds, control flow, nested blocks all work reliably in multi-line mode
- [ ] **All language features work identically to script mode** -- Anything that works in a `.pepper` file works the same in the REPL

### Add After Validation (v1.2.x)

Features to add once the core persistence/checking infrastructure is stable.

- [ ] **Variable redefinition with type change** -- `let x = 5` then `let x = "hello"` shadows with new type
- [ ] **Function redefinition** -- Redefine `fn add(...)` with new implementation
- [ ] **`:type` introspection** -- Query expression types without evaluating
- [ ] **`_` last-result variable** -- Automatic variable holding previous expression result
- [ ] **`:info` introspection** -- Query breed/function definitions
- [ ] **`:clear` / `:reset`** -- Reset REPL state

### Future Consideration (v2+)

- [ ] **Persistent history across sessions** -- Save/load history to `~/.pepper_history`
- [ ] **Syntax highlighting** -- Colorized input with ANSI escape codes
- [ ] **Multi-line indentation tracking** -- Auto-detect block completion by indentation level
- [ ] **Method autocompletion** -- Tab-complete methods on typed values
- [ ] **Debugger integration** -- Breakpoints, stepping, frame inspection

---

## Feature Prioritization Matrix

| Feature | User Value | Implementation Cost | Priority |
|---------|------------|---------------------|----------|
| Cross-input variable persistence | HIGH | HIGH | P1 |
| Cross-input function persistence | HIGH | HIGH | P1 |
| Cross-input breed persistence | HIGH | HIGH | P1 |
| Type checker enabled in REPL | HIGH | HIGH | P1 |
| Multi-line all constructs (testing) | HIGH | LOW | P1 |
| Script-identical behavior | HIGH | MEDIUM | P1 |
| Variable redefinition | MEDIUM | MEDIUM | P2 |
| Function redefinition | MEDIUM | MEDIUM | P2 |
| `:type` introspection | MEDIUM | MEDIUM | P2 |
| `_` last-result variable | LOW | LOW | P2 |
| `:info` introspection | LOW | MEDIUM | P3 |
| `:clear` / `:reset` | LOW | LOW | P3 |
| Multi-line indentation tracking | MEDIUM | MEDIUM | P3 |
| Persistent history | LOW | LOW | P3 |

**Priority key:**
- P1: Must have for v1.2 launch (the four active requirements from PROJECT.md)
- P2: Should have, add when core is stable
- P3: Nice to have, future consideration

---

## Competitor Feature Analysis

| Feature | Python REPL | GHCi (Haskell) | Scala REPL | evcxr (Rust) | Pepper (current) | Pepper (target v1.2) |
|---------|-------------|----------------|------------|--------------|-------------------|---------------------|
| Variable persistence | Yes (module dict) | Yes (shadowing) | Yes (import chain) | Yes (HashMap) | **NO** (stack reset) | Yes (vm->globals) |
| Function persistence | Yes | Yes (shadowing) | Yes | Yes | **NO** (stack reset) | Yes (vm->globals) |
| Type/class persistence | Yes (dynamic) | Yes (shadowing) | Yes | Yes | **NO** (stack reset) | Yes (vm->globals + checker) |
| Type checking | No (dynamic) | Yes (full H-M) | Yes (full) | Yes (full rustc) | **NO** (checker skipped) | Yes (persistent checker) |
| Redefinition | Overwrite | Shadow | Shadow via imports | Overwrite | N/A | Overwrite (P2) |
| Multi-line | Colon + empty line | :{ :} or +m auto | :paste mode | Block detection | Partial (colon + brackets) | Yes (tested edge cases) |
| Expression display | Non-None auto-print | Show typeclass | Auto with res0/type | Display trait | Yes (`=> value`) | Yes (unchanged) |
| Type introspection | `type()` function | `:type`, `:info` | `:type` | `:type`, `:vars` | No | Stretch goal (`:type`) |
| Tab completion | Yes (Jedi) | Yes (limited) | Yes | Yes | Yes (keywords + globals) | Yes (enhanced with user defs) |
| Error recovery | Continue on error | Continue, `:load!` | Continue | Subprocess restart | Continue on error | Continue (unchanged) |

---

## Key Architectural Insight: What Must Change in Pepper

The core change is a **globals promotion pattern** for REPL mode. Here is the specific mapping to Pepper's codebase:

### 1. New Opcode: `OP_SET_GLOBAL`

Currently only `OP_GET_GLOBAL` exists (opcode.h line 41). Need `OP_SET_GLOBAL` that pops a value and stores it in `vm->globals` keyed by the constant string name. VM dispatch handler: `table_set(&vm->globals, name->chars, name->length, ...)` -- similar pattern to `define_native()`.

### 2. Compiler REPL Mode: Top-Level Locals Become Globals

When `compiler_repl_mode` is true and `c->enclosing == NULL` (top-level scope), variable declarations should:
- Emit the initializer expression normally
- Emit `OP_SET_GLOBAL` with the variable name instead of `add_local()`
- Resolve references to previously-defined REPL variables via `OP_GET_GLOBAL`

This mirrors how native functions are already stored and retrieved via the globals table.

### 3. Persistent Checker State

Extract from the per-call `Checker` struct:
- `SymbolTable symbols` (global scope only -- the top-level scope entries for variables)
- `Table functions` (function signatures)
- `Table breeds` (breed definitions with field types, methods, parent pointers)

Create a new `CheckerState` struct that lives in `repl.c` and is passed into a new `check_repl()` API. The checker pre-populates its scope from the persistent state before checking each new input, and merges new definitions back after successful checking.

### 4. Persistent Breed Registry

The compiler's static `breed_registry` linked list must survive across REPL inputs. Either:
- Make it non-static and pass it through the compile API, or
- Add a `compile_repl_with_state()` API that accepts a persistent breed registry

### 5. Value Storage in Globals Table

Currently `vm->globals` stores `void*` pointers (typically `ObjNative*`). For REPL variables, it needs to store `Value` types. Options:
- Box values: allocate a `Value*` on the heap, store pointer in table
- Use a separate `Table` with `Value` storage instead of `void*`
- Change the globals table to store `Value` directly (would require changing `Table` internals or using a `ValueTable`)

---

## Sources

- [GHCi User's Guide - Bindings, Shadowing, Multi-line, :type, :info](https://downloads.haskell.org/ghc/latest/docs/users_guide/ghci.html) -- HIGH confidence
- [Evcxr HOW_IT_WORKS.md - State persistence via HashMap, type tracking](https://github.com/evcxr/evcxr/blob/main/evcxr/HOW_IT_WORKS.md) -- HIGH confidence
- [Scala REPL Overview - Per-line compilation, import chaining, code wrapping](https://docs.scala-lang.org/overviews/repl/overview.html) -- HIGH confidence
- [Python compile() modes - eval/exec/single distinction](https://realpython.com/python-exec/) -- HIGH confidence
- [Clang-Repl - Incremental compilation, value capture, LastValue](https://clang.llvm.org/docs/ClangRepl.html) -- HIGH confidence
- [Swift REPL via LLDB - Expression evaluation, full language support](https://www.swift.org/documentation/lldb/) -- MEDIUM confidence
- [Crafting Interpreters #799 - Multi-line REPL patterns (EOF exception, bracket matching, double newline)](https://github.com/munificent/craftinginterpreters/issues/799) -- HIGH confidence
- [What Makes a Good REPL - State management, redefinition, output format](https://vvvvalvalval.github.io/posts/what-makes-a-good-repl.html) -- MEDIUM confidence
- [IPython Tutorial - Magic commands, ? introspection, tab completion](https://ipython.readthedocs.io/en/stable/interactive/tutorial.html) -- MEDIUM confidence
- [PEP 762 - Python 3.13+ REPL improvements](https://peps.python.org/pep-0762/) -- MEDIUM confidence
- [MicroPython REPL - Auto-indent, two-blank-line termination](https://docs.micropython.org/en/latest/reference/repl.html) -- MEDIUM confidence
- [GHCi commands list - :type, :info, :show bindings](https://typeclasses.com/ghci/commands) -- HIGH confidence
- Pepper source analysis: `src/repl/repl.c` (REPL loop, multi-line, tab completion), `src/checker/checker.c` (Checker struct, SymbolTable, FunctionSignature, BreedInfo, check() API), `src/compiler/compiler.c` (add_local, compiler_repl_mode, breed_registry, OP_CLOSURE emission), `src/vm/vm.c` (vm_interpret stack reset, OP_GET_GLOBAL dispatch, OP_RETURN last_result), `src/vm/vm.h` (VM struct, globals table), `src/compiler/opcode.h` (opcode enum) -- HIGH confidence (direct code reading)

---
*Feature research for: REPL Completeness (Pepper v1.2)*
*Researched: 2026-02-26*
