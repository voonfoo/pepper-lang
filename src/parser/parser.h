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

/* ---------- Parser state ---------- */

typedef struct {
    Lexer* lexer;
    Token current;
    Token previous;
    Arena* arena;
    DynArray errors;       /* DynArray of ParseError */
    int error_count;
    bool had_error;
    bool panic_mode;
} Parser;

/* Parse a single expression from a source string (test convenience function).
 * Allocates from the given arena. Returns the root AST node, or NULL on error. */
ASTNode* parse_expression_standalone(const char* source, Arena* arena);

/* Parse a single statement from a source string (test convenience function).
 * Allocates from the given arena. Returns the root AST node, or NULL on error.
 * If error_count is non-NULL, it receives the number of parse errors. */
ASTNode* parse_statement_standalone(const char* source, Arena* arena, int* error_count);

/* Parse a complete Pepper source file into a program AST node.
 * Implemented in Plan 03. */
ASTNode* parse(const char* source, Arena* arena, DynArray* errors);

#endif /* PEPPER_PARSER_H */
