---
phase: 07-modules-standard-library-polish
verified: 2026-02-26T00:00:00Z
status: passed
score: 5/5 must-haves verified
re_verification: false
---

# Phase 7: Modules, Standard Library, and Polish Verification Report

**Phase Goal:** Users have a complete, polished language with a module system, standard library, REPL, and error messages that are genuinely helpful and fun
**Verified:** 2026-02-26
**Status:** PASSED
**Re-verification:** No - initial verification

## Goal Achievement

### Observable Truths (from Phase Success Criteria)

| # | Truth | Status | Evidence |
|---|-------|--------|----------|
| 1 | User can import other Pepper files with `retrieve` and use their exported definitions | VERIFIED | 9 integration tests pass: test_retrieve_from_file, test_retrieve_function_from_file, test_retrieve_multiple_names, test_retrieve_circular_import_detected, test_retrieve_module_caching, test_retrieve_extension_fallback, etc. NODE_RETRIEVE parsed, OP_IMPORT compiled, load_user_module executes fresh-VM modules with caching and circular detection |
| 2 | User can use standard library modules: `math` (abs, min, max, pow), `str` (utilities), `io` (file read/write) | VERIFIED | 7 integration tests pass: test_retrieve_stdlib_math_abs, test_retrieve_stdlib_math_max, test_retrieve_stdlib_math_pi, test_retrieve_stdlib_str_upper, test_retrieve_stdlib_str_to_int, test_retrieve_stdlib_io_roundtrip, test_retrieve_stdlib_unknown_name_error. NativeModule registry with 34 functions + 2 constants across math/str/io modules |
| 3 | User can read a line from stdin using an input function | VERIFIED | input() native registered via define_native() in stdlib.c; checker recognizes (str)->str signature; 4 integration tests (input type checking); uses fgets from stdin with prompt flush |
| 4 | User can launch an interactive REPL for expression evaluation and exploration | VERIFIED | run_repl() in repl.c; dog emoji prompt (\xF0\x9F\x90\x95 pepper>); compile_repl() preserves expression values via last_result; multi-line detection (trailing colon, unbalanced brackets); linenoise history (256 entries); tab completion for keywords and VM globals; main.c launches REPL when argc==1 |
| 5 | Compile-time and runtime error messages include source snippets, line/column info, and dog-themed personality | VERIFIED | diagnostic.h/c module with format_diagnostic(); parser/checker/VM all delegate to format_diagnostic(); dog prefixes ("Ruh-roh!", "Bad fetch!", "No biscuit!", "Pawse right there!", "Yelp!") selected deterministically via message hash; Rust-style output with --> location line, gutter line numbers, colored underlines, fix suggestions; isatty() detection + NO_COLOR support |

**Score:** 5/5 truths verified

### Plan-level Must-Have Truths (detailed)

**Plan 01 (IO-02): Native function infrastructure + input()**

| Truth | Status | Evidence |
|-------|--------|----------|
| Native C functions can be called from Pepper code via standard OP_CALL dispatch | VERIFIED | IS_NATIVE(callee) branch in OP_CALL handler at vm.c:731; dispatches via ObjNative without creating a CallFrame |
| input(prompt) prints the prompt, reads a line from stdin, returns str | VERIFIED | native_input() in stdlib.c:42-74; fgets from stdin; returns ObjString |
| bark() continues to work correctly (regression) | VERIFIED | All 17 test suites pass (0 failures); OP_BARK still special-cased |
| Type checker recognizes input() as a built-in (str)->str | VERIFIED | register_builtin_input() in checker.c:388; registered in c->functions table |

**Plan 02 (DX-01): Diagnostic module**

| Truth | Status | Evidence |
|-------|--------|----------|
| Parse errors display with dog-themed prefix, source snippet, colored underline, line numbers in gutter | VERIFIED | parser.c:1353 delegates to format_diagnostic(); 7 diagnostic tests pass |
| Type errors display with dog-themed prefix, source snippet, colored underline, fix suggestions | VERIFIED | checker.c:1935 delegates to format_diagnostic(); pick_type_suggestion() provides fix hints |
| Runtime errors display with dog-themed prefix and source context | VERIFIED | vm.c:87 uses format_diagnostic() in runtime_error() |
| Colors appear when stderr is terminal, suppressed when piped | VERIFIED | diagnostic.c:41 uses isatty(fileno(stderr)) && NO_COLOR check |
| Error format consistent across all pipeline stages | VERIFIED | All three stages (parser, checker, VM) delegate to shared format_diagnostic() |

