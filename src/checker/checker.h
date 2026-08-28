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
    TYPE_BYTES,     /* bytes type -- fixed-length mutable byte buffer */
    TYPE_BREED,     /* breed (user-defined struct type) */
    TYPE_ENUM,      /* enum (int-backed named constant set) */
    TYPE_FUNCTION,  /* first-class function type fn(T1, T2): R */
    TYPE_RESULT,    /* result[T] -- ok_type gives T; error payload is always str */
    TYPE_MAYBE,     /* maybe[T] -- element_type gives T */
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
        struct { const char* name; int name_len; } enum_type; /* For TYPE_ENUM */
        struct {
            PepperType* param_types;  /* Arena-allocated array */
            int param_count;
            PepperType* return_type;  /* Arena-allocated, NULL for void */
        } function; /* For TYPE_FUNCTION */
        struct { PepperType* ok_type; } result;     /* For TYPE_RESULT */
        struct { PepperType* element_type; } maybe; /* For TYPE_MAYBE */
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
static const PepperType TYPE_BYTES_VAL = { TYPE_BYTES, {{0}} };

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

/* ---------- Type trace (--dump-types) ----------
 * While enabled, every node visit during checking records the computed type.
 * The dumper walks the AST and looks nodes up here. Enable before check(),
 * then walk with checker_type_trace_find(). */

void checker_type_trace_enable(bool on);
bool checker_type_trace_find(const ASTNode* node, PepperType* out);

/* Set the directory used to resolve local (file) module imports during
 * checking. Pass the dirname of the file being checked; NULL (default)
 * resolves module paths as-is. Mirrors the runtime's relative resolution. */
void checker_set_module_dir(const char* dir);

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

/* ---------- REPL persistent type-checker state ---------- */

#include "common/table.h"

/* Persistent type-checker state for REPL mode.
 * Owned by the REPL loop, passed to check_repl() on each input.
 * Stores symbols, function signatures, and breed definitions that
 * persist across REPL inputs. All data is malloc-allocated (NOT arena).
 * Internal value types (PersistentSymbol, PersistentFnSig,
 * PersistentBreedInfo) are private to checker.c -- callers treat
 * CheckerState as opaque. */
typedef struct {
    Table symbols;    /* name -> PersistentSymbol* (malloc'd) */
    Table functions;  /* name -> PersistentFnSig* (malloc'd) */
    Table breeds;     /* name -> PersistentBreedInfo* (malloc'd) */
    Table enums;      /* name -> PersistentEnumInfo* (malloc'd, private) */
} CheckerState;

typedef struct {
    CheckerState saved;
    bool active;
} CheckerStateSnapshot;

/* Initialize a CheckerState (empty tables). */
void checker_state_init(CheckerState* cs);

/* Free all persistent type data in a CheckerState. */
void checker_state_free(CheckerState* cs);

/* Pre-register native functions (bark, input) into CheckerState.
 * Called once at REPL startup, before any user input. */
void checker_state_preregister_natives(CheckerState* cs);

/* Deep snapshot for REPL transaction rollback after a runtime failure. */
void checker_state_snapshot_take(const CheckerState* state,
                                 CheckerStateSnapshot* snapshot);
void checker_state_snapshot_restore(CheckerState* state,
                                    CheckerStateSnapshot* snapshot);
void checker_state_snapshot_discard(CheckerStateSnapshot* snapshot);

/* Type-check a REPL input with persistent state.
 * Seeds the Checker from CheckerState before checking, and on success,
 * harvests new definitions back into CheckerState (atomic commit).
 * On error, CheckerState is unchanged (atomic rejection). */
CheckResult check_repl(ASTNode* program, const char* source,
                       Arena* arena, CheckerState* state);

#endif /* PEPPER_CHECKER_H */
