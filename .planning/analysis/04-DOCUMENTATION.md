# Documentation Plan

The Pepper repository ships a working v1.1 language implementation (~28 K LOC, 17/17 tests passing in Release) with **zero user-facing documentation**. The repository root contains only `CMakeLists.txt`, `examples/`, `src/`, and `tests/` — no README, no language reference, no stdlib guide, no REPL guide, and no changelog. The only written material that resembles documentation lives in `.planning/` (internal project-management files not surfaced to visitors) and in code comments. The 28 `.poodle` example files are an unlabeled pile with no index. Given that Pepper is a fully working language with a distinctive dog-themed syntax, this is the highest-leverage improvement area: a first-time visitor to the GitHub page currently sees an empty landing page and has no path forward.

---

## Prioritized Summary Table

| Priority | Item | Severity / Impact | Effort |
|----------|------|-------------------|--------|
| P1 | README.md at repo root | Critical — zero GitHub discoverability | Small |
| P2 | LANGUAGE_REFERENCE.md | Critical — no discoverable spec for any feature | Large |
| P3 | STDLIB.md | High — 40+ functions completely undocumented | Medium |
| P4 | CHANGELOG.md | High — v1.0/v1.1/v1.2 milestones invisible to users | Small |
| P5 | REPL.md | High — interactive mode is invisible; v1.2 features undiscoverable | Small |
| P6 | CONTRIBUTING.md + build guide | Medium — contributor path is invisible | Small |
| P7 | examples/README.md | Medium — 28 files with no index or annotation | Small |
| P8 | KEYWORDS.md (cheat sheet) | Medium — most distinctive feature undocumented | Small |
| P9 | docs/ARCHITECTURE.md | Medium — rich internal material inaccessible to contributors | Medium |
| P10 | CI caveat note in ci.yml | Low — ASan deadlock on macOS 15 undocumented | Small |

---

## P1 — README.md at Repository Root

**Problem**

The repository root contains no README of any kind. `find . -maxdepth 1 -type f -name "*.md"` returns nothing. Every GitHub visitor sees a blank landing page — no project name context, no "what is this", no install path, no hello-world snippet.

**Why it matters**

This is the single highest-impact gap. Every downstream item (language reference, stdlib docs, REPL guide) is downstream of a README that links to them. Without a README, the project is effectively invisible on GitHub regardless of the quality of the implementation beneath.

**Proposed approach**

1. Create `README.md` at the repo root.
2. **Section 1 — Elevator pitch** (~3 sentences): repurpose the opening paragraph from `.planning/PROJECT.md` lines 3–5. Emphasize: statically typed, compiled, dog-themed keywords, Python-like indentation, custom bytecode VM.
3. **Section 2 — Quickstart hello world**: show `examples/hello.poodle` inline (`bark("Hello, world!")`), then the three build commands: `cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build && build/pepper examples/hello.poodle`.
4. **Section 3 — Keyword cheat sheet table**: copy the table from `.planning/PROJECT.md` lines 64–79 verbatim (`bark`, `fetch`, `sniff`, `esniff`, `loop`, `breed`, `trick`, `paw`, `retrieve`, `sit`, `stay`, `good`, `bad`, `dig`, `bone`, `fn`, `let`, `mut`).
5. **Section 4 — REPL**: one paragraph: run `build/pepper` with no args to enter the interactive REPL. Show two input/output examples.
6. **Section 5 — FizzBuzz snippet**: show the 14-line `fizzbuzz.poodle` inline — this is the standard "non-trivial but readable" language showcase.
7. **Section 6 — Links table**: placeholders for `LANGUAGE_REFERENCE.md`, `STDLIB.md`, `REPL.md`, `CONTRIBUTING.md`, `CHANGELOG.md` — can be marked "(coming soon)" initially.
8. **Section 7 — Status badge** (optional): a GitHub Actions build badge once the CI badge URL is known.

**Effort:** Small (1–2 hours; all content already exists in `.planning/PROJECT.md` and examples/).

**Dependencies / Risks:** None. This is a pure content file with no code changes. The only risk is that build instructions may diverge from `ci.yml` if the build process changes — keep the build commands identical to `ci.yml:44–57`.

