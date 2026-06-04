# Tooling & Ecosystem Plan

Pepper's core language pipeline is production-ready (64/64 targets build clean, 17/17 tests pass in Release, all examples run correctly), but the tooling layer around it is almost entirely absent. There is no README at the repository root, no `--version` flag, no installable binary, and no syntax highlighting grammar, so the project is effectively invisible and unusable for anyone who has not read the source. The CI workflow runs four matrix legs but never tests the Release configuration, and the macOS Debug lane produces binaries that deadlock inside the AppleClang 17 / macOS 15 ASan runtime before `main()` is even reached, meaning that CI provides no test signal on Mac at all. Addressing the highest-priority items (README, `--version`, syntax grammar, Release CI lane, install target) requires only small effort and would immediately transform Pepper from a private research prototype into an approachable open-source language.

---

## Prioritized Summary Table

| Priority | Item | Severity / Impact | Effort |
|----------|------|-------------------|--------|
| P0 | No README at repo root | Critical — zero GitHub discoverability | Small |
| P1 | No `--version` flag; version hardcoded | High — breaks scripted tooling, will silently drift | Small |
| P2 | No syntax highlighting grammar (.tmLanguage / VS Code) | High — every user writes in plain text; GitHub renders .poodle unstyled | Small |
| P3 | CI never tests Release config; macOS Debug lane deadlocks | High — no sanitizer-free test signal; optimizer UB invisible | Small |
| P4 | No CMake `install()` target / release artifact pipeline | High — users must build from source with no instructions | Medium |
| P5 | Sanitizers unconditionally tied to Debug with no opt-out | Medium — blocks local dev on macOS 15; can't use valgrind | Small |
| P6 | REPL history not persisted across sessions | Medium — user friction; API is already present (linenoiseHistorySave) | Small |
| P7 | REPL tab-completion missing `dig`, `bone`, `extends`, `override`, `super` | Medium — advanced features not discoverable via Tab | Small |
| P8 | No `pepper check` subcommand (type-check without execution) | Medium — blocks CI lint pipelines and editor save hooks | Small |
| P9 | No REPL meta-commands (`:help`, `:quit`, `:reset`) | Medium — REPL is opaque; exit requires Ctrl+D | Small |
| P10 | FetchContent downloads Unity on every CI run; no SHA pin | High — slow CI, non-reproducible dep | Small |
| P11 | Windows CI installs Ninja but configure step doesn't use it | Medium — wasted CI time; CMAKE_BUILD_TYPE silently ignored by VS generator | Small |
| P12 | `.gitignore` only excludes `build/`; alternate build dirs are unignored | Medium — developer friction, accidental commits | Small |
| P13 | No per-test CTest timeout | Medium — one hanging test blocks CI for 6 hours | Small |
| P14 | stdlib registry silently drops modules beyond MAX_STDLIB_MODULES=8 | Low — latent split-brain failure when a 9th module is added | Small |
| P15 | No code coverage measurement in CI | Medium — test gaps (26 untested opcodes) are invisible | Small |
| P16 | No `pepper fmt` code formatter | Low — high DX payoff for whitespace-sensitive language; medium effort | Large |
| P17 | No release/distribution pipeline (GitHub Releases, CPack) | High — no installable binaries for casual adoption | Medium |
| P18 | No CMakePresets.json | Low — developer onboarding friction | Small |
| P19 | Example programs never run in CI | Low — end-to-end regressions go undetected | Small |
| P20 | CI ASan deadlock undocumented; no Release build comments | Low — macOS contributors waste time debugging a known env issue | Small |

---

## Detailed Sections

---

### P0: No README at Repository Root

**Problem**

The repository root contains only `CMakeLists.txt`, `.gitignore`, `.gitattributes`, `.github/`, `.planning/`, `examples/`, `src/`, and `tests/`. There is no `README.md`. A GitHub visitor — language enthusiast, potential contributor, hiring manager — sees a blank landing page with no description, no build instructions, and no example of what the language looks like.

**Why it matters**

This is the single highest-leverage change in the entire project. Every other tooling improvement is worthless if visitors cannot get past the repository landing page. The dog-themed keywords are Pepper's primary differentiator and they are completely invisible without a README.

**Proposed approach**

1. Create `README.md` at the repository root.
2. **Section 1 — About**: one paragraph describing Pepper as a statically-typed, compiled language with dog-themed keywords, Python-like indentation, and a custom bytecode VM.
3. **Section 2 — Quick look**: a `fizzbuzz.poodle` snippet (already in `examples/`) and a one-line hello world demonstrating `bark`.
4. **Section 3 — Keyword cheat sheet**: copy the table from `.planning/PROJECT.md:64-79` verbatim (bark=print, fetch=return, sniff/esniff/else=if/elif/else, etc.).
5. **Section 4 — Build & run**: the exact cmake invocations from `.github/workflows/ci.yml` (configure + build + ctest) plus the macOS Release workaround note (Debug ASan deadlocks on macOS 15 — build with `-DCMAKE_BUILD_TYPE=Release` locally).
6. **Section 5 — REPL**: `pepper` with no arguments launches the REPL; dog-emoji prompt; Ctrl+D to exit.
7. **Section 6 — Links**: placeholders for LANGUAGE\_REFERENCE, STDLIB, CHANGELOG, CONTRIBUTING once those exist.

All content is already written in `.planning/`; this is a transcription exercise, not original writing.

**Effort**: Small
**Dependencies / Risks**: None. This is a pure documentation addition with no code changes.
**References**: root directory listing; `.planning/PROJECT.md:64-79`

---

### P1: No `--version` Flag; Version String Will Silently Drift

**Problem**

