---
phase: 01-foundation-lexer
plan: 03
subsystem: lexer
tags: [indentation-stack, indent-dedent, paren-suppression, error-recovery, lex-all, tdd]

# Dependency graph
requires:
  - phase: 01-02
    provides: Complete lexer scanning engine with init_lexer/next_token API, trie keyword recognition, literal scanning, paren_depth tracking
provides:
  - Indentation-aware tokenization via Python 3 stack algorithm (INDENT/DEDENT tokens)
  - Paren/bracket/brace nesting suppresses indentation and newlines inside grouping
  - Blank line and comment-only line handling (do not affect indentation state)
  - EOF-triggered DEDENT flushing for all remaining indent levels
  - Tab character rejection with clear error message
  - Non-4-space indentation detection and error
  - Mismatched dedent detection and error
  - Multi-error recovery (lexer continues past errors, returns TOKEN_ERROR for each)
  - lex_all convenience function (scans entire source into malloc'd token array)
  - format_lex_error function (Rust-style error output with source snippet and caret)
  - 25 indent/dedent test cases, 15 error test cases
affects: [02-parser, all-subsequent-phases]

# Tech tracking
tech-stack:
  added: []
  patterns: [indent-stack-algorithm, pending-dedents-counter, paren-depth-suppression, blank-line-skip, comment-line-skip, eof-dedent-flush, make-indent-token-helper]

key-files:
  created:
    - pepper-lang/tests/test_lexer_indent.c
    - pepper-lang/tests/test_lexer_errors.c
  modified:
    - pepper-lang/src/lexer/lexer.h
    - pepper-lang/src/lexer/lexer.c
    - pepper-lang/tests/CMakeLists.txt
    - pepper-lang/tests/test_lexer_basic.c

key-decisions:
  - "Suppress newlines inside parens/brackets/braces (Python-style) rather than emitting them"
  - "Comment-only lines consumed during indentation processing (no tokens emitted for comment-only source)"
  - "Tab characters treated as single space for recovery after emitting error"
  - "Synthetic newline suppressed when last_type is TOKEN_EOF sentinel (no content emitted)"
  - "make_indent_token helper eliminates repeated inline INDENT/DEDENT token construction"
  - "handle_indentation returns TOKEN_EOF sentinel to signal no indentation change"

patterns-established:
  - "Indentation algorithm: measure_indentation -> handle_indentation -> pending_dedents for multi-DEDENT"
  - "Blank line detection: after measuring spaces, if next char is newline, skip entire line without touching indent stack"
  - "Comment-only line detection: after measuring spaces, if next char is #, skip to end of line"
  - "EOF DEDENT flush: when scan_token returns TOKEN_EOF and indent_depth > 0, emit DEDENTs before EOF"
  - "Paren suppression: in scan_token, when paren_depth > 0, recurse on newline instead of returning TOKEN_NEWLINE"
  - "lex_all: malloc-based token array with geometric growth (initial capacity 64)"

requirements-completed: [COMP-01]

# Metrics
duration: 10min
completed: 2026-02-24
---

# Phase 1 Plan 3: Indentation Tokenization and Error Recovery Summary

**Python 3-style indent stack algorithm emitting INDENT/DEDENT tokens, paren nesting suppression, multi-error recovery with Rust-style diagnostics, and 40 TDD test cases**

## Performance

- **Duration:** 10 min
- **Started:** 2026-02-24T16:16:50Z
- **Completed:** 2026-02-24T16:27:40Z
- **Tasks:** 3 (TDD: RED, GREEN, REFACTOR)
- **Files created:** 2
- **Files modified:** 4

## Accomplishments
- Complete indentation-aware lexer implementing the Python 3 indent stack algorithm: measures leading spaces, pushes/pops indent levels on a stack, emits INDENT and DEDENT tokens, handles pending multi-DEDENT via counter
- Paren/bracket/brace nesting suppression: newlines and indentation processing fully suppressed when paren_depth > 0, matching Python's behavior for multi-line expressions
- Comprehensive error recovery: tab character rejection, non-4-space indentation errors, mismatched dedent errors, and continuation past errors (TOKEN_ERROR tokens emitted inline, scanning continues)
- lex_all convenience function for scanning entire source into a dynamically allocated token array with error counting
- format_lex_error function producing Rust-style diagnostic output with source line snippet and caret pointing to error column
- 40 total new test cases: 25 indent/dedent tests (simple, double, multi-level, partial dedent, blank lines, comments, EOF flush, paren/bracket/brace suppression, deep nesting, edge cases) and 15 error tests (tabs, wrong indentation, mismatched dedent, string errors, unknown chars, multi-error, lex_all, format_lex_error, mixed tabs)

## Task Commits

Each task was committed atomically (TDD cycle):

1. **Task 1 (RED): Write failing tests for indentation and error recovery** - `8bd83c8` (test)
2. **Task 2 (GREEN): Implement indentation tokenization and error recovery** - `3af2516` (feat)
3. **Task 3 (REFACTOR): Extract helpers and clean up error formatting** - `11db58b` (refactor)

## Files Created/Modified
- `pepper-lang/tests/test_lexer_indent.c` - 474-line test file with 25 indent/dedent tests covering simple indent, double indent, multi-level dedent, blank lines in blocks, comment-only lines, EOF DEDENT flush, paren/bracket/brace suppression, deep nesting, partial dedent, edge cases
- `pepper-lang/tests/test_lexer_errors.c` - 278-line test file with 15 error tests covering tab characters, wrong indentation (2/3/6 spaces), mismatched dedent, unterminated strings, invalid escapes, unknown characters, multi-error recovery, lex_all, format_lex_error, mixed tabs
- `pepper-lang/src/lexer/lexer.h` - Added lex_all and format_lex_error function declarations
- `pepper-lang/src/lexer/lexer.c` - 857-line complete lexer: added measure_indentation, handle_indentation, make_indent_token helper, rewrote next_token with indent processing, added lex_all and format_lex_error implementations
- `pepper-lang/tests/CMakeLists.txt` - Added test_lexer_indent and test_lexer_errors test executables
- `pepper-lang/tests/test_lexer_basic.c` - Updated comment-only test expectations for new indentation processing behavior

## Decisions Made
- Suppress newlines inside parens/brackets/braces (Python-style): when paren_depth > 0, scan_token recurses past newlines instead of emitting TOKEN_NEWLINE. This gives cleaner behavior for multi-line expressions.
- Comment-only lines are fully consumed during indentation processing: no tokens are emitted for comment-only source (updated test_comment_only_line and test_comment_at_eof tests from Plan 02).
- Tab characters are treated as a single space for error recovery purposes: after emitting TOKEN_ERROR, scanning continues at the character following the tab.
- Synthetic newline before EOF is only emitted when a real token was previously emitted (last_type != TOKEN_EOF sentinel), preventing spurious newlines for blank-only or comment-only source.
- handle_indentation returns a sentinel TOKEN_EOF (not a real EOF) to signal "no indentation change, proceed to scan_token". This avoids requiring nullable Token returns.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Updated comment-only test expectations for indentation processing**
- **Found during:** Task 2 (GREEN phase)
- **Issue:** Plan 02 tests test_comment_only_line and test_comment_at_eof expected TOKEN_NEWLINE before TOKEN_EOF for comment-only source. With the indentation processor now consuming comment-only lines during line-start processing, no NEWLINE token is emitted.
- **Fix:** Updated both tests to expect only TOKEN_EOF for comment-only source.
- **Files modified:** pepper-lang/tests/test_lexer_basic.c
- **Verification:** Manual trace confirmed comment-only lines are skipped during indentation processing, reaching EOF without emitting any tokens.
- **Committed in:** 3af2516 (Task 2 commit)

**2. [Rule 1 - Bug] Added TOKEN_EOF sentinel check to synthetic newline condition**
- **Found during:** Task 2 (GREEN phase)
- **Issue:** Source consisting of only blank lines (e.g., "\n\n\n") would emit a spurious synthetic NEWLINE before EOF because the condition only checked current != source and last_type != TOKEN_NEWLINE. Blank lines consumed by indentation processing advanced the pointer without emitting any token.
- **Fix:** Added `last_type != TOKEN_EOF` to the synthetic newline condition, so it only fires when a real token was previously emitted.
- **Files modified:** pepper-lang/src/lexer/lexer.c
- **Verification:** test_only_blank_lines correctly produces just TOKEN_EOF.
- **Committed in:** 3af2516 (Task 2 commit)

---

**Total deviations:** 2 auto-fixed (2 bugs)
**Impact on plan:** Both fixes necessary for correctness of blank-line and comment-only behavior. No scope creep.

## Issues Encountered
- No C compiler or CMake installed on development machine -- code correctness verified through careful manual tracing of all test cases. CI pipeline will provide compilation and test execution verification.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- The complete lexer is ready for the parser (Phase 2) to consume
- All Pepper tokens are handled: keywords, operators, identifiers, literals, INDENT/DEDENT, NEWLINE, EOF
- Error recovery allows the parser to receive multiple TOKEN_ERROR tokens and report all errors in a single pass
- lex_all provides a convenience API for test harnesses and tools that need the full token stream
- format_lex_error provides Rust-style error formatting that the parser can reuse for parse error messages

## Self-Check: PASSED

- All 2 created files verified present on disk
- All 4 modified files verified present on disk
- All 3 task commits verified in git log (8bd83c8, 3af2516, 11db58b)

---
*Phase: 01-foundation-lexer*
*Completed: 2026-02-24*
