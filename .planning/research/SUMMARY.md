# Project Research Summary

**Project:** Pepper v1.2 — REPL Completeness
**Domain:** Incremental type checking and persistent state for a bytecode compiler/VM REPL (C17)
**Researched:** 2026-02-26
**Confidence:** HIGH

## Executive Summary

Pepper v1.2 is a focused infrastructure milestone: transforming the existing REPL from a toy (type checker skipped entirely, all state lost between inputs) into a first-class execution environment that matches what users expect from a statically-typed language REPL. Every production REPL surveyed — GHCi, Scala, evcxr, Clang-Repl, Swift — solves the same three problems: persisting values across inputs, persisting type information across inputs, and reliably collecting multi-line input. Pepper must solve all three, and the research is conclusive about how. No new external dependencies are required; all changes are internal to Pepper's C17 codebase.

The recommended approach is the proven globals-promotion pattern used by clox and every other bytecode REPL: add `OP_DEFINE_GLOBAL`/`OP_SET_GLOBAL` opcodes so top-level REPL declarations store values in the persistent `vm->globals` hash table instead of the stack (which resets per `vm_interpret()` call). In parallel, extract a `CheckerState` struct that accumulates the symbol table, function signatures, and breed definitions across inputs — giving the type checker the cross-input awareness it currently lacks entirely. The compiler's breed and function-defaults registries need only a one-line change (skip the free call in REPL mode). Together these three changes resolve all three structural gaps identified in the v1.1 codebase.

The key risk is state desynchronization: checker state, compiler registries, and VM globals must stay consistent at all times, especially when an input fails mid-pipeline. The recommended mitigation is atomic input processing — only commit persistent state after a full parse-check-compile-execute cycle succeeds. A secondary risk is arena lifetime confusion: the persistent `CheckerState` must use a dedicated long-lived arena, not the per-input arena that is destroyed after each input. Both risks have well-understood solutions documented in the research.

## Key Findings

### Recommended Stack

No new dependencies. The existing toolchain (C17, CMake, Ninja, Unity test framework, ASan/UBSan, linenoise) is unchanged. All v1.2 work is internal implementation changes to Pepper's existing source files: `checker.c/h`, `compiler.c/h`, `vm.c/h`, `opcode.h`, and `repl.c`.

**Core implementation techniques (all internal):**
- `OP_DEFINE_GLOBAL` / `OP_SET_GLOBAL` opcodes — persist top-level REPL values across `vm_interpret()` calls; the `vm->globals` hash table already exists and persists across calls; extends the same infrastructure used for native functions
- `CheckerState` struct with long-lived arena — accumulates `SymbolTable symbols`, `Table functions`, and `Table breeds` across REPL inputs; passed into a new `check_repl()` API alongside the unchanged `check()` for script mode
- Compiler registry persistence — skip `free_breed_registry()` / `free_fn_defaults_registry()` in REPL mode; add `compiler_repl_cleanup()` called at REPL shutdown
- Enhanced multi-line heuristic — extend current bracket-counting plus trailing-colon detection with indent depth tracking to handle nested blocks without requiring parser changes

The implementation order within these techniques is strict: globals opcodes and VM handlers first, then compiler REPL mode emission, then persistent checker state, then multi-line polish. The first three techniques have circular logical dependencies (checker mirrors compiler mirrors VM), but the implementation dependency goes in one direction — VM infrastructure first.

See `.planning/research/STACK.md` for full design specifications including code-level implementation detail for all six techniques.

### Expected Features

