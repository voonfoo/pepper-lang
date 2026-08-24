#ifndef PEPPER_PARSER_H
#define PEPPER_PARSER_H

#include "parser/ast.h"
#include "lexer/lexer.h"
#include "common/arena.h"
#include "common/array.h"

/* ---------- Parse error ---------- */

typedef struct {
    const char* message;
    int line;
    int column;
} ParseError;

/* ---------- Parse result ---------- */

typedef struct {
    ASTNode* program;      /* Root NODE_PROGRAM node (NULL if catastrophic failure) */
    bool had_error;        /* true if any parse errors occurred */
    int error_count;       /* number of errors recorded */
    ParseError* errors;    /* array of ParseError structs (arena-allocated) */
} ParseResult;

/* ---------- Parser state ---------- */

typedef struct {
    Lexer* lexer;
    Token current;
    Token previous;
    Token pushed;          /* one-token lookahead slot */
    bool has_pushed;
    Arena* arena;
    DynArray errors;       /* DynArray of ParseError */
    int error_count;
    bool had_error;
    bool panic_mode;
    int depth;             /* recursion depth guard (expressions / type annotations) */
} Parser;

/* Parse a single expression from a source string (test convenience function).
 * Allocates from the given arena. Returns the root AST node, or NULL on error. */
ASTNode* parse_expression_standalone(const char* source, Arena* arena);

/* Parse a single statement from a source string (test convenience function).
 * Allocates from the given arena. Returns the root AST node, or NULL on error.
 * If error_count is non-NULL, it receives the number of parse errors. */
ASTNode* parse_statement_standalone(const char* source, Arena* arena, int* error_count);

/* Parse a complete Pepper source file into a NODE_PROGRAM AST.
 * Returns ParseResult with program root, error flag, error count, and error array.
 * All allocations come from the provided arena. */
ParseResult parse(const char* source, Arena* arena);

/* Format a parse error into a Rust-style diagnostic string.
 * Writes into buf (up to buf_size bytes). Returns number of bytes written.
 * Format matches format_lex_error():
 *   error: <message>
 *    --> line N, column C
 *     |
 *   N | <source line>
 *     |   ^
 */
int format_parse_error(const ParseError* error, const char* source,
                       char* buf, int buf_size);

#endif /* PEPPER_PARSER_H */
