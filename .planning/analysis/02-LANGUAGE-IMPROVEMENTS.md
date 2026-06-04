# Language Design Improvements & Feature Roadmap

Pepper v1.1 ships a complete compiled language: lexer, parser, static type checker, bytecode compiler, and stack VM, cross-platform and warning-clean. The v1.2 REPL completeness milestone (phases 14–17 done, 18–19 pending) has delivered persistent cross-input state, type checking, and error recovery in the REPL. However, several language-level correctness issues were found in the type checker and VM (subtype inconsistencies, silent wrong values from binary literals, f-string edge cases), and significant expressiveness gaps remain: no anonymous functions, no error-handling mechanism, no enums, no bitwise operators, and no explicit int-to-float conversion. Addressing these in the order below will move Pepper from a proof-of-concept language to one that can write non-trivial, production-quality programs.

---

## Prioritized Summary Table

| Priority | ID | Item | Severity / Impact | Effort |
|----------|-----|------|-------------------|--------|
| 1 | `binary-literal-evaluates-to-zero` | Binary literals (0b…) silently produce 0 | Critical — silent wrong values | Small |
| 2 | `leading-zero-literal-parsed-as-octal` | Decimal literals with leading zero reinterpreted as octal | High — silent wrong values | Small |
| 3 | `int-literal-overflow-saturates-silently` | Out-of-range integer literals silently clamp to INT64_MAX | Medium — silent wrong values | Small |
| 4 | `stdlib-type-sig-math-polymorphic` | REPL rejects `abs(-5)` with int arg — stdlib type sigs are float-only | High — breaks core REPL usage | Small |
| 5 | `stdlib-type-sig-floor-ceil-return` | `floor`/`ceil` declared as returning float but return int — REPL type error | High — breaks int assignment in REPL | Small |
| 6 | `stdlib-io-write-return-type-mismatch` | `write_file`/`write`/`close` declared void but return bool — error handling broken in REPL | High — blocks error detection | Small |
| 7 | `stdlib-file-mode-no-type-checking` | Stdlib type sigs are REPL-only; file mode registers everything as poison | Medium — type safety gap | Small |
| 8 | `fstring-subparser-swallows-errors` | F-string interpolation parse errors silently discarded | High — silent wrong output | Medium |
| 9 | `fstring-double-close-brace-not-unescaped` | `}}` inside f-strings prints as `}}` instead of `}` | Medium — incorrect output | Small |
| 10 | `fstring-empty-interpolation-silent` | `f"a{}b"` silently yields `ab` instead of a compile error | Low — latent typo trap | Small |
| 11 | `return-uses-types-equal-not-assignable` | `fetch` rejects subtype values, inconsistent with parameter subtyping | Medium — type system inconsistency | Small |
| 12 | `member-index-push-assign-block-subtype` | Field/index assignment uses `types_equal`, blocking legal subtype stores | Medium — type system inconsistency | Small |
| 13 | `all-paths-return-missing-dig` | Exhaustive `dig` not recognized as returning on all paths — dead code required | Medium — checker completeness gap | Small |
| 14 | `equality-ignores-compound-element-types` | `==` on dict/set/tuple checks kind only, not element types | Medium — type discipline gap | Small |
| 15 | `dig-type-pattern-no-static-deadness-check` | `bone is str` on an `int` subject accepted without warning | Low — dead-code gap | Small |
| 16 | `type-name-full-static-buffer-aliasing` | Two compound types in one error message print the same type | High — diagnostic corruption | Small |
| 17 | `no-error-handling` | No Result/Option type; every failure is unrecoverable | Critical — blocks real programs | Large |
| 18 | `no-lambda-expressions` | Anonymous fn expressions impossible; no `arr.map(fn(x): x*2)` | High — blocks higher-order code | Small |
| 19 | `no-int-to-float-coercion` | No explicit `int as float` or `float(x)` — mixed numeric arithmetic always a type error | High — user friction | Small |
| 20 | `no-enums-sum-types` | No enum keyword; tagged variants require heavyweight breed boilerplate | High — expressiveness gap | Medium |
| 21 | `no-map-filter-reduce` | No `arr.map/filter/reduce` — all collection transforms require explicit loops | Medium — ergonomics gap | Medium |
| 22 | `no-nullability` | No `?Type` or `none` — absent values require sentinels | Medium — design gap | Medium |
| 23 | `no-operator-overloading` | Breed types cannot define `+`, `==`, etc. | Medium — math type friction | Medium |
| 24 | `no-bitwise-operators` | `&`, `\|`, `^`, `~`, `<<`, `>>` absent | Low — algorithm gap | Medium |
| 25 | `float-formatting-loss` | `bark(3.0)` prints `3` — int and float indistinguishable in output | Low — diagnostic confusion | Small |
| 26 | `no-exponent-float-notation` | `1e10` or `1.5e-3` are not valid float literals | Low — usability gap | Small |
| 27 | `no-user-generics` | No user-defined generic functions or breed types | Medium — library ceiling | Large |
| 28 | `float-hashable-dict-set-key` | `float` accepted as dict/set key — NaN hazard | Low — design recommendation | Small |