**Must have (table stakes for v1.2 launch):**
- Cross-input variable persistence — `let x = 5` then `bark(x)` on next input; currently completely broken because `vm_interpret()` resets `vm->stack_top = vm->stack` on every call (vm.c line 2886)
- Cross-input function persistence — define `fn add(a: int, b: int): int` then call `add(1, 2)` in next input; broken for same root cause
- Cross-input breed persistence — define `breed Dog:` then instantiate `Dog("Rex")` in next input; broken for same root cause, plus compiler's breed registry is freed after each `compile()` call
- Type checker enabled in REPL — catch `let x: int = "hello"` at compile time; currently entirely skipped with a comment in `repl.c:276`: "The checker doesn't track cross-input state"
- Multi-line input for all constructs — functions, breeds, nested control flow, and pattern matching entered interactively

**Should have (competitive differentiators, add after core is stable, v1.2.x):**
- Variable and function redefinition — `let x = 5` then `let x = "hello"` shadows with new type; essential for iterative exploration; GHCi, Scala, evcxr all support this
- `:type` introspection command — type `:type expr` to see inferred type without evaluating; GHCi's most-loved feature; straightforward once persistent `CheckerState` exists
- `_` last-result variable — `vm->last_result` already exists; wiring it to a synthetic global is low-effort and high-value
- `:clear` / `:reset` command — reset session state without restarting the process

**Defer (v2+):**
- Persistent history across sessions (file I/O, XDG path resolution, format concerns)
- Syntax highlighting (terminal capability detection, linenoise integration complexity, Windows compatibility)
- Method autocompletion on typed values (requires partial-input type checking — significant complexity)
- Debugger integration (enormous scope: debug info in bytecode, breakpoints, step/continue commands)

See `.planning/research/FEATURES.md` for the full feature comparison matrix across GHCi, Scala, evcxr, Clang-Repl, Swift, and Python REPLs.

### Architecture Approach

The architecture separates per-input transient state from cross-input session state. Each REPL input goes through a fresh parse-check-compile cycle, but the results accumulate: the VM's globals table grows with each new definition, the `CheckerState` accumulates type information, and the compiler's registries accumulate breed and function metadata. The critical insight confirmed by the research is that the existing locals-only model is correct and optimal for script mode (single compilation, single execution) but fundamentally cannot work for REPL mode (many compilations sharing state). The REPL needs a globals layer; inner scopes (function bodies, loops, blocks) continue using locals for performance.

**Major components and their v1.2 changes:**
1. `CheckerState` (new struct in `checker.h/c`) — holds `SymbolTable symbols`, `Table functions`, `Table breeds`, and a long-lived `repl_arena`; passed to new `check_repl()` API; existing `check()` for script mode is unchanged
2. New opcodes `OP_DEFINE_GLOBAL` / `OP_SET_GLOBAL` (in `opcode.h` and VM dispatch) — extend the existing globals infrastructure that already persists natives; globals table stores heap-allocated `Value*` matching the module exports pattern
3. Compiler REPL mode globals emission (modifications to `emit_var_decl`, `emit_fn_def`, `emit_breed_def`, `emit_identifier`, `emit_assign` in `compiler.c`) — conditional on `compiler_repl_mode && scope_depth == 0 && enclosing == NULL`
4. Compiler registry persistence (one-line change in `compile()`, new `compiler_repl_cleanup()` at REPL shutdown)
5. Multi-line input enhancement (`repl.c:check_multiline`) — add indent depth tracking on top of existing bracket-counting heuristic

**Key architectural anti-patterns to avoid:**
- Persisting the per-input arena (memory grows linearly, AST is huge relative to type info — use a separate session arena for CheckerState)
- Re-checking all previous inputs on each new input (O(n^2) in session length — persist the result of checking, not the inputs)
- Making all variables globals in script mode too (stack-slot locals are faster; gate on `compiler_repl_mode`)
- Monolithic "REPL state" struct (conflates VM execution, type info, and compilation metadata — keep three separate persistent objects)

See `.planning/research/ARCHITECTURE.md` for full data flow diagrams, before/after pipeline comparisons, and the complete suggested build order with five phases.

### Critical Pitfalls

