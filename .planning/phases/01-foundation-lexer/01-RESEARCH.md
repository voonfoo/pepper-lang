# Phase 1: Foundation & Lexer - Research

**Researched:** 2026-02-24
**Domain:** Cross-platform C build system, core data structures, indentation-aware lexer
**Confidence:** HIGH

## Summary

Phase 1 establishes the Pepper project from an empty repository to a fully-tested, cross-platform C17 project with a complete lexer. The work divides into three layers: (1) build infrastructure -- CMake with Ninja generator, GitHub Actions CI on Windows/Linux/macOS, Unity test framework via FetchContent, and sanitizer integration; (2) core data structures -- arena allocator for memory management, dynamic arrays for token storage, a hash table for string interning, and a string buffer type; (3) the lexer itself -- a hand-written scanner that produces tokens for all Pepper keywords, operators, literals, identifiers, and critically, INDENT/DEDENT tokens using the Python 3 stack-based algorithm.

The lexer is the most technically nuanced component. Indentation-aware tokenization requires a stack-based algorithm (initialized with `[0]`) that emits INDENT tokens when indentation increases and one DEDENT token per popped level when it decreases. Blank lines, comment-only lines, and EOF all require special handling. The user has decided on spaces-only (4 per level, strictly enforced), which simplifies the algorithm compared to Python's mixed-mode handling.

**Primary recommendation:** Follow the Crafting Interpreters "clox" scanner architecture (pointer-into-source, on-demand scanning) but extend it with an indentation stack that runs at the start of each logical line. Use Unity v2.6.1 for testing, CMake 3.20+ for build, and ASan/UBSan from day one.

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions
- Top-level directory: `pepper-lang`
- Component-based source layout: `src/lexer/`, `src/parser/`, `src/vm/`, etc.
- Each component gets its own directory with `.c` and `.h` files
- GitHub Actions CI from day one -- test on Windows, Linux, macOS
- Spaces only -- tabs are rejected with a warning ("tab character found, Pepper uses spaces")
- 4 spaces per indentation level, strictly enforced
- Blank lines inside indented blocks are ignored (do not affect indentation state)
- Trailing whitespace is silently stripped (no error, no warning)
- Mixed indentation (tabs + spaces) is an error
- Decimal integers: `42`, `1000`
- Floating-point: `3.14`, `0.5`
- Hexadecimal: `0xFF`, `0x1A`
- Binary: `0b1010`, `0b11110000`
- Double quotes only: `"hello"` (no single-quote strings)
- Multi-line strings with triple double quotes: `"""..."""`
- Raw strings: `r"no\escapes\here"`
- Escape sequences: `\n`, `\t`, `\\`, `\"`, `\0`, `\r`, `\uXXXX`, `\UXXXXXXXX`
- Standard identifier rules: `[a-zA-Z_][a-zA-Z0-9_]*`
- Keywords are reserved -- cannot be used as identifiers
- Plain error messages in Phase 1 (dog-themed personality deferred to Phase 7)
- Error location includes line number, column number, and source snippet with caret pointing to error
- Lexer reports multiple errors per file (skips past bad tokens and continues scanning)
- Warnings for suspicious patterns: tab characters, unusual whitespace
- Indentation model follows Python 3's strict approach (spaces only, consistent width)
- Error reporting like Rust's compiler output (source line + caret)
- Lexer should be resilient -- encountering an error does not stop tokenization

### Claude's Discretion
- Test file placement (alongside source or separate tests/ directory)
- Exact CMake configuration and build structure
- Arena allocator implementation details
- Core data structure implementations (dynamic array, hash table, string interning)
- Memory management strategy for lexer phase

### Deferred Ideas (OUT OF SCOPE)
None -- discussion stayed within phase scope
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|-----------------|
| COMP-01 | Lexer tokenizes all Pepper keywords, operators, literals, and indentation (INDENT/DEDENT tokens) | Full coverage: token type enum covers all keywords from PROJECT.md, operator set from REQUIREMENTS.md, literal formats from CONTEXT.md decisions, INDENT/DEDENT algorithm from Python 3 spec |
</phase_requirements>

## Standard Stack

### Core
| Library/Tool | Version | Purpose | Why Standard |
|-------------|---------|---------|--------------|
| C17 (ISO C17) | C17 standard | Implementation language | Locked decision; maximum portability, no runtime dependencies |
| CMake | 3.20+ (current: 4.2.3) | Build system | Industry standard for cross-platform C/C++ builds; all three target platforms ship with it or easily install it |
| Ninja | 1.11+ | Build backend | Faster than Make, works on all platforms, pairs with CMake |
| Unity (ThrowTheSwitch) | v2.6.1 | Unit test framework | Pure ANSI C, single file + two headers, designed for embedded/C projects, CMake-compatible |
| GitHub Actions | N/A | CI/CD | Locked decision; native runners for Windows, Linux, macOS |

