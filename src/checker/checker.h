#ifndef PEPPER_CHECKER_H
#define PEPPER_CHECKER_H

#include "parser/ast.h"
#include "common/arena.h"
#include <stdbool.h>

/* ---------- Type representation ---------- */

typedef enum PepperTypeKind {
    TYPE_INT,       /* int (64-bit signed integer) */
    TYPE_FLOAT,     /* float (64-bit IEEE 754) */
    TYPE_BOOL,      /* bool (true/false) */
    TYPE_STR,       /* str (immutable string) */
    TYPE_VOID,      /* void (no value -- functions without return type) */
    TYPE_ERROR,     /* poison type -- suppresses cascading errors */
    TYPE_ARRAY,     /* array type [T] -- element_type gives T */
    TYPE_DICT,      /* dict type dict[K, V] -- key_type and value_type */
    TYPE_SET,       /* set type set[T] -- element_type */
    TYPE_TUPLE,     /* tuple type (int, str, bool) -- element_types gives per-position types */
    TYPE_MATRIX,    /* matrix type -- 2D numeric array, no inner types */
    TYPE_BREED,     /* breed (user-defined struct type) */
    TYPE_FUNCTION,  /* first-class function type fn(T1, T2): R */
} PepperTypeKind;

typedef struct PepperType PepperType;
struct PepperType {
    PepperTypeKind kind;
    union {
        struct { PepperType* element_type; } array;  /* For TYPE_ARRAY */
        struct { PepperType* key_type; PepperType* value_type; } dict;  /* For TYPE_DICT */
        struct { PepperType* element_type; } set;   /* For TYPE_SET */
        struct { PepperType* element_types; int count; } tuple;  /* For TYPE_TUPLE */
        struct { const char* name; int name_len; } breed; /* For TYPE_BREED */
        struct {
            PepperType* param_types;  /* Arena-allocated array */
            int param_count;
            PepperType* return_type;  /* Arena-allocated, NULL for void */
        } function; /* For TYPE_FUNCTION */
    };
};

/* Predefined type constants (compare by kind, not pointer).
 * Simple types only use 'kind', so the union is left zero-initialized. */
static const PepperType TYPE_INT_VAL   = { TYPE_INT, {{0}} };
static const PepperType TYPE_FLOAT_VAL = { TYPE_FLOAT, {{0}} };
static const PepperType TYPE_BOOL_VAL  = { TYPE_BOOL, {{0}} };
static const PepperType TYPE_STR_VAL   = { TYPE_STR, {{0}} };
static const PepperType TYPE_VOID_VAL  = { TYPE_VOID, {{0}} };
static const PepperType TYPE_ERROR_VAL = { TYPE_ERROR, {{0}} };
static const PepperType TYPE_MATRIX_VAL = { TYPE_MATRIX, {{0}} };

/* Return a human-readable name for a type.
 * For simple types: "int", "str", etc.
 * For array types: "[int]", "[str]", etc. (uses static buffer). */
const char* type_name_full(const PepperType* type);

/* Return a human-readable name for a type kind (simple types only).
 * E.g. TYPE_INT -> "int", TYPE_ERROR -> "<error>" */
const char* type_name(PepperTypeKind kind);

/* Compare two types for structural equality.
 * For TYPE_ARRAY, recursively compares element types. */
bool types_equal(const PepperType* a, const PepperType* b);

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