1. **Top-level locals die between inputs** — `vm_interpret()` resets `vm->stack_top = vm->stack` on every call (vm.c:2886). ALL top-level variables compile to stack locals and are wiped. This is the foundational blocker; every other feature depends on solving this first. Avoid by adding `OP_DEFINE_GLOBAL`/`OP_SET_GLOBAL` and emitting them for top-level REPL declarations.

2. **Arena lifetime mismatch** — The per-input arena is destroyed after each `repl_execute()` call. If `CheckerState` holds pointers into this arena (Symbol structs, PepperType structs, FunctionSignature structs), they become dangling. Avoid by giving `CheckerState` its own long-lived `repl_arena` for persistent allocations; use per-input arena only for AST nodes and error messages.

3. **Source string dangling pointers** — Token `start` pointers in function signatures and breed info reference the per-input source buffer, freed after each input. Avoid by copying all persistent name strings to the session arena via `arena_strndup()` or using the existing `intern_string()` intern table. Audit every `const char*` in persistent checker state structures.

4. **Checker/compiler/VM state desynchronization** — Three separate persistent stores can disagree if an input fails partway through the pipeline. A type error that partially adds a symbol before failing leaves the checker knowing about a variable that the VM does not have. Avoid by treating each input as atomic: only commit all three persistent states after `vm_interpret()` returns `INTERPRET_OK`.

5. **Two-pass checker assumes complete program** — `check_program()` collects all function signatures in pass 1, then type-checks in pass 2. In REPL mode, pass 1 only sees the current input. Functions from previous inputs are "undefined" unless their signatures persist. Avoid by persisting the `functions` and `breeds` tables across inputs and registering builtins only once at session initialization.

See `.planning/research/PITFALLS.md` for the full 11-pitfall catalog with exact source line references, warning signs, recovery strategies, and a pitfall-to-phase mapping table.

## Implications for Roadmap

The dependency chain dictates a strict build order. Nothing works until the globals infrastructure exists; type checking cannot be incremental until the globals layer is proven; multi-line polish is independent and fits last as it can be developed in parallel with any other phase.

### Phase 1: VM Global Variable Infrastructure

**Rationale:** Absolute foundation. Without `OP_DEFINE_GLOBAL`/`OP_SET_GLOBAL`, no value can persist across inputs. Maps directly to STACK.md Technique 1 and ARCHITECTURE.md Phase 1. Every other phase depends on this working and tested.

**Delivers:** Variable, function, and breed values survive between REPL inputs. `let x = 5` in input 1 is accessible in input 2. Tab completion automatically improves (the completion callback in `repl.c` already reads from `vm->globals`). Disassembly support for new opcodes in `debug.c`.

**Addresses:** FEATURES.md must-have items: cross-input variable persistence, cross-input function persistence, cross-input breed persistence.

**Avoids:** PITFALLS.md Pitfall 1 (locals die between inputs), Pitfall 10 (ObjFunction lifetime — verify constant pool retention and closure ref-counting with globals storage).

**Research flag:** SKIP — standard clox globals pattern, fully documented, high confidence. Exact opcodes and VM handlers are specified in ARCHITECTURE.md Integration Point 3.

### Phase 2: Compiler REPL Mode Global Emission

**Rationale:** With VM globals infrastructure in place, teach the compiler to use it for top-level REPL declarations. Touches several `emit_*` functions but each change is mechanical; must be gated on `compiler_repl_mode` to avoid breaking script mode performance.

**Delivers:** Top-level `let`, `fn`, and `breed` declarations in REPL mode store into `vm->globals` via `OP_DEFINE_GLOBAL`. Identifier references fall through to `OP_GET_GLOBAL` in REPL mode for unresolved names. Compiler's `breed_registry` and `fn_defaults_registry` persist across inputs instead of being freed after each `compile()` call.

**Addresses:** FEATURES.md: cross-input persistence of all declaration types. Enables breed instantiation across inputs (compiler needs persistent breed registry to emit correct `OP_CLASS` and `OP_SET_PROPERTY` opcodes for breeds defined in previous inputs).