### Supporting
| Library/Tool | Version | Purpose | When to Use |
|-------------|---------|---------|-------------|
| AddressSanitizer (ASan) | Compiler-bundled | Memory error detection | Every Debug build; catches buffer overflows, use-after-free |
| UndefinedBehaviorSanitizer (UBSan) | Compiler-bundled | UB detection | Every Debug build; catches signed overflow, null deref, alignment |
| CTest | Bundled with CMake | Test runner | Orchestrates Unity test executables; `ctest --test-dir build` |

### Alternatives Considered
| Instead of | Could Use | Tradeoff |
|------------|-----------|----------|
| Unity | CMocka, Check | Unity is simpler (single .c file), no external deps, perfect for pure C |
| FetchContent (Unity) | Git submodules | FetchContent is more modern CMake, self-contained, no manual submodule init step |
| Ninja | Make | Ninja is faster for incremental builds; Make is more universal but slower |
| Hand-written lexer | Flex/Lex | Hand-written gives full control over INDENT/DEDENT logic, error recovery, and error messages; generated lexers fight indentation-awareness |

**Build commands:**
```bash
# Configure
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug

# Build
cmake --build build

# Test
ctest --test-dir build --output-on-failure

# Build + test (CI)
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build && ctest --test-dir build --output-on-failure
```

## Architecture Patterns

### Recommended Project Structure
```
pepper-lang/
├── CMakeLists.txt              # Root CMake configuration
├── .github/
│   └── workflows/
│       └── ci.yml              # Multi-platform CI
├── src/
│   ├── CMakeLists.txt          # Source subdirectory CMake
│   ├── common/
│   │   ├── arena.h             # Arena allocator
│   │   ├── arena.c
│   │   ├── array.h             # Dynamic array (generic via macros)
│   │   ├── array.c
│   │   ├── table.h             # Hash table for string interning
│   │   ├── table.c
│   │   ├── memory.h            # Memory utilities, alignment
│   │   └── strings.h           # String buffer / interned string types
│   └── lexer/
│       ├── lexer.h             # Public lexer API
│       ├── lexer.c             # Scanner implementation
│       ├── token.h             # Token types enum, Token struct
│       └── token.c             # Token utilities (name lookup, etc.)
├── tests/
│   ├── CMakeLists.txt          # Test subdirectory CMake
│   ├── test_arena.c            # Arena allocator tests
│   ├── test_array.c            # Dynamic array tests
│   ├── test_table.c            # Hash table tests
│   ├── test_lexer_basic.c      # Keywords, operators, identifiers
│   ├── test_lexer_literals.c   # Numbers, strings, escape sequences
│   ├── test_lexer_indent.c     # INDENT/DEDENT, edge cases
│   └── test_lexer_errors.c     # Error recovery, error messages
└── examples/
    └── fizzbuzz.pepper          # Sample Pepper source for integration tests
```

**Rationale for separate `tests/` directory:** Keeps test code out of production source tree, makes it easy to exclude from release builds, and mirrors the convention used by most C projects. Each test file maps to a specific module or concern.

### Pattern 1: Pointer-Into-Source Scanner (from Crafting Interpreters)
**What:** The scanner does not copy characters. It holds two pointers (`start` and `current`) into the original source string. Tokens store a pointer to their start position and a length. No allocation per token for the lexeme itself.
**When to use:** Always -- this is the core scanning approach.
**Example:**
```c
// Source: https://craftinginterpreters.com/scanning-on-demand.html
typedef struct {
    const char* start;    // Start of current lexeme
    const char* current;  // Current read position
    const char* source;   // Beginning of entire source (for column calc)
    int line;
    int column;
} Scanner;

typedef struct {
    TokenType type;
    const char* start;    // Points into source buffer
    int length;
    int line;
    int column;           // Column of first character
} Token;

Token scan_token(Scanner* scanner) {
    skip_whitespace_and_handle_indentation(scanner);
    scanner->start = scanner->current;

    if (is_at_end(scanner)) return make_token(scanner, TOKEN_EOF);

    char c = advance(scanner);
    if (is_alpha(c)) return identifier(scanner);
    if (is_digit(c)) return number(scanner);

    switch (c) {
        case '(': return make_token(scanner, TOKEN_LEFT_PAREN);
        case ')': return make_token(scanner, TOKEN_RIGHT_PAREN);
        // ... more cases
        case '"': return string_literal(scanner);
        // ...
    }

    return error_token(scanner, "Unexpected character.");
}
```