---

## 1. Silent Wrong Values in Numeric Literals

### 1a. Binary Literals Evaluate to Zero (`binary-literal-evaluates-to-zero`)

**Problem.** The lexer scans `0b1010` as a valid `TOKEN_INT_LITERAL` (lexer.c:294–302), but the compiler converts it with `strtoll(val.start, NULL, 0)` (compiler.c:445). POSIX/C17's `strtoll` with `base=0` auto-detects only `0x` (hex) and leading `0` (octal); the `0b` prefix is a GNU extension absent on AppleClang and standard libc. So `strtoll("0b1010", 0, 0)` returns 0 — the leading `0` is consumed, parsing stops at `b`. Every binary literal in a Pepper program silently evaluates to 0 with exit code 0.

**Why it matters.** The lexer explicitly supports binary literals (`is_binary_digit` at lexer.c:96–98) and the language design advertises them (`42, 0xFF, 0b1010` in comments). Users who write bitmask constants, protocol fields, or educational bit-manipulation code get silently wrong results with no diagnostic.

**Proposed approach.**

1. In `emit_literal` (compiler.c:440–455), replace the single `strtoll(val.start, NULL, 0)` call with a helper `parse_int_literal(const char* start, int len, CompileError* err)` that:
   - If `start[0..1] == "0b"` or `"0B"`: call `strtoll(start + 2, &end, 2)`.
   - If `start[0..1] == "0x"` or `"0X"`: call `strtoll(start + 2, &end, 16)`.
   - Otherwise: call `strtoll(start, &end, 10)`.
2. Set `errno = 0` before each call; check `ERANGE` and emit a compile error for out-of-range values (see §1c).
3. Verify `end` points to the end of the lexeme; otherwise emit "malformed integer literal".
4. Add a test in `test_lexer_errors.c` / `test_compiler.c`: `0b1010` should produce value 10, `0b111` should produce 7, `0b0` should produce 0.

**Effort.** Small (~30 lines).

**Dependencies/Risks.** Fix §1b (octal) in the same changeset — they share the same root cause and the same helper.

---

### 1b. Leading-Zero Decimal Literals Parsed as Octal (`leading-zero-literal-parsed-as-octal`)

**Problem.** `scan_number` (lexer.c:306–320) accepts `0755` as a `TOKEN_INT_LITERAL`. `strtoll("0755", NULL, 0)` then interprets it as octal (= 493) because C's `base=0` mode uses leading-zero to mean base-8. Pepper has no octal syntax, so `007`, `0755`, and `089` all produce wrong values; `089` produces 0 (the `8` is invalid in octal, so parsing stops at `0`).

**Proposed approach.** Same helper as §1a: always use `base=10` for non-prefixed literals. Optionally, have the lexer emit a warning/error for leading-zero decimals (configurable). No octal syntax need be added.

**Effort.** Small (covered by the §1a changeset).

---

### 1c. Out-of-Range Literals Silently Saturate (`int-literal-overflow-saturates-silently`)

**Problem.** `strtoll` without an `errno` check silently returns `LLONG_MAX` for `99999999999999999999999999`. The same pattern exists for `strtod` at compiler.c:450 for float literals. A production compiler should reject unrepresentable literals at compile time.

**Proposed approach.**
1. In the `parse_int_literal` helper from §1a, set `errno = 0` before calling `strtoll`, then check `errno == ERANGE` and the end pointer; emit `error: integer literal '...' is out of range for int (max 9223372036854775807)`.
2. Same for `strtod` at compiler.c:450: check `errno == ERANGE` and emit a float-range compile error.

**Effort.** Small (part of the §1a helper; 10 additional lines).

---

## 2. Stdlib Type Signature Bugs (REPL vs File Mode)

These three bugs share a single root cause: the `StdlibTypeSig` tables in checker.c were introduced in v1.2 for REPL type checking but contain incorrect entries, and the lookup is gated on `c->repl_mode` (checker.c:3754) so file mode never validates stdlib call types at all.

### 2a. `abs`/`min`/`max`/`clamp` Reject Integer Arguments in REPL (`stdlib-type-sig-math-polymorphic`)

**Problem.** `math_sigs` at checker.c:3654–3667 declares `abs`, `min`, `max`, and `clamp` with `TYPE_FLOAT` parameters and return type. The native implementations in math_mod.c explicitly branch on `IS_INT` and return `INT_VAL` for integer inputs — the polymorphic int path is intentional. In REPL mode, `abs(-5)` is rejected with "argument 1 of abs: expected float, got int"; the same code in a `.poodle` file runs correctly.

**Why it matters.** These are the most common math functions. Rejecting integer arguments in the REPL makes it unusable for the most natural use cases.

**Proposed approach.**
1. Add int overloads in `math_sigs`: for `abs`, add a second entry `{"abs", 1, {TYPE_INT}, TYPE_INT, false}`.
2. Alternatively, introduce an `ACCEPTS_NUMERIC` boolean on `StdlibTypeSig` that bypasses strict type checking for these entries.
3. Apply the same fix to `min`, `max`, and `clamp`.
4. Addresses §2d as a side effect once the REPL-only gate is removed.