Running `pepper --version` exits with code 2 and prints `Error: expected a file path, got --version`. The project version (`0.1.0`) is declared in `CMakeLists.txt:2` via `project(pepper ... VERSION 0.1.0)` but is never surfaced to the binary. The REPL banner in `src/repl/repl.c:418` contains a hardcoded literal `'Pepper REPL v0.1.0'` that will silently diverge from the cmake version when the project advances to v1.2 or v2.0.

**Why it matters**

Package manager formulas (Homebrew), shell scripts, CI release checks, and editor plugins all rely on `tool --version` outputting a machine-readable version string and exiting 0. Without this, Pepper cannot be managed by any standard tooling.

**Proposed approach**

1. Add a CMake `configure_file` step that generates `src/version.h.in` → `build/version.h` embedding `PROJECT_VERSION`:
   ```cmake
   configure_file(src/version.h.in ${CMAKE_BINARY_DIR}/version.h)
   target_include_directories(pepper_lib PUBLIC ${CMAKE_BINARY_DIR})
   ```
   `src/version.h.in` contains:
   ```c
   #define PEPPER_VERSION "@PROJECT_VERSION@"
   #define PEPPER_VERSION_MAJOR @PROJECT_VERSION_MAJOR@
   ```
2. In `src/main.c:140` (alongside the existing `--help` handler), add:
   ```c
   } else if (strcmp(argv[1], "--version") == 0 || strcmp(argv[1], "-V") == 0) {
       printf("pepper %s\n", PEPPER_VERSION);
       return 0;
   ```
3. In `src/repl/repl.c:418`, replace the hardcoded literal with:
   ```c
   printf("Pepper REPL v%s -- Type expressions to evaluate, Ctrl+D to exit\n", PEPPER_VERSION);
   ```
4. Update `print_usage()` to mention `--version`.

**Effort**: Small
**Dependencies / Risks**: Requires touching CMakeLists.txt, main.c, and repl.c; risk is minimal. Add `build/version.h` to `.gitignore` (actually `build*/` once `.gitignore` is fixed per P12).
**References**: `src/main.c:19-24`, `src/repl/repl.c:418`, `CMakeLists.txt:2`

---

### P2: No Syntax Highlighting Grammar

**Problem**

No TextMate grammar (`.tmLanguage.json`), VS Code extension, tree-sitter grammar, vim syntax file, or Emacs mode exists in the repository. All 28 `.poodle` files render as unstyled plain text in VS Code, Sublime Text, Zed, and on GitHub. The full token vocabulary is available in `src/lexer/token.h:44-95`.

**Why it matters**

Syntax highlighting is the single most visible marker of a "real" language. GitHub's Linguist automatically applies a `.tmLanguage` grammar to `.poodle` files once the grammar is registered, making repository browsing far more pleasant. A VS Code extension with `.poodle` file association takes under an hour to write and requires no compiled code.

**Proposed approach**

1. Create `editors/pepper.tmLanguage.json` (TextMate grammar). Key patterns:
   - **Dog-themed keywords** (keyword.control.pepper): `bark`, `fetch`, `sniff`, `esniff`, `else`, `loop`, `sit`, `stay`, `breed`, `trick`, `paw`, `dig`, `bone`, `retrieve`, `good`, `bad`, `dig`, `bone`, `extends`, `override`, `super`
   - **Declaration keywords** (keyword.declaration.pepper): `let`, `mut`, `fn`
   - **Type keywords** (storage.type.pepper): `int`, `float`, `str`, `bool`, `dict`, `set`, `matrix`
   - **String literals** including f-string `f"..."` with interpolation `{...}` scopes
   - **Number literals**: decimal, hex (`0x`), binary (`0b`)
   - **Comments**: `# ...` to end of line
   - **Operators**: `+`, `-`, `*`, `/`, `%`, `==`, `!=`, `<`, `>`, `<=`, `>=`, `and`, `or`, `not`
   - **f-string interpolation** as an embedded scope
2. Create `editors/package.json` (minimal VS Code extension manifest):
   ```json
   {
     "contributes": {
       "languages": [{"id": "pepper", "extensions": [".poodle"]}],
       "grammars": [{"language": "pepper", "scopeName": "source.pepper", "path": "./pepper.tmLanguage.json"}]
     }
   }
   ```
3. Add `editors/` to the repo root and reference it from the README.
4. (Best practice, low-effort addition): Register the grammar with GitHub Linguist via `languages.yml` in a fork of `github-linguist/linguist`, pointing to the grammar. This is a separate PR to an external repo but makes GitHub colour `.poodle` files automatically.

The entire grammar is a ~150-line declarative JSON file; no C or build system changes are needed.

**Effort**: Small
**Dependencies / Risks**: None. Independent of all other work. The f-string interpolation scope needs care to avoid false-positive brace matching.
**References**: `src/lexer/token.h:44-95`

---

### P3: CI Never Tests Release Config; macOS Debug Lane Deadlocks

**Problem**

Every CI matrix entry uses `-DCMAKE_BUILD_TYPE=Debug` (`ci.yml:47,51`). On macOS, `CMakeLists.txt:10-15` unconditionally injects `-fsanitize=address,undefined` into all Debug builds on non-MSVC compilers. On macOS-latest (macOS 15 / AppleClang 17), the AppleClang ASan runtime deadlocks during its own initializer (`AsanInitInternal -> StaticSpinMutex::LockSlow`) before `main()` is reached — confirmed locally: every Debug binary hangs at startup. This means the macOS CI lane produces only a build artifact with zero test execution. Additionally, no Release build (`-O2`) is ever tested in CI, so optimizer-induced UB or miscompilations are invisible.