### Pattern 2: Stack-Based INDENT/DEDENT Algorithm (from Python 3 Specification)
**What:** A strictly increasing integer stack tracks indentation levels. At each logical line start, the current indentation is compared to the stack top. Equal = nothing. Greater = push + INDENT. Less = must match a value on the stack; pop all greater values, emit DEDENT for each.
**When to use:** At the beginning of every logical line (after newline, skipping blank/comment-only lines).
**Example:**
```c
// Source: https://docs.python.org/3/reference/lexical_analysis.html
#define MAX_INDENT_LEVELS 100

typedef struct {
    Scanner scanner;
    int indent_stack[MAX_INDENT_LEVELS];
    int indent_depth;         // Current stack top index
    int pending_dedents;      // Dedents queued for emission
    bool at_line_start;       // True after newline (need indent check)
    bool in_paren;            // Track ()[]{}  nesting -- suppress indent
    int paren_depth;
} Lexer;

void init_lexer(Lexer* lexer, const char* source) {
    init_scanner(&lexer->scanner, source);
    lexer->indent_stack[0] = 0;  // Initial zero, never popped
    lexer->indent_depth = 0;
    lexer->pending_dedents = 0;
    lexer->at_line_start = true;
    lexer->paren_depth = 0;
}

// Called at start of each logical line
static int measure_indentation(Lexer* lexer) {
    int spaces = 0;
    while (!is_at_end(&lexer->scanner)) {
        char c = peek(&lexer->scanner);
        if (c == ' ') {
            spaces++;
            advance(&lexer->scanner);
        } else if (c == '\t') {
            // Emit error: tabs not allowed
            report_error(lexer, "tab character found, Pepper uses spaces");
            advance(&lexer->scanner);
        } else {
            break;
        }
    }
    return spaces;
}

// Returns INDENT, DEDENT, or TOKEN_NONE (if indentation unchanged)
static Token handle_indentation(Lexer* lexer, int indent) {
    int current = lexer->indent_stack[lexer->indent_depth];

    if (indent > current) {
        // Enforce 4-space increments
        if ((indent - current) != 4) {
            return error_token(&lexer->scanner,
                "indentation must be exactly 4 spaces per level");
        }
        if (lexer->indent_depth + 1 >= MAX_INDENT_LEVELS) {
            return error_token(&lexer->scanner, "too many indentation levels");
        }
        lexer->indent_stack[++lexer->indent_depth] = indent;
        return make_token(&lexer->scanner, TOKEN_INDENT);
    }

    if (indent < current) {
        // Pop levels and count dedents
        while (lexer->indent_depth > 0 &&
               lexer->indent_stack[lexer->indent_depth] > indent) {
            lexer->indent_depth--;
            lexer->pending_dedents++;
        }
        if (lexer->indent_stack[lexer->indent_depth] != indent) {
            return error_token(&lexer->scanner,
                "dedent does not match any outer indentation level");
        }
        // Return first DEDENT; rest via pending_dedents
        lexer->pending_dedents--;
        return make_token(&lexer->scanner, TOKEN_DEDENT);
    }

    // indent == current: no token needed
    return (Token){.type = TOKEN_NONE};
}
```

