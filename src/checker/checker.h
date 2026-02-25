#ifndef PEPPER_CHECKER_H
#define PEPPER_CHECKER_H

#include "parser/ast.h"
#include "common/arena.h"
#include <stdbool.h>

/* ---------- Type representation ---------- */

typedef enum {
    TYPE_INT,       /* int (64-bit signed integer) */
    TYPE_FLOAT,     /* float (64-bit IEEE 754) */
    TYPE_BOOL,      /* bool (good/bad) */
    TYPE_STR,       /* str (immutable string) */
    TYPE_VOID,      /* void (no value -- functions without return type) */
    TYPE_ERROR,     /* poison type -- suppresses cascading errors */
} PepperTypeKind;

typedef struct {
    PepperTypeKind kind;
} PepperType;

/* Predefined type constants (compare by kind, not pointer) */
static const PepperType TYPE_INT_VAL   = { TYPE_INT };
static const PepperType TYPE_FLOAT_VAL = { TYPE_FLOAT };
static const PepperType TYPE_BOOL_VAL  = { TYPE_BOOL };
static const PepperType TYPE_STR_VAL   = { TYPE_STR };
static const PepperType TYPE_VOID_VAL  = { TYPE_VOID };
static const PepperType TYPE_ERROR_VAL = { TYPE_ERROR };

/* Return a human-readable name for a type kind.
 * E.g. TYPE_INT -> "int", TYPE_ERROR -> "<error>" */
const char* type_name(PepperTypeKind kind);

/* ---------- Type error ---------- */

typedef struct {
    const char* message;    /* "type error: expected int, got str" */
    int line;
    int column;
} TypeErrorInfo;

/* ---------- Check result ---------- */

typedef struct {
    bool had_error;         /* true if any type errors found */
    int error_count;        /* number of type errors */
    TypeErrorInfo* errors;  /* arena-allocated array of errors */
} CheckResult;

/* ---------- Public API ---------- */

/* Type-check a parsed program.
 * Takes the AST root from ParseResult.program and the original source string.
 * All allocations come from the provided arena. */
CheckResult check(ASTNode* program, const char* source, Arena* arena);

/* Format a type error into a Rust-style diagnostic string.
 * Writes into buf (up to buf_size bytes). Returns number of bytes written.
 * Format matches format_parse_error():
 *   error: <message>
 *    --> line N, column C
 *     |
 *   N | <source line>
 *     |   ^
 */
int format_type_error(const TypeErrorInfo* error, const char* source,
                      char* buf, int buf_size);

#endif /* PEPPER_CHECKER_H */