**Why it matters**

The 17/17 test pass rate that CI reports is only accurate for the two Ubuntu lanes. The macOS lane either times out or silently produces no test output. The Release configuration — which all users run by default — is never validated. A 2x performance regression or optimizer-UB crash would be undetected until a user reports it.

**Proposed approach**

1. **Add a Release test job** to `ci.yml`. Insert a new matrix entry or add a second build step after the existing Debug step on `ubuntu-latest`:
   ```yaml
   - name: Configure CMake (Release)
     if: runner.os == 'Linux' && matrix.compiler == 'gcc'
     run: cmake -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=gcc

   - name: Build (Release)
     if: runner.os == 'Linux' && matrix.compiler == 'gcc'
     run: cmake --build build-rel

   - name: Test (Release)
     if: runner.os == 'Linux' && matrix.compiler == 'gcc'
     run: ctest --test-dir build-rel --output-on-failure
   ```

2. **Fix the macOS Debug lane**. Two options (pick one):
   - (A) Add `ASAN_OPTIONS=detect_odr_violation=0:verify_asan_link_order=0 MallocNanoZone=0` to the macOS Test step as environment variables. If the deadlock persists, fall back to (B).
   - (B) Skip the Test step on macOS and add a Release build+test on macOS instead:
     ```yaml
     - name: Test
       if: runner.os != 'macOS'
       run: ctest ...
     - name: Test (macOS Release)
       if: runner.os == 'macOS'
       run: cmake -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang && cmake --build build-rel && ctest --test-dir build-rel --output-on-failure
     ```

3. Add a comment above the macOS configure step explaining the ASan deadlock caveat for future maintainers.

**Effort**: Small (6-10 lines of YAML)
**Dependencies / Risks**: Requires confirming which ASAN_OPTIONS workaround, if any, resolves the macOS deadlock on the GitHub Actions runner image. If none works, option (B) at minimum guarantees correctness testing on all platforms in Release.
**References**: `ci.yml:22-57`, `CMakeLists.txt:8-15`

---

### P4: No `install()` Target / Release Artifact Pipeline

**Problem**

`CMakeLists.txt` has no `install()` calls. Running `cmake --install build` is a no-op. There is no CPack configuration, no GitHub Release workflow, and no binary distribution. CI builds but never publishes any artifact. Users who want to try Pepper must clone the repo, have cmake and ninja installed, and build from source — a multi-step process with no documentation (see P0).

**Why it matters**

Zero casual adoption is possible when every user must be a C developer with a build toolchain. For a language at v1.1 shipped, the absence of installable binaries is the primary adoption blocker after the README gap.

**Proposed approach**

**Phase 1 — CMake install (5 lines)**

Add to the root `CMakeLists.txt` after the `pepper_exe` target definition:
```cmake
include(GNUInstallDirs)
install(TARGETS pepper_exe
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    COMPONENT runtime)
```
This enables `cmake --install build --prefix /usr/local` to place `pepper` in `/usr/local/bin`.

**Phase 2 — Release workflow (~60 lines of YAML)**

Create `.github/workflows/release.yml` triggered on version tags (`v*.*.*`):
```yaml
on:
  push:
    tags: ['v*.*.*']
jobs:
  release:
    strategy:
      matrix:
        include:
          - os: ubuntu-latest
            cc: gcc
            artifact: pepper-linux-x64
          - os: macos-latest
            cc: clang
            artifact: pepper-macos-arm64
          - os: windows-latest
            artifact: pepper-windows-x64.exe
    steps:
      - uses: actions/checkout@v4
      - name: Build (Release)
        run: cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build
      - name: Run tests
        run: ctest --test-dir build --output-on-failure
      - name: Strip binary (Unix)
        if: runner.os != 'Windows'
        run: strip build/pepper
      - uses: actions/upload-artifact@v4
        with:
          name: ${{ matrix.artifact }}
          path: build/pepper${{ runner.os == 'Windows' && '.exe' || '' }}
      - name: Create GitHub Release
        uses: softprops/action-gh-release@v2
        with:
          files: build/pepper*
```

**Phase 3 — CPack for package formats (optional, v1.3)**

Add to `CMakeLists.txt`:
```cmake
set(CPACK_PACKAGE_NAME "pepper")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_GENERATOR "TGZ;ZIP")
include(CPack)
```
This enables `cmake --build build --target package` to produce `.tar.gz`/`.zip` archives.

**Effort**: Medium (Phase 1 = small, Phase 2 = medium, Phase 3 = small)
**Dependencies / Risks**: Phase 2 requires a GitHub token for the release action and a decision on tagging strategy. The `softprops/action-gh-release` action is widely used and stable. Windows binary needs testing to confirm the MSVC Release build produces a usable `pepper.exe`.
**References**: `CMakeLists.txt:37-40`, `.github/workflows/ci.yml:1-57`

---

### P5: Sanitizers Unconditionally Tied to Debug With No Opt-Out

**Problem**

`CMakeLists.txt:9-15` uses `add_compile_options`/`add_link_options` with generator expressions that hardwire `-fsanitize=address,undefined` into every Debug build on non-MSVC compilers. There is no cmake `option()` to disable sanitizers independently of the build type. This blocks:
- Local development on macOS 15 where the ASan runtime deadlocks (confirmed, see P3)
- Use of Valgrind or Helgrind (which conflict with ASan)
- Building a sanitized Release configuration (RelWithDebInfo+ASan)

**Why it matters**

macOS developers following the standard build instructions get binaries that hang silently. The lack of an escape hatch forces them to understand CMake internals or switch to an undocumented Release build.

**Proposed approach**

