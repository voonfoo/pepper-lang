# Testing & Quality Engineering Plan

Pepper currently ships 17 ctest executables (all 17 pass in the Release build; 0/17 are runnable in Debug on this macOS/AppleClang-17 host due to an ASan-runtime startup deadlock that is an environmental issue, not a Pepper bug). The test corpus covers the core pipeline well for its v1.0 baseline: arena, lexer (basic, errors, indent, literals), parser (expr, stmt, integration), type-checker (expr, fn), compiler, VM (arithmetic/control-flow), table, array, value, diagnostic, and a 3000+ line integration test. However, the 26 opcodes added post-v1.0 (collections, closures, inheritance, type-check patterns, import) have no direct VM unit tests; the four collection types (dict, set, tuple, matrix) have no script-mode integration tests; 28 example programs and 10 stress tests are never run in CI; sanitizer coverage is effectively absent on the primary macOS developer machine; and there is no fuzz harness, code coverage measurement, or automated performance budget. The v1.2 REPL work (phases 14–17) adds further untested surface: there is no standalone `test_repl` binary in the ctest suite.

---

## Prioritized Summary Table

| Priority | Item | Severity / Impact | Effort |
|---|---|---|---|
| P0 | Add Linux CI job with ASan/UBSan (sanitizer coverage) | High — three confirmed memory/UB bugs currently undetectable | Small |
| P0 | Add Release build + ctest in CI (at least one platform) | High — zero test execution guarantee on macOS; optimizer UB invisible | Small |
| P1 | Direct VM unit tests for the 26 post-v1.0 opcodes | High — any opcode regression is only visible in high-level integration tests | Medium |
| P1 | Script-mode integration tests for dict/set/tuple/matrix | Medium — four v1.1 collection types have zero script-mode test coverage | Medium |
| P1 | Per-test CTest timeout | Medium — a hanging test stalls CI for 6 hours | Small |
| P2 | Golden-output regression tests for example .poodle files | Medium — 28 programs never run in CI; output regressions are invisible | Small |
| P2 | Stress-test PASS/FAIL self-check harness | Low — embedded `FAIL:` lines in stress files are never checked | Small |
| P2 | Integration test capture buffer overflow guard | Medium — latent silent-truncation false-positive risk at 4096 bytes | Small |
| P3 | Fuzz harnesses for lexer+parser pipeline | Medium — lexer/parser confirmed crash-prone (infinite loop, stack overflow) | Medium |
| P3 | Standalone REPL test binary (`test_repl`) | Medium — REPL persistence/rollback has no dedicated unit coverage | Medium |
| P3 | Code coverage measurement in CI | Medium — 26-opcode gap is invisible without coverage data | Small |
| P4 | Performance regression suite (stress test timings) | Medium — 10–18 s stress tests exist but no timing budget enforced | Small |
| P4 | Arithmetic overflow + matrix-dim + table-churn unit tests | High — UBSan-class bugs verified but lacking targeted regression tests | Medium |

---

## P0 — Restore Sanitizer Coverage on Linux CI

### Problem
The only sanitized build (Debug + `-fsanitize=address,undefined`) cannot execute on this macOS 15 / AppleClang 17 host: every Debug binary deadlocks inside the ASan runtime before `main()` is reached (confirmed by `sample` output: `AsanInitInternal → StaticSpinMutex::LockSlow` spinning forever). All 17 ctest tests pass, but only in the sanitizer-free Release build. Meanwhile, three confirmed high-severity bugs — `INT64_MIN / -1` signed-overflow UB (`vm.c:1308–1335`), matrix dimension `int` overflow to heap-OOB (`object.c:168`), and array element retain/release imbalance (`object.c:269–275`) — are exactly the class of defect that ASan/UBSan surface automatically.

### Why it matters
Without sanitizer execution, memory-safety and UB bugs accumulate silently and are only discovered by users. The current CI matrix (`ci.yml:21–23,47`) runs `macos-latest` with Debug+ASan, which provides no test signal on macOS 15. The Linux runners (`ubuntu-latest` with GCC and clang) do not share this deadlock.