### Pattern 3: Keyword Recognition via Trie (from Crafting Interpreters)
**What:** Instead of a hash table lookup for every identifier, use nested switch statements on the first (and possibly second) character to quickly identify keywords. Falls back to identifier if no keyword matches.
**When to use:** In the `identifier()` function after scanning the full word.
**Example:**
```c
// Source: https://craftinginterpreters.com/scanning-on-demand.html
// Adapted for Pepper keywords
static TokenType check_keyword(Scanner* s, int start, int length,
                                const char* rest, TokenType type) {
    if (s->current - s->start == start + length &&
        memcmp(s->start + start, rest, length) == 0) {
        return type;
    }
    return TOKEN_IDENTIFIER;
}

static TokenType identifier_type(Scanner* s) {
    switch (s->start[0]) {
        case 'a': return check_keyword(s, 1, 2, "nd", TOKEN_AND);
        case 'b':
            if (s->current - s->start > 1) {
                switch (s->start[1]) {
                    case 'a':
                        if (s->current - s->start > 2) {
                            switch (s->start[2]) {
                                case 'd': return check_keyword(s, 1, 2, "ad", TOKEN_BAD);
                                case 'r': return check_keyword(s, 1, 3, "ark", TOKEN_BARK);
                            }
                        }
                        break;
                    case 'o': return check_keyword(s, 1, 3, "ool", TOKEN_BOOL);
                    case 'r': return check_keyword(s, 1, 4, "reed", TOKEN_BREED);
                }
            }
            break;
        case 'e':
            if (s->current - s->start > 1) {
                switch (s->start[1]) {
                    case 'l': return check_keyword(s, 1, 3, "lse", TOKEN_ELSE);
                    case 's': return check_keyword(s, 1, 5, "sniff", TOKEN_ESNIFF);
                }
            }
            break;
        case 'f':
            if (s->current - s->start > 1) {
                switch (s->start[1]) {
                    case 'e': return check_keyword(s, 1, 4, "etch", TOKEN_FETCH);
                    case 'l': return check_keyword(s, 1, 4, "loat", TOKEN_FLOAT_TYPE);
                    case 'n': return check_keyword(s, 1, 1, "n", TOKEN_FN);
                }
            }
            break;
        case 'g': return check_keyword(s, 1, 3, "ood", TOKEN_GOOD);
        case 'i': return check_keyword(s, 1, 2, "nt", TOKEN_INT_TYPE);
        case 'l':
            if (s->current - s->start > 1) {
                switch (s->start[1]) {
                    case 'e': return check_keyword(s, 1, 2, "et", TOKEN_LET);
                    case 'o': return check_keyword(s, 1, 3, "oop", TOKEN_LOOP);
                }
            }
            break;
        case 'm': return check_keyword(s, 1, 2, "ut", TOKEN_MUT);
        case 'n': return check_keyword(s, 1, 2, "ot", TOKEN_NOT);
        case 'o': return check_keyword(s, 1, 1, "r", TOKEN_OR);
        case 'r': return check_keyword(s, 1, 7, "etrieve", TOKEN_RETRIEVE);
        case 's':
            if (s->current - s->start > 1) {
                switch (s->start[1]) {
                    case 'i': return check_keyword(s, 1, 2, "it", TOKEN_SIT);
                    case 'n': return check_keyword(s, 1, 4, "niff", TOKEN_SNIFF);
                    case 't':
                        if (s->current - s->start > 2) {
                            switch (s->start[2]) {
                                case 'a': return check_keyword(s, 1, 3, "tay", TOKEN_STAY);
                                case 'r': return check_keyword(s, 1, 2, "tr", TOKEN_STR_TYPE);
                            }
                        }
                        break;
                }
            }
            break;
        // 'i' for 'in' keyword (loop i in 1..n)
        // Note: 'in' conflicts with 'int' -- trie handles by length
    }
    return TOKEN_IDENTIFIER;
}
```

### Pattern 4: Error Recovery in Lexer
**What:** When the lexer encounters an invalid character or malformed token, it emits an error token (with message, line, column) and advances past the bad input to continue scanning. This allows reporting multiple errors per file.
**When to use:** Any time `scan_token` encounters something it cannot classify.
**Example:**
```c
typedef struct {
    const char* message;
    const char* line_start;   // Start of the source line containing the error
    int line;
    int column;
} LexError;

typedef struct {
    Token* tokens;
    int count;
    int capacity;
    LexError* errors;
    int error_count;
    int error_capacity;
} LexResult;

// Format error with source snippet and caret (Rust-style)
void format_error(LexError* err, const char* source_end) {
    // Find end of line
    const char* line_end = err->line_start;
    while (line_end < source_end && *line_end != '\n') line_end++;

    fprintf(stderr, "error: %s\n", err->message);
    fprintf(stderr, " --> line %d, column %d\n", err->line, err->column);
    fprintf(stderr, "  |\n");
    fprintf(stderr, "%3d | %.*s\n", err->line,
            (int)(line_end - err->line_start), err->line_start);
    fprintf(stderr, "  |  %*s^\n", err->column - 1, "");
}
```

### Anti-Patterns to Avoid
- **Copying lexemes into new strings:** The scanner should point into the original source buffer. Only intern strings (identifiers, string literals) when needed by later phases -- not during scanning.
- **Stopping on first error:** The user explicitly wants multi-error reporting. The lexer must skip past bad tokens and keep going.
- **Using `strtol`/`strtod` during lexing:** The lexer should only classify and delimit tokens. Numeric conversion happens in the parser or compiler. The lexer just validates the format (e.g., "0x" followed by hex digits).
- **Global scanner state:** Pass scanner/lexer as an explicit parameter. No global mutable state -- it prevents testing and future parallelism.
- **Forgetting EOF DEDENT:** At end-of-file, all remaining indentation levels on the stack (above zero) must emit DEDENT tokens. Missing this causes the parser to see unclosed blocks.

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| Unit testing | Custom test runner | Unity v2.6.1 (ThrowTheSwitch) | Assertion macros, CTest integration, single .c file |
| Build system | Makefiles per platform | CMake 3.20+ with Ninja | Cross-platform, generator expressions, FetchContent |
| CI/CD | Shell scripts per platform | GitHub Actions matrix strategy | Native runners for all three OSes, `fail-fast: false` |
| Memory error detection | Manual inspection | ASan + UBSan | Catches buffer overflows, use-after-free, UB automatically |
| Hash function | Custom hash | FNV-1a | Simple, well-distributed, 5 lines of code, proven in compilers |