1. Add a cmake option:
   ```cmake
   option(PEPPER_ENABLE_SANITIZERS "Enable AddressSanitizer + UBSan (default ON in Debug)" ON)
   ```
2. Gate the sanitizer flags on the option:
   ```cmake
   if(PEPPER_ENABLE_SANITIZERS)
       add_compile_options(
           $<$<AND:$<CONFIG:Debug>,$<NOT:$<C_COMPILER_ID:MSVC>>>:-fsanitize=address,undefined>
           ...
       )
       add_link_options(...)
   endif()
   ```
3. Document in `CONTRIBUTING.md` (P0 dependent):
   ```
   # macOS 15 / AppleClang 17: use sanitizer-free Debug build
   cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DPEPPER_ENABLE_SANITIZERS=OFF
   ```
4. Update the CI macOS job to pass `-DPEPPER_ENABLE_SANITIZERS=OFF` so it gets real test results, while keeping the Linux jobs sanitizer-enabled.

**Effort**: Small
**Dependencies / Risks**: Minor — the sanitizer flags currently also apply to FetchContent targets (Unity), which is undesirable anyway. Gating them on the option also fixes that side effect.
**References**: `CMakeLists.txt:8-15`, `tests/CMakeLists.txt:14`

---

### P6: REPL History Not Persisted Across Sessions

**Problem**

`linenoise` provides `linenoiseHistorySave(filename)` and `linenoiseHistoryLoad(filename)` (confirmed present at `src/repl/linenoise.h:100-101`). The REPL in `src/repl/repl.c:439-484` calls `linenoiseHistorySetMaxLen(256)` and `linenoiseHistoryAdd(line)` on each input but never calls save or load. History is discarded on exit.

**Why it matters**

Users must retype every previous command after restarting the REPL. This is the single most frequent UX complaint for interactive language environments.

**Proposed approach**

In `src/repl/repl.c`, within `run_repl()`:

1. After `linenoiseHistorySetMaxLen(256)` (around line 441), add:
   ```c
   char history_path[512];
   const char* home = getenv("HOME");
   #ifdef _WIN32
   if (home == NULL) home = getenv("USERPROFILE");
   #endif
   if (home != NULL) {
       snprintf(history_path, sizeof(history_path), "%s/.pepper_history", home);
       linenoiseHistoryLoad(history_path);
   }
   ```
2. Before the `printf("\nGoodbye! Woof!\n")` at line 476, add:
   ```c
   if (home != NULL) {
       linenoiseHistorySave(history_path);
   }
   ```

This is 6-8 lines of C with no architectural change. The `home` variable scoping may require minor restructuring of `run_repl()` to move the declaration to the top.

**Effort**: Small
**Dependencies / Risks**: None. `getenv("HOME")` is POSIX-standard. Windows fallback via `USERPROFILE` is already handled by the existing Windows-compatibility shim in `repl.c:28-64`. The Windows linenoise stub at line 50 is a no-op, so the save/load calls silently do nothing on Windows — correct behavior.
**References**: `src/repl/repl.c:439-484`, `src/repl/linenoise.h:100-101`

---

### P7: REPL Tab-Completion Missing Language Keywords

**Problem**

The completion callback in `src/repl/repl.c:72-77` uses a hardcoded keyword list. Comparing against `src/lexer/token.h:44-95` reveals these keywords are absent:
- `dig` (TOKEN_DIG) — pattern match subject
- `bone` (TOKEN_BONE) — pattern match arm
- `extends` (TOKEN_EXTENDS) — breed inheritance
- `override` (TOKEN_OVERRIDE) — method override marker
- `super` (TOKEN_SUPER) — parent method call

Additionally, `while` appears in the list but `TOKEN_WHILE` does not exist in `token.h` — `loop` handles both for-each and while-style iteration. This is a documentation artifact, not a real keyword.

**Why it matters**

Pattern matching (`dig`/`bone`) and inheritance (`extends`/`override`/`super`) are advanced features that benefit most from discoverability. New users who try Tab-completing `d` to find `dig` will find nothing.

**Proposed approach**

In `src/repl/repl.c:72-77`, update the keywords array:
```c
static const char* keywords[] = {
    "let", "mut", "fn", "bark", "sniff", "esniff", "else",
    "loop", "in", "fetch", "sit", "stay", "breed", "extends",
    "trick", "override", "super", "paw", "true", "false",
    "not", "and", "or", "retrieve", "from", "input",
    "dig", "bone", NULL
};
```
Remove `"while"` (not a token). Add a comment referencing `src/lexer/token.h` so future keyword additions are tracked in both places. Consider generating this array from a shared header to prevent future drift.

**Effort**: Small (2-minute change; zero risk)
**Dependencies / Risks**: None.
**References**: `src/repl/repl.c:73-77`, `src/lexer/token.h:44-95`

---

### P8: No `pepper check` Subcommand

**Problem**

`src/main.c:117-168` supports only three modes: REPL (no args), direct file, and `run` subcommand (both of which execute the program). There is no subcommand that runs only the parser and type checker without bytecode compilation or VM execution.

**Why it matters**

A lint-only mode (`pepper check`) is essential for:
- CI pipelines that want compile-time type checking without side effects (IO, network, process execution)
- Editor save hooks (e.g., `on_save: pepper check %f`)
- Pre-commit hooks

The pipeline in `run_file()` already separates parse+check (steps 1-4) from compile+execute (steps 5-9), so the separation cost is minimal.

**Proposed approach**

1. Extract a `run_check(file_path)` function in `src/main.c` that executes only steps 1-4 of `run_file()` (read → intern_table_init → arena → parse → check) and exits 0 on success, 2 on error. The function is ~40 lines and reuses existing cleanup patterns.

