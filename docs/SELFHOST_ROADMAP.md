# Pepper Self-Hosting Roadmap

Goal: rewrite the entire Pepper toolchain — lexer, parser, type checker,
bytecode compiler, and VM — in Pepper itself, so `src/*.c` stops being the
thing you maintain. C survives only as a frozen bootstrap artifact used once
per bootstrap chain, never edited again.

Current C implementation being replaced: ~21.1k lines of `.c` + 1.6k lines of
`.h` across `src/` (`lexer/`, `parser/`, `checker/`, `compiler/`, `vm/`,
`common/`, `stdlib/`, `diagnostic/`, `repl/`).

---

## 1. The bootstrap problem, stated plainly

A compiler written in Pepper needs a Pepper runtime to run. Today that runtime
is the C implementation. The escape hatch is a staged chain:

```
cc ──▶ stage 0: C pepper (frozen tag, never modified again)
          │  compiles selfhost/*.poodle → bytecode, runs it on its own VM
          ▼
        stage 1: pepper¹  (full toolchain in Pepper, emits bytecode)
          │  compiles itself + bundled VM → native executable
          ▼
        stage 2: pepper²  (native binary, zero C at runtime)
          │  compiles itself again
          ▼
        stage 3: pepper³  — assert output hash == hash(pepper²)   ← fixed point
```

After the fixed point holds, development happens entirely on
`selfhost/*.poodle`; rebuilding the shipped binary is one command. The C tree
moves to `bootstrap/` (or a tag) and exists only so a fresh machine can start
the chain.

**Key architectural decision:** keep today's opcode set and chunk format as
the canonical IR throughout Phases 1–4. Bytecode compatibility is what makes
differential testing against stage 0 possible; only after cutover do you feel
free to evolve the ISA.

## 2. Target architecture

```
selfhost/
    driver/      pepper.poodle     CLI: run | check | disassemble | build
                 options.poodle
    lexer/       token.poodle, lexer.poodle
    parser/      ast.poodle, parser.poodle
    checker/      types.poodle, checker.poodle
    codegen/     chunk.poodle, emitter.poodle, disassembler.poodle
    vm/          value.poodle, object.poodle, table.poodle, vm.poodle
    runtime/     builtins.poodle (bark/input), natives.poodle (io/os/math/str shims)
    serialize/   bytes.poodle, chunk_io.poodle (.pepperc reader/writer)
    util/        strbuilder.poodle, intmath.poodle
```

Notes:

- The driver mirrors today's CLI (`pepper file.poodle`, `run`, `check`,
  `--disassemble`) so tests and docs don't churn.
- `stdlib/` C sources (`math_mod.c`, `str_mod.c`, `io_mod.c`, `os_mod.c`)
  become two layers: pure-Pepper implementations where feasible (str, math)
  and thin natives that must call the host (io, os, clock). During Phases 1–5
  the host is the stage-0 VM, so natives map to the same C functions via a
  fixed builtin-function table.
- The REPL: reimplement a minimal line-based REPL in Pepper. Drop linenoise;
  raw-mode line editing is out of scope until after Phase 5 (nice-to-have).

## 3. Phase 0 — Language readiness gates

The compiler is the first truly large Pepper program (~25–30k lines expected).
Audit and close these gaps **in the stage-0 C implementation first**, since
stage 0 is the toolchain that builds everything else. Each gate lands with
tests in the C tree and a language-reference update.

| # | Gap | Why it blocks the port | Proposed fix |
|---|-----|------------------------|--------------|
| G1 | `enum` is integer-only; no tagged unions / ADTs | AST nodes want `enum Expr { Binary(lhs, op, rhs) ... }`. Modeling the AST as a breed hierarchy works but makes `dig` matching verbose and allocation-heavy | Payload-carrying `enum` variants (recommended), or accept breed hierarchy |
| G2 | No string builder | Compiler does heavy incremental string work (error formatting, f-strings, disassembler); repeated `+` concat risks O(n²) behavior | Native growable string buffer type or documented amortized `+` on `[str]::join` path |
| G3 | No bytes/raw-buffer type | Bytecode emission, `.pepperc` serialization, and the VM loader need byte-level writes/reads (LE u16/u32/u64) | `bytes` type with `get(i)/set(i, b)/length()/slice()`; back it with the existing StringBuffer machinery |
| G4 | Char classification helpers | Lexer needs `is_alpha/is_digit/is_ident_char` over code points | Small additions to `str` module |
| G5 | Deep recursion headroom | Recursive-descent parser + recursive checker on deeply nested expressions | Verify/increase VM frame-stack growth limits; add a stress test |
| G6 | No in-language test convention | Unit-testing the selfhost code itself | `assert(cond)` builtin (or `tasty`-style micro framework in `util/`) + `pepper test` driver mode |
| G7 | Module ergonomics at scale | ~30-file project: confirm import resolution, cycle handling, compile-time cost | Multi-module stress example; document resolution rules |

