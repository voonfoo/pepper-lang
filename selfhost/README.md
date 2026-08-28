# selfhost/ — the Pepper-in-Pepper toolchain

Goal (docs/SELFHOST_ROADMAP.md): rewrite the lexer, parser, type checker,
bytecode compiler, and VM in Pepper itself, replacing `src/*.c`.

Layout (per roadmap §2):

- `driver/` — CLI entry point (`pepper.poodle`, `options.poodle`): `run`,
  `check`, `disassemble`, `build` subcommands mirroring today's CLI.
- `lexer/` — `token.poodle`, `lexer.poodle`: source text → token stream.
- `parser/` — `ast.poodle`, `parser.poodle`: tokens → breed-hierarchy AST
  (see docs/selfhost/ast-design.md).
- `checker/` — `types.poodle`, `checker.poodle`: type checking + diagnostics.
- `codegen/` — `chunk.poodle`, `emitter.poodle`, `disassembler.poodle`:
  AST → bytecode chunks (opcode set frozen through Phase 4).
- `vm/` — `value.poodle`, `object.poodle`, `table.poodle`, `vm.poodle`:
  bytecode interpreter.
- `runtime/` — `builtins.poodle` (bark/input), `natives.poodle`
  (io/os/math/str shims mapping to the host).
- `serialize/` — `bytes.poodle`, `chunk_io.poodle`: `.pepperc` reader/writer.
- `util/` — `strbuilder.poodle`, `intmath.poodle`, `testutil.poodle`:
  shared helpers (string assembly, LE bytes math, assert-based tests).

Smoke test (from repo root):

    build-g6/pepper.exe selfhost/util/smoke.poodle