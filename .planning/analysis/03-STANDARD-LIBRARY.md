# Standard Library Expansion Plan

Pepper ships with three stdlib modules (`math`, `str`, `io`) totalling roughly 32 functions/constants, plus a built-in `input()` and ~35 VM-level collection methods. All stdlib type signatures are gated behind `c->repl_mode` (checker.c:3754), meaning the type checker is entirely bypassed for stdlib calls in file mode — the primary execution path. Several existing functions carry correctness bugs (silent int-overflow crashes in `str.repeat`/`str.replace`, wrong REPL type signatures for `abs`/`floor`/`ceil`/`write_file`/`write`/`close`), and the module registry silently drops any module beyond index 7 of an 8-slot static array. Growth is blocked by three intersecting gaps: bugs that make existing functions unsafe or misleading, missing entry points that make Pepper unusable for practical programs (no `os` module, no `str.find`, no `arr.sort`), and architectural debt (REPL-only type checking, static handle table).

---

## Prioritized Summary Table

| Priority | Item | Severity / Impact | Effort |
|----------|------|-------------------|--------|
| P0 | `str.repeat` int-overflow crash (`str_mod.c:143`) | Critical — SIGSEGV on any large count | Small |
| P0 | `str.replace` int-overflow crash (`str_mod.c:111`) | High — crash on large replacement output | Small |
| P0 | REPL type sigs: `abs`/`min`/`max`/`clamp` reject int args (`checker.c:3654`) | High — breaks most common math REPL usage | Small |
| P0 | REPL type sigs: `floor`/`ceil` declared `→float` but return int (`checker.c:3659`) | High — blocks `let x: int = floor(...)` in REPL | Small |
| P0 | REPL type sigs: `write_file`/`write`/`close` declared `→void` but return bool (`checker.c:3690`) | High — destroys IO error handling in REPL | Small |
| P1 | Stdlib type checking is REPL-only; file mode uses poison type (`checker.c:3754`) | Medium — no compile-time safety for stdlib in scripts | Small |
| P1 | IO `read_file`/`read`: unchecked `malloc` NULL → write-through-NULL on large files (`io_mod.c:32`) | Medium — OOM crash instead of clean error | Small |
| P1 | IO 64-handle static table leaks on error; never reclaimed across REPL session (`io_mod.c:61`) | Medium — FD exhaustion in long REPL sessions | Medium |
| P1 | `stdlib_register_module` silently drops modules when `MAX_STDLIB_MODULES` (8) exceeded (`stdlib.c:15`) | Low (latent) — 9th module vanishes silently | Small |
| P2 | Missing `str.find` / `index_of` — cannot locate a substring position | Medium — blocks parsing/tokenisation tasks | Small |
| P2 | Missing `arr.sort` / `arr.sorted` — only workaround is manual bubble sort | Medium — forces O(n²) sort in every program | Small |
| P2 | Missing `arr.map`, `arr.filter`, `arr.reduce`, `arr.any`, `arr.all`, `arr.sum` | Medium — no functional-collection idioms | Medium |
| P2 | Missing `os` module — no argv access, no `getenv`, no `exit(code)` | Medium — Pepper programs cannot be CLI tools | Medium |
| P3 | `math.random` uses `rand()` with `srand(time(NULL))` — poor entropy, modulo bias | Low — unsuitable for anything beyond demos | Small |
| P3 | Missing `math.log`, `math.log2`, `math.log10`, `math.exp`, `math.round`, trig inverses | Low — incomplete for numeric/scientific code | Small |
| P3 | Missing `str.format` (zero-pad, width, precision) beyond f-string | Low — formatting only via manual `pad_left`/`pad_right` | Medium |
| P3 | `io.read_line` line buffer fixed at 4096 bytes (`io_mod.c:178`) — silently truncates long lines | Low — correctness issue for long-line files | Small |
| P3 | No `time` module — no wall-clock timing or timestamps | Low — benchmarking and scheduling impossible | Small |