**Effort.** Small (~20 lines).

### 2b. `floor`/`ceil` Declared as Returning Float but Return Int (`stdlib-type-sig-floor-ceil-return`)

**Problem.** checker.c:3659–3660 declares `floor` and `ceil` as returning `TYPE_FLOAT`. math_mod.c:90 returns `INT_VAL((int64_t)floor(x))` and math_mod.c:100 returns `INT_VAL((int64_t)ceil(x))`. In REPL mode, `let x: int = floor(3.7)` is rejected with "expected int, got float".

**Proposed approach.** Change the `return_type` field for `floor` and `ceil` in `math_sigs` from `TYPE_FLOAT` to `TYPE_INT`. One-line fix per entry (checker.c:3659–3660).

**Effort.** Small (2 lines).

### 2c. `write_file`/`write`/`close` Declared Void but Return Bool (`stdlib-io-write-return-type-mismatch`)

**Problem.** checker.c:3690–3694 declares `write_file`, `write`, and `close` as returning `TYPE_VOID`. io_mod.c returns `BOOL_VAL` on both success and failure from all three. In REPL mode, `let ok: bool = write_file("/tmp/x", "hi")` is rejected. The boolean return is the only mechanism for detecting write failures.

**Proposed approach.** Change the `return_type` for `write_file`, `write`, and `close` in `io_sigs` from `TYPE_VOID` to `TYPE_BOOL` (checker.c:3690–3694).

**Effort.** Small (3 lines).

### 2d. Stdlib Type Sigs Are REPL-Only; File Mode Has No Compile-Time Stdlib Type Checking (`stdlib-file-mode-no-type-checking`)

**Problem.** The guard `if (c->repl_mode)` at checker.c:3754 means the `StdlibTypeSig` lookup is never reached in file mode. Every stdlib import in a `.poodle` file registers its symbols as `TYPE_ERROR_VAL` (the poison type) at checker.c:3833–3838, which suppresses all type errors for stdlib calls. `let result: str = abs(5)` compiles without error in file mode.

**Why it matters.** The type checker is Pepper's primary correctness guarantee. Bypassing it for all stdlib calls in the primary execution mode defeats that guarantee.

**Proposed approach.**
1. Remove the `c->repl_mode` guard from the `StdlibTypeSig` lookup (checker.c:3754).
2. Apply the same `FunctionSignature + Symbol` registration logic unconditionally.
3. Fix the three type-signature bugs above (§2a–§2c) first — they will now also manifest in file mode, making regressions visible.
4. Add integration tests in `test_integration.c` asserting that `let x: str = abs(5)` is rejected in both REPL and file mode.

**Effort.** Small (remove 1 guard; depends on §2a–§2c).

---

## 3. F-String Correctness Bugs

### 3a. Interpolation Parse Errors Silently Discarded (`fstring-subparser-swallows-errors`)

**Problem.** `fstring()` (parser.c:639–654) creates a sub-parser for each `{expr}` segment, calls `expression(&sub_parser)`, then does `ARRAY_FREE(sub_parser.errors)` — discarding all diagnostics. Malformed interpolations (`f"result: {x +}"`, `f"val: {x y}"`) compile without error; the interpolated value is silently omitted.

**Why it matters.** Typos inside `{}` are silently accepted, producing wrong output with exit code 0. This directly undermines the v1.2 diagnostic-quality goal.

**Proposed approach.**
1. After `expression(&sub_parser)`, check `sub_parser.had_error`: if true, propagate an error to the outer parser using `error_at(p, f_string_token, "syntax error in f-string interpolation")` and include the sub-parser's first error message.
2. Verify the sub-parser reached `TOKEN_EOF` after the expression; if not, emit "unexpected token in f-string interpolation: expected '}'".
3. Surface all `sub_parser.errors` before `ARRAY_FREE` by appending them to the outer parser's error list.
4. Add tests: `f"a{1 +}b"` should error at compile time; `f"a{1 2}b"` should error.

**Effort.** Medium (~50 lines including tests).

### 3b. `}}` Not Collapsed to Single `}` (`fstring-double-close-brace-not-unescaped`)

**Problem.** `{{` is correctly collapsed to `{` by emitting an explicit length-1 literal (parser.c:599–613). But `}}` is only used to advance `i` past both characters to avoid mis-detecting end-of-interpolation; the raw source slice including both `}` bytes is used as the literal value, so `}}` prints as `}}`. `f"{{x}}"` yields `{x}}`.

**Proposed approach.**
1. Build the literal-segment text in a temporary arena buffer while scanning, collapsing `}}` to `}` and `{{` to `{` as encountered. Store the collapsed buffer as the literal node's value instead of the raw source slice.
2. The existing `{{` handling (parser.c:599–613) can be unified with this approach.
3. Add tests: `f"{{a}}"` → `{a}`, `f"a}}b"` → `a}b`, `f"{{a}}"` → `{a}`.

