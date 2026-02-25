---
phase: 05-control-flow-functions
verified: 2026-02-25T08:10:00Z
status: passed
score: 10/10 must-haves verified
re_verification: false
---

# Phase 5: Control Flow & Functions Verification Report

**Phase Goal:** Users can write Pepper programs with conditionals, loops, and functions -- the language can compile and run the FizzBuzz example from PROJECT.md
**Verified:** 2026-02-25T08:10:00Z
**Status:** passed
**Re-verification:** No -- initial verification

---

## Goal Achievement

### Observable Truths

| #  | Truth                                                                                           | Status     | Evidence                                                                        |
|----|-------------------------------------------------------------------------------------------------|------------|---------------------------------------------------------------------------------|
| 1  | sniff/esniff/else chains compile to correct jump sequences and execute the correct branch       | VERIFIED   | `emit_if` in compiler.c lines 294-351; test_compile_sniff_true_branch/esniff/else all PASS |
| 2  | loop i in 1..n iterates i from start to end-1 (exclusive) via init+compare+body+increment+loop  | VERIFIED   | `emit_loop_range` compiler.c lines 355-442; OP_LESS comparison for exclusive bound; test_compile_loop_range PASS |
| 3  | loop while condition compiles to condition+JUMP_IF_FALSE+body+OP_LOOP and repeats while true   | VERIFIED   | `emit_loop_while` compiler.c lines 446-498; test_compile_loop_while PASS       |
| 4  | sit (break) exits the innermost loop immediately                                                | VERIFIED   | `emit_break` compiler.c lines 502-527; break_jumps patched at loop exit; test_compile_break_in_while PASS |
| 5  | stay (continue) jumps to next iteration (increment for range, condition for while)              | VERIFIED   | `emit_continue` compiler.c lines 531-560; separate forward-jump arrays for range continue; test_compile_continue_in_while and test_compile_continue_in_range PASS |
| 6  | sit/stay used outside a loop is a compile error detected by the checker                        | VERIFIED   | checker.c lines 880-889: type_error "'sit' can only be used inside a loop"; test_checker_sit_outside_loop and test_checker_stay_outside_loop PASS |
| 7  | fetch (return) compiles to OP_RETURN with a value or implicit void sentinel (OP_FALSE)          | VERIFIED   | `emit_fetch` compiler.c lines 564-575; test_compile_fetch_with_value and test_compile_fetch_void PASS |
| 8  | User can define functions with fn, typed parameters, return type, compiling to ObjFunction values | VERIFIED | `emit_fn_def` compiler.c lines 595-654; test_compile_fn_def_creates_obj_function and test_compile_fn_def_with_params PASS |
| 9  | User can call functions and VM dispatches OP_CALL correctly, pushing a new CallFrame            | VERIFIED   | vm.c OP_CALL case lines 459-491; test_vm_call_simple_function and test_vm_call_with_args PASS |
| 10 | The FizzBuzz example from PROJECT.md compiles and produces correct output                       | VERIFIED   | test_fizzbuzz in test_integration.c lines 618-637; verifies exact output "1\n2\nFizz\n4\nBuzz\nFizz\n7\n8\nFizz\nBuzz\n11\nFizz\n13\n14\nFizzBuzz\n"; CTest 16/16 PASS |

**Score:** 10/10 truths verified

---

## Required Artifacts

### Plan 01 Artifacts

| Artifact                       | Provides                                              | Exists | Substantive | Wired | Status     |
|-------------------------------|-------------------------------------------------------|--------|-------------|-------|------------|
| `src/vm/object.h`              | ObjFunction type with arity, chunk, name              | Yes    | Yes         | Yes   | VERIFIED   |
| `src/compiler/compiler.h`      | Compiler with enclosing pointer, function field, loop context | Yes | Yes   | Yes   | VERIFIED   |
| `src/compiler/compiler.c`      | emit_if, emit_loop_range, emit_loop_while, emit_break, emit_continue, emit_fetch | Yes | Yes | Yes | VERIFIED |
| `src/checker/checker.c`        | loop_depth tracking for sit/stay validation           | Yes    | Yes         | Yes   | VERIFIED   |

