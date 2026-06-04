# Bug Report & Correctness Fixes

This document enumerates the confirmed correctness defects found across the Pepper pipeline (lexer → parser → type checker → bytecode compiler → VM), plus the standard library and IO layer. The codebase is otherwise healthy: it builds warning-clean under `-Werror -Wall -Wextra -Wpedantic`, and all 17 ctest executables and every example program pass in a sanitizer-free Release build (ground truth). However, **dynamic sanitizer coverage is currently unobtainable on the dev host** — the only sanitized config (Debug + ASan/UBSan) deadlocks inside AppleClang 17's ASan runtime against the macOS 15 dyld cache before `main()` runs. Several of the bugs below (signed-overflow UB, heap OOB, refcount over-release) are precisely the class ASan/UBSan would catch automatically, so they ship undetected today. The two highest-impact items are silent compiler miscompilations on ordinary-sized programs; most fixes are small and well-scoped.

Scope: confirmed/uncertain **bugs** only (false positives excluded), ordered by severity then confidence. Memory-safety and correctness findings are folded in.

## Priority summary

| Priority | Item | Severity / Impact | Effort |
|---|---|---|---|
| P1 | Const-pool index truncated to 8 bits for name/class/global/import opcodes → silent miscompilation past 255 constants | Critical / silent wrong behavior on real programs | Large |
| P2 | Collection literal element count truncated to 8 bits → operand-stack corruption for >255 elements | Critical / corrupts whole enclosing function | Medium |
| P3 | Binary literals `0b…` silently evaluate to `0` | Critical / silent wrong values, exit 0 | Small |
| P4 | `OP_DIVIDE`/`OP_MODULO` miss `INT64_MIN / -1` → SIGFPE/UB | High / hard crash on x86, wrong value on ARM | Small |
| P5 | `new_matrix` computes `rows*cols` in 32-bit int → under-alloc + heap OOB | High / user-triggerable heap corruption | Small |
| P6 | Leading-zero int literals reinterpreted as octal (`0755` → 493) | High / silent wrong values | Small |
| P7 | `str.repeat` `(int)count` overflow → oversized malloc + NULL deref crash | High / crash from large count | Small |
| P8 | Recursive-descent parser has no depth limit → SIGSEGV on deep nesting | High / DoS, no diagnostic | Medium |
| P9 | F-string interpolation parse errors silently discarded | High / typos compile to wrong output | Medium |
| P10 | `emit_constant` `OP_CONSTANT_LONG` lacks `>65535` guard | High / silent miscompile on huge chunks | Small |
| P11 | `type_name_full()` shares one static buffer → corrupt "expected X, got X" diagnostics | High / misleading errors for compound types | Small |
| P12 | REPL stdlib type sigs wrong: `abs/min/max/clamp` float-only; `floor/ceil` return float; `write_file/write/close` void | High (×3) / breaks integer math and IO error handling in REPL | Small |
| P13 | Breed field with leading `let`/`mut` → non-terminating parser loop → OOM crash, no diagnostic | High / hang+OOM on a one-line typo | Small |
| P14 | `str.replace` int overflow when output exceeds INT_MAX → NULL deref crash | Medium / crash on very large inputs | Small |
| P15 | Array elements released on free but never retained on insert → over-release / UAF of interned strings | Medium / latent UAF, bites long REPL sessions | Medium |
| P16 | `register_breed` mutates `c->functions` table while index-iterating it → rehash skips inherited methods | Medium / missing inherited methods, layout-dependent | Medium |
| P17 | `return` (`fetch`) uses `types_equal` not `types_assignable` → rejects subtype returns | Medium / inconsistent with params | Small |
| P18 | Field/index/push assignment uses `types_equal` → blocks subtype stores construction allows | Medium / can't mutate polymorphic fields | Small |
| P19 | `==`/`!=` on dict/set/tuple checks only kind, not element types | Medium / type-discipline gap, masks bugs | Small |
| P20 | `end_jumps[256]`/`arm_body_jumps[64]` stack buffers in `emit_if`/`emit_dig` unbounded | Medium / compiler stack smash on huge branch chains | Small |
| P21 | `emit_call` default/named-arg fill uses 256-wide arrays indexed by unbounded `param_count` | Medium / compiler stack overflow on >256 params | Small |
| P22 | Stdlib type checking is REPL-only; file mode registers imports as poison (no checks) | Medium / no compile-time stdlib safety in primary mode | Small |
| P23 | Integer literals over int64 range silently saturate to `INT64_MAX` | Medium / silent wrong value | Small |
| P24 | F-string `}}` not collapsed → prints two `}` | Medium / wrong output | Small |
| P25 | Several `malloc`/`realloc`/`adjust_capacity` OOM paths deref NULL or hang | Low–Medium / crash/hang under memory pressure | Small |
| P26 | `OP_FOR_INT_STEP` unchecked `.as.integer++` → signed-overflow UB at `INT64_MAX` | Low / UB only at extreme bounds | Small |
| P27 | `OP_JUMP_IF_FALSE` treats non-bool as truthy (no error) | Low / latent if a checker/codegen hole appears | Small |
| P28 | Float whole numbers print as ints (`3.0` → `3`) | Low / loses int/float distinction in output | Small |
| P29 | Misc small correctness items (assign-node location, empty `{}` interp, lexer newline recursion, REPL rollback leak, partial-construct OOM, stdlib registry silent drop) | Low | Small |

---

## P1 — Constant-pool index truncated to 8 bits (silent miscompilation)

**Problem.** Nearly every opcode that references a name/string constant emits its pool index as a single byte with no range check and no long-opcode fallback: `OP_GET_PROPERTY`/`OP_SET_PROPERTY`, `OP_GET_GLOBAL`/`OP_SET_GLOBAL`/`OP_DEFINE_GLOBAL`, `OP_CLASS`, `OP_METHOD`, breed field names, `OP_TYPE_CHECK`, `OP_SUPER_INVOKE`, `OP_CLOSURE` (function constant), and `OP_IMPORT` (path + names). `chunk_add_constant` returns an unbounded index and does **not** dedup (every call pushes a new entry), and the VM reads each operand with an unchecked `READ_BYTE` → unchecked `dynarray_get`. Once a chunk's constant pool exceeds 255 entries — trivial for a file with a few hundred string literals, f-string segments, field names, or method names — the index wraps mod 256 and the VM resolves a completely unrelated constant.

**Why it matters.** Silent miscompilation of any non-trivial program: confusing wrong-name runtime errors ("no field", "undefined global") or, worse, operating on the wrong name with no error at all. This is the single highest-impact codegen defect because the 256-constant threshold is easily crossed by ordinary code, and `emit_constant`/`emit_invoke` already prove the project knows the long-opcode pattern — it just isn't applied uniformly.

