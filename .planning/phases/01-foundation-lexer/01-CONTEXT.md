# Phase 1: Foundation & Lexer - Context

**Gathered:** 2026-02-24
**Status:** Ready for planning

<domain>
## Phase Boundary

Cross-platform build system (CMake), core C infrastructure (data structures, memory model, test harness), and a fully-tested indentation-aware lexer that tokenizes all Pepper source code. The lexer produces INDENT/DEDENT tokens for the parser (Phase 2) to consume.

</domain>

<decisions>
## Implementation Decisions

### Project Structure
- Top-level directory: `pepper-lang`
- Component-based source layout: `src/lexer/`, `src/parser/`, `src/vm/`, etc.
- Each component gets its own directory with `.c` and `.h` files
- GitHub Actions CI from day one — test on Windows, Linux, macOS
- Test location: Claude's discretion

### Indentation Rules
- Spaces only — tabs are rejected with a warning ("tab character found, Pepper uses spaces")
- 4 spaces per indentation level, strictly enforced
- Blank lines inside indented blocks are ignored (do not affect indentation state)
- Trailing whitespace is silently stripped (no error, no warning)
- Mixed indentation (tabs + spaces) is an error

### Token Design — Number Literals
- Decimal integers: `42`, `1000`
- Floating-point: `3.14`, `0.5`
- Hexadecimal: `0xFF`, `0x1A`
- Binary: `0b1010`, `0b11110000`

### Token Design — String Literals
- Double quotes only: `"hello"` (no single-quote strings)
- Multi-line strings with triple double quotes: `"""..."""`
- Raw strings: `r"no\escapes\here"`
- Escape sequences: `\n`, `\t`, `\\`, `\"`, `\0`, `\r`, `\uXXXX`, `\UXXXXXXXX`

### Token Design — Identifiers
- Standard rules: `[a-zA-Z_][a-zA-Z0-9_]*`
- Keywords are reserved — cannot be used as identifiers

### Error Handling
- Plain error messages in Phase 1 (dog-themed personality deferred to Phase 7)
- Error location includes line number, column number, and source snippet with caret pointing to error
- Lexer reports multiple errors per file (skips past bad tokens and continues scanning)
- Warnings for suspicious patterns: tab characters, unusual whitespace

### Claude's Discretion
- Test file placement (alongside source or separate tests/ directory)
- Exact CMake configuration and build structure
- Arena allocator implementation details
- Core data structure implementations (dynamic array, hash table, string interning)
- Memory management strategy for lexer phase

</decisions>

<specifics>
## Specific Ideas

- Indentation model follows Python 3's strict approach (spaces only, consistent width)
- Error reporting should show the offending source line with a caret (`^`) pointing to the exact column, like Rust's compiler output
- Lexer should be resilient — encountering an error doesn't stop tokenization

</specifics>

<deferred>
## Deferred Ideas

None — discussion stayed within phase scope

</deferred>

---

*Phase: 01-foundation-lexer*
*Context gathered: 2026-02-24*