**Avoids:** PITFALL 9 (stale breed metadata — persist the breed_registry by skipping `free_breed_registry()` in REPL mode).

**Research flag:** SKIP — fully designed in ARCHITECTURE.md Integration Point 2 with exact code patches for `emit_var_decl`, `emit_fn_def`, `emit_identifier`, and `emit_assign`.

### Phase 3: Persistent Checker State (Incremental Type Checking)

**Rationale:** With the VM correctly persisting state, add the type checker back to the REPL pipeline. This is the central intellectual challenge of the milestone: the `CheckerState` struct, long-lived arena management, `check_repl()` API, builtin-registration-once pattern, and two-pass integration. Must come after Phases 1-2 are working and tested because the checker state must mirror VM state.

**Delivers:** Type errors caught in REPL mode. `let x: int = "hello"` rejected at compile time. Function signatures and breed definitions visible across inputs in the checker. Enables `:type` introspection in Phase 6. The REPL pipeline changes from parse-skip-compile-execute to parse-check-compile-execute.

**Addresses:** FEATURES.md must-have: type checker enabled in REPL mode.

**Avoids:** PITFALL 2 (arena lifetime mismatch — long-lived `repl_arena` for CheckerState), PITFALL 3 (two-pass checker assumes complete program — persist functions and breeds tables), PITFALL 7 (source string dangling pointers — copy names to session arena).

**Research flag:** NEEDS RESEARCH — the `check_repl()` integration into the existing two-pass `check_program()` design requires careful surgical changes. The exact merge-point between per-input `Checker` transient state and persistent `CheckerState` needs validation during implementation planning. The builtin pre-seeding pattern and scope-stack management for the persistent global scope are the highest-risk design points.

### Phase 4: Error Recovery and State Atomicity

**Rationale:** A checker that corrupts persistent state on errors is worse than no checker. A session that becomes stuck after one bad input is unusable. This phase hardens the pipeline to treat each input as atomic and adds rollback for failed inputs.

**Delivers:** Failed inputs (parse error, type error, compile error, runtime error) leave all persistent state unchanged and identical to what it was before the failed input. A sequence of bad-input, good-input, good-input works reliably with no mysterious failures. Expression display cleared before each input to prevent stale `=> ` output after type errors.

**Addresses:** FEATURES.md: continue after errors, consistent behavior with script mode.

**Avoids:** PITFALL 5 (error recovery poisoning session — checkpoint and rollback for checker state), PITFALL 6 (checker/compiler/VM desync — atomic commit only after `INTERPRET_OK`), PITFALL 11 (stale expression display — clear `vm->has_last_result` at start of each `repl_execute()`).

**Research flag:** SKIP — the checkpoint-and-rollback pattern is standard. Integration points are documented in PITFALLS.md with the "separate proposed scope" approach leveraging the existing scope stack mechanism.

### Phase 5: Multi-line Input Enhancement

**Rationale:** Independent of all other phases. The enhanced heuristic with indent depth tracking handles all Pepper block constructs reliably without requiring parser or lexer changes — keeping scope and risk minimal.

**Delivers:** Nested blocks (`fn` containing `sniff` containing `loop`), breed definitions with multiple methods, and `dig/bone` pattern matching all work reliably in multi-line mode. Continuation prompt (`...>`) appears at the right times and disappears at the right times. Empty-line termination works correctly for nested blocks (ends only when `indent_depth` reaches zero).

**Addresses:** FEATURES.md must-have: multi-line input for all constructs, consistent behavior with script mode for all language features.

**Avoids:** PITFALL 8 (multi-line detection failures for nested blocks — add `indent_depth` tracking, not just bracket counting and trailing colon).

**Research flag:** SKIP — enhanced heuristic design is fully specified in STACK.md Technique 5 with pseudocode. No parser or lexer changes required.