**Proposed approach.**
1. Introduce a shared helper, e.g. `emit_name_operand(c, base_op, long_op, idx, line, col)`, that emits the single-byte form when `idx <= UINT8_MAX` and a 16-bit `*_LONG` variant otherwise (mirroring `OP_CONSTANT`/`OP_CONSTANT_LONG` at `compiler.c:28-37` and `OP_INVOKE`/`OP_INVOKE_LONG`).
2. Add `_LONG` opcodes for each name-carrying instruction listed above and decode them in the VM dispatch (`READ_SHORT`).
3. As a **minimum interim guard** (ship first, even before the long opcodes): at every `(uint8_t)idx` emission site, add `if (idx > UINT8_MAX) { c->had_error = true; fprintf(stderr, "error: too many constants in chunk\n"); return; }` so the compiler fails loudly instead of corrupting bytecode.
4. Add a compiler test that synthesizes >256 distinct field/global/method names and asserts correct resolution (or a clean error in the interim).

**Effort.** Large (touches many emit sites + matching VM handlers).

**Dependencies / risks.** New opcodes change the bytecode format — coordinate with any disassembler tooling. Adding constant-pool **dedup** in `chunk_add_constant` would independently push the threshold much higher and is a worthwhile complementary change, but must preserve value identity semantics.

**Refs.** `src/compiler/compiler.c:721, 744, 791, 993, 1285, 1303, 1320, 1585, 1612, 1729, 1736, 1759, 1769, 1835, 1869, 1891, 1911, 2014, 2389, 2396, 2410`; `src/compiler/chunk.c:29-31`; `src/common/array.c:29-31` (unchecked `dynarray_get`).

---

## P2 — Collection-literal element count truncated to 8 bits

**Problem.** `emit_array_literal` / `emit_dict_literal` / `emit_set_literal` / `emit_tuple_literal` (and the matrix-literal path) push **all** N element expressions onto the operand stack, then emit the element count as a single byte with no `>255` check. The matching VM opcodes read one `READ_BYTE` count and pop exactly that many. For `count > 255` the operand wraps mod 256: the VM builds an undersized/empty collection and leaves the surplus pushed values stranded on the operand stack, corrupting every subsequent local slot and stack op in the enclosing function. The type checker does not reject large literals, so it reaches runtime.

**Why it matters.** A 256+-element array/set/dict literal is perfectly ordinary source (data tables, lookup sets). The failure is not localized to the literal — it breaks the whole function, with no compile-time diagnostic.

**Proposed approach.**
1. Interim guard in each `emit_*_literal`: `if (count > UINT8_MAX) { c->had_error = true; fprintf(stderr, "error: collection literal too large (%d, max 255)\n", count); return; }`.
2. Preferred long-term: add 16-bit count variants (`OP_ARRAY_NEW_LONG`, …) **or** push the count as an integer constant the VM pops, so large literals are supported rather than merely rejected. The tuple path is already partly bounded by `MAX_TUPLE_ELEMENTS`; align the others.
3. Add tests for literals at the 255/256 boundary for each collection kind.

**Effort.** Medium.

**Dependencies / risks.** If you choose `_LONG` opcodes, coordinate with P1's format change. The literal-mode-4 matrix path uses `uint8_t` operands and is already bounded — leave it.

**Refs.** `src/compiler/compiler.c:2074` (array), `:2092` (dict), `:2109` (set), `:2125` (tuple), `:699-700` (matrix); VM handlers `src/vm/vm.c:2224, 2256, 2279, 2285-2290`.

---

## P3 — Binary integer literals `0b…` silently evaluate to 0

**Problem.** The lexer correctly tokenizes `0b1010` as a single `TOKEN_INT_LITERAL` (it has a dedicated binary-digit path). But the only integer conversion site, `compiler.c:445`, uses `strtoll(val.start, NULL, 0)`. Base-0 `strtoll` recognizes `0x` (hex) and a leading `0` (octal) but **not** the non-standard GNU `0b` prefix on AppleClang/standard libc — it parses the leading `0`, stops at `b`, and returns `0`. Every binary literal therefore silently becomes `0` with no diagnostic.

**Why it matters.** The lexer advertises binary support that the value pipeline silently drops to `0`, corrupting bitmasks/constants/arithmetic while the program exits 0. Very hard to spot.

**Proposed approach.** Stop using base 0. Inspect the already-scanned lexeme and parse explicitly: `0x`/`0X` → `strtoll(start+2, &end, 16)`; `0b`/`0B` → `strtoll(start+2, &end, 2)`; else → `strtoll(start, &end, 10)`. Set `errno = 0` first and check `ERANGE` and that `end` consumed the whole lexeme. This one change also fixes P6 (octal) and P23 (overflow). Add tests: `0b1010 == 10`, `0xFF == 255`, `10 == 10`.

**Effort.** Small.

**Dependencies / risks.** None; localized. Decide explicitly whether octal is supported (recommend: no octal — see P6).

**Refs.** `src/compiler/compiler.c:445`; lexer `src/lexer/lexer.c:294-302`.

---

## P4 — `OP_DIVIDE` / `OP_MODULO` miss the `INT64_MIN / -1` overflow case

**Problem.** Both opcodes guard only the zero-divisor case, then compute `AS_INT(a) / AS_INT(b)` / `AS_INT(a) % AS_INT(b)` on `int64_t`. For `a == INT64_MIN`, `b == -1`, the true quotient `2^63` is not representable — signed-overflow UB in C, and on x86/x86-64 the `idiv` instruction traps with **SIGFPE**. This is inconsistent with `OP_ADD`/`OP_SUB`/`OP_MUL` (which call `int_*_overflow`) and `OP_NEGATE` (which checks `INT64_MIN`), all of which raise a clean "number too big" runtime error.

**Why it matters.** Reachable from pure user code (`min_int / -1`). On the primary x86-64 CI/Linux target it is a hard crash that bypasses the language's runtime-error machinery; on ARM it silently yields a wrong value.

**Proposed approach.** In the int path of **both** opcodes, before dividing/modding, add: `if (AS_INT(b) == -1 && AS_INT(a) == INT64_MIN) { runtime_error(vm, "Ruh-roh! That number is too big for this pup to handle!"); return INTERPRET_RUNTIME_ERROR; }` (keep the existing `b == 0` check). Add VM tests for `INT64_MIN` with `/` and `%`.

**Effort.** Small.

**Dependencies / risks.** None. Pairs naturally with P26 (overflow discipline for the for-loop opcode).

**Refs.** `src/vm/vm.c:1308-1313` (divide), `:1330-1335` (modulo).