2. In `main()`, add:
   ```c
   } else if (strcmp(argv[1], "check") == 0) {
       if (argc < 3) { print_usage(); return 2; }
       return run_check(argv[2]);
   ```

3. Update `print_usage()`:
   ```
   pepper check <file.poodle>   (type-check only, no execution)
   ```

4. Exit codes follow the existing convention: 0 = OK, 2 = parse/type error.

**Effort**: Small (~40 lines of C)
**Dependencies / Risks**: None. The check phase has no side effects and no VM state.
**References**: `src/main.c:34-115`, `src/main.c:132-152`

---

### P9: No REPL Meta-Commands

**Problem**

The REPL has no meta-command dispatch. There is no `:help`, `:quit`, `:reset`, or `:type` command. Users must use Ctrl+D to exit (non-obvious on Windows). There is no in-session way to discover REPL features. Phase 19 of the roadmap plans `:type` (INTRO-01) but does not plan `:help` or `:quit`.

**Why it matters**

A new user who types `:help` expects a response; receiving a parse error is jarring. `:quit` is a standard REPL exit command in Python, Ruby, Node, and GHCi. The absence of `:help` makes the REPL entirely self-opaque.

**Proposed approach**

In `src/repl/repl.c`, in `repl_execute()` (around line 329), add a prefix check before the `parse()` call:

```c
/* Meta-commands */
if (full_input[0] == ':') {
    if (strcmp(full_input, ":quit") == 0 || strcmp(full_input, ":exit") == 0) {
        return false;  /* signals main loop to stop */
    } else if (strcmp(full_input, ":help") == 0) {
        printf("Available commands:\n");
        printf("  :help       Show this message\n");
        printf("  :quit       Exit the REPL (or press Ctrl+D)\n");
        printf("  :reset      Clear all defined variables and functions\n");
        printf("  :type <expr>  Show the inferred type (coming in v1.2 Phase 19)\n");
        return true;
    } else if (strcmp(full_input, ":reset") == 0) {
        /* reinitialize checker_state, compiler_globals, VM globals */
        /* ... see Phase 19 rollback machinery in repl.c:277-311 ... */
        printf("State reset. Woof!\n");
        return true;
    } else {
        printf("Unknown command '%s'. Type :help for available commands.\n", full_input);
        return true;
    }
}
```

The `:reset` implementation can reuse the existing `globals_snapshot_restore` machinery. The `:type` stub can print a "coming soon" message until Phase 19 is complete.

**Effort**: Small (~25 lines of C; `:reset` requires adapting existing rollback code)
**Dependencies / Risks**: `repl_execute()` currently returns `void`; changing it to return `bool` to signal `:quit` requires updating the call site in `run_repl()`. This is a clean change with no risk.
**References**: `src/repl/repl.c:329-412`, `.planning/REQUIREMENTS.md (INTRO-01, INTRO-02, RESET-01)`

---

### P10: FetchContent Downloads Unity on Every CI Run (No Caching, No SHA Pin)

**Problem**

`tests/CMakeLists.txt:1-7` uses `FetchContent_Declare` with `GIT_REPOSITORY https://github.com/ThrowTheSwitch/Unity.git` and `GIT_TAG v2.6.1`. There is no `GIT_SHALLOW TRUE`, no `FETCHCONTENT_UPDATES_DISCONNECTED`, and no `actions/cache` step in `ci.yml`. Every CI job clones Unity's full git history across all 4 matrix entries on every push. Named tags can be force-pushed, breaking reproducibility.

**Why it matters**

Slow CI feedback, non-reproducible dependency, and breakage if Unity maintainers (however unlikely) force-push the tag.

**Proposed approach**

1. Add `GIT_SHALLOW TRUE` to `FetchContent_Declare`:
   ```cmake
   FetchContent_Declare(
       unity
       GIT_REPOSITORY https://github.com/ThrowTheSwitch/Unity.git
       GIT_TAG        74cde085593c2399a5e20c55cfa35efa4c1b4b97  # v2.6.1
       GIT_SHALLOW    TRUE
   )
   ```
   Replace the tag with the corresponding commit SHA for v2.6.1 (verify with `git ls-remote --tags https://github.com/ThrowTheSwitch/Unity.git v2.6.1`).

2. Add a cache step in `ci.yml` before the configure step:
   ```yaml
   - name: Cache Unity
     uses: actions/cache@v4
     with:
       path: ~/.cmake/packages
       key: unity-v2.6.1-${{ runner.os }}
   ```
   Alternatively, cache the `_deps` directory directly:
   ```yaml
   - uses: actions/cache@v4
     with:
       path: build/_deps/unity-src
       key: unity-74cde085-${{ runner.os }}
   ```

**Effort**: Small (5 lines of cmake, 6 lines of YAML)
**Dependencies / Risks**: Confirm the Unity SHA. The cache key must be invalidated when Unity is upgraded.
**References**: `tests/CMakeLists.txt:1-7`, `.github/workflows/ci.yml:31`

---

### P11: Windows CI Installs Ninja But Doesn't Use It

**Problem**

`ci.yml:41-43` installs Ninja via `choco` on the Windows runner (~30-60 seconds). But `ci.yml:49-51` configures without `-G Ninja`, so CMake falls back to the Visual Studio generator. The VS generator is a multi-config generator that silently ignores `CMAKE_BUILD_TYPE=Debug` at configure time (`--config Debug` at build time is what actually selects it). The `choco install ninja` step wastes ~60 seconds of CI time.

**Why it matters**

Wasted CI time; inconsistent generator behavior makes cross-platform build debugging harder.