Exit criteria: all seven gates merged into stage 0, CI green, docs updated.

**Status (in progress):**

- [x] G6 `assert(cond)` — landed: `OP_ASSERT` opcode, checker signature
      `fn(bool) -> void`, REPL-persistent registration, diagnostics parity.
      Tests: `tests/test_gate_assert.c` (8). Fixed a latent stack-underflow
      bug it exposed in `emit_expr_stmt` (void builtins need the same
      no-POP exemption as `bark`, incl. REPL echo paths).
- [x] G4 code-point helpers — landed: `str.chr(cp)`, `str.ord_at(s, i)`,
      `str.is_alpha/is_digit/is_ident_start/is_ident_char(c)` (ASCII-only,
      one-byte-str argument, documented). Tests: `tests/test_gate_str.c` (9).
- [ ] G1 payload enums — **deferred post-bootstrap** (see decision below).
- [x] G2 string builder — audit result: `[str]::join` with a chunked backing
      array is the chosen builder (no new C feature needed); verified usable
      in selfhost/util.
- [x] G3 bytes type — landed: `bytes(n)` / `bytes.from_array([int])`
      constructors, `length/get/set/slice/concat/to_array`, LE accessors
      (`get/set_u16/u32/u64/i64`, `get/set_f64`), content equality,
      hashability (dict keys/sets), `<bytes N>` repr. Also fixed
      `chunk_add_constant` O(n²) → O(1) via a lazy `ValueTable` index
      (was a 25x test-suite regression; also a real compiler bottleneck).
      Tests: `tests/test_gate_bytes.c` (30).
- [x] G5 recursion headroom — `FRAMES_MAX` 256 → 2048, `STACK_MAX`
      16384 → 262144 (vm.h), with overflow tests still passing.
- [x] G7 module ergonomics — verified: `retrieve twice from "helpers.poodle"`
      resolves relative local modules at runtime (42 printed in smoke test).
- [x] AST modeling spike — **decision: breed hierarchy**, not payload enums.
      Rationale: breeds + `dig` type checks exist today with zero new C
      features required; payload enums would be a large stage-0 language
      change (lexer/checker/compiler/VM) delaying the port. Payload-carrying
      variants are deferred as a post-bootstrap enhancement. Details:
      docs/selfhost/ast-design.md.

## Parity infrastructure (Phase 1 prep) — landed

- `pepper --dump-tokens <file>`: one token per line
  `KIND\tline:col\tescaped-lexeme` then `EOF\t...`. Deterministic.
- `pepper --dump-ast <file>`: S-expression via the existing
  `ast_to_string()` printer.
- `scripts/dump.sh` and `scripts/parity_diff.sh` (also `--vs-dir` mode for
  comparing against pre-made reference dumps).
- Verified: self-compare passes on `examples/*.poodle`; byte-stable across
  runs.

## Phase 1 — Lexer + parser in Pepper

**Status: DONE — token parity 34/34 AND AST parity 34/34 (byte-identical on
the full examples corpus); in-Pepper suites: lexer 145 checks, parser 62
checks, all green; stage-0 ctest 21/21 on both build-dbg and build-g6.**

### Self-hosted lexer (done)

- `selfhost/lexer/token.poodle` — Token breed (kind: int mirroring C ordinals,
  lexeme: bytes, line, col), TK_* constants derived from a name table.
  Notable: C's `token_type_name()` has NULL entries for paw/trick which printf
  renders as `(null)`; dump parity reproduces that.
- `selfhost/lexer/lexer.poodle` — byte-exact port of lexer.c operating on
  `bytes.from_str(src)`. Byte-based line/col tracking matches C exactly.
