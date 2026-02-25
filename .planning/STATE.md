# Project State

## Project Reference

See: .planning/PROJECT.md (updated 2026-02-24)

**Core value:** A working compiled language with dog-themed personality that can compile and run real programs end-to-end.
**Current focus:** Phase 7: Modules, Standard Library & Polish -- COMPLETE. All 7 phases done.

## Current Position

Phase: 7 of 7 (Modules, Standard Library & Polish)
Plan: 5 of 5 in current phase
Status: Complete
Last activity: 2026-02-25 -- Completed 07-05-PLAN.md

Progress: [##########] 100%

## Performance Metrics

**Velocity:**
- Total plans completed: 23
- Average duration: 9min
- Total execution time: 3.9 hours

**By Phase:**

| Phase | Plans | Total | Avg/Plan |
|-------|-------|-------|----------|
| 1. Foundation & Lexer | 3/3 | 30min | 10min |
| 2. Parser & AST | 3/3 | 29min | 10min |
| 3. Type Checker | 2/2 | 9min | 5min |
| 4. Bytecode Compiler & VM | 4/4 | 24min | 6min |
| 5. Control Flow & Functions | 2/2 | 18min | 9min |
| 6. Collections, Closures & Breed | 4/4 | 38min | 10min |
| 7. Modules, Stdlib & Polish | 5/5 | 104min | 21min |

**Recent Trend:**
- Last 5 plans: 15min, 25min, 45min, 8min, 11min
- Trend: variable (Plan 07-05 was REPL + CLI polish)

*Updated after each plan completion*
| Phase 07 P05 | 11min | 2 tasks | 11 files |

## Accumulated Context

### Decisions

Decisions are logged in PROJECT.md Key Decisions table.
Recent decisions affecting current work:

- Roadmap: 7 phases following compilation pipeline dependency chain (lexer -> parser -> type checker -> compiler+VM -> control flow+functions -> collections+closures+breed -> modules+stdlib+polish)
- Research: C17 + CMake + Ninja + Unity test framework; zero external dependencies; ASan/UBSan from day one
- 01-01: Used void* DynArray with typed macros instead of code-generating DECLARE_ARRAY
- 01-01: Table uses is_occupied + is_tombstone bools instead of sentinel key values
- 01-01: No TOKEN_HASH -- comments consumed by lexer whitespace-skipping
- 01-02: Synthetic TOKEN_NEWLINE emitted before EOF when source has content and last token was not newline
- 01-02: Track last_type (not just had_token) for accurate synthetic newline logic
- 01-02: r"" and f"" prefix detection happens during identifier scanning (peek for quote after r/f)
- 01-03: Suppress newlines inside parens/brackets/braces (Python-style) for multi-line expressions
- 01-03: Comment-only lines consumed during indentation processing (no tokens emitted)
- 01-03: Synthetic newline suppressed when last_type is TOKEN_EOF sentinel (no real content emitted)
- 01-03: handle_indentation returns TOKEN_EOF sentinel to signal no indentation change
- 02-01: TOKEN_BARK registered as variable prefix in parse rules (bark() parses as regular call)
- 02-01: Pratt precedence matches CONTEXT.md: OR < AND < EQUALITY < COMPARISON < RANGE < TERM < FACTOR < UNARY < CALL
- 02-01: All binary operators left-associative via precedence+1 in infix handler
- 02-01: make_node is static in parser.c (only parser creates nodes)
- 02-01: DynArray-to-arena copy pattern for child lists (avoids dangling pointers)
- 02-02: loop while uses identifier text check (no TOKEN_WHILE); "while" is not a standalone keyword
- 02-02: Loop-range extracts start/end from NODE_BINARY(..) produced by Pratt parser
- 02-02: F-string interpolation uses sub-Lexer + sub-Parser for embedded expressions
- 02-02: Function return type colon disambiguation: type keyword after : means return type; NEWLINE means block start
- 02-02: Breed body reuses parse_block(); block stmts become breed members
- 02-02: consume_newline tolerates EOF/DEDENT as implicit statement terminators
- 02-02: parse() implemented early (plan said Plan 03) for error cap testing
- 02-03: ParseResult struct replaces old ASTNode* + DynArray* signature for cleaner public API
- 02-03: Error array arena-allocated in ParseResult (no caller cleanup needed beyond arena destroy)
- 02-03: format_parse_error takes full source string and walks to Nth line (no internal state dependency)
- 02-03: ast_to_string returns malloc'd copy so caller can free independently of StringBuffer
- 03-01: Symbol table uses array of Table scopes with arena-allocated Symbol* pointers stored as void* values
- 03-01: Type resolution uses TOKEN_*_TYPE token types directly rather than string comparison
- 03-01: Poison propagation centralized at top of check_binary/check_unary before operator-specific logic
- 03-02: Function body uses check_block_stmts (no extra scope push) since check_fn_def already pushes scope for params
- 03-02: bark() registered as built-in with accepts_any=true flag, separate from user-defined functions
- 03-02: Loop range variable defined with is_mutable=false -- assignment to loop var is a compile error
- 03-02: all_paths_return checks NODE_EXPRESSION_STMT recursively (in case return is wrapped in expression context)
- 04-01: Tagged union over NaN-boxing for value representation (debuggability)
- 04-01: Variable-length opcodes (1-3 bytes) matching clox/CPython convention
- 04-01: Global intern table for string deduplication with ref counting
- 04-01: value.h includes strings.h directly (forward-declaring typedef struct fails on GCC)
- 04-02: NODE_ASSIGN emits OP_POP after OP_SET_LOCAL (assignment is always a statement, parser returns it unwrapped)
- 04-02: bark() detected by name matching in emit_call, compiles to OP_BARK opcode (no general call mechanism in Phase 4)
- 04-02: Expression statements emit OP_POP except after bark() (OP_BARK already consumes its argument)
- 04-02: Local variables tracked in flat array with slot indices mirroring runtime stack layout
- 04-03: Pre-condition overflow checks (no UB) for int add/sub/mul/negate
- 04-03: OP_JUMP_IF_FALSE peeks without popping (short-circuit needs value on stack)
- 04-03: Source line extraction walks source string counting newlines (matches format_parse_error pattern)
- 04-03: Debug mode diagnostics to stderr; bark output to stdout
- 04-04: pepper executable uses separate target pepper_exe with OUTPUT_NAME pepper to avoid CMake name collision
- 04-04: Integration test output capture uses freopen with platform-specific stdout restore (CON on Windows, /dev/tty on Unix)
- 04-04: intern_table_init/free called in main.c for string interning lifecycle management
- 05-01: ObjFunction allocated through Obj system with per-function Chunk (clox pattern)
- 05-01: CompileResult returns ObjFunction* instead of Chunk (function-based compilation)
- 05-01: Range loop continue uses forward-jump patching (OP_JUMP to increment) to ensure increment always executes
- 05-01: While loop continue uses backward OP_LOOP to condition (standard pattern)
- 05-01: emit_fetch uses OP_FALSE as void sentinel before OP_RETURN for void functions
- 05-01: Hidden loop end variable uses $end synthetic name to avoid user-name collisions
- 05-01: Checker loop_depth tracking validates sit/stay only inside loops
- 05-02: Top-level script compiler does not reserve slot 0 for function (backward compatibility with existing local indices)
- 05-02: vm_interpret changed to accept ObjFunction* instead of Chunk* for function-based API
- 05-02: OP_FALSE void sentinel before all OP_RETURN instructions (script and function level) ensures pop() always has value
- 05-02: Function parameters at slot 1+ (slot 0 reserved for function itself in child compiler)
- 05-02: Stack overflow at 1024 frames shows last 5 call frames with function names and lines
- 06-01: F-string literal parts handled specially in compiler (no quote stripping) since parser stores raw text segments
- 06-01: OP_INVOKE uses 3-byte encoding: opcode + name_constant + arg_count (clox pattern)
- 06-01: String method dispatch uses name comparison in VM (not vtable) for simplicity in v1
- 06-01: split() deferred to Plan 02 (needs ObjArray); runtime error if called now
- 06-01: UTF-8 codepoint indexing is O(n) per access -- acceptable for v1 per user decision
- 06-01: F-string expression sources arena-allocated to prevent dangling pointers (bug fix from Phase 2)
- 06-02: ElemTypeKind enum in object.h mirrors PepperTypeKind to avoid circular header dependency
- 06-02: Compound PepperType uses union with element_type pointer for TYPE_ARRAY
- 06-02: Empty array literal returns TYPE_ARRAY with NULL element_type; resolved from annotation in check_var_decl
- 06-02: Parser stores TOKEN_LEFT_BRACKET in type_ann.name + inner_type node for array type annotations
- 06-02: Array push() returns array for stack consistency (result OP_POP'd anyway)
- 06-02: OP_ARRAY_NEW byte operand limits literal to 255 elements (sufficient for v1)
- 06-03: Top-level script closure NOT pushed on stack (backward compat with slot indices, ref counting makes GC roots unnecessary)
- 06-03: Checker two-pass extended to nested function bodies (register nested fn signatures before checking body)
- 06-03: Lambda expressions and function type annotations deferred (not needed for core closure capture)
- 06-04: Breed methods compiled as closures with slot 0 reserved for paw (instance), following clox this pattern
- 06-04: Named argument reordering done at compile time via breed field registry; VM receives args in declaration order
- 06-04: Instance fields stored as heap-allocated Value* in Table for flexible field mutation
- 06-04: OP_CLASS carries inline field count and field name constant indices in bytecode stream
- 06-04: Breed field syntax uses bare `name: type` (not `let name: type`), parsed as NODE_PARAM
- 07-01: Added OP_GET_GLOBAL opcode for native function lookup (compiler has no global variable mechanism)
- 07-01: Compiler uses is_native_builtin() to emit OP_GET_GLOBAL for known native names
- 07-01: NativeFn typedef includes VM* for runtime access; ObjNative name NOT owned (static string)
- 07-01: bark() remains OP_BARK; input() uses general ObjNative + OP_CALL mechanism
- 07-02: Diagnostic module uses deterministic hash-based dog prefix selection (sum of first N chars mod 5)
- 07-02: Cross-platform terminal detection: _isatty/_fileno on MSVC, isatty/fileno on POSIX with _POSIX_C_SOURCE 200809L
- 07-02: format_parse_error/format_type_error preserved with same API signatures, delegating internally to format_diagnostic
- 07-02: Created separate test_diagnostic.c to avoid freopen stdout capture conflicts in test_integration.c
- 07-03: Module execution uses fresh temporary VM (mod_vm) to avoid corrupting caller's execution state
- 07-03: Export table built by walking module AST to map declaration names to stack slot indices
- 07-03: Imported names registered as TYPE_ERROR (poison) in checker; check_call propagates poison silently
- 07-03: Module caching via loaded_modules Table keyed by resolved path (prevents re-execution)
- 07-03: Circular import detection via loading_stack array with formatted dependency chain in error message
- 07-03: File extension fallback: try as-is, then .pe, then .poodle for module resolution
- 07-04: NativeEntry has is_constant flag; constants pushed directly as values, not wrapped in ObjNative
- 07-04: Module registry is static array in stdlib.c; individual modules call stdlib_register_module()
- 07-04: Native error reporting via fprintf(stderr) with native_error() helper; checker prevents most type errors
- 07-04: Checker validates stdlib import names at compile time using hardcoded known-name arrays
- 07-04: IO module uses static file handle table (max 64 handles) for open/read/write/close
- 07-05: Linenoise vendored as separate static library (no -Werror); fgets fallback on Windows
- 07-05: compile_repl() skips OP_POP for top-level expressions, returns expression value directly via OP_RETURN
- 07-05: Type checker skipped in REPL mode v1 (no cross-input state tracking for globals)
- 07-05: VM stores last_result/has_last_result for REPL expression display after script return
- 07-05: CLI accepts .poodle and .pe without warning; direct file invocation without 'run' subcommand
- [Phase 07]: Linenoise vendored as separate library; compile_repl preserves expression values; REPL skips checker v1

### Pending Todos

None yet.

### Blockers/Concerns

None yet.

## Session Continuity

Last session: 2026-02-25
Stopped at: Completed 07-05-PLAN.md -- Phase 7 complete, all 23 plans executed
Resume file: None
