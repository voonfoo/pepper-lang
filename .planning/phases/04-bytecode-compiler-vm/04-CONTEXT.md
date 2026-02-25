# Phase 4: Bytecode Compiler & VM - Context

**Gathered:** 2026-02-25
**Status:** Ready for planning

<domain>
## Phase Boundary

First end-to-end execution of Pepper programs -- from source code to running output. This phase delivers the bytecode compiler (typed AST to bytecode), a stack-based VM (bytecode execution), the `pepper run` CLI entry point, and `bark()` as the first built-in function producing output. Scope covers primitive types (int, float, bool, str), variable declarations (let/mut), arithmetic/comparison/logical operations, and runtime error handling. Control flow, functions (beyond bark), and collections are separate phases.

</domain>

<decisions>
## Implementation Decisions

### Bytecode design
- Instruction format: Claude's discretion (fixed-width vs variable-length)
- Single unified constant pool for all literal types (ints, floats, strings)
- Source location (line/column) preserved for every instruction, not just statement boundaries
- Include a basic bytecode disassembler accessible via `--disassemble` flag

### Value representation
- Runtime value representation: Claude's discretion (tagged union vs NaN-boxing)
- Strings are reference-counted for deterministic memory cleanup
- String constants are interned (deduplicated) -- identical literals share the same allocation, enabling fast pointer-compare equality
- Fixed-size VM value stack (e.g., 256 or 1024 slots) -- stack overflow produces a clear error

### Runtime errors & diagnostics
- Division by zero is a runtime error (halt with stack trace), not a special value
- Integer overflow is a runtime error (not silent wrapping)
- VM halts on first runtime error (no attempt to continue)
- Runtime error messages use Pepper's dog personality, consistent with compile-time errors
- Full stack traces: function name + file + line number for every frame in the call chain
- Runtime errors show the source line with a caret pointing to the error location (Rust-style)
- Call stack limit: 256 frames -- clear error on stack overflow
- `--debug` flag prints memory diagnostics (allocated object count, stack depth, etc.)

### CLI & invocation
- File extension changed from `.pepper` to `.poodle`
- Primary invocation: `pepper run file.poodle`
- `bark()` output goes to stdout, compile/runtime errors go to stderr
- Minimal flags in Phase 4: `--disassemble` and `--debug`
- Exit codes: Claude's discretion (standard Unix conventions)

### Claude's Discretion
- Instruction format choice (fixed-width vs variable-length opcodes)
- Value representation strategy (tagged union vs NaN-boxing)
- Exit code scheme (standard 0/1/2 or more granular)
- VM value stack size (256 vs 1024 slots)
- Exact disassembler output format

</decisions>

<specifics>
## Specific Ideas

- The `.poodle` extension is a deliberate branding choice -- all references to `.pepper` should be updated to `.poodle`
- Dog personality in runtime errors should match the tone already established in compile-time error messages
- Source snippet display in runtime errors should follow the Rust-style pattern already used in compile errors (format_type_error, format_parse_error)

</specifics>

<deferred>
## Deferred Ideas

None -- discussion stayed within phase scope

</deferred>

---

*Phase: 04-bytecode-compiler-vm*
*Context gathered: 2026-02-25*