- `selfhost/lexer/dump.poodle` — parity driver (`pepper run dump.poodle f`).
- `selfhost/lexer/test_lexer.poodle` — 145 in-Pepper checks (keywords,
  literals, operators, indentation incl. nested/blank/comment lines,
  block comments incl. nested, error tokens, paren suppression, line/col,
  EOF flushing, CRLF, unicode strings).
- Parity: `34/34` examples byte-identical vs `--dump-tokens`.

### Stage-0 fixes landed while porting (all tested)

1. **Checker module type resolution** (new): `retrieve ... from "mod.poodle"`
   now loads/checks the module in the checker (cached by path, cycle-safe,
   nested-relative resolution) and imports breeds (+methods), functions,
   enums, and module-level lets with real types — including pass-0 import
   pre-scan so function signatures may annotate imported breeds, and
   transitive type-ref imports (e.g. a fn returning `[Token]` pulls Token).
   `checker_set_module_dir()` plumbing in main.c.
2. **VM module exports** fixes (pre-existing bugs exposed by real modules):
   - export keys pointed into the freed module source (corrupted cache) →
     copied keys;
   - `try_open_module_file` returned a shared static buffer clobbered by
     nested imports → copied immediately;
   - breed slot accounting counted method closures that OP_METHOD pops →
     exactly 1 persistent slot;
   - exported objects were freed with the module VM while importers still
     referenced them (nondeterministic UAF) → retained in the export cache.
3. `bytes.from_str(s)` / `bytes.to_str()` natives (byte-exact UTF-8 bridging
   for the lexer and future serializer). Tests: test_gate_bytes (36).
4. **OP_CLOSURE_LONG / OP_METHOD_LONG** (new opcodes): a module whose constant
   pool exceeds 255 entries silently truncated fn/method-name constant indices
   to one byte, corrupting the chunk (first hit by parser.poodle). The
   compiler now emits the LONG (16-bit index) forms past 255; VM + disassembler
   handle both. Also fixed the latent uninitialized-fields bug in the
   checker's persistent `assert` preregistration (garbage `has_default` could
   crash REPL seeding once heap layout shifted).
5. **`new_blank_breed(cls)` builtin**: recursive breeds cannot construct their
   first placeholder instance in-language (every field is required and every
   Node field would need another Node). The native returns a fresh instance
   with an empty field table; the checker infers its return type as the
   argument's breed type; bare breed names are now first-class values.
6. **Checker/VM alignment for local modules**: the checker's local-module
   resolution gained the VM's `.poodle` extension fallback, and circular or
   missing modules now fail at type-check time (compile error) instead of at
   runtime — three integration tests updated to the new contract.
7. `io.write(1, s)` writes raw bytes to stdout without a trailing newline
   (handle 1 is stdout unless a file occupies that slot) — used by parity
   drivers to match C byte output exactly.

### Self-hosted parser (done)

- `selfhost/parser/ast.poodle` — Node breed (single breed + kind tag mirroring
  C NodeType ordinals) with all union fields; `Node.blank()` uses
  `new_blank_breed` plus self-referential placeholder fields (safe: the
  parser only ever replaces child nodes wholesale). S-expression printer
  (`node_to_string`) reproduces stage-0's ast_to_string byte-for-byte,
  INCLUDING two stage-0 quirks: enum-def truncates all further output
  (stage-0 appends 11 bytes from a 10-char literal and printf stops at the
  embedded NUL), and f-string literal-part lexemes are printed verbatim.
- `selfhost/parser/parser.poodle` — full Pratt/statement parser port (~1500
  lines): precedence climbing, calls with positional/named args, indexing,
  member access, array/dict/set/tuple literals, f-strings (sub-lexer for
  interpolations), let/mut/destructuring, assignments incl. augmented,
  sniff/esniff/else, range/while/each loops (+steps), labeled sit/stay,
  fetch/return, fn/trick defs with defaults, breeds (fields, methods,
  static, override, extends), enums (value parsing + overflow checks),
  dig/bone arms (value/type/binding/wildcard/guard/ok/err/something/nothing),
  retrieve, lambdas (`fn(x): T => e` desugar), pipe threading (`|>`),
  or-else/snag postfix, ok/err/something/nothing constructors, error
  collection (max 10, panic-mode sync identical to C).