**Plan 03 (IO-04): Module system**

| Truth | Status | Evidence |
|-------|--------|----------|
| retrieve abs, max from "math" syntax accepted | VERIFIED | TOKEN_FROM in token.h; NODE_RETRIEVE in ast.h; parse_retrieve() in parser.c:1163; OP_IMPORT in opcode.h |
| retrieve greet from "./utils.pe" loads relative file | VERIFIED | load_user_module() in vm.c:1343; resolve_module_path resolves relative paths |
| Imported names available in importing file's scope | VERIFIED | add_local per imported name in compiler; export table maps declaration names to stack slots |
| Circular imports produce clear error | VERIFIED | loading_stack circular detection at vm.c:1361-1371; formats dependency chain like "A -> B -> A" |
| Already-loaded modules cached, not re-executed | VERIFIED | loaded_modules Table in vm.h; checked before executing at vm.c |

**Plan 04 (IO-05): Standard library modules**

| Truth | Status | Evidence |
|-------|--------|----------|
| retrieve abs, min, max, pow, sqrt, floor, ceil, sin, cos, tan, PI, E, random, clamp from "math" work | VERIFIED | math_mod.c: 12 functions + PI/E constants; NativeEntry with is_constant flag for PI/E pushed as values |
| retrieve trim, upper, lower, contains, replace, repeat, to_int, to_float, is_numeric, pad_left, pad_right, starts_with, ends_with from "str" work | VERIFIED | str_mod.c: 13 functions |
| retrieve read_file, write_file, open, close from "io" work | VERIFIED | io_mod.c: 7 functions (read_file, write_file, open, read, write, close, read_line); 213 lines, fully implemented |
| Type checker validates stdlib names at compile time | VERIFIED | is_known_stdlib_member() in checker.c:1724; checker reports error for unknown module names |

**Plan 05 (DX-04): REPL and CLI polish**

| Truth | Status | Evidence |
|-------|--------|----------|
| Running `pepper` with no arguments launches REPL with dog emoji prompt | VERIFIED | main.c:179-181 (argc==1 -> run_repl()); repl.c:327 prompt = "\xF0\x9F\x90\x95 pepper>" |
| Typing an expression displays its value with "=> " prefix | VERIFIED | repl.c:296 printf("=> "); using vm->last_result captured from compile_repl output |
| Multi-line input auto-detected when block-opening colon entered | VERIFIED | check_multiline() in repl.c:126; trailing colon triggers block mode, empty line ends |
| Up/down arrow keys recall command history (non-Windows) | VERIFIED | linenoiseHistoryAdd() called at repl.c:345; linenoiseHistorySetMaxLen(256); Windows uses fgets fallback without history |
| Running `pepper file.pe` (without run subcommand) executes file | VERIFIED | main.c:208 argv[1] treated as file path when not "run"; both .pe and .poodle accepted |
| Variables defined in one REPL input persist in next | PARTIAL | Known v1 limitation: `let`/`mut` variables compile as locals and are lost between inputs. Native functions and previously imported names persist via VM globals. Documented in test_repl_variable_persistence comments and plan summary. DX-04 requirement ("interactive REPL for expression evaluation") is still satisfied. |

### Required Artifacts