### Proposed approach
1. Verify that the `ubuntu-latest` CI jobs actually execute tests (they should; the ASan deadlock is AppleClang-17-specific).
2. Add `ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 halt_on_error=1` as environment variables on the Linux Debug ctest step in `ci.yml` so UBSan reports are visible rather than silently swallowed.
3. Add a `PEPPER_ENABLE_SANITIZERS` CMake option (default `ON` in Debug on non-MSVC) in `CMakeLists.txt:8–15` so a developer on macOS 15 can configure a sanitizer-free debug build (`-DPEPPER_ENABLE_SANITIZERS=OFF`) without switching to Release.
4. Document the macOS ASan caveat in `CONTRIBUTING.md` and as a comment in `ci.yml` above the macOS configure step.

**File references:** `CMakeLists.txt:8–15`, `.github/workflows/ci.yml:21–23,47`

**Effort:** Small  
**Dependencies/Risks:** None. The Linux jobs are assumed to work with ASan; verify before declaring done.

---

## P0 — Add Release Build + ctest in CI

### Problem
`ci.yml:47,51` configures all four matrix legs (ubuntu-gcc, ubuntu-clang, macos-clang, windows-msvc) with `CMAKE_BUILD_TYPE=Debug`. There is no Release CI job. On macOS the Debug job cannot execute any tests (see above). On Windows the VS generator silently ignores `CMAKE_BUILD_TYPE` at configure time (`ci.yml:51`), making the flag a no-op — only `cmake --build --config Debug` on line 54 selects the config. Net result: macOS CI provides zero test coverage today, and Windows CI relies on the VS generator's multi-config behavior rather than a clean CMake-controlled flag.

The Release build (`-O2`, no sanitizers) exercises different code paths: the optimizer can fold, reorder, or eliminate code in ways that expose latent UB. It is also the build that all users will actually run.

### Proposed approach
1. Add a matrix dimension `build_type: [Debug, Release]` to `ci.yml`, or add a separate `test-release` job.
2. For the Release job, configure with `-DCMAKE_BUILD_TYPE=Release`, build, run `ctest --test-dir build`, then run a smoke check across core examples:
   ```yaml
   - name: Run examples (Release)
     run: |
       for f in fibonacci fizzbuzz sorting breeds closures; do
         ./build/pepper examples/${f}.poodle || exit 1
       done
   ```
3. For Windows, add `-G Ninja` and `uses: ilammy/msvc-dev-cmd@v1` so the single-config Ninja generator works uniformly, or remove the Ninja install step and rely on the VS generator with explicit `--config` flags consistently.
4. Add `--timeout 60` to every `ctest` invocation (see P1 timeout item) as a backstop against hanging sanitized tests.

**File references:** `.github/workflows/ci.yml:44–57`, `CMakeLists.txt:18–21`

**Effort:** Small  
**Dependencies/Risks:** Windows Ninja setup requires `ilammy/msvc-dev-cmd@v1`; can skip that leg initially and just add the ubuntu Release job.

---

## P1 — Direct VM Unit Tests for 26 Post-v1.0 Opcodes

### Problem
`tests/test_vm.c` directly exercises only 29 opcodes covering the v1.0 baseline (constants, arithmetic, comparison, local/global get/set, jumps, call/return, bark). All 26 opcodes introduced for v1.1+ features have zero direct unit tests:

- Collection creation: `OP_ARRAY_NEW`, `OP_DICT_NEW`, `OP_SET_NEW`, `OP_TUPLE_NEW`, `OP_MATRIX_NEW`
- Collections mutation: `OP_ARRAY_PUSH`, `OP_INDEX_GET`, `OP_INDEX_SET`, `OP_LENGTH`
- Closures: `OP_CLOSURE`, `OP_GET_UPVALUE`, `OP_SET_UPVALUE`, `OP_CLOSE_UPVALUE`
- Breed/class: `OP_CLASS`, `OP_GET_PROPERTY`, `OP_SET_PROPERTY`, `OP_METHOD`, `OP_INHERIT`, `OP_INVOKE`, `OP_INVOKE_LONG`, `OP_SUPER_INVOKE`
- Other: `OP_TYPE_CHECK`, `OP_IMPORT`, `OP_FOR_INT_INIT`, `OP_FOR_INT_STEP`, `OP_TO_STRING`

These are exercised only indirectly through `test_integration.c`. When a bug exists in, for example, `OP_SUPER_INVOKE`'s stack-frame manipulation or `OP_CLOSE_UPVALUE`'s heap promotion, the only failing test is a high-level REPL parity test with no direct pointer to the opcode.

