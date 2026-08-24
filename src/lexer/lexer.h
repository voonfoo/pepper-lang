#ifndef PEPPER_LEXER_H
#define PEPPER_LEXER_H

#include <stdbool.h>
#include "lexer/token.h"

#define MAX_INDENT_LEVELS 100

/* Internal scanner state -- tracks position within source buffer. */
typedef struct {
    const char* start;      /* Start of current lexeme */
    const char* current;    /* Current read position */
    const char* source;     /* Beginning of entire source (for column calc) */
    const char* line_start; /* Start of current line (for error snippets) */
    int line;               /* Current line number (starts at 1) */
    int column;             /* Current column number (starts at 1) */
} Scanner;

/* Public lexer state -- wraps scanner with indentation tracking. */
typedef struct {
    Scanner scanner;
    int indent_stack[MAX_INDENT_LEVELS];
    int indent_depth;       /* Current stack top index */
    int pending_dedents;    /* Dedents queued for emission */
    bool at_line_start;     /* True after newline (need indent check) */
    int paren_depth;        /* Track ()[]{}  nesting -- suppress indent */
    bool comment_newline_pending; /* Multiline block comment ended after a newline */
    int pending_line_indent;      /* Closing line indent after a multiline comment */
    bool eof_newline_emitted; /* Synthetic newline emitted before EOF */
    TokenType last_type;      /* Type of last token returned (for synthetic newline logic) */
} Lexer;

/* Initialize lexer and scanner state. Source must remain valid for lexer lifetime. */
void init_lexer(Lexer* lexer, const char* source);

/* Scan and return the next token from the source. */
Token next_token(Lexer* lexer);

/* Scan entire source, returning dynamically allocated token array.
 * Caller must free(*tokens) when done.
 * Sets *count to total tokens (including EOF), *error_count to number of TOKEN_ERROR tokens. */
void lex_all(Lexer* lexer, Token** tokens, int* count, int* error_count);

/* Format a lexer error token into a Rust-style diagnostic string.
 * Writes into buf (up to buf_size bytes). Returns number of bytes written.
 * Format:
 *   error: <message>
 *    --> line N, column C
 *     |
 *   N | <source line>
 *     |   ^
 */
int format_lex_error(const Token* error, const Lexer* lexer, char* buf, int buf_size);

#endif /* PEPPER_LEXER_H */