**Key insight:** The lexer itself is the one thing that MUST be hand-written. An indentation-aware lexer with custom error recovery and INDENT/DEDENT tokens cannot be sanely generated by Flex or similar tools. Everything supporting the lexer (testing, building, memory checking) should use proven tools.

## Common Pitfalls

### Pitfall 1: Blank Lines and Comment-Only Lines Affecting Indentation
**What goes wrong:** Blank lines or lines containing only a comment cause spurious INDENT/DEDENT tokens because the lexer treats them as having zero indentation.
**Why it happens:** The indentation-check code runs for every physical line without filtering.
**How to avoid:** After measuring whitespace at line start, peek ahead. If the next non-whitespace character is `\n` (blank line) or `#` (comment-only line), skip the entire line without touching the indentation stack. Only process indentation when the line contains actual code.
**Warning signs:** Tests pass for simple indented blocks but fail when blank lines appear inside functions or between indented statements.

### Pitfall 2: Missing EOF DEDENT Tokens
**What goes wrong:** The parser receives an unterminated block because the lexer did not emit DEDENT tokens at end-of-file.
**Why it happens:** The main scanning loop exits on EOF without flushing the indentation stack.
**How to avoid:** Before returning `TOKEN_EOF`, iterate the indentation stack and emit one DEDENT for each level above zero. Use the `pending_dedents` counter pattern.
**Warning signs:** Parser errors about unexpected EOF or unclosed blocks, even when the source code looks correct.

### Pitfall 3: Column Tracking Across Tabs (or Lack Thereof)
**What goes wrong:** Column numbers in error messages are wrong because the lexer counted bytes, not display columns.
**Why it happens:** Tab characters occupy variable display width but one byte.
**How to avoid:** Since Pepper rejects tabs, this is partially mitigated. Still, track column as "character offset from start of line" and reset to 1 at each newline. Always increment column on `advance()`.
**Warning signs:** Error carets point to the wrong position in source snippets.

### Pitfall 4: Multi-Line String Literals Breaking Line Counting
**What goes wrong:** Line numbers after a multi-line string (`"""..."""`) are off by the number of newlines inside the string.
**Why it happens:** The string scanning loop advances past `\n` characters without incrementing the line counter.
**How to avoid:** In the string scanning function, explicitly check for `\n` and increment `scanner->line` (and reset column) when found inside string literals. Same applies to multi-line strings.
**Warning signs:** Error messages after a multi-line string point to the wrong line.

### Pitfall 5: MSVC Sanitizer Differences
**What goes wrong:** Sanitizer flags that work on GCC/Clang cause build failures on MSVC.
**Why it happens:** MSVC uses `/fsanitize=address` (forward slash, no UBSan), while GCC/Clang use `-fsanitize=address,undefined` (dash, combined).
**How to avoid:** Use CMake generator expressions to set different flags per compiler:
```cmake
target_compile_options(pepper_lib PRIVATE
    $<$<NOT:$<C_COMPILER_ID:MSVC>>:-fsanitize=address,undefined -fno-omit-frame-pointer>
    $<$<C_COMPILER_ID:MSVC>:/fsanitize=address>
)
```
**Warning signs:** CI passes on Linux/macOS but fails on Windows with unrecognized flag errors.

### Pitfall 6: Parenthesis/Bracket Nesting Suppressing Indentation
**What goes wrong:** Code inside parentheses, brackets, or braces still triggers INDENT/DEDENT tokens, causing parse errors for multi-line expressions.
**Why it happens:** The indentation logic does not track nesting depth.
**How to avoid:** Maintain a `paren_depth` counter. Increment on `(`, `[`, `{`; decrement on `)`, `]`, `}`. When `paren_depth > 0`, skip all indentation processing and treat newlines as whitespace.
**Warning signs:** Multi-line function calls or array literals cause unexpected INDENT tokens. This is important for future phases (parser will need it) but the lexer must support it from the start.

### Pitfall 7: Escape Sequence Validation in Lexer
**What goes wrong:** The lexer accepts invalid escape sequences (e.g., `\q`) silently, or crashes on incomplete Unicode escapes (e.g., `\u12`).
**Why it happens:** The string scanning code only looks for the closing quote without validating escape contents.
**How to avoid:** When a `\` is encountered inside a string, validate the next character against the allowed set (`n`, `t`, `\\`, `"`, `0`, `r`, `uXXXX`, `UXXXXXXXX`). For `\u` and `\U`, verify the correct number of hex digits follow. Emit error tokens for invalid escapes.
**Warning signs:** Later phases crash on malformed string values, or invalid code is silently accepted.

## Code Examples