### Why it matters
Opcode-level tests can use controlled byte sequences (the existing `test_vm.c` chunk-building pattern), run in microseconds, and pinpoint failures to a specific instruction. They are the cheapest regression guard for the most complex VM paths.

### Proposed approach
1. Add `tests/test_vm_collections.c` using the existing `run_chunk()` + `write_chunk()` + `chunk_add_constant()` pattern from `test_vm.c`.
2. Priority order for test coverage:
   - **`OP_CLOSURE` + upvalue ops** — closure semantics are the subtlest; test a closure capturing a local, modifying it via `OP_SET_UPVALUE`, and `OP_CLOSE_UPVALUE` promoting to the heap.
   - **`OP_INHERIT` + `OP_SUPER_INVOKE`** — inheritance dispatch involves frame manipulation; test that the parent method is called and `paw` resolves correctly.
   - **`OP_ARRAY_NEW` / `OP_DICT_NEW` / `OP_TUPLE_NEW` / `OP_MATRIX_NEW`** — one basic test per collection constructor confirming the object type and element count.
   - **`OP_FOR_INT_INIT` / `OP_FOR_INT_STEP`** — test that a loop from 0 to 5 produces the correct iteration count; test the INT64_MAX boundary behaviour once the overflow fix (from the bug report) is applied.
   - **`OP_INDEX_GET` / `OP_INDEX_SET`** — array and dict indexed access.
   - **`OP_TYPE_CHECK`** — confirm that a breed isinstance check returns the correct bool.
3. Register the new test file in `tests/CMakeLists.txt` via the existing `pepper_add_test` function.
4. Add `set_tests_properties` TIMEOUT on the new targets (see P1 timeout item).

**File references:** `tests/test_vm.c:1` (pattern source), `src/compiler/opcode.h:1` (full enum), `tests/CMakeLists.txt:13–25`

**Effort:** Medium (each opcode test is 20–40 lines; ~26 opcodes × ~30 lines = ~800 lines, splittable across two files)  
**Dependencies/Risks:** Requires understanding the chunk-building pattern already used in `test_vm.c`. The `OP_IMPORT` test would require a mock stdlib registration — can be deferred to a later pass.

---

## P1 — Script-Mode Integration Tests for dict/set/tuple/matrix

### Problem
A search of `test_integration.c` for `run_program()` usage involving the four v1.1 collection types returns zero results. The only integration-level coverage for dict, set, tuple, and matrix is inside the v1.2 REPL parity tests (`test_repl_parity_dict_single_input`, etc.), each testing only one or two operations in REPL mode. Checker-level tests for these types are also absent from `test_checker_expr.c` and `test_checker_fn.c`.

A regression in script-mode `OP_DICT_NEW` (e.g., wrong stack discipline when the compiler generates a different opcode sequence in non-REPL mode) would produce no test failure.

### Why it matters
REPL mode and script mode go through the same compiler but different execution contexts. The v1.2 work adds REPL-specific state management (globals snapshot, rollback) that is absent in script mode. A bug that only manifests in script mode would pass all REPL parity tests.

### Proposed approach
Add a new block in `test_integration.c` (or a new `test_integration_collections.c`) using `run_program()`. Minimum coverage per type:

**dict:**
```c
// creation + get by key + missing key runtime error + length
// iteration over keys/values
// nested dict (dict[str, dict[str, int]])
```

**set:**
```c
// creation + has() + add() + remove()
// union/intersect/diff between two sets
```

**tuple:**
```c
// creation + indexed access
// tuple in function return type
// tuple unpacking (if supported; else document the gap)
```

**matrix:**
```c
// creation via Matrix.zeros / Matrix.identity
// element get/set
// row/col bounds errors (expect runtime error, not crash)
// matrix * matrix (dot product)
```

Also add checker unit tests in `test_checker_expr.c` for:
- `dict[int, str]` vs `dict[str, int]` type mismatch (should error)
- `set[int]` element-type enforcement
- Tuple indexed-access type inference

**File references:** `tests/test_integration.c:2365–2454` (REPL parity section), `tests/test_checker_expr.c:1`

**Effort:** Medium (~600 lines across both files)  
**Dependencies/Risks:** The matrix dimension overflow bug (`object.c:168`) should be fixed first so the bounds-error test does not itself crash.

---