**Effort.** Small (~30 lines).

### 3c. Empty Interpolation `{}` Silently Ignored (`fstring-empty-interpolation-silent`)

**Problem.** When `expr_len == 0` (parser.c:627), the entire interpolation is skipped with no error. `f"a{}b"` silently compiles to `ab`. Python raises "f-string: valid expression required before `}`".

**Proposed approach.** When `expr_len == 0` (after whitespace trimming), emit `error_at(p, "empty f-string interpolation '{}' — expression required")` instead of skipping.

**Effort.** Small (5 lines).

---

## 4. Type Checker Soundness

### 4a. `fetch` (Return) Rejects Subtype Values (`return-uses-types-equal-not-assignable`)

**Problem.** `check_return` (checker.c:2833) uses `types_equal(&value_type, &c->current_fn_return)`. Every other value-flow site uses the subtype-aware `types_assignable()`: variable init (1090), variable reassign (1256), call args (2279), breed construction (2114/2128). Consequence: `fn make(): Animal: fetch Dog(...)` is rejected even though `fn take(a: Animal)` accepts a `Dog`.

**Why it matters.** Single inheritance is a v1.1 feature. Returning a subtype from a function declared to return a supertype is the most basic use case for polymorphism. The inconsistency is surprising and forces users to add unnecessary casts or wrapper functions.

**Proposed approach.**
1. In `check_return` (checker.c:2833), replace `types_equal(&value_type, &c->current_fn_return)` with `types_assignable(&c->current_fn_return, &value_type, &c->breeds)`.
2. Keep the existing void and poison guards unchanged.
3. Add a test: define `breed Animal:` and `breed Dog extends Animal:`, define `fn make(): Animal: fetch Dog(...)`, assert it type-checks without error.

**Effort.** Small (1 line change; test adds ~20 lines).

**Dependencies.** Fix §4e (`type_name_full` aliasing) first so error messages are correct when the fix surfaces related diagnostics.

### 4b. Field/Index/Push Assignment Rejects Legal Subtype Stores (`member-index-push-assign-block-subtype`)

**Problem.** Member field assignment (checker.c:1217), array index assignment (1157), dict value index assignment (1173), and `array.push` (1375–1376) all use `types_equal`. Breed construction (2114/2128) uses `types_assignable`. Storing a `Dog` into an `Animal`-typed field is rejected, yet the same store during construction is accepted.

**Proposed approach.**
1. At minimum, change field assignment (checker.c:1217) to `types_assignable(&bi->field_types[field_idx], &val_type, &c->breeds)`. This is clearly sound for the same reason construction is sound.
2. For array index assignment and `array.push`: decide a deliberate policy. Covariant mutable array writes are classically unsound for shared references (the "array covariance hole"). Document the decision. If covariance is acceptable in Pepper's single-VM, value-semantics context, use `types_assignable` consistently; otherwise document that array element types are invariant and leave the `types_equal` check with a code comment explaining why.
3. Add tests for the field case; add a comment for the array case explaining the invariance decision.

**Effort.** Small (1–3 line changes; test ~30 lines).

### 4c. Exhaustive `dig` Not Recognized as Returning on All Paths (`all-paths-return-missing-dig`)

**Problem.** `all_paths_return` (checker.c:817–852) has cases for `NODE_RETURN`, `NODE_BLOCK`, `NODE_IF`, and `NODE_EXPRESSION_STMT` but falls through to `return false` for `NODE_DIG`. Because every `dig` is required to have an `else` body (checker.c:2660–2663), a `dig` where the `else` arm and all `bone` arms fetch is exhaustive — yet a function ending in such a `dig` is rejected with "function must return a value on all code paths" (verified). Users must add unreachable trailing code.

**Proposed approach.**
1. Add a `NODE_DIG` case to `all_paths_return` (checker.c:817–852): return true iff `all_paths_return(node->else_body)` AND `all_paths_return(bone_bodies[i])` for all i.
2. Optionally, treat an unconditional `loop good:` (while-true with no `sit`) as always returning.
3. Add a test: function whose sole body is `dig x: bone 1: fetch 1 else: fetch 0` should type-check without error.

**Effort.** Small (~15 lines).

### 4d. `==` on dict/set/tuple Ignores Element Types (`equality-ignores-compound-element-types`)

**Problem.** `check_binary` equality branch (checker.c:1015–1018) accepts any two operands whose kind matches and is `DICT`/`SET`/`TUPLE`/`MATRIX`, without comparing element/key/value types. `dict[int,str] == dict[str,int]` passes the checker. `[int] == [str]` is (correctly) rejected because arrays are not in the allow-list.

**Proposed approach.**
1. For the `DICT`/`SET`/`TUPLE` structural-equality branch, require `types_equal(&left_type, &right_type)` instead of only comparing `.kind`. This already recurses into element/key/value types.
2. Decide separately whether `MATRIX == MATRIX` should be shape-agnostic or element-type-aware.
3. Add tests: `dict[int,str] == dict[str,int]` should error; `set[int] == set[str]` should error; `set[int] == set[int]` should be allowed.