### Complete Token Type Enum (Pepper-specific)
```c
// Derived from PROJECT.md keyword table + REQUIREMENTS.md operators + CONTEXT.md literals
typedef enum {
    // Single-character tokens
    TOKEN_LEFT_PAREN,      // (
    TOKEN_RIGHT_PAREN,     // )
    TOKEN_LEFT_BRACKET,    // [
    TOKEN_RIGHT_BRACKET,   // ]
    TOKEN_LEFT_BRACE,      // {  (for future dict literals)
    TOKEN_RIGHT_BRACE,     // }
    TOKEN_COMMA,           // ,
    TOKEN_DOT,             // .
    TOKEN_COLON,           // :
    TOKEN_PLUS,            // +
    TOKEN_MINUS,           // -
    TOKEN_STAR,            // *
    TOKEN_SLASH,           // /
    TOKEN_PERCENT,         // %
    TOKEN_HASH,            // # (comment -- handled specially)

    // One or two character tokens
    TOKEN_EQUAL,           // =
    TOKEN_EQUAL_EQUAL,     // ==
    TOKEN_BANG,            // !  (might not be used -- 'not' is keyword)
    TOKEN_BANG_EQUAL,      // !=
    TOKEN_LESS,            // <
    TOKEN_LESS_EQUAL,      // <=
    TOKEN_GREATER,         // >
    TOKEN_GREATER_EQUAL,   // >=
    TOKEN_DOT_DOT,         // .. (range operator for loops)

    // Literals
    TOKEN_IDENTIFIER,
    TOKEN_STRING,          // "..."
    TOKEN_RAW_STRING,      // r"..."
    TOKEN_MULTILINE_STRING,// """..."""
    TOKEN_INT_LITERAL,     // 42, 0xFF, 0b1010
    TOKEN_FLOAT_LITERAL,   // 3.14
    TOKEN_FSTRING,         // f"..." (for Phase 6+, but token type now)

    // Dog-themed keywords
    TOKEN_BARK,            // print
    TOKEN_RETRIEVE,        // import
    TOKEN_FETCH,           // return
    TOKEN_SIT,             // break
    TOKEN_STAY,            // continue
    TOKEN_LOOP,            // loop
    TOKEN_SNIFF,           // if
    TOKEN_ESNIFF,          // elif
    TOKEN_ELSE,            // else
    TOKEN_GOOD,            // true
    TOKEN_BAD,             // false
    TOKEN_BREED,           // class/struct

    // Conventional keywords
    TOKEN_FN,              // function definition
    TOKEN_LET,             // immutable variable
    TOKEN_MUT,             // mutable variable
    TOKEN_AND,             // logical and
    TOKEN_OR,              // logical or
    TOKEN_NOT,             // logical not
    TOKEN_IN,              // loop iteration
    TOKEN_INT_TYPE,        // int type name
    TOKEN_FLOAT_TYPE,      // float type name
    TOKEN_STR_TYPE,        // str type name
    TOKEN_BOOL_TYPE,       // bool type name

    // Indentation
    TOKEN_INDENT,          // Indentation increased
    TOKEN_DEDENT,          // Indentation decreased
    TOKEN_NEWLINE,         // End of logical line

    // Special
    TOKEN_EOF,
    TOKEN_ERROR,           // Lexer error (message stored in token)

    TOKEN_COUNT            // Sentinel for array sizing
} TokenType;
```

### Arena Allocator (Minimal for Lexer Phase)
```c
// Source: https://nullprogram.com/blog/2023/09/27/ (adapted)
#include <stdint.h>
#include <stddef.h>
#include <string.h>

typedef struct {
    char* begin;
    char* end;
} Arena;

Arena arena_create(size_t capacity) {
    Arena a;
    a.begin = (char*)malloc(capacity);
    a.end = a.begin + capacity;
    return a;
}

void* arena_alloc(Arena* a, size_t size, size_t align) {
    uintptr_t padding = -(uintptr_t)a->begin & (align - 1);
    if ((size_t)(a->end - a->begin) < padding + size) {
        // Out of memory -- abort or grow
        return NULL;
    }
    void* ptr = a->begin + padding;
    a->begin += padding + size;
    memset(ptr, 0, size);
    return ptr;
}

#define arena_new(a, type, count) \
    (type*)arena_alloc((a), sizeof(type) * (count), _Alignof(type))

void arena_destroy(Arena* a) {
    // Free the original base (need to store it -- or use a different pattern)
    // In practice: store base pointer separately or use reset pattern
}
```

### FNV-1a Hash for String Interning
```c
// Source: https://en.wikipedia.org/wiki/Fowler%E2%80%93Noll%E2%80%93Vo_hash_function
#include <stdint.h>

static uint32_t fnv1a_hash(const char* key, int length) {
    uint32_t hash = 2166136261u;  // FNV offset basis
    for (int i = 0; i < length; i++) {
        hash ^= (uint8_t)key[i];
        hash *= 16777619u;        // FNV prime
    }
    return hash;
}
```

