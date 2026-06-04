# Pepper — Comprehensive Analysis & Improvement Plan

*Executive summary of a multi-agent audit of the Pepper language (lexer → parser → type checker → bytecode compiler → stack VM, ~20K LOC C, v1.2).*

This folder contains a full assessment of the Pepper language across six dimensions: correctness, language design, standard library, documentation, tooling/ecosystem, and testing. It was produced by an 11-specialist parallel read of the actual source, followed by an adversarial verification pass over every claimed bug, then synthesis into the prioritized plan documents listed below.

---

## Health snapshot (ground truth)

Pepper is a **genuinely solid implementation**, not a toy:

- ✅ Builds **warning-clean** under `-Werror -Wall -Wextra -Wpedantic`.
- ✅ **17/17** ctest executables pass, and **every example program runs**, in a sanitizer-free Release build.
- ✅ The v1.2 REPL work is real: cross-input persistence, type checking, and per-statement error rollback all verified working interactively.
- ⚠️ **Dynamic sanitizer coverage is currently unavailable.** The only sanitized config (Debug + ASan/UBSan) **deadlocks at startup** inside AppleClang 17's ASan runtime vs the macOS 15 dyld cache — *before `main()` runs*. This is an **environmental** incompatibility, **not a Pepper bug** (identical sources run perfectly in Release). But it means a whole class of memory/UB defects currently ships **undetected on the dev host**.
- ❌ **Zero user-facing documentation.** No README, no language reference, no stdlib docs. A GitHub visitor sees a blank landing page.

## Findings at a glance

| Area | Document | Headline |
|---|---|---|
| **Bugs** | [`01-BUGS.md`](01-BUGS.md) | **29 prioritized defects**, incl. 2 silent compiler miscompilations and several one-line crash/hang bugs |
| **Language** | [`02-LANGUAGE-IMPROVEMENTS.md`](02-LANGUAGE-IMPROVEMENTS.md) | 28 items — top gap is **no error-handling mechanism**; also lambdas, enums, int→float |
| **Stdlib** | [`03-STANDARD-LIBRARY.md`](03-STANDARD-LIBRARY.md) | Only 3 modules / ~32 fns; missing `os`, `str.find`, `arr.sort`, map/filter/reduce |
| **Docs** | [`04-DOCUMENTATION.md`](04-DOCUMENTATION.md) | 10 docs to write; **README is the #1 leverage point in the whole project** |
| **Tooling** | [`05-TOOLING-ECOSYSTEM.md`](05-TOOLING-ECOSYSTEM.md) | No `--version`, no install target, no syntax grammar; CI never tests Release |
| **Testing** | [`06-TESTING-QUALITY.md`](06-TESTING-QUALITY.md) | 26 post-v1.0 opcodes untested; no fuzzing, coverage, or golden tests |

**101 total findings.** Of **42 bug claims**, an independent skeptic verified **39 confirmed**, 2 uncertain, **only 1 false-positive** — a high signal-to-noise rate.

---

## The 10 highest-leverage actions (unified across all six plans)

> Ordered by impact ÷ effort. The first six are small and pay off immediately.