### Phase 6: Post-Launch Additions (v1.2.x)

**Rationale:** Once the core infrastructure from Phases 1-5 is stable, the differentiators identified in FEATURES.md are low-cost additions. Each is a straightforward extension of existing infrastructure.

**Delivers:** Variable and function redefinition with type changes (`let x = 5` then `let x = "hello"` — overwrite in both checker state and VM globals); `:type` introspection command (parse expression, run checker against persistent state, display `PepperType` via `type_name_full()` without executing); `_` last-result variable (wire `vm->last_result` to a synthetic global in both checker and VM); `:clear`/`:reset` command (re-initialize globals preserving natives, clear checker state, reset compiler registries).

**Research flag:** SKIP — all features are straightforward extensions of Phase 1-5 infrastructure with no new architectural decisions.

### Phase Ordering Rationale

- Phases 1 and 2 must come first because ALL other features depend on globals infrastructure existing. You cannot type-check cross-input references until there is a mechanism to persist the referenced values.
- Phase 3 must follow Phase 2 because `CheckerState` must mirror what the compiler actually emits. Designing the checker integration before the compiler emits globals would create mismatches between what the checker expects and what the VM actually stores.
- Phase 4 (error recovery) must follow Phase 3 because you cannot implement atomic state rollback until all three persistent stores exist.
- Phase 5 (multi-line) is truly independent and can be developed in parallel with any other phase. It is placed last because it is lowest urgency relative to the core persistence work.
- This ordering matches ARCHITECTURE.md's Suggested Build Order and STACK.md's Implementation Order, both of which arrived at the same sequence from independent analytical starting points — a strong signal that the dependency structure is correctly understood.

### Research Flags

Phases likely needing deeper research during planning:
- **Phase 3 (Persistent Checker):** The integration between `check_repl()` and the existing `check_program()` two-pass design involves non-trivial surgery. The exact mechanism for merging new definitions from the current input into the persistent global scope — particularly how `symtable_push_scope` and the scope-stack interact with the persistent `CheckerState.symbols` — needs careful implementation planning before writing code.

Phases with standard patterns (skip research-phase):
- **Phase 1 (VM Globals):** Clox globals pattern fully documented with exact opcodes and VM handlers specified in ARCHITECTURE.md Integration Point 3.
- **Phase 2 (Compiler Globals Emission):** Mechanical changes with exact code patches in ARCHITECTURE.md Integration Point 2.
- **Phase 4 (Error Recovery):** Checkpoint-and-rollback pattern with clear integration points documented in PITFALLS.md.
- **Phase 5 (Multi-line):** Enhanced heuristic with complete pseudocode in STACK.md Technique 5.

## Confidence Assessment

| Area | Confidence | Notes |
|------|------------|-------|
| Stack | HIGH | All changes are to Pepper's own source; techniques verified against clox design, direct source code analysis, and multiple production REPL implementations (GHCi, evcxr, CPython, Clang-Repl) |
| Features | HIGH | Grounded in primary source documentation for GHCi, Scala, evcxr, Clang-Repl plus direct Pepper source inspection; feature set is minimal and clearly scoped to the four PROJECT.md requirements |
| Architecture | HIGH | Data flow, component boundaries, and exact integration points all derived from direct Pepper source inspection; no third-party unknowns; all design decisions reference actual function and variable names from the codebase |
| Pitfalls | HIGH | 11 pitfalls with exact source line references in Pepper's codebase (e.g., `repl.c:276`, `vm.c:2886`, `checker.c:3413`); verified against Crafting Interpreters global variable design and arena allocator best practices |

**Overall confidence:** HIGH

### Gaps to Address

