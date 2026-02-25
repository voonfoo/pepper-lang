---
phase: 04-bytecode-compiler-vm
verified: 2026-02-25T00:00:00Z
status: passed
score: 5/5 must-haves verified
re_verification: false
---

# Phase 4: Bytecode Compiler & VM Verification Report

**Phase Goal:** Users can write, compile, and execute simple Pepper programs end-to-end -- the first working "bark('Hello, world!')" from source to output
**Verified:** 2026-02-25
**Status:** PASSED
**Re-verification:** No -- initial verification

---

## Goal Achievement

### Observable Truths (from ROADMAP.md Success Criteria)

| #   | Truth                                                                                        | Status     | Evidence                                                                                                          |
| --- | -------------------------------------------------------------------------------------------- | ---------- | ----------------------------------------------------------------------------------------------------------------- |
| 1   | User can run `pepper run file.poodle` and see program output on stdout                       | ✓ VERIFIED | `pepper.exe run hello_world.poodle` prints "Hello, world!" to stdout, exits 0                                    |
| 2   | User can declare `let`/`mut` variables of all primitive types and perform all operators      | ✓ VERIFIED | PRIM-01..PRIM-05 all pass live execution and 33 integration tests                                                |
| 3   | `bark()` prints any primitive type to stdout with automatic string conversion                | ✓ VERIFIED | int/float/bool/str all print correctly; IO-01 verified live and in test_integration                              |
| 4   | Runtime errors produce stack traces with function names and line numbers                     | ✓ VERIFIED | Division by zero shows: message, `-->` file:line:col, source snippet with caret, `at script (file:line)` trace   |
| 5   | Comments with `#` are ignored by the compiler                                                | ✓ VERIFIED | `# this is a comment\nbark(42)` produces "42"; PRIM-06 integration test passes                                   |

**Score:** 5/5 truths verified

---

## Required Artifacts

### Plan 04-01 Artifacts

| Artifact                    | Expected                                           | Level 1 | Level 2    | Level 3   | Status     |
| --------------------------- | -------------------------------------------------- | ------- | ---------- | --------- | ---------- |
| `src/compiler/opcode.h`     | OpCode enum with all bytecode instructions         | EXISTS  | 28 opcodes | Used by compiler.c, vm.c, debug.c | ✓ VERIFIED |
| `src/compiler/chunk.h`      | Chunk struct and API (init, write, add_constant, free) | EXISTS  | Full API declared | Used by compiler.c, vm.c, debug.c | ✓ VERIFIED |
| `src/vm/value.h`            | Value tagged union, type macros                    | EXISTS  | Full VAL_BOOL/INT/FLOAT/OBJ with all macros | Used throughout | ✓ VERIFIED |
| `src/vm/object.h`           | Obj base struct, ObjString, interning API          | EXISTS  | copy_string, take_string, obj_retain/release/free | Used by compiler.c, vm.c | ✓ VERIFIED |
| `src/debug/debug.h`         | Bytecode disassembler API                          | EXISTS  | disassemble_chunk, disassemble_instruction | Used by main.c | ✓ VERIFIED |

### Plan 04-02 Artifacts

| Artifact                    | Expected                                           | Level 1 | Level 2    | Level 3   | Status     |
| --------------------------- | -------------------------------------------------- | ------- | ---------- | --------- | ---------- |
| `src/compiler/compiler.h`   | Compiler struct, CompileResult, compile() API      | EXISTS  | Full Compiler/Local/CompileResult structs | Used by main.c | ✓ VERIFIED |
| `src/compiler/compiler.c`   | AST-walking compiler, emit_node dispatch           | EXISTS  | 397 lines, full emit_node switch + all emitters | Feeds into vm via main.c | ✓ VERIFIED |
| `tests/test_compiler.c`     | TDD tests for bytecode emission                    | EXISTS  | 554 lines (min 100 required) | Runs via ctest | ✓ VERIFIED |

### Plan 04-03 Artifacts