---

## P0 — Fix existing stdlib bugs before any expansion

### 1. `str.repeat` signed integer overflow → NULL dereference crash

**Problem.** `str_mod.c:143`: `int new_len = s->length * (int)count;` where `count` is `int64_t`. Casting a value larger than `INT_MAX` to `int` is UB; on x86-64 it wraps to a negative int. `malloc((size_t)new_len + 1)` interprets the negative as a ~18 EB `size_t`, returns `NULL`, and the `memcpy` loop at line 146 writes through `NULL`. Confirmed SIGSEGV: `repeat("a", 3000000000)` exits 139.

**Why it matters.** Any Pepper program (or REPL session) that calls `str.repeat` with a large count — trivially reachable from user input — crashes with no error message.

**Proposed approach.**
1. Replace `int new_len = s->length * (int)count;` with a 64-bit guard:
   ```c
   int64_t max_len = 64 * 1024 * 1024; /* 64 MB cap */
   if (count > 0 && (int64_t)s->length > 0 && count > max_len / s->length) {
       native_error("repeat", "repeat count too large, pup!");
       return OBJ_VAL(copy_string("", 0));
   }
   int64_t new_len64 = (int64_t)s->length * count;
   int new_len = (int)new_len64;
   ```
2. Check `malloc` result for `NULL` and return an error if it fails.

**Effort:** Small (< 15 lines).
**Dependencies/Risks:** The 64 MB cap is arbitrary; adjust to suit the intended language profile. Tighten to smaller if memory is constrained.
**File:line:** `src/stdlib/str_mod.c:143`

---

### 2. `str.replace` signed integer overflow → NULL dereference crash

**Problem.** `str_mod.c:111`: `int new_len = haystack->length + count * (replacement->length - needle->length);` — all operands are `int`. With many occurrences of a long replacement the product overflows int32 before the addition, producing a negative `new_len`, and the subsequent `malloc` → `memcpy` path writes through `NULL`.

**Why it matters.** Less easily triggered than `repeat` (requires ~8 replacements each adding ~300 MB), but still reachable from untrusted input strings.

**Proposed approach.**
1. Compute the new length in 64-bit:
   ```c
   int64_t new_len64 = (int64_t)haystack->length
                     + (int64_t)count * ((int64_t)replacement->length
                                         - needle->length);
   if (new_len64 < 0 || new_len64 > 64 * 1024 * 1024LL) {
       native_error("replace", "resulting string too large, pup!");
       return OBJ_VAL(copy_string(haystack->chars, haystack->length));
   }
   int new_len = (int)new_len64;
   ```
2. Check `malloc` result for `NULL`.

**Effort:** Small.
**Dependencies/Risks:** Same 64 MB cap as above. The existing empty-needle guard (`str_mod.c:94`) is correct; this adds the overflow guard only.
**File:line:** `src/stdlib/str_mod.c:111`

---

### 3. REPL type signatures: `abs`/`min`/`max`/`clamp` reject integer arguments

**Problem.** `checker.c:3654–3667` declares `abs`, `min`, `max`, and `clamp` with `param_types = {TYPE_FLOAT}` and `return_type = TYPE_FLOAT`. The actual implementations in `math_mod.c:18–57,133–146` branch on `IS_INT` and return `INT_VAL` when given integer inputs. In REPL mode the checker rejects `abs(-5)` (where `-5` is an int) with "argument 1 of abs: expected float, got int". In file mode the poison-type path silently skips the check, so the same call succeeds.

**Why it matters.** `abs`/`min`/`max` on integers are among the most commonly used math operations. Breaking them in the REPL — the primary interactive mode — is a severe regression of the v1.2 REPL-completeness goal.