1. **Write a `README.md`** (+ link scaffold for the other docs). Zero discoverability today; ~1–2 hrs since content already exists in `.planning/PROJECT.md`. → *Docs P1 / Tooling P0*
2. **Restore dynamic analysis in CI.** Add a **Linux ASan/UBSan job** and a **Release build + ctest lane**, and a `PEPPER_ENABLE_SANITIZERS=OFF` escape hatch so macOS devs can build a runnable Debug. This single change would have *automatically caught* bugs #5 below. → *Testing P0 / Tooling P3*
3. **Stop the two silent miscompilations.** Constant-pool index and collection-literal count are both **truncated to 8 bits** with no check — ordinary programs (a few hundred names, or a 256-element literal) silently corrupt. Ship interim `> UINT8_MAX → error` guards *today*, then the `*_LONG` opcodes. → *Bugs P1/P2*
4. **Fix the silent wrong-value literals in one `emit_literal` rewrite.** `0b1010` evaluates to **0**; `0755` is read as octal; over-range ints saturate silently. One explicit-base parse fixes all three. → *Bugs P3/P6/P23*
5. **Kill the one-line crash/hang bugs.** A breed field written `mut x: int` → **infinite parser loop → multi-GB OOM → crash with no diagnostic**; deep nesting → SIGSEGV; `str.repeat`/`str.replace`/`Matrix.zeros` with large args → SIGSEGV / heap-OOB; `INT64_MIN / -1` → SIGFPE. All small, all reachable from user code. → *Bugs P4/P5/P7/P8/P13/P14*
6. **Repair stdlib type checking.** REPL signatures contradict the runtime (`abs(-5)`, `floor()→int`, `write_file()→bool` all wrongly rejected), and the checker is **entirely bypassed for stdlib in file mode** (the primary path). → *Bugs P12/P22*
7. **Add syntax highlighting + CLI polish.** A `.tmLanguage`/tree-sitter grammar (GitHub renders `.poodle` styled), `--version`, `pepper check`, and a CMake `install()` target. Cheap, high visibility. → *Tooling P1/P2/P4/P8*
8. **Backfill the test gaps.** Direct VM tests for the 26 untested opcodes, script-mode tests for dict/set/tuple/matrix, golden-output tests over `examples/`, a per-test CTest **timeout** (so a hang doesn't stall CI for 6 hrs), and lexer/parser fuzz harnesses. → *Testing P1/P2/P3*
9. **Grow the standard library.** `str.find`, `arr.sort`, `map`/`filter`/`reduce`/`sum`/`any`/`all`, and an `os` module (argv, env, `exit`) — the difference between "demo language" and "can write a CLI tool". → *Stdlib P2*
10. **Plan the big language features.** Error handling (`Result`/`Option` or a `try`/dog-themed equivalent) is the **single biggest expressiveness gap**; then anonymous functions/lambdas, `int→float` coercion, and enums/sum types. → *Language 17/18/19/20*

---

## Cross-cutting themes

- **"Silent" is the dominant failure mode.** The most dangerous bugs don't crash — they produce wrong values or wrong bytecode with **exit 0 and no diagnostic** (8-bit truncations, `0b`→0, octal, stdlib bypass). These erode trust in a language whose selling point is *static safety + friendly errors*. Prioritize them over the louder crashes.
- **The missing sanitizer lane is a force-multiplier.** At least five confirmed bugs (signed-overflow UB, heap-OOB, refcount over-release) are exactly what ASan/UBSan flag for free. Fixing CI (#2) makes the whole correctness class self-policing going forward.
- **Two `emit_literal`/f-string clusters dominate the small-fix list.** Many separate findings collapse into ~3 edits (the integer-literal rewrite; the f-string `fstring()` pass covering swallowed errors + `}}` + empty `{}`).
- **Type-checker subtyping is inconsistent.** Construction uses `types_assignable` but `return`, field-assign, and index-assign use `types_equal`, so legal subtype flows are rejected — and the error messages are themselves corrupted by a shared static buffer in `type_name_full()`.
- **The implementation is far ahead of its presentation.** A capable, well-tested compiler sits behind a blank GitHub page. The cheapest wins (README, grammar, `--version`, CHANGELOG) have nothing to do with the compiler and the highest visibility.

---

## Suggested overall sequencing

A unified roadmap weaving the six plans together. Each "wave" is independently shippable.

**Wave 0 — Make defects visible (days).**
Linux ASan/UBSan CI + Release ctest lane + per-test timeout + `PEPPER_ENABLE_SANITIZERS` opt-out (Testing P0, Tooling P3/P13). Do this *first* so every subsequent fix is verified under sanitizers.

**Wave 1 — Stop the silent-correctness bleeding (days).**
The `emit_literal` rewrite (Bugs P3/P6/P23); divide/modulo + matrix + str overflow guards (P4/P5/P7/P14); the breed-field forward-progress one-liner (P13); interim compiler hard-guards for P1/P2/P10/P20/P21. Land targeted regression tests with each.

**Wave 2 — Make the project legible (days, parallel to Wave 1).**
README, CHANGELOG, KEYWORDS cheat-sheet, examples index (Docs P1/P4/P7/P8); `--version`, `pepper check`, REPL `:help`/`:reset`, syntax grammar (Tooling P1/P2/P8/P9). Pure content/CLI — no compiler risk, so it can run alongside the bug work.

**Wave 3 — Correctness depth & REPL parity (1–2 weeks).**
Full `*_LONG`-opcode implementation for P1/P2; parser recursion limit + the f-string cluster (P8/P9/P24/P29); stdlib type-sig corrections then file-mode enforcement (P12→P22); subtyping fixes + `type_name_full` reentrancy (P11/P17/P18/P19); inherited-method registration refactor (P16); the array retain/release rework under ASan (P15).

**Wave 4 — Expressiveness & library (weeks).**
`int→float` coercion and lambdas (small, high value); `str.find`/`arr.sort`/functional collection methods/`os` module; LANGUAGE_REFERENCE.md + STDLIB.md (now that semantics are settled). Then the large features behind a design doc: **error handling**, enums/sum types, user generics.

**Wave 5 — Ecosystem maturity (ongoing).**
Release/distribution pipeline (CPack, GitHub Releases, install script), `pepper fmt`, coverage in CI, fuzzing in CI, performance-regression budget, persistent REPL history, eventual LSP.

---

## Methodology & caveats

- **Produced by:** an 11-dimension parallel source read → adversarial per-bug verification (each claim re-checked against the cited `file:line`) → 6-document synthesis. 26 agents, ~1,060 tool calls.
- **Verification:** 39/42 bug claims confirmed against real code; 1 false-positive excluded; 2 marked uncertain and called out as such in `01-BUGS.md` (notably an unreproduced "large-input parser crash" — left un-actioned pending ASan on Linux).
- **Key caveat:** all "no crash observed" / "no leak observed" statements are from the **Release** build only — **ASan/UBSan never ran** on this host (see snapshot above). Memory-safety findings (P15, P25) should be confirmed under sanitizers on Linux CI before/while fixing.
- **Scope honesty:** recommendations respect Pepper's stated *Out of Scope* list (no full type inference, no GC, no concurrency, etc.); where a deferred item is high-value (e.g. error handling), it's surfaced and explicitly marked.

*See the six companion documents in this folder for the detailed, file:line-referenced plans.*