## P1 — Per-Test CTest Timeout

### Problem
`tests/CMakeLists.txt` has no `TIMEOUT` properties on any test, and `ci.yml` passes no `--timeout` flag to `ctest`. The Debug+ASan build deadlocks on macOS before `main()` is reached. A single hanging test will stall the CI job until GitHub Actions kills it after 6 hours.

### Why it matters
This is a CI reliability issue today (the macOS Debug job likely hangs), and a future robustness issue: the `breed-keyword-field-parser-infinite-loop-crash` bug causes the parser to spin indefinitely on certain inputs. Until every such bug is fixed, a test that triggers one will hang CI.

### Proposed approach
1. Add a `TIMEOUT` property inside the `pepper_add_test` CMake function (`tests/CMakeLists.txt:13–25`):
   ```cmake
   function(pepper_add_test test_name test_source)
     ...
     set_tests_properties(${test_name} PROPERTIES TIMEOUT 60)
   endfunction()
   ```
2. In `ci.yml`, also pass `--timeout 60` as a belt-and-suspenders backstop:
   ```yaml
   - name: Test
     run: ctest --test-dir build --timeout 60 -V
   ```
3. For the macOS Debug leg specifically, add `MallocNanoZone=0` as an environment variable (known to help some ASan-init scenarios) as a secondary workaround while the sanitizer issue is tracked.

**File references:** `tests/CMakeLists.txt:13–25`, `.github/workflows/ci.yml:56–57`

**Effort:** Small (< 10 lines of CMake + YAML)  
**Dependencies/Risks:** None.

---

## P2 — Golden-Output Regression Tests for Example Programs

### Problem
The `examples/` directory contains 28 `.poodle` files, including 15 functional programs and 10 stress tests. None are referenced in `tests/CMakeLists.txt` or `ci.yml`. Three of the stress tests have companion Python reference implementations (`stress_astar.py`, `stress_astar_xl.py`, `stress_dijkstra.py`) that are also never used for comparison. A regression that changes the output of `fizzbuzz.poodle` or `sorting.poodle` would not be caught by any existing test.

### Why it matters
The example programs exercise the complete pipeline end-to-end (lexer → parser → checker → compiler → VM) in a way that unit tests cannot. They are also the primary documentation of the language for new users — a silent output regression undermines trust.

### Proposed approach

**Phase 1 — Smoke tests (no golden files needed):**
Add `add_test` entries in `tests/CMakeLists.txt` for the seven core examples used in ground truth verification, checking only exit code 0:
```cmake
foreach(example fibonacci fizzbuzz sorting breeds closures astar dijkstra)
  add_test(NAME example_${example}
    COMMAND $<TARGET_FILE:pepper_exe>
            ${CMAKE_SOURCE_DIR}/examples/${example}.poodle)
  set_tests_properties(example_${example} PROPERTIES TIMEOUT 30)
endforeach()
```

**Phase 2 — Golden output files:**
1. Run each example once with the Release binary and save output: `./build-rel/pepper examples/fibonacci.poodle > tests/golden/fibonacci.expected`
2. Add a CMake test that runs the example and diffs against the golden file:
   ```cmake
   add_test(NAME example_${example}_golden
     COMMAND ${CMAKE_COMMAND} -E compare_files
       <(./pepper ${example}.poodle)
       ${CMAKE_SOURCE_DIR}/tests/golden/${example}.expected)
   ```
   (Use `PASS_REGULAR_EXPRESSION` for outputs with timing-dependent content.)

**Phase 3 — Python cross-validation for stress tests:**
For `stress_astar`, `stress_dijkstra`: extract the final numeric result line (e.g., `Path found! Length: N steps`) from both Pepper and Python outputs and compare. This validates algorithmic correctness independent of formatting.

**File references:** `tests/CMakeLists.txt:1–44`, `examples/stress_astar.py:1`, `examples/stress_dijkstra.py:1`

**Effort:** Small (Phase 1: ~20 lines CMake; Phase 2: ~10 min to generate + ~30 lines CMake)  
**Dependencies/Risks:** Golden files must be regenerated when intentional output changes are made. Use a `make update-golden` target to reduce friction.

---

## P2 — Stress-Test PASS/FAIL Self-Check Harness