### Plan 02 Artifacts

| Artifact                       | Provides                                              | Exists | Substantive | Wired | Status     |
|-------------------------------|-------------------------------------------------------|--------|-------------|-------|------------|
| `src/compiler/compiler.c`      | emit_fn_def, general emit_call for user functions     | Yes    | Yes         | Yes   | VERIFIED   |
| `src/vm/vm.c`                  | OP_CALL dispatch, OP_RETURN from functions, overflow  | Yes    | Yes         | Yes   | VERIFIED   |
| `tests/test_integration.c`     | FizzBuzz end-to-end test and function integration tests | Yes  | Yes         | Yes   | VERIFIED   |

**Artifact detail:**

- `src/vm/object.h` (line 32-37): `ObjFunction` struct with `Obj obj`, `int arity`, `Chunk chunk`, `ObjString* name`. `IS_FUNCTION`/`AS_FUNCTION` macros at lines 44-45. `new_function()` declaration at line 48.
- `src/compiler/compiler.h` (lines 26-45): `Compiler` is a self-referencing struct with `enclosing`, `function` (ObjFunction*), `innermost_loop_start/continue/scope`, `break_jumps[256]`, `continue_jumps[256]`, `is_range_loop`. `CompileResult` returns `ObjFunction*` (lines 48-51).
- `src/compiler/compiler.c`: All 7 control flow emit functions present and dispatched from `emit_node` (lines 745-765). `current_chunk()` helper at line 15-16 used throughout.
- `src/checker/checker.c`: `loop_depth` field at line 132; incremented in `check_loop_range` (line 727) and `check_loop_while` (line 751); validated in `NODE_BREAK`/`NODE_CONTINUE` (lines 880-889).
- `src/vm/vm.c`: `OP_CALL` at lines 459-491 validates callee is function, checks arity, checks frame limit, pushes `CallFrame`. `OP_RETURN` at lines 493-517 pops frame, returns value to caller. `runtime_error_overflow` at lines 160-172 shows last 5 frames.
- `tests/test_integration.c`: `run_program()` at line 54 uses `vm_interpret(&vm, comp.function, ...)`. FizzBuzz test at line 618 verifies exact 15-value output.

---

## Key Link Verification

| From                         | To                      | Via                                                     | Status    | Evidence                                              |
|-----------------------------|-------------------------|---------------------------------------------------------|-----------|-------------------------------------------------------|
| `src/compiler/compiler.c`   | `src/vm/object.h`       | `current_chunk()` returns `&c->function->chunk`         | WIRED     | compiler.c line 16: `return &c->function->chunk;`     |
| `src/compiler/compiler.c`   | `src/vm/vm.c`           | emit_fn_def creates ObjFunction; OP_CALL dispatches it  | WIRED     | vm.c line 468: `ObjFunction* fn = AS_FUNCTION(callee)` |
| `src/checker/checker.c`     | NODE_BREAK/NODE_CONTINUE | loop_depth check before allowing sit/stay              | WIRED     | checker.c lines 881, 886: `if (c->loop_depth == 0) type_error(...)` |
| `src/vm/vm.c`               | `src/vm/vm.h`           | frame_count checked against FRAMES_MAX (1024)           | WIRED     | vm.c line 476: `if (vm->frame_count >= FRAMES_MAX)`; vm.h line 11: `#define FRAMES_MAX 1024` |
| `tests/test_integration.c`  | `src/main.c`            | Full pipeline: parse->check->compile->vm_interpret      | WIRED     | test_integration.c line 84: `vm_interpret(&vm, comp.function, source, "test.poodle")` |

---

## Requirements Coverage

