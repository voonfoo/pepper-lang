# Phase 2: Parser & AST - Context

**Gathered:** 2026-02-25
**Status:** Ready for planning

<domain>
## Phase Boundary

Recursive descent parser that consumes the lexer's token stream and produces a correct, complete AST for all Pepper syntax constructs. The parser handles syntax only — no semantic checks, no type validation. Downstream phases (type checker, bytecode compiler) traverse the AST.

</domain>

<decisions>
## Implementation Decisions

### AST node design
- Tagged union: single ASTNode struct with a NodeType enum tag and a union of per-kind data
- Full source location (line, column, span) on every AST node — enables precise error reporting in type checker and runtime
- Arena-allocated arrays for child nodes (parameters, block statements, argument lists) — fits existing arena allocator pattern
- Type annotations parsed into dedicated AST nodes (TypeAnnotation with name and source location) — parser validates syntax, type checker validates semantics

### Error recovery strategy
- Panic-mode synchronization: on error, skip tokens until a sync point (NEWLINE at top indent level, DEDENT, or statement-starting keyword like fn/let/sniff)
- Cap at ~10 errors before giving up — print "too many errors" message to avoid cascading noise
- Rust-style diagnostic format matching the lexer's existing error output (source line + caret indicator)
- Technical error messages for now — dog-themed personality deferred to Phase 7 DX polish

### Syntax coverage scope
- Full AST nodes for ALL Pepper constructs: variables, expressions, functions, control flow, breed, closures — no stubs or placeholders
- `bark()` parsed as a regular function call expression (TOKEN_BARK is a keyword but syntactically it's just a call — type checker/codegen resolves to built-in)
- Trust the lexer's INDENT/DEDENT tokens for block scoping — no redundant indentation validation in parser
- F-string interpolations fully parsed as embedded expressions in the AST now (not deferred to Phase 6)

### Expression precedence
- Pratt parsing (top-down operator precedence) for expression parsing — elegant, extensible, handles unary/binary/postfix naturally
- Range operator `..` parsed as a binary expression at any position (not just loop context) — low precedence, enables future uses
- Left-to-right postfix chaining for calls `()`, indexing `[]`, and member access `.` — `a.b(c)[d]` parses naturally
- Python-like precedence order (highest to lowest): unary (not, -) > multiplicative (*, /, %) > additive (+, -) > range (..) > comparison (<, >, <=, >=) > equality (==, !=) > and > or

### Claude's Discretion
- Specific NodeType enum values and union member naming
- Internal parser helper function organization
- Synchronization point selection details within panic-mode recovery
- AST pretty-printer/debug output format

</decisions>

<specifics>
## Specific Ideas

- Follow Crafting Interpreters patterns for Pratt parsing implementation in C
- Reuse existing arena allocator and dynamic array infrastructure from Phase 1
- Lexer already provides TOKEN_INDENT/TOKEN_DEDENT/TOKEN_NEWLINE — parser treats these as block delimiters analogous to `{`/`}`/`;`

</specifics>

<deferred>
## Deferred Ideas

None — discussion stayed within phase scope

</deferred>

---

*Phase: 02-parser-ast*
*Context gathered: 2026-02-25*