---

## P5 — Matrix `rows*cols` computed in 32-bit int → under-allocation + OOB

**Problem.** `new_matrix` does `ALLOC(double, rows * cols)` and `for (int i = 0; i < rows * cols; i++)` with plain `int` `rows`/`cols`. The product is evaluated in 32-bit before promotion and wraps (e.g. `65536*65536 == 0`, `100000*100000` overflows). The VM constructors (`Matrix(r,c)`, `Matrix.zeros`, identity) validate only `> 0`, never the product. `matrix.get`/`.set` bounds-check against `matrix->rows`/`cols` (which retain the large values), then index `data[r*cols+c]` past the undersized/zero buffer → heap OOB read/write. The literal path uses `uint8_t` operands and is safe.

**Why it matters.** A single line of ordinary Pepper (`Matrix.zeros(100000,100000)`) silently builds a matrix whose backing store is far smaller than its claimed shape; the next element access corrupts the heap. Deterministic, user-triggerable, affects file-run and REPL. ASan would have flagged this, but ASan can't run on the dev host.

**Proposed approach.**
1. In `new_matrix`, compute `int64_t n = (int64_t)rows * (int64_t)cols;` and reject `n <= 0 || n > MAX_MATRIX_ELEMS` (choose `MAX_MATRIX_ELEMS` so `n*sizeof(double)` stays well under a sane cap). Use `size_t` for the `ALLOC` and the fill-loop bound. Return `NULL` on rejection; check the `malloc` result for `NULL`.
2. At every VM `OP_MATRIX_NEW` mode (zeros/identity/`Matrix(r,c)`), reject overflowing/oversized dims with a `runtime_error` before calling `new_matrix`, and treat a `NULL` return as a runtime error rather than dereferencing `matrix->data`.
3. Add a VM test: `Matrix.zeros` / `Matrix(r,c)` with overflowing dims returns a clean runtime error.

**Effort.** Small.

**Dependencies / risks.** None. Same root cause appears under two finding IDs (`matrix-dim-int-overflow-oob`, `matrix-dim-int-overflow-heap-overflow`) — one fix covers both.

**Refs.** `src/vm/object.c:160-174` (esp. `:168-171`); VM validation gaps `src/vm/vm.c:2332` (identity), `:2354-2358` (zeros), `:2397-2402` (`Matrix(r,c)`).

---

## P6 — Leading-zero integer literals reinterpreted as octal

**Problem.** The lexer treats a leading `0` followed by decimal digits as an ordinary decimal literal (it only special-cases `0x`/`0b`). `strtoll(val.start, NULL, 0)` at `compiler.c:445` then applies C's octal rule: `0755` → 493 instead of 755, and `089` → 0 (parse stops at `8`). Pepper has no octal syntax, so this is an unambiguous wrong-value bug.

**Why it matters.** Zero-padded constants (`007`, `0755`) silently change value with exit 0 — surprising and hard to catch in review.

**Proposed approach.** Covered by P3's explicit-base parsing (force base 10 for non-`0x`/`0b` literals). Alternatively, have the lexer reject leading-zero decimal literals with a diagnostic. Pick one and add tests (`0755 == 755` or a clear lex error).

**Effort.** Small.

**Dependencies / risks.** Fold into P3 — same line, one edit fixes P3/P6/P23.

**Refs.** `src/compiler/compiler.c:445`; lexer `src/lexer/lexer.c:306-320`.

---

## P7 — `str.repeat` integer overflow → oversized malloc + NULL deref crash

**Problem.** `str_mod.c:143`: `int new_len = s->length * (int)count;` where `count` is `int64_t`. Casting a value `> INT_MAX` to `int` is UB and on x86-64 wraps negative; the product is negative; `malloc((size_t)new_len + 1)` then requests ~18 EB, returns `NULL`, and the following `memcpy` loop dereferences `NULL`. There is no guard for `count > INT_MAX / s->length`.

**Why it matters.** `count` is typed `int64_t`, so a user can plausibly pass a large value; the result is a SIGSEGV (reproduced: `repeat("a", 3000000000)` → exit 139) rather than a clean error.

**Proposed approach.** Guard before multiplying: `if (s->length > 0 && count > (int64_t)INT_MAX / s->length) { native_error("repeat", "repeat count too large, pup!"); return OBJ_VAL(copy_string("", 0)); }`. Use `int64_t new_len` throughout and enforce a sane max string size (e.g. 64 MB) before casting to `int`. Check `malloc` for `NULL`.

**Trigger.** `repeat("a", 3000000000)` (or any `count` whose product overflows `int`).

**Effort.** Small.

**Dependencies / risks.** None. Mirror the same pattern in P14 (`str.replace`).

**Refs.** `src/stdlib/str_mod.c:143-148`.

---

## P8 — Recursive-descent parser has no depth limit → SIGSEGV on deep nesting

**Problem.** `parse_expression` → prefix rules (`grouping`/`unary`/`array_lit`) → `expression` → `parse_expression` recurses once per nesting level with **no** depth bound (confirmed: no `MAX_DEPTH` anywhere). Deeply nested input (e.g. 100k `(` or 200k `not`) overflows the native stack and the process dies with SIGSEGV before any diagnostic. `parse_type_annotation` (`[[[…]]]`) and the f-string sub-parser are equally unguarded.

**Why it matters.** A compiler that may run untrusted `.poodle` files (and an interactive REPL) should not crash on pathological/malicious input — it should emit a clean parse error. The risk is worse in the un-optimized Debug build where tail calls aren't elided.

**Proposed approach.** Add a `depth` counter to `Parser`; increment on entry to `parse_expression`, `parse_type_annotation`, and `parse_block`, decrement on exit; when it exceeds a limit (256–1024), `error_at("expression nests too deeply")` and return `NULL`. Mirrors CPython's `Py_EnterRecursiveCall`/Lox-style guards. Add a test feeding deep nesting and asserting a graceful error.

**Effort.** Medium.

**Dependencies / risks.** Choose the limit conservatively to avoid rejecting legitimate (if unusual) code. Note: a separately reported "parser segfaults on ~2500 flat top-level statements" (`parser-crash-large-input-context`, verdict *uncertain*) could **not** be reproduced or localized — the cited functions use the standard correct DynArray growth — so it is **not** actioned here; investigate under ASan on Linux if it resurfaces.

**Refs.** `src/parser/parser.c:919-936` (and `356-417`, `148-338`).

---

## P9 — F-string interpolation parse errors silently discarded