**Effort.** Small (~10 lines).

### 4e. `type_name_full` Static Buffer Aliases Two Compound Types in One Error (`type-name-full-static-buffer-aliasing`)

**Problem.** `type_name_full` (checker.c:131–148) uses a single function-local `static StringBuffer buf`, reset on each call, returning a pointer into it. ~9 call sites pass two `type_name_full()` results to a single `type_error()` / `vsnprintf` (checker.c:1092, 1258, 3042, 3085, 3092, 3101, 3106, 3154, 3163). C evaluates both calls before `vsnprintf`, but both return the same pointer — the second call's content. Result: "expected `[str]`, got `[str]`" for array-vs-array mismatches.

**Why it matters.** This affects every type error involving two compound types (arrays, dicts, breeds), which are exactly the types users most need diagnostic help with.

**Proposed approach.**
1. Use a small ring of 4 static buffers rotated per call: `static StringBuffer bufs[4]; static int next = 0; StringBuffer* buf = &bufs[next++ % 4];`. Each call gets a distinct buffer, so two calls in one expression yield distinct pointers.
2. Better long-term: add a `type_name_into(PepperType t, char* buf, size_t len)` API that callers use with separate stack buffers.
3. Audit all ~9 double-call sites after the fix to confirm they now print correct types.

**Effort.** Small (~20 lines).

### 4f. Dead `bone is T` Type Patterns Not Checked (`dig-type-pattern-no-static-deadness-check`)

**Problem.** `check_dig` `BONE_TYPE` (checker.c:2533–2557) validates the type name exists and binds it but never checks compatibility with the subject's static type. `dig x` where `x: int` with `bone is str as y:` is accepted; the arm is silently dead at runtime (confirmed). Unlike `BONE_VALUE`, which checks value/subject type compatibility (2468–2474), `BONE_TYPE` has no such guard.

**Proposed approach.**
1. When the subject's static type is a primitive (`int`, `float`, `str`, `bool`), require the pattern type to match; otherwise emit "unreachable `bone is T` — subject is always `S`".
2. For breed subjects, check that the pattern type is a subtype (or supertype) of the subject; otherwise warn.
3. Scope to a warning rather than an error to avoid breaking code that is currently accepted.

**Effort.** Small (~20 lines).

---

## 5. Core Language Features

### 5a. No Error Handling Mechanism (`no-error-handling`)

**Problem.** Every runtime failure calls `runtime_error()` and returns `INTERPRET_RUNTIME_ERROR`, terminating the program. Native stdlib functions that fail return silent sentinels (`read_file` returns `""` on missing file; `str.to_int` returns 0 on invalid input). There is no `Result` type, no `Option` type, no `try`/`catch`, and no way for user code to detect or recover from a failure.

**Why it matters.** Every non-trivial Pepper program that does I/O, parses user input, or uses dict.get by index has no safe error path. This is the single highest-impact language gap for writing real programs.

**Proposed approach (phased).**

*Phase A — Minimum viable Result type (v1.3 candidate):*
1. Add `VAL_RESULT` to `value.h` (or implement as a two-field breed with a bool + value).
2. Add built-in `ok(value)` and `err(message)` constructors and a `VAL_RESULT` check.
3. Add `bone ok as v:` and `bone err as msg:` arms to the existing `dig`/`bone` pattern-matching system.
4. Change stdlib functions that currently return sentinels (`read_file`, `write_file`, `to_int`) to return `Result[T]`.
5. Add `OP_RESULT_OK` and `OP_RESULT_ERR` opcodes in the VM.

*Phase B — Optional/nullable type (v1.4 candidate):*
6. Add `?Type` syntax for optional values (nullable variant of any type).
7. Add `none` keyword (`VAL_NONE`), `some(v)` constructor.
8. Add `bone none:` / `bone some as v:` pattern-match arms.

**Effort.** Large (requires changes across checker, compiler, VM, and stdlib).

**Dependencies/Risks.** Depends on anonymous fn expressions (§5b) being useful, and on enum/variant types (§5c) potentially subsuming this. If enums land first, `Result[T]` can be a standard enum. Risk: changing existing stdlib return types (from sentinels to `Result`) is a breaking change for any existing code relying on the sentinel behavior.

---

### 5b. No Anonymous Function Expressions (`no-lambda-expressions`)

**Problem.** `fn` is only a declaration statement; there is no `fn` prefix rule in the Pratt table (parser.c:851–909). `let f: fn(int): int = fn(x: int): int: fetch x * 2` fails with "expected expression" at the `fn` keyword. `arr.map(fn(x): x*2)` is syntactically impossible.

**Why it matters.** Higher-order programming requires a named intermediate definition. The `TYPE_FUNCTION` type annotation already exists in the type system. The checker and VM already handle closures fully. Adding anonymous fn expressions is the missing piece.