**Proposed approach**

Option A (recommended): Use Ninja consistently on Windows by adding an MSVC environment setup step:
```yaml
- name: Set up MSVC environment
  if: runner.os == 'Windows'
  uses: ilammy/msvc-dev-cmd@v1

- name: Configure CMake (Windows, Ninja)
  if: runner.os == 'Windows'
  run: cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER=cl
```

Option B (simpler): Remove the Windows Ninja install step and embrace the VS generator. The `--config Debug` at build time already correctly selects the Debug configuration; `CMAKE_BUILD_TYPE` being ignored is correct multi-config behavior.

Option A is preferred for consistency. The `ilammy/msvc-dev-cmd` action is standard in the C/C++ GitHub Actions ecosystem.

**Effort**: Small (change 2 lines of YAML)
**Dependencies / Risks**: Option A introduces a new action (`ilammy/msvc-dev-cmd`). Option B requires removing 3 lines.
**References**: `ci.yml:41-54`

---

### P12: `.gitignore` Only Excludes `build/`

**Problem**

`.gitignore` contains exactly one line: `build/`. Any alternate build directory — `build-rel/`, `build-debug/`, `build-clang/` — is unignored and appears as untracked in `git status`. The worktree already has an unignored `build-rel/` directory confirmed by `git check-ignore`.

**Why it matters**

Developer friction; accidental commits of build artifacts; noisy `git status` output.

**Proposed approach**

Replace the current `.gitignore` with:
```
# Build directories
build*/
# IDE and editor artifacts
.cache/
.vscode/settings.json
compile_commands.json
*.swp
*.swo
.DS_Store
# Generated files
src/version.h
CMakeUserPresets.json
```

Keep `.gitattributes` as-is (it already enforces LF line endings).

**Effort**: Small (2-minute change)
**Dependencies / Risks**: None. The glob `build*/` catches all `build-*` variants.
**References**: `.gitignore:1`

---

### P13: No Per-Test CTest Timeout

**Problem**

`tests/CMakeLists.txt` has no `set_tests_properties(... TIMEOUT ...)` calls and `ci.yml:57` has no `--timeout` flag. The macOS Debug lane currently produces hanging binaries (P3). If any future test hangs for any reason, it will block the entire CI job for up to GitHub Actions' 6-hour limit.

**Why it matters**

One stuck test blocks all PRs for 6 hours. This is not hypothetical — the macOS Debug lane demonstrates it today.

**Proposed approach**

In `tests/CMakeLists.txt`, add a timeout inside the `pepper_add_test` function:
```cmake
function(pepper_add_test test_name test_source)
    ...
    add_test(NAME ${test_name} COMMAND ${test_name})
    set_tests_properties(${test_name} PROPERTIES TIMEOUT 60)
endfunction()
```

60 seconds is generous for unit tests (the longest currently takes ~3 seconds in Release). Alternatively, pass `--timeout 60` to the ctest invocation in `ci.yml:57`:
```yaml
run: ctest --test-dir build --output-on-failure -C Debug --timeout 60
```

**Effort**: Small (1-2 lines)
**Dependencies / Risks**: None.
**References**: `tests/CMakeLists.txt:13-25`, `ci.yml:56-57`

---

### P14: stdlib Registry Silently Drops Modules Beyond Capacity

**Problem**

`src/stdlib/stdlib.c:15-19`:
```c
void stdlib_register_module(NativeModule module) {
    if (stdlib_module_count < MAX_STDLIB_MODULES) {
        stdlib_modules[stdlib_module_count++] = module;
    }
}
```
`MAX_STDLIB_MODULES` is 8. Currently 3 slots are used (math, str, io). When a 9th module (os, time, random, json, regex) is added, the module is silently dropped. The checker's `is_known_stdlib_member` uses static name arrays (not the registry), so the type checker will accept calls to the dropped module's functions while the runtime raises "module not found" — a split-brain failure.

**Why it matters**

This is a latent time-bomb. It will manifest the moment a fifth or sixth stdlib module is added, producing a maddening debugging situation where type-check passes but runtime fails.

**Proposed approach**

1. Immediate defensive fix (2 lines): add an `assert` or `abort`:
   ```c
   void stdlib_register_module(NativeModule module) {
       if (stdlib_module_count >= MAX_STDLIB_MODULES) {
           fprintf(stderr, "Fatal: stdlib module registry overflow — increase MAX_STDLIB_MODULES\n");
           abort();
       }
       stdlib_modules[stdlib_module_count++] = module;
   }
   ```
2. Simultaneously increase `MAX_STDLIB_MODULES` from 8 to 32 in `stdlib.c:8`.
3. (Optional, medium-term): Replace the static array with a `DynArray`/`malloc`-backed list to eliminate the cap entirely.

**Effort**: Small (3 lines)
**Dependencies / Risks**: None. The `abort()` approach makes the failure loud and immediately debuggable rather than silent.
**References**: `src/stdlib/stdlib.c:8-19`

---

### P15: No Code Coverage Measurement

**Problem**

Neither `CMakeLists.txt` nor `ci.yml` configures `gcov`/`lcov` coverage instrumentation. The 17/17 test pass rate provides no information about which branches are actually reached. The 26-opcode gap identified in the VM unit-test analysis is invisible without coverage data.

**Why it matters**

For a language implementation, branch coverage of the VM dispatch switch is the most important coverage metric. An uncovered opcode case is a latent crash or wrong-behavior waiting to be triggered.

**Proposed approach**

1. Add a CMake option:
   ```cmake
   option(PEPPER_COVERAGE "Enable gcov/lcov coverage instrumentation" OFF)
   if(PEPPER_COVERAGE)
       add_compile_options(-fprofile-arcs -ftest-coverage)
       add_link_options(--coverage)
   endif()
   ```