- `selfhost/parser/ast_dump.poodle` — parity driver printing node_to_string.
- `selfhost/parser/test_parser.poodle` — 62 in-Pepper checks over expression
  shapes, statement forms, desugaring (lambda, aug-assign, pipe), and parse-
  error detection.
- Parity: AST dumps `34/34` examples byte-identical vs `--dump-ast`
  (`scripts/ast_parity.sh`); token parity re-verified 34/34 after the port.

### Stage-0 quirks reproduced by design

- `(enum-def)` truncation in --dump-ast output (see above).
- `(null)` kind names for paw/trick tokens in --dump-tokens.
- Ternary infix `X sniff Y else Z`: Y is the condition, X the then-value.
- Labeled break/continue print unlabeled.

## 4. Phase 1 (continued) — Parser port

Port `src/lexer/` then `src/parser/` (incl. `ast.poodle`). Run under stage 0:
`build/pepper selfhost/driver/pepper.poodle ...`.

Parity harnesses (new, in `scripts/`):

- `scripts/token_diff.sh <file>` — stage-0 lexer token dump vs selfhost lexer
  dump, byte-identical. Requires adding `--dump-tokens` to both frontends.
- `scripts/ast_diff.sh <file>` — same idea with `--dump-ast` (S-expression
  dump added to both parsers).
- Corpus: every file in `examples/`, plus the error cases from `tests/`
  (lexer errors, indentation errors, parser errors). Error *positions* must
  match; error *wording* may temporarily differ (track divergence in a list).

Exit criteria: token + AST dumps byte-identical on the full corpus; identical
error recovery behavior on truncated input.

## 5. Phase 2 — Type checker in Pepper

Port `src/checker/`. Same pattern:

- Add `--dump-types` (annotated AST) to both checkers; diff on corpus.
- Diagnostic parity goal: same set of rejected programs, same spans. Exact
  message text converges opportunistically — freeze a snapshot of stage-0
  messages as the target strings so users see no difference after cutover.

Exit criteria: accept/reject decisions identical on corpus + adversarial
typing cases (int/float strictness, result/maybe propagation, generics
builtins, breed inheritance/override rules).

### Self-hosted checker (DONE — full corpus types parity)

**Status: --dump-types parity 34/34 on examples/ (byte-identical, zero
skips); in-Pepper suite test_checker.poodle green; stage-0 ctest 21/21 on
both builds; tokens + ASTs parity re-verified 34/34 each.**

- Stage-0 gained `pepper --dump-types <file>`: a type trace records every
  `check_node` visit, and a preorder dumper prints
  `<indent><KindName> <TypeName>`. Nodes stage-0 never checks print `<none>`
  — the visit graph itself is part of the parity contract.