**Problem.** In `fstring()` the per-interpolation sub-parser calls `expression(&sub_parser)` but never checks `sub_parser.had_error`/`error_count`, then `ARRAY_FREE(sub_parser.errors)` throws away every diagnostic. It only pushes the result when `expr_node != NULL`, so a failed sub-parse silently omits the whole interpolation, and it never verifies the sub-parser reached EOF, so trailing junk inside braces (`{1 2}`) is ignored. Net: `f"…{garbage}…"` compiles to silently-wrong output with exit 0. (Contrast: top-level `1 + 2 3` correctly errors because `parse_expression_statement` calls `consume_newline`.)

**Why it matters.** Directly undermines the v1.2 "completeness/diagnostics" goal: typos inside f-strings are not reported and the program runs with wrong output.

**Proposed approach.** After `advance()` + `expression()`: if `sub_parser.had_error` (or `expr_node == NULL`), propagate a real error into the outer parser (`error_at` on the f-string token / computed sub-position) instead of dropping it. Require the sub-parser to be at `TOKEN_EOF` after the expression, else emit "unexpected tokens in f-string expression". Surface `sub_parser.errors` before freeing. Add tests for malformed and trailing-junk interpolations.

**Effort.** Medium.

**Dependencies / risks.** Position mapping for the caret needs care (the sub-source is a slice); a best-effort anchor on the f-string token is acceptable initially.

**Refs.** `src/parser/parser.c:639-657`.

---

## P10 — `emit_constant` `OP_CONSTANT_LONG` path lacks a `>65535` guard

**Problem.** `emit_constant` (`compiler.c:28-37`) handles `index <= 255` (`OP_CONSTANT`) and otherwise emits `OP_CONSTANT_LONG` with a 16-bit index, but never checks `index > UINT16_MAX`. Past 65535 constants the high bits drop and the VM (`READ_SHORT` + unchecked `dynarray_get`) pushes the wrong constant. This is inconsistent with `patch_jump`/`emit_loop_op`, which both set `had_error` and abort on `> UINT16_MAX`.

**Why it matters.** Same silent-corruption failure mode as P1, at a higher threshold. Trivially preventable and currently masked only because P1 truncates earlier.

**Proposed approach.** Before emitting the long form: `if (index > UINT16_MAX) { c->had_error = true; fprintf(stderr, "error: too many constants in one chunk (%d)\n", index); return; }`.

**Effort.** Small.

**Dependencies / risks.** None.

**Refs.** `src/compiler/compiler.c:32-36`.

---

## P11 — `type_name_full()` shares one static buffer → corrupt diagnostics

**Problem.** `type_name_full()` returns string literals for simple types but, for compound types (array/dict/set/tuple/breed/function), formats into a single function-local `static StringBuffer buf`, resetting and rewriting it on each call and returning a pointer **into** that shared buffer. Many `type_error()` sites pass two `type_name_full()` results to one `vsnprintf`; C evaluates both calls first, but both return the same pointer holding only the last-formatted value — so compound-vs-compound mismatches print "expected `[str]`, got `[str]`". The second call's buffer growth can also realloc and leave the first pointer stale.

**Why it matters.** Produces misleading diagnostics for exactly the `[int]`-vs-`[str]`, dict-of-dict, set, tuple, and breed mismatches users most need help with — a serious quality regression in a language whose selling point is friendly errors. (Not a soundness hole: the program is still correctly rejected.)

**Proposed approach.** Make `type_name_full()` reentrant for at least two concurrent results. Simplest: rotate a small ring of static buffers (e.g. 4) so two-arg `printf`s get distinct pointers. Cleaner: add `type_name_into(type, buf, sizeof buf)` and have callers format into two separate stack buffers before the `type_error()` call; audit the ~9 double-call sites. Add a checker test asserting `[int]` vs `[str]` yields a correctly-distinct message.

**Effort.** Small.

**Dependencies / risks.** None. Fixing this also makes the P17/P18 error messages correct.

**Refs.** `src/checker/checker.c:140`; call sites `:1022-1023, 1092, 1258, 3042, 3085, 3092, 3101, 3106, 3154, 3163`.

---

## P12 — REPL stdlib type signatures contradict the runtime (three bugs)

**Problem.** The `StdlibTypeSig` tables (consulted only in REPL mode, `checker.c:3754`) disagree with the native implementations:
- **`abs/min/max/clamp`** declared `float`-only, but the natives branch on `IS_INT` and return `INT_VAL` for ints → REPL rejects `abs(-5)` with "expected float, got int" while the same code runs fine in a `.poodle` file.
- **`floor/ceil`** declared to return `float`, but the natives `return INT_VAL(...)` → REPL rejects `let x: int = floor(3.7)`.
- **`write_file/write/close`** declared `void`, but the natives return `BOOL_VAL` → REPL rejects `let ok: bool = write_file(...)`, removing the only mechanism to detect IO failure.

**Why it matters.** The REPL is the interactive dev surface (and a v1.2 focus). These break the most common numeric use case (integer math) and IO error handling, with confusing mode-dependent behavior (file mode works because it falls through the poison path — see P22).

**Proposed approach.**
1. For `abs/min/max/clamp`: add an int overload, or set their param/return to `TYPE_INT` and rely on the runtime `to_double()` for floats, or add an `accepts_numeric` flag that skips the strict param check.
2. For `floor/ceil`: change return type to `TYPE_INT` (param stays `float`).
3. For `write_file/write/close`: change return type to `TYPE_BOOL`.
4. Add REPL type-check tests for `abs(int)`, `floor(...) → int`, and `let ok: bool = write_file(...)`. Best done together with P22 so the corrected sigs also apply in file mode.

**Effort.** Small.

**Dependencies / risks.** After P22 removes the REPL-only gate, these corrected sigs will (correctly) also enforce in file mode — sequence P12 before/with P22 so the table is right first.

**Refs.** `src/checker/checker.c:3653-3667` (math), `:3690-3694` (io); `src/stdlib/math_mod.c:18-57, 83-101, 133-146`; `src/stdlib/io_mod.c:43-54, 136-163`.

---

## P13 — Breed field with leading `let`/`mut` → non-terminating parser loop → OOM

**Problem.** In the breed-body loop, a member is recognized only for `TOKEN_TRICK`, `TOKEN_OVERRIDE`, or `TOKEN_IDENTIFIER`. A field written `mut a: int` (or `let a: int`) starts with `TOKEN_MUT`/`TOKEN_LET` and falls into the `else` at `parser.c:1580`: `error_at_current()` (sets `panic_mode`, pushes a `ParseError`), then `synchronize()`. `synchronize` clears `panic_mode` and, because `TOKEN_MUT`/`TOKEN_LET` are statement-keyword sync points (`:957-958`), returns **without advancing**. `skip_newlines` is a no-op (current is `MUT`, not `NEWLINE`), the loop condition is still true, and the token is unchanged → the loop re-enters forever, pushing a `ParseError` each iteration until memory is exhausted (~9 s later) and the process faults. Because `parse()` never returns, `had_error` never reaches `main`, so the user sees a raw segfault with **no** message. (Verified against `:1555-1585` and `:946-972`.)