**Proposed approach.**
1. Add a `fn_expr` prefix rule for `TOKEN_FN` to the Pratt table (parser.c:851–909).
2. The rule calls a modified `parse_fn` that accepts `NULL` as the name (check existing `ObjFunction.name` is already nullable).
3. The compiler already handles nested named `fn` defs as closures; anonymous ones are identical with `name = NULL`.
4. No type-checker changes needed: `TYPE_FUNCTION` for type annotations is already in place.
5. Add tests: `let f: fn(int): int = fn(x: int): int: fetch x * 2`, then `bark(f(5))` → `10`.

**Effort.** Small (~40 lines in parser.c and compiler.c; test ~20 lines).

**Dependencies.** Blocks or substantially improves §5e (map/filter/reduce).

---

### 5c. No Explicit int-to-float Conversion (`no-int-to-float-coercion`)

**Problem.** `let x: float = 1` is a type error; `bark(1 + 0.5)` is a type error. There is no `as float` cast and no `float(x)` conversion function. PROJECT.md notes this is intentional ("must write `5.0`"), but an explicit opt-in cast is distinct from implicit coercion and consistent with the design philosophy.

**Why it matters.** Writing any algorithm involving both integer indices and float math requires manually suffixing every integer literal with `.0` and provides no safe path for converting a runtime integer to float.

**Proposed approach.**
1. Add an `as` cast expression to the grammar: `expr as type_name`. This is an explicit, user-visible conversion.
2. For `int as float`, emit a new `OP_INT_TO_FLOAT` opcode (a single `AS_FLOAT((double)AS_INT(val))` in the VM).
3. For `float as int`, emit `OP_FLOAT_TO_INT` (with truncation-toward-zero semantics, documented).
4. The type checker validates that the source and target types have a defined conversion; unknown pairs are a type error.
5. Update the language reference once it exists.

**Effort.** Small (~60 lines across lexer token, parser rule, checker, compiler, VM).

**Dependencies/Risks.** PROJECT.md lists "implicit type conversions" as out of scope; this proposal is explicit (the user must write `as float`), so it does not violate that constraint. The risk is scope creep if other `as` conversions are requested (str as int, etc.).

---

### 5d. No Enum / Sum Types (`no-enums-sum-types`)

**Problem.** There is no `enum` keyword. The only way to model a tagged union is through single inheritance with `dig`/`bone` type-pattern matching, which requires a separate `breed` definition per variant and has no exhaustiveness enforcement for a closed set.

**Why it matters.** Enums are needed for: error types (linking to §5a), state machines, HTTP status codes, AST node kinds, and any domain with a known finite set of values. The `dig`/`bone` machinery is already present and a natural fit.

**Proposed approach (two phases).**

*Phase A — Simple constant enums (v1.3 candidate):*
1. Add `TOKEN_ENUM` to `token.h`.
2. Parse `enum Color: Red Green Blue` into a `NODE_ENUM` AST node.
3. In the checker, register each variant as a constant with a new `TYPE_ENUM` kind and an integer backing value.
4. Allow enum values in `bone` arms with exhaustiveness checking (the checker knows the full variant set).
5. Add `OP_ENUM_CONST` or reuse `OP_CONSTANT`.

*Phase B — Payload enums / variant types (v1.4 candidate):*
6. `enum Shape: Circle(radius: float) | Rect(w: float, h: float)`.
7. Unify with the `Result[T]` and `Option[T]` design from §5a.

**Effort.** Medium (Phase A: ~300 lines across lexer, parser, checker, compiler, VM).

**Dependencies/Risks.** PROJECT.md lists "exhaustive pattern matching" as v2+. Phase A enums with exhaustiveness are a narrower, more tractable form — they only enforce exhaustiveness over a known closed set, not over arbitrary type hierarchies. Recommend pursuing Phase A in v1.3 while keeping Phase B as v2+.

---

### 5e. No Collection Iteration Methods (`no-map-filter-reduce`)

**Problem.** Array method dispatch (vm.c:275–358) provides only `push`, `pop`, `join`, `length`, and `elements`. There is no `sort`, `map`, `filter`, `reduce`, `any`, `all`, or `sum`. Every collection transform requires explicit loop boilerplate.

**Proposed approach (two phases).**

*Phase A — Sort (v1.3 candidate, independent of anonymous fn):*
1. Add `arr.sort()` (in-place) and `arr.sorted()` (returns a new sorted array) as VM-level array methods using `qsort`.
2. The comparison function dispatches based on element type (`TYPE_INT`, `TYPE_FLOAT`, `TYPE_STR`).
3. Register `vm->str_sort = copy_string("sort", 4)` in `vm_init()`.

*Phase B — Functional methods (v1.3 candidate, depends on §5b anonymous fn):*
4. Add `arr.map(f: fn(T): U): [U]`, `arr.filter(f: fn(T): bool): [T]`, `arr.reduce(f: fn(T,T): T, init: T): T`, `arr.any(f: fn(T): bool): bool`, `arr.all(f: fn(T): bool): bool`.
5. These use `OP_INVOKE` with function values from the stack — no new opcodes needed.

**Effort.** Medium for Phase A (sort alone: ~80 lines); Medium for Phase B (functional methods: ~200 lines per method).