### CMake Root Configuration (Skeleton)
```cmake
cmake_minimum_required(VERSION 3.20)
project(pepper LANGUAGES C VERSION 0.1.0)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Compiler warnings
if(MSVC)
    add_compile_options(/W4 /WX)
else()
    add_compile_options(-Wall -Wextra -Werror -Wpedantic)
endif()

# Sanitizers (Debug builds, non-MSVC)
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    if(NOT MSVC)
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address,undefined)
    else()
        add_compile_options(/fsanitize=address)
    endif()
endif()

# Main library
add_subdirectory(src)

# Tests
include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
```

### GitHub Actions CI Workflow (Skeleton)
```yaml
name: CI
on:
  push:
    branches: [main]
  pull_request:
    branches: [main]

jobs:
  build:
    strategy:
      fail-fast: false
      matrix:
        include:
          - os: ubuntu-latest
            compiler: gcc
            cc: gcc
          - os: ubuntu-latest
            compiler: clang
            cc: clang
          - os: macos-latest
            compiler: clang
            cc: clang
          - os: windows-latest
            compiler: msvc
            cc: cl

    runs-on: ${{ matrix.os }}
    name: ${{ matrix.os }} (${{ matrix.compiler }})

    steps:
      - uses: actions/checkout@v4

      - name: Configure CMake
        run: cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER=${{ matrix.cc }}

      - name: Build
        run: cmake --build build

      - name: Test
        run: ctest --test-dir build --output-on-failure
```

### Unity Test File Pattern
```c
// tests/test_lexer_basic.c
#include "unity.h"
#include "lexer/lexer.h"
#include "lexer/token.h"

void setUp(void) {
    // Called before each test
}

void tearDown(void) {
    // Called after each test
}

void test_lexer_single_keyword_bark(void) {
    Lexer lexer;
    init_lexer(&lexer, "bark");

    Token tok = next_token(&lexer);
    TEST_ASSERT_EQUAL_INT(TOKEN_BARK, tok.type);
    TEST_ASSERT_EQUAL_INT(4, tok.length);
    TEST_ASSERT_EQUAL_INT(1, tok.line);

    tok = next_token(&lexer);
    TEST_ASSERT_EQUAL_INT(TOKEN_NEWLINE, tok.type);

    tok = next_token(&lexer);
    TEST_ASSERT_EQUAL_INT(TOKEN_EOF, tok.type);
}

void test_lexer_indent_dedent_simple(void) {
    Lexer lexer;
    init_lexer(&lexer, "sniff good:\n    bark\n");

    Token tok;
    tok = next_token(&lexer); TEST_ASSERT_EQUAL_INT(TOKEN_SNIFF, tok.type);
    tok = next_token(&lexer); TEST_ASSERT_EQUAL_INT(TOKEN_GOOD, tok.type);
    tok = next_token(&lexer); TEST_ASSERT_EQUAL_INT(TOKEN_COLON, tok.type);
    tok = next_token(&lexer); TEST_ASSERT_EQUAL_INT(TOKEN_NEWLINE, tok.type);
    tok = next_token(&lexer); TEST_ASSERT_EQUAL_INT(TOKEN_INDENT, tok.type);
    tok = next_token(&lexer); TEST_ASSERT_EQUAL_INT(TOKEN_BARK, tok.type);
    tok = next_token(&lexer); TEST_ASSERT_EQUAL_INT(TOKEN_NEWLINE, tok.type);
    tok = next_token(&lexer); TEST_ASSERT_EQUAL_INT(TOKEN_DEDENT, tok.type);
    tok = next_token(&lexer); TEST_ASSERT_EQUAL_INT(TOKEN_EOF, tok.type);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_lexer_single_keyword_bark);
    RUN_TEST(test_lexer_indent_dedent_simple);
    return UNITY_END();
}
```

## State of the Art

| Old Approach | Current Approach | When Changed | Impact |
|--------------|------------------|--------------|--------|
| `cmake_minimum_required(VERSION 2.8)` | `cmake_minimum_required(VERSION 3.20)` | CMake 3.x era | Modern target-based CMake, FetchContent, generator expressions |
| Git submodules for test deps | CMake FetchContent | CMake 3.11 (2018) | No manual `git submodule init`, deps managed by build system |
| `add_compile_options()` globally | `target_compile_options()` per-target | Modern CMake best practice | Avoids flag leakage between targets |
| `CMAKE_CXX_FLAGS` string appending | Generator expressions `$<$<...>:...>` | Modern CMake | Conditional flags without if/else blocks |
| No sanitizers | ASan + UBSan in Debug | GCC 4.8 / Clang 3.1 (2012), MSVC 2019 | Catches memory bugs and UB automatically |

**Deprecated/outdated:**
- `add_definitions()`: Use `target_compile_definitions()` instead
- `include_directories()`: Use `target_include_directories()` instead
- `link_libraries()`: Use `target_link_libraries()` instead
- Manual `CMAKE_C_FLAGS` string manipulation: Use generator expressions or target properties