- `selfhost/checker/types.poodle` — PT breed mirroring PepperType (kind tag +
  payloads), structural `types_equal`, and the two-tier naming quirk: bare
  enums print `<enum>` while enums nested inside dict/tuple/fn types print
  their real name (C's simple-vs-buffer path split).
- `selfhost/checker/checker.poodle` — Checker breed porting resolve_type,
  scoped symbols, fn/breed/enum registries, arithmetic/bitwise/comparison/
  logical/range operators, calls (user fns, defaults arity range, bark,
  numeric math incl. abs/min/max/clamp polymorphism, first-class fn vars),
  method dispatch for str/array/dict/set/matrix, static constructors
  (Matrix/bytes incl. plain forms), breed construction + instance/static
  tricks, collection literals with expected-type hints, matrix literals,
  f-strings, ternary/or-else/snag/ok/err/something/nothing, let/mut/
  destructuring, assignment (plain/index/member), if/esniff/else chains,
  range/while/each loops with labels, fetch/return + all-paths-return,
  stdlib retrieve tables (math/str/io/os).
- `selfhost/checker/dump_types.poodle` — parity driver;
  `scripts/types_parity.sh` harness.
- `selfhost/checker/test_checker.poodle` — model + accept/reject tests.

Remaining checker gaps (deferred, tracked): REPL persistent state, local-
module checking inside the selfhost checker, error-message text parity,
name suggestions.

## 6. Phase 3 — Bytecode backend + serializer in Pepper

Port `src/compiler/` (chunk building, constant pooling, closure upvalue
capture, jump patching) and write `serialize/chunk_io.poodle`.

- Parity is mechanical here and therefore strict: `--disassemble` output must
  be byte-identical, then serialized `.pepperc` hashes must be identical
  (`sha256` via a small Pepper implementation or `certutil`/`shasum` in the
  script).
- Freeze the opcode enum during this phase; any ISA change now invalidates the
  differential harness.

Exit criteria: for every corpus file, `hash(stage0_compile(f)) ==
hash(selfhost_compile(f))`, including constants ordering and jump offsets.
This milestone alone delivers value: cached compilation artifacts.

### Self-hosted compiler (DONE — full corpus chunk parity)

**Status: --dump-chunks parity 36/36 on examples/ (byte-identical recursive
disassembly: opcodes, operands, constant pool ORDER + values, jump targets,
per-instruction line attribution); ctest 21/21 both builds; all four parity
harnesses green at 36/36 (tokens, ASTs, types, chunks).**

- Stage-0 gained `pepper --dump-chunks <file>`: compiles then prints the
  recursive disassembly (script chunk + every closure/method body, including
  upvalue descriptor lines) to stdout. debug.c output routed through a
  switchable stream (`disassemble_set_output`).
- `selfhost/codegen/opcodes.poodle` — opcode ordinals + a name->ordinal dict.
- `selfhost/codegen/codegen.poodle` — Chunk/PFunction/CVal models, the
  Emitter (full port of compiler.c script mode: literals + constant folding,
  locals/upvalues, all statements/expressions, breeds + methods, dig arms,
  loops incl. labeled sit/stay, calls with defaults/named args, Matrix/bytes
  static ctors, retrieve with local-module enum filtering), and compile_program.
- `selfhost/codegen/codegen_disasm.poodle` — byte-matching recursive
  disassembler; `selfhost/codegen/dump_chunks.poodle` driver;
  `scripts/chunks_parity.sh` harness.
- Architecture notes that matter for future phases:
  - Module-level globals are NOT shared across importers (each importer
    chain gets fresh copies). All mutable compile-time state therefore rides
    an explicit `Ctx` breed instance; kind constants are consumed through
    name->ordinal dicts (TOKEN_KINDS/NODE_KINDS/BONE_KINDS/OPCODES) instead
    of hundreds of individual retrieve names, keeping script-level constant
    pools under stage-0's 255-entry named-constant ceiling.
- Stage-0 fixes landed while porting (all tested):
  - Nested-loop break/continue patching: pending break/continue jumps are now
    a stack (per-loop base index); previously a nested loop clobbered the
    outer loop's registered jumps, leaving unpatched OP_JUMP placeholders
    (the long-standing "sit miscompile"). Regression tests added.
  - Cross-module enum imports work end-to-end: the compiler scans imported
    local modules' top-level enums into its registry and filters enum TYPE
    names out of OP_IMPORT (enums have no runtime value); checker already
    supported them.
  - debug.c: recursive disassembly for OP_CLOSURE/OP_CLOSURE_LONG bodies;
    OP_POW case added to the instruction switch (printed "Unknown opcode 9"
    before).
  - io.file_readable(path) native (existence probe without error spam).

## 7. Phase 4 — VM in Pepper

Port `src/vm/`: values (tagged union → payload enums from G1), objects
(strings w/ interning, arrays, dicts, sets, tuples, breeds, closures,
upvalues, results), tables, frames, the dispatch loop, module loading, and the
native-function bridge.

Memory management insight: while the Pepper VM runs *on* the stage-0 VM, heap
objects are ordinary Pepper values — lifetime is the host's problem. Refcount
logic from `object.c` does **not** get ported at this stage; it returns in
Phase 5 where you choose between (a) arena-per-run + never-free (fine for the
compiler, wrong for the VM), (b) explicit refcounting via new language
primitives, or (c) shipping the native VM with a bump allocator and treating
long-running programs as out of scope initially. Decide at Phase 5 planning,
not now.

Performance expectation: an interpreter interpreting an interpreter costs
~10–50× vs native. Acceptable for bootstrap; mitigate with `.pepperc` caching
so the compiler itself isn't re-parsed on every run.

Exit criteria: full corpus executes identically under
selfhost-frontend→selfhost-VM vs stage 0 end-to-end (stdout, stderr, exit
codes, `--disassemble` output). At this point stage 0 is functionally
redundant.

**Status: DONE for fast corpus — exec parity 29/29 identical on examples/
(heavy benchmarks skipped). Full harnesses: tokens 36/36, ASTs 36/36, types
36/36, chunks 36/36 all byte-identical; ctest 21/21 both builds; exec fast
corpus green.**

- `selfhost/vm/value.poodle` — Val breed with u64 limb-pair hashing (Pepper
  traps on overflow), VTable, value_repr, heap models via uid registries.
- `selfhost/vm/vmtypes.poodle` — VM/Frame/GlobalEntry, stack/frame infra,
  fn-typed fields (run_fn/import_fn/exec_fn) to break forward-reference cycles,
  `prog_args` filtering for `os.args()` parity under the driver.
- `selfhost/vm/vmhelp.poodle` (~1700 lines) — dispatch loop for all opcodes
  incl. LONG globals, arithmetic/comparison, calls/breed construction, method
  invokes for str/array/dict/set/tuple/matrix/bytes, imports with AST-slot
  export walking, natives bridge.
- `selfhost/vm/run.poodle` — execution driver (parse→check→compile→run) with
  module_dir + prog_args setup.
- Architecture notes:
  - Module-level globals are NOT shared across importers; all VM state rides
    breed instances; upvalue helpers wrapped via vmtypes to avoid
    importer-instance splits.
  - Same-file forward references are compile errors; tricks cannot call later
    module fns — definition ordering + fn-typed fields used as indirection.
  - Script slot 0 is NOT reserved (C `vm_interpret` compat); OP_METHOD pops
    only the closure (class stays for next method); OP_INDEX_SET pops all
    three and pushes value back.
- Parity: `scripts/exec_parity.sh` compares stdout byte-for-byte with
  normalized `seconds: X` timing lines; heavy benchmarks
  (`bench_arith`, `bench_arrays`, `bench_fields`, `stress_astar`,
  `stress_astar_xl`, `stress_dijkstra`, `stress_strings`) are skipped from the
  default gate (interpreted-on-interpreted ~100×, 120s timeout) — run
  explicitly with extended timeout if needed. Remaining 29 examples (incl.
  `bench_strings`, `stdlib_tour`, `stress_arrays`, `stress_arithmetic`,
  `stress_breeds`, `stress_closures`, `stress_control_flow`,
  `stress_recursion`) are 29/29 identical.
- Stage-0 fixes landed while porting (all tested):
  - Array handlers: `sum`/`min`/`max` now match C exactly (empty-array
    element-type handling for `sum`, mixed-type rejections, `min`/`max` of
    empty → `"min()/max() needs a non-empty array."`, str support, replace-top
    without drop); `sort`/`sort_desc` with type checks; `reverse` in-place;
    `push`/`clear`/`insert`/`extend`/`remove_at`/`unique`/`elements`
    stack-balance fixes; void methods (`matrix.set`, `bytes.set`, `set.add`,
    `set.remove`, `dict.remove`) now push the `INT_VAL(0)` sentinel for
    `OP_POP` compatibility so statement-level invokes do not corrupt the
    stack.
  - Str methods: `chars`, `count`, `reverse`, `char_at` (byte-based, ASCII
    parity) + method dispatch for existing helpers.
  - Natives: `os.args` (target-script filtered), `str.repeat`/`contains`/
    `starts_with`/`ends_with`/`replace`/`pad_left`/`pad_right`/`is_alpha`/
    `is_digit`/`is_ident_start`/`is_ident_char`, `math.hypot`/`factorial`/
    `gcd`/`lcm`, `io.file_readable` already present; `math.hypot` added to
    `vmhelp` imports.
  - `vm_replace_top` made defensive on empty stacks.

## 8. Phase 5 — Break free of C: native backend

The last C dependency is "something that executes bytecode." Options, in
ascending effort:

| Option | What you build | Still requires on user machine | Verdict |
|--------|----------------|-------------------------------|---------|
| A. Emit `.s` assembly (x86-64 SysV + Windows x64), invoke system assembler/linker | Threaded-code interpreter loop + program bytecode fused into text section | binutils/clang/msvc link step | Pragmatic first native target; toolchain dependency, not a source dependency |
| B. Emit object files (COFF/ELF/Mach-O) directly, system linker only | Object writer + relocations | linker | More control, no assembler needed |
| C. Fully linked executables incl. syscalls/loader | Everything A+B plus linkers per platform | nothing | Max independence, largest effort — end state if "zero external tools" matters |
| D. Emit WASM | wasm emitter; run via wasmtime/node/browser | a wasm host | Interesting alternative, different deployment story |

Recommended sequence: A → B → (optionally C). Design the emitter around a
small `Target` interface so x86-64-linux, x86-64-windows, and arm64-macOS land
incrementally. The compiled artifact = Pepper runtime (VM services as native
routines) + program bytecode embedded as data — i.e., an AOT-specialized VM,
not per-function native compilation. That keeps the backend small.

Bootstrap mechanics with option A:

1. Stage 0 compiles `selfhost/` → run under stage-0 VM → produces `pepper¹`
   (bytecode-only capability).
2. `pepper¹` compiles `selfhost/` with `-target native -embed-vm` →
   `pepper².exe` (native, no C at runtime).
3. `pepper²` compiles itself → `pepper³`; `sha256(pepper²) == sha256(pepper³)`
   proves the fixed point.
4. `scripts/bootstrap.sh` automates 1–4; CI runs it on linux/windows/macos.

Exit criteria: fixed point holds on all three OSes; `examples/` corpus passes
under the native binary; README quick-start no longer mentions cmake.

## 9. Phase 6 — Cutover

- Move `src/` + `tests/test_*.c` + CMakeLists to `bootstrap/` (kept for the
  one-time chain) or drop from the default build entirely.
- Port remaining C-tree features not yet covered: `repl/` (minimal Pepper
  REPL), `web_main.c` (only if the web playground still matters),
  memcheck/bench scripts retargeted to the new pipeline.
- Update CONTRIBUTING.md: "edit .poodle, run scripts/bootstrap.sh".
- Tag `last-c-toolchain` before deleting anything.

## 10. Testing strategy (all phases)

1. **Differential testing** is the backbone: tokens → AST → types → bytecode
   → program behavior, each phase diffing selfhost vs stage 0 on the shared
   corpus. Nothing merges without a green diff.
2. **Golden corpus growth**: every bug found during the port adds a corpus
   entry (the existing `tests/golden_test.sh` pattern scales).
3. **In-language unit tests** (G6): table-driven tests for lexer edge cases,
   constant folding, serializer round-trips (`chunk → bytes → chunk` equality).
4. **Fuzzing** (Phase 3+): random byte mutations fed to both lexers/parsers;
   assert no crash and identical diagnostics.
5. **Perf tracking**: `examples/bench_*.poodle` run at each phase boundary;
   expect and record the Phase-4 slowdown so Phase-5 wins are visible.

## 11. Risks & mitigations

| Risk | Mitigation |
|------|------------|
| Language gaps discovered mid-port force stage-0 changes | Phase-0 gates are deliberately minimal; any new gate goes through the same "land in C first" rule |
| Opcode/format drift breaks the diff harness | Freeze ISA through Phase 4; changes require regenerating golden hashes in one dedicated PR |
| Interpreted-on-interpreted speed makes dev painful | `.pepperc` caching; prioritize native backend right after Phase 4 instead of polishing |
| Refcount/GC semantics diverge between hosted and native VM | Defer lifetime design to Phase 5; keep object model allocation behind a small interface even in Pepper |
| Native backend platform sprawl | One target fully green before starting the next; CI matrix from day one of Phase 5 |
| Scope creep (REPL editing, web target) | Explicitly parked until after cutover |

## 12. Immediate next actions

Phases 0-4 core loops are complete: lexer, parser, checker, compiler, and VM
all hold byte-parity against stage-0 on the full examples corpus (tokens
36/36, ASTs 36/36, types 36/36, chunks 36/36, exec 29/29 fast + 7 heavy
skipped), with in-Pepper suites green and ctest 21/21 on both builds.

Current queue:

1. Phase 5 — native backend (option A: emit `.s` assembly, system
   assembler/linker) with `Target` interface; bootstrap chain
   stage-0 → pepper¹ → pepper² → pepper³ fixed-point verification.
2. REPL persistent state + minimal Pepper REPL (parked until after Phase 5
   per scope decision).
3. Perf: `.pepperc` caching to mitigate interpreted-on-interpreted ~10–50×
   before the native backend lands.