**Proposed approach.**
1. Replace the single `TYPE_FLOAT` entry for each polymorphic function with dual entries, or add a new `accepts_numeric` boolean field to `StdlibTypeSig`:
   ```c
   typedef struct {
       const char* name;
       int param_count;
       PepperTypeKind param_types[4];
       PepperTypeKind return_type;
       bool is_constant;
       bool accepts_numeric; /* if true, accept int OR float */
   } StdlibTypeSig;
   ```
2. Set `accepts_numeric = true` for `abs`, `min`, `max`, `clamp` in `math_sigs`.
3. In `check_retrieve` / the stub call-checker path, when `accepts_numeric` is true, accept both `TYPE_INT` and `TYPE_FLOAT` for those parameter positions, and return `TYPE_INT` when all supplied args are `TYPE_INT`, `TYPE_FLOAT` otherwise.

A simpler short-term fix is to change the `param_types` for these four entries to `TYPE_INT` and their `return_type` to `TYPE_INT`; float calls will then get a type error in the REPL, but that is better than the inverse and is addressed fully by the `accepts_numeric` approach.

**Effort:** Small.
**Dependencies/Risks:** Requires changing the `StdlibTypeSig` struct — a single header-local change with no ABI impact. Must also extend the caller-type-checking loop inside `check_retrieve`.
**File:line:** `src/checker/checker.c:3654–3667`

---

### 4. REPL type signatures: `floor`/`ceil` declared `→float` but runtime returns `INT_VAL`

**Problem.** `checker.c:3659–3660` declares `floor` and `ceil` with `return_type = TYPE_FLOAT`. `math_mod.c:90,100` both do `return INT_VAL((int64_t)floor/ceil(x))`. REPL mode therefore rejects `let x: int = floor(3.7)` with "expected int, got float", making the primary use case impossible.

**Why it matters.** `floor`/`ceil` exist precisely to convert float to int. Blocking that assignment in the REPL is a one-line user-visible correctness bug.

**Proposed approach.**
Change both entries in `math_sigs`:
```c
{"floor", 1, {TYPE_FLOAT}, TYPE_INT, false},
{"ceil",  1, {TYPE_FLOAT}, TYPE_INT, false},
```

**Effort:** Small (2-line fix).
**Dependencies/Risks:** None. The runtime already returns `INT_VAL`.
**File:line:** `src/checker/checker.c:3659–3660`

---

### 5. REPL type signatures: `write_file`/`write`/`close` declared `→void` but runtime returns `bool`

**Problem.** `checker.c:3690,3693,3694` declares these three functions with `return_type = TYPE_VOID`. Their native implementations at `io_mod.c:54,146,163` each return `BOOL_VAL`. In REPL mode `let ok: bool = write_file(...)` is rejected with "expected bool, got void"; in file mode the poison path bypasses the check. This destroys the only mechanism for detecting write/close failures.

**Why it matters.** The boolean return is the sole I/O error-signalling channel available to user code. Making it uncapturable in the REPL removes error handling from any IO program written interactively.

**Proposed approach.**
Change the three entries in `io_sigs`:
```c
{"write_file", 2, {TYPE_STR, TYPE_STR},  TYPE_BOOL, false},
{"write",      2, {TYPE_INT, TYPE_STR},  TYPE_BOOL, false},
{"close",      1, {TYPE_INT},            TYPE_BOOL, false},
```

**Effort:** Small (3-line fix).
**Dependencies/Risks:** None.
**File:line:** `src/checker/checker.c:3690–3694`

---

## P1 — Architectural fixes for the existing stdlib

### 6. Stdlib type checking is REPL-only; file mode registers all imports as poison type

**Problem.** `checker.c:3754` gates the entire `StdlibTypeSig` lookup on `c->repl_mode`. In file mode every stdlib import is registered as `TYPE_ERROR_VAL`. This means `let result: str = abs(5)` compiles without a compile-time error in file mode; the type mismatch only surfaces (if at all) at runtime.