**Why it matters.** `let`/`mut` are mutability prefixes for locals and globals, so users will naturally try them on fields. The result is a hang + multi-GB OOM + crash with zero diagnostic, in file mode, `run`, `--disassemble`, and the REPL.

**Proposed approach.** Guarantee forward progress: in the `else` branch, after `error_at_current()`/`synchronize()`, if the current token has not advanced (still a statement-keyword sync point), call `advance(p)` once so the loop cannot spin. Better: handle `TOKEN_MUT`/`TOKEN_LET` explicitly at the top of the loop — either accept them as a field mutability prefix (recommended, matching `let`/`mut` semantics) or emit "fields cannot be declared with `let`/`mut`" and advance past the token. Also cap `parser.errors` growth and make `dynarray_push` failure non-silent. Add a parser test for `breed B:\n  mut a: int`.

**Trigger.** `breed Dog:\n    mut name: str` (any breed body whose member starts with `let`/`mut`).

**Effort.** Small.

**Dependencies / risks.** Low. The override-error path already does `continue` after `synchronize`; apply the same forward-progress discipline to the field path.

**Refs.** `src/parser/parser.c:1555-1585`, `:946-972`; manifests as OOM in `src/common/array.c:13`.

---

## P14 — `str.replace` integer overflow → NULL deref crash

**Problem.** `str_mod.c:111`: `int new_len = haystack->length + count * (replacement->length - needle->length);` — all `int`. With many occurrences of a short needle replaced by a long string, `count * delta` overflows `int` before the addition, `new_len` goes negative, `malloc` requests ~18 EB → `NULL`, and the subsequent `memcpy` dereferences `NULL`. An empty-needle guard exists, but no size-overflow guard. (Reproduced with 8 occurrences × ~300 MB replacement → exit 139.)

**Why it matters.** Crash (not a clean error) when a replacement would produce a >2 GB string. Harder to hit than P7 but reachable from untrusted input strings.

**Proposed approach.** Compute in 64-bit: `int64_t new_len_64 = (int64_t)haystack->length + (int64_t)count * ((int64_t)replacement->length - needle->length);`. Guard `if (new_len_64 < 0 || new_len_64 > MAX_STR_LEN) { native_error("replace", "resulting string too large, pup!"); return OBJ_VAL(copy_string("", 0)); }`, then cast to `int`. Check `malloc` for `NULL`.

**Effort.** Small.

**Dependencies / risks.** None. Same family as P7 — fix together and share a `MAX_STR_LEN` cap.

**Refs.** `src/stdlib/str_mod.c:111-126`.

---

## P15 — Arrays release elements on free but never retain on insert (over-release / UAF)

**Problem.** The refcount discipline for arrays is unbalanced. On destruction, `obj_release` walks an `OBJ_ARRAY`'s elements and `value_release`s each. But arrays acquire elements **without** a matching `value_retain` anywhere: `OP_ARRAY_NEW`, `OP_ARRAY_PUSH`, `.push()`, and index-assign `*elem_ptr = val` (which also fails to release the overwritten old element). Dicts/sets/tuples both retain on insert and release on free, so they're balanced; arrays are the lone exception. Consequently a heap value held only-or-also by an array (notably an interned `ObjString`, whose `ref_count == 0` triggers `table_delete` + `free`) can be decremented at array-free time without ever being incremented for that slot — driving a still-referenced string to zero and freeing it (UAF / double-free of the intern table), or underflowing counts.

**Why it matters.** A latent memory-safety hole. It's masked in run-once example programs (teardown goes through `intern_table_free`'s bulk sweep, not `obj_release` cascade) but becomes dangerous in long-running REPL sessions where arrays are freed while their string elements remain live elsewhere — exactly the scenario v1.2 REPL work expands.

**Proposed approach.** Pick one ownership model and apply it uniformly. Simplest: arrays **own** their elements — `value_retain(val)` at every insert site (`OP_ARRAY_NEW`, `OP_ARRAY_PUSH`, `.push`, `OP_INDEX_SET`), `value_release(old)` before overwriting in `OP_INDEX_SET`, matching the existing release-on-free. `OP_INDEX_GET` then needs a retain on the pushed element to keep the stack copy valid (mirror dict get). Add a unit test: build an array of strings, drop other references, free the array, and assert intern-table/refcount consistency.

**Effort.** Medium.

**Dependencies / risks.** Refcount changes are subtle — audit every push/pop/local/global interaction so you don't introduce the opposite (leak) bug. The VM currently does little retain/release on plain stack traffic, so be deliberate about where the balanced retain/release lives. Best validated under ASan on Linux CI (P-seq).

**Refs.** release: `src/vm/object.c:269-276`; insert-without-retain: `src/vm/vm.c:2219-2222, 2511-2516, 293-296, 1929-1931`.

---

## P16 — `register_breed` mutates the functions table while index-iterating it

**Problem.** `register_breed` loops `for (i=0; i<c->functions.capacity; i++)` reading `&c->functions.entries[i]`, and inside the loop calls `table_set(&c->functions, child_key, …)` to add each inherited `Child.method`. `table_set` grows when load > 0.75, and `adjust_capacity` **frees** the old entries array and rehashes into a new one. Classic iterator invalidation: after a mid-loop grow the scan continues over a different array with reshuffled slots, so an as-yet-unvisited ancestor method that rehashes to a slot `< i` is silently skipped and its `Child.method` copy is never created. (The `table_get(child_key)==NULL` dedup only prevents re-processing, not skips. No UAF in the common path because `parent_sig` is copied before the `table_set`.)

**Why it matters.** Inherited-method registration can silently miss methods depending on hash layout and grow timing — a subtle, hard-to-reproduce inheritance bug.

**Proposed approach.** Don't mutate the table being iterated. Preferred: first collect all `(child_key, parent_sig)` pairs into a temporary array while only **reading** `c->functions`, then perform all `table_set` calls after the scan loop (also makes the multi-ancestor while-loop robust). Alternative: reserve/grow the functions table to its final needed capacity before the copy loop so no rehash occurs mid-iteration. Add a test with a deep inheritance chain and enough methods to force a rehash, asserting all inherited methods resolve.

**Effort.** Medium.

**Dependencies / risks.** Confidence is "low" on reachability (layout/timing-dependent) but the construct is unambiguously unsafe; the collect-then-insert refactor is low-risk and worth doing regardless.

