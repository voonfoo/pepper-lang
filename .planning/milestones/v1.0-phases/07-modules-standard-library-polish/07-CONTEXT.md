# Phase 7: Modules, Standard Library & Polish - Context

**Gathered:** 2026-02-25
**Status:** Ready for planning

<domain>
## Phase Boundary

Module system (`retrieve` imports), standard library (math, str, io), stdin input, interactive REPL, and polished error messages with dog-themed personality. This phase makes Pepper usable for real programs.

</domain>

<decisions>
## Implementation Decisions

### Standard Library Scope

#### Math module (moderate)
- Core: abs, min, max, pow, sqrt, floor, ceil
- Trig: sin, cos, tan
- Constants: PI, E
- Random number generation
- Clamping

#### String module (essentials + parsing)
- Text manipulation: trim, upper, lower, contains, starts_with, ends_with, replace, repeat
- Parsing: to_int, to_float, is_numeric, pad_left, pad_right
- Complements existing built-ins (split, join, length)

#### IO module (simple + handle-based)
- Simple functions for common cases: read_file(path) returns full string, write_file(path, content) writes all at once
- Handle-based for advanced use: open(path, mode) returns file handle, read/write/close on handle
- Both APIs available — user picks what fits their use case

#### Stdin input
- `input(prompt)` — prints prompt, blocks for one line, returns string
- User converts to int/float as needed (using str module's to_int/to_float)
- Like Python's input()

### REPL Behavior

#### Prompt and display
- Decorated prompt: `🐕 pepper> `
- Results prefixed with `=> `
- Dog emoji adds personality to the experience

#### Multi-line input
- Auto-detect incomplete expressions (open blocks, trailing colon)
- Continue with `...> ` continuation prompt
- Like Python's REPL behavior

#### Niceties
- Up/down arrow history recall
- Tab completion for variable names, keywords, and module names
- Uses readline or similar library

#### Invocation
- `pepper` with no arguments launches the REPL
- `pepper file.pe` runs the file
- Like Python's invocation model

### Error Message Personality

#### Dog theme level: light touch
- Dog puns in the prefix only: "Ruh-roh!", "Bad fetch!", etc.
- The explanation itself is clear and technical
- Personality without sacrificing clarity

#### Source snippet style: Rust-style underlines
- Show the source line with colored underline/caret pointing to exact error location
- Line numbers in gutter
- Proven, readable format

#### Fix suggestions: yes
- "Did you mean `fetch`?" for typos
- "Expected int, try `to_int()`" for type mismatches
- Actionable and beginner-friendly

#### Color: auto-detect
- Colored output when stdout is a terminal (red for errors, cyan for line numbers, yellow for warnings)
- Plain text when piped/redirected
- Auto-detect via isatty()

### Module System Design

#### Path resolution
- `retrieve abs, max from "math"` — bare names resolve to standard library
- `retrieve greet from "./utils.pe"` — relative paths resolve from importing file
- Simple and predictable

#### Import style: selective
- `retrieve abs, max from "math"` — only named items brought into scope
- Explicit, avoids name collisions
- No wildcard/star imports

#### Exports: everything public
- All top-level definitions in a .pe file are importable
- No export syntax needed
- Keeps things simple for v1

#### Circular imports: error
- Detect circular imports and show the dependency chain: "A imports B imports A"
- Don't try to resolve them — clear error message instead
- Avoids subtle bugs

### Claude's Discretion
- Exact readline/linenoise library choice for REPL
- Random number generation algorithm
- Specific dog pun vocabulary for error prefixes
- Tab completion implementation strategy
- File handle API details (modes, error handling)
- Internal module caching strategy

</decisions>

<specifics>
## Specific Ideas

- REPL prompt with dog emoji (`🐕 pepper> `) gives the language personality at first contact
- Error prefixes like "Ruh-roh!" and "Bad fetch!" — keep the vocabulary small and recognizable
- Module syntax `retrieve X from "Y"` follows Pepper's dog-themed keyword convention
- `input(prompt)` should feel exactly like Python's — zero learning curve for that interaction

</specifics>

<deferred>
## Deferred Ideas

None — discussion stayed within phase scope

</deferred>

---

*Phase: 07-modules-standard-library-polish*
*Context gathered: 2026-02-25*