**Dependencies.** Phase B requires §5b (anonymous fn expressions) to be maximally useful.

---

### 5f. No Nullable / Optional Types (`no-nullability`)

**Problem.** There is no `null`/`nil`/`None` value and no `Option`/`Maybe` type. Dict missing-key access raises a runtime abort. There is no way to represent "this function might not return a value" or "this lookup might fail."

**Proposed approach.** Implement as part of §5c (Result type) or §5d (enums):
- `Option[T]` as a standard enum: `enum Option[T]: None | Some(T)`.
- Or: add a built-in `?Type` optional-type syntax as sugar for a nullable wrapper.
- Short-term (no language changes): add `dict.get_or(key, default)` to return a default instead of aborting on missing key. This is a one-line native function change and unblocks the most common null-check pattern.

**Effort.** Medium (if tied to §5d enums); Small for the `get_or` stopgap.

---

## 6. Operator and Syntax Gaps

### 6a. No Operator Overloading for Breed Types (`no-operator-overloading`)

**Problem.** Breed instances cannot define operators. The checker's binary operator rules (checker.c:962–1066) never handle `TYPE_BREED`. `breeds.poodle` works around this by naming methods `add()` and calling `a.add(b)` explicitly.

**Proposed approach.**
1. Designate a small set of special trick names: `__add__`, `__sub__`, `__mul__`, `__eq__`, `__lt__`, `__str__`.
2. In `check_binary`, when both operands are `TYPE_BREED` and the operator is `+`/`-`/`*`/`==`/`<`, look up the corresponding special trick on the left operand's breed.
3. In the VM, when `OP_ADD` etc. encounter `OBJ_INSTANCE` operands, attempt an `OP_INVOKE` of the special method.
4. Add `trick __str__(): str` for `bark()` and f-string interpolation.

**Effort.** Medium (~150 lines).

**Dependencies/Risks.** PROJECT.md lists "implicit type conversions" as out of scope; operator dispatch to explicit methods is not implicit conversion. Risk: `__str__` for auto-display in the REPL conflicts with the current `value_to_string` path.

---

### 6b. No Bitwise Operators (`no-bitwise-operators`)

**Problem.** `&`, `|`, `^`, `~`, `<<`, `>>` are absent from `token.h` (confirmed) and from `opcode.h`. Bitmask constants, bitfield manipulation, flag operations, and custom hash functions are all inexpressible.

**Proposed approach.**
1. Add `TOKEN_AMP` (`&`), `TOKEN_PIPE` (`|`), `TOKEN_CARET` (`^`), `TOKEN_TILDE` (`~`), `TOKEN_LSHIFT` (`<<`), `TOKEN_RSHIFT` (`>>`) to `token.h` and the lexer.
2. Add `OP_BIT_AND`, `OP_BIT_OR`, `OP_BIT_XOR`, `OP_BIT_NOT`, `OP_LSHIFT`, `OP_RSHIFT` to `opcode.h`.
3. Add Pratt parse rules: `&`/`|`/`^` between comparison and logical precedence; `<<`/`>>` above comparison; `~` as a prefix unary.
4. In the type checker, allow these operators on `int` operands only, returning `int`.
5. Implement VM handlers: straightforward 64-bit integer operations.
6. Note: `|` conflicts with potential `bone 1 | 2:` multi-value syntax — check parser context before tokenizing.

**Effort.** Medium (~200 lines across lexer, parser, checker, compiler, VM).

---

## 7. Minor Correctness and Usability Issues

### 7a. Float Output Indistinguishable from Int (`float-formatting-loss`)

**Problem.** Both `bark()` and f-string interpolation use `%g` format (value.c:72, value.c:170). `bark(3.0)` prints `3`; `bark(f"value is {x}")` where `x: float = 3.0` prints `value is 3`. This makes it impossible to distinguish int from float in output.

**Proposed approach.** After `snprintf(..., "%g", AS_FLOAT(value))`, scan the result for `.` or `e`; if neither is present, append `.0`. This preserves compact formatting for `3.14`, `3.14e10` while making `3.0` unambiguous.

**Effort.** Small (~10 lines in value.c:72 and value.c:170).

### 7b. Scientific Notation Float Literals Missing (`no-exponent-float-notation`)

**Problem.** `scan_number` (lexer.c:306–318) handles an optional `.` and digits but no `e`/`E` exponent. `1e10` lexes as integer `1` followed by identifier `e10`. `strtod` in the compiler already parses exponents — only the lexer needs updating.

**Proposed approach.** After scanning the optional fractional part, if `peek()` is `'e'` or `'E'`, consume it, an optional `+`/`-`, and require ≥1 digit; mark the token `TOKEN_FLOAT_LITERAL`.

**Effort.** Small (~20 lines in lexer.c).

### 7c. Float as Dict/Set Key — NaN Hazard (`float-hashable-dict-set-key`)

**Problem.** `is_hashable_type_full` (checker.c:539–555) returns true for `TYPE_FLOAT`. `dict[float, V]`, `set[float]`, and float-containing tuple keys are all permitted. `NaN` keys are unrecoverable (`NaN != NaN` means no `has()`/`get()` can retrieve them). This is a design decision rather than a crash.