| Artifact                    | Expected                                           | Level 1 | Level 2    | Level 3   | Status     |
| --------------------------- | -------------------------------------------------- | ------- | ---------- | --------- | ---------- |
| `src/vm/vm.h`               | VM struct, CallFrame, InterpretResult, API         | EXISTS  | Full structs with STACK_MAX=1024, FRAMES_MAX=256 | Used by main.c | ✓ VERIFIED |
| `src/vm/vm.c`               | Execution loop with all Phase 4 opcode handlers    | EXISTS  | 524 lines, full switch with `case OP_ADD` + all ops | Called from main.c via vm_interpret | ✓ VERIFIED |
| `tests/test_vm.c`           | TDD tests for VM execution                         | EXISTS  | 1041 lines (min 100 required) | Runs via ctest | ✓ VERIFIED |

### Plan 04-04 Artifacts

| Artifact                    | Expected                                           | Level 1 | Level 2    | Level 3   | Status     |
| --------------------------- | -------------------------------------------------- | ------- | ---------- | --------- | ---------- |
| `src/main.c`                | CLI entry point with full pipeline                 | EXISTS  | 181 lines, full pipeline with parse/check/compile/vm_interpret | Compiled into pepper.exe | ✓ VERIFIED |
| `tests/test_integration.c`  | End-to-end integration tests                       | EXISTS  | 385 lines (min 80 required) | Runs via ctest | ✓ VERIFIED |

---

## Key Link Verification

### Plan 04-01 Key Links

| From                          | To                        | Via                                | Status     | Evidence                                           |
| ----------------------------- | ------------------------- | ---------------------------------- | ---------- | -------------------------------------------------- |
| `src/compiler/chunk.h`        | `src/vm/value.h`          | `DynArray constants` stores Value  | ✓ WIRED    | `DynArray constants; /* elements are Value */` at chunk.h:17 |
| `src/vm/object.c`             | `src/common/table.h`      | `table_find_string` for interning  | ✓ WIRED    | `table_find_string(&intern_table, ...)` at object.c:53,76 |
| `src/debug/debug.c`           | `src/compiler/opcode.h`   | Switch decodes all OpCode variants | ✓ WIRED    | `switch (instruction)` with all cases including OP_CONSTANT, OP_ADD, OP_BARK |

### Plan 04-02 Key Links

| From                          | To                        | Via                                | Status     | Evidence                                           |
| ----------------------------- | ------------------------- | ---------------------------------- | ---------- | -------------------------------------------------- |
| `src/compiler/compiler.c`     | `src/compiler/chunk.h`    | `chunk_write` emits bytes          | ✓ WIRED    | `chunk_write(c->chunk, byte, line, col)` at compiler.c:15 |
| `src/compiler/compiler.c`     | `src/parser/ast.h`        | `node->type` switch dispatch       | ✓ WIRED    | `switch (node->type)` at compiler.c:315 with full case set |
| `src/compiler/compiler.c`     | `src/vm/value.h`          | `chunk_add_constant` adds Values   | ✓ WIRED    | `chunk_add_constant(c->chunk, value)` at compiler.c:24 |

### Plan 04-03 Key Links

| From                          | To                        | Via                                | Status     | Evidence                                           |
| ----------------------------- | ------------------------- | ---------------------------------- | ---------- | -------------------------------------------------- |
| `src/vm/vm.c`                 | `src/compiler/chunk.h`    | `frame->chunk->code` reads bytes   | ✓ WIRED    | `frame->ip - frame->chunk->code` at vm.c:81; `READ_BYTE()` macro |
| `src/vm/vm.c`                 | `src/vm/value.h`          | push/pop manipulate Values         | ✓ WIRED    | `push(vm, INT_VAL(...))`, `pop(vm)` throughout execution loop |
| `src/vm/vm.c`                 | `src/vm/object.h`         | IS_STRING/AS_STRING for concat     | ✓ WIRED    | `IS_STRING(a) && IS_STRING(b)` at vm.c:208 for OP_ADD string concat |

### Plan 04-04 Key Links

| From                          | To                        | Via                                | Status     | Evidence                                           |
| ----------------------------- | ------------------------- | ---------------------------------- | ---------- | -------------------------------------------------- |
| `src/main.c`                  | `src/parser/parser.h`     | `parse(source, ...)` call          | ✓ WIRED    | `ParseResult pr = parse(source, &arena)` at main.c:108 |
| `src/main.c`                  | `src/checker/checker.h`   | `check(pr.program, ...)` call      | ✓ WIRED    | `CheckResult cr = check(pr.program, source, &arena)` at main.c:124 |
| `src/main.c`                  | `src/compiler/compiler.h` | `compile(pr.program, ...)` call    | ✓ WIRED    | `CompileResult comp = compile(pr.program, source)` at main.c:140 |
| `src/main.c`                  | `src/vm/vm.h`             | `vm_interpret(...)` call           | ✓ WIRED    | `vm_interpret(&vm, &comp.chunk, source, file_path)` at main.c:162 |
| `src/main.c`                  | `src/debug/debug.h`       | `disassemble_chunk` on --disassemble flag | ✓ WIRED    | `disassemble_chunk(&comp.chunk, file_path)` at main.c:154 |