**File references:**
- `.planning/PROJECT.md:3–5` (elevator pitch)
- `.planning/PROJECT.md:64–79` (keyword table)
- `examples/hello.poodle`, `examples/fizzbuzz.poodle` (code snippets)
- `.github/workflows/ci.yml:44–57` (authoritative build commands)

---

## P2 — LANGUAGE_REFERENCE.md

**Problem**

There is no grammar document, no language specification, and no reference for any language feature. A user who wants to know how `loop` works with ranges vs while-style, how `dig/bone` pattern matching is structured, how `breed` fields and `trick` methods compose, or what the type rules are for `[T]` arrays, `dict[K,V]`, `set[T]`, tuples, and matrices has zero written documentation. The only discoverable material is buried in `.planning/PROJECT.md` (a project-management file) and `src/parser/parser.c` (~2000 lines of C).

**Why it matters**

Without a language reference, writing any non-trivial Pepper program requires reading the type checker source (`src/checker/checker.c`, ~4000 lines) or reverse-engineering the examples. Adoption is essentially impossible for anyone not already familiar with the internals.

**Proposed approach**

Create `LANGUAGE_REFERENCE.md` (or `docs/reference.md`) with the following sections. Raw material for each section already exists in the sources cited.

1. **Lexical structure** — comment syntax (`#`), identifiers, integer/float/string/bool literals, f-strings (`f"...{expr}..."`), range syntax (`1..n`), operator table. Source: `src/lexer/lexer.c`, `src/lexer/token.h`.
2. **Types** — `int`, `float`, `str`, `bool`; `[T]` typed arrays; `dict[K,V]`; `set[T]`; tuples (immutable heterogeneous: `(int, str, bool)`); matrices (`Matrix`); `breed` types; function types (`fn(T): R`). Note the static typing rule — all types must be explicit at declaration. Source: `src/checker/checker.h:10–24`.
3. **Bindings and assignment** — `let` (immutable), `mut` (mutable), augmented assignment. Source: `src/parser/parser.c:1064–1083`.
4. **Expressions** — arithmetic (`+`, `-`, `*`, `/`, `%`), comparison (`==`, `!=`, `<`, `>`, `<=`, `>=`), logical (`and`, `or`, `not`), string concatenation, collection indexing, f-string interpolation. Source: `src/parser/parser.c:851–909` (Pratt rules).
5. **Statements** — `bark(expr)` (print), `fetch expr` (return), `sit` (break), `stay` (continue).
6. **Control flow** — `sniff`/`esniff`/`else` (if/elif/else); `loop i in start..end:` (range loop); `loop condition:` (while loop). Source: `src/compiler/compiler.c` emit_if, emit_loop sections.
7. **Functions** — `fn name(param: Type, ...): ReturnType:` syntax; default parameters (trailing only); named arguments at call sites; closures (inner `fn` captures outer variables); first-class function values (`fn(T): R` type annotations). Source: `src/parser/parser.c:1308–1407`.
8. **Breeds (classes/structs)** — `breed Name:` declaration; field declarations; `trick method_name(paw, ...):` syntax; `paw` (self-reference); single inheritance via `breed Child(Parent):`; `override` qualifier; `super.method()` calls. Source: `src/checker/checker.c:3339–3376`, `src/parser/parser.c:1520–1600`.
9. **Pattern matching** — `dig expr:` with `bone value:`, `bone is Type as binding:`, `bone _:` (wildcard), `bone value when condition:` (guard), `else:` (required fallthrough). Exhaustiveness note (else arm required). Source: `src/checker/checker.c:2533–2621`.
10. **Collections reference** — per-type subsections listing construction syntax, indexing, and all built-in methods. Can be a forward-reference to `STDLIB.md` for the method details.
11. **Modules** — `retrieve module_name` or `retrieve func from "module"` syntax; available stdlib modules (`math`, `str`, `io`). Source: `src/checker/checker.c:3727–3841`.
12. **REPL semantics** — expression auto-display (`=> value`), persistent cross-input state, multiline input (trailing colon), tab completion, error recovery (Phase 17 v1.2). Forward-reference to `REPL.md`.
13. **Formal grammar (EBNF)** — can be mechanically derived from `src/parser/parser.c` and `src/parser/ast.h`. Put in a collapsible section or a separate `GRAMMAR.md` if the reference becomes unwieldy.