### Problem
`stress_arithmetic.poodle` (lines 13, 20), `stress_arrays.poodle`, and other stress files embed their own correctness assertions by barking `PASS: large addition` or `FAIL: large addition`. However, no test harness checks this output. A computation bug that triggers a `FAIL:` line would exit 0 and be completely invisible in CI.

### Why it matters
The stress tests are the only programs that exercise edge values and large-scale computation. Their self-check output is wasted signal if never observed automatically.

### Proposed approach
Register each stress test as a CTest entry with `PASS_REGULAR_EXPRESSION` and `FAIL_REGULAR_EXPRESSION`:
```cmake
foreach(stress arithmetic arrays breeds closures control_flow recursion strings)
  add_test(NAME stress_${stress}
    COMMAND $<TARGET_FILE:pepper_exe>
            ${CMAKE_SOURCE_DIR}/examples/stress_${stress}.poodle)
  set_tests_properties(stress_${stress} PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION "PASS"
    FAIL_REGULAR_EXPRESSION "FAIL:")
endforeach()
```
For the timing-sensitive stress tests (`stress_astar`, `stress_dijkstra`, `stress_astar_xl`), use only `PASS_REGULAR_EXPRESSION "Path found|Shortest path"` to confirm correctness without requiring specific timings.

**File references:** `examples/stress_arithmetic.poodle:13–20`, `tests/CMakeLists.txt:1`

**Effort:** Small (~20 lines CMake)  
**Dependencies/Risks:** None. The `stress_astar_xl.poodle` timeout should be set to 60s on CI (it runs ~17.5s locally in Release).

---

## P2 — Integration Test Capture Buffer Overflow Guard

### Problem
`tests/test_integration.c:34` declares `static char captured_output[4096]`. The `capture_end()` function at line 60 reads up to `sizeof(captured_output) - 1 = 4095` bytes. If a test program produces more than 4095 bytes of output, `captured_output` is silently truncated. Any `TEST_ASSERT_EQUAL_STRING` comparison against such truncated output can produce a false-positive pass if the expected string is also truncated to the same prefix. No overflow is signalled.

### Why it matters
Current stress test outputs are 1218–1923 bytes (safely under the limit), but a future integration test checking large-output programs or the REPL with many statements could silently lie. This is a reliability issue for the test infrastructure itself.

### Proposed approach
1. After the `fread` call in `capture_end()`, add an assertion:
   ```c
   TEST_ASSERT_MESSAGE(n < sizeof(captured_output) - 1,
     "captured_output truncated — increase buffer size");
   ```
2. As a longer-term fix, increase the buffer to 65536 bytes (64 KB), which is negligible for a test binary and handles any realistic program output.
3. Alternatively, `stat()` the temp file for its true size, allocate dynamically, and read all of it — this eliminates the cap entirely.

**File references:** `tests/test_integration.c:34,60`

**Effort:** Small (2–5 lines)  
**Dependencies/Risks:** None. Option 3 requires heap allocation and a corresponding free in `capture_end()`; options 1+2 are simpler.

---

## P3 — Fuzz Harnesses for Lexer + Parser Pipeline

### Problem
The lexer has 15 targeted error tests (`test_lexer_errors.c`) but no adversarial coverage. The confirmed parser bugs — `breed`-field infinite loop (`parser.c:1555–1585`), recursive-descent stack overflow (`parser.c:919–936`), and f-string sub-parser error discard (`parser.c:639–657`) — are exactly the defects libFuzzer finds automatically. A libFuzzer harness requires fewer than 30 lines of C.

### Why it matters
Pepper runs untrusted `.poodle` files and provides a REPL. Any `.poodle` file that hangs or crashes the interpreter is a denial-of-service vector. The fuzz harness would have caught the `breed`-field infinite-loop bug (which burns all RAM with no diagnostic) immediately.

### Proposed approach
1. Create `tests/fuzz_pipeline.c`:
   ```c
   #include "lexer/lexer.h"
   #include "parser/parser.h"
   #include "checker/checker.h"
   
   int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
       // Null-terminate a copy
       char* src = malloc(size + 1);
       if (!src) return 0;
       memcpy(src, data, size);
       src[size] = '\0';
       
       Lexer lexer; lexer_init(&lexer, src, "<fuzz>");
       Parser parser; parser_init(&parser, &lexer);
       ASTNode* ast = parse(&parser);
       if (ast) {
           CheckerState checker; checker_init(&checker);
           check_program(&checker, ast);
           checker_free(&checker);
           ast_free(ast);
       }
       parser_free(&parser);
       free(src);
       return 0;
   }
   ```