2. Add a CI coverage job in `ci.yml` (Linux + GCC only):
   ```yaml
   coverage:
     runs-on: ubuntu-latest
     steps:
       - uses: actions/checkout@v4
       - run: sudo apt-get install -y lcov ninja-build
       - run: cmake -B build-cov -G Ninja -DCMAKE_BUILD_TYPE=Debug
                -DPEPPER_ENABLE_SANITIZERS=OFF -DPEPPER_COVERAGE=ON
                -DCMAKE_C_COMPILER=gcc
       - run: cmake --build build-cov
       - run: ctest --test-dir build-cov
       - run: lcov --capture --directory build-cov --output-file coverage.info
                --gcov-tool gcov
       - run: genhtml coverage.info --output-directory coverage-html
       - uses: actions/upload-artifact@v4
         with:
           name: coverage-report
           path: coverage-html/
       # Optional: upload to Codecov
       - uses: codecov/codecov-action@v4
         with:
           files: coverage.info
   ```

3. Requires `PEPPER_ENABLE_SANITIZERS=OFF` (P5) because gcov and ASan conflict.

**Effort**: Small (20 lines of cmake + YAML)
**Dependencies / Risks**: Depends on P5 (PEPPER_ENABLE_SANITIZERS option). lcov must be installed. Coverage numbers on MSVC would require a separate profiling approach (not needed initially).
**References**: `CMakeLists.txt:1`, `.github/workflows/ci.yml:1`

---

### P16: No `pepper fmt` Code Formatter

**Problem**

There is no code formatter. For a whitespace-sensitive language, a canonical formatter is especially important because inconsistent indentation is a syntax error, not merely a style issue.

**Why it matters**

A formatter enables automated style enforcement, consistent code examples in documentation, and frictionless code review. This is especially high-value for Pepper because the indentation syntax means reformatting is not purely cosmetic — it changes program meaning if done incorrectly.

**Proposed approach**

This is a v1.3 target. The foundation is already available:

1. **AST pretty-printer**: Add `src/debug/ast_print.c` with a recursive `format_node(node, indent_level, output_buffer)` function. The AST is fully populated after `parse()`. This is the hardest part — getting indentation, operator spacing, and f-string re-serialization right.
2. **CLI integration**: Add a `fmt` subcommand in `src/main.c` that calls `run_fmt(file_path, in_place)`. Flag `--check` exits non-zero if the file would change (for CI enforcement).
3. **Scope**: Start with a best-effort formatter that normalizes spacing around operators, consistent 4-space indentation, and canonical keyword spacing. Do not attempt to re-serialize f-string interpolations initially — leave them as literal source text.

The key risk is round-trip fidelity: the formatter must not change program semantics. A test suite of golden input/output pairs is essential.

**Effort**: Large (AST pretty-printer is non-trivial; full round-trip fidelity requires careful work)
**Dependencies / Risks**: Requires the AST to be complete and well-typed, which it is post-v1.2. The f-string sub-parser's double-brace asymmetry bug would need to be fixed first or the formatter must skip f-strings. Block as v1.3 work.
**References**: `src/parser/ast.h`, `src/main.c:117-168`

---

### P17: No Release/Distribution Pipeline

*(Covered in detail under P4. This entry tracks the higher-level ecosystem goal.)*

A user-facing distribution path — Homebrew tap formula, GitHub Releases page with per-platform binaries, and ideally a one-liner install script — is the ecosystem-level goal that P4's CMake `install()` work enables. Schedule P4 first; the Homebrew formula and install script can follow once binaries are being published.

**Effort**: Medium (P4 = medium; Homebrew formula = small once binaries exist)

---

### P18: No CMakePresets.json

**Problem**