**Effort:** Large (4–8 hours). All content comes from source files; this is an editing/writing task, not a research task.

**Dependencies / Risks:** The grammar section is the most effort-intensive but also the most valuable for future tooling (syntax highlighter, tree-sitter grammar). Should be done in the same pass as or shortly after `README.md`. Risk: grammar drift as v1.2 Phases 18–19 add multi-line REPL input — write the reference after Phase 19 ships, or mark the in-progress sections as "(v1.2 pending)".

**File references:**
- `src/lexer/token.h:44–95` (token enum — full keyword set)
- `src/parser/parser.c:851–909` (Pratt rules table)
- `src/checker/checker.h:10–24` (PepperTypeKind enum)
- `src/parser/ast.h` (AST node types)
- `.planning/PROJECT.md:64–79, 88–105` (keyword table + FizzBuzz example)

---

## P3 — STDLIB.md

**Problem**

The three standard library modules (math, str, io) and all built-in collection methods are entirely undocumented. The math module has 12 functions plus constants `PI` and `E`. The str module has 13 functions. The io module has 7 functions. The VM also exposes built-in methods on every collection type: arrays (push, pop, join, length, contains, slice, split), dicts (has, get, remove, keys, values, elements, merge), sets (add, remove, has, union, intersect, diff), and matrices (rows, cols, transpose, dot, trace, determinant, set). Function names and signatures are only discoverable by reading `src/stdlib/` and `src/vm/vm.c`.

**Why it matters**

Every Pepper user who wants to do I/O, string manipulation, or math must either memorize function names or grep source code. This is a friction point that blocks any non-trivial program.

**Proposed approach**

Create `STDLIB.md` (or `docs/stdlib.md`) with the following sections:

1. **Built-in functions** (available without `retrieve`): `bark(expr)`, `input(prompt: str): str`, type-conversion helpers if any.
2. **Math module** (`retrieve math` or `retrieve func from "math"`): one entry per function formatted as:
   ```
   ### abs(x: int | float) -> int | float
   Returns the absolute value of x.
   Example: abs(-5) -> 5
   ```
   Functions: `abs`, `min`, `max`, `clamp`, `pow`, `sqrt`, `floor`, `ceil`, `sin`, `cos`, `tan`, `random`. Constants: `math.PI`, `math.E`. Note the known REPL-mode type-signature bug (finding `stdlib-type-sig-math-polymorphic`): `abs(-5)` on an `int` is incorrectly rejected in REPL mode; use `abs(-5.0)` as a workaround until fixed.
3. **Str module** (`retrieve str from "str"` etc.): same format. Functions: `trim`, `upper`, `lower`, `contains`, `starts_with`, `ends_with`, `replace`, `repeat`, `to_int`, `to_float`, `is_numeric`, `pad_left`, `pad_right`. Note `floor`/`ceil` return-type REPL caveat (finding `stdlib-type-sig-floor-ceil-return`).
4. **IO module** (`retrieve io from "io"` etc.): Functions: `read_file`, `write_file`, `open`, `read`, `write`, `close`, `read_line`. **Important caveat box**: "The IO module uses a static 64-handle table. Always call `close()` when done; handles are not automatically reclaimed. Handles are process-global and shared across all imports." (PROJECT.md known debt + finding `io-handle-table-leak-on-error-and-session`).
5. **Built-in array methods**: `push`, `pop`, `join`, `length`, `contains`, `slice`, `split`. Each with signature and one-line description.
6. **Built-in dict methods**: `has`, `get`, `remove`, `keys`, `values`, `elements`, `merge`.
7. **Built-in set methods**: `add`, `remove`, `has`, `union`, `intersect`, `diff`.
8. **Built-in matrix methods**: `rows`, `cols`, `transpose`, `dot`, `trace`, `determinant`, `set`.
9. **Built-in string methods** (non-module, invoked on string values): `length`, `contains`, `slice`, `split`.

**Effort:** Medium (2–4 hours; parameter types and return types are read directly from native function bodies in `src/stdlib/`).

**Dependencies / Risks:** The REPL-mode type-signature bugs (findings `stdlib-type-sig-math-polymorphic`, `stdlib-type-sig-floor-ceil-return`, `stdlib-io-write-return-type-mismatch`) should be documented as known limitations if not yet fixed, to prevent user confusion. Update STDLIB.md after those bugs are fixed.