---

## Requirements Coverage

| Requirement | Source Plan | Description                                                              | Status       | Evidence                                                                   |
| ----------- | ----------- | ------------------------------------------------------------------------ | ------------ | -------------------------------------------------------------------------- |
| COMP-04     | 04-01, 04-02 | Bytecode compiler generates Pepper bytecode from typed AST               | ✓ SATISFIED  | compiler.c: emit_node dispatches all Phase 4 AST node types to opcodes    |
| COMP-05     | 04-03        | Stack-based VM executes Pepper bytecode with separate value/call stacks  | ✓ SATISFIED  | vm.c: STACK_MAX=1024, FRAMES_MAX=256, full fetch-decode-execute loop      |
| PRIM-01     | 04-02, 04-04 | `let` (immutable) and `mut` (mutable) variable declarations              | ✓ SATISFIED  | compiler.c: emit_var_decl tracks is_mutable; integration tests pass       |
| PRIM-02     | 04-01, 04-04 | int, float, bool, str primitive types                                    | ✓ SATISFIED  | value.h: VAL_BOOL/INT/FLOAT/OBJ; all 5 types bark correctly in live test  |
| PRIM-03     | 04-02, 04-04 | Arithmetic operators +, -, *, /, % with type checking                    | ✓ SATISFIED  | vm.c: OP_ADD/SUBTRACT/MULTIPLY/DIVIDE/MODULO with overflow detection      |
| PRIM-04     | 04-02, 04-04 | Comparison operators ==, !=, <, >, <=, >=                                | ✓ SATISFIED  | vm.c: OP_EQUAL through OP_GREATER_EQUAL; all produce correct bool results |
| PRIM-05     | 04-02, 04-04 | Logical operators and, or, not with short-circuit evaluation             | ✓ SATISFIED  | compiler.c: emit_binary uses OP_JUMP_IF_FALSE for short-circuit; verified |
| PRIM-06     | 04-02, 04-04 | Line comments with `#`                                                   | ✓ SATISFIED  | Lexer (Phase 1) strips # comments; `# comment\nbark(42)` outputs "42"    |
| IO-01       | 04-03, 04-04 | `bark()` prints any type to stdout with automatic string conversion      | ✓ SATISFIED  | vm.c: OP_BARK calls value_print(val, stdout) then newline                 |
| DX-02       | 04-04        | Script execution via `pepper run file.poodle`                            | ✓ SATISFIED  | pepper.exe run hello_world.poodle works; usage message on bad args        |
| DX-03       | 04-03, 04-04 | Stack traces on runtime errors showing function names and line numbers   | ✓ SATISFIED  | Division by zero shows: message + `-->` location + source snippet + "at script (file:line)" |

**Note on DX-02:** REQUIREMENTS.md documents `pepper run file.pepper` (using `.pepper` extension), but the ROADMAP.md Phase 4 success criteria and plans explicitly use `.poodle`. The implementation uses `.poodle` throughout, which is internally consistent. The REQUIREMENTS.md text is a documentation artifact that was not updated when the extension was decided. This is a documentation inconsistency, not an implementation gap.

### Orphaned Requirements Check

No requirements from REQUIREMENTS.md are mapped to Phase 4 that do not appear in any plan's `requirements` field.

---

## Anti-Patterns Found

| File                          | Line    | Pattern                                             | Severity | Impact                                                          |
| ----------------------------- | ------- | --------------------------------------------------- | -------- | --------------------------------------------------------------- |
| `src/vm/vm.c`                 | 444-447 | `/* Placeholder for Phase 5 function calls */` OP_CALL stub | INFO     | Expected: Phase 4 does not implement general function calls. Only bark() is supported via OP_BARK. OP_CALL is correctly deferred to Phase 5. |
| `src/compiler/compiler.c`     | 291     | `"general function calls not yet supported"` error  | INFO     | Expected: matches OP_CALL stub. Non-bark() calls correctly error at compile time. |

