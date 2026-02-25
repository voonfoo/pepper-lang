# Project State

## Project Reference

See: .planning/PROJECT.md (updated 2026-02-24)

**Core value:** A working compiled language with dog-themed personality that can compile and run real programs end-to-end.
**Current focus:** Phase 3 in progress: Type Checker

## Current Position

Phase: 3 of 7 (Type Checker) -- COMPLETE
Plan: 2 of 2 in current phase
Status: Phase Complete
Last activity: 2026-02-25 -- Completed 03-02-PLAN.md

Progress: [######....] 43%

## Performance Metrics

**Velocity:**
- Total plans completed: 8
- Average duration: 8min
- Total execution time: 1.13 hours

**By Phase:**

| Phase | Plans | Total | Avg/Plan |
|-------|-------|-------|----------|
| 1. Foundation & Lexer | 3/3 | 30min | 10min |
| 2. Parser & AST | 3/3 | 29min | 10min |
| 3. Type Checker | 2/2 | 9min | 5min |

**Recent Trend:**
- Last 5 plans: 15min, 5min, 9min, 4min, 5min
- Trend: stable/improving

*Updated after each plan completion*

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

### Pending Todos

None yet.

### Blockers/Concerns

None yet.

## Session Continuity

Last session: 2026-02-25
Stopped at: Completed 03-02-PLAN.md (Phase 3 complete)
Resume file: None