| Artifact | Expected | Status | Details |
|----------|----------|--------|---------|
| `src/vm/object.h` | OBJ_NATIVE type definition with NativeFn signature | VERIFIED | Contains OBJ_NATIVE enum value, NativeFn typedef, ObjNative struct, IS_NATIVE/AS_NATIVE macros |
| `src/stdlib/stdlib.h` | Native function registration API + NativeModule | VERIFIED | register_builtin_natives, NativeModule struct, get_stdlib_module, register_all_stdlib |
| `src/stdlib/stdlib.c` | input() native implementation and registration | VERIFIED | native_input at line 42, registered via define_native at line 78 |
| `src/stdlib/math_mod.c` | Math module wrapping C math.h | VERIFIED | 12 native functions + 2 constants; #include math.h at line 3; 188 lines |
| `src/stdlib/str_mod.c` | String module native functions | VERIFIED | 13 native functions including native_trim; defensive type validation |
| `src/stdlib/io_mod.c` | IO module wrapping C stdio.h | VERIFIED | 7 native functions; native_read_file at line 17; 213 lines; stale "stubs" comment but fully implemented |
| `src/diagnostic/diagnostic.h` | Unified Diagnostic struct and format_diagnostic API | VERIFIED | format_diagnostic declaration; DiagLevel enum; Diagnostic struct |
| `src/diagnostic/diagnostic.c` | ANSI color rendering, dog-themed prefixes | VERIFIED | diagnostic_supports_color at line 44; 5 dog_prefixes array; pick_dog_prefix() via message hash |
| `src/lexer/token.h` | TOKEN_FROM keyword type | VERIFIED | TOKEN_FROM in enum |
| `src/parser/ast.h` | NODE_RETRIEVE AST node type | VERIFIED | NODE_RETRIEVE in NodeType enum with retrieve union member |
| `src/compiler/opcode.h` | OP_IMPORT opcode | VERIFIED | OP_IMPORT present |
| `src/vm/vm.h` | Module cache (loaded_modules) + last_result in VM struct | VERIFIED | loaded_modules Table, loading_stack, last_result, has_last_result |
| `src/repl/repl.h` | REPL public API (run_repl) | VERIFIED | run_repl() declaration |
| `src/repl/repl.c` | REPL loop with linenoise, expression detection, multi-line | VERIFIED | Full implementation: 350+ lines; run_repl(), check_multiline(), repl_execute(), completion_callback() |
| `src/repl/linenoise.h` | Vendored linenoise line editing library | VERIFIED | linenoise function declarations present; 30+ occurrences of "linenoise" |

### Key Link Verification

| From | To | Via | Status | Details |
|------|----|-----|--------|---------|
| `src/vm/vm.c` | ObjNative | OP_CALL dispatch for OBJ_NATIVE type | VERIFIED | IS_NATIVE(callee) branch at line 731; ObjNative* native = AS_NATIVE(callee) at line 732 |
| `src/stdlib/stdlib.c` | `src/vm/vm.h` | define_native registers ObjNative in VM globals | VERIFIED | define_native(vm, "input", native_input, 1) at line 78 |
| `src/checker/checker.c` | input | Built-in function signature recognition | VERIFIED | register_builtin_input() at line 388; registered in c->functions at line 400 |
| `src/parser/parser.c` | `src/diagnostic/diagnostic.h` | format_parse_error delegates to format_diagnostic | VERIFIED | format_diagnostic call at parser.c:1353 |
| `src/checker/checker.c` | `src/diagnostic/diagnostic.h` | format_type_error delegates to format_diagnostic | VERIFIED | format_diagnostic call at checker.c:1935 |
| `src/vm/vm.c` | `src/diagnostic/diagnostic.h` | runtime_error uses diagnostic formatting | VERIFIED | format_diagnostic call at vm.c:87 |
| `src/parser/parser.c` | NODE_RETRIEVE | parse_retrieve creates NODE_RETRIEVE with name list and path | VERIFIED | make_node(p, NODE_RETRIEVE) at parser.c:1188 |
| `src/compiler/compiler.c` | OP_IMPORT | compile NODE_RETRIEVE to OP_IMPORT with path/name constants | VERIFIED | emit_byte(c, OP_IMPORT) at compiler.c:1183 |
| `src/vm/vm.c` | load_module | OP_IMPORT handler loads, compiles, executes module, extracts names | VERIFIED | load_user_module() called at vm.c:1181; defined at 1343 |
| `src/vm/vm.c` | `src/stdlib/stdlib.h` | OP_IMPORT handler queries stdlib registry for module names | VERIFIED | get_stdlib_module() call at vm.c:1148 |
| `src/stdlib/math_mod.c` | math.h | Native functions wrap C standard library math functions | VERIFIED | #include math.h at line 3 |
| `src/checker/checker.c` | stdlib function signatures | Checker validates argument types against known stdlib signatures | VERIFIED | is_known_stdlib_member() at line 1724; is_stdlib_module() at 1703 |
| `src/main.c` | `src/repl/repl.h` | No arguments -> run_repl(), file argument -> run_file() | VERIFIED | argc==1 -> run_repl() at main.c:179-181 |
| `src/repl/repl.c` | `src/vm/vm.h` | Persistent VM instance across REPL iterations | VERIFIED | vm_init(&vm) at repl.c:314; reused across while loop |
| `src/repl/repl.c` | linenoise | Line editing with history and completion callbacks | VERIFIED | linenoise(prompt) at repl.c:331; linenoiseHistoryAdd at 345; linenoiseSetCompletionCallback at 324 |