Both "stubs" are intentional Phase 4 scope boundaries, not implementation gaps. OP_CALL is defined in the opcode set for forward compatibility; it correctly errors at runtime if somehow invoked. bark() uses the dedicated OP_BARK path, which is fully implemented and the correct Phase 4 design.

---

## Test Results

All 16 test suites pass (0 failures):

| Suite               | Tests | Status |
| ------------------- | ----- | ------ |
| test_value          | 40    | PASSED |
| test_compiler       | (554 lines) | PASSED |
| test_vm             | (1041 lines) | PASSED |
| test_integration    | 33    | PASSED |
| (12 earlier suites) | -     | PASSED |

Build: clean, no work to do (all up to date).

---

## Live Execution Verification

| Test                                       | Command                                  | Expected      | Actual        | Status |
| ------------------------------------------ | ---------------------------------------- | ------------- | ------------- | ------ |
| Hello World                                | `pepper run hello_world.poodle`          | Hello, world! | Hello, world! | PASS   |
| Exit code success                          | echo $? after success                    | 0             | 0             | PASS   |
| Exit code runtime error                    | `bark(1/0)` then echo $?                 | 1             | 1             | PASS   |
| Exit code compile error                    | bad parse, echo $?                       | 2             | 2             | PASS   |
| Runtime error stack trace                  | `let x: int = 10 / 0`                   | file:line + at script | Shown correctly | PASS |
| --disassemble flag                         | `--disassemble` on hello.poodle          | OP_CONSTANT + OP_BARK + OP_RETURN | Printed to stderr | PASS |
| --debug flag                               | `--debug` on hello.poodle               | [debug] Objects/Stack/Peak | Printed to stderr | PASS |
| PRIM-01 let/mut                            | `let x: int = 42\nbark(x)` etc.        | 42, 2         | 42, 2         | PASS   |
| PRIM-02 all types                          | bark of int/float/bool/str              | 42/3.14/good/bad/hello | Exact match | PASS |
| PRIM-03 arithmetic                         | +, -, *, /, %, string concat            | 3/6/21/3/1/hello world | Exact match | PASS |
| PRIM-04 comparison                         | <, >, ==, !=, >=, <=                    | good/good/good/good/good/bad | Exact match | PASS |
| PRIM-05 logical                            | and/or/not                              | good/bad/good/bad/bad | Exact match | PASS |
| PRIM-06 comments                           | `# comment\nbark(42)`                  | 42            | 42            | PASS   |

---

## Human Verification Required

### 1. Float formatting edge case

**Test:** Run `bark(1.5 + 2.5)` and observe the exact output.
**Expected:** Either `4` or `4.0` -- the plan says `%g` format so `4` (not `4.000000`). The integration tests verify `"4"`.
**Why human:** Float display precision is user-facing behavior that may warrant a specific look to confirm `%g` output is acceptable UX (e.g., users may expect `4.0` to distinguish from int `4`).

### 2. Cross-platform build verification

**Test:** Build and run tests on Linux or macOS.
**Expected:** All 16 test suites pass (Windows-only testing was done here due to Windows/mingw64 build environment).
**Why human:** ASan/UBSan not available on mingw64 GCC 15.1.0 (pre-existing environment limitation noted in 04-01 SUMMARY). Memory safety on Linux with ASan would strengthen confidence.

---

## Summary

Phase 4 goal is **fully achieved**. The milestone "bark('Hello, world!') from source to output" works end-to-end. All 5 ROADMAP success criteria are verified. All 11 requirement IDs (COMP-04, COMP-05, PRIM-01 through PRIM-06, IO-01, DX-02, DX-03) are satisfied by working, tested code. The full pipeline -- lex -> parse -> check -> compile -> execute -- is wired and operational in `src/main.c`. 16 test suites with 100+ tests all pass.

The only notable non-issue items are:
- OP_CALL stub is intentional Phase 4 scope boundary (Phase 5 will implement user-defined functions)
- REQUIREMENTS.md DX-02 text says `.pepper` extension but `.poodle` is the project's chosen extension per ROADMAP.md and all plans

---

_Verified: 2026-02-25_
_Verifier: Claude (gsd-verifier)_