**Refs.** `src/checker/checker.c:3341-3373` (mutation at `:3370`); free/rehash at `src/common/table.c:91`.

---

## P17 — `fetch` (return) rejects subtype values

**Problem.** `check_return` validates the returned value with `types_equal(&value_type, &c->current_fn_return)`. Every other value-flow site (var init/reassign, call args, method args, breed-construction fields) uses the subtype-aware `types_assignable`. So `fn make(): Animal: fetch Dog(...)` is rejected even though `fn take(a: Animal)` happily accepts a `Dog`.

**Why it matters.** Pepper explicitly supports single inheritance and breed subtyping; returning a subtype where a supertype is declared is sound and should be allowed. The inconsistency is hit quickly, and the error message is also wrong until P11 is fixed.

**Proposed approach.** Replace the `types_equal` check at `checker.c:2833` with `types_assignable(&c->current_fn_return, &value_type, &c->breeds)`, keeping the void/poison guards. Add a test returning a `Dog` from an `Animal`-typed function.

**Effort.** Small.

**Dependencies / risks.** None. Verify direction of `types_assignable` args (target, source).

**Refs.** `src/checker/checker.c:2833`.

---

## P18 — Field/index/push assignment blocks subtype stores that construction allows

**Problem.** Member field-assignment, array index-assignment, dict value index-assignment, and `array.push` all gate compatibility with `types_equal`, so storing a `Dog` into an `Animal`-typed field/element is rejected — yet the same store via breed construction or var-init (which use `types_assignable`) is accepted. The field-assignment case is the clearly-wrong one; array element-write covariance is classically unsound for shared mutable arrays, so invariance there is defensible.

**Why it matters.** Makes mutable update of polymorphic fields impossible even though the initial construction is legal — an inconsistency users hit when working with inheritance.

**Proposed approach.** At minimum, change member field-assignment (`checker.c:1217`) to `types_assignable(&bi->field_types[field_idx], &val_type, &c->breeds)` for parity with construction. For array/dict element stores, make a deliberate variance decision and document it; if subtyping is meant to be usable there, use `types_assignable` for the dict value and array element/push (with the standard mutable-container caveat). Add tests.

**Effort.** Small.

**Dependencies / risks.** Decide variance policy explicitly to avoid introducing unsoundness on shared mutable arrays.

**Refs.** `src/checker/checker.c:1217` (field), `:1157` (array index), `:1173` (dict value), `:1376` (push).

---

## P19 — `==`/`!=` on dict/set/tuple checks only the kind, not element types

**Problem.** In `check_binary`'s equality branch, any two operands whose `.kind` matches and is DICT/SET/TUPLE/MATRIX return `bool` without comparing key/value/element types. So `dict[int,str] == dict[str,int]`, `set[int] == set[str]`, `(int,int) == (int,str)` all type-check (they return `false` at runtime). This is inconsistent with the rest of the checker, which rejects `int == float` and even `[int] == [str]` (arrays aren't in the allow-list).

**Why it matters.** Permitting comparisons between provably-incompatible aggregate types masks real bugs (comparing the wrong two dicts). The runtime degrades gracefully, so this is a type-discipline gap, not a crash.

**Proposed approach.** For the DICT/SET/TUPLE branch, require `types_equal(&left_type, &right_type)` (which already recurses into key/value/element/tuple-position types) before returning `TYPE_BOOL_VAL`; otherwise emit the standard "operator not supported for X and Y". Decide separately whether `MATRIX == MATRIX` stays shape-agnostic. Add checker tests.

**Effort.** Small.

**Dependencies / risks.** None.

**Refs.** `src/checker/checker.c:1015-1018`.

---

## P20 — Fixed `end_jumps[256]` / `arm_body_jumps[64]` stack buffers unbounded

**Problem.** `emit_if` declares `int end_jumps[256]` and appends one entry per branch (then + each `esniff`) with no bound check. `emit_dig` similarly uses `end_jumps[256]` (one per `bone` arm) and `arm_body_jumps[64]` (one per value in a multi-value `bone 1,2,3:` arm). A `sniff`/`esniff` chain with >256 `esniff`, a `dig` with >256 arms, or a `bone` matching >64 OR'd values overflows these on-stack arrays — a compiler stack smash. Contrast the heap-backed `break_jumps`, which is guarded by `MAX_BREAK_JUMPS`.

**Why it matters.** Pathological-but-legal source crashes/corrupts the compiler rather than producing a clean error.

**Proposed approach.** Bound-check before each append (`if (end_jump_count >= 256) { c->had_error = true; fprintf(stderr, "error: too many branches\n"); return; }`) or, preferably, grow these dynamically like `break_jumps`. Same for `arm_body_jumps[64]`. Add a stress test.

**Effort.** Small.

**Dependencies / risks.** None.

**Refs.** `src/compiler/compiler.c:876` (`emit_if`), `:939` & `:948` (`emit_dig`).

---

## P21 — `emit_call` default/named-arg fill uses 256-wide arrays indexed by unbounded `param_count`

**Problem.** When a callee has defaults or named args, `emit_call` builds the argument list in `bool slot_filled[256]` / `ASTNode* slot_args[256]`, indexed by `fd->param_count` and a param-name search. `param_count` comes from the function definition, and the parser appends params with **no** maximum, so a function with >256 params drives these indices out of bounds (stack corruption). `OP_CALL` also encodes `arg_count` as a single `uint8_t`, silently truncating >255 args.

**Why it matters.** Potential compiler stack-buffer overflow and/or silent arg-count truncation. Reachability depends on parser limits that aren't explicit.

**Proposed approach.** Add an explicit cap on parameters/arguments (e.g. 255) enforced in `parse_fn` and at the call site with a clear diagnostic, and bound-check writes into `slot_args`/`slot_filled`. Then the single-byte `OP_CALL` `arg_count` is provably safe; otherwise widen it. Add a test for a function defined/called with >255 params.

**Effort.** Small.

**Dependencies / risks.** None.

**Refs.** `src/compiler/compiler.c:2267-2268, 2274-2275, 2289, 2299`; `OP_CALL` emits at `:2309, 2344, 2349`.

---

## P22 — Stdlib type checking is REPL-only; file mode skips it entirely

**Problem.** `checker.c:3754` gates the whole `StdlibTypeSig` lookup (and the `FunctionSignature`/`Symbol` registration) on `c->repl_mode`. In file mode every stdlib import is registered as the poison type (`TYPE_ERROR_VAL`), so `let result: str = abs(5)` compiles with no error and the runtime ignores the mismatch. Member names are still validated in both modes, but **zero** stdlib calls are type-checked in file mode — the project's primary execution mode.