## Open Questions

1. **Paren/bracket depth tracking scope in Phase 1**
   - What we know: Python lexers suppress INDENT/DEDENT inside `()`, `[]`, `{}`. This is essential for multi-line expressions.
   - What's unclear: Should Phase 1 implement this, or defer to Phase 2 when the parser needs it?
   - Recommendation: Implement it now. The lexer owns this concern and the parser should not need to handle it. It is 3 extra lines of code (increment/decrement counter, check before indentation processing).

2. **`in` keyword vs `int` type name disambiguation**
   - What we know: Both `in` and `int` start with `in`. The trie must handle this correctly.
   - What's unclear: Nothing -- the trie naturally handles this by checking the full length.
   - Recommendation: The trie will check `s->start[2]` to distinguish `in` (length 2) from `int` (length 3, third char `t`). No issue, just be aware during implementation.

3. **f-string tokenization strategy**
   - What we know: f-strings (`f"Found {count} bones"`) are in REQUIREMENTS (IO-03) but assigned to Phase 6.
   - What's unclear: Should the lexer recognize `f"..."` as a distinct token type now, or add it later?
   - Recommendation: Define `TOKEN_FSTRING` in the enum now but have the lexer simply tokenize it as a regular string with an `f` prefix marker. The interpolation parsing (splitting at `{`/`}`) is a Phase 6 concern. This avoids breaking the token enum later.

4. **Maximum source file size / arena sizing**
   - What we know: Arena allocators need an initial capacity.
   - What's unclear: What's a reasonable default?
   - Recommendation: Start with 1 MB arena for lexer output. For tokens, a dynamic array with geometric growth (start 256, double when full) is simpler than pre-sizing. The arena is mainly useful for interned strings and error message storage.

## Sources

### Primary (HIGH confidence)
- [Python 3.14 Lexical Analysis](https://docs.python.org/3/reference/lexical_analysis.html) - Complete INDENT/DEDENT algorithm specification
- [Crafting Interpreters - Scanning on Demand](https://craftinginterpreters.com/scanning-on-demand.html) - clox C scanner architecture, Token/Scanner structs, trie-based keyword matching
- [ThrowTheSwitch Unity](https://www.throwtheswitch.org/unity) - Unity v2.6.1 test framework docs
- [ThrowTheSwitch Unity GitHub](https://github.com/ThrowTheSwitch/Unity/releases) - Version history, v2.6.1 released Jan 2025
- [CMake Official Documentation](https://cmake.org/cmake/help/latest/module/FetchContent.html) - FetchContent module reference
- [GitHub Actions CMake Starter Workflow](https://github.com/actions/starter-workflows/blob/main/ci/cmake-multi-platform.yml) - Official multi-platform CI template

### Secondary (MEDIUM confidence)
- [Arena Allocator Tips - nullprogram.com](https://nullprogram.com/blog/2023/09/27/) - Arena implementation patterns, alignment
- [The Arena - Bytes Beneath](https://www.bytesbeneath.com/p/the-arena-custom-memory-allocators) - Arena allocator fundamentals
- [Hash Table in C - Ben Hoyt](https://benhoyt.com/writings/hash-table-in-c/) - Open-addressing hash table implementation
- [MSVC AddressSanitizer](https://learn.microsoft.com/en-us/cpp/sanitizers/asan?view=msvc-170) - Windows ASan support (MSVC 2019+)
- [CMake + Unity Integration](https://honeytreelabs.com/posts/cmake-unity-integration/) - Practical CMake/Unity setup
- [Unity CMake Setup](https://smhk.net/note/2024/11/setting-up-unity-test-framework-for-cmake/) - Step-by-step Unity CMake configuration
- [FNV Hash - Wikipedia](https://en.wikipedia.org/wiki/Fowler%E2%80%93Noll%E2%80%93Vo_hash_function) - FNV-1a algorithm specification

### Tertiary (LOW confidence)
- [Deep Dive Python Tokenizer](https://benjam.info/blog/posts/2019-09-18-python-deep-dive-tokenizer/) - CPython tokenizer internals (older, but fundamentals stable)
- [String Interning](https://loup-vaillant.fr/projects/string-interning/) - String interning concepts (general overview)

## Metadata

**Confidence breakdown:**
- Standard stack: HIGH - All tools are mature, well-documented, version-pinned
- Architecture: HIGH - Crafting Interpreters + Python spec are authoritative, proven patterns
- Pitfalls: HIGH - Derived from official Python spec edge cases and known C/CMake gotchas
- Code examples: MEDIUM - Adapted from authoritative sources but not copy-pasted from tested code

**Research date:** 2026-02-24
**Valid until:** 2026-03-24 (30 days -- all tools are stable, no fast-moving dependencies)