2. Add a CMake option `-DPEPPER_FUZZ=ON` that compiles `fuzz_pipeline.c` with `-fsanitize=fuzzer,address,undefined` (Linux clang only).
3. Seed the corpus with all `.poodle` files from `examples/` — structured input gives coverage much faster than pure random mutation.
4. Add a `fuzz.yml` GitHub Actions workflow triggered manually (`workflow_dispatch`) that runs the fuzzer for 300 seconds on ubuntu-clang and uploads any crashing inputs as artifacts.
5. Optionally add `tests/fuzz_vm.c` that feeds arbitrary byte streams as raw bytecode to the VM's `vm_run()` — tests the dispatch loop's bounds checking.

**File references:** `src/lexer/lexer.h`, `src/parser/parser.h`, `src/checker/checker.h`, `.github/workflows/ci.yml:1`

**Effort:** Medium (harness is small; CMake integration and CI workflow take the bulk of the time)  
**Dependencies/Risks:** Requires Linux clang (libFuzzer not available with MSVC or GCC without additional setup). The `breed`-field infinite-loop bug must be fixed before the fuzzer will make progress, since it currently hangs rather than crashes (ASan only detects crashes/OOB, not infinite loops — use `ASAN_OPTIONS=detect_leaks=0` and a wall-clock timeout via the fuzzer's `-max_total_time=300` flag).

---

## P3 — Standalone REPL Test Binary (`test_repl`)

### Problem
The v1.2 work (phases 14–17) adds significant REPL behaviour: persistent cross-input state (variables, functions, breeds), type checking, per-statement error rollback with globals snapshot, and expression auto-display. None of this is covered by a dedicated `test_repl` binary in the ctest suite. The ground truth confirms REPL behaviour is covered only indirectly via `test_integration.c` REPL parity tests (phases 14–17 plan docs) and manual piped-stdin testing. There is no automated test for the rollback correctness of `globals_snapshot_restore()` (`repl.c:277–311`).

### Why it matters
The REPL is the primary interactive surface of Pepper and the focus of active v1.2 development. Phases 18 and 19 (multi-line input, redefinition, `:type` introspection) add further complex state. Without a dedicated test binary, regressions in rollback or persistence go unnoticed until a user reports them.

### Proposed approach
1. Create `tests/test_repl.c` with a `repl_test_harness()` that:
   - Initializes the REPL state (`init_repl_state`)
   - Submits a sequence of inputs via `repl_execute()`
   - Asserts on output strings, error codes, and state (e.g., globals count)
2. Priority test cases:
   - **Persistence:** `let x: int = 42` then `bark(x)` in a second call → outputs `42`
   - **Rollback:** `let arr: [int] = [1,2,3]` then `bark(arr[10])` → runtime error, session continues, `bark(123)` → `123`
   - **Type-check rejection:** `let y: int = "hello"` → compile error, no state change
   - **Function persistence:** define a function `fn add(a: int, b: int): int`, then call it in a later input
   - **Breed persistence:** define a breed, construct an instance in a later input
   - **Redefinition (Phase 19):** once implemented, test that redefining a global replaces rather than shadows
3. Register in `tests/CMakeLists.txt` via `pepper_add_test`.

**File references:** `src/repl/repl.c:277–311,392`, `tests/test_integration.c:2365–2454`

**Effort:** Medium (~400–600 lines; the test harness infrastructure is the most work)  
**Dependencies/Risks:** Requires `repl_execute()` to be callable without the linenoise interactive loop. The current `repl_execute()` (`repl.c:329`) already handles string input directly, so this should be straightforward.

---

## P3 — Code Coverage Measurement in CI

### Problem
Neither `CMakeLists.txt` nor `ci.yml` configures gcov/lcov coverage instrumentation. The 17/17 test pass rate provides no information about which branches of the 2968-line VM dispatch switch, the 4000-line type checker, or the compiler are actually reached. The 26-opcode coverage gap identified above is invisible without coverage data.

### Why it matters
Code coverage is the cheapest way to visualise which language features lack test coverage and to prioritise where to add tests. For a language implementation where the VM dispatch switch has 55+ `case` labels, branch coverage of that switch is particularly informative.

### Proposed approach
1. Add a CMake option `PEPPER_COVERAGE` in `CMakeLists.txt`:
   ```cmake
   option(PEPPER_COVERAGE "Enable gcov coverage instrumentation" OFF)
   if(PEPPER_COVERAGE)
     target_compile_options(pepper_lib PRIVATE --coverage)
     target_link_options(pepper_lib PRIVATE --coverage)
   endif()
   ```
2. Add a coverage CI job (ubuntu-gcc only) to `ci.yml`:
   ```yaml
   coverage:
     runs-on: ubuntu-latest
     steps:
       - uses: actions/checkout@v4
       - run: cmake -B build-cov -DCMAKE_BUILD_TYPE=Debug
                    -DPEPPER_ENABLE_SANITIZERS=OFF
                    -DPEPPER_COVERAGE=ON
                    -DCMAKE_C_COMPILER=gcc
       - run: cmake --build build-cov
       - run: ctest --test-dir build-cov --timeout 60
       - run: lcov --capture --directory build-cov --output-file coverage.info
       - run: genhtml coverage.info --output-directory coverage-html
       - uses: codecov/codecov-action@v4
         with: { files: coverage.info }
   ```
3. Set a target: > 80% branch coverage on `src/vm/vm.c` (the dispatch switch) as a visible metric.

**File references:** `CMakeLists.txt:1`, `.github/workflows/ci.yml:1`

**Effort:** Small (~25 lines of CMake + YAML)  
**Dependencies/Risks:** Requires `lcov` on the runner (`sudo apt-get install lcov`). Must disable sanitizers for coverage (they conflict). Codecov is free for open-source.

---

## P4 — Targeted Tests for Verified UB/Memory-Safety Bugs

### Problem
Three confirmed high-severity bugs have no regression tests:
1. `INT64_MIN / -1` and `INT64_MIN % -1` crash with SIGFPE on x86 (`vm.c:1308–1335`)
2. Matrix dimension product overflow → heap OOB (`object.c:168`)
3. Array element refcount imbalance → UAF for interned strings (latent; `object.c:269–275`)

Once fixed, these bugs have no automated guard preventing regression.

### Why it matters
These are the highest-risk bugs found in the audit. They are also the bugs that automated sanitizers (UBSan for #1, ASan for #2 and #3) would catch on Linux CI — but only if the test cases exist to exercise the code paths.

### Proposed approach
Add to `tests/test_vm.c` (or `test_vm_collections.c`):

**Arithmetic overflow edge values:**
```c
// After INT64_MIN/-1 fix: expect clean "number too big" runtime error
void test_divide_intmin_by_neg_one(void) {
    // build a chunk that pushes INT64_MIN, pushes -1, executes OP_DIVIDE
    // assert result is INTERPRET_RUNTIME_ERROR (not SIGFPE crash)
}
// Similarly for OP_MODULO
```

**Matrix dimension overflow:**
```c
// After fix: Matrix(100000, 100000) should raise a runtime error
void test_matrix_oversized_dimensions(void) {
    // run_program("let m = Matrix(100000, 100000)") — expect runtime error, exit 2
}
```

**Table delete + reinsert (guards against the tombstone-count regression):**
```c
// Insert 10 items, delete 5, reinsert 5 with different keys
// Assert table_get finds all 10 live items and count == 10
```

**IO handle table:**
```c
// Open 65 files (> 64 limit) — assert last open returns error, not crash
// Close one — assert a new open succeeds (slot reclaimed)
```

**File references:** `src/vm/vm.c:1308–1335`, `src/vm/object.c:168–175`, `src/common/table.c:97–123`, `src/stdlib/io_mod.c:61`

**Effort:** Medium (8–12 individual test functions, ~300 lines total)  
**Dependencies/Risks:** The bug fixes must land first. These tests are primarily regression guards, so they should be written alongside the fixes.

---

## P4 — Performance Regression Suite

### Problem
`stress_astar.poodle` runs ~10.5s, `stress_astar_xl.poodle` ~17.5s, and `stress_dijkstra.poodle` ~10s in the Release build. Python reference implementations exist for all three. CTest has no `TIMEOUT` property on these, no timing capture, and no comparison with the Python baseline. A 2× regression in loop execution or method dispatch would roughly double these numbers invisibly.

### Why it matters
As a compiled language, Pepper has a performance story to tell. A VM dispatch regression or a closure-allocation change that adds per-iteration heap allocation could turn a 10s benchmark into a 30s benchmark without any test failure.

### Proposed approach
1. **Short-term (conservative timeouts):** Register the three slow stress tests as CTest entries with `TIMEOUT 60` (6× headroom). A catastrophic regression (10s → 60s) would fail CI. Add `PASS_REGULAR_EXPRESSION "Path found|Total path"` to confirm correctness.
2. **Medium-term (Python ratio check):** Add a benchmark script `bench/run_bench.sh` that:
   - Times `pepper stress_astar.poodle` and `python3 stress_astar.py`
   - Prints the ratio
   - Fails if Pepper is more than 5× slower than Python (a generous budget given Pepper's reference-counting overhead)
3. **Long-term:** Integrate with a benchmarking action (e.g., `benchmark-action/github-action-benchmark`) that stores timing history per commit and posts a PR comment when a regression exceeds 20%.

**File references:** `examples/stress_astar.poodle`, `examples/stress_astar.py`, `examples/stress_dijkstra.py`, `tests/CMakeLists.txt:1`

**Effort:** Small (Phase 1: ~10 lines CMake; Phase 2: ~40-line shell script)  
**Dependencies/Risks:** Phase 1 requires conservative timeouts that leave room for slow CI runners (GitHub-hosted ubuntu runners can be 2–3× slower than local machines). Phase 2/3 are best deferred until the codebase stabilises post-v1.2.

---

## Suggested Sequencing

### Phase A — Immediate CI stabilisation (before Phase 18/19 work)
*Goal: ensure every CI job produces real test signal and does not hang.*

1. Add per-test `TIMEOUT 60` in `tests/CMakeLists.txt` (P1, trivial)
2. Add `--timeout 60` to all `ctest` invocations in `ci.yml` (P0, trivial)
3. Add `ASAN_OPTIONS` / `UBSAN_OPTIONS` environment variables to the Linux Debug CI steps (P0, trivial)
4. Add a Release build + `ctest` job in CI for ubuntu (P0, small)
5. Add smoke-test `add_test` entries for the seven core examples and the stress PASS/FAIL tests (P2, small)

Outcome: CI no longer hangs; macOS deadlock is safely bounded by timeout; Release path is tested; example regressions are caught.

### Phase B — Coverage and regression guards (v1.2 stabilisation)
*Goal: wire up the test infrastructure to catch the verified bugs.*

6. Add targeted regression tests for INT64_MIN overflow, matrix dimension OOB, and table delete/reinsert (P4, medium — alongside the bug fixes themselves)
7. Add script-mode integration tests for dict/set/tuple/matrix (P1, medium)
8. Add code coverage measurement in CI (ubuntu-gcc, lcov + Codecov) (P3, small)
9. Increase integration test capture buffer to 64 KB + overflow assertion (P2, trivial)

Outcome: the verified UB/memory-safety bugs have regression guards; four v1.1 collection types have script-mode coverage; coverage data reveals remaining gaps visually.

### Phase C — VM opcode unit tests (after Phase 18/19 features land)
*Goal: add direct unit tests for all opcodes, including ones added by Phase 18/19.*

10. Write `tests/test_vm_collections.c` covering the 26 uncovered opcodes (P1, medium)
11. Write `tests/test_repl.c` covering persistence, rollback, and Phase 19 redefinition (P3, medium)

Outcome: every opcode has at least one direct test; REPL state management is an automated test target.

### Phase D — Advanced quality tooling (v1.3+)
*Goal: proactive defect prevention rather than reactive testing.*

12. Add fuzz harnesses for the lexer+parser pipeline (P3, medium)
13. Add performance regression suite with Python-ratio checks (P4, small/medium)
14. Add `test_vm_collections.c` fuzz seed corpus integration (complementary to Phase D fuzzing)

Outcome: adversarial and performance regression coverage is automated; the project is defensible for contributions from external developers.

---

> **Complementary best practice (not from audit findings):** Add a `tests/test_helpers.c` shared utility file with `run_and_capture()`, `assert_runtime_error()`, and `assert_compile_error()` helpers, extracted from the repeated boilerplate in `test_integration.c`. This will make Phase B and C test writing significantly faster and keep new tests readable.