- **`check_program()` two-pass integration detail:** The research documents what needs to change (persistent functions and breeds tables, scope-stack management) but the exact surgical cuts in the two-pass logic need validation during Phase 3 implementation planning. This is the highest-risk integration point in the milestone.
- **`Value*` storage in globals table:** ARCHITECTURE.md recommends heap-allocated `Value*` via `malloc` stored in the existing `void*` table (same pattern as module exports), rather than a new `GlobalsTable` struct. This trade-off should be confirmed at Phase 1 start — specifically whether migrating `define_native()` to store `Value*` can be done cleanly without breaking existing consumers of `vm->globals`.
- **Redefinition semantics for v1.2 launch:** PITFALLS.md recommends lenient overwrite semantics (allow type-changing redefinition). FEATURES.md lists redefinition as v1.2.x (post-launch). The exact policy needs a decision before implementing Phase 3: if v1.2 launches without redefinition support, the checker must reject duplicate definitions at the global scope even in REPL mode, which changes the `symtable_define()` behavior needed.

## Sources

### Primary (HIGH confidence)
- Pepper v1.1 source code (`src/repl/repl.c`, `src/checker/checker.c`, `src/compiler/compiler.c`, `src/vm/vm.c/h`, `src/compiler/opcode.h`, `src/common/arena.h`) — all findings verified against actual implementation with exact line numbers
- [Crafting Interpreters: Global Variables](https://craftinginterpreters.com/global-variables.html) — `OP_DEFINE_GLOBAL`/`OP_SET_GLOBAL` design, lenient REPL redefinition semantics ("it's nice to not have to mentally track which variables you've already defined")
- [Crafting Interpreters: Local Variables](https://craftinginterpreters.com/local-variables.html) — why locals cannot persist across REPL inputs (stack-slot indices are invalidated on reset)
- [GHCi User's Guide](https://downloads.haskell.org/ghc/latest/docs/users_guide/ghci.html) — bindings, shadowing, multi-line input with `:{`/`:}`, `:type`, `:info`
- [Evcxr HOW_IT_WORKS.md](https://github.com/evcxr/evcxr/blob/main/evcxr/HOW_IT_WORKS.md) — state persistence via HashMap, type tracking in Rust REPL, dynamic loading approach
- [Arena Allocator Tips and Tricks (Chris Wellons)](https://nullprogram.com/blog/2023/09/27/) — permanent vs scratch arena patterns, lifetime scope mismatch detection
- [Untangling Lifetimes: The Arena Allocator (Ryan Fleury)](https://www.rfleury.com/p/untangling-lifetimes-the-arena-allocator) — long-lived arena for session state vs transient arena for per-request data

### Secondary (MEDIUM confidence)
- [Scala REPL Overview](https://docs.scala-lang.org/overviews/repl/overview.html) — per-line compilation, import chaining for cross-input references
- [Clang-Repl documentation](https://clang.llvm.org/docs/ClangRepl.html) — incremental AST consumer, value capture, `LastValue` mechanism
- [Lattice VM REPL blog post](https://tinycomputers.io/posts/from-tree-walker-to-bytecode-vm-compiling-lattice.html) — REPL globals persistence pattern in a clox-derived VM
- [CPython codeop incomplete input detection](https://bugs.python.org/issue46502) — why distinguishing "incomplete" from "invalid" input is hard in parser-based detection
- [MicroPython REPL](https://docs.micropython.org/en/latest/reference/repl.html) — auto-indent, two-blank-line termination as escape hatch
- [Crafting Interpreters issue #799](https://github.com/munificent/craftinginterpreters/issues/799) — multi-line REPL patterns (EOF exception, bracket matching, double newline)

### Tertiary (LOW confidence)
- [HN Discussion: Statically Typed REPLs](https://news.ycombinator.com/item?id=27060558) — community perspectives on REPL-driven development in statically typed languages
- [Julia Variable Redefinition Discussion](https://discourse.julialang.org/t/how-to-re-define-a-variable-completely/100322/36) — real-world user frustration with inability to redefine variables in a statically typed REPL

---
*Research completed: 2026-02-26*
*Ready for roadmap: yes*