| Requirement | Source Plan | Description                                               | Status     | Evidence                                                         |
|-------------|------------|-----------------------------------------------------------|------------|------------------------------------------------------------------|
| FLOW-01     | 05-01      | Conditionals with sniff/esniff/else branching             | SATISFIED  | `emit_if` fully implemented; integration test_sniff_* PASS      |
| FLOW-02     | 05-01      | Range-based loops with loop i in 1..n syntax              | SATISFIED  | `emit_loop_range` with exclusive OP_LESS; test_loop_range_* PASS |
| FLOW-03     | 05-01      | While-style loops with loop while condition: syntax       | SATISFIED  | `emit_loop_while` implemented; test_loop_while_* PASS           |
| FLOW-04     | 05-01      | sit (break) and stay (continue) for loop control          | SATISFIED  | `emit_break`/`emit_continue` with jump patching; tests PASS     |
| FLOW-05     | 05-01      | Early return from functions with fetch                    | SATISFIED  | `emit_fetch` emits expression+OP_RETURN or OP_FALSE+OP_RETURN   |
| FUNC-01     | 05-02      | Function definitions with fn, typed parameters, return type annotations | SATISFIED | `emit_fn_def` creates ObjFunction with arity/name/params; tests PASS |
| FUNC-02     | 05-02      | Function calls with compile-time argument count and type validation | SATISFIED | `emit_call` emits callee+args+OP_CALL; VM validates arity at runtime; checker validates types |
| FUNC-03     | 05-02      | Recursion via call stack with stack overflow protection   | SATISFIED  | `runtime_error_overflow()` at FRAMES_MAX=1024; test_vm_stack_overflow_frames PASS |

All 8 requirement IDs from REQUIREMENTS.md are accounted for. No orphaned requirements found.

**REQUIREMENTS.md cross-check:** All 8 IDs are marked `[x] Complete` in REQUIREMENTS.md and mapped to Phase 5 in the requirements table.

---

## Anti-Patterns Found

No blocker or warning anti-patterns found. Specific checks performed:

- No TODO/FIXME/PLACEHOLDER comments in key Phase 5 files.
- No stub `return null` or empty implementations in emit_if, emit_loop_range, emit_loop_while, emit_break, emit_continue, emit_fetch, emit_fn_def, emit_call, OP_CALL dispatch, OP_RETURN dispatch.
- No empty handlers: all emit_ functions produce substantive bytecode sequences.
- No unpatched jump placeholders: all break_jumps, continue_jumps, and if/loop exit jumps are patched at the correct offsets.
- `sit/stay` detection in checker is not a stub: actual `type_error()` calls confirmed at checker.c lines 882, 887.

---

## Human Verification Required

None. All phase 5 behaviors are verified programmatically via:
- 56 compiler tests (all PASS)
- 60 VM tests (all PASS)
- 64 integration tests (all PASS, including FizzBuzz acceptance test with exact output verification)
- CTest 16/16 suites PASS

The only items typically requiring human verification (visual output, interactive behavior) are fully covered here by automated output capture and exact string comparison in test_fizzbuzz.

---

## Summary

Phase 5 goal is fully achieved. All 10 observable truths are verified against the actual codebase with substantive implementations (not stubs). The key architectural changes (ObjFunction-based per-function chunks, Compiler restructure, CallFrame-based OP_CALL/OP_RETURN) are all correctly implemented and wired together through the full pipeline.

**FizzBuzz acceptance test (the phase's acceptance criterion) passes end-to-end**, verifying that:
- Function definitions with typed parameters compile to ObjFunction values (FUNC-01)
- Function calls execute via OP_CALL/OP_RETURN with correct CallFrame management (FUNC-02)
- Range loops with exclusive end bound work correctly (FLOW-02)
- sniff/esniff/else chains execute the correct branch (FLOW-01)
- The full pipeline (lex -> parse -> type-check -> compile -> VM) handles a realistic multi-construct program

**Test counts:** 56 compiler + 60 VM + 64 integration = 180 tests across 16 suites, 0 failures.

---

_Verified: 2026-02-25T08:10:00Z_
_Verifier: Claude (gsd-verifier)_