Developers must memorize the correct cmake invocation (including `-G Ninja`, `-DCMAKE_BUILD_TYPE`, `-DCMAKE_C_COMPILER`). CMake 3.20+ (the project's stated minimum) supports `CMakePresets.json` natively.

**Proposed approach**

Add `CMakePresets.json` at the repository root:
```json
{
  "version": 6,
  "configurePresets": [
    {
      "name": "default",
      "displayName": "Debug (ASan/UBSan)",
      "generator": "Ninja",
      "binaryDir": "${sourceDir}/build",
      "cacheVariables": {"CMAKE_BUILD_TYPE": "Debug"}
    },
    {
      "name": "release",
      "displayName": "Release",
      "generator": "Ninja",
      "binaryDir": "${sourceDir}/build-rel",
      "cacheVariables": {"CMAKE_BUILD_TYPE": "Release"}
    },
    {
      "name": "dev",
      "displayName": "Debug (sanitizers off, for macOS 15)",
      "generator": "Ninja",
      "binaryDir": "${sourceDir}/build-dev",
      "cacheVariables": {
        "CMAKE_BUILD_TYPE": "Debug",
        "PEPPER_ENABLE_SANITIZERS": "OFF"
      }
    }
  ],
  "buildPresets": [
    {"name": "default", "configurePreset": "default"},
    {"name": "release", "configurePreset": "release"},
    {"name": "dev", "configurePreset": "dev"}
  ],
  "testPresets": [
    {"name": "default", "configurePreset": "default"},
    {"name": "release", "configurePreset": "release"}
  ]
}
```

Update `ci.yml` to use `--preset default` syntax. Add `CMakeUserPresets.json` (for local overrides) to `.gitignore`.

**Effort**: Small (JSON file + .gitignore update; depends on P5 for the `dev` preset)
**Dependencies / Risks**: Depends on P5 (PEPPER_ENABLE_SANITIZERS). VS Code's CMake Tools extension recognizes `CMakePresets.json` automatically, making it a de facto VS Code integration story.
**References**: `CMakeLists.txt:1`

---

### P19: Example Programs Never Run in CI

**Problem**

The 28 `.poodle` example files, including three with Python reference implementations (`stress_astar.py`, `stress_dijkstra.py`, `stress_astar_xl.py`), are never run in CI. A regression that changes the output of `sorting.poodle` or breaks `astar.poodle` would go undetected.

**Proposed approach**

Add a smoke test step to `ci.yml` after the Release ctest step (from P3):
```yaml
- name: Run example programs
  if: runner.os == 'Linux' && matrix.compiler == 'gcc'
  run: |
    for f in examples/fibonacci.poodle examples/fizzbuzz.poodle \
              examples/sorting.poodle examples/breeds.poodle \
              examples/closures.poodle examples/astar.poodle \
              examples/dijkstra.poodle examples/hello.poodle; do
      echo "Running $f..."
      ./build-rel/pepper $f || { echo "FAILED: $f"; exit 1; }
    done
```

For correctness validation, create `examples/expected/` with golden output files and use `diff` to verify. Start with the deterministic examples (fizzbuzz, sorting, fibonacci, hello) and skip the stress tests in this step (they are multi-second runs better suited to a scheduled workflow).

**Effort**: Small (10 lines of YAML + golden files for the deterministic examples)
**Dependencies / Risks**: Depends on P3 (Release CI lane). Golden files must be generated once from a known-good build.
**References**: `examples/`, `.github/workflows/ci.yml:56-57`

---

### P20: macOS ASan Deadlock Undocumented in CI

**Problem**

The CI `ci.yml` has no documentation of the confirmed AppleClang 17 / macOS 15 ASan startup deadlock. macOS contributors who follow the build instructions get unrunnable binaries with no explanation.

**Proposed approach**

Add a comment block in `ci.yml` above the macOS configure step:
```yaml
# NOTE: On macOS 15 (Sequoia) with AppleClang 17, the ASan runtime deadlocks
# at startup due to a known dyld shared cache incompatibility. The Debug+ASan
# binaries produced here cannot be executed on macOS 15. Use the Release build
# for local macOS development: cmake -B build-rel -DCMAKE_BUILD_TYPE=Release
# See: https://github.com/[repo]/issues/[n] once the issue is filed.
```

This takes 2 minutes and prevents developer confusion. It should also be added to `CONTRIBUTING.md` once that file exists (P0 dependent).

**Effort**: Small (trivial documentation)
**References**: `ci.yml:21-23`, `CMakeLists.txt:9-15`

---

## Suggested Sequencing

### Phase A — Immediate (v1.2, before Phase 18-19 launch): 1-2 days

These are zero-risk, high-visibility changes that unblock everything else. All are small effort and independent of each other.

1. **P0** — Create `README.md` (transcribe from `.planning/PROJECT.md`)
2. **P12** — Fix `.gitignore` to cover `build*/`
3. **P7** — Add missing keywords to REPL tab-completion
4. **P6** — Persist REPL history (`linenoiseHistorySave`/`linenoiseHistoryLoad`)
5. **P14** — Add `assert`/`abort` to stdlib registry + raise `MAX_STDLIB_MODULES` to 32

### Phase B — CI Infrastructure (v1.2 completion): 1 day

Fix the CI configuration so every lane provides real signal and is documented.

6. **P3** — Add Release CI lane + fix macOS lane (sanitizer-free Release or skip Debug)
7. **P5** — Add `PEPPER_ENABLE_SANITIZERS` cmake option (unblocks P3 macOS fix and P15)
8. **P13** — Add 60-second CTest timeouts
9. **P10** — Add `GIT_SHALLOW TRUE` + SHA pin for Unity FetchContent
10. **P11** — Fix Windows CI (use Ninja or remove unused Ninja install)
11. **P20** — Add ASan deadlock comment to `ci.yml`

### Phase C — CLI and DX (v1.2 completion or v1.3 kickoff): 1-2 days

Improve the user-facing CLI and developer workflow.

12. **P1** — Add `--version` flag with cmake version injection
13. **P8** — Add `pepper check` subcommand
14. **P9** — Add REPL meta-commands (`:help`, `:quit`, stub for `:reset`/`:type`)
15. **P18** — Add `CMakePresets.json`
16. **P15** — Add coverage measurement (CI job + lcov report)

### Phase D — Distribution (v1.3): 2-3 days

Make Pepper installable and discoverable.

17. **P2** — Create `editors/pepper.tmLanguage.json` syntax grammar
18. **P4** / **P17** — CMake `install()` target + GitHub Release workflow
19. **P19** — Register example programs as CI smoke tests with golden output files

### Phase E — Advanced Tooling (v1.3 or v2.0): ongoing

Long-lead items requiring design decisions or substantial implementation.

20. **P16** — `pepper fmt` code formatter (v1.3, large effort)
21. LSP server (`pepper-lsp`) — provides hover types, go-to-definition, inline diagnostics for VS Code and Neovim (v2+ per PROJECT.md)
22. Debugger integration — DAP (Debug Adapter Protocol) server wrapping the `--debug` flag's existing trace output (v2+)
23. Homebrew tap formula — depends on P4 release pipeline being stable for at least one version

---

*All findings in this document are sourced from verified static code analysis of the repository at commit `fdaa0a8`. Build ground truth: 64/64 targets compile clean (zero warnings) on AppleClang 17 / Ninja. Test ground truth: 17/17 tests pass in the sanitizer-free Release build.*