**Proposed approach.** Either (a) drop `TYPE_FLOAT` from `is_hashable_type_full` and emit a clear type error, or (b) keep it but add a runtime check in the hash/equality path that raises a clean "cannot use NaN as a dict/set key" error. Document the decision in a comment at checker.c:541.

**Effort.** Small.

---

## 8. Generics (Long-Term)

### 8a. No User-Defined Generic Functions or Types (`no-user-generics`)

**Problem.** Only built-in collection types (`[T]`, `dict[K,V]`, `set[T]`) are parameterized. Users cannot write `fn sort[T: Comparable](arr: [T]): [T]` or `breed Pair[A, B]: first: A second: B`. `PepperTypeKind` has no `TYPE_VAR` / `TYPE_PARAM` node (checker.h:10–24). Every utility function must be duplicated per concrete type.

**Note.** PROJECT.md defers "full type inference" to v2+, but user generics are distinct from inference. Monomorphization (as in Rust/C++) does not require type inference. However, this is large scope and should follow the other features above.

**Proposed approach (sketch for v1.4+).**
1. Add `TYPE_PARAM` to `PepperTypeKind` and a `TypeParam` struct with a name and optional bound.
2. Add generic parameter syntax to `fn` declarations: `fn id[T](x: T): T`.
3. At call sites, the type checker infers `T` from the argument type (limited, call-site-only inference — not full Hindley-Milner).
4. The compiler monomorphizes each distinct instantiation.

**Effort.** Large. Recommend deferring to v1.4 or v2.0.

---

## Suggested Sequencing

### v1.2 Completion (before v1.2 ships)

The following fixes are small, high-impact, and directly support the v1.2 "REPL Completeness" milestone:

1. `stdlib-type-sig-math-polymorphic` — Fix `abs`/`min`/`max`/`clamp` int overloads in checker.c. (Small)
2. `stdlib-type-sig-floor-ceil-return` — Fix `floor`/`ceil` return type. (Small)
3. `stdlib-io-write-return-type-mismatch` — Fix `write_file`/`write`/`close` return types. (Small)
4. `stdlib-file-mode-no-type-checking` — Remove REPL-only gate; apply stdlib sigs in file mode. (Small, depends on 1–3)
5. `type-name-full-static-buffer-aliasing` — Fix static buffer; correct compound-type error messages. (Small)
6. `all-paths-return-missing-dig` — Add `NODE_DIG` case to `all_paths_return`. (Small)
7. `fstring-double-close-brace-not-unescaped` — Fix `}}` collapse. (Small)
8. `fstring-empty-interpolation-silent` — Emit error for `{}`. (Small)

### v1.3 — Numeric and Type Checker Correctness

Focus: eliminate silent-wrong-value bugs and make the type checker consistent.

9. `binary-literal-evaluates-to-zero` + `leading-zero-literal-parsed-as-octal` + `int-literal-overflow-saturates-silently` — Single changeset: `parse_int_literal` helper. (Small)
10. `return-uses-types-equal-not-assignable` — Fix `fetch` subtype check. (Small)
11. `member-index-push-assign-block-subtype` — Fix field assignment subtype check. (Small)
12. `equality-ignores-compound-element-types` — Fix `==` on compound types. (Small)
13. `no-int-to-float-coercion` — Add `as float` / `as int` cast expression. (Small)
14. `no-lambda-expressions` — Add anonymous `fn` expressions. (Small)
15. `fstring-subparser-swallows-errors` — Propagate f-string sub-parser errors. (Medium)
16. `no-exponent-float-notation` — Add `e`/`E` exponent scanning. (Small)
17. `float-formatting-loss` — Append `.0` to whole-number float output. (Small)
18. `dig-type-pattern-no-static-deadness-check` — Warn on dead `bone is T` patterns. (Small)

### v1.4 — Expressiveness

Focus: unblock real programs by adding sum types and error handling.

19. `no-enums-sum-types` — Phase A: constant enums with `dig`/`bone` exhaustiveness. (Medium)
20. `no-error-handling` — `Result[T]` type using Phase A enums; update stdlib. (Large)
21. `no-nullability` — `Option[T]` as a standard enum; or `?Type` sugar. (Medium, after 19–20)
22. `no-map-filter-reduce` — Sort (independent); map/filter/reduce (after 14 anonymous fn). (Medium)
23. `no-operator-overloading` — `__add__`, `__eq__`, `__str__` special tricks on breeds. (Medium)

### v2.0 — Advanced Features

24. `no-bitwise-operators` — `&`, `|`, `^`, `~`, `<<`, `>>`. (Medium)
25. `no-user-generics` — Bounded type parameters with monomorphization. (Large)
26. `float-hashable-dict-set-key` — Decide policy; document or reject. (Small, any time)

---

*Generated 2026-06-04. All findings are code-confirmed from source inspection against the foamy-hopping-bentley worktree (commit fdaa0a8). Effort estimates assume a single developer familiar with the codebase.*