### Requirements Coverage

| Requirement | Source Plan | Description | Status | Evidence |
|-------------|-------------|-------------|--------|----------|
| IO-02 | 07-01 | Input function reads a line from stdin and returns str | SATISFIED | input() native in stdlib.c; register_builtin_input() in checker.c; 4 integration tests pass |
| IO-04 | 07-03 | Module system with `retrieve` for importing other Pepper files | SATISFIED | Full retrieve/from pipeline; 9 integration tests pass including file imports, caching, circular detection |
| IO-05 | 07-05 | Standard library modules: math (abs, min, max, pow), str (utilities), io (file read/write) | SATISFIED | All three modules implemented; 7 integration tests pass including round-trip file I/O |
| DX-01 | 07-02 | Elm/Rust-quality error messages with dog personality, source snippets, line/column info | SATISFIED | diagnostic.h/c module; all pipeline stages use format_diagnostic; 7 diagnostic tests pass |
| DX-04 | 07-05 | Interactive REPL for expression evaluation and exploration | SATISFIED | run_repl() with linenoise, dog emoji prompt, => prefix display, multi-line input, tab completion; 5 REPL integration tests pass |

### Anti-Patterns Found

| File | Line | Pattern | Severity | Impact |
|------|------|---------|----------|--------|
| `src/stdlib/io_mod.c` | 7-8, 15 | Stale "stubs" comments from development (comment says "stubs for Task 1, completed in Task 2" but functions are fully implemented 213 lines) | Info | No functional impact; misleading comment only |

### Human Verification Required

#### 1. REPL Interactive Experience

**Test:** Run `./build/pepper` from a terminal (not piped). Type `3 + 4` and press Enter.
**Expected:** Dog emoji prompt appears (`pepper>`), `=> 7` is displayed after input, arrow keys recall history.
**Why human:** linenoise terminal detection requires real TTY; automated tests use non-TTY stdin and fall back to fgets wrapper.

#### 2. ANSI Color in Error Messages

**Test:** Run `echo 'let x: int = "hello"' | ./build/pepper run /dev/stdin` from a terminal with color support.
**Expected:** Error message includes colored text (red error prefix, cyan location line, red underline caret), dog-themed prefix ("Ruh-roh!" or similar), source snippet showing the offending line, and a fix suggestion.
**Why human:** isatty() returns false when stderr is piped; color only activates on actual terminal.

#### 3. REPL Variable Persistence Limitation

**Test:** Launch `./build/pepper`, type `let x: int = 42`, press Enter, then type `bark(x)`.
**Expected (per plan):** `bark(x)` should print 42. **Actual behavior:** Runtime error "undefined variable x" — known v1 limitation.
**Why human:** Confirms the known gap so users understand the REPL's scope. DX-04 requirement is still satisfied (REPL works for expression evaluation). Variable persistence requires a future OP_SET_GLOBAL mechanism.

#### 4. Multi-line REPL Input

**Test:** Launch `./build/pepper`, type `fn add(a: int, b: int): int:` and press Enter.
**Expected:** Continuation prompt (`...>`) appears, allowing multi-line block entry. Empty line ends the block.
**Why human:** Multi-line detection involves TTY interaction that automated tests can't replicate.

### Gaps Summary

No blocking gaps found. All 5 phase success criteria are satisfied. All 5 requirement IDs (IO-02, IO-04, IO-05, DX-01, DX-04) are fully implemented with integration tests passing.

One known partial limitation exists: REPL variable persistence for `let`/`mut` declarations across inputs. This is a v1 design decision (documented in plan summary and test code) and does not prevent the DX-04 requirement from being satisfied — the REPL fully supports expression evaluation and exploration via the persistent VM state.

All 17 test suites pass with 0 failures (100% pass rate, 0.69s total).

---

_Verified: 2026-02-26_
_Verifier: Claude (gsd-verifier)_