**Why it matters.** The type checker, Pepper's main compile-time guarantee, is bypassed for all stdlib calls in file mode; mismatches become runtime surprises.

**Proposed approach.** Remove the `c->repl_mode` guard at `:3754` (and the registration guard) so the same type-registration logic runs for all stdlib imports. This is safe once the tables are correct — so **land P12 first**, then flip this on, then add file-mode tests asserting `let result: str = abs(5)` is rejected.

**Effort.** Small.

**Dependencies / risks.** Sequence after P12 (otherwise the three wrong sigs would start failing valid file-mode code). Consider that turning this on may surface previously-silent mismatches in existing `.poodle` files/examples — audit them.

**Refs.** `src/checker/checker.c:3749-3841` (gate at `:3754`).

---

## P23 — Over-range integer literals silently saturate to `INT64_MAX`

**Problem.** `compiler.c:445` calls `strtoll` without `errno = 0` first and without checking `ERANGE`; an out-of-range literal (e.g. `99999999999999999999999999`, `0xFFFFFFFFFFFFFFFFFFFF`) is clamped to `LLONG_MAX` and accepted. Float overflow has the analogous issue at `:450` via `strtod`.

**Why it matters.** A literal the compiler cannot represent should be a compile error, not a silently-saturated value.

**Proposed approach.** Set `errno = 0` before `strtoll`/`strtod`; if `errno == ERANGE` (or the end pointer didn't consume the whole lexeme), emit "integer literal out of range for int" anchored at the literal token. Folds into the P3 rewrite of `emit_literal`.

**Effort.** Small.

**Dependencies / risks.** Fold into P3/P6 — same line.

**Refs.** `src/compiler/compiler.c:445` (and `:450` for float).

---

## P24 — F-string `}}` escape not collapsed (prints two `}`)

**Problem.** `{{` is handled by emitting an explicit length-1 `{` literal, but `}}` is handled only inside the literal-text loop, which advances past both `}` yet then builds the literal node from the **raw** source slice still containing both bytes (`process_escapes` only collapses backslash escapes). So `}}` renders verbatim, and `f"{{x}}"` yields `{x}}`.

**Why it matters.** Any f-string using `}}` to emit a literal brace prints a doubled brace — common when generating code/JSON-like text.

**Proposed approach.** Build the literal-segment text into a fresh arena buffer while collapsing each `}}` to a single `}` (symmetric with `{{`), and store that buffer as the literal value rather than emitting a raw source slice. Add a test: `f"{{x}}"` → `{x}`.

**Effort.** Small.

**Dependencies / risks.** Coordinate with P9 (both touch `fstring()`); do them in one pass.

**Refs.** `src/parser/parser.c:660-683`.

---

## P25 — OOM / allocation-failure paths deref NULL or hang

Grouped low–medium memory-safety items where a failed allocation turns into a crash, leak, or hang instead of a clean error. Each is small; together they harden the runtime under memory pressure.

- **Unchecked `malloc` in io read** (`io_mod.c:32`, `:126`): `malloc((size_t)size + 1)` sized to a whole file, then `fread`/`buf[n]='\0'` with no NULL check → NULL deref on a too-large file. Fix: NULL-check and raise a themed `native_error`; prefer sizing from `fread`'s return rather than trusting `ftell`. **(medium)**
- **`StringBuffer` realloc** (`strings.c:20-21`): assigns the realloc result to `buf->data` and bumps `capacity` with no NULL check → callers write through NULL and the old block leaks. Fix: realloc into a temp, leave `data`/`capacity` unchanged on failure, propagate via a bool/error flag. **(medium)** — underlies `value_to_string`, f-strings, REPL output.
- **`adjust_capacity` / `vt_adjust_capacity` silent OOM** (`table.c:62`, `value_table.c:53`): return silently on `ALLOC` failure, leaving the table over-full while `table_set` still bumps `count`; on a full table `find_entry`'s `for(;;)` never terminates (infinite probe), and on first insert `capacity==0` indexes a NULL array. Fix: propagate failure (status return), don't increment `count` on failed grow, guard `capacity==0`. **(low, but unbounded-loop severity if hit)**
- **Object constructors deref unchecked inner allocs** (`object.c:37` closure upvalues, `:151` tuple elements, `:168` matrix data): write through NULL on failure and leak the already-allocated outer struct. Fix: NULL-check each inner `ALLOC`, free partials, return NULL, and have VM callers treat NULL as a runtime error. **(low)** — the matrix case overlaps P5.

**Effort.** Small (each).

**Dependencies / risks.** OOM-only, hard to trigger on the dev host without sanitizers; validate on Linux CI. The IO handle-table exhaustion/leak (static 64-entry table, no teardown — `io_mod.c:61`) and the REPL rollback leak are tracked as resource items below.

---

## P26 — `OP_FOR_INT_STEP` unchecked `.as.integer++` → signed-overflow UB

**Problem.** The fast-path integer loop opcodes bypass the tagged-union accessors: `OP_FOR_INT_INIT` compares `.as.integer` directly and `OP_FOR_INT_STEP` does `frame->slots[var_slot].as.integer++` with no `IS_INT` guard and no overflow check. A loop iterating to `INT64_MAX` overflows `int64_t` on the final `++` — UB (UBSan would flag it) — unlike the guarded `OP_ADD` path.

**Why it matters.** Real but low-likelihood: such ranges don't terminate in human time. It is the one arithmetic path lacking the overflow discipline applied everywhere else.

**Proposed approach.** In `OP_FOR_INT_STEP`, if `slots[var_slot].as.integer == INT64_MAX`, raise the standard overflow runtime error (or terminate the loop) instead of incrementing. Optionally `assert(IS_INT(...))` in debug builds to document the checker-guaranteed invariant.

**Effort.** Small.

**Dependencies / risks.** None. Pairs with P4.

**Refs.** `src/vm/vm.c:2467-2474` (init), `:2477-2483` (step).

---

## P27 — `OP_JUMP_IF_FALSE` treats any non-bool as truthy

**Problem.** `OP_JUMP_IF_FALSE` jumps only when `IS_BOOL(condition) && !AS_BOOL(condition)`, so a non-bool condition silently falls through (treated as true) with no diagnostic — unlike `OP_NOT`, which rejects non-bool with a runtime error. Given a correct type checker this is unreachable today, but the silent-truthy fallback turns any future codegen/checker hole into wrong control flow rather than a catchable error.

**Why it matters.** Defense-in-depth: makes any upstream soundness regression an immediate, localized failure instead of a hard-to-debug logic fault.

**Proposed approach.** Mirror `OP_NOT`: if the condition is not `IS_BOOL`, raise "condition must be a bool" (at least in debug builds), or `assert` it.

**Effort.** Small.

**Dependencies / risks.** None.

**Refs.** `src/vm/vm.c:1520-1527`.

---

## P28 — Whole-number floats print as integers (`3.0` → `3`)

**Problem.** Both `bark()` (`value.c:72`) and f-string interpolation (`value.c:170`, via `OP_TO_STRING`) format floats with `%g`, which drops trailing zeros and the decimal point. So `3.0` prints as `3`, `0.0` as `0`, `10.0` as `10` — indistinguishable from ints. Verified empirically and by source; not asserted by the only float-print test (which checks `bark(3.14)`).

**Why it matters.** Loses the int/float distinction in all output and f-strings (cosmetic/diagnostic — it never crashes or yields a wrong numeric value).

**Proposed approach.** After formatting with `%g`, scan the result for `.` or `e`; if absent, append `".0"`. Apply at both `value.c:72` and `:170`. Add a test: `bark(3.0)` → `3.0`. (Keeps compactness for `3.14e10`.)

**Effort.** Small.

**Dependencies / risks.** None, but it changes observable output — update any golden/expected outputs and the existing float test accordingly.

**Refs.** `src/vm/value.c:72`, `:170`.

---

## P29 — Miscellaneous low-severity correctness items

Small, independent fixes; batch them opportunistically.

- **`NODE_ASSIGN` carries the wrong source location** (`parser.c:1064-1083`): the node is built with `make_node` *after* `consume_newline`, so it inherits the consumed NEWLINE's line/column (next line, column 0) — assignment diagnostics point one line too late at an invalid column 0. Fix: snapshot `p->current.line/column` at the **start** of `parse_expression_statement` and assign them to the node. **(low)**
- **Empty f-string interpolation `{}` silently ignored** (`parser.c:615-657`): the `if (expr_len > 0)` guard drops an empty `{}` with no error, so `f"a{}b"` → `ab`. Fix: when `expr_len == 0` (after trimming), `error_at("empty f-string interpolation '{}' has no expression")`. Do it with P9/P24. **(low)**
- **Lexer recurses per newline inside brackets** (`lexer.c:551-553, 564-566`): when `paren_depth>0`, a suppressed newline does `return scan_token(lexer)`, recursing once per newline; only tail-call elision (not guaranteed at `-O0`/Debug) saves the stack. Fix: replace the recursive return with an iterative loop. **(low)**
- **REPL runtime-error rollback leaks failed-input objects** (`repl.c:392`, `globals_snapshot_restore` at `:277-311`): heap objects (and the Value inside a discarded `GlobalEntry`) allocated during a failed input aren't released — monotonic memory growth across a REPL session that repeatedly errors after allocating. No UAF/double-free. Fix: on the error path, `value_release` the Values of newly-created `GlobalEntry`s being discarded, or snapshot the VM object-list head and free objects allocated after it that the restored globals don't reference. Document as a bounded leak if deferred. **(low)**
- **IO static handle-table leak/exhaustion** (`io_mod.c:61`): static `FILE* file_handles[64]` freed only by explicit `close`; no teardown closes outstanding handles, and the REPL persists the table across inputs → a file-heavy session eventually exhausts all 64 slots. Fix (short term): an atexit/REPL-cleanup hook that `fclose`s all non-NULL handles and resets the table; raise/grow the cap. Longer term: first-class ref-counted `ObjFile`. **(low–medium)**
- **`stdlib_register_module` silently drops modules past `MAX_STDLIB_MODULES` (8)** (`stdlib.c:15-19`): no error/assert when full; the checker validates member names from static arrays, not the registry, so a 9th module would type-check but fail at runtime (split-brain). Currently 3/8 used (latent). Fix: `assert`/`abort` with a clear message on overflow and bump `MAX_STDLIB_MODULES` (or use a dynamic list). **(low)**

**Effort.** Small (each).

---

## Suggested sequencing

**Phase 0 — One-line silent-correctness fixes (highest value/effort ratio).**
Rewrite `emit_literal`'s integer parsing once to fix **P3** (binary), **P6** (octal), and **P23** (overflow). Add the **P4** `INT64_MIN/-1` divide/modulo guards and the **P5** matrix-dimension 64-bit check. Add the **P7/P14** `str.repeat`/`str.replace` overflow guards. Each is small, self-contained, and stops silent-wrong-value or crash bugs that ship today. Land **P13** (breed-field forward-progress) here too — it's a one-line `advance()` that removes a no-diagnostic OOM crash.

**Phase 1 — Compiler robustness (stop miscompilation/corruption).**
Ship the **P1** interim hard guards (`> UINT8_MAX` → `had_error`) and **P2** literal-count guards immediately so large programs fail loudly instead of corrupting bytecode; add **P10** (`>65535`) and the **P20/P21** compiler-buffer bounds in the same pass. Then schedule the full **P1/P2** `_LONG`-opcode implementation (plus optional constant-pool dedup) as the one large item, behind tests at the 255/256/65535 boundaries.

**Phase 2 — Parser/diagnostics hardening.**
Add the **P8** recursion-depth limit. Fix the f-string cluster together — **P9** (swallowed errors), **P24** (`}}`), and the **P29** empty-`{}` and assign-location items — since they touch the same code. These directly serve the v1.2 "completeness/diagnostics" goal.

**Phase 3 — Type-checker correctness & REPL parity.**
Correct the **P12** stdlib sigs, then flip on **P22** (file-mode stdlib checking) and re-audit examples. Apply the subtyping fixes **P17** (return) and **P18** (field assignment), the **P19** structural-equality fix, and the **P11** `type_name_full` reentrancy fix (which also corrects P17/P18 messages). Land the **P16** collect-then-insert refactor for inherited methods.

**Phase 4 — Memory-safety & resource hardening.**
Do the **P15** array element retain/release rework carefully (it needs the most review). Sweep the **P25** OOM paths, the **P26** for-loop overflow guard, the **P27** non-bool-condition assert, and the **P29** resource/leak items (IO handle teardown, REPL rollback release, stdlib-registry overflow). Apply the **P28** float-formatting fix and update golden outputs.

**Cross-cutting prerequisite — restore dynamic analysis.**
The single biggest force-multiplier: stand up a **Linux (or non-Apple-clang) CI job** that builds Debug with `-fsanitize=address,undefined` and runs the test + example corpus. Several bugs above (P4/P5/P15/P25/P26) are exactly what ASan/UBSan catch automatically, and they currently ship undetected because the only sanitized config deadlocks on the macOS dev host. Add targeted regression tests alongside each fix (overflow edge values across `+ - * / % negate`; oversized matrix dims; table delete+reinsert; array/string lifetime; a standalone multi-statement REPL test), so these classes can't silently regress.