**File references:**
- `src/stdlib/math_mod.c:18–57, 133–146` (function implementations)
- `src/stdlib/str_mod.c:80–200` (str functions)
- `src/stdlib/io_mod.c:12–170` (io functions)
- `src/vm/vm.c:163–358` (array/string/dict/set method dispatch)
- `.planning/PROJECT.md:113–118` (known debt: IO handle table)

---

## P4 — CHANGELOG.md

**Problem**

There is no `CHANGELOG.md` at the repository root. The project has shipped v1.0 (2026-02-26) and v1.1 (2026-02-26) and is mid-way through v1.2 (Phases 14–17 complete, Phases 18–19 pending). The milestone detail in `.planning/MILESTONES.md` is comprehensive and already in the right format — it just needs to be repurposed as a user-facing document.

**Why it matters**

Users and integrators cannot determine version history, plan upgrades, or understand what is new. GitHub's Releases tab has no entries.

**Proposed approach**

1. Create `CHANGELOG.md` following [Keep a Changelog](https://keepachangelog.com) format.
2. **v1.0 section** — Full compilation pipeline, core language, stdlib, REPL. Derive from `.planning/MILESTONES.md:3–35`.
3. **v1.1 section** — Dicts, sets, tuples, matrices, single inheritance, pattern matching. Derive from `.planning/MILESTONES.md:38–68`.
4. **v1.2 section (in-progress)** — REPL persistence (Phases 14–17 done: type checking, cross-input variables/functions/breeds, error rollback); pending: multi-line input (Phase 18), redefinition and introspection (Phase 19). Source: `.planning/MILESTONES.md` and `.planning/REQUIREMENTS.md`.
5. Add an "[Unreleased]" section at the top for the Phase 18–19 items still in progress.

**Effort:** Small (30–60 minutes; content is directly transcribed from MILESTONES.md with minimal editing).

**Dependencies / Risks:** Should be created before the v1.2 release. Keep in sync with MILESTONES.md by treating MILESTONES.md as the source of truth and CHANGELOG.md as the published view.

**File references:**
- `.planning/MILESTONES.md:3–68` (v1.0 and v1.1 milestones)
- `.planning/REQUIREMENTS.md:8–57` (v1.2 requirement status)

---

## P5 — REPL.md

**Problem**

There is no REPL guide of any kind. The REPL has significant v1.2 features — persistent cross-input state, compile-time type checking, per-statement error recovery with rollback, expression auto-display (`=> value`), multiline input with trailing colon, tab completion of keywords and user-defined globals — and none of this is written down. The binary is started with `pepper` (no arguments) but this is only documented in `src/main.c:print_usage()` which writes to stderr on error.

**Why it matters**

The REPL is one of the most user-visible parts of the language. Users who type `pepper` have no written guide and must discover features by trial and error. The v1.2 work (Phases 14–17) adds meaningful interactive behavior that is completely invisible without documentation.

**Proposed approach**

Create `REPL.md` with the following sections:

1. **Starting the REPL** — `build/pepper` with no arguments; the banner output (`Pepper REPL v0.1.0`); exit with Ctrl+D or Ctrl+C.
2. **Expression evaluation and auto-display** — show that `2 + 2` displays `=> 4`; explain the `=>` prefix.
3. **Variable and function definitions** — `let x: int = 42` persists to the next input; `fn greet(name: str): bark(f"hi {name}")` persists across inputs (v1.2 Phase 14 feature).
4. **Multi-line input** — a trailing `:` at the end of a line triggers continuation prompts; an empty line ends the block. (Note: as of v1.2 Phases 18–19 this is still pending; document when shipped.)
5. **Type checking** — `let y: int = "hello"` is rejected at compile time with a source caret, identical to script mode (v1.2 Phase 15 feature). Quote the actual error format: `error: ... type error: expected int, got str`.
6. **Error recovery** — a runtime error (e.g., `arr[100]`) prints the error and stack trace but does NOT end the session; the next input starts from the pre-error state (v1.2 Phase 17 feature).
7. **Tab completion** — Tab completes language keywords and user-defined global names. List the available keywords.
8. **History** — Up/down arrows within a session. Note that history is not persisted across sessions (v2+ item `HIST-01`).
9. **F-strings** — `bark(f"value is {x}")` works in REPL mode.
10. **Module imports** — `retrieve math` works in REPL mode; subsequently `abs(-5)` is available.
11. **Pending v1.2 features** — note that REDEF-01/02/03 (redefinition) and INTRO-01 (`:type` introspection) are targeted for Phase 19 and are not yet available.

**Effort:** Small (1–2 hours; REPL behavior observed directly from the Release binary; ground-truth notes contain the exact output strings).

**Dependencies / Risks:** Section 4 (multi-line input) depends on Phase 18 shipping. Write the rest immediately; add Section 4 after Phase 18 is complete. Keep Section 11 ("Pending") updated as Phases 18–19 ship.

**File references:**
- `src/repl/repl.c:418` (banner string)
- `src/repl/repl.c:72–77` (tab completion keyword list)
- `.planning/REQUIREMENTS.md:8–57` (v1.2 feature status)
- Ground-truth observation: REPL works non-interactively via piped stdin; f-strings work; error recovery verified

---

## P6 — CONTRIBUTING.md + Build Guide

**Problem**

There is no `CONTRIBUTING.md`, no `BUILD.md`, and no build instructions in any user-facing location. Build system requirements (CMake + Ninja, C17, clang or GCC), the two build configurations (Debug with ASan/UBSan, Release without), the test runner, and the macOS/AppleClang-17 ASan deadlock caveat are all undocumented. The only documentation of the binary path and CLI flags is in `src/main.c:print_usage()`.

**Why it matters**

A newcomer who clones the repo cannot build or test it without inspecting `.github/workflows/ci.yml`. This gates any contribution.

**Proposed approach**

Create `CONTRIBUTING.md` with:

1. **Prerequisites** — C17 compiler (clang >= 14 or GCC >= 11), CMake >= 3.20, Ninja (optional but recommended).
2. **Release build** (sanitizer-free; recommended for macOS) — `cmake -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build-rel`. Binary: `build-rel/pepper`.
3. **Debug build** (with ASan/UBSan; Linux preferred) — `cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER=clang && cmake --build build`. **macOS caveat box**: "On macOS 15 / AppleClang 17, the ASan runtime deadlocks at startup due to a dyld shared cache incompatibility — Debug binaries will hang. Use the Release build for local development on macOS."
4. **Running tests** — `ctest --test-dir build-rel` (Release) or `ctest --test-dir build` (Linux Debug).
5. **Running examples** — `build-rel/pepper examples/hello.poodle`. List the available CLI flags: `--disassemble` (print bytecode), `--debug` (trace execution), `--help`.
6. **Source layout** — brief one-line description per `src/` subdirectory: `lexer/`, `parser/`, `checker/`, `compiler/`, `vm/`, `stdlib/`, `repl/`, `common/`, `debug/`, `diagnostic/`.
7. **Contribution workflow** — standard fork/branch/PR pattern.

**Effort:** Small (1 hour; content comes directly from `ci.yml:44–57` and `src/main.c:19–24`).

**Dependencies / Risks:** The macOS ASan caveat note must be kept in sync with `ci.yml`. If a `CMakePresets.json` is added (finding `no-cmakepresets`), update the build commands accordingly.

**File references:**
- `.github/workflows/ci.yml:44–57` (authoritative build commands)
- `src/main.c:19–24, 117–168` (CLI flags, print_usage)
- `CMakeLists.txt:8–15` (sanitizer flags — Debug only)

---

## P7 — examples/README.md

**Problem**

The `examples/` directory contains 28 `.poodle` files (15 functional programs and 10+ stress tests, plus 3 Python reference scripts). There is no index. A newcomer cannot tell which files are beginner-friendly, which are algorithmic showcases, and which are stress tests intended as performance benchmarks (not usage examples).

**Why it matters**

Without an index, new users exploring the examples directory have no way to know which example is appropriate for their learning level. The stress test files (which run for 10–18 seconds) are indistinguishable from normal examples.

**Proposed approach**

Create `examples/README.md` with three sections:

1. **Getting started** — `hello.poodle`, `fibonacci.poodle`, `fizzbuzz.poodle`, `breeds.poodle`, `closures.poodle`. One-line description each, highlighting which language features each demonstrates.
2. **Algorithms** — `sorting.poodle`, `primes.poodle`, `nqueens.poodle`, `knapsack.poodle`, `astar.poodle`, `dijkstra.poodle`, `graph_bfs.poodle`, `lcs.poodle`, `edit_distance.poodle`. Same format.
3. **Stress tests** — `stress_arithmetic.poodle`, `stress_arrays.poodle`, `stress_astar.poodle`, `stress_astar_xl.poodle`, `stress_breeds.poodle`, `stress_closures.poodle`, `stress_control_flow.poodle`, `stress_dijkstra.poodle`, `stress_recursion.poodle`, `stress_strings.poodle`. Note: "These are performance benchmarks (10–18 seconds each in Release mode), not usage examples. The `.py` files (`stress_astar.py`, `stress_astar_xl.py`, `stress_dijkstra.py`) are Python reference implementations for correctness comparison."
4. **How to run** — `pepper examples/hello.poodle` one-liner.

**Effort:** Small (30–45 minutes; zero research needed).

**Dependencies / Risks:** None.

**File references:**
- `examples/` directory listing (28 files)
- `examples/stress_astar.py` (confirms Python reference files are benchmarks)

---

## P8 — KEYWORDS.md (Dog-Theme Cheat Sheet)

**Problem**

The dog-themed keyword mapping is the most distinctive aspect of Pepper, yet it exists only in `.planning/PROJECT.md:64–79` (an internal planning file). The full mapping (17 themed keywords), the conventional keywords that stay conventional (int, float, str, bool, and, or, not), and collection type syntax are not accessible in any user-facing location.

**Why it matters**

The dog-themed keywords are the most common source of confusion for new users. Without a cheat sheet, users must either memorize the mapping or have the planning doc open. This is a zero-research task — all content is in PROJECT.md.

**Proposed approach**

Create `KEYWORDS.md` at the repo root (or include as a section of README and LANGUAGE_REFERENCE). Structure:

1. **Dog-themed keywords** — copy the table from `PROJECT.md:64–79` and expand with: (a) a one-line usage example per keyword, (b) the `paw` = self row (missing from the PROJECT.md table), (c) `trick` = method row, (d) `dig`/`bone` = pattern match rows.
2. **Conventional keywords** (unchanged from expected) — `int`, `float`, `str`, `bool`, `and`, `or`, `not`, `in`, `not in`, `let`, `mut`, `fn`, `as`.
3. **Collection type syntax** — `[T]` arrays, `dict[K,V]`, `set[T]`, `(T1, T2, ...)` tuples, `Matrix`.
4. **Built-in functions available without import** — `bark(expr)`, `input(prompt)`.

**Effort:** Small (30–45 minutes; zero-research task).

**Dependencies / Risks:** Should be cross-linked from README. If `paw`, `trick`, `dig`, `bone` are missing from the PROJECT.md table (partial copy visible), add them from `src/lexer/token.h:44–95`.

**File references:**
- `.planning/PROJECT.md:64–79` (source table)
- `src/lexer/token.h:44–95` (authoritative keyword token list)

---

## P9 — docs/ARCHITECTURE.md (Contributor Architecture Guide)

**Problem**

The `.planning/research/` directory contains five high-quality technical documents (`ARCHITECTURE.md`, `FEATURES.md`, `PITFALLS.md`, `STACK.md`, `SUMMARY.md`) written at contributor-guide quality. They describe the full pipeline, REPL state management, component boundaries, and key design decisions. However, they are written as project-management research and are buried in `.planning/`, invisible to contributors.

**Why it matters**

Any contributor who wants to understand how the pipeline works (lexer to VM), where to add a new language feature, or how the REPL persistence model operates must read ~4000-line `checker.c` and ~2968-line `vm.c` with no guide. The research documents do 90% of the work — they just need light editing.

**Proposed approach**

1. Create `docs/ARCHITECTURE.md` by repurposing `.planning/research/ARCHITECTURE.md` and `.planning/research/STACK.md`.
2. **Required edits**: (a) Remove the v1.2-specific "current gap" framing — describe the architecture as it stands post-v1.2 completion. (b) Add a module map: each `src/` subdirectory with a one-sentence role description. (c) Add the key-decisions table from `PROJECT.md:127–145`. (d) Add a "Where to add X" section pointing contributors to the right files for common extension scenarios (new opcode, new stdlib function, new language keyword, new collection type).
3. Link from `CONTRIBUTING.md`.

**Effort:** Medium (2–3 hours; primarily editing and condensing existing material, not writing from scratch).

**Dependencies / Risks:** Best done after Phase 19 of v1.2 ships so the REPL architecture section can be written for the final state. The `.planning/research/ARCHITECTURE.md` already has the pre-v1.2 description; update to reflect the completed `CheckerState` persistence and globals model.

**File references:**
- `.planning/research/ARCHITECTURE.md` (pipeline diagrams, component responsibilities)
- `.planning/research/STACK.md` (implementation technique specifications)
- `.planning/PROJECT.md:127–145` (key decisions table)

---

## P10 — CI Caveat Comment in ci.yml

**Problem**

`.github/workflows/ci.yml` runs `cmake -DCMAKE_BUILD_TYPE=Debug` on all platforms including `macos-latest`, but the Debug config adds `-fsanitize=address,undefined` (CMakeLists.txt:10–15), and AppleClang 17 on macOS 15 / Darwin 25.5 deadlocks inside ASan's own init before `main()` is reached. This is an environmental incompatibility, not a Pepper bug, but it is completely undocumented in the CI file.

**Why it matters**

macOS contributors following the documented (or inferred) build process get unrunnable Debug binaries with no explanation, wasting debugging time.

**Proposed approach**

Add a comment block in `ci.yml` above the macOS configure step:
```yaml
# Note: Debug builds include -fsanitize=address,undefined.
# On macOS 15 / AppleClang 17, the ASan runtime deadlocks at startup due to
# a known dyld shared cache incompatibility (AsanInitInternal recursive init).
# All Debug binaries hang before main() on that configuration.
# For local macOS development, use Release: cmake -B build-rel -DCMAKE_BUILD_TYPE=Release
# For sanitizer coverage, use a Linux runner where ASan works correctly.
```
Also add an identical note to `CONTRIBUTING.md`'s Debug build section.

**Effort:** Small (15 minutes).

**Dependencies / Risks:** None. Pure documentation addition.

**File references:**
- `.github/workflows/ci.yml:21–23, 47`
- `CMakeLists.txt:8–15`

---

## Suggested Sequencing

### Phase A — Landing page (complete before v1.2 ships; 1–2 days)

Ship these together as a single PR. Together they unblock every new visitor.

| # | Document | Effort |
|---|----------|--------|
| 1 | README.md | Small |
| 2 | CHANGELOG.md | Small |
| 3 | KEYWORDS.md | Small |
| 4 | examples/README.md | Small |
| 5 | CI caveat comment in ci.yml | Small |

Total: ~3–4 hours. Can be done while Phases 18–19 are in progress.

### Phase B — Core references (ship with v1.2 final release; 1–2 days)

Ship after Phase 19 completes so the REPL sections are accurate.

| # | Document | Effort |
|---|----------|--------|
| 6 | REPL.md | Small |
| 7 | CONTRIBUTING.md + build guide | Small |
| 8 | STDLIB.md | Medium |

Total: ~4–6 hours.

### Phase C — Deep references (v1.2 post-ship polish; 2–3 days)

These are the highest-value long-term assets but require the most effort and benefit from v1.2 being stable.

| # | Document | Effort |
|---|----------|--------|
| 9 | LANGUAGE_REFERENCE.md | Large |
| 10 | docs/ARCHITECTURE.md | Medium |

Total: ~6–10 hours. Priority within Phase C: language reference first (user-facing), architecture guide second (contributor-facing).

### Complementary recommendations

The following are best-practice additions not directly supported by a finding but consistent with a project at this stage:

- **Add GitHub repository description and topics** — set the GitHub repo description to the one-liner from PROJECT.md and add topics: `programming-language`, `compiler`, `virtual-machine`, `c`, `bytecode` so the repo appears in search results. Zero effort.
- **Tag v1.0 and v1.1 as GitHub Releases** — retroactively create GitHub Release entries for v1.0 and v1.1 using the CHANGELOG content, so the GitHub Releases tab is not empty. Small effort.
- **Add a .editorconfig file** — codify the indentation and line-ending conventions already enforced by `.gitattributes`. This prevents contributors from accidentally submitting mixed-indentation source. Small effort.