**Why it matters.** Pepper's primary selling point is static type checking. Providing it only in REPL mode and not in script mode is a fundamental inconsistency and means that the type bugs above (#3–5) are invisible in normal development.

**Proposed approach.**
1. Remove the `c->repl_mode` guard from the `StdlibTypeSig` lookup (line 3754) — the same registration logic should run unconditionally for all stdlib imports.
2. After applying fixes #3–5, run the test suite to confirm no regressions; the bugs above will now also surface in file mode, making them more visible.
3. After this change, update existing integration tests that assumed stdlib calls in file mode would not be type-checked.

**Effort:** Small (remove one `if (c->repl_mode)` condition; the machinery is already there).
**Dependencies/Risks:** This is a correctness improvement but also a breaking change: any file-mode program that relies on mismatched stdlib types being silently accepted will now fail at compile time. That is the desired outcome. Doing this after the signature fixes (#3–5) avoids introducing new false positives.
**File:line:** `src/checker/checker.c:3754,3770`

---

### 7. IO `read_file`/`read`: unchecked `malloc` NULL → write-through-NULL

**Problem.** `io_mod.c:32` (`native_read_file`) and `io_mod.c:126` (`native_file_read`) allocate `malloc((size_t)size + 1)` with no NULL check. For an over-large file or under-memory conditions `malloc` returns NULL, and the subsequent `fread`/`buf[n]='\0'` writes through NULL — a hard crash instead of a clean error.

**Why it matters.** Reading a file larger than available memory (or a >2 GB file on 32-bit) kills the interpreter or the REPL session rather than surfacing a recoverable error.

**Proposed approach.**
After each `malloc` call, add:
```c
if (buf == NULL) {
    fclose(f);
    native_error("read_file", "file too large to read into memory, pup!");
    return OBJ_VAL(copy_string("", 0));
}
```
Also consider capping the maximum read size (e.g. 256 MB) and using `fread`'s return to size the result rather than trusting `ftell` (which is incorrect for non-seekable handles such as pipes).

**Effort:** Small.
**Dependencies/Risks:** The `ftell`/`SEEK_END` sizing pattern is also wrong for pipes; fixing that properly requires reading in chunks, which is a medium-effort refactor. The NULL check alone prevents the crash.
**File:line:** `src/stdlib/io_mod.c:32, 126`

---

### 8. IO static 64-handle table: leaks on error; FD exhaustion in REPL

**Problem.** `io_mod.c:61`: `static FILE* file_handles[64]`. Handles are only reclaimed by explicit `io.close()`. Any input that errors before closing permanently consumes a slot. The REPL keeps the process-static table across all inputs, so a long session or a loop that opens files will hit the 64-handle ceiling and then fail every `open()` for the rest of the session.

**Why it matters.** A REPL session that runs IO programs will eventually exhaust all 64 handles with no way to recover short of restarting the interpreter — exactly the scenario the v1.2 REPL-completeness work is designed to address.

**Proposed approach (incremental).**
1. **Short-term:** Add a cleanup function `io_close_all_handles()` that `fclose`s all non-NULL entries and NULLs the table. Call this from the REPL's error-rollback path (`repl.c`, after `vm_interpret` returns an error) and from any teardown path in `run_file`. This prevents indefinite accumulation.
2. **Short-term:** Raise `MAX_FILE_HANDLES` from 64 to 256 and add a comment explaining the static limit.
3. **Medium-term:** Introduce a first-class `ObjFile` heap type (analogous to `ObjString`) tracked in the object graph, so handles are closed deterministically when the Value goes out of scope. This eliminates the static table entirely and matches how other production language VMs handle file objects.

**Effort:** Short-term cleanup: Small. `ObjFile` refactor: Large.
**Dependencies/Risks:** The `ObjFile` refactor requires a new `OBJ_FILE` kind, changes to the printer/value system, and updated type checker entries. Defer to v1.3. The cleanup hook is safe to add immediately.
**File:line:** `src/stdlib/io_mod.c:61–82`, `src/repl/repl.c:392`

---

### 9. `stdlib_register_module` silently drops modules when registry is full

**Problem.** `stdlib.c:15–19`: when `stdlib_module_count == MAX_STDLIB_MODULES` (8), the module is silently discarded with no error, assertion, or diagnostic. Currently 3 of 8 slots are used (`math`, `str`, `io`). Adding 5 more modules (a plausible near-term number) would silently discard the 9th.

**Why it matters.** The failure is invisible at build time and only manifests as a confusing runtime "module not found" error. The checker's `is_known_stdlib_member` uses static name arrays, not the runtime registry, so the checker would accept names from a silently-dropped module while the VM fails at runtime — a split-brain state that is very hard to diagnose.

**Proposed approach.**
1. Replace the silent drop with an `assert` or `abort`:
   ```c
   void stdlib_register_module(NativeModule module) {
       if (stdlib_module_count >= MAX_STDLIB_MODULES) {
           fprintf(stderr, "Fatal: stdlib registry overflow — increase MAX_STDLIB_MODULES (currently %d)\n",
                   MAX_STDLIB_MODULES);
           abort();
       }
       stdlib_modules[stdlib_module_count++] = module;
   }
   ```
2. Raise `MAX_STDLIB_MODULES` from 8 to 32 to provide headroom for planned expansion.

**Effort:** Small (< 10 lines).
**Dependencies/Risks:** None — this is a pure robustness improvement.
**File:line:** `src/stdlib/stdlib.c:8,15–19`

---

## P2 — Missing functionality blocking practical programs

### 10. `str.find` / `index_of` — cannot locate a substring position

**Problem.** Neither VM-level string methods (`vm.c:163–271`) nor the `str` module provide a function returning the position of a substring. `"hello world".find("world")` raises "String has no method 'find'". Users can test *presence* with `contains` but cannot determine *where* a substring appears, blocking parsing, tokenisation, and structural text processing.

**Why it matters.** Substring position is one of the most fundamental string operations. Its absence forces manual search loops for any parser or text-processing task.

**Proposed approach.**
1. Add `native_find` to `str_mod.c`:
   ```c
   static Value native_find(VM* vm, int arg_count, Value* args) {
       (void)vm; (void)arg_count;
       if (!IS_STRING(args[0]) || !IS_STRING(args[1])) { ... }
       ObjString* s = AS_STRING(args[0]);
       ObjString* needle = AS_STRING(args[1]);
       if (needle->length == 0) return INT_VAL(0);
       const char* p = strstr(s->chars, needle->chars);
       if (p == NULL) return INT_VAL(-1);
       return INT_VAL((int64_t)(p - s->chars)); /* byte offset */
   }
   ```
   Note: Pepper strings are byte-indexed by `slice` already; document that `find` returns a byte offset (consistent with `slice`). If codepoint offset is required, convert via the existing UTF-8 helpers.
2. Add the entry to `str_entries[]` and `str_names[]` in `checker.c`.
3. Add the `StdlibTypeSig` entry: `{"find", 2, {TYPE_STR, TYPE_STR}, TYPE_INT, false}`.

**Effort:** Small (~30 lines of new C, ~5 lines of checker additions).
**Dependencies/Risks:** Byte vs codepoint offset is a design decision. The existing `slice` operation uses byte offsets; `find` should match for consistency unless a codepoint-indexed `find_cp` is also added.
**File:line:** `src/stdlib/str_mod.c:264–280` (entries), `src/vm/vm.c:163` (VM method fallthrough), `src/checker/checker.c:3634` (names), `src/checker/checker.c:3671` (sigs)

---

### 11. `arr.sort` / `arr.sorted` — no built-in sort

**Problem.** Array method dispatch (`vm.c:275–358`) exposes only `push`, `pop`, `join`, `length`, `contains`, `slice`, `split`. There is no `sort` or `sorted`. The `sorting.poodle` example ships a 14-line manual bubble sort. Every program that needs sorted data must implement its own sort.

**Why it matters.** Sorting is the most universally needed collection operation. The bubble sort in the example is O(n²); a built-in `qsort`-backed sort would be dramatically faster for any non-trivial list.

**Proposed approach.**
1. Add `vm->str_sort = copy_string("sort", 4)` to `vm_init` (`vm.c:1029`).
2. Add a case to `invoke_array_method` in `vm.c`:
   ```c
   if (method_name == vm->str_sort) {
       /* Sort array in-place; return void (or self for chaining) */
       ObjArray* arr = AS_ARRAY(receiver);
       /* Use qsort with a Value comparator */
       qsort(arr->elements.data, (size_t)arr->elements.count,
             sizeof(Value), value_compare);
       push(vm, receiver);
       return true;
   }
   ```
   The `value_compare` function needs to handle `INT_VAL`, `FLOAT_VAL`, and `OBJ_VAL` (string) cases, returning consistent ordering. Mixed-type arrays raise a runtime error.
3. Add `arr.sorted()` as a non-mutating variant that creates a new array.
4. Update the checker's string method type table for arrays.
5. Add a unit test to `test_vm.c` (or `test_integration.c`).

**Effort:** Small-to-medium (comparator function + 2 method cases + tests ≈ 80 lines).
**Dependencies/Risks:** Mixed-type arrays (e.g. `[int, str]`) need a clear policy — either a runtime error or a lexicographic-by-string-representation fallback. Raising a runtime error on mixed-type sort is the safe default.
**File:line:** `src/vm/vm.c:275–358` (array method dispatch), `src/vm/vm.c:1029` (string table init)

---

### 12. Higher-order collection operations: `map`, `filter`, `reduce`, `any`, `all`, `sum`

**Problem.** Arrays have no `map`, `filter`, `reduce`, `any`, `all`, or `sum`. All collection transformation requires explicit `loop` boilerplate. See vm.c:275–358 for the full array method dispatch showing only `push`/`pop`/`join`/`length`/`contains`/`slice`/`split`. Combined with the absence of anonymous function expressions (a separate finding), this blocks all functional programming idioms.

**Why it matters.** Every data-processing program duplicates iteration logic. Without at least `map` and `filter`, Pepper cannot express simple transformations concisely. `sum` and `any`/`all` are one-liner additions.

**Proposed approach (phased).**

Phase A — zero-dependency additions (no lambda needed):
- `arr.sum() -> int|float`: iterate elements, accumulate; raise error on non-numeric.
- `arr.any(fn: fn(T): bool) -> bool` and `arr.all(fn: fn(T): bool) -> bool`: accept a named function value from the stack, call via the existing `OP_CALL` machinery.
- `arr.min_elem() -> T` and `arr.max_elem() -> T`: min/max element using the same comparator as `sort`.

Phase B — after anonymous function expressions are added:
- `arr.map(fn: fn(T): U) -> [U]`: build and return a new array.
- `arr.filter(fn: fn(T): bool) -> [T]`: build and return a filtered array.
- `arr.reduce(fn: fn(T,T): T, init: T) -> T`.

Implementation pattern for Phase A:
1. Each method is a new case in `invoke_array_method` that iterates `arr->elements`, calls the function value via a mini `vm_call` dispatch, and accumulates results.
2. Register interned strings (`str_sum`, `str_any`, `str_all`, `str_min_elem`, `str_max_elem`) in `vm_init`.

**Effort:** Phase A: Medium (~150 lines). Phase B: Medium, conditional on lambda support.
**Dependencies/Risks:** Phase B depends on the parser accepting `fn(x: int): int: fetch x * 2` as an expression (a separate language-design finding). Phase A (`sum`, `any`, `all`) works today since it accepts any callable value including named closures. The type checker will need new entries for each method — most straightforwardly by extending the array method type-check path in the checker.
**File:line:** `src/vm/vm.c:275–358`, `src/vm/vm.c:1029`

---

### 13. Missing `os` module — no argv, no `getenv`, no `exit`

**Problem.** `src/main.c:117` receives `argc`/`argv` but does not expose them to the Pepper runtime. There is no `getenv`, no `exit(code)`, and no `getcwd`. Without `argv`, Pepper programs cannot be parameterised from the command line. Without `exit`, programs cannot signal failure codes to shell scripts. Grep confirms no `getenv` or explicit argv-to-VM path anywhere in `src/stdlib/`.

**Why it matters.** Command-line tools are a primary use case for any scripting-capable compiled language. Without `os`, Pepper programs are self-contained toys that cannot participate in shell pipelines or read configuration.

**Proposed approach.**
1. Create `src/stdlib/os_mod.c` with:
   - `native_args()`: returns a `[str]` array of command-line arguments, populated from a `char**` registered in the VM before interpretation begins.
   - `native_getenv(name: str) -> str`: calls `getenv()`; returns empty string if not set.
   - `native_exit(code: int)`: calls `exit((int)AS_INT(args[0]))`.
   - Optional: `native_getcwd() -> str`, `native_path_exists(p: str) -> bool`.
2. In `main.c:117`, after parsing flags, store `argv` in a VM-accessible global (`vm->argv`, `vm->argc`) before calling `vm_interpret`.
3. Add `register_os_module()` to `register_all_stdlib()` in `stdlib.c`, and raise `MAX_STDLIB_MODULES` (fix #9).
4. Add `os_names[]` to `checker.c` and an `os_sigs[]` table.
5. Add `void register_os_module(void)` to `stdlib.h`.

**Effort:** Medium (~120 lines of new C + ~30 lines of checker additions).
**Dependencies/Risks:** `exit()` from inside a native function bypasses all REPL cleanup; document that `os.exit()` terminates the interpreter without saving history or running finalizers. On Windows, `getenv` is `_dupenv_s`; use `#ifdef _WIN32` guards.
**File:line:** New file `src/stdlib/os_mod.c`; `src/stdlib/stdlib.c:34–40`; `src/main.c:117`; `src/checker/checker.c:3629+`

---

## P3 — Quality improvements to existing modules

### 14. `math.random` uses weak `rand()` — poor entropy and modulo bias

**Problem.** `math_mod.c:148–156`: `srand(time(NULL))` + `rand() / RAND_MAX` is seeded by wall-clock second, has `rand()`'s platform-varying quality (15–32 bit on Windows, 31 bit on POSIX), and silently never reseeds. Suitable only for non-security toy use; documented behaviour should match.

**Proposed approach.** Replace with `arc4random()` on macOS/BSDs or `/dev/urandom` read on Linux for seeding; use `rand_r` with a per-VM seed state to avoid global side effects in tests. Add `math.seed(n: int)` for deterministic test/simulation use.

**Effort:** Small.
**File:line:** `src/stdlib/math_mod.c:148–156`

---

### 15. Missing math functions: `log`, `log2`, `log10`, `exp`, `round`, `asin`, `acos`, `atan`, `atan2`

**Problem.** `math_mod.c` has `sin`/`cos`/`tan` but no inverse trig, no logarithm family, no `exp`, and no `round`. These are standard in any scientific or numeric module and are present in C's `<math.h>`.

**Proposed approach.** Add each as a thin wrapper in `math_mod.c`, add entries to `math_entries[]`, `math_names[]`, and `math_sigs[]`. `atan2` takes 2 args; all others take 1. `round` returns `int` (like `floor`/`ceil`).

**Effort:** Small (~60 lines; purely additive).
**File:line:** `src/stdlib/math_mod.c:158–176` (entries array)

---

### 16. `io.read_line` has a 4096-byte fixed buffer

**Problem.** `io_mod.c:178`: `char buffer[4096]`. Lines longer than 4095 bytes are silently truncated — the fgets succeeds but the returned string is cut. Log files, base64-encoded content, or minified JSON lines can easily exceed this.

**Proposed approach.** Replace the fixed buffer with a dynamic read loop: allocate a `StringBuffer`, grow it as needed while `fgets` returns a full buffer without a terminating newline. This is a 20-line refactor using the existing `StringBuffer` API in `src/common/strings.c`.

**Effort:** Small.
**File:line:** `src/stdlib/io_mod.c:178`

---

### 17. No `time` module

**Problem.** There is no way to measure wall-clock time, obtain the current timestamp, or sleep. The stress tests rely on external Python scripts to measure performance.

**Proposed approach.** Add `src/stdlib/time_mod.c` with:
- `time.now() -> float`: `clock_gettime(CLOCK_MONOTONIC)` on POSIX, `QueryPerformanceCounter` on Windows; returns seconds as float.
- `time.timestamp() -> int`: Unix timestamp (`time(NULL)`).
- `time.sleep(seconds: float)`: `nanosleep` / `Sleep`.

**Effort:** Small (~60 lines + checker additions).
**File:line:** New file `src/stdlib/time_mod.c`

---

## Suggested Sequencing

### Phase 1 — Stability (immediate, before any v1.2 release candidate)
Fix all P0 bugs in the existing stdlib. These are crashes and type-signature mismatches that make current functions unsafe or unusable.

1. Fix `str.repeat` overflow crash (`str_mod.c:143`).
2. Fix `str.replace` overflow crash (`str_mod.c:111`).
3. Fix REPL `math_sigs` for `abs`/`min`/`max`/`clamp` (accept int args, `checker.c:3654`).
4. Fix REPL `math_sigs` for `floor`/`ceil` return type (`checker.c:3659–3660`).
5. Fix REPL `io_sigs` for `write_file`/`write`/`close` return type (`checker.c:3690–3694`).
6. Fix `stdlib_register_module` silent-drop (`stdlib.c:15–19`; raise cap to 32).
7. Fix IO `malloc` NULL-deref in `read_file`/`read` (`io_mod.c:32,126`).

All seven items are Small effort. Together they stabilise the existing surface and are safe to batch into a single PR.

### Phase 2 — Type-checker consistency (v1.2 polish)
Remove the `repl_mode` gate so stdlib type-checking works in file mode too (`checker.c:3754`). This is a one-condition removal but should land after Phase 1 to avoid surfacing existing type-signature bugs as new file-mode errors.

### Phase 3 — Essential missing functionality (v1.2 completion / v1.3 planning)
Add the most impactful missing capabilities in dependency order:

1. `str.find` (Small) — unblocks parsing and text processing.
2. `arr.sort` / `arr.sorted` (Small-to-medium) — unblocks every sorting use case.
3. `os` module: `args`, `getenv`, `exit` (Medium) — unblocks CLI tooling.
4. `arr.sum`, `arr.any`, `arr.all`, `arr.min_elem`, `arr.max_elem` (Medium) — first step of functional collection operations.
5. IO cleanup hook `io_close_all_handles()` to fix REPL FD exhaustion (Small-to-medium).

### Phase 4 — Expansion (v1.3)
Add new modules and expand existing ones after the architecture is stable:

1. `time` module: `now`, `timestamp`, `sleep` (Small).
2. Missing math functions: `log`, `log2`, `exp`, `round`, trig inverses (Small).
3. `arr.map`, `arr.filter`, `arr.reduce` (Medium — requires or benefits from lambda expressions).
4. `io.read_line` dynamic buffer (Small).
5. Improve `math.random` entropy source (Small).
6. `ObjFile` first-class file handle type to replace static handle table (Large — v1.3 design item).
