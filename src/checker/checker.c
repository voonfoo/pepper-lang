
#include "checker/checker.h"
#include "diagnostic/diagnostic.h"
#include "parser/ast.h"
#include "parser/parser.h"
#include "common/arena.h"
#include "common/array.h"
#include "common/table.h"
#include "common/strings.h"
#include "common/file_utils.h"
#include "lexer/token.h"
#include "stdlib/stdlib.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Portable strdup (POSIX strdup not available under strict C17). */
static char* checker_strdup(const char* s) {
    size_t len = strlen(s);
    char* copy = malloc(len + 1);
    if (copy != NULL) memcpy(copy, s, len + 1);
    return copy;
}

/* Duplicate a non-null-terminated string of known length. */
static char* checker_strndup(const char* s, int len) {
    char* copy = malloc((size_t)(len + 1));
    if (copy != NULL) {
        memcpy(copy, s, (size_t)len);
        copy[len] = '\0';
    }
    return copy;
}

/* ---------- Type name utility ---------- */

const char* type_name(PepperTypeKind kind) {
    switch (kind) {
        case TYPE_INT:      return "int";
        case TYPE_FLOAT:    return "float";
        case TYPE_BOOL:     return "bool";
        case TYPE_STR:      return "str";
        case TYPE_VOID:     return "void";
        case TYPE_ERROR:    return "<error>";
        case TYPE_ARRAY:    return "[?]";
        case TYPE_DICT:     return "dict";
        case TYPE_SET:      return "set";
        case TYPE_TUPLE:    return "(?)";
        case TYPE_MATRIX:   return "matrix";
        case TYPE_BYTES:    return "bytes";
        case TYPE_BREED:    return "<breed>";
        case TYPE_ENUM:     return "<enum>";
        case TYPE_FUNCTION: return "fn(?)";
        case TYPE_RESULT:   return "result[?]";
        case TYPE_MAYBE:    return "maybe[?]";
    }
    return "<unknown>";
}

static void type_name_to_buffer(const PepperType* type, StringBuffer* buf) {
    switch (type->kind) {
        case TYPE_INT:      string_buffer_append(buf, "int", 3); break;
        case TYPE_FLOAT:    string_buffer_append(buf, "float", 5); break;
        case TYPE_BOOL:     string_buffer_append(buf, "bool", 4); break;
        case TYPE_STR:      string_buffer_append(buf, "str", 3); break;
        case TYPE_VOID:     string_buffer_append(buf, "void", 4); break;
        case TYPE_ERROR:    string_buffer_append(buf, "<error>", 7); break;
        case TYPE_MATRIX:   string_buffer_append(buf, "matrix", 6); break;
        case TYPE_BYTES:    string_buffer_append(buf, "bytes", 5); break;
        case TYPE_ARRAY:
            string_buffer_append_char(buf, '[');
            if (type->array.element_type != NULL) {
                type_name_to_buffer(type->array.element_type, buf);
            } else {
                string_buffer_append_char(buf, '?');
            }
            string_buffer_append_char(buf, ']');
            break;
        case TYPE_DICT:
            string_buffer_append(buf, "dict[", 5);
            if (type->dict.key_type != NULL) {
                type_name_to_buffer(type->dict.key_type, buf);
            } else {
                string_buffer_append_char(buf, '?');
            }
            string_buffer_append(buf, ", ", 2);
            if (type->dict.value_type != NULL) {
                type_name_to_buffer(type->dict.value_type, buf);
            } else {
                string_buffer_append_char(buf, '?');
            }
            string_buffer_append_char(buf, ']');
            break;
        case TYPE_SET:
            string_buffer_append(buf, "set[", 4);
            if (type->set.element_type != NULL) {
                type_name_to_buffer(type->set.element_type, buf);
            } else {
                string_buffer_append_char(buf, '?');
            }
            string_buffer_append_char(buf, ']');
            break;
        case TYPE_TUPLE:
            string_buffer_append_char(buf, '(');
            for (int i = 0; i < type->tuple.count; i++) {
                if (i > 0) string_buffer_append(buf, ", ", 2);
                type_name_to_buffer(&type->tuple.element_types[i], buf);
            }
            string_buffer_append_char(buf, ')');
            break;
        case TYPE_BREED:
            if (type->breed.name != NULL) {
                string_buffer_append(buf, type->breed.name, type->breed.name_len);
            } else {
                string_buffer_append(buf, "<breed>", 7);
            }
            break;
        case TYPE_ENUM:
            if (type->enum_type.name != NULL) {
                string_buffer_append(buf, type->enum_type.name, type->enum_type.name_len);
            } else {
                string_buffer_append(buf, "<enum>", 6);
            }
            break;
        case TYPE_FUNCTION:
            string_buffer_append(buf, "fn(", 3);
            for (int i = 0; i < type->function.param_count; i++) {
                if (i > 0) string_buffer_append(buf, ", ", 2);
                type_name_to_buffer(&type->function.param_types[i], buf);
            }
            string_buffer_append_char(buf, ')');
            if (type->function.return_type != NULL &&
                type->function.return_type->kind != TYPE_VOID) {
                string_buffer_append(buf, ": ", 2);
                type_name_to_buffer(type->function.return_type, buf);
            }
            break;
        case TYPE_RESULT:
            string_buffer_append(buf, "result[", 7);
            if (type->result.ok_type != NULL) {
                type_name_to_buffer(type->result.ok_type, buf);
            } else {
                string_buffer_append_char(buf, '?');
            }
            string_buffer_append_char(buf, ']');
            break;
        case TYPE_MAYBE:
            string_buffer_append(buf, "maybe[", 6);
            if (type->maybe.element_type != NULL) {
                type_name_to_buffer(type->maybe.element_type, buf);
            } else {
                string_buffer_append_char(buf, '?');
            }
            string_buffer_append_char(buf, ']');
            break;
        default:
            string_buffer_append(buf, "<unknown>", 9);
            break;
    }
}

const char* type_name_full(const PepperType* type) {
    /* Simple types: return a string literal (no buffer needed).
     * This allows two type_name_full calls in the same printf to work
     * because the pointers are independent static strings. */
    if (type->kind != TYPE_ARRAY && type->kind != TYPE_DICT &&
        type->kind != TYPE_SET && type->kind != TYPE_TUPLE &&
        type->kind != TYPE_BREED && type->kind != TYPE_FUNCTION &&
        type->kind != TYPE_RESULT && type->kind != TYPE_MAYBE) {
        return type_name(type->kind);
    }
    /* Rotate a small ring of buffers so multiple calls in a single printf
     * (e.g. "expected X, got Y") return independent strings instead of all
     * aliasing one shared buffer and printing the same last-formatted type. */
    static StringBuffer ring[4] = {{0}};
    static int next_buf = 0;
    StringBuffer* buf = &ring[next_buf];
    next_buf = (next_buf + 1) & 3;
    if (buf->data != NULL) {
        buf->count = 0; /* Reset without free -- reuse existing allocation */
    } else {
        string_buffer_init(buf);
    }
    type_name_to_buffer(type, buf);
    return string_buffer_to_cstr(buf);
}

bool types_equal(const PepperType* a, const PepperType* b) {
    if (a->kind != b->kind) return false;
    if (a->kind == TYPE_ARRAY) {
        if (a->array.element_type == NULL || b->array.element_type == NULL) {
            return a->array.element_type == b->array.element_type;
        }
        return types_equal(a->array.element_type, b->array.element_type);
    }
    if (a->kind == TYPE_DICT) {
        return types_equal(a->dict.key_type, b->dict.key_type) &&
               types_equal(a->dict.value_type, b->dict.value_type);
    }
    if (a->kind == TYPE_SET) {
        return types_equal(a->set.element_type, b->set.element_type);
    }
    if (a->kind == TYPE_TUPLE) {
        if (a->tuple.count != b->tuple.count) return false;
        for (int i = 0; i < a->tuple.count; i++) {
            if (!types_equal(&a->tuple.element_types[i], &b->tuple.element_types[i])) return false;
        }
        return true;
    }
    if (a->kind == TYPE_BREED) {
        return a->breed.name_len == b->breed.name_len &&
               memcmp(a->breed.name, b->breed.name, (size_t)a->breed.name_len) == 0;
    }
    if (a->kind == TYPE_ENUM) {
        if (a->enum_type.name == NULL || b->enum_type.name == NULL) {
            return a->enum_type.name == b->enum_type.name;
        }
        return a->enum_type.name_len == b->enum_type.name_len &&
               memcmp(a->enum_type.name, b->enum_type.name,
                      (size_t)a->enum_type.name_len) == 0;
    }
    if (a->kind == TYPE_FUNCTION) {
        if (a->function.param_count != b->function.param_count) return false;
        for (int i = 0; i < a->function.param_count; i++) {
            if (!types_equal(&a->function.param_types[i], &b->function.param_types[i]))
                return false;
        }
        /* Compare return types (NULL means void) */
        if (a->function.return_type == NULL && b->function.return_type == NULL) return true;
        if (a->function.return_type == NULL || b->function.return_type == NULL) return false;
        return types_equal(a->function.return_type, b->function.return_type);
    }
    if (a->kind == TYPE_RESULT) {
        if (a->result.ok_type == NULL || b->result.ok_type == NULL) {
            return a->result.ok_type == b->result.ok_type;
        }
        return types_equal(a->result.ok_type, b->result.ok_type);
    }
    if (a->kind == TYPE_MAYBE) {
        if (a->maybe.element_type == NULL || b->maybe.element_type == NULL) {
            return a->maybe.element_type == b->maybe.element_type;
        }
        return types_equal(a->maybe.element_type, b->maybe.element_type);
    }
    return true;  /* Simple types: equal if kind matches */
}

/* Helper to clone a PepperType onto the arena (for compound types). */
static PepperType* clone_type(const PepperType* src, Arena* arena) {
    PepperType* t = arena_new(arena, PepperType, 1);
    *t = *src;
    return t;
}

/* ---------- Internal: Symbol ---------- */

typedef struct {
    PepperType type;
    bool is_mutable;
    int decl_line;
    int decl_column;
} Symbol;

/* ---------- Internal: FunctionSignature ---------- */

typedef struct {
    const char* name;
    int name_len;
    PepperType* param_types;   /* Arena-allocated array */
    int param_count;
    int required_param_count;  /* params without defaults (min args) */
    bool* has_default;         /* parallel array, has_default[i] = true if param i has a default */
    PepperType return_type;
    bool accepts_any;          /* For bark() built-in: accept any arg type */
    bool numeric_args;         /* For math builtins: accept int OR float args */
    bool is_static;            /* Breed 'static trick' -- called on the breed itself */
    int decl_line;
    int decl_column;
} FunctionSignature;

/* ---------- Internal: SymbolTable (scope stack) ---------- */

typedef struct {
    Table* scopes;
    int scope_count;
    int scope_capacity;
} SymbolTable;

static void symtable_init(SymbolTable* st) {
    st->scope_count = 0;
    st->scope_capacity = 8;
    st->scopes = calloc((size_t)st->scope_capacity, sizeof(Table));
    if (st->scopes == NULL) return;
}

static void symtable_push_scope(SymbolTable* st) {
    if (st->scope_count >= st->scope_capacity) {
        int new_cap = st->scope_capacity * 2;
        Table* new_scopes = calloc((size_t)new_cap, sizeof(Table));
        if (new_scopes == NULL) return;
        memcpy(new_scopes, st->scopes, (size_t)st->scope_count * sizeof(Table));
        free(st->scopes);
        st->scopes = new_scopes;
        st->scope_capacity = new_cap;
    }
    table_init(&st->scopes[st->scope_count]);
    st->scope_count++;
}

static void symtable_pop_scope(SymbolTable* st) {
    if (st->scope_count <= 0) return;
    st->scope_count--;
    table_free(&st->scopes[st->scope_count]);
}

static bool symtable_define(SymbolTable* st, const char* name, int name_len,
                            Symbol* sym) {
    if (st->scope_count <= 0) return false;
    Table* top = &st->scopes[st->scope_count - 1];
    /* Check if already exists in current scope */
    if (table_get(top, name, name_len) != NULL) {
        return false; /* already declared */
    }
    table_set(top, name, name_len, sym);
    return true;
}

static Symbol* symtable_lookup(SymbolTable* st, const char* name, int name_len) {
    for (int i = st->scope_count - 1; i >= 0; i--) {
        void* val = table_get(&st->scopes[i], name, name_len);
        if (val != NULL) return (Symbol*)val;
    }
    return NULL;
}

static bool symtable_exists_in_current(SymbolTable* st, const char* name,
                                       int name_len) {
    if (st->scope_count <= 0) return false;
    Table* top = &st->scopes[st->scope_count - 1];
    return table_get(top, name, name_len) != NULL;
}

static void symtable_free(SymbolTable* st) {
    for (int i = 0; i < st->scope_count; i++) {
        table_free(&st->scopes[i]);
    }
    free(st->scopes);
    st->scopes = NULL;
    st->scope_count = 0;
    st->scope_capacity = 0;
}

/* ---------- Internal: BreedInfo ---------- */

typedef struct BreedInfo {
    const char* name;
    int name_len;
    PepperType* field_types;   /* MERGED: parent fields first, then child fields */
    const char** field_names;  /* MERGED */
    int* field_name_lens;      /* MERGED */
    int field_count;           /* MERGED total */
    int own_field_count;       /* child's own fields only */
    struct BreedInfo* parent;  /* NULL if no parent */
    /* Methods are stored as FunctionSignature entries in the functions table
     * with prefix "BreedName.methodName" */
} BreedInfo;

/* ---------- Internal: EnumInfo ---------- */

typedef struct EnumInfo {
    const char* name;
    int name_len;
    const char** member_names;  /* arena */
    int* member_name_lens;      /* arena */
    int* member_values;         /* arena */
    int member_count;
} EnumInfo;

/* Look up a member of an enum; returns its value or -1 when absent. */
static int enum_member_value(EnumInfo* ei, const char* name, int len) {
    for (int i = 0; i < ei->member_count; i++) {
        if (ei->member_name_lens[i] == len &&
            memcmp(ei->member_names[i], name, (size_t)len) == 0) {
            return ei->member_values[i];
        }
    }
    return -1;
}

/* ---------- Persistent type structs (malloc'd, for REPL CheckerState) ---------- */

/* Persistent (malloc'd) equivalents of arena-allocated checker types.
 * These survive across REPL inputs in CheckerState. */
typedef struct {
    PepperType type;       /* For compound types, nested pointers are malloc'd */
    bool is_mutable;
} PersistentSymbol;

typedef struct {
    char* name;            /* malloc'd copy */
    int name_len;
    PepperType* param_types;  /* malloc'd array */
    int param_count;
    int required_param_count;
    bool* has_default;     /* malloc'd array (NULL if no defaults) */
    PepperType return_type;
    bool accepts_any;
    bool numeric_args;
    bool is_static;
} PersistentFnSig;

typedef struct PersistentBreedInfo {
    char* name;            /* malloc'd copy */
    int name_len;
    PepperType* field_types;      /* malloc'd array */
    char** field_names;           /* malloc'd array of malloc'd strings */
    int* field_name_lens;         /* malloc'd array */
    int field_count;
    int own_field_count;
    struct PersistentBreedInfo* parent;  /* pointer into CheckerState.breeds table */
} PersistentBreedInfo;

/* Deep-clone a PepperType using malloc (not arena).
 * For simple types, just copies the kind. For compound types, recursively
 * malloc's nested structures. */
static PepperType clone_type_malloc(const PepperType* src) {
    PepperType result = *src;
    switch (src->kind) {
        case TYPE_ARRAY:
            if (src->array.element_type != NULL) {
                result.array.element_type = malloc(sizeof(PepperType));
                *result.array.element_type = clone_type_malloc(src->array.element_type);
            }
            break;
        case TYPE_DICT:
            if (src->dict.key_type != NULL) {
                result.dict.key_type = malloc(sizeof(PepperType));
                *result.dict.key_type = clone_type_malloc(src->dict.key_type);
            }
            if (src->dict.value_type != NULL) {
                result.dict.value_type = malloc(sizeof(PepperType));
                *result.dict.value_type = clone_type_malloc(src->dict.value_type);
            }
            break;
        case TYPE_SET:
            if (src->set.element_type != NULL) {
                result.set.element_type = malloc(sizeof(PepperType));
                *result.set.element_type = clone_type_malloc(src->set.element_type);
            }
            break;
        case TYPE_TUPLE:
            if (src->tuple.count > 0 && src->tuple.element_types != NULL) {
                result.tuple.element_types = malloc(sizeof(PepperType) * (size_t)src->tuple.count);
                for (int i = 0; i < src->tuple.count; i++) {
                    result.tuple.element_types[i] = clone_type_malloc(&src->tuple.element_types[i]);
                }
            }
            break;
        case TYPE_ENUM:
            if (src->enum_type.name != NULL) {
                char* ename_copy = malloc((size_t)(src->enum_type.name_len + 1));
                memcpy(ename_copy, src->enum_type.name, (size_t)src->enum_type.name_len);
                ename_copy[src->enum_type.name_len] = '\0';
                result.enum_type.name = ename_copy;
                result.enum_type.name_len = src->enum_type.name_len;
            }
            break;
        case TYPE_BREED:
            if (src->breed.name != NULL) {
                char* name_copy = malloc((size_t)(src->breed.name_len + 1));
                memcpy(name_copy, src->breed.name, (size_t)src->breed.name_len);
                name_copy[src->breed.name_len] = '\0';
                result.breed.name = name_copy;
            }
            break;
        case TYPE_FUNCTION:
            if (src->function.param_count > 0 && src->function.param_types != NULL) {
                result.function.param_types = malloc(sizeof(PepperType) * (size_t)src->function.param_count);
                for (int i = 0; i < src->function.param_count; i++) {
                    result.function.param_types[i] = clone_type_malloc(&src->function.param_types[i]);
                }
            }
            if (src->function.return_type != NULL) {
                result.function.return_type = malloc(sizeof(PepperType));
                *result.function.return_type = clone_type_malloc(src->function.return_type);
            }
            break;
        case TYPE_RESULT:
            if (src->result.ok_type != NULL) {
                result.result.ok_type = malloc(sizeof(PepperType));
                *result.result.ok_type = clone_type_malloc(src->result.ok_type);
            }
            break;
        case TYPE_MAYBE:
            if (src->maybe.element_type != NULL) {
                result.maybe.element_type = malloc(sizeof(PepperType));
                *result.maybe.element_type = clone_type_malloc(src->maybe.element_type);
            }
            break;
        default:
            /* Simple types: INT, FLOAT, BOOL, STR, VOID, ERROR, MATRIX */
            break;
    }
    return result;
}

/* Free malloc'd compound type data. Does NOT free the PepperType struct itself
 * (it may be embedded in a PersistentSymbol or PersistentFnSig). */
static void free_type_malloc(PepperType* type) {
    switch (type->kind) {
        case TYPE_ARRAY:
            if (type->array.element_type != NULL) {
                free_type_malloc(type->array.element_type);
                free(type->array.element_type);
            }
            break;
        case TYPE_DICT:
            if (type->dict.key_type != NULL) {
                free_type_malloc(type->dict.key_type);
                free(type->dict.key_type);
            }
            if (type->dict.value_type != NULL) {
                free_type_malloc(type->dict.value_type);
                free(type->dict.value_type);
            }
            break;
        case TYPE_SET:
            if (type->set.element_type != NULL) {
                free_type_malloc(type->set.element_type);
                free(type->set.element_type);
            }
            break;
        case TYPE_TUPLE:
            if (type->tuple.element_types != NULL) {
                for (int i = 0; i < type->tuple.count; i++) {
                    free_type_malloc(&type->tuple.element_types[i]);
                }
                free(type->tuple.element_types);
            }
            break;
        case TYPE_BREED:
            if (type->breed.name != NULL) {
                free((void*)type->breed.name);
            }
            break;
        case TYPE_ENUM:
            if (type->enum_type.name != NULL) {
                free((void*)type->enum_type.name);
            }
            break;
        case TYPE_FUNCTION:
            if (type->function.param_types != NULL) {
                for (int i = 0; i < type->function.param_count; i++) {
                    free_type_malloc(&type->function.param_types[i]);
                }
                free(type->function.param_types);
            }
            if (type->function.return_type != NULL) {
                free_type_malloc(type->function.return_type);
                free(type->function.return_type);
            }
            break;
        case TYPE_RESULT:
            if (type->result.ok_type != NULL) {
                free_type_malloc(type->result.ok_type);
                free(type->result.ok_type);
            }
            break;
        case TYPE_MAYBE:
            if (type->maybe.element_type != NULL) {
                free_type_malloc(type->maybe.element_type);
                free(type->maybe.element_type);
            }
            break;
        default:
            break;
    }
}

/* Check if source type can be assigned to target type.
 * For non-breed types, this is identical to types_equal.
 * For breed types, walks the source breed's parent chain looking for target. */
static bool types_assignable(const PepperType* target, const PepperType* source,
                              const Table* breeds) {
    /* Non-breed types: exact match required */
    if (target->kind != TYPE_BREED || source->kind != TYPE_BREED) {
        return types_equal(target, source);
    }

    /* Same breed name: trivially assignable */
    if (types_equal(target, source)) return true;

    /* Walk source's parent chain looking for target breed name */
    const char* target_name = target->breed.name;
    int target_name_len = target->breed.name_len;

    BreedInfo* bi = (BreedInfo*)table_get((Table*)breeds, source->breed.name, source->breed.name_len);
    if (bi == NULL) return false;

    BreedInfo* cursor = bi->parent;
    while (cursor != NULL) {
        if (cursor->name_len == target_name_len &&
            memcmp(cursor->name, target_name, (size_t)target_name_len) == 0) {
            return true;
        }
        cursor = cursor->parent;
    }
    return false;
}

/* Persistent enum info for REPL CheckerState (all malloc'd). */
typedef struct {
    char* name;
    int name_len;
    int member_count;
    char** member_names;
    int* member_name_lens;
    int* member_values;
} PersistentEnumInfo;

/* ---------- Internal: Checker state ---------- */

typedef struct {
    ASTNode* program;
    const char* source;
    Arena* arena;
    SymbolTable symbols;
    Table functions;
    Table breeds;              /* breed name -> BreedInfo* */
    Table enums;               /* enum name -> EnumInfo* */
    DynArray errors;
    int error_count;
    bool had_error;
    PepperType current_fn_return;
    bool in_function;
    bool in_method;            /* true when checking a breed method */
    bool in_static;            /* true when checking a 'static trick' body (no paw) */
    const char* current_breed; /* breed name if in_method is true */
    int current_breed_len;
    bool in_override;          /* true when checking an overriding trick (for super validation) */
    const char* current_override_parent_breed;  /* parent breed name for super resolution */
    int current_override_parent_breed_len;
    int loop_depth;            /* 0 = not in loop, >0 = nested loop depth */
    /* Labels of enclosing loops for `sit label` / `stay label` validation. */
    struct { const char* name; int len; } loop_labels[32];
    int loop_label_count;
    bool repl_mode;            /* true when running check_repl() */
    CheckerState* repl_state;  /* persistent state (only set in REPL mode) */
    bool keep_top_scope;       /* module checkers: leave the top-level scope
                                * populated so imported names stay discoverable */
} Checker;

static PepperType check_breed_trick_call(Checker* c, ASTNode* node, Token method_name,
                                    PepperType recv_type, bool class_level);

static EnumInfo* find_enum(Checker* c, const char* name, int len);

/* Local module loading (defined after check_retrieve; used by check_program's
 * pass-0 import pre-pass, which runs before those definitions). */
static void import_local_module(Checker* c, ASTNode* node);
static Checker* load_module_for_check(const char* resolved, char** err_msg);
static bool import_module_name(Checker* c, Checker* mod, Token name);

/* ---------- Error reporting ---------- */

static void type_error(Checker* c, ASTNode* node, const char* fmt, ...) {
    c->had_error = true;
    c->error_count++;

    char buf[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    int len = (int)strlen(buf);
    char* msg = arena_alloc(c->arena, (size_t)(len + 1), 1);
    memcpy(msg, buf, (size_t)(len + 1));

    TypeErrorInfo err;
    err.message = msg;
    err.line = node ? node->line : 0;
    err.column = node ? node->column : 0;
    ARRAY_PUSH(c->errors, TypeErrorInfo, err);
}

/* ---------- Hashability check ---------- */

static bool is_hashable_type_full(const PepperType* type) {
    switch (type->kind) {
        case TYPE_INT:
        case TYPE_FLOAT:
        case TYPE_STR:
        case TYPE_BOOL:
        case TYPE_ENUM:
        case TYPE_BYTES:
            return true;
        case TYPE_TUPLE:
            /* Tuple is hashable if all elements are hashable */
            for (int i = 0; i < type->tuple.count; i++) {
                if (!is_hashable_type_full(&type->tuple.element_types[i])) return false;
            }
            return true;
        default:
            return false;
    }
}

/* ---------- Type resolution from annotation ---------- */

/* True if a token's lexeme equals the given C string. */
static bool token_text_eq(Token t, const char* s) {
    size_t len = strlen(s);
    return (size_t)t.length == len && memcmp(t.start, s, len) == 0;
}

/* Build a result[T] / maybe[T] PepperType with an arena-cloned inner pointer. */
static PepperType make_result_type(Checker* c, const PepperType* ok) {
    PepperType t;
    t.kind = TYPE_RESULT;
    t.result.ok_type = clone_type(ok, c->arena);
    return t;
}
static PepperType make_maybe_type(Checker* c, const PepperType* elem) {
    PepperType t;
    t.kind = TYPE_MAYBE;
    t.maybe.element_type = clone_type(elem, c->arena);
    return t;
}

static PepperType resolve_type(Checker* c, ASTNode* type_ann) {
    if (type_ann == NULL) return TYPE_VOID_VAL;

    Token name = type_ann->type_ann.name;

    /* Contextual result[T] / maybe[T] type: an identifier with lexeme
     * 'result' or 'maybe' carrying an inner type. */
    if (name.type == TOKEN_IDENTIFIER && type_ann->type_ann.inner_type != NULL &&
        (token_text_eq(name, "result") || token_text_eq(name, "maybe"))) {
        PepperType inner = resolve_type(c, type_ann->type_ann.inner_type);
        if (inner.kind == TYPE_ERROR) return TYPE_ERROR_VAL;
        return token_text_eq(name, "result") ? make_result_type(c, &inner)
                                              : make_maybe_type(c, &inner);
    }

    /* Tuple type: (T1, T2, ..., TN) -- parser stores TOKEN_LEFT_PAREN as name type */
    if (name.type == TOKEN_LEFT_PAREN) {
        int param_count = type_ann->type_ann.fn_param_count;
        ASTNode** param_nodes = type_ann->type_ann.fn_param_types;

        PepperType* elem_types = arena_new(c->arena, PepperType, param_count);
        for (int i = 0; i < param_count; i++) {
            elem_types[i] = resolve_type(c, param_nodes[i]);
            if (elem_types[i].kind == TYPE_ERROR) return TYPE_ERROR_VAL;
        }

        PepperType result;
        result.kind = TYPE_TUPLE;
        result.tuple.element_types = elem_types;
        result.tuple.count = param_count;
        return result;
    }

    /* Array type: [T] -- parser stores TOKEN_LEFT_BRACKET as name type */
    if (name.type == TOKEN_LEFT_BRACKET) {
        ASTNode* inner = type_ann->type_ann.inner_type;
        if (inner == NULL) {
            type_error(c, type_ann, "missing element type in array type annotation");
            return TYPE_ERROR_VAL;
        }
        PepperType inner_type = resolve_type(c, inner);
        if (inner_type.kind == TYPE_ERROR) return TYPE_ERROR_VAL;

        /* Build compound TYPE_ARRAY */
        PepperType* elem = clone_type(&inner_type, c->arena);
        PepperType result;
        result.kind = TYPE_ARRAY;
        result.array.element_type = elem;
        return result;
    }

    /* Function type: fn(T1, T2): R */
    if (name.type == TOKEN_FN) {
        int param_count = type_ann->type_ann.fn_param_count;
        PepperType* param_types = NULL;
        if (param_count > 0) {
            param_types = arena_new(c->arena, PepperType, param_count);
            for (int i = 0; i < param_count; i++) {
                param_types[i] = resolve_type(c, type_ann->type_ann.fn_param_types[i]);
                if (param_types[i].kind == TYPE_ERROR) return TYPE_ERROR_VAL;
            }
        }
        PepperType* return_type = NULL;
        if (type_ann->type_ann.fn_return_type != NULL) {
            PepperType rt = resolve_type(c, type_ann->type_ann.fn_return_type);
            if (rt.kind == TYPE_ERROR) return TYPE_ERROR_VAL;
            return_type = clone_type(&rt, c->arena);
        }
        PepperType result;
        result.kind = TYPE_FUNCTION;
        result.function.param_types = param_types;
        result.function.param_count = param_count;
        result.function.return_type = return_type;
        return result;
    }

    /* Dict type: dict[K, V] */
    if (name.type == TOKEN_DICT_TYPE) {
        ASTNode* key_ann = type_ann->type_ann.inner_type;
        ASTNode* val_ann = (type_ann->type_ann.fn_param_count > 0)
                           ? type_ann->type_ann.fn_param_types[0] : NULL;

        if (key_ann == NULL || val_ann == NULL) {
            type_error(c, type_ann, "dict type requires key and value types: dict[K, V]");
            return TYPE_ERROR_VAL;
        }

        PepperType key_type = resolve_type(c, key_ann);
        if (key_type.kind == TYPE_ERROR) return TYPE_ERROR_VAL;

        /* Enforce hashable key type (DICT-07) */
        if (!is_hashable_type_full(&key_type)) {
            type_error(c, key_ann, "dict key type must be hashable (int, float, str, bool, enum, or hashable tuple), got %s",
                       type_name_full(&key_type));
            return TYPE_ERROR_VAL;
        }

        PepperType val_type = resolve_type(c, val_ann);
        if (val_type.kind == TYPE_ERROR) return TYPE_ERROR_VAL;

        PepperType result;
        result.kind = TYPE_DICT;
        result.dict.key_type = clone_type(&key_type, c->arena);
        result.dict.value_type = clone_type(&val_type, c->arena);
        return result;
    }

    /* Set type: set[T] */
    if (name.type == TOKEN_SET_TYPE) {
        ASTNode* elem_ann = type_ann->type_ann.inner_type;
        if (elem_ann == NULL) {
            type_error(c, type_ann, "set type requires element type: set[T]");
            return TYPE_ERROR_VAL;
        }

        PepperType elem_type = resolve_type(c, elem_ann);
        if (elem_type.kind == TYPE_ERROR) return TYPE_ERROR_VAL;

        /* Enforce hashable element type (SET-06) */
        if (!is_hashable_type_full(&elem_type)) {
            type_error(c, elem_ann, "set element type must be hashable (int, float, str, bool, enum, or hashable tuple), got %s",
                       type_name_full(&elem_type));
            return TYPE_ERROR_VAL;
        }

        PepperType result;
        result.kind = TYPE_SET;
        result.set.element_type = clone_type(&elem_type, c->arena);
        return result;
    }

    /* Match token type directly for known type keywords */
    switch (name.type) {
        case TOKEN_INT_TYPE:    return TYPE_INT_VAL;
        case TOKEN_FLOAT_TYPE:  return TYPE_FLOAT_VAL;
        case TOKEN_STR_TYPE:    return TYPE_STR_VAL;
        case TOKEN_BOOL_TYPE:   return TYPE_BOOL_VAL;
        case TOKEN_MATRIX_TYPE: return TYPE_MATRIX_VAL;
        default: break;
    }

    /* Check if it's a registered breed name */
    if (name.type == TOKEN_IDENTIFIER) {
        /* Built-in bytes type (reserved word usable only in type position) */
        if (name.length == 5 && memcmp(name.start, "bytes", 5) == 0) {
            return TYPE_BYTES_VAL;
        }

        BreedInfo* bi = (BreedInfo*)table_get(&c->breeds, name.start, name.length);
        if (bi != NULL) {
            PepperType result;
            result.kind = TYPE_BREED;
            result.breed.name = bi->name;
            result.breed.name_len = bi->name_len;
            return result;
        }

        /* Or a registered enum name (int-backed named constant set) */
        EnumInfo* ei = find_enum(c, name.start, name.length);
        if (ei != NULL) {
            PepperType result;
            result.kind = TYPE_ENUM;
            result.enum_type.name = ei->name;
            result.enum_type.name_len = ei->name_len;
            return result;
        }
    }

    type_error(c, type_ann, "unknown type '%.*s'", name.length, name.start);
    return TYPE_ERROR_VAL;
}

/* ---------- Function Signature registry ---------- */

static void register_function_signature(Checker* c, ASTNode* fn_def) {
    Token name = fn_def->fn_def.name;

    /* Resolve return type */
    PepperType return_type = resolve_type(c, fn_def->fn_def.return_type);

    /* Resolve parameter types */
    int param_count = fn_def->fn_def.param_count;
    PepperType* param_types = NULL;
    if (param_count > 0) {
        param_types = arena_new(c->arena, PepperType, param_count);
        for (int i = 0; i < param_count; i++) {
            ASTNode* param = fn_def->fn_def.params[i];
            param_types[i] = resolve_type(c, param->param.type_ann);
        }
    }

    /* Process default parameter info */
    int default_count = fn_def->fn_def.default_count;
    int required = param_count - default_count;
    bool* has_default = NULL;
    if (param_count > 0) {
        has_default = arena_new(c->arena, bool, param_count);
        for (int i = 0; i < param_count; i++) {
            has_default[i] = (fn_def->fn_def.defaults != NULL &&
                              fn_def->fn_def.defaults[i] != NULL);
        }
    }

    /* Note: default value type validation deferred to check_fn_def (Pass 2)
     * because check_node is not yet forward-declared at registration time. */

    /* Create and store signature */
    FunctionSignature* sig = arena_new(c->arena, FunctionSignature, 1);
    sig->name = name.start;
    sig->name_len = name.length;
    sig->param_types = param_types;
    sig->param_count = param_count;
    sig->required_param_count = required;
    sig->has_default = has_default;
    sig->return_type = return_type;
    sig->accepts_any = false;
    sig->decl_line = fn_def->line;
    sig->decl_column = fn_def->column;

    table_set(&c->functions, name.start, name.length, sig);

    /* Also define a symbol with TYPE_FUNCTION so the function name can be
     * used as a first-class value (passed, returned, stored in variables) */
    PepperType fn_type;
    fn_type.kind = TYPE_FUNCTION;
    fn_type.function.param_types = param_types;
    fn_type.function.param_count = param_count;
    fn_type.function.return_type = (return_type.kind != TYPE_VOID)
        ? clone_type(&return_type, c->arena) : NULL;
    Symbol* fn_sym = arena_new(c->arena, Symbol, 1);
    fn_sym->type = fn_type;
    fn_sym->is_mutable = false;
    fn_sym->decl_line = fn_def->line;
    fn_sym->decl_column = fn_def->column;
    symtable_define(&c->symbols, name.start, name.length, fn_sym);
}

static void register_builtin_bark(Checker* c) {
    FunctionSignature* sig = arena_new(c->arena, FunctionSignature, 1);
    sig->name = "bark";
    sig->name_len = 4;
    sig->param_types = NULL;
    sig->param_count = 1;
    sig->required_param_count = 1;
    sig->has_default = NULL;
    sig->return_type = TYPE_VOID_VAL;
    sig->accepts_any = true;
    sig->decl_line = 0;
    sig->decl_column = 0;

    table_set(&c->functions, "bark", 4, sig);
}

static void register_builtin_input(Checker* c) {
    FunctionSignature* sig = arena_new(c->arena, FunctionSignature, 1);
    sig->name = "input";
    sig->name_len = 5;
    sig->param_types = arena_new(c->arena, PepperType, 1);
    sig->param_types[0] = TYPE_STR_VAL;
    sig->param_count = 1;
    sig->required_param_count = 1;
    sig->has_default = NULL;
    sig->return_type = TYPE_STR_VAL;
    sig->accepts_any = false;
    sig->decl_line = 0;
    sig->decl_column = 0;

    table_set(&c->functions, "input", 5, sig);
}

static void register_builtin_new_blank_breed(Checker* c) {
    FunctionSignature* sig = arena_new(c->arena, FunctionSignature, 1);
    sig->name = "new_blank_breed";
    sig->name_len = 16;
    sig->param_types = NULL;
    sig->param_count = 1;
    sig->required_param_count = 1;
    sig->has_default = NULL;
    sig->return_type = TYPE_VOID_VAL;
    sig->accepts_any = true;
    sig->decl_line = 0;
    sig->decl_column = 0;

    table_set(&c->functions, "new_blank_breed", 15, sig);
}

static void register_builtin_assert(Checker* c) {
    FunctionSignature* sig = arena_new(c->arena, FunctionSignature, 1);
    sig->name = "assert";
    sig->name_len = 6;
    sig->param_types = arena_new(c->arena, PepperType, 1);
    sig->param_types[0] = TYPE_BOOL_VAL;
    sig->param_count = 1;
    sig->required_param_count = 1;
    sig->has_default = NULL;
    sig->return_type = TYPE_VOID_VAL;
    sig->accepts_any = false;
    sig->decl_line = 0;
    sig->decl_column = 0;

    table_set(&c->functions, "assert", 6, sig);
}

static FunctionSignature* lookup_function(Checker* c, const char* name,
                                          int name_len) {
    void* val = table_get(&c->functions, name, name_len);
    return (FunctionSignature*)val;
}

/* ---------- Forward declarations for check functions ---------- */

static PepperType check_node(Checker* c, ASTNode* node, const PepperType* expected);
static PepperType check_dig(Checker* c, ASTNode* node);

/* ---------- all_paths_return analysis ---------- */

static bool all_paths_return(ASTNode* node) {
    if (node == NULL) return false;

    switch (node->type) {
        case NODE_RETURN:
            return true;

        case NODE_BLOCK: {
            /* A block returns if its last statement returns */
            if (node->block.stmt_count == 0) return false;
            return all_paths_return(
                node->block.stmts[node->block.stmt_count - 1]);
        }

        case NODE_IF: {
            /* An if/esniff/else returns ONLY if:
             * 1. There IS an else branch
             * 2. The then branch returns
             * 3. ALL esniff branches return
             * 4. The else branch returns */
            if (node->if_stmt.else_block == NULL) return false;
            if (!all_paths_return(node->if_stmt.then_block)) return false;
            for (int i = 0; i < node->if_stmt.esniff_count; i++) {
                if (!all_paths_return(node->if_stmt.esniff_blocks[i]))
                    return false;
            }
            return all_paths_return(node->if_stmt.else_block);
        }

        case NODE_DIG: {
            /* A dig/bone returns on all paths if every bone arm body returns and
             * the (mandatory) else body returns. */
            if (node->dig_stmt.else_body == NULL) return false;
            for (int i = 0; i < node->dig_stmt.bone_count; i++) {
                if (!all_paths_return(node->dig_stmt.bone_bodies[i])) return false;
            }
            return all_paths_return(node->dig_stmt.else_body);
        }

        case NODE_EXPRESSION_STMT:
            return all_paths_return(node->expr_stmt.expr);

        default:
            return false;
    }
}

/* ---------- Literal type checking ---------- */

static PepperType check_literal(Checker* c, ASTNode* node) {
    (void)c;
    switch (node->literal.value.type) {
        case TOKEN_INT_LITERAL:      return TYPE_INT_VAL;
        case TOKEN_FLOAT_LITERAL:    return TYPE_FLOAT_VAL;
        case TOKEN_STRING:
        case TOKEN_RAW_STRING:
        case TOKEN_MULTILINE_STRING: return TYPE_STR_VAL;
        case TOKEN_TRUE:
        case TOKEN_FALSE:              return TYPE_BOOL_VAL;
        default:                     return TYPE_ERROR_VAL;
    }
}

/* ---------- Identifier type checking ---------- */

/* Levenshtein edit distance between two strings (lengths capped for safety). */
static int levenshtein(const char* a, int alen, const char* b, int blen) {
    if (alen > 64) alen = 64;
    if (blen > 64) blen = 64;
    if (alen == 0) return blen;
    if (blen == 0) return alen;

    int prev[65], curr[65];
    for (int j = 0; j <= blen; j++) prev[j] = j;
    for (int i = 1; i <= alen; i++) {
        curr[0] = i;
        for (int j = 1; j <= blen; j++) {
            int cost = (a[i - 1] == b[j - 1]) ? 0 : 1;
            int del = prev[j] + 1;
            int ins = curr[j - 1] + 1;
            int sub = prev[j - 1] + cost;
            int m = del < ins ? del : ins;
            if (sub < m) m = sub;
            curr[j] = m;
        }
        for (int j = 0; j <= blen; j++) prev[j] = curr[j];
    }
    return prev[blen];
}

/* Consider every live key in `scope` as a correction candidate for `name`. */
static void suggest_from_table(Table* scope, const char* name, int len,
                               const char** best, int* best_len, int* best_dist) {
    if (scope->entries == NULL) return;
    for (int i = 0; i < scope->capacity; i++) {
        Entry* e = &scope->entries[i];
        if (!e->is_occupied || e->is_tombstone || e->key == NULL) continue;
        int d = levenshtein(name, len, e->key, e->key_length);
        if (d < *best_dist) {
            *best_dist = d;
            *best = e->key;
            *best_len = e->key_length;
        }
    }
}

/* Write " -- did you mean 'X'?" into `out` when a defined name (variable or
 * function) is a close edit-distance match for the undefined `name`; otherwise
 * write the empty string. */
static void name_suggestion(Checker* c, const char* name, int len,
                            char* out, size_t out_size) {
    out[0] = '\0';
    const char* best = NULL;
    int best_len = 0;
    int best_dist = 1 << 30;

    for (int s = c->symbols.scope_count - 1; s >= 0; s--) {
        suggest_from_table(&c->symbols.scopes[s], name, len, &best, &best_len, &best_dist);
    }
    suggest_from_table(&c->functions, name, len, &best, &best_len, &best_dist);

    /* Only suggest a genuinely close name: at most a third of its length, and
     * never an exact match (the name is, by definition, undefined). */
    int threshold = len / 3;
    if (threshold < 1) threshold = 1;
    if (threshold > 3) threshold = 3;
    if (best != NULL && best_dist > 0 && best_dist <= threshold) {
        snprintf(out, out_size, " -- did you mean '%.*s'?", best_len, best);
    }
}

static PepperType check_identifier(Checker* c, ASTNode* node) {
    Token name = node->identifier.name;

    /* "paw" is valid only inside breed methods */
    if (name.type == TOKEN_PAW ||
        (name.length == 3 && memcmp(name.start, "paw", 3) == 0)) {
        if (!c->in_method) {
            type_error(c, node, "'paw' can only be used inside breed methods");
            return TYPE_ERROR_VAL;
        }
        if (c->in_static) {
            type_error(c, node, "'paw' is not available inside a static trick");
            return TYPE_ERROR_VAL;
        }
        /* Return the current breed type */
        PepperType result;
        result.kind = TYPE_BREED;
        result.breed.name = c->current_breed;
        result.breed.name_len = c->current_breed_len;
        return result;
    }

    /* "super" is valid only inside overriding breed methods, and only as super.method() */
    if (name.type == TOKEN_SUPER ||
        (name.length == 5 && memcmp(name.start, "super", 5) == 0)) {
        /* super as a standalone identifier is handled by check_call for super.method().
         * If we reach here, it means super is used outside a call context.
         * Return the parent breed type for member access patterns. */
        if (!c->in_method) {
            type_error(c, node, "'super' can only be used inside a breed trick.");
            return TYPE_ERROR_VAL;
        }
        if (!c->in_override) {
            type_error(c, node, "'super' can only be used inside an overriding trick.");
            return TYPE_ERROR_VAL;
        }
        /* Return the parent breed type so super.method() resolves properly */
        PepperType result;
        result.kind = TYPE_BREED;
        result.breed.name = c->current_override_parent_breed;
        result.breed.name_len = c->current_override_parent_breed_len;
        return result;
    }

    Symbol* sym = symtable_lookup(&c->symbols, name.start, name.length);
    if (sym == NULL) {
        /* A bare breed name is a class value (needed for the
         * new_blank_breed(cls) builtin and passed to helpers). */
        BreedInfo* bi = (BreedInfo*)table_get(&c->breeds, name.start, name.length);
        if (bi != NULL) {
            PepperType bt;
            bt.kind = TYPE_BREED;
            bt.breed.name = bi->name;
            bt.breed.name_len = bi->name_len;
            return bt;
        }
        /* A bare enum name is a namespace, not a value. */
        EnumInfo* ei = find_enum(c, name.start, name.length);
        if (ei != NULL) {
            type_error(c, node,
                       "enum '%.*s' cannot be used as a value; access a member like %.*s.%.*s",
                       name.length, name.start,
                       name.length, name.start,
                       ei->member_name_lens[0], ei->member_names[0]);
            return TYPE_ERROR_VAL;
        }
        char sugg[128];
        name_suggestion(c, name.start, name.length, sugg, sizeof(sugg));
        type_error(c, node, "undefined variable '%.*s'%s", name.length, name.start, sugg);
        return TYPE_ERROR_VAL;
    }
    return sym->type;
}

/* ---------- Unary operator type checking ---------- */

static PepperType check_unary(Checker* c, ASTNode* node) {
    PepperType operand_type = check_node(c, node->unary.operand, NULL);

    /* Poison propagation */
    if (operand_type.kind == TYPE_ERROR) return TYPE_ERROR_VAL;

    TokenType op = node->unary.op;
    switch (op) {
        case TOKEN_MINUS:
            if (operand_type.kind == TYPE_INT)   return TYPE_INT_VAL;
            if (operand_type.kind == TYPE_FLOAT) return TYPE_FLOAT_VAL;
            type_error(c, node, "unary '-' requires int or float operand, got %s",
                       type_name(operand_type.kind));
            return TYPE_ERROR_VAL;

        case TOKEN_NOT:
            if (operand_type.kind == TYPE_BOOL) return TYPE_BOOL_VAL;
            type_error(c, node, "'not' requires bool operand, got %s",
                       type_name(operand_type.kind));
            return TYPE_ERROR_VAL;

        case TOKEN_TILDE:
            if (operand_type.kind == TYPE_INT) return TYPE_INT_VAL;
            type_error(c, node, "bitwise '~' requires an int operand, got %s",
                       type_name(operand_type.kind));
            return TYPE_ERROR_VAL;

        default:
            type_error(c, node, "unknown unary operator");
            return TYPE_ERROR_VAL;
    }
}

/* ---------- Binary operator type checking ---------- */

static PepperType check_binary(Checker* c, ASTNode* node) {
    PepperType left_type  = check_node(c, node->binary.left, NULL);
    PepperType right_type = check_node(c, node->binary.right, NULL);

    /* Poison propagation: if either side is error, silently propagate */
    if (left_type.kind == TYPE_ERROR || right_type.kind == TYPE_ERROR) {
        return TYPE_ERROR_VAL;
    }

    TokenType op = node->binary.op;

    switch (op) {
        /* Arithmetic: +, -, *, /, % */
        case TOKEN_PLUS:
        case TOKEN_MINUS:
        case TOKEN_STAR:
        case TOKEN_SLASH:
        case TOKEN_PERCENT:
        case TOKEN_POW:
            if (op == TOKEN_POW) {
                /* int ** int -> int (negative exponent is a runtime error);
                 * any float operand -> float. */
                if (left_type.kind == TYPE_INT && right_type.kind == TYPE_INT)
                    return TYPE_INT_VAL;
                if ((left_type.kind == TYPE_FLOAT &&
                     (right_type.kind == TYPE_FLOAT || right_type.kind == TYPE_INT)) ||
                    (left_type.kind == TYPE_INT && right_type.kind == TYPE_FLOAT) ||
                    (left_type.kind == TYPE_FLOAT && right_type.kind == TYPE_FLOAT))
                    return TYPE_FLOAT_VAL;
                type_error(c, node,
                           "type error: operator '**' requires numeric operands, got %s and %s",
                           type_name(left_type.kind),
                           type_name(right_type.kind));
                return TYPE_ERROR_VAL;
            }
            if (left_type.kind == TYPE_INT && right_type.kind == TYPE_INT)
                return TYPE_INT_VAL;
            if (left_type.kind == TYPE_FLOAT && right_type.kind == TYPE_FLOAT)
                return TYPE_FLOAT_VAL;
            /* String concatenation only for + */
            if (op == TOKEN_PLUS && left_type.kind == TYPE_STR &&
                right_type.kind == TYPE_STR)
                return TYPE_STR_VAL;
            /* Matrix element-wise arithmetic: +, -, * */
            if (left_type.kind == TYPE_MATRIX && right_type.kind == TYPE_MATRIX) {
                /* Only +, -, * (not / or %) */
                if (op == TOKEN_SLASH || op == TOKEN_PERCENT) {
                    type_error(c, node, "type error: operator '%s' not supported for matrix. Use element-wise methods.",
                               token_type_name(op));
                    return TYPE_ERROR_VAL;
                }
                return TYPE_MATRIX_VAL;
            }
            /* Matrix scalar broadcasting: matrix op scalar, scalar op matrix */
            if ((left_type.kind == TYPE_MATRIX &&
                 (right_type.kind == TYPE_FLOAT || right_type.kind == TYPE_INT)) ||
                ((left_type.kind == TYPE_FLOAT || left_type.kind == TYPE_INT) &&
                 right_type.kind == TYPE_MATRIX)) {
                if (op == TOKEN_SLASH || op == TOKEN_PERCENT) {
                    type_error(c, node, "type error: operator '%s' not supported for matrix scalar operations.",
                               token_type_name(op));
                    return TYPE_ERROR_VAL;
                }
                return TYPE_MATRIX_VAL;
            }
            type_error(c, node,
                       "type error: operator '%s' not supported for %s and %s",
                       token_type_name(op),
                       type_name(left_type.kind),
                       type_name(right_type.kind));
            return TYPE_ERROR_VAL;

        /* Bitwise: &, |, ^, <<, >> -- int operands only */
        case TOKEN_AMP:
        case TOKEN_PIPE:
        case TOKEN_CARET:
        case TOKEN_SHL:
        case TOKEN_SHR:
            if (left_type.kind == TYPE_INT && right_type.kind == TYPE_INT)
                return TYPE_INT_VAL;
            type_error(c, node,
                       "type error: bitwise operator '%s' requires int operands, got %s and %s",
                       token_type_name(op),
                       type_name(left_type.kind),
                       type_name(right_type.kind));
            return TYPE_ERROR_VAL;

        /* Comparison: ==, !=, <, >, <=, >= */
        case TOKEN_EQUAL_EQUAL:
        case TOKEN_BANG_EQUAL:
            /* Same-enum equality (members compare by int value) */
            if (left_type.kind == TYPE_ENUM) {
                if (types_equal(&left_type, &right_type)) return TYPE_BOOL_VAL;
                type_error(c, node,
                           "type error: cannot compare %s with %s",
                           type_name_full(&left_type),
                           type_name_full(&right_type));
                return TYPE_ERROR_VAL;
            }
            /* Same-type equality for int, float, str, bool */
            if (left_type.kind == right_type.kind &&
                (left_type.kind == TYPE_INT || left_type.kind == TYPE_FLOAT ||
                 left_type.kind == TYPE_STR || left_type.kind == TYPE_BOOL))
                return TYPE_BOOL_VAL;
            /* Structural equality for dicts, sets, tuples, and matrices --
             * require matching element/key/value types, not just the same kind,
             * so dict[int,str] == dict[str,int] is a type error. */
            if ((left_type.kind == TYPE_DICT || left_type.kind == TYPE_SET ||
                 left_type.kind == TYPE_TUPLE || left_type.kind == TYPE_MATRIX ||
                 left_type.kind == TYPE_BYTES) &&
                types_equal(&left_type, &right_type))
                return TYPE_BOOL_VAL;
            type_error(c, node,
                       "type error: operator '%s' not supported for %s and %s",
                       token_type_name(op),
                       type_name_full(&left_type),
                       type_name_full(&right_type));
            return TYPE_ERROR_VAL;

        case TOKEN_LESS:
        case TOKEN_LESS_EQUAL:
        case TOKEN_GREATER:
        case TOKEN_GREATER_EQUAL:
            /* Same-enum ordering (members compare by int value) */
            if (left_type.kind == TYPE_ENUM) {
                if (types_equal(&left_type, &right_type)) return TYPE_BOOL_VAL;
                type_error(c, node,
                           "type error: cannot order %s with %s",
                           type_name_full(&left_type),
                           type_name_full(&right_type));
                return TYPE_ERROR_VAL;
            }
            /* Ordering for int, float, and str (lexicographic by code point) */
            if (left_type.kind == right_type.kind &&
                (left_type.kind == TYPE_INT || left_type.kind == TYPE_FLOAT ||
                 left_type.kind == TYPE_STR))
                return TYPE_BOOL_VAL;
            type_error(c, node,
                       "type error: operator '%s' not supported for %s and %s",
                       token_type_name(op),
                       type_name(left_type.kind),
                       type_name(right_type.kind));
            return TYPE_ERROR_VAL;

        /* Logical: and, or */
        case TOKEN_AND:
        case TOKEN_OR:
            if (left_type.kind == TYPE_BOOL && right_type.kind == TYPE_BOOL)
                return TYPE_BOOL_VAL;
            type_error(c, node,
                       "type error: operator '%s' requires bool operands, got %s and %s",
                       token_type_name(op),
                       type_name(left_type.kind),
                       type_name(right_type.kind));
            return TYPE_ERROR_VAL;

        /* Range: .. */
        case TOKEN_DOT_DOT:
            if (left_type.kind == TYPE_INT && right_type.kind == TYPE_INT)
                return TYPE_INT_VAL;
            type_error(c, node,
                       "type error: range operator '..' requires int operands, got %s and %s",
                       type_name(left_type.kind),
                       type_name(right_type.kind));
            return TYPE_ERROR_VAL;

        default:
            type_error(c, node, "unknown binary operator");
            return TYPE_ERROR_VAL;
    }
}

/* ---------- Variable declaration type checking ---------- */

static PepperType check_var_decl(Checker* c, ASTNode* node) {
    Token name = node->var_decl.name;

    /* Every variable MUST have an initializer */
    if (node->var_decl.initializer == NULL) {
        type_error(c, node, "variable '%.*s' must have an initializer",
                   name.length, name.start);
        return TYPE_ERROR_VAL;
    }

    /* Determine the variable's type */
    PepperType var_type;
    if (node->var_decl.type_ann != NULL) {
        /* Explicit type annotation -- resolve first, then check initializer
         * with expected type so empty arrays can infer element type */
        var_type = resolve_type(c, node->var_decl.type_ann);
        PepperType init_type = check_node(c, node->var_decl.initializer, &var_type);

        if (var_type.kind != TYPE_ERROR && init_type.kind != TYPE_ERROR &&
            !types_assignable(&var_type, &init_type, &c->breeds)) {
            type_error(c, node, "type error: expected %s, got %s",
                       type_name_full(&var_type), type_name_full(&init_type));
            /* Recover: fall through and still define the variable with its
             * annotated type, so later uses don't cascade into spurious
             * 'undefined variable' errors. The reported mismatch already fails
             * the compile. */
        }
    } else {
        /* No annotation -- check initializer without expected type */
        PepperType init_type = check_node(c, node->var_decl.initializer, NULL);
        /* No annotation -- infer from initializer */
        if (init_type.kind == TYPE_ARRAY && init_type.array.element_type == NULL) {
            type_error(c, node, "cannot infer type of empty array; add a type annotation");
            return TYPE_ERROR_VAL;
        }
        var_type = init_type;
    }

    /* Cannot use void expression as variable value */
    if (var_type.kind == TYPE_VOID) {
        type_error(c, node, "cannot use void expression as value");
        return TYPE_ERROR_VAL;
    }

    /* Check for re-declaration in current scope */
    if (symtable_exists_in_current(&c->symbols, name.start, name.length)) {
        type_error(c, node, "variable '%.*s' already declared in this scope",
                   name.length, name.start);
        return TYPE_ERROR_VAL;
    }

    /* Define in symbol table */
    Symbol* sym = arena_new(c->arena, Symbol, 1);
    sym->type = var_type;
    sym->is_mutable = node->var_decl.is_mutable;
    sym->decl_line = node->line;
    sym->decl_column = node->column;
    symtable_define(&c->symbols, name.start, name.length, sym);

    return TYPE_VOID_VAL;
}

/* ---------- Assignment type checking ---------- */

static PepperType check_assign(Checker* c, ASTNode* node) {
    /* Index assignment: arr[i] = val */
    if (node->assign.target != NULL &&
        node->assign.target->type == NODE_INDEX) {
        PepperType obj_type = check_node(c, node->assign.target->index_expr.object, NULL);
        PepperType idx_type = check_node(c, node->assign.target->index_expr.index, NULL);
        PepperType val_type = check_node(c, node->assign.value, NULL);

        if (obj_type.kind == TYPE_ERROR || idx_type.kind == TYPE_ERROR ||
            val_type.kind == TYPE_ERROR) {
            return TYPE_VOID_VAL;
        }

        if (obj_type.kind == TYPE_TUPLE) {
            type_error(c, node, "Tuples are immutable -- can't assign to tuple elements.");
            return TYPE_ERROR_VAL;
        }

        if (obj_type.kind == TYPE_ARRAY) {
            if (idx_type.kind != TYPE_INT) {
                type_error(c, node, "array index must be int, got %s",
                           type_name(idx_type.kind));
                return TYPE_ERROR_VAL;
            }
            if (obj_type.array.element_type != NULL &&
                !types_equal(&val_type, obj_type.array.element_type)) {
                type_error(c, node, "type error: expected %s, got %s",
                           type_name_full(obj_type.array.element_type),
                           type_name_full(&val_type));
            }
            return TYPE_VOID_VAL;
        }
        if (obj_type.kind == TYPE_DICT) {
            if (obj_type.dict.key_type != NULL &&
                !types_equal(&idx_type, obj_type.dict.key_type)) {
                type_error(c, node, "dict key must be %s, got %s",
                           type_name_full(obj_type.dict.key_type),
                           type_name_full(&idx_type));
                return TYPE_ERROR_VAL;
            }
            if (obj_type.dict.value_type != NULL &&
                !types_equal(&val_type, obj_type.dict.value_type)) {
                type_error(c, node, "type error: expected %s, got %s",
                           type_name_full(obj_type.dict.value_type),
                           type_name_full(&val_type));
            }
            return TYPE_VOID_VAL;
        }
        type_error(c, node, "only arrays and dicts support index assignment.");
        return TYPE_ERROR_VAL;
    }

    /* Member assignment: obj.field = val */
    if (node->assign.target != NULL &&
        node->assign.target->type == NODE_MEMBER) {
        PepperType obj_type = check_node(c, node->assign.target->member.object, NULL);
        PepperType val_type = check_node(c, node->assign.value, NULL);

        if (obj_type.kind == TYPE_ERROR || val_type.kind == TYPE_ERROR) {
            return TYPE_VOID_VAL;
        }

        if (obj_type.kind == TYPE_BREED) {
            Token field_name = node->assign.target->member.name;
            BreedInfo* bi = (BreedInfo*)table_get(&c->breeds,
                                                   obj_type.breed.name,
                                                   obj_type.breed.name_len);
            if (bi != NULL) {
                int field_idx = -1;
                for (int i = 0; i < bi->field_count; i++) {
                    if (bi->field_name_lens[i] == field_name.length &&
                        memcmp(bi->field_names[i], field_name.start,
                               (size_t)field_name.length) == 0) {
                        field_idx = i;
                        break;
                    }
                }
                if (field_idx == -1) {
                    type_error(c, node, "breed '%.*s' has no field '%.*s'",
                               bi->name_len, bi->name,
                               field_name.length, field_name.start);
                    return TYPE_ERROR_VAL;
                }
                if (val_type.kind != TYPE_ERROR &&
                    bi->field_types[field_idx].kind != TYPE_ERROR &&
                    !types_assignable(&bi->field_types[field_idx], &val_type, &c->breeds)) {
                    type_error(c, node, "type error: expected %s, got %s",
                               type_name_full(&bi->field_types[field_idx]),
                               type_name_full(&val_type));
                }
                return TYPE_VOID_VAL;
            }
        }

        type_error(c, node, "type '%s' does not support field assignment",
                   type_name_full(&obj_type));
        return TYPE_ERROR_VAL;
    }

    /* The target must be an identifier */
    if (node->assign.target == NULL ||
        node->assign.target->type != NODE_IDENTIFIER) {
        type_error(c, node, "invalid assignment target");
        return TYPE_ERROR_VAL;
    }

    Token name = node->assign.target->identifier.name;
    Symbol* sym = symtable_lookup(&c->symbols, name.start, name.length);

    if (sym == NULL) {
        char sugg[128];
        name_suggestion(c, name.start, name.length, sugg, sizeof(sugg));
        type_error(c, node, "undefined variable '%.*s'%s", name.length, name.start, sugg);
        return TYPE_ERROR_VAL;
    }

    /* Enforce immutability: let variables cannot be reassigned */
    if (!sym->is_mutable) {
        type_error(c, node, "cannot assign to immutable variable '%.*s'",
                   name.length, name.start);
        return TYPE_ERROR_VAL;
    }

    /* Check the assigned value's type matches the variable's type */
    PepperType value_type = check_node(c, node->assign.value, NULL);
    if (value_type.kind != TYPE_ERROR && sym->type.kind != TYPE_ERROR &&
        !types_assignable(&sym->type, &value_type, &c->breeds)) {
        type_error(c, node, "type error: expected %s, got %s",
                   type_name_full(&sym->type), type_name_full(&value_type));
    }

    return TYPE_VOID_VAL;
}

/* ---------- Block type checking (no scope push -- callers manage scope) ---------- */

static PepperType check_block_stmts(Checker* c, ASTNode* node) {
    for (int i = 0; i < node->block.stmt_count; i++) {
        check_node(c, node->block.stmts[i], NULL);
    }
    return TYPE_VOID_VAL;
}

/* ---------- Block type checking (with scope push/pop) ---------- */

static PepperType check_block(Checker* c, ASTNode* node) {
    symtable_push_scope(&c->symbols);
    check_block_stmts(c, node);
    symtable_pop_scope(&c->symbols);
    return TYPE_VOID_VAL;
}

/* ---------- Method call type checking on built-in types ---------- */

static PepperType check_method_call(Checker* c, ASTNode* node) {
    /* node is NODE_CALL whose callee is NODE_MEMBER */
    ASTNode* member_node = node->call.callee;
    ASTNode* receiver = member_node->member.object;
    Token method_name = member_node->member.name;

    /* Type-check the receiver */
    /* Class-level call: `BreedName.trick(...)` where BreedName is a breed
     * namespace (breeds are not variables, so plain lookup would fail). */
    if (receiver != NULL && receiver->type == NODE_IDENTIFIER) {
        Token oname = receiver->identifier.name;
        if (symtable_lookup(&c->symbols, oname.start, oname.length) == NULL) {
            BreedInfo* ns_bi = (BreedInfo*)table_get(&c->breeds,
                                                      oname.start, oname.length);
            if (ns_bi != NULL) {
                PepperType ns_type;
                ns_type.kind = TYPE_BREED;
                ns_type.breed.name = ns_bi->name;
                ns_type.breed.name_len = ns_bi->name_len;
                PepperType result2 = check_breed_trick_call(c, node, method_name,
                                                        ns_type, true);
                return result2;
            }
        }
    }

    PepperType recv_type = check_node(c, receiver, NULL);
    if (recv_type.kind == TYPE_ERROR) return TYPE_ERROR_VAL;

    if (recv_type.kind == TYPE_STR) {
        /* String methods */
        if (method_name.length == 6 && memcmp(method_name.start, "length", 6) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "length() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            return TYPE_INT_VAL;
        }
        if (method_name.length == 8 && memcmp(method_name.start, "contains", 8) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "contains() takes exactly 1 argument.");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_STR) {
                type_error(c, node->call.args[0],
                           "contains() argument must be str, got %s",
                           type_name(arg_type.kind));
                return TYPE_ERROR_VAL;
            }
            return TYPE_BOOL_VAL;
        }
        if (method_name.length == 4 && memcmp(method_name.start, "find", 4) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "find() takes exactly 1 argument.");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_STR) {
                type_error(c, node->call.args[0],
                           "find() argument must be str, got %s",
                           type_name(arg_type.kind));
                return TYPE_ERROR_VAL;
            }
            return TYPE_INT_VAL;
        }
        if (method_name.length == 5 && memcmp(method_name.start, "slice", 5) == 0) {
            if (node->call.arg_count != 2) {
                type_error(c, node, "slice() takes exactly 2 arguments.");
                return TYPE_ERROR_VAL;
            }
            for (int i = 0; i < 2; i++) {
                PepperType arg_type = check_node(c, node->call.args[i], NULL);
                if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_INT) {
                    type_error(c, node->call.args[i],
                               "slice() argument %d must be int, got %s",
                               i + 1, type_name(arg_type.kind));
                    return TYPE_ERROR_VAL;
                }
            }
            return TYPE_STR_VAL;
        }
        if (method_name.length == 5 && memcmp(method_name.start, "split", 5) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "split() takes exactly 1 argument.");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_STR) {
                type_error(c, node->call.args[0],
                           "split() argument must be str, got %s",
                           type_name(arg_type.kind));
                return TYPE_ERROR_VAL;
            }
            /* Returns [str] -- array of strings */
            PepperType result;
            result.kind = TYPE_ARRAY;
            result.array.element_type = clone_type(&TYPE_STR_VAL, c->arena);
            return result;
        }
        if (method_name.length == 5 && memcmp(method_name.start, "chars", 5) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "chars() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            /* Returns [str] -- one single-codepoint string per character */
            PepperType result;
            result.kind = TYPE_ARRAY;
            result.array.element_type = clone_type(&TYPE_STR_VAL, c->arena);
            return result;
        }
        if (method_name.length == 5 && memcmp(method_name.start, "count", 5) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "count() takes exactly 1 argument.");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_STR) {
                type_error(c, node->call.args[0],
                           "count() argument must be str, got %s",
                           type_name(arg_type.kind));
                return TYPE_ERROR_VAL;
            }
            return TYPE_INT_VAL;
        }
        if (method_name.length == 7 && memcmp(method_name.start, "reverse", 7) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "reverse() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            return TYPE_STR_VAL;
        }
        if (method_name.length == 7 && memcmp(method_name.start, "char_at", 7) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "char_at() takes exactly 1 argument.");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_INT) {
                type_error(c, node->call.args[0],
                           "char_at() index must be int, got %s",
                           type_name(arg_type.kind));
                return TYPE_ERROR_VAL;
            }
            return TYPE_STR_VAL;
        }
        if (method_name.length == 4 && memcmp(method_name.start, "join", 4) == 0) {
            type_error(c, node, "join() is not available on strings (arrays only)");
            return TYPE_ERROR_VAL;
        }
        type_error(c, node, "string has no method '%.*s'. Available methods: length, contains, slice, split, chars, count, reverse, char_at",
                   method_name.length, method_name.start);
        return TYPE_ERROR_VAL;
    }

    if (recv_type.kind == TYPE_ARRAY) {
        /* Array methods */
        if (method_name.length == 6 && memcmp(method_name.start, "length", 6) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "length() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            return TYPE_INT_VAL;
        }
        if (method_name.length == 4 && memcmp(method_name.start, "push", 4) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "push() takes exactly 1 argument.");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && recv_type.array.element_type != NULL &&
                !types_equal(&arg_type, recv_type.array.element_type)) {
                type_error(c, node->call.args[0],
                           "push() argument must be %s, got %s",
                           type_name_full(recv_type.array.element_type),
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return recv_type;  /* Return array type for method chaining */
        }
        if (method_name.length == 4 && memcmp(method_name.start, "sort", 4) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "sort() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            if (recv_type.array.element_type != NULL) {
                PepperTypeKind ek = recv_type.array.element_type->kind;
                if (ek != TYPE_INT && ek != TYPE_FLOAT && ek != TYPE_STR &&
                    ek != TYPE_BOOL && ek != TYPE_ERROR) {
                    type_error(c, node, "sort() needs an array of int, float, str, or bool.");
                    return TYPE_ERROR_VAL;
                }
            }
            return recv_type;  /* sorts in place ascending, returns the array */
        }
        if (method_name.length == 7 && memcmp(method_name.start, "reverse", 7) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "reverse() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            return recv_type;  /* reverses in place, returns the array */
        }

        if (method_name.length == 9 && memcmp(method_name.start, "sort_desc", 9) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "sort_desc() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            if (recv_type.array.element_type != NULL) {
                PepperTypeKind ek = recv_type.array.element_type->kind;
                if (ek != TYPE_INT && ek != TYPE_FLOAT && ek != TYPE_STR &&
                    ek != TYPE_BOOL && ek != TYPE_ERROR) {
                    type_error(c, node, "sort_desc() needs an array of int, float, str, or bool.");
                    return TYPE_ERROR_VAL;
                }
            }
            return recv_type;  /* sorts in place descending, returns the array */
        }
        if (method_name.length == 5 && memcmp(method_name.start, "clear", 5) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "clear() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            return recv_type;  /* removes all elements, returns the array */
        }
        if (method_name.length == 6 && memcmp(method_name.start, "insert", 6) == 0) {
            if (node->call.arg_count != 2) {
                type_error(c, node, "insert() takes exactly 2 arguments (index, value).");
                return TYPE_ERROR_VAL;
            }
            PepperType idx_type = check_node(c, node->call.args[0], NULL);
            if (idx_type.kind != TYPE_INT && idx_type.kind != TYPE_ERROR) {
                type_error(c, node->call.args[0],
                           "insert() index must be int, got %s",
                           type_name(idx_type.kind));
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[1], NULL);
            if (arg_type.kind != TYPE_ERROR && recv_type.array.element_type != NULL &&
                !types_equal(&arg_type, recv_type.array.element_type)) {
                type_error(c, node->call.args[1],
                           "insert() value must be %s, got %s",
                           type_name_full(recv_type.array.element_type),
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return recv_type;  /* inserts in place, returns the array */
        }
        if (method_name.length == 9 && memcmp(method_name.start, "remove_at", 9) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "remove_at() takes exactly 1 argument (index).");
                return TYPE_ERROR_VAL;
            }
            PepperType idx_type = check_node(c, node->call.args[0], NULL);
            if (idx_type.kind != TYPE_INT && idx_type.kind != TYPE_ERROR) {
                type_error(c, node->call.args[0],
                           "remove_at() index must be int, got %s",
                           type_name(idx_type.kind));
                return TYPE_ERROR_VAL;
            }
            return (recv_type.array.element_type != NULL)
                       ? *recv_type.array.element_type : TYPE_ERROR_VAL;
        }
        if (method_name.length == 6 && memcmp(method_name.start, "extend", 6) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "extend() takes exactly 1 argument (an array).");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_ARRAY) {
                type_error(c, node->call.args[0],
                           "extend() argument must be an array, got %s",
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            if (arg_type.kind == TYPE_ARRAY &&
                recv_type.array.element_type != NULL &&
                arg_type.array.element_type != NULL &&
                !types_equal(recv_type.array.element_type, arg_type.array.element_type)) {
                type_error(c, node->call.args[0],
                           "extend() argument must be %s, got %s",
                           type_name_full(&recv_type), type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return recv_type;  /* appends in place, returns the array */
        }
        if (method_name.length == 3 && memcmp(method_name.start, "sum", 3) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "sum() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            if (recv_type.array.element_type != NULL) {
                PepperTypeKind ek = recv_type.array.element_type->kind;
                if (ek == TYPE_INT) return TYPE_INT_VAL;
                if (ek == TYPE_FLOAT) return TYPE_FLOAT_VAL;
                if (ek != TYPE_ERROR) {
                    type_error(c, node, "sum() needs an array of int or float.");
                    return TYPE_ERROR_VAL;
                }
            }
            return TYPE_ERROR_VAL;
        }
        if (method_name.length == 8 && memcmp(method_name.start, "index_of", 8) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "index_of() takes exactly 1 argument.");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && recv_type.array.element_type != NULL &&
                !types_equal(&arg_type, recv_type.array.element_type)) {
                type_error(c, node->call.args[0],
                           "index_of() argument must be %s, got %s",
                           type_name_full(recv_type.array.element_type),
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return TYPE_INT_VAL;
        }
        if (method_name.length == 5 && memcmp(method_name.start, "count", 5) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "count() takes exactly 1 argument.");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && recv_type.array.element_type != NULL &&
                !types_equal(&arg_type, recv_type.array.element_type)) {
                type_error(c, node->call.args[0],
                           "count() argument must be %s, got %s",
                           type_name_full(recv_type.array.element_type),
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return TYPE_INT_VAL;
        }
        if (method_name.length == 6 && memcmp(method_name.start, "unique", 6) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "unique() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            return recv_type;  /* same array type [T] */
        }
        if (method_name.length == 9 && memcmp(method_name.start, "enumerate", 9) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "enumerate() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            /* enumerate() -> [(int, T)] : array of (index, element) tuples. */
            PepperType* tup = arena_new(c->arena, PepperType, 2);
            tup[0] = TYPE_INT_VAL;
            tup[1] = (recv_type.array.element_type != NULL)
                     ? *recv_type.array.element_type : TYPE_ERROR_VAL;
            PepperType* tuple_t = arena_new(c->arena, PepperType, 1);
            tuple_t->kind = TYPE_TUPLE;
            tuple_t->tuple.element_types = tup;
            tuple_t->tuple.count = 2;
            PepperType result;
            result.kind = TYPE_ARRAY;
            result.array.element_type = tuple_t;
            return result;
        }
        if (method_name.length == 3 &&
            (memcmp(method_name.start, "min", 3) == 0 || memcmp(method_name.start, "max", 3) == 0)) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "min()/max() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            if (recv_type.array.element_type != NULL) {
                PepperTypeKind ek = recv_type.array.element_type->kind;
                if (ek == TYPE_INT || ek == TYPE_FLOAT || ek == TYPE_STR) {
                    return *recv_type.array.element_type;
                }
                if (ek != TYPE_ERROR) {
                    type_error(c, node, "min()/max() needs an array of int, float, or str.");
                    return TYPE_ERROR_VAL;
                }
            }
            return TYPE_ERROR_VAL;
        }
        if (method_name.length == 3 && memcmp(method_name.start, "pop", 3) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "pop() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            if (recv_type.array.element_type != NULL) {
                return *recv_type.array.element_type;
            }
            return TYPE_ERROR_VAL;
        }
        if (method_name.length == 4 && memcmp(method_name.start, "join", 4) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "join() takes exactly 1 argument.");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_STR) {
                type_error(c, node->call.args[0],
                           "join() argument must be str, got %s",
                           type_name(arg_type.kind));
                return TYPE_ERROR_VAL;
            }
            return TYPE_STR_VAL;
        }
        /* elements() -> [T] -- returns self (arrays are already indexable) */
        if (method_name.length == 8 && memcmp(method_name.start, "elements", 8) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "elements() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            return recv_type;  /* Returns same array type */
        }
        type_error(c, node, "array has no method '%.*s'. Available methods: length, push, pop, sort, sort_desc, reverse, clear, insert, remove_at, extend, sum, min, max, index_of, count, unique, enumerate, join, elements",
                   method_name.length, method_name.start);
        return TYPE_ERROR_VAL;
    }

    if (recv_type.kind == TYPE_DICT) {
        /* has(key) -> bool */
        if (method_name.length == 3 && memcmp(method_name.start, "has", 3) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "has() takes exactly 1 argument.");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && recv_type.dict.key_type != NULL &&
                !types_equal(&arg_type, recv_type.dict.key_type)) {
                type_error(c, node->call.args[0],
                           "has() argument must be %s, got %s",
                           type_name_full(recv_type.dict.key_type),
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return TYPE_BOOL_VAL;
        }
        /* get(key, default) -> V */
        if (method_name.length == 3 && memcmp(method_name.start, "get", 3) == 0) {
            if (node->call.arg_count != 2) {
                type_error(c, node, "get() takes exactly 2 arguments (key, default).");
                return TYPE_ERROR_VAL;
            }
            PepperType key_arg = check_node(c, node->call.args[0], NULL);
            if (key_arg.kind != TYPE_ERROR && recv_type.dict.key_type != NULL &&
                !types_equal(&key_arg, recv_type.dict.key_type)) {
                type_error(c, node->call.args[0],
                           "get() key must be %s, got %s",
                           type_name_full(recv_type.dict.key_type),
                           type_name_full(&key_arg));
                return TYPE_ERROR_VAL;
            }
            PepperType default_arg = check_node(c, node->call.args[1], NULL);
            if (default_arg.kind != TYPE_ERROR && recv_type.dict.value_type != NULL &&
                !types_equal(&default_arg, recv_type.dict.value_type)) {
                type_error(c, node->call.args[1],
                           "get() default must be %s, got %s",
                           type_name_full(recv_type.dict.value_type),
                           type_name_full(&default_arg));
                return TYPE_ERROR_VAL;
            }
            if (recv_type.dict.value_type != NULL) return *recv_type.dict.value_type;
            return TYPE_ERROR_VAL;
        }
        /* find(key) -> maybe[V] : safe lookup without a default */
        if (method_name.length == 4 && memcmp(method_name.start, "find", 4) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "find() takes exactly 1 argument (key).");
                return TYPE_ERROR_VAL;
            }
            PepperType key_arg = check_node(c, node->call.args[0], NULL);
            if (key_arg.kind != TYPE_ERROR && recv_type.dict.key_type != NULL &&
                !types_equal(&key_arg, recv_type.dict.key_type)) {
                type_error(c, node->call.args[0],
                           "find() key must be %s, got %s",
                           type_name_full(recv_type.dict.key_type),
                           type_name_full(&key_arg));
                return TYPE_ERROR_VAL;
            }
            if (recv_type.dict.value_type != NULL)
                return make_maybe_type(c, recv_type.dict.value_type);
            return TYPE_ERROR_VAL;
        }
        /* remove(key) -> void */
        if (method_name.length == 6 && memcmp(method_name.start, "remove", 6) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "remove() takes exactly 1 argument.");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && recv_type.dict.key_type != NULL &&
                !types_equal(&arg_type, recv_type.dict.key_type)) {
                type_error(c, node->call.args[0],
                           "remove() argument must be %s, got %s",
                           type_name_full(recv_type.dict.key_type),
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return TYPE_VOID_VAL;
        }
        /* length() -> int */
        if (method_name.length == 6 && memcmp(method_name.start, "length", 6) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "length() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            return TYPE_INT_VAL;
        }
        /* keys() -> [K] */
        if (method_name.length == 4 && memcmp(method_name.start, "keys", 4) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "keys() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            PepperType result;
            result.kind = TYPE_ARRAY;
            result.array.element_type = recv_type.dict.key_type;
            return result;
        }
        /* values() -> [V] */
        if (method_name.length == 6 && memcmp(method_name.start, "values", 6) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "values() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            PepperType result;
            result.kind = TYPE_ARRAY;
            result.array.element_type = recv_type.dict.value_type;
            return result;
        }
        /* items() -> [(K, V)] : array of (key, value) tuples */
        if (method_name.length == 5 && memcmp(method_name.start, "items", 5) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "items() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            PepperType* tup = arena_new(c->arena, PepperType, 2);
            tup[0] = (recv_type.dict.key_type != NULL)
                     ? *recv_type.dict.key_type : TYPE_ERROR_VAL;
            tup[1] = (recv_type.dict.value_type != NULL)
                     ? *recv_type.dict.value_type : TYPE_ERROR_VAL;
            PepperType* tuple_t = arena_new(c->arena, PepperType, 1);
            tuple_t->kind = TYPE_TUPLE;
            tuple_t->tuple.element_types = tup;
            tuple_t->tuple.count = 2;
            PepperType result;
            result.kind = TYPE_ARRAY;
            result.array.element_type = tuple_t;
            return result;
        }
        /* merge(other) -> dict[K, V] */
        if (method_name.length == 5 && memcmp(method_name.start, "merge", 5) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "merge() takes exactly 1 argument.");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && !types_equal(&arg_type, &recv_type)) {
                type_error(c, node->call.args[0],
                           "merge() argument must be %s, got %s",
                           type_name_full(&recv_type),
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return recv_type;  /* Returns a new dict of the same type */
        }
        type_error(c, node, "%s has no method '%.*s'. Available methods: has, get, remove, length, keys, values, merge",
                   type_name_full(&recv_type), method_name.length, method_name.start);
        return TYPE_ERROR_VAL;
    }

    if (recv_type.kind == TYPE_SET) {
        /* add(value) -> void */
        if (method_name.length == 3 && memcmp(method_name.start, "add", 3) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "add() takes exactly 1 argument.");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && recv_type.set.element_type != NULL &&
                !types_equal(&arg_type, recv_type.set.element_type)) {
                type_error(c, node->call.args[0],
                           "add() argument must be %s, got %s",
                           type_name_full(recv_type.set.element_type),
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return TYPE_VOID_VAL;
        }
        /* remove(value) -> void */
        if (method_name.length == 6 && memcmp(method_name.start, "remove", 6) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "remove() takes exactly 1 argument.");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && recv_type.set.element_type != NULL &&
                !types_equal(&arg_type, recv_type.set.element_type)) {
                type_error(c, node->call.args[0],
                           "remove() argument must be %s, got %s",
                           type_name_full(recv_type.set.element_type),
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return TYPE_VOID_VAL;
        }
        /* has(value) -> bool */
        if (method_name.length == 3 && memcmp(method_name.start, "has", 3) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "has() takes exactly 1 argument.");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && recv_type.set.element_type != NULL &&
                !types_equal(&arg_type, recv_type.set.element_type)) {
                type_error(c, node->call.args[0],
                           "has() argument must be %s, got %s",
                           type_name_full(recv_type.set.element_type),
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return TYPE_BOOL_VAL;
        }
        /* length() -> int */
        if (method_name.length == 6 && memcmp(method_name.start, "length", 6) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "length() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            return TYPE_INT_VAL;
        }
        /* union(other) -> set[T] */
        if (method_name.length == 5 && memcmp(method_name.start, "union", 5) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "union() takes exactly 1 argument.");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && !types_equal(&arg_type, &recv_type)) {
                type_error(c, node->call.args[0],
                           "union() argument must be %s, got %s",
                           type_name_full(&recv_type),
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return recv_type;
        }
        /* intersect(other) -> set[T] */
        if (method_name.length == 9 && memcmp(method_name.start, "intersect", 9) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "intersect() takes exactly 1 argument.");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && !types_equal(&arg_type, &recv_type)) {
                type_error(c, node->call.args[0],
                           "intersect() argument must be %s, got %s",
                           type_name_full(&recv_type),
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return recv_type;
        }
        /* diff(other) -> set[T] */
        if (method_name.length == 4 && memcmp(method_name.start, "diff", 4) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "diff() takes exactly 1 argument.");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && !types_equal(&arg_type, &recv_type)) {
                type_error(c, node->call.args[0],
                           "diff() argument must be %s, got %s",
                           type_name_full(&recv_type),
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return recv_type;
        }
        /* elements() -> [T] -- returns array of set elements */
        if (method_name.length == 8 && memcmp(method_name.start, "elements", 8) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "elements() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            PepperType result;
            result.kind = TYPE_ARRAY;
            result.array.element_type = recv_type.set.element_type;
            return result;
        }
        type_error(c, node, "%s has no method '%.*s'. Available methods: add, remove, has, length, union, intersect, diff, elements",
                   type_name_full(&recv_type), method_name.length, method_name.start);
        return TYPE_ERROR_VAL;
    }

    if (recv_type.kind == TYPE_TUPLE) {
        /* length() -> int */
        if (method_name.length == 6 && memcmp(method_name.start, "length", 6) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "length() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            return TYPE_INT_VAL;
        }
        /* elements() -> [?] (for for-each loop compatibility) */
        if (method_name.length == 8 && memcmp(method_name.start, "elements", 8) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "elements() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            /* Returns an array -- pick element type from tuple elements.
             * If all elements share a type, use it; otherwise use first element. */
            PepperType* elem_type = NULL;
            if (recv_type.tuple.count > 0) {
                elem_type = clone_type(&recv_type.tuple.element_types[0], c->arena);
                for (int i = 1; i < recv_type.tuple.count; i++) {
                    if (!types_equal(elem_type, &recv_type.tuple.element_types[i])) {
                        /* Heterogeneous -- fall back to first element type */
                        break;
                    }
                }
            } else {
                elem_type = clone_type(&TYPE_INT_VAL, c->arena);
            }
            PepperType result;
            result.kind = TYPE_ARRAY;
            result.array.element_type = elem_type;
            return result;
        }
        type_error(c, node, "tuple has no method '%.*s'. Available methods: length, elements",
                   method_name.length, method_name.start);
        return TYPE_ERROR_VAL;
    }

    if (recv_type.kind == TYPE_MATRIX) {
        /* get(row, col) -> float */
        if (method_name.length == 3 && memcmp(method_name.start, "get", 3) == 0) {
            if (node->call.arg_count != 2) {
                type_error(c, node, "get() takes exactly 2 arguments (row, col).");
                return TYPE_ERROR_VAL;
            }
            for (int i = 0; i < 2; i++) {
                PepperType arg_type = check_node(c, node->call.args[i], NULL);
                if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_INT) {
                    type_error(c, node->call.args[i], "get() argument %d must be int, got %s.",
                               i + 1, type_name_full(&arg_type));
                    return TYPE_ERROR_VAL;
                }
            }
            return TYPE_FLOAT_VAL;
        }
        /* set(row, col, value) -> void */
        if (method_name.length == 3 && memcmp(method_name.start, "set", 3) == 0) {
            if (node->call.arg_count != 3) {
                type_error(c, node, "set() takes exactly 3 arguments (row, col, value).");
                return TYPE_ERROR_VAL;
            }
            for (int i = 0; i < 2; i++) {
                PepperType arg_type = check_node(c, node->call.args[i], NULL);
                if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_INT) {
                    type_error(c, node->call.args[i], "set() argument %d must be int, got %s.",
                               i + 1, type_name_full(&arg_type));
                    return TYPE_ERROR_VAL;
                }
            }
            PepperType val_type = check_node(c, node->call.args[2], NULL);
            if (val_type.kind != TYPE_ERROR &&
                val_type.kind != TYPE_INT && val_type.kind != TYPE_FLOAT) {
                type_error(c, node->call.args[2], "set() value must be numeric (int or float), got %s.",
                           type_name_full(&val_type));
                return TYPE_ERROR_VAL;
            }
            return TYPE_VOID_VAL;
        }
        /* rows() -> int */
        if (method_name.length == 4 && memcmp(method_name.start, "rows", 4) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "rows() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            return TYPE_INT_VAL;
        }
        /* cols() -> int */
        if (method_name.length == 4 && memcmp(method_name.start, "cols", 4) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "cols() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            return TYPE_INT_VAL;
        }
        /* transpose() -> matrix */
        if (method_name.length == 9 && memcmp(method_name.start, "transpose", 9) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "transpose() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            return TYPE_MATRIX_VAL;
        }
        /* dot(other) -> matrix */
        if (method_name.length == 3 && memcmp(method_name.start, "dot", 3) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "dot() takes exactly 1 argument.");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_MATRIX) {
                type_error(c, node->call.args[0], "dot() argument must be matrix, got %s.",
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return TYPE_MATRIX_VAL;
        }
        /* trace() -> float */
        if (method_name.length == 5 && memcmp(method_name.start, "trace", 5) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "trace() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            return TYPE_FLOAT_VAL;
        }
        /* determinant() -> float */
        if (method_name.length == 11 && memcmp(method_name.start, "determinant", 11) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "determinant() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            return TYPE_FLOAT_VAL;
        }
        type_error(c, node, "matrix has no method '%.*s'. Available: get, set, rows, cols, transpose, dot, trace, determinant",
                   method_name.length, method_name.start);
        return TYPE_ERROR_VAL;
    }

    if (recv_type.kind == TYPE_BYTES) {
        /* length() -> int */
        if (method_name.length == 6 && memcmp(method_name.start, "length", 6) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "length() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            return TYPE_INT_VAL;
        }
        /* get(index) -> int */
        if (method_name.length == 3 && memcmp(method_name.start, "get", 3) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "get() takes exactly 1 argument.");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_INT) {
                type_error(c, node->call.args[0], "get() index must be int, got %s.",
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return TYPE_INT_VAL;
        }
        /* set(index, value) -> void */
        if (method_name.length == 3 && memcmp(method_name.start, "set", 3) == 0) {
            if (node->call.arg_count != 2) {
                type_error(c, node, "set() takes exactly 2 arguments (index, value).");
                return TYPE_ERROR_VAL;
            }
            for (int i = 0; i < 2; i++) {
                PepperType arg_type = check_node(c, node->call.args[i], NULL);
                if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_INT) {
                    type_error(c, node->call.args[i], "set() argument %d must be int, got %s.",
                               i + 1, type_name_full(&arg_type));
                    return TYPE_ERROR_VAL;
                }
            }
            return TYPE_VOID_VAL;
        }
        /* slice(start, end) -> bytes */
        if (method_name.length == 5 && memcmp(method_name.start, "slice", 5) == 0) {
            if (node->call.arg_count != 2) {
                type_error(c, node, "slice() takes exactly 2 arguments (start, end).");
                return TYPE_ERROR_VAL;
            }
            for (int i = 0; i < 2; i++) {
                PepperType arg_type = check_node(c, node->call.args[i], NULL);
                if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_INT) {
                    type_error(c, node->call.args[i], "slice() argument %d must be int, got %s.",
                               i + 1, type_name_full(&arg_type));
                    return TYPE_ERROR_VAL;
                }
            }
            return TYPE_BYTES_VAL;
        }
        /* concat(other) -> bytes */
        if (method_name.length == 6 && memcmp(method_name.start, "concat", 6) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "concat() takes exactly 1 argument.");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_BYTES) {
                type_error(c, node->call.args[0], "concat() argument must be bytes, got %s.",
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return TYPE_BYTES_VAL;
        }
        /* to_array() -> [int] */
        if (method_name.length == 8 && memcmp(method_name.start, "to_array", 8) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "to_array() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            PepperType result;
            result.kind = TYPE_ARRAY;
            result.array.element_type = (PepperType*)&TYPE_INT_VAL;
            return result;
        }
        /* to_str() -> str */
        if (method_name.length == 6 && memcmp(method_name.start, "to_str", 6) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "to_str() takes no arguments.");
                return TYPE_ERROR_VAL;
            }
            return TYPE_STR_VAL;
        }
        /* get_u16/get_u32/get_u64/get_i64(index) -> int */
        if ((method_name.length == 7 && (memcmp(method_name.start, "get_u16", 7) == 0 ||
                                         memcmp(method_name.start, "get_u32", 7) == 0 ||
                                         memcmp(method_name.start, "get_u64", 7) == 0 ||
                                         memcmp(method_name.start, "get_i64", 7) == 0)) ||
            (method_name.length == 7 && memcmp(method_name.start, "get_f64", 7) == 0)) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "%.*s() takes exactly 1 argument.", method_name.length, method_name.start);
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_INT) {
                type_error(c, node->call.args[0], "%.*s() index must be int, got %s.",
                           method_name.length, method_name.start, type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return (method_name.length == 7 && memcmp(method_name.start, "get_f64", 7) == 0)
                ? TYPE_FLOAT_VAL : TYPE_INT_VAL;
        }
        /* set_u16/set_u32/set_u64/set_i64(index, value) -> void */
        if (method_name.length == 7 && (memcmp(method_name.start, "set_u16", 7) == 0 ||
                                        memcmp(method_name.start, "set_u32", 7) == 0 ||
                                        memcmp(method_name.start, "set_u64", 7) == 0 ||
                                        memcmp(method_name.start, "set_i64", 7) == 0)) {
            if (node->call.arg_count != 2) {
                type_error(c, node, "%.*s() takes exactly 2 arguments.", method_name.length, method_name.start);
                return TYPE_ERROR_VAL;
            }
            for (int i = 0; i < 2; i++) {
                PepperType arg_type = check_node(c, node->call.args[i], NULL);
                if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_INT) {
                    type_error(c, node->call.args[i], "%.*s() argument %d must be int, got %s.",
                               method_name.length, method_name.start, i + 1, type_name_full(&arg_type));
                    return TYPE_ERROR_VAL;
                }
            }
            return TYPE_VOID_VAL;
        }
        /* set_f64(index, value: float) -> void */
        if (method_name.length == 7 && memcmp(method_name.start, "set_f64", 7) == 0) {
            if (node->call.arg_count != 2) {
                type_error(c, node, "set_f64() takes exactly 2 arguments.");
                return TYPE_ERROR_VAL;
            }
            PepperType idx_type = check_node(c, node->call.args[0], NULL);
            if (idx_type.kind != TYPE_ERROR && idx_type.kind != TYPE_INT) {
                type_error(c, node->call.args[0], "set_f64() index must be int, got %s.",
                           type_name_full(&idx_type));
                return TYPE_ERROR_VAL;
            }
            PepperType val_type = check_node(c, node->call.args[1], NULL);
            if (val_type.kind != TYPE_ERROR && val_type.kind != TYPE_FLOAT) {
                type_error(c, node->call.args[1], "set_f64() value must be float, got %s.",
                           type_name_full(&val_type));
                return TYPE_ERROR_VAL;
            }
            return TYPE_VOID_VAL;
        }
        type_error(c, node, "bytes has no method '%.*s'. Available: length, get, set, slice, concat, "
                            "to_array, get_u16, get_u32, get_u64, get_i64, get_f64, "
                            "set_u16, set_u32, set_u64, set_i64, set_f64",
                   method_name.length, method_name.start);
        return TYPE_ERROR_VAL;
    }

    if (recv_type.kind == TYPE_BREED) {
        /* Breed trick call -- full validation lives in check_method_call. */
        return check_breed_trick_call(c, node, method_name, recv_type,
                                 receiver != NULL && receiver->type == NODE_MEMBER &&
                                 receiver->member.object != NULL &&
                                 receiver->member.object->type == NODE_IDENTIFIER &&
                                 symtable_lookup(&c->symbols,
                                     receiver->member.object->identifier.name.start,
                                     receiver->member.object->identifier.name.length) == NULL &&
                                 table_get(&c->breeds,
                                     receiver->member.object->identifier.name.start,
                                     receiver->member.object->identifier.name.length) != NULL);
    }

    type_error(c, node, "type '%s' has no methods.",
               type_name_full(&recv_type));
    return TYPE_ERROR_VAL;
}

/* Type-check a call of the form <breed-expr>.<trick>(args).
 * class_level marks a breed-namespace call: Breed.trick(...). */
static PepperType check_breed_trick_call(Checker* c, ASTNode* node, Token method_name,
                                    PepperType recv_type, bool class_level) {
    BreedInfo* bi = (BreedInfo*)table_get(&c->breeds,
                                           recv_type.breed.name,
                                           recv_type.breed.name_len);

        if (bi == NULL) {
            type_error(c, node, "unknown breed '%.*s'",
                       recv_type.breed.name_len, recv_type.breed.name);
            return TYPE_ERROR_VAL;
        }

        /* Look up method in functions table with "BreedName.methodName" key */
        int key_len = bi->name_len + 1 + method_name.length;
        char key_buf[256];
        if (key_len >= (int)sizeof(key_buf)) {
            type_error(c, node, "method name too long");
            return TYPE_ERROR_VAL;
        }
        memcpy(key_buf, bi->name, (size_t)bi->name_len);
        key_buf[bi->name_len] = '.';
        memcpy(key_buf + bi->name_len + 1, method_name.start, (size_t)method_name.length);
        key_buf[key_len] = '\0';

        FunctionSignature* sig = (FunctionSignature*)table_get(&c->functions, key_buf, key_len);
        if (sig == NULL) {
            type_error(c, node, "breed '%.*s' has no method '%.*s'",
                       bi->name_len, bi->name,
                       method_name.length, method_name.start);
            return TYPE_ERROR_VAL;
        }

        memset(&node->call.resolved_method_owner, 0, sizeof(Token));
        node->call.resolved_method_owner.start = bi->name;
        node->call.resolved_method_owner.length = bi->name_len;

        /* static tricks are called on the breed itself (Breed.trick(...));
         * instance tricks on an instance (paw/variable.trick(...)). */
        bool class_level_call = class_level;

        if (sig->is_static && !class_level_call) {
            type_error(c, node,
                       "static trick '%.*s' must be called on the breed: %.*s.%.*s(...)",
                       method_name.length, method_name.start,
                       bi->name_len, bi->name,
                       method_name.length, method_name.start);
            return TYPE_ERROR_VAL;
        }
        if (!sig->is_static && class_level_call) {
            type_error(c, node,
                       "trick '%.*s' needs an instance; %.*s.%.*s(...) is a breed-level call",
                       method_name.length, method_name.start,
                       bi->name_len, bi->name,
                       method_name.length, method_name.start);
            return TYPE_ERROR_VAL;
        }

        /* Check argument count -- allow range for defaults */
        int m_min = sig->required_param_count;
        int m_max = sig->param_count;
        if (node->call.arg_count < m_min || node->call.arg_count > m_max) {
            if (m_min == m_max) {
                type_error(c, node, "'%.*s.%.*s' expects %d argument(s), got %d",
                           bi->name_len, bi->name,
                           method_name.length, method_name.start,
                           sig->param_count, node->call.arg_count);
            } else {
                type_error(c, node, "'%.*s.%.*s' expects %d to %d argument(s), got %d",
                           bi->name_len, bi->name,
                           method_name.length, method_name.start,
                           m_min, m_max, node->call.arg_count);
            }
            return TYPE_ERROR_VAL;
        }

        /* Check argument types (only explicitly provided args) */
        for (int i = 0; i < node->call.arg_count; i++) {
            const PepperType* exp = (sig->param_types != NULL) ? &sig->param_types[i] : NULL;
            PepperType arg_type = check_node(c, node->call.args[i], exp);
            if (arg_type.kind != TYPE_ERROR &&
                sig->param_types != NULL &&
                sig->param_types[i].kind != TYPE_ERROR &&
                !types_assignable(&sig->param_types[i], &arg_type, &c->breeds)) {
                type_error(c, node->call.args[i],
                           "argument %d of '%.*s.%.*s': expected %s, got %s",
                           i + 1, bi->name_len, bi->name,
                           method_name.length, method_name.start,
                           type_name_full(&sig->param_types[i]),
                           type_name_full(&arg_type));
        }

}
    return sig->return_type;
}


/* ---------- Index expression type checking ---------- */

static PepperType check_index_expr(Checker* c, ASTNode* node) {
    PepperType obj_type = check_node(c, node->index_expr.object, NULL);
    PepperType idx_type = check_node(c, node->index_expr.index, NULL);

    if (obj_type.kind == TYPE_ERROR || idx_type.kind == TYPE_ERROR) {
        return TYPE_ERROR_VAL;
    }

    if (obj_type.kind == TYPE_STR) {
        if (idx_type.kind != TYPE_INT) {
            type_error(c, node, "string index must be int, got %s",
                       type_name(idx_type.kind));
            return TYPE_ERROR_VAL;
        }
        return TYPE_STR_VAL;
    }

    if (obj_type.kind == TYPE_ARRAY) {
        if (idx_type.kind != TYPE_INT) {
            type_error(c, node, "array index must be int, got %s",
                       type_name(idx_type.kind));
            return TYPE_ERROR_VAL;
        }
        if (obj_type.array.element_type != NULL) {
            return *obj_type.array.element_type;
        }
        return TYPE_ERROR_VAL;
    }

    if (obj_type.kind == TYPE_DICT) {
        if (obj_type.dict.key_type != NULL &&
            !types_equal(&idx_type, obj_type.dict.key_type)) {
            type_error(c, node, "dict key must be %s, got %s",
                       type_name_full(obj_type.dict.key_type),
                       type_name_full(&idx_type));
            return TYPE_ERROR_VAL;
        }
        if (obj_type.dict.value_type != NULL) {
            return *obj_type.dict.value_type;
        }
        return TYPE_ERROR_VAL;
    }

    if (obj_type.kind == TYPE_TUPLE) {
        if (idx_type.kind != TYPE_INT) {
            type_error(c, node, "tuple index must be int, got %s",
                       type_name_full(&idx_type));
            return TYPE_ERROR_VAL;
        }

        /* Constant-only index access for type safety */
        ASTNode* idx_node = node->index_expr.index;
        if (idx_node->type != NODE_LITERAL || idx_node->literal.value.type != TOKEN_INT_LITERAL) {
            type_error(c, node, "tuple index must be a constant integer. Destructure with 'let (x, y) = t' for dynamic access.");
            return TYPE_ERROR_VAL;
        }

        /* Parse the integer value from the token */
        int64_t idx = strtoll(idx_node->literal.value.start, NULL, 10);
        if (idx < 0 || idx >= obj_type.tuple.count) {
            type_error(c, node, "tuple index %d out of bounds (tuple has %d elements).",
                       (int)idx, obj_type.tuple.count);
            return TYPE_ERROR_VAL;
        }

        /* Return the position-specific type */
        return obj_type.tuple.element_types[idx];
    }

    type_error(c, node, "type '%s' is not indexable.",
               type_name_full(&obj_type));
    return TYPE_ERROR_VAL;
}

/* ---------- Function call type checking ---------- */

static PepperType check_call(Checker* c, ASTNode* node) {
    /* Get callee */
    ASTNode* callee = node->call.callee;
    if (callee == NULL) {
        type_error(c, node, "expression is not callable");
        return TYPE_ERROR_VAL;
    }

    /* Static constructor: Matrix.identity(n) or Matrix.zeros(r, c) */
    if (callee->type == NODE_MEMBER &&
        callee->member.object->type == NODE_IDENTIFIER &&
        callee->member.object->identifier.name.length == 6 &&
        memcmp(callee->member.object->identifier.name.start, "Matrix", 6) == 0) {

        Token method = callee->member.name;

        if (method.length == 8 && memcmp(method.start, "identity", 8) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "Matrix.identity() takes exactly 1 argument (n).");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_INT) {
                type_error(c, node->call.args[0], "Matrix.identity() argument must be int, got %s.",
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return TYPE_MATRIX_VAL;
        }

        if (method.length == 5 && memcmp(method.start, "zeros", 5) == 0) {
            if (node->call.arg_count != 2) {
                type_error(c, node, "Matrix.zeros() takes exactly 2 arguments (rows, cols).");
                return TYPE_ERROR_VAL;
            }
            for (int i = 0; i < 2; i++) {
                PepperType arg_type = check_node(c, node->call.args[i], NULL);
                if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_INT) {
                    type_error(c, node->call.args[i], "Matrix.zeros() argument %d must be int, got %s.",
                               i + 1, type_name_full(&arg_type));
                    return TYPE_ERROR_VAL;
                }
            }
            return TYPE_MATRIX_VAL;
        }

        type_error(c, node, "Matrix has no static method '%.*s'. Available: identity(n), zeros(rows, cols)",
                   method.length, method.start);
        return TYPE_ERROR_VAL;
    }

    /* Static constructor: bytes.from_array(arr) -> bytes */
    if (callee->type == NODE_MEMBER &&
        callee->member.object->type == NODE_IDENTIFIER &&
        callee->member.object->identifier.name.length == 5 &&
        memcmp(callee->member.object->identifier.name.start, "bytes", 5) == 0) {

        Token method = callee->member.name;
        if (method.length == 10 && memcmp(method.start, "from_array", 10) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "bytes.from_array() takes exactly 1 argument (array).");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_ARRAY) {
                type_error(c, node->call.args[0], "bytes.from_array() argument must be an [int] array, got %s.",
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            if (arg_type.kind == TYPE_ARRAY && arg_type.array.element_type != NULL &&
                arg_type.array.element_type->kind != TYPE_ERROR &&
                arg_type.array.element_type->kind != TYPE_INT) {
                type_error(c, node->call.args[0], "bytes.from_array() requires an [int] array, got %s.",
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return TYPE_BYTES_VAL;
        }

        if (method.length == 8 && memcmp(method.start, "from_str", 8) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "bytes.from_str() takes exactly 1 argument (str).");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0], NULL);
            if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_STR) {
                type_error(c, node->call.args[0], "bytes.from_str() argument must be a str, got %s.",
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return TYPE_BYTES_VAL;
        }

        type_error(c, node, "bytes has no static method '%.*s'. Available: from_array(array), from_str(str)",
                   method.length, method.start);
        return TYPE_ERROR_VAL;
    }

    /* Super call: super.method(args) */
    if (callee->type == NODE_MEMBER &&
        callee->member.object->type == NODE_IDENTIFIER &&
        callee->member.object->identifier.name.length == 5 &&
        memcmp(callee->member.object->identifier.name.start, "super", 5) == 0) {

        if (!c->in_method) {
            type_error(c, node, "'super' can only be used inside a breed trick.");
            return TYPE_ERROR_VAL;
        }
        if (!c->in_override) {
            type_error(c, node, "'super' can only be used inside an overriding trick.");
            return TYPE_ERROR_VAL;
        }

        Token method_name = callee->member.name;

        /* Look up method in direct parent */
        int pkey_len = c->current_override_parent_breed_len + 1 + method_name.length;
        char* pkey = arena_alloc(c->arena, (size_t)(pkey_len + 1), 1);
        memcpy(pkey, c->current_override_parent_breed, (size_t)c->current_override_parent_breed_len);
        pkey[c->current_override_parent_breed_len] = '.';
        memcpy(pkey + c->current_override_parent_breed_len + 1, method_name.start, (size_t)method_name.length);
        pkey[pkey_len] = '\0';

        FunctionSignature* sig = (FunctionSignature*)table_get(&c->functions, pkey, pkey_len);
        if (sig == NULL) {
            type_error(c, node, "parent breed '%.*s' has no trick '%.*s'.",
                       c->current_override_parent_breed_len, c->current_override_parent_breed,
                       method_name.length, method_name.start);
            return TYPE_ERROR_VAL;
        }
        if (sig->is_static != c->in_static) {
            type_error(c, node,
                       "super.%.*s() is %s, but the overriding trick is %s.",
                       method_name.length, method_name.start,
                       sig->is_static ? "static" : "an instance trick",
                       c->in_static ? "static" : "an instance trick");
            return TYPE_ERROR_VAL;
        }

        memset(&node->call.resolved_method_owner, 0, sizeof(Token));
        node->call.resolved_method_owner.start = c->current_override_parent_breed;
        node->call.resolved_method_owner.length = c->current_override_parent_breed_len;

        /* Check arguments match parent signature */
        int arg_count = node->call.arg_count;
        if (arg_count < sig->required_param_count || arg_count > sig->param_count) {
            type_error(c, node, "super.%.*s() expects %d to %d arguments, got %d.",
                       method_name.length, method_name.start,
                       sig->required_param_count, sig->param_count, arg_count);
            return TYPE_ERROR_VAL;
        }
        for (int i = 0; i < arg_count; i++) {
            PepperType arg_type = check_node(c, node->call.args[i], NULL);
            if (arg_type.kind != TYPE_ERROR &&
                !types_assignable(&sig->param_types[i], &arg_type, &c->breeds)) {
                type_error(c, node->call.args[i],
                           "super.%.*s() argument %d: expected %s, got %s.",
                           method_name.length, method_name.start,
                           i + 1,
                           type_name_full(&sig->param_types[i]),
                           type_name_full(&arg_type));
            }
        }

        return sig->return_type;
    }

    /* If callee is NODE_MEMBER, this is a method call */
    if (callee->type == NODE_MEMBER) {
        return check_method_call(c, node);
    }

    const char* fn_name = NULL;
    int fn_name_len = 0;

    if (callee->type == NODE_IDENTIFIER) {
        fn_name = callee->identifier.name.start;
        fn_name_len = callee->identifier.name.length;
    } else {
        type_error(c, node, "expression is not callable");
        return TYPE_ERROR_VAL;
    }

    /* Check if this is a breed construction call */
    BreedInfo* bi = (BreedInfo*)table_get(&c->breeds, fn_name, fn_name_len);
    if (bi != NULL) {
        /* Breed construction: validate named arguments */
        if (node->call.arg_count != bi->field_count) {
            type_error(c, node, "'%.*s' expects %d field(s), got %d",
                       fn_name_len, fn_name,
                       bi->field_count, node->call.arg_count);
            return TYPE_ERROR_VAL;
        }

        /* Validate named arguments */
        if (node->call.arg_names != NULL) {
            /* Check that all required fields are provided and types match */
            for (int i = 0; i < node->call.arg_count; i++) {
                Token arg_name = node->call.arg_names[i];
                if (arg_name.start == NULL || arg_name.length == 0) {
                    type_error(c, node, "breed construction requires named arguments");
                    return TYPE_ERROR_VAL;
                }

                /* Find the field index */
                int field_idx = -1;
                for (int f = 0; f < bi->field_count; f++) {
                    if (bi->field_name_lens[f] == arg_name.length &&
                        memcmp(bi->field_names[f], arg_name.start, (size_t)arg_name.length) == 0) {
                        field_idx = f;
                        break;
                    }
                }
                if (field_idx == -1) {
                    type_error(c, node, "breed '%.*s' has no field '%.*s'",
                               fn_name_len, fn_name,
                               arg_name.length, arg_name.start);
                    return TYPE_ERROR_VAL;
                }

                /* Type check the argument */
                PepperType arg_type = check_node(c, node->call.args[i], &bi->field_types[field_idx]);
                if (arg_type.kind != TYPE_ERROR &&
                    bi->field_types[field_idx].kind != TYPE_ERROR &&
                    !types_assignable(&bi->field_types[field_idx], &arg_type, &c->breeds)) {
                    type_error(c, node->call.args[i],
                               "field '%.*s': expected %s, got %s",
                               arg_name.length, arg_name.start,
                               type_name_full(&bi->field_types[field_idx]),
                               type_name_full(&arg_type));
                }
            }
        } else {
            /* Positional arguments -- just check types in order */
            for (int i = 0; i < node->call.arg_count; i++) {
                PepperType arg_type = check_node(c, node->call.args[i], &bi->field_types[i]);
                if (arg_type.kind != TYPE_ERROR &&
                    bi->field_types[i].kind != TYPE_ERROR &&
                    !types_assignable(&bi->field_types[i], &arg_type, &c->breeds)) {
                    type_error(c, node->call.args[i],
                               "field '%.*s': expected %s, got %s",
                               bi->field_name_lens[i], bi->field_names[i],
                               type_name_full(&bi->field_types[i]),
                               type_name_full(&arg_type));
                }
            }
        }

        /* Return the breed type */
        PepperType result;
        result.kind = TYPE_BREED;
        result.breed.name = bi->name;
        result.breed.name_len = bi->name_len;
        return result;
    }

    /* Built-in Matrix constructor: Matrix(rows, cols) or Matrix(rows, cols, fill) */
    if (fn_name_len == 6 && memcmp(fn_name, "Matrix", 6) == 0) {
        if (node->call.arg_count < 2 || node->call.arg_count > 3) {
            type_error(c, node, "Matrix() takes 2 or 3 arguments (rows, cols [, fill]), got %d.",
                       node->call.arg_count);
            return TYPE_ERROR_VAL;
        }
        /* Check rows arg: must be int */
        PepperType rows_type = check_node(c, node->call.args[0], NULL);
        if (rows_type.kind != TYPE_ERROR && rows_type.kind != TYPE_INT) {
            type_error(c, node->call.args[0], "Matrix rows must be int, got %s.",
                       type_name_full(&rows_type));
            return TYPE_ERROR_VAL;
        }
        /* Check cols arg: must be int */
        PepperType cols_type = check_node(c, node->call.args[1], NULL);
        if (cols_type.kind != TYPE_ERROR && cols_type.kind != TYPE_INT) {
            type_error(c, node->call.args[1], "Matrix cols must be int, got %s.",
                       type_name_full(&cols_type));
            return TYPE_ERROR_VAL;
        }
        /* Check optional fill arg: int or float (int auto-coerces) */
        if (node->call.arg_count == 3) {
            PepperType fill_type = check_node(c, node->call.args[2], NULL);
            if (fill_type.kind != TYPE_ERROR &&
                fill_type.kind != TYPE_INT && fill_type.kind != TYPE_FLOAT) {
                type_error(c, node->call.args[2], "Matrix fill must be numeric (int or float), got %s.",
                           type_name_full(&fill_type));
                return TYPE_ERROR_VAL;
            }
        }
        return TYPE_MATRIX_VAL;
    }

    /* Built-in bytes constructor: bytes(size) -> bytes */
    if (fn_name_len == 5 && memcmp(fn_name, "bytes", 5) == 0) {
        if (node->call.arg_count != 1) {
            type_error(c, node, "bytes() takes exactly 1 argument (size), got %d.",
                       node->call.arg_count);
            return TYPE_ERROR_VAL;
        }
        PepperType arg_type = check_node(c, node->call.args[0], NULL);
        if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_INT) {
            type_error(c, node->call.args[0], "bytes() size must be int, got %s.",
                       type_name_full(&arg_type));
            return TYPE_ERROR_VAL;
        }
        return TYPE_BYTES_VAL;
    }

    /* Look up function in registry */
    FunctionSignature* sig = lookup_function(c, fn_name, fn_name_len);

    /* If not found in function registry, check if it's a variable with
     * TYPE_FUNCTION type (first-class function / closure) or TYPE_ERROR
     * (imported name whose type is resolved at runtime) */
    if (sig == NULL) {
        Symbol* sym = symtable_lookup(&c->symbols, fn_name, fn_name_len);
        /* Poison propagation: imported names (TYPE_ERROR) should silently
         * propagate without reporting "undefined function" errors */
        if (sym != NULL && sym->type.kind == TYPE_ERROR) {
            /* Still check arguments for internal errors */
            for (int i = 0; i < node->call.arg_count; i++) {
                check_node(c, node->call.args[i], NULL);
            }
            return TYPE_ERROR_VAL;
        }
        if (sym != NULL && sym->type.kind == TYPE_FUNCTION) {
            /* Call through a function-typed variable */
            const PepperType* ft = &sym->type;
            if (node->call.arg_count != ft->function.param_count) {
                type_error(c, node, "'%.*s' expects %d argument(s), got %d",
                           fn_name_len, fn_name,
                           ft->function.param_count, node->call.arg_count);
                return TYPE_ERROR_VAL;
            }
            for (int i = 0; i < node->call.arg_count; i++) {
                const PepperType* exp = (ft->function.param_types != NULL)
                    ? &ft->function.param_types[i] : NULL;
                PepperType arg_type = check_node(c, node->call.args[i], exp);
                if (arg_type.kind == TYPE_ERROR) continue;
                if (arg_type.kind == TYPE_VOID) {
                    type_error(c, node->call.args[i],
                               "cannot pass void expression as argument to '%.*s'",
                               fn_name_len, fn_name);
                    continue;
                }
                if (ft->function.param_types != NULL &&
                    ft->function.param_types[i].kind != TYPE_ERROR &&
                    !types_assignable(&ft->function.param_types[i], &arg_type, &c->breeds)) {
                    type_error(c, node->call.args[i],
                               "argument %d of '%.*s': expected %s, got %s",
                               i + 1, fn_name_len, fn_name,
                               type_name_full(&ft->function.param_types[i]),
                               type_name_full(&arg_type));
                }
            }
            /* Return type: if non-NULL, use it; otherwise void */
            if (ft->function.return_type != NULL) {
                return *ft->function.return_type;
            }
            return TYPE_VOID_VAL;
        }
        char sugg[128];
        name_suggestion(c, fn_name, fn_name_len, sugg, sizeof(sugg));
        type_error(c, node, "undefined function '%.*s'%s", fn_name_len, fn_name, sugg);
        return TYPE_ERROR_VAL;
    }

    /* Check argument count -- allow range for defaults */
    int min_args = sig->required_param_count;
    int max_args = sig->param_count;
    if (node->call.arg_count < min_args || node->call.arg_count > max_args) {
        if (min_args == max_args) {
            type_error(c, node, "'%.*s' expects %d argument(s), got %d",
                       fn_name_len, fn_name, sig->param_count, node->call.arg_count);
        } else {
            type_error(c, node, "'%.*s' expects %d to %d argument(s), got %d",
                       fn_name_len, fn_name, min_args, max_args, node->call.arg_count);
        }
        return TYPE_ERROR_VAL;
    }

    /* For bark (accepts_any): type-check arguments for internal errors
     * but accept any type (except void) */
    if (sig->accepts_any) {
        PepperType ret_type = sig->return_type;
        for (int i = 0; i < node->call.arg_count; i++) {
            PepperType arg_type = check_node(c, node->call.args[i], NULL);
            if (arg_type.kind == TYPE_VOID) {
                type_error(c, node->call.args[i],
                           "cannot pass void expression as argument to '%.*s'",
                           fn_name_len, fn_name);
            }
            /* new_blank_breed(cls) returns a fresh instance of the given
             * breed, so its return type is the argument's type. */
            if (fn_name_len == 15 && memcmp(fn_name, "new_blank_breed", 15) == 0) {
                ret_type = arg_type;
            }
        }
        return ret_type;
    }

    /* For numeric math builtins: accept int OR float arguments (the natives
     * convert via to_double), but reject non-numeric args like strings. */
    if (sig->numeric_args) {
        bool any_float = false;
        for (int i = 0; i < node->call.arg_count; i++) {
            PepperType arg_type = check_node(c, node->call.args[i], NULL);
            if (arg_type.kind == TYPE_ERROR) continue; /* poison: suppress */
            if (arg_type.kind == TYPE_FLOAT) any_float = true;
            else if (arg_type.kind != TYPE_INT) {
                type_error(c, node->call.args[i],
                           "argument %d of '%.*s': expected a number, got %s",
                           i + 1, fn_name_len, fn_name, type_name_full(&arg_type));
            }
        }
        /* abs/min/max/clamp return the same numeric type as their arguments
         * (int for int args, float when any argument is float). The other math
         * builtins (floor/ceil round to int; sqrt/sin/... are always float)
         * keep their fixed declared return type. This branch only runs for math
         * builtins, so the name check is unambiguous. */
        bool poly = (fn_name_len == 3 &&
                     (memcmp(fn_name, "abs", 3) == 0 ||
                      memcmp(fn_name, "min", 3) == 0 ||
                      memcmp(fn_name, "max", 3) == 0)) ||
                    (fn_name_len == 5 && memcmp(fn_name, "clamp", 5) == 0);
        if (poly) return any_float ? TYPE_FLOAT_VAL : TYPE_INT_VAL;
        return sig->return_type;
    }

    /* For regular functions: check each explicitly provided argument type */
    for (int i = 0; i < node->call.arg_count; i++) {
        const PepperType* expected_arg = (sig->param_types != NULL) ? &sig->param_types[i] : NULL;
        PepperType arg_type = check_node(c, node->call.args[i], expected_arg);
        if (arg_type.kind == TYPE_ERROR) {
            continue;  /* Poison propagation -- skip arg type check */
        }
        if (arg_type.kind == TYPE_VOID) {
            type_error(c, node->call.args[i],
                       "cannot pass void expression as argument to '%.*s'",
                       fn_name_len, fn_name);
            continue;
        }
        if (sig->param_types[i].kind != TYPE_ERROR &&
            !types_assignable(&sig->param_types[i], &arg_type, &c->breeds)) {
            type_error(c, node->call.args[i],
                       "argument %d of '%.*s': expected %s, got %s",
                       i + 1, fn_name_len, fn_name,
                       type_name_full(&sig->param_types[i]),
                       type_name_full(&arg_type));
        }
    }

    return sig->return_type;
}

/* ---------- Function definition type checking (Pass 2) ---------- */

static PepperType check_fn_def(Checker* c, ASTNode* node) {
    /* Save current state */
    PepperType saved_return = c->current_fn_return;
    bool saved_in_function = c->in_function;

    /* Resolve return type */
    PepperType return_type = resolve_type(c, node->fn_def.return_type);

    /* Set function context */
    c->in_function = true;
    c->current_fn_return = return_type;

    /* Push new scope for function body */
    symtable_push_scope(&c->symbols);

    /* Define each parameter as immutable variable in scope */
    for (int i = 0; i < node->fn_def.param_count; i++) {
        ASTNode* param = node->fn_def.params[i];
        Token param_name = param->param.name;
        PepperType param_type = resolve_type(c, param->param.type_ann);

        Symbol* sym = arena_new(c->arena, Symbol, 1);
        sym->type = param_type;
        sym->is_mutable = false;  /* Function parameters are immutable */
        sym->decl_line = param->line;
        sym->decl_column = param->column;
        symtable_define(&c->symbols, param_name.start, param_name.length, sym);
    }

    /* Validate default value types match parameter types */
    if (node->fn_def.defaults != NULL) {
        for (int i = 0; i < node->fn_def.param_count; i++) {
            if (node->fn_def.defaults[i] != NULL) {
                PepperType ptype = resolve_type(c, node->fn_def.params[i]->param.type_ann);
                PepperType dtype = check_node(c, node->fn_def.defaults[i], &ptype);
                if (dtype.kind != TYPE_ERROR && !types_equal(&dtype, &ptype)) {
                    type_error(c, node->fn_def.defaults[i],
                               "default value type mismatch: parameter '%.*s' is %s, but default is %s",
                               node->fn_def.params[i]->param.name.length,
                               node->fn_def.params[i]->param.name.start,
                               type_name_full(&ptype),
                               type_name_full(&dtype));
                }
            }
        }
    }

    /* Pass 1: Pre-register nested function signatures so they can be
     * called anywhere within the body (same two-pass as check_program). */
    if (node->fn_def.body != NULL) {
        for (int i = 0; i < node->fn_def.body->block.stmt_count; i++) {
            ASTNode* stmt = node->fn_def.body->block.stmts[i];
            if (stmt != NULL && stmt->type == NODE_FN_DEF) {
                register_function_signature(c, stmt);
            }
        }
    }

    /* Pass 2: Check function body (body is a NODE_BLOCK -- check stmts
     * without extra scope push since we already pushed one) */
    if (node->fn_def.body != NULL) {
        check_block_stmts(c, node->fn_def.body);
    }

    /* Check all-paths-return for non-void functions */
    if (return_type.kind != TYPE_VOID && return_type.kind != TYPE_ERROR) {
        if (node->fn_def.body == NULL || !all_paths_return(node->fn_def.body)) {
            type_error(c, node,
                       "function '%.*s' must return a value on all code paths",
                       node->fn_def.name.length, node->fn_def.name.start);
        }
    }

    /* Pop function scope */
    symtable_pop_scope(&c->symbols);

    /* Restore previous state */
    c->current_fn_return = saved_return;
    c->in_function = saved_in_function;

    /* An anonymous fn (arrow lambda) is an expression: return its function type
     * so it can be bound, passed, and called. Named fn defs are statements. */
    if (node->fn_def.name.length == 0) {
        int pc = node->fn_def.param_count;
        PepperType* param_types = NULL;
        if (pc > 0) {
            param_types = arena_new(c->arena, PepperType, pc);
            for (int i = 0; i < pc; i++) {
                param_types[i] = resolve_type(c, node->fn_def.params[i]->param.type_ann);
            }
        }
        PepperType fn_type;
        fn_type.kind = TYPE_FUNCTION;
        fn_type.function.param_types = param_types;
        fn_type.function.param_count = pc;
        fn_type.function.return_type = (return_type.kind != TYPE_VOID)
            ? clone_type(&return_type, c->arena) : NULL;
        return fn_type;
    }

    return TYPE_VOID_VAL;
}

/* ---------- If statement type checking ---------- */

static PepperType check_if(Checker* c, ASTNode* node) {
    /* Check condition -- must be bool */
    PepperType cond_type = check_node(c, node->if_stmt.condition, NULL);
    if (cond_type.kind != TYPE_BOOL && cond_type.kind != TYPE_ERROR) {
        type_error(c, node->if_stmt.condition,
                   "condition must be a bool expression, got %s",
                   type_name(cond_type.kind));
    }

    /* Check then block */
    if (node->if_stmt.then_block != NULL) {
        symtable_push_scope(&c->symbols);
        check_block_stmts(c, node->if_stmt.then_block);
        symtable_pop_scope(&c->symbols);
    }

    /* Check each esniff */
    for (int i = 0; i < node->if_stmt.esniff_count; i++) {
        PepperType esniff_cond = check_node(c, node->if_stmt.esniff_conditions[i], NULL);
        if (esniff_cond.kind != TYPE_BOOL && esniff_cond.kind != TYPE_ERROR) {
            type_error(c, node->if_stmt.esniff_conditions[i],
                       "condition must be a bool expression, got %s",
                       type_name(esniff_cond.kind));
        }
        if (node->if_stmt.esniff_blocks[i] != NULL) {
            symtable_push_scope(&c->symbols);
            check_block_stmts(c, node->if_stmt.esniff_blocks[i]);
            symtable_pop_scope(&c->symbols);
        }
    }

    /* Check else block */
    if (node->if_stmt.else_block != NULL) {
        symtable_push_scope(&c->symbols);
        check_block_stmts(c, node->if_stmt.else_block);
        symtable_pop_scope(&c->symbols);
    }

    return TYPE_VOID_VAL;
}

/* ---------- Dig/bone pattern matching type checking ---------- */

static PepperType check_dig(Checker* c, ASTNode* node) {
    /* 1. Check the subject expression */
    PepperType subject_type = check_node(c, node->dig_stmt.subject, NULL);
    if (subject_type.kind == TYPE_ERROR) {
        return TYPE_VOID_VAL;  /* Don't cascade errors */
    }

    int bone_count = node->dig_stmt.bone_count;

    bool subj_is_result = (subject_type.kind == TYPE_RESULT);
    bool subj_is_maybe  = (subject_type.kind == TYPE_MAYBE);
    bool subj_is_variant = subj_is_result || subj_is_maybe;

    if (subj_is_variant) {
        /* 2a. result[T]/maybe[T] digs use variant arms. The arms form their own
         * dominant-kind group (ok + err coexist, something + nothing coexist),
         * so they bypass the standard one-kind-per-dig rule. Verify the required
         * arms are present and no foreign arm kinds appear. */
        bool has_good = false, has_bad = false, has_some = false, has_nothing = false;
        for (int i = 0; i < bone_count; i++) {
            switch (node->dig_stmt.bone_kinds[i]) {
                case BONE_RESULT_OK:
                    if (has_good) type_error(c, node, "duplicate bone ok arm -- already handled in an earlier arm.");
                    has_good = true; break;
                case BONE_RESULT_ERR:
                    if (has_bad) type_error(c, node, "duplicate bone err arm -- already handled in an earlier arm.");
                    has_bad = true; break;
                case BONE_MAYBE_SOMETHING:
                    if (has_some) type_error(c, node, "duplicate bone something arm -- already handled in an earlier arm.");
                    has_some = true; break;
                case BONE_MAYBE_NOTHING:
                    if (has_nothing) type_error(c, node, "duplicate bone nothing arm -- already handled in an earlier arm.");
                    has_nothing = true; break;
                case BONE_WILDCARD:        break;  /* always allowed */
                default:
                    type_error(c, node,
                        "dig on %s expects variant arms (%s).",
                        type_name_full(&subject_type),
                        subj_is_result ? "bone ok(...) / bone err(...)"
                                       : "bone something(...) / bone nothing");
                    break;
            }
        }
        if (subj_is_result && (!has_good || !has_bad)) {
            type_error(c, node, "dig on result[T] requires both bone ok(binding) and bone err(binding) arms.");
        }
        if (subj_is_maybe && (!has_some || !has_nothing)) {
            type_error(c, node, "dig on maybe[T] requires both bone something(binding) and bone nothing arms.");
        }
    } else if (bone_count > 0) {
        /* 2b. Non-variant subject: enforce one pattern kind per dig (wildcards
         * are compatible with any kind). Variant arms are invalid here. */
        BonePatternKind dominant_kind = node->dig_stmt.bone_kinds[0];
        /* Find first non-wildcard to determine dominant kind */
        if (dominant_kind == BONE_WILDCARD) {
            for (int i = 1; i < bone_count; i++) {
                if (node->dig_stmt.bone_kinds[i] != BONE_WILDCARD) {
                    dominant_kind = node->dig_stmt.bone_kinds[i];
                    break;
                }
            }
        }

        for (int i = 0; i < bone_count; i++) {
            BonePatternKind kind = node->dig_stmt.bone_kinds[i];
            if (kind == BONE_WILDCARD) continue;  /* Wildcards always OK */
            if (kind == BONE_RESULT_OK || kind == BONE_RESULT_ERR ||
                kind == BONE_MAYBE_SOMETHING || kind == BONE_MAYBE_NOTHING) {
                type_error(c, node,
                    "variant bone arms (ok/err/something/nothing) only apply to a result[T] or maybe[T] subject, got %s.",
                    type_name_full(&subject_type));
                break;
            }
            if (kind != dominant_kind) {
                type_error(c, node, "all bone arms in a dig must use the same pattern kind -- cannot mix %s with %s.",
                    kind == BONE_VALUE ? "value patterns" :
                    kind == BONE_TYPE ? "type patterns" : "binding patterns",
                    dominant_kind == BONE_VALUE ? "value patterns" :
                    dominant_kind == BONE_TYPE ? "type patterns" : "binding patterns");
                break;
            }
        }
    }

    /* 3. Validate each bone arm */
    for (int i = 0; i < bone_count; i++) {
        BonePatternKind kind = node->dig_stmt.bone_kinds[i];

        switch (kind) {
            case BONE_VALUE: {
                /* Type-check each value literal and verify it matches subject type */
                for (int v = 0; v < node->dig_stmt.bone_value_counts[i]; v++) {
                    ASTNode* val_node = node->dig_stmt.bone_values[i][v];
                    PepperType val_type = check_node(c, val_node, NULL);

                    if (val_type.kind != TYPE_ERROR &&
                        !types_equal(&subject_type, &val_type)) {
                        type_error(c, val_node,
                            "bone value type mismatch: dig subject is %s but bone value is %s.",
                            type_name(subject_type.kind),
                            type_name(val_type.kind));
                    }

                    /* Duplicate literal detection: check against earlier arms */
                    for (int prev_arm = 0; prev_arm < i; prev_arm++) {
                        if (node->dig_stmt.bone_kinds[prev_arm] != BONE_VALUE) continue;
                        for (int pv = 0; pv < node->dig_stmt.bone_value_counts[prev_arm]; pv++) {
                            ASTNode* prev_val = node->dig_stmt.bone_values[prev_arm][pv];
                            /* Compare literal tokens */
                            if (val_node->type == NODE_LITERAL && prev_val->type == NODE_LITERAL) {
                                Token a = val_node->literal.value;
                                Token b = prev_val->literal.value;
                                if (a.type == b.type && a.length == b.length &&
                                    memcmp(a.start, b.start, (size_t)a.length) == 0) {
                                    type_error(c, val_node,
                                        "duplicate bone value '%.*s' -- already matched in an earlier arm.",
                                        a.length, a.start);
                                }
                            }
                            /* For unary minus (negative numbers), compare the operand */
                            if (val_node->type == NODE_UNARY && prev_val->type == NODE_UNARY &&
                                val_node->unary.op == TOKEN_MINUS && prev_val->unary.op == TOKEN_MINUS) {
                                ASTNode* a_inner = val_node->unary.operand;
                                ASTNode* b_inner = prev_val->unary.operand;
                                if (a_inner->type == NODE_LITERAL && b_inner->type == NODE_LITERAL) {
                                    Token a = a_inner->literal.value;
                                    Token b = b_inner->literal.value;
                                    if (a.type == b.type && a.length == b.length &&
                                        memcmp(a.start, b.start, (size_t)a.length) == 0) {
                                        type_error(c, val_node,
                                            "duplicate bone value '-%.*s' -- already matched in an earlier arm.",
                                            a.length, a.start);
                                    }
                                }
                            }
                        }
                    }
                    /* Also check within the same multi-value arm */
                    for (int pv = 0; pv < v; pv++) {
                        ASTNode* prev_val = node->dig_stmt.bone_values[i][pv];
                        if (val_node->type == NODE_LITERAL && prev_val->type == NODE_LITERAL) {
                            Token a = val_node->literal.value;
                            Token b = prev_val->literal.value;
                            if (a.type == b.type && a.length == b.length &&
                                memcmp(a.start, b.start, (size_t)a.length) == 0) {
                                type_error(c, val_node,
                                    "duplicate bone value '%.*s' in multi-value arm.",
                                    a.length, a.start);
                            }
                        }
                    }
                }

                /* Check arm body in its own scope */
                symtable_push_scope(&c->symbols);
                check_block_stmts(c, node->dig_stmt.bone_bodies[i]);
                symtable_pop_scope(&c->symbols);
                break;
            }

            case BONE_TYPE: {
                /* Validate type name exists */
                Token type_tok = node->dig_stmt.bone_type_names[i];
                bool valid_type = false;
                bool is_breed = false;
                BreedInfo* type_bi = NULL;

                if (type_tok.type == TOKEN_INT_TYPE) { valid_type = true; }
                else if (type_tok.type == TOKEN_FLOAT_TYPE) { valid_type = true; }
                else if (type_tok.type == TOKEN_STR_TYPE) { valid_type = true; }
                else if (type_tok.type == TOKEN_BOOL_TYPE) { valid_type = true; }
                else {
                    /* Check if it's a registered breed */
                    type_bi = (BreedInfo*)table_get(&c->breeds, type_tok.start, type_tok.length);
                    if (type_bi != NULL) {
                        valid_type = true;
                        is_breed = true;
                    }
                }

                if (!valid_type) {
                    type_error(c, node,
                        "unknown type '%.*s' in bone is pattern.",
                        type_tok.length, type_tok.start);
                }

                /* Unreachable type detection: check if any earlier type arm is an ancestor */
                for (int prev = 0; prev < i; prev++) {
                    if (node->dig_stmt.bone_kinds[prev] != BONE_TYPE) continue;
                    Token prev_tok = node->dig_stmt.bone_type_names[prev];

                    /* Check if prev_tok's type is an ancestor of type_tok */
                    if (is_breed && type_bi != NULL) {
                        BreedInfo* ancestor = type_bi->parent;
                        while (ancestor != NULL) {
                            if (ancestor->name_len == prev_tok.length &&
                                memcmp(ancestor->name, prev_tok.start, (size_t)prev_tok.length) == 0) {
                                type_error(c, node,
                                    "bone is %.*s is unreachable -- earlier arm 'bone is %.*s' already matches all %.*s instances (parent type before child type).",
                                    type_tok.length, type_tok.start,
                                    prev_tok.length, prev_tok.start,
                                    type_tok.length, type_tok.start);
                                break;
                            }
                            ancestor = ancestor->parent;
                        }
                    }
                    /* Check for exact duplicate type */
                    if (type_tok.length == prev_tok.length &&
                        memcmp(type_tok.start, prev_tok.start, (size_t)type_tok.length) == 0) {
                        type_error(c, node,
                            "duplicate type '%.*s' in bone is pattern -- already matched in an earlier arm.",
                            type_tok.length, type_tok.start);
                    }
                }

                /* Check arm body with optional type binding */
                symtable_push_scope(&c->symbols);
                Token binding = node->dig_stmt.bone_binding_names[i];
                if (binding.length > 0) {
                    /* Resolve the type for the binding */
                    PepperType bind_type = subject_type;
                    if (valid_type) {
                        if (is_breed && type_bi != NULL) {
                            bind_type.kind = TYPE_BREED;
                            bind_type.breed.name = type_bi->name;
                            bind_type.breed.name_len = type_bi->name_len;
                        } else if (type_tok.type == TOKEN_INT_TYPE) {
                            bind_type = TYPE_INT_VAL;
                        } else if (type_tok.type == TOKEN_FLOAT_TYPE) {
                            bind_type = TYPE_FLOAT_VAL;
                        } else if (type_tok.type == TOKEN_STR_TYPE) {
                            bind_type = TYPE_STR_VAL;
                        } else if (type_tok.type == TOKEN_BOOL_TYPE) {
                            bind_type = TYPE_BOOL_VAL;
                        }
                    }
                    /* Register binding as immutable local */
                    Symbol* sym = arena_new(c->arena, Symbol, 1);
                    sym->type = bind_type;
                    sym->is_mutable = false;
                    sym->decl_line = binding.line;
                    sym->decl_column = binding.column;
                    symtable_define(&c->symbols, binding.start, binding.length, sym);
                }
                check_block_stmts(c, node->dig_stmt.bone_bodies[i]);
                symtable_pop_scope(&c->symbols);
                break;
            }

            case BONE_BINDING: {
                /* Register binding variable in a new scope */
                symtable_push_scope(&c->symbols);

                Token binding = node->dig_stmt.bone_binding_names[i];
                Symbol* sym = arena_new(c->arena, Symbol, 1);
                sym->type = subject_type;
                sym->is_mutable = false;  /* Bound variables are immutable */
                sym->decl_line = binding.line;
                sym->decl_column = binding.column;
                symtable_define(&c->symbols, binding.start, binding.length, sym);

                /* Check guard expression if present */
                if (node->dig_stmt.bone_guards[i] != NULL) {
                    PepperType guard_type = check_node(c, node->dig_stmt.bone_guards[i], NULL);
                    if (guard_type.kind != TYPE_ERROR && guard_type.kind != TYPE_BOOL) {
                        type_error(c, node->dig_stmt.bone_guards[i],
                            "bone 'when' guard must be a bool expression, got %s.",
                            type_name(guard_type.kind));
                    }
                }

                check_block_stmts(c, node->dig_stmt.bone_bodies[i]);
                symtable_pop_scope(&c->symbols);
                break;
            }

            case BONE_WILDCARD: {
                /* Wildcard always matches -- just check the body */
                symtable_push_scope(&c->symbols);
                check_block_stmts(c, node->dig_stmt.bone_bodies[i]);
                symtable_pop_scope(&c->symbols);
                break;
            }

            case BONE_RESULT_OK:
            case BONE_RESULT_ERR:
            case BONE_MAYBE_SOMETHING:
            case BONE_MAYBE_NOTHING: {
                /* Variant arms: bind the payload with its precise type.
                 *   ok(n)         -> n : ok_type T
                 *   err(msg)      -> msg : str
                 *   something(v)  -> v : element_type T
                 *   nothing       -> no binding */
                symtable_push_scope(&c->symbols);
                if (kind != BONE_MAYBE_NOTHING) {
                    Token binding = node->dig_stmt.bone_binding_names[i];
                    if (binding.length > 0) {
                        PepperType bind_type = TYPE_ERROR_VAL;
                        if (kind == BONE_RESULT_OK &&
                            subject_type.kind == TYPE_RESULT &&
                            subject_type.result.ok_type != NULL) {
                            bind_type = *subject_type.result.ok_type;
                        } else if (kind == BONE_RESULT_ERR) {
                            bind_type = TYPE_STR_VAL;
                        } else if (kind == BONE_MAYBE_SOMETHING &&
                                   subject_type.kind == TYPE_MAYBE &&
                                   subject_type.maybe.element_type != NULL) {
                            bind_type = *subject_type.maybe.element_type;
                        }
                        Symbol* sym = arena_new(c->arena, Symbol, 1);
                        sym->type = bind_type;
                        sym->is_mutable = false;
                        sym->decl_line = binding.line;
                        sym->decl_column = binding.column;
                        symtable_define(&c->symbols, binding.start, binding.length, sym);
                    }
                }
                check_block_stmts(c, node->dig_stmt.bone_bodies[i]);
                symtable_pop_scope(&c->symbols);
                break;
            }
        }
    }

    /* 4. Check the mandatory else body */
    symtable_push_scope(&c->symbols);
    check_block_stmts(c, node->dig_stmt.else_body);
    symtable_pop_scope(&c->symbols);

    /* dig is statement-only -- returns void */
    return TYPE_VOID_VAL;
}

/* ---------- Loop range type checking ---------- */

/* Find an enum by type name; NULL when absent. */
static EnumInfo* find_enum(Checker* c, const char* name, int len) {
    return (EnumInfo*)table_get(&c->enums, name, len);
}

/* Push/pop an enclosing-loop label for labeled sit/stay validation. */
static void push_loop_label(Checker* c, Token label) {
    if (label.length == 0) return;
    if (c->loop_label_count < 32) {
        c->loop_labels[c->loop_label_count].name = label.start;
        c->loop_labels[c->loop_label_count].len = label.length;
        c->loop_label_count++;
    }
}

static void pop_loop_label(Checker* c, Token label) {
    if (label.length == 0) return;
    if (c->loop_label_count > 0) c->loop_label_count--;
}

static bool has_loop_label(Checker* c, Token label) {
    for (int i = c->loop_label_count - 1; i >= 0; i--) {
        if (c->loop_labels[i].len == (int)label.length &&
            memcmp(c->loop_labels[i].name, label.start, label.length) == 0) {
            return true;
        }
    }
    return false;
}

static PepperType check_loop_range(Checker* c, ASTNode* node) {
    /* Check start and end expressions -- both must be int */
    PepperType start_type = check_node(c, node->loop_range.start, NULL);
    PepperType end_type = check_node(c, node->loop_range.end, NULL);

    if (start_type.kind != TYPE_INT && start_type.kind != TYPE_ERROR) {
        type_error(c, node->loop_range.start,
                   "loop range start must be int, got %s",
                   type_name(start_type.kind));
    }
    if (end_type.kind != TYPE_INT && end_type.kind != TYPE_ERROR) {
        type_error(c, node->loop_range.end,
                   "loop range end must be int, got %s",
                   type_name(end_type.kind));
    }

    /* Optional step expression -- must be int; a literal zero is rejected. */
    if (node->loop_range.step != NULL) {
        PepperType step_type = check_node(c, node->loop_range.step, NULL);
        if (step_type.kind != TYPE_INT && step_type.kind != TYPE_ERROR) {
            type_error(c, node->loop_range.step,
                       "loop step must be int, got %s",
                       type_name(step_type.kind));
        } else if (step_type.kind == TYPE_INT &&
                   node->loop_range.step->type == NODE_LITERAL &&
                   node->loop_range.step->literal.value.length > 0) {
            const char* t = node->loop_range.step->literal.value.start;
            int len = node->loop_range.step->literal.value.length;
            bool all_zero = true;
            for (int i = 0; i < len; i++) {
                if (t[i] != '0') { all_zero = false; break; }
            }
            if (all_zero) {
                type_error(c, node->loop_range.step,
                           "loop step must not be zero");
            }
        }
    }

    /* Push scope for loop body */
    symtable_push_scope(&c->symbols);
    push_loop_label(c, node->loop_range.label);

    /* Define loop variable as immutable int */
    Token var = node->loop_range.var;
    Symbol* sym = arena_new(c->arena, Symbol, 1);
    sym->type = TYPE_INT_VAL;
    sym->is_mutable = false;  /* Loop variable is NOT mutable */
    sym->decl_line = node->line;
    sym->decl_column = node->column;
    symtable_define(&c->symbols, var.start, var.length, sym);

    /* Check loop body (body is a NODE_BLOCK -- stmts without extra scope) */
    c->loop_depth++;
    if (node->loop_range.body != NULL) {
        check_block_stmts(c, node->loop_range.body);
    }
    c->loop_depth--;
    pop_loop_label(c, node->loop_range.label);

    /* Pop loop scope */
    symtable_pop_scope(&c->symbols);

    return TYPE_VOID_VAL;
}

/* ---------- Loop while type checking ---------- */

static PepperType check_loop_while(Checker* c, ASTNode* node) {
    /* Check condition -- must be bool */
    PepperType cond_type = check_node(c, node->loop_while.condition, NULL);
    if (cond_type.kind != TYPE_BOOL && cond_type.kind != TYPE_ERROR) {
        type_error(c, node->loop_while.condition,
                   "condition must be a bool expression, got %s",
                   type_name(cond_type.kind));
    }

    /* Check body */
    push_loop_label(c, node->loop_while.label);
    c->loop_depth++;
    if (node->loop_while.body != NULL) {
        symtable_push_scope(&c->symbols);
        check_block_stmts(c, node->loop_while.body);
        symtable_pop_scope(&c->symbols);
    }
    c->loop_depth--;
    pop_loop_label(c, node->loop_while.label);

    return TYPE_VOID_VAL;
}

/* ---------- Loop each (for-each) type checking ---------- */

static PepperType check_loop_each(Checker* c, ASTNode* node) {
    PepperType iter_type = check_node(c, node->loop_each.iterable, NULL);
    if (iter_type.kind == TYPE_ERROR) return TYPE_ERROR_VAL;

    /* Push scope for loop variables and body */
    symtable_push_scope(&c->symbols);

    if (node->loop_each.is_destructured) {
        /* loop (k, v) in dict: -- iterable must be TYPE_DICT */
        if (iter_type.kind != TYPE_DICT) {
            type_error(c, node->loop_each.iterable,
                       "destructured for-each requires a dict, got %s",
                       type_name_full(&iter_type));
            symtable_pop_scope(&c->symbols);
            return TYPE_ERROR_VAL;
        }
        /* Register k as key type, v as value type */
        PepperType key_type = iter_type.dict.key_type ? *iter_type.dict.key_type : TYPE_ERROR_VAL;
        PepperType val_type = iter_type.dict.value_type ? *iter_type.dict.value_type : TYPE_ERROR_VAL;

        Token var_k = node->loop_each.var;
        Symbol* sym_k = arena_new(c->arena, Symbol, 1);
        sym_k->type = key_type;
        sym_k->is_mutable = false;
        sym_k->decl_line = node->line;
        sym_k->decl_column = node->column;
        symtable_define(&c->symbols, var_k.start, var_k.length, sym_k);

        Token var_v = node->loop_each.var2;
        Symbol* sym_v = arena_new(c->arena, Symbol, 1);
        sym_v->type = val_type;
        sym_v->is_mutable = false;
        sym_v->decl_line = node->line;
        sym_v->decl_column = node->column;
        symtable_define(&c->symbols, var_v.start, var_v.length, sym_v);
    } else {
        /* loop x in collection: */
        PepperType elem_type;
        if (iter_type.kind == TYPE_ARRAY) {
            elem_type = iter_type.array.element_type ? *iter_type.array.element_type : TYPE_ERROR_VAL;
        } else if (iter_type.kind == TYPE_SET) {
            elem_type = iter_type.set.element_type ? *iter_type.set.element_type : TYPE_ERROR_VAL;
        } else {
            type_error(c, node->loop_each.iterable,
                       "for-each requires an array, set, or dict (with destructuring), got %s",
                       type_name_full(&iter_type));
            symtable_pop_scope(&c->symbols);
            return TYPE_ERROR_VAL;
        }

        Token var = node->loop_each.var;
        Symbol* sym = arena_new(c->arena, Symbol, 1);
        sym->type = elem_type;
        sym->is_mutable = false;
        sym->decl_line = node->line;
        sym->decl_column = node->column;
        symtable_define(&c->symbols, var.start, var.length, sym);
    }

    /* Type-check the loop body */
    push_loop_label(c, node->loop_each.label);
    c->loop_depth++;
    if (node->loop_each.body != NULL) {
        check_block_stmts(c, node->loop_each.body);
    }
    c->loop_depth--;
    pop_loop_label(c, node->loop_each.label);

    /* Pop scope */
    symtable_pop_scope(&c->symbols);

    return TYPE_VOID_VAL;
}

/* ---------- Return (fetch) type checking ---------- */

static PepperType check_return(Checker* c, ASTNode* node) {
    /* fetch outside a function is an error */
    if (!c->in_function) {
        type_error(c, node, "cannot use 'fetch' outside of a function");
        return TYPE_VOID_VAL;
    }

    if (node->return_stmt.value == NULL) {
        /* Bare fetch (no value) */
        if (c->current_fn_return.kind != TYPE_VOID &&
            c->current_fn_return.kind != TYPE_ERROR) {
            type_error(c, node,
                       "function expects return type %s, but 'fetch' has no value",
                       type_name(c->current_fn_return.kind));
        }
    } else {
        /* fetch with value */
        PepperType value_type = check_node(c, node->return_stmt.value, &c->current_fn_return);
        if (c->current_fn_return.kind == TYPE_VOID) {
            type_error(c, node, "'fetch' with a value in a void function");
        } else if (value_type.kind != TYPE_ERROR &&
                   c->current_fn_return.kind != TYPE_ERROR &&
                   !types_assignable(&c->current_fn_return, &value_type, &c->breeds)) {
            type_error(c, node, "type error: expected %s, got %s",
                       type_name_full(&c->current_fn_return),
                       type_name_full(&value_type));
        }
    }

    return TYPE_VOID_VAL;
}

/* ---------- F-string type checking ---------- */

static PepperType check_fstring(Checker* c, ASTNode* node) {
    /* Type-check all parts. Literal parts are fine.
     * Expression parts: check each one (any type is valid in interpolation,
     * but the expression itself must be type-valid). */
    for (int i = 0; i < node->fstring.part_count; i++) {
        ASTNode* part = node->fstring.parts[i];
        if (part != NULL) {
            check_node(c, part, NULL);
        }
    }
    return TYPE_STR_VAL;
}

/* ---------- Tuple literal type checking ---------- */

static PepperType check_tuple_literal(Checker* c, ASTNode* node, const PepperType* hint) {
    int count = node->tuple_literal.element_count;

    PepperType* elem_types = arena_new(c->arena, PepperType, count);

    /* If we have a type hint (from let t: (int, str) = ...), validate against it */
    PepperType* hint_elem_types = NULL;
    int hint_count = 0;
    if (hint != NULL && hint->kind == TYPE_TUPLE) {
        hint_elem_types = hint->tuple.element_types;
        hint_count = hint->tuple.count;
        if (hint_count != count) {
            type_error(c, node, "tuple literal has %d elements, expected %d from type annotation",
                       count, hint_count);
            return TYPE_ERROR_VAL;
        }
    }

    for (int i = 0; i < count; i++) {
        PepperType* elem_hint = (hint_elem_types != NULL && i < hint_count) ? &hint_elem_types[i] : NULL;
        elem_types[i] = check_node(c, node->tuple_literal.elements[i], elem_hint);
        if (elem_types[i].kind == TYPE_ERROR) return TYPE_ERROR_VAL;

        /* Validate against hint if present */
        if (hint_elem_types != NULL && i < hint_count) {
            if (!types_equal(&elem_types[i], &hint_elem_types[i])) {
                type_error(c, node->tuple_literal.elements[i],
                           "tuple element %d: expected %s, got %s",
                           i, type_name_full(&hint_elem_types[i]),
                           type_name_full(&elem_types[i]));
                return TYPE_ERROR_VAL;
            }
        }
    }

    PepperType result;
    result.kind = TYPE_TUPLE;
    result.tuple.element_types = elem_types;
    result.tuple.count = count;
    return result;
}

/* ---------- Tuple destructuring type checking ---------- */

static PepperType check_tuple_destructure(Checker* c, ASTNode* node) {
    /* Type-check the initializer */
    PepperType* init_hint = NULL;
    PepperType hint_type;

    /* If there's a type annotation, resolve it first for the hint */
    if (node->tuple_destructure.type_ann != NULL) {
        hint_type = resolve_type(c, node->tuple_destructure.type_ann);
        if (hint_type.kind == TYPE_ERROR) return TYPE_ERROR_VAL;
        if (hint_type.kind != TYPE_TUPLE) {
            type_error(c, node, "tuple destructuring requires a tuple type annotation, got %s",
                       type_name_full(&hint_type));
            return TYPE_ERROR_VAL;
        }
        init_hint = &hint_type;
    }

    PepperType init_type = check_node(c, node->tuple_destructure.initializer, init_hint);
    if (init_type.kind == TYPE_ERROR) return TYPE_ERROR_VAL;

    if (init_type.kind != TYPE_TUPLE) {
        type_error(c, node, "cannot destructure non-tuple type %s",
                   type_name_full(&init_type));
        return TYPE_ERROR_VAL;
    }

    /* Validate element count matches */
    int name_count = node->tuple_destructure.name_count;
    if (name_count != init_type.tuple.count) {
        type_error(c, node, "tuple destructuring expects %d elements, got %d",
                   init_type.tuple.count, name_count);
        return TYPE_ERROR_VAL;
    }

    /* Bind each name to its corresponding tuple element type */
    for (int i = 0; i < name_count; i++) {
        Token name = node->tuple_destructure.names[i];
        bool is_wildcard = (name.length == 1 && name.start[0] == '_');

        if (!is_wildcard) {
            /* Register the variable in the checker's local scope with its type */
            Symbol* sym = arena_new(c->arena, Symbol, 1);
            sym->type = init_type.tuple.element_types[i];
            sym->is_mutable = node->tuple_destructure.is_mutable;
            sym->decl_line = node->line;
            sym->decl_column = node->column;
            symtable_define(&c->symbols, name.start, name.length, sym);
        }
    }

    return TYPE_VOID_VAL;
}

/* ---------- Matrix literal type checking ---------- */

static PepperType check_matrix_literal(Checker* c, ASTNode* node) {
    /* node is NODE_ARRAY_LITERAL whose elements should be NODE_ARRAY_LITERAL (rows) */
    int row_count = node->array_literal.element_count;
    if (row_count == 0) {
        type_error(c, node, "empty matrix literal is not allowed -- use Matrix(rows, cols).");
        return TYPE_ERROR_VAL;
    }

    int col_count = -1;  /* Will be set from first row */

    for (int r = 0; r < row_count; r++) {
        ASTNode* row = node->array_literal.elements[r];
        if (row->type != NODE_ARRAY_LITERAL) {
            type_error(c, row, "matrix literal rows must be arrays, e.g. [[1, 2], [3, 4]].");
            return TYPE_ERROR_VAL;
        }

        int this_col_count = row->array_literal.element_count;
        if (this_col_count == 0) {
            type_error(c, row, "matrix literal row %d is empty.", r);
            return TYPE_ERROR_VAL;
        }

        if (col_count == -1) {
            col_count = this_col_count;
        } else if (this_col_count != col_count) {
            type_error(c, row, "matrix literal row %d has %d elements, expected %d (all rows must be same length).",
                       r, this_col_count, col_count);
            return TYPE_ERROR_VAL;
        }

        /* Check each element is numeric (int or float) */
        for (int ci = 0; ci < this_col_count; ci++) {
            PepperType elem_type = check_node(c, row->array_literal.elements[ci], NULL);
            if (elem_type.kind == TYPE_ERROR) return TYPE_ERROR_VAL;
            if (elem_type.kind != TYPE_INT && elem_type.kind != TYPE_FLOAT) {
                type_error(c, row->array_literal.elements[ci],
                           "matrix literal elements must be numeric (int or float), got %s.",
                           type_name_full(&elem_type));
                return TYPE_ERROR_VAL;
            }
        }
    }

    return TYPE_MATRIX_VAL;
}

/* ---------- Array literal type checking ---------- */

static PepperType check_array_literal(Checker* c, ASTNode* node,
                                      const PepperType* expected) {
    /* Matrix literal: let m: matrix = [[1, 2], [3, 4]] */
    if (expected != NULL && expected->kind == TYPE_MATRIX) {
        return check_matrix_literal(c, node);
    }

    int count = node->array_literal.element_count;

    if (count == 0) {
        /* Empty array literal -- if we have an expected array type from the
         * calling context (e.g. function parameter, return type, variable
         * annotation), adopt that type. Otherwise return [?] for the caller
         * to decide. */
        if (expected != NULL && expected->kind == TYPE_ARRAY) {
            if (expected->array.element_type != NULL) {
                switch (expected->array.element_type->kind) {
                    case TYPE_INT:   node->array_literal.element_type_hint = TOKEN_INT_TYPE; break;
                    case TYPE_FLOAT: node->array_literal.element_type_hint = TOKEN_FLOAT_TYPE; break;
                    case TYPE_BOOL:  node->array_literal.element_type_hint = TOKEN_BOOL_TYPE; break;
                    case TYPE_STR:   node->array_literal.element_type_hint = TOKEN_STR_TYPE; break;
                    default: break;
                }
            }
            return *expected;
        }
        PepperType result;
        result.kind = TYPE_ARRAY;
        result.array.element_type = NULL;
        return result;
    }

    /* Check first element to determine array type */
    PepperType first_type = check_node(c, node->array_literal.elements[0], NULL);
    if (first_type.kind == TYPE_ERROR) return TYPE_ERROR_VAL;
    switch (first_type.kind) {
        case TYPE_INT:   node->array_literal.element_type_hint = TOKEN_INT_TYPE; break;
        case TYPE_FLOAT: node->array_literal.element_type_hint = TOKEN_FLOAT_TYPE; break;
        case TYPE_BOOL:  node->array_literal.element_type_hint = TOKEN_BOOL_TYPE; break;
        case TYPE_STR:   node->array_literal.element_type_hint = TOKEN_STR_TYPE; break;
        default: break;
    }

    /* All elements must have the same type */
    for (int i = 1; i < count; i++) {
        PepperType elem_type = check_node(c, node->array_literal.elements[i], NULL);
        if (elem_type.kind == TYPE_ERROR) continue;
        if (!types_equal(&first_type, &elem_type)) {
            type_error(c, node->array_literal.elements[i],
                       "array elements must all be the same type: expected %s, got %s",
                       type_name_full(&first_type), type_name_full(&elem_type));
        }
    }

    /* Build TYPE_ARRAY with element type */
    PepperType result;
    result.kind = TYPE_ARRAY;
    result.array.element_type = clone_type(&first_type, c->arena);
    return result;
}

/* ---------- Dict literal type checking ---------- */

static PepperType check_dict_literal(Checker* c, ASTNode* node, const PepperType* expected) {
    int count = node->dict_literal.count;

    /* Empty dict: type comes from expected (annotation) */
    if (count == 0) {
        if (expected != NULL && expected->kind == TYPE_DICT) {
            return *expected;
        }
        type_error(c, node, "empty dict literal needs a type annotation. Use: let d: dict[K, V] = {}");
        return TYPE_ERROR_VAL;
    }

    /* Check all key-value pairs */
    PepperType first_key_type = check_node(c, node->dict_literal.keys[0], NULL);
    PepperType first_val_type = check_node(c, node->dict_literal.values[0], NULL);
    if (first_key_type.kind == TYPE_ERROR || first_val_type.kind == TYPE_ERROR) return TYPE_ERROR_VAL;

    /* Enforce hashable key type */
    if (!is_hashable_type_full(&first_key_type)) {
        type_error(c, node->dict_literal.keys[0],
                   "dict keys must be hashable (int, float, str, bool, enum, or hashable tuple), got %s",
                   type_name_full(&first_key_type));
        return TYPE_ERROR_VAL;
    }

    for (int i = 1; i < count; i++) {
        PepperType kt = check_node(c, node->dict_literal.keys[i], NULL);
        if (kt.kind != TYPE_ERROR && !types_equal(&kt, &first_key_type)) {
            type_error(c, node->dict_literal.keys[i],
                       "all dict keys must be the same type; expected %s, got %s",
                       type_name_full(&first_key_type), type_name_full(&kt));
            return TYPE_ERROR_VAL;
        }
        PepperType vt = check_node(c, node->dict_literal.values[i], NULL);
        if (vt.kind != TYPE_ERROR && !types_equal(&vt, &first_val_type)) {
            type_error(c, node->dict_literal.values[i],
                       "all dict values must be the same type; expected %s, got %s",
                       type_name_full(&first_val_type), type_name_full(&vt));
            return TYPE_ERROR_VAL;
        }
    }

    /* If expected type is provided, validate compatibility */
    if (expected != NULL && expected->kind == TYPE_DICT) {
        if (expected->dict.key_type && !types_equal(&first_key_type, expected->dict.key_type)) {
            type_error(c, node, "dict key type mismatch: expected %s, got %s",
                       type_name_full(expected->dict.key_type), type_name_full(&first_key_type));
            return TYPE_ERROR_VAL;
        }
        if (expected->dict.value_type && !types_equal(&first_val_type, expected->dict.value_type)) {
            type_error(c, node, "dict value type mismatch: expected %s, got %s",
                       type_name_full(expected->dict.value_type), type_name_full(&first_val_type));
            return TYPE_ERROR_VAL;
        }
    }

    PepperType result;
    result.kind = TYPE_DICT;
    result.dict.key_type = clone_type(&first_key_type, c->arena);
    result.dict.value_type = clone_type(&first_val_type, c->arena);
    return result;
}

/* ---------- Set literal type checking ---------- */

static PepperType check_set_literal(Checker* c, ASTNode* node, const PepperType* expected) {
    int count = node->set_literal.element_count;

    /* Empty set constructor: type comes from the type annotation on the node or expected */
    if (count == 0) {
        if (node->set_literal.type_ann != NULL) {
            PepperType ann_type = resolve_type(c, node->set_literal.type_ann);
            if (ann_type.kind == TYPE_SET) return ann_type;
            if (ann_type.kind == TYPE_ERROR) return TYPE_ERROR_VAL;
        }
        if (expected != NULL && expected->kind == TYPE_SET) {
            return *expected;
        }
        type_error(c, node, "empty set needs a type annotation. Use: set[T]() or let s: set[T] = set[T]()");
        return TYPE_ERROR_VAL;
    }

    /* Check all elements */
    PepperType first_type = check_node(c, node->set_literal.elements[0], NULL);
    if (first_type.kind == TYPE_ERROR) return TYPE_ERROR_VAL;

    /* Enforce hashable element type */
    if (!is_hashable_type_full(&first_type)) {
        type_error(c, node->set_literal.elements[0],
                   "set elements must be hashable (int, float, str, bool, enum, or hashable tuple), got %s",
                   type_name_full(&first_type));
        return TYPE_ERROR_VAL;
    }

    for (int i = 1; i < count; i++) {
        PepperType et = check_node(c, node->set_literal.elements[i], NULL);
        if (et.kind != TYPE_ERROR && !types_equal(&et, &first_type)) {
            type_error(c, node->set_literal.elements[i],
                       "all set elements must be the same type; expected %s, got %s",
                       type_name_full(&first_type), type_name_full(&et));
            return TYPE_ERROR_VAL;
        }
    }

    /* Validate against expected */
    if (expected != NULL && expected->kind == TYPE_SET) {
        if (expected->set.element_type && !types_equal(&first_type, expected->set.element_type)) {
            type_error(c, node, "set element type mismatch: expected %s, got %s",
                       type_name_full(expected->set.element_type), type_name_full(&first_type));
            return TYPE_ERROR_VAL;
        }
    }

    PepperType result;
    result.kind = TYPE_SET;
    result.set.element_type = clone_type(&first_type, c->arena);
    return result;
}

/* ---------- Breed registration (Pass 1) ---------- */

static void register_breed(Checker* c, ASTNode* node) {
    Token name = node->breed_def.name;

    if (table_get(&c->breeds, name.start, name.length) != NULL) {
        type_error(c, node, "duplicate breed '%.*s'", name.length, name.start);
        return;
    }
    if (table_get(&c->enums, name.start, name.length) != NULL) {
        type_error(c, node, "type name '%.*s' is already used by an enum",
                   name.length, name.start);
        return;
    }

    /* Resolve parent breed if extends is present */
    BreedInfo* parent_bi = NULL;
    if (node->breed_def.has_parent) {
        Token parent_name = node->breed_def.parent_name;
        parent_bi = (BreedInfo*)table_get(&c->breeds, parent_name.start, parent_name.length);

        if (parent_bi == NULL) {
            /* Parent breed not found -- produce helpful error */
            type_error(c, node, "breed '%.*s' extends unknown breed '%.*s'",
                       name.length, name.start,
                       parent_name.length, parent_name.start);
        }

        /* Cycle detection: walk parent chain looking for self */
        if (parent_bi != NULL) {
            BreedInfo* cursor = parent_bi;
            bool cycle = false;
            while (cursor != NULL) {
                if (cursor->name_len == name.length &&
                    memcmp(cursor->name, name.start, (size_t)name.length) == 0) {
                    cycle = true;
                    break;
                }
                cursor = cursor->parent;
            }
            if (cycle) {
                type_error(c, node, "inheritance cycle detected: '%.*s' -> '%.*s' -> ... -> '%.*s'",
                           name.length, name.start,
                           parent_name.length, parent_name.start,
                           name.length, name.start);
                parent_bi = NULL; /* Prevent further parent-related processing */
            }
        }
    }

    /* Count child's own fields */
    int own_field_count = 0;
    for (int i = 0; i < node->breed_def.member_count; i++) {
        ASTNode* member = node->breed_def.members[i];
        if (member->type == NODE_PARAM) {
            own_field_count++;
        }
    }

    /* Check for field shadowing: child fields must not duplicate parent field names */
    if (parent_bi != NULL) {
        for (int i = 0; i < node->breed_def.member_count; i++) {
            ASTNode* member = node->breed_def.members[i];
            if (member->type != NODE_PARAM) continue;
            Token field_name = member->param.name;
            for (int j = 0; j < parent_bi->field_count; j++) {
                if (parent_bi->field_name_lens[j] == field_name.length &&
                    memcmp(parent_bi->field_names[j], field_name.start, (size_t)field_name.length) == 0) {
                    type_error(c, member,
                               "field '%.*s' in breed '%.*s' shadows field from parent breed '%.*s' -- field shadowing is not allowed",
                               field_name.length, field_name.start,
                               name.length, name.start,
                               parent_bi->name_len, parent_bi->name);
                }
            }
        }
    }

    /* Compute merged field count */
    int parent_field_count = (parent_bi != NULL) ? parent_bi->field_count : 0;
    int total_field_count = parent_field_count + own_field_count;

    /* Build merged arrays: parent fields first, then child fields */
    BreedInfo* bi = arena_new(c->arena, BreedInfo, 1);
    bi->name = name.start;
    bi->name_len = name.length;
    bi->field_count = total_field_count;
    bi->own_field_count = own_field_count;
    bi->parent = parent_bi;

    bi->field_types = total_field_count > 0 ? arena_new(c->arena, PepperType, total_field_count) : NULL;
    bi->field_names = total_field_count > 0 ? arena_new(c->arena, const char*, total_field_count) : NULL;
    bi->field_name_lens = total_field_count > 0 ? arena_new(c->arena, int, total_field_count) : NULL;

    /* Insert into the breeds table BEFORE resolving field types so that
     * self-referential and mutually recursive breed definitions (e.g. an AST
     * node whose fields reference the node type itself) resolve their own
     * name; method and field registration then fills in the entry. */
    table_set(&c->breeds, name.start, name.length, bi);

    /* Copy parent fields first */
    for (int i = 0; i < parent_field_count; i++) {
        bi->field_types[i] = parent_bi->field_types[i];
        bi->field_names[i] = parent_bi->field_names[i];
        bi->field_name_lens[i] = parent_bi->field_name_lens[i];
    }

    /* Then child's own fields */
    int fi = parent_field_count;
    for (int i = 0; i < node->breed_def.member_count; i++) {
        ASTNode* member = node->breed_def.members[i];
        if (member->type == NODE_PARAM) {
            bi->field_names[fi] = member->param.name.start;
            bi->field_name_lens[fi] = member->param.name.length;
            bi->field_types[fi] = resolve_type(c, member->param.type_ann);
            fi++;
        }
    }

    /* Register method signatures with "BreedName.methodName" keys */
    for (int i = 0; i < node->breed_def.member_count; i++) {
        ASTNode* member = node->breed_def.members[i];
        if (member->type == NODE_FN_DEF) {
            Token method_name = member->fn_def.name;

            /* Build composite key */
            int key_len = name.length + 1 + method_name.length;
            char* key = arena_alloc(c->arena, (size_t)(key_len + 1), 1);
            memcpy(key, name.start, (size_t)name.length);
            key[name.length] = '.';
            memcpy(key + name.length + 1, method_name.start, (size_t)method_name.length);
            key[key_len] = '\0';

            if (table_get(&c->functions, key, key_len) != NULL) {
                type_error(c, member, "duplicate trick '%.*s' in breed '%.*s'",
                           method_name.length, method_name.start,
                           name.length, name.start);
                continue;
            }

            /* Resolve return type */
            PepperType return_type = resolve_type(c, member->fn_def.return_type);

            /* Resolve parameter types */
            int param_count = member->fn_def.param_count;
            PepperType* param_types = NULL;
            if (param_count > 0) {
                param_types = arena_new(c->arena, PepperType, param_count);
                for (int j = 0; j < param_count; j++) {
                    ASTNode* param_node = member->fn_def.params[j];
                    param_types[j] = resolve_type(c, param_node->param.type_ann);
                }
            }

            /* Process default parameter info for methods */
            int m_default_count = member->fn_def.default_count;
            int m_required = param_count - m_default_count;
            bool* m_has_default = NULL;
            if (param_count > 0) {
                m_has_default = arena_new(c->arena, bool, param_count);
                for (int k = 0; k < param_count; k++) {
                    m_has_default[k] = (member->fn_def.defaults != NULL &&
                                        member->fn_def.defaults[k] != NULL);
                }
            }

            FunctionSignature* sig = arena_new(c->arena, FunctionSignature, 1);
            sig->name = key;
            sig->name_len = key_len;
            sig->param_types = param_types;
            sig->param_count = param_count;
            sig->required_param_count = m_required;
            sig->has_default = m_has_default;
            sig->return_type = return_type;
            sig->accepts_any = false;
            sig->is_static = member->fn_def.is_static;
            sig->decl_line = member->line;
            sig->decl_column = member->column;

            table_set(&c->functions, key, key_len, sig);
        }
    }

    /* Copy parent method signatures for inherited (non-overridden) methods.
     * Walk the full ancestor chain to get ALL inherited methods. */
    if (parent_bi != NULL) {
        /* Collect all inherited (child_key, parent_sig) pairs while ONLY reading
         * c->functions, then insert them afterwards. Calling table_set inside the
         * scan can rehash the table and skip as-yet-unvisited ancestor methods. */
        typedef struct { char* key; int key_len; FunctionSignature* sig; } InheritedMethod;
        DynArray pending;
        ARRAY_INIT(pending, InheritedMethod);

        BreedInfo* ancestor = parent_bi;
        while (ancestor != NULL) {
            /* Iterate the functions table looking for "AncestorName.methodName" keys */
            for (int i = 0; i < c->functions.capacity; i++) {
                Entry* entry = &c->functions.entries[i];
                if (!entry->is_occupied || entry->is_tombstone) continue;

                /* Check if key starts with "AncestorName." */
                if (entry->key_length > ancestor->name_len + 1 &&
                    memcmp(entry->key, ancestor->name, (size_t)ancestor->name_len) == 0 &&
                    entry->key[ancestor->name_len] == '.') {

                    /* Extract method name (part after the dot) */
                    const char* method_part = entry->key + ancestor->name_len + 1;
                    int method_part_len = entry->key_length - ancestor->name_len - 1;

                    /* Build child key: "ChildName.methodName" */
                    int child_key_len = name.length + 1 + method_part_len;
                    char* child_key = arena_alloc(c->arena, (size_t)(child_key_len + 1), 1);
                    memcpy(child_key, name.start, (size_t)name.length);
                    child_key[name.length] = '.';
                    memcpy(child_key + name.length + 1, method_part, (size_t)method_part_len);
                    child_key[child_key_len] = '\0';

                    InheritedMethod im = { child_key, child_key_len, (FunctionSignature*)entry->value };
                    ARRAY_PUSH(pending, InheritedMethod, im);
                }
            }

            ancestor = ancestor->parent;
        }

        /* Insert collected methods. Ancestors are walked closest-first, so the
         * first occurrence of a method name wins; skip if already present. */
        for (int i = 0; i < pending.count; i++) {
            InheritedMethod im = ARRAY_GET(pending, InheritedMethod, i);
            if (table_get(&c->functions, im.key, im.key_len) == NULL) {
                FunctionSignature* child_sig = arena_new(c->arena, FunctionSignature, 1);
                *child_sig = *im.sig; /* shallow copy */
                child_sig->name = im.key;
                child_sig->name_len = im.key_len;
                table_set(&c->functions, im.key, im.key_len, child_sig);
            }
        }
        ARRAY_FREE(pending);
    }
}

/* ---------- Breed definition type checking (Pass 2) ---------- */

static PepperType check_breed_def(Checker* c, ASTNode* node) {
    Token name = node->breed_def.name;
    BreedInfo* bi = (BreedInfo*)table_get(&c->breeds, name.start, name.length);

    /* Check method bodies */
    for (int i = 0; i < node->breed_def.member_count; i++) {
        ASTNode* member = node->breed_def.members[i];
        if (member->type == NODE_FN_DEF) {
            /* Save state */
            PepperType saved_return = c->current_fn_return;
            bool saved_in_function = c->in_function;
            bool saved_in_method = c->in_method;
            const char* saved_breed = c->current_breed;
            int saved_breed_len = c->current_breed_len;
            bool saved_in_override = c->in_override;
            const char* saved_override_parent = c->current_override_parent_breed;
            int saved_override_parent_len = c->current_override_parent_breed_len;

            /* --- Override validation --- */
            bool is_override = member->fn_def.is_override;

            if (is_override) {
                if (!node->breed_def.has_parent || bi == NULL || bi->parent == NULL) {
                    type_error(c, member,
                               "'override' on trick '%.*s' but breed '%.*s' has no parent breed",
                               member->fn_def.name.length, member->fn_def.name.start,
                               name.length, name.start);
                } else {
                    /* Find the parent method being overridden -- walk parent chain */
                    FunctionSignature* parent_sig = NULL;
                    BreedInfo* search = bi->parent;
                    const char* found_breed_name = NULL;
                    int found_breed_name_len = 0;
                    while (search != NULL) {
                        int pkey_len = search->name_len + 1 + member->fn_def.name.length;
                        char* pkey = arena_alloc(c->arena, (size_t)(pkey_len + 1), 1);
                        memcpy(pkey, search->name, (size_t)search->name_len);
                        pkey[search->name_len] = '.';
                        memcpy(pkey + search->name_len + 1, member->fn_def.name.start,
                               (size_t)member->fn_def.name.length);
                        pkey[pkey_len] = '\0';
                        parent_sig = (FunctionSignature*)table_get(&c->functions, pkey, pkey_len);
                        if (parent_sig != NULL) {
                            found_breed_name = search->name;
                            found_breed_name_len = search->name_len;
                            break;
                        }
                        search = search->parent;
                    }

                    if (parent_sig == NULL) {
                        type_error(c, member,
                                   "'override trick %.*s' but no parent breed defines a trick with that name",
                                   member->fn_def.name.length, member->fn_def.name.start);
                    } else {
                        /* Validate signature match: exact parameter types and return type */
                        if (member->fn_def.is_static != parent_sig->is_static) {
                            type_error(c, member,
                                       "override trick '%.*s' must remain %s to match parent '%.*s'",
                                       member->fn_def.name.length, member->fn_def.name.start,
                                       parent_sig->is_static ? "static" : "an instance trick",
                                       found_breed_name_len, found_breed_name);
                        }
                        int child_param_count = member->fn_def.param_count;
                        if (child_param_count != parent_sig->param_count) {
                            type_error(c, member,
                                       "override trick '%.*s' has %d parameters, but parent '%.*s' version has %d",
                                       member->fn_def.name.length, member->fn_def.name.start,
                                       child_param_count,
                                       found_breed_name_len, found_breed_name,
                                       parent_sig->param_count);
                        } else {
                            for (int j = 0; j < child_param_count; j++) {
                                PepperType child_ptype = resolve_type(c, member->fn_def.params[j]->param.type_ann);
                                if (!types_equal(&child_ptype, &parent_sig->param_types[j])) {
                                    type_error(c, member->fn_def.params[j],
                                               "override parameter %d type mismatch: expected %s (from parent '%.*s'), got %s",
                                               j + 1,
                                               type_name_full(&parent_sig->param_types[j]),
                                               found_breed_name_len, found_breed_name,
                                               type_name_full(&child_ptype));
                                }
                            }
                        }
                        PepperType child_return = resolve_type(c, member->fn_def.return_type);
                        if (!types_equal(&child_return, &parent_sig->return_type)) {
                            type_error(c, member,
                                       "override trick '%.*s' return type mismatch: expected %s (from parent '%.*s'), got %s",
                                       member->fn_def.name.length, member->fn_def.name.start,
                                       type_name_full(&parent_sig->return_type),
                                       found_breed_name_len, found_breed_name,
                                       type_name_full(&child_return));
                        }
                    }
                }
            } else {
                /* Non-override trick -- check it doesn't accidentally shadow a parent method */
                if (node->breed_def.has_parent && bi != NULL && bi->parent != NULL) {
                    BreedInfo* search = bi->parent;
                    while (search != NULL) {
                        int pkey_len = search->name_len + 1 + member->fn_def.name.length;
                        char* pkey = arena_alloc(c->arena, (size_t)(pkey_len + 1), 1);
                        memcpy(pkey, search->name, (size_t)search->name_len);
                        pkey[search->name_len] = '.';
                        memcpy(pkey + search->name_len + 1, member->fn_def.name.start,
                               (size_t)member->fn_def.name.length);
                        pkey[pkey_len] = '\0';
                        FunctionSignature* psig = (FunctionSignature*)table_get(&c->functions, pkey, pkey_len);
                        if (psig != NULL) {
                            type_error(c, member,
                                       "trick '%.*s' in breed '%.*s' has the same name as a trick in parent breed '%.*s' -- use 'override trick' to override it",
                                       member->fn_def.name.length, member->fn_def.name.start,
                                       name.length, name.start,
                                       search->name_len, search->name);
                            break;
                        }
                        search = search->parent;
                    }
                }
            }

            /* Set override context for super validation */
            c->in_override = is_override;
            if (is_override && bi != NULL && bi->parent != NULL) {
                c->current_override_parent_breed = bi->parent->name;
                c->current_override_parent_breed_len = bi->parent->name_len;
            } else {
                c->current_override_parent_breed = NULL;
                c->current_override_parent_breed_len = 0;
            }

            /* Set method context */
            c->in_function = true;
            c->in_method = true;
            c->in_static = member->fn_def.is_static;
            c->current_breed = name.start;
            c->current_breed_len = name.length;
            c->current_fn_return = resolve_type(c, member->fn_def.return_type);

            /* Push scope for method body */
            symtable_push_scope(&c->symbols);

            /* Define parameters in scope */
            for (int j = 0; j < member->fn_def.param_count; j++) {
                ASTNode* param = member->fn_def.params[j];
                Token param_name = param->param.name;
                PepperType param_type = resolve_type(c, param->param.type_ann);

                Symbol* sym = arena_new(c->arena, Symbol, 1);
                sym->type = param_type;
                sym->is_mutable = false;
                sym->decl_line = param->line;
                sym->decl_column = param->column;
                symtable_define(&c->symbols, param_name.start, param_name.length, sym);
            }

            /* Validate default value types for method parameters */
            if (member->fn_def.defaults != NULL) {
                for (int j = 0; j < member->fn_def.param_count; j++) {
                    if (member->fn_def.defaults[j] != NULL) {
                        PepperType ptype = resolve_type(c, member->fn_def.params[j]->param.type_ann);
                        PepperType dtype = check_node(c, member->fn_def.defaults[j], &ptype);
                        if (dtype.kind != TYPE_ERROR && !types_equal(&dtype, &ptype)) {
                            type_error(c, member->fn_def.defaults[j],
                                       "default value type mismatch: parameter '%.*s' is %s, but default is %s",
                                       member->fn_def.params[j]->param.name.length,
                                       member->fn_def.params[j]->param.name.start,
                                       type_name_full(&ptype),
                                       type_name_full(&dtype));
                        }
                    }
                }
            }

            /* Check body */
            if (member->fn_def.body != NULL) {
                check_block_stmts(c, member->fn_def.body);
            }

            /* Check all-paths-return for non-void methods */
            PepperType return_type = c->current_fn_return;
            if (return_type.kind != TYPE_VOID && return_type.kind != TYPE_ERROR) {
                if (member->fn_def.body == NULL || !all_paths_return(member->fn_def.body)) {
                    type_error(c, member,
                               "method '%.*s' must return a value on all code paths",
                               member->fn_def.name.length, member->fn_def.name.start);
                }
            }

            symtable_pop_scope(&c->symbols);

            /* Restore state */
            c->current_fn_return = saved_return;
            c->in_function = saved_in_function;
            c->in_method = saved_in_method;
            c->in_static = false;
            c->current_breed = saved_breed;
            c->current_breed_len = saved_breed_len;
            c->in_override = saved_in_override;
            c->current_override_parent_breed = saved_override_parent;
            c->current_override_parent_breed_len = saved_override_parent_len;
        }
        /* NODE_PARAM fields don't need Pass 2 checking beyond what register_breed did */
    }

    return TYPE_VOID_VAL;
}

/* ---------- Enum definitions ---------- */

static void register_enum(Checker* c, ASTNode* node) {
    Token name = node->enum_def.name;
    if (table_get(&c->enums, name.start, name.length) != NULL) {
        type_error(c, node, "duplicate enum '%.*s'", name.length, name.start);
        return;
    }
    if (table_get(&c->breeds, name.start, name.length) != NULL) {
        type_error(c, node, "type name '%.*s' is already used by a breed",
                   name.length, name.start);
        return;
    }
    EnumInfo* ei = arena_alloc(c->arena, sizeof(EnumInfo), 1);
    ei->name = name.start;
    ei->name_len = name.length;
    ei->member_count = node->enum_def.member_count;
    int n = ei->member_count;
    ei->member_names = arena_alloc(c->arena, sizeof(char*) * (size_t)(n > 0 ? n : 1), 1);
    ei->member_name_lens = arena_alloc(c->arena, sizeof(int) * (size_t)(n > 0 ? n : 1), 1);
    ei->member_values = arena_alloc(c->arena, sizeof(int) * (size_t)(n > 0 ? n : 1), 1);
    for (int i = 0; i < n; i++) {
        Token m = node->enum_def.member_names[i];
        ei->member_names[i] = m.start;
        ei->member_name_lens[i] = m.length;
        ei->member_values[i] = node->enum_def.member_values[i];
        /* Duplicate member detection */
        for (int j = 0; j < i; j++) {
            if (ei->member_name_lens[j] == m.length &&
                memcmp(ei->member_names[j], m.start, (size_t)m.length) == 0) {
                type_error(c, node, "duplicate enum member '%.*s' in enum '%.*s'",
                           m.length, m.start, name.length, name.start);
            }
        }
    }
    table_set(&c->enums, name.start, name.length, ei);
}

static PepperType check_enum_def(Checker* c, ASTNode* node) {
    /* Members were validated during registration. Reject explicit values that
     * collide (same value from differently-named members). */
    Token name = node->enum_def.name;
    EnumInfo* ei = find_enum(c, name.start, name.length);
    if (ei == NULL) return TYPE_VOID_VAL;
    for (int i = 0; i < ei->member_count; i++) {
        for (int j = i + 1; j < ei->member_count; j++) {
            if (ei->member_values[i] == ei->member_values[j]) {
                type_error(c, node,
                           "enum '%.*s' members '%.*s' and '%.*s' share value %d",
                           ei->name_len, ei->name,
                           ei->member_name_lens[i], ei->member_names[i],
                           ei->member_name_lens[j], ei->member_names[j],
                           ei->member_values[i]);
            }
        }
    }
    return TYPE_VOID_VAL;
}

/* ---------- Program type checking (two-pass) ---------- */

static PepperType check_program(Checker* c, ASTNode* node) {
    symtable_push_scope(&c->symbols);

    /* Pass 0: resolve local-module imports before any signatures are
     * registered, so breed/function/enum types are visible to pass 1
     * (function signatures may annotate imported breeds). */
    for (int i = 0; i < node->program.stmt_count; i++) {
        ASTNode* stmt = node->program.stmts[i];
        if (stmt != NULL && stmt->type == NODE_RETRIEVE) {
            import_local_module(c, stmt);
        }
    }

    /* Pass 1: Collect all function signatures and breed definitions */
    for (int i = 0; i < node->program.stmt_count; i++) {
        ASTNode* stmt = node->program.stmts[i];
        if (stmt != NULL && stmt->type == NODE_FN_DEF) {
            register_function_signature(c, stmt);
        }
        if (stmt != NULL && stmt->type == NODE_BREED_DEF) {
            register_breed(c, stmt);
        }
        if (stmt != NULL && stmt->type == NODE_ENUM_DEF) {
            register_enum(c, stmt);
        }
    }

    /* Register built-in: bark() accepts any type, returns void */
    register_builtin_bark(c);

    /* Register built-in: input(str) -> str */
    register_builtin_input(c);

    /* Register built-in: assert(bool) -> void */
    register_builtin_assert(c);

    /* Register built-in: new_blank_breed(breed class) -> that breed instance */
    register_builtin_new_blank_breed(c);

    /* Pass 2: Type-check all statements (including function bodies) */
    for (int i = 0; i < node->program.stmt_count; i++) {
        check_node(c, node->program.stmts[i], NULL);
    }

    /* Module checkers keep the top-level scope alive so imported names
     * (module-level lets) remain discoverable; the normal pipeline pops it
     * because nothing needs the table after checking. */
    if (!c->keep_top_scope) {
        symtable_pop_scope(&c->symbols);
    }
    return TYPE_VOID_VAL;
}

/* ---------- Grouping ---------- */

static PepperType check_grouping(Checker* c, ASTNode* node) {
    return check_node(c, node->grouping.expr, NULL);
}

/* ---------- Retrieve (import) type checking ---------- */

/* Check if a non-null-terminated name refers to a stdlib module. */
static bool is_stdlib_module(const char* name, int len) {
    /* Recognize stdlib modules from the checker's OWN static module set, not the
     * runtime VM registry. The registry is populated by register_all_stdlib(),
     * which in file mode runs only just before vm_interpret() -- after check().
     * Delegating to it (is_stdlib_module_name) left the registry empty during
     * checking, so every stdlib import was poison-typed (TYPE_ERROR) and any
     * mis-typed `let n: T = stdlib_call(...)` was silently accepted in both
     * `pepper run` and `pepper check`. These four names are exactly the modules
     * for which get_stdlib_type_sigs / *_names provide signatures. */
    return (len == 4 && memcmp(name, "math", 4) == 0) ||
           (len == 3 && memcmp(name, "str", 3) == 0) ||
           (len == 2 && memcmp(name, "io", 2) == 0) ||
           (len == 2 && memcmp(name, "os", 2) == 0);
}

/* Known names for each stdlib module. Used for compile-time validation. */
static const char* math_names[] = {
    "abs", "min", "max", "pow", "sqrt", "floor", "ceil",
    "sin", "cos", "tan", "PI", "E", "random", "clamp",
    "round", "sign", "exp", "log", "log2", "log10",
    "asin", "acos", "atan", "atan2",
    "gcd", "lcm", "factorial", "hypot", NULL
};
static const char* str_names[] = {
    "trim", "upper", "lower", "contains", "starts_with", "ends_with",
    "replace", "repeat", "to_int", "to_float", "try_int", "try_float",
    "is_numeric", "pad_left", "pad_right",
    "chr", "ord_at", "is_alpha", "is_digit", "is_ident_start",
    "is_ident_char", NULL
};
static const char* io_names[] = {
    "read_file", "write_file", "open", "read", "write", "close", "read_line",
    "read_file_result", "write_file_result", "file_readable", NULL
};
static const char* os_names[] = {
    "args", "getenv", "exit", "clock", NULL
};

/* ---------- Stdlib type signature tables (for REPL mode) ---------- */

typedef struct {
    const char* name;
    int param_count;
    PepperTypeKind param_types[4]; /* max 4 params for any stdlib fn */
    PepperTypeKind return_type;
    bool is_constant;              /* true for PI, E (not a function) */
    /* Inner type for result[T] / maybe[T] returns. Only consulted when
     * return_type is TYPE_RESULT or TYPE_MAYBE; left 0 (zero-initialized) for
     * every plain return, where it is ignored. Note TYPE_INT == 0, so 0 here
     * means result[int]/maybe[int] for variant returns -- which is fine. */
    PepperTypeKind return_inner_type;
} StdlibTypeSig;

/* Note: math functions are registered with accepts_any so they take int OR
 * float arguments (the natives convert via to_double). Return types below match
 * the runtime: abs/min/max/clamp/floor/ceil yield int, the rest yield float. */
static const StdlibTypeSig math_sigs[] = {
    {"abs",    1, {TYPE_FLOAT},                        TYPE_INT,   false, 0},
    {"min",    2, {TYPE_FLOAT, TYPE_FLOAT},             TYPE_INT,   false, 0},
    {"max",    2, {TYPE_FLOAT, TYPE_FLOAT},             TYPE_INT,   false, 0},
    {"pow",    2, {TYPE_FLOAT, TYPE_FLOAT},             TYPE_FLOAT, false, 0},
    {"sqrt",   1, {TYPE_FLOAT},                        TYPE_FLOAT, false, 0},
    {"floor",  1, {TYPE_FLOAT},                        TYPE_INT,   false, 0},
    {"ceil",   1, {TYPE_FLOAT},                        TYPE_INT,   false, 0},
    {"sin",    1, {TYPE_FLOAT},                        TYPE_FLOAT, false, 0},
    {"cos",    1, {TYPE_FLOAT},                        TYPE_FLOAT, false, 0},
    {"tan",    1, {TYPE_FLOAT},                        TYPE_FLOAT, false, 0},
    {"clamp",  3, {TYPE_FLOAT, TYPE_FLOAT, TYPE_FLOAT}, TYPE_INT,   false, 0},
    {"random", 0, {0},                                 TYPE_FLOAT, false, 0},
    {"round",  1, {TYPE_FLOAT},                        TYPE_INT,   false, 0},
    {"sign",   1, {TYPE_FLOAT},                        TYPE_INT,   false, 0},
    {"exp",    1, {TYPE_FLOAT},                        TYPE_FLOAT, false, 0},
    {"log",    1, {TYPE_FLOAT},                        TYPE_FLOAT, false, 0},
    {"log2",   1, {TYPE_FLOAT},                        TYPE_FLOAT, false, 0},
    {"log10",  1, {TYPE_FLOAT},                        TYPE_FLOAT, false, 0},
    {"asin",   1, {TYPE_FLOAT},                        TYPE_FLOAT, false, 0},
    {"acos",   1, {TYPE_FLOAT},                        TYPE_FLOAT, false, 0},
    {"atan",   1, {TYPE_FLOAT},                        TYPE_FLOAT, false, 0},
    {"atan2",  2, {TYPE_FLOAT, TYPE_FLOAT},             TYPE_FLOAT, false, 0},
    {"gcd",       2, {TYPE_INT, TYPE_INT},              TYPE_INT,   false, 0},
    {"lcm",       2, {TYPE_INT, TYPE_INT},              TYPE_INT,   false, 0},
    {"factorial", 1, {TYPE_INT},                        TYPE_INT,   false, 0},
    {"hypot",     2, {TYPE_FLOAT, TYPE_FLOAT},          TYPE_FLOAT, false, 0},
    {"PI",     0, {0},                                 TYPE_FLOAT, true,  0},
    {"E",      0, {0},                                 TYPE_FLOAT, true,  0},
    {NULL,     0, {0},                                 0,          false, 0}
};

static const StdlibTypeSig str_sigs[] = {
    {"trim",       1, {TYPE_STR},                    TYPE_STR,   false, 0},
    {"upper",      1, {TYPE_STR},                    TYPE_STR,   false, 0},
    {"lower",      1, {TYPE_STR},                    TYPE_STR,   false, 0},
    {"contains",   2, {TYPE_STR, TYPE_STR},          TYPE_BOOL,  false, 0},
    {"starts_with",2, {TYPE_STR, TYPE_STR},          TYPE_BOOL,  false, 0},
    {"ends_with",  2, {TYPE_STR, TYPE_STR},          TYPE_BOOL,  false, 0},
    {"replace",    3, {TYPE_STR, TYPE_STR, TYPE_STR},TYPE_STR,   false, 0},
    {"repeat",     2, {TYPE_STR, TYPE_INT},          TYPE_STR,   false, 0},
    {"to_int",     1, {TYPE_STR},                    TYPE_INT,   false, 0},
    {"to_float",   1, {TYPE_STR},                    TYPE_FLOAT, false, 0},
    {"try_int",    1, {TYPE_STR},                    TYPE_RESULT, false, TYPE_INT},
    {"try_float",  1, {TYPE_STR},                    TYPE_RESULT, false, TYPE_FLOAT},
    {"is_numeric", 1, {TYPE_STR},                    TYPE_BOOL,  false, 0},
    {"pad_left",   3, {TYPE_STR, TYPE_INT, TYPE_STR},TYPE_STR,   false, 0},
    {"pad_right",  3, {TYPE_STR, TYPE_INT, TYPE_STR},TYPE_STR,   false, 0},
    {"chr",            1, {TYPE_INT},                 TYPE_STR,   false, 0},
    {"ord_at",         2, {TYPE_STR, TYPE_INT},       TYPE_INT,   false, 0},
    {"is_alpha",       1, {TYPE_STR},                 TYPE_BOOL,  false, 0},
    {"is_digit",       1, {TYPE_STR},                 TYPE_BOOL,  false, 0},
    {"is_ident_start", 1, {TYPE_STR},                 TYPE_BOOL,  false, 0},
    {"is_ident_char",  1, {TYPE_STR},                 TYPE_BOOL,  false, 0},
    {NULL,         0, {0},                           0,          false, 0}
};

static const StdlibTypeSig io_sigs[] = {
    {"read_file",  1, {TYPE_STR},            TYPE_STR,  false, 0},
    {"write_file", 2, {TYPE_STR, TYPE_STR},  TYPE_BOOL, false, 0},
    {"open",       2, {TYPE_STR, TYPE_STR},  TYPE_INT,  false, 0},
    {"read",       1, {TYPE_INT},            TYPE_STR,  false, 0},
    {"write",      2, {TYPE_INT, TYPE_STR},  TYPE_BOOL, false, 0},
    {"close",      1, {TYPE_INT},            TYPE_BOOL, false, 0},
    {"read_line",  1, {TYPE_INT},            TYPE_STR,  false, 0},
    {"read_file_result",  1, {TYPE_STR},           TYPE_RESULT, false, TYPE_STR},
    {"write_file_result", 2, {TYPE_STR, TYPE_STR}, TYPE_RESULT, false, TYPE_BOOL},
    {"file_readable",     1, {TYPE_STR},           TYPE_BOOL,  false, 0},
    {NULL,         0, {0},                   0,         false, 0}
};

/* os.args() returns [str], which the simple kind-only signature table cannot
 * express, so it is intentionally omitted here and left poison-typed (it still
 * runs and its member name is validated via os_names). */
static const StdlibTypeSig os_sigs[] = {
    {"getenv", 1, {TYPE_STR}, TYPE_STR,   false, 0},
    {"exit",   1, {TYPE_INT}, TYPE_VOID,  false, 0},
    {"clock",  0, {0},        TYPE_FLOAT, false, 0},
    {NULL,     0, {0},        0,          false, 0}
};

/* Look up the stdlib signature table for a module. Returns NULL if unknown. */
static const StdlibTypeSig* get_stdlib_type_sigs(const char* module,
                                                  int module_len, int* count) {
    const StdlibTypeSig* sigs = NULL;
    if (module_len == 4 && memcmp(module, "math", 4) == 0) sigs = math_sigs;
    else if (module_len == 3 && memcmp(module, "str", 3) == 0) sigs = str_sigs;
    else if (module_len == 2 && memcmp(module, "io", 2) == 0) sigs = io_sigs;
    else if (module_len == 2 && memcmp(module, "os", 2) == 0) sigs = os_sigs;
    if (sigs == NULL) { *count = 0; return NULL; }
    int n = 0;
    while (sigs[n].name != NULL) n++;
    *count = n;
    return sigs;
}

/* Find a stdlib signature by name within a signature table. */
static const StdlibTypeSig* find_stdlib_sig(const StdlibTypeSig* sigs,
                                             const char* name, int name_len) {
    if (sigs == NULL) return NULL;
    for (int i = 0; sigs[i].name != NULL; i++) {
        if ((int)strlen(sigs[i].name) == name_len &&
            memcmp(sigs[i].name, name, (size_t)name_len) == 0) {
            return &sigs[i];
        }
    }
    return NULL;
}

/* Check if a name is a known member of a stdlib module. */
static bool is_known_stdlib_member(const char* module, int module_len,
                                    const char* member, int member_len) {
    const char** names = NULL;
    if (module_len == 4 && memcmp(module, "math", 4) == 0) names = math_names;
    else if (module_len == 3 && memcmp(module, "str", 3) == 0) names = str_names;
    else if (module_len == 2 && memcmp(module, "io", 2) == 0) names = io_names;
    else if (module_len == 2 && memcmp(module, "os", 2) == 0) names = os_names;
    if (names == NULL) return false;
    for (int i = 0; names[i] != NULL; i++) {
        if ((int)strlen(names[i]) == member_len &&
            memcmp(names[i], member, (size_t)member_len) == 0) {
            return true;
        }
    }
    return false;
}

/* Forward declarations for local module loading (defined after check_retrieve). */
static char* checker_resolve_module(const char* importer_dir,
                                    const char* module_path, int module_len);

static bool file_readable(const char* path);

static char* checker_module_dir = NULL;

/* Load and import every name of a local `retrieve ... from "mod"` statement.
 * Shared by check_retrieve (pass 2) and the pass-0 import pre-pass. */
static void import_local_module(Checker* c, ASTNode* node) {
    Token path_tok = node->retrieve.path;
    const char* path = path_tok.start + 1;
    int path_len = path_tok.length - 2;

    /* Stdlib modules are handled by check_retrieve's signature tables. */
    if (is_stdlib_module(path, path_len)) return;

    char pathbuf[512];
    int plen = path_len < (int)sizeof(pathbuf) - 1 ? path_len : (int)sizeof(pathbuf) - 1;
    memcpy(pathbuf, path, (size_t)plen);
    pathbuf[plen] = '\0';

    char* local_resolved = checker_resolve_module(checker_module_dir, pathbuf, plen);
    if (local_resolved == NULL) {
        type_error(c, node, "could not resolve module \"%.*s\"", path_len, path);
        return;
    }
    /* Mirror the VM's extension fallback: an import path without the
     * .poodle extension resolves to "<path>.poodle" when the bare path
     * does not name an existing file. */
    if (!file_readable(local_resolved)) {
        size_t rl = strlen(local_resolved);
        bool has_ext = rl >= 7 && memcmp(local_resolved + rl - 7, ".poodle", 7) == 0;
        if (!has_ext) {
            char* with_ext = malloc(rl + 8);
            if (with_ext != NULL) {
                memcpy(with_ext, local_resolved, rl);
                memcpy(with_ext + rl, ".poodle", (size_t)8);
                free(local_resolved);
                local_resolved = with_ext;
            }
        }
    }
    char* err = NULL;
    Checker* local_mod = load_module_for_check(local_resolved, &err);
    if (local_mod == NULL) {
        type_error(c, node, "failed to load module \"%.*s\": %s",
                   path_len, path, err != NULL ? err : "unknown error");
        free(local_resolved);
        return;
    }
    for (int i = 0; i < node->retrieve.name_count; i++) {
        Token name = node->retrieve.names[i];
        if (!import_module_name(c, local_mod, name)) {
            type_error(c, node,
                       "Module \"%.*s\" has no member '%.*s' -- check your spelling.",
                       path_len, path, name.length, name.start);
        }
    }
    free(local_resolved);
}

static PepperType check_retrieve(Checker* c, ASTNode* node) {
    /* Extract module path (strip quotes from string token) */
    Token path_tok = node->retrieve.path;
    const char* path = path_tok.start + 1; /* skip opening quote */
    int path_len = path_tok.length - 2;    /* strip both quotes */

    bool is_stdlib = is_stdlib_module(path, path_len);
    bool is_math = (path_len == 4 && memcmp(path, "math", 4) == 0);

    /* Look up stdlib signature tables so stdlib calls are type-checked in both
     * REPL and file mode (previously file mode registered everything as poison). */
    int sig_count = 0;
    const StdlibTypeSig* sigs = NULL;
    if (is_stdlib) {
        sigs = get_stdlib_type_sigs(path, path_len, &sig_count);
    }

    /* Local modules were already loaded and imported by the pass-0 pre-pass
     * (import_local_module); nothing further to do here. */
    if (!is_stdlib) {
        return TYPE_VOID_VAL;
    }

    /* Register each imported name in the current scope */
    for (int i = 0; i < node->retrieve.name_count; i++) {
        Token name = node->retrieve.names[i];

        /* For stdlib modules, validate that the name is a known member */
        if (!is_known_stdlib_member(path, path_len, name.start, name.length)) {
            type_error(c, node,
                       "Module \"%.*s\" has no member '%.*s' -- check your spelling.",
                       path_len, path, name.length, name.start);
        }

        /* Stdlib module: register with proper types (both REPL and file mode) */
        if (sigs != NULL) {
            const StdlibTypeSig* sig = find_stdlib_sig(sigs, name.start, name.length);
            if (sig != NULL) {
                if (sig->is_constant) {
                    /* Constants (PI, E): register as a typed symbol */
                    Symbol* sym = arena_new(c->arena, Symbol, 1);
                    PepperType const_type;
                    const_type.kind = sig->return_type;
                    memset(&const_type.array, 0, sizeof(const_type.array));
                    sym->type = const_type;
                    sym->is_mutable = false;
                    sym->decl_line = name.line;
                    sym->decl_column = name.column;
                    symtable_define(&c->symbols, name.start, name.length, sym);
                } else {
                    /* Functions: register both FunctionSignature and Symbol */
                    FunctionSignature* fsig = arena_new(c->arena, FunctionSignature, 1);
                    fsig->name = name.start;
                    fsig->name_len = name.length;
                    fsig->param_count = sig->param_count;
                    fsig->required_param_count = sig->param_count;
                    fsig->has_default = NULL;
                    fsig->accepts_any = false;
                    /* Most math functions accept int OR float args (natives
                     * convert), which the sig encodes with TYPE_FLOAT params.
                     * Functions declared with int params (gcd/lcm/factorial) are
                     * int-strict, so don't relax their argument types. */
                    fsig->numeric_args = is_math && sig->param_count > 0 &&
                                         sig->param_types[0] == TYPE_FLOAT;
                    fsig->decl_line = name.line;
                    fsig->decl_column = name.column;

                    PepperType ret_type;
                    if (sig->return_type == TYPE_RESULT || sig->return_type == TYPE_MAYBE) {
                        /* result[T] / maybe[T]: build the inner type from the
                         * flat return_inner_type tag. */
                        PepperType inner;
                        inner.kind = sig->return_inner_type;
                        memset(&inner.array, 0, sizeof(inner.array));
                        ret_type = (sig->return_type == TYPE_RESULT)
                                 ? make_result_type(c, &inner)
                                 : make_maybe_type(c, &inner);
                    } else {
                        ret_type.kind = sig->return_type;
                        memset(&ret_type.array, 0, sizeof(ret_type.array));
                    }
                    fsig->return_type = ret_type;

                    if (sig->param_count > 0) {
                        fsig->param_types = arena_new(c->arena, PepperType, sig->param_count);
                        for (int p = 0; p < sig->param_count; p++) {
                            fsig->param_types[p].kind = sig->param_types[p];
                            memset(&fsig->param_types[p].array, 0, sizeof(fsig->param_types[p].array));
                        }
                    } else {
                        fsig->param_types = NULL;
                    }

                    table_set(&c->functions, name.start, name.length, fsig);

                    /* Also define as TYPE_FUNCTION symbol */
                    Symbol* sym = arena_new(c->arena, Symbol, 1);
                    PepperType fn_type;
                    fn_type.kind = TYPE_FUNCTION;
                    fn_type.function.param_types = fsig->param_types;
                    fn_type.function.param_count = fsig->param_count;
                    fn_type.function.return_type = (fsig->return_type.kind != TYPE_VOID)
                        ? clone_type(&fsig->return_type, c->arena) : NULL;
                    sym->type = fn_type;
                    sym->is_mutable = false;
                    sym->decl_line = name.line;
                    sym->decl_column = name.column;
                    symtable_define(&c->symbols, name.start, name.length, sym);
                }
                continue; /* Skip the default poison-type registration */
            }
        }

        /* Default: Use TYPE_ERROR (poison) to suppress further type errors.
         * Runtime validates actual types. */
        Symbol* sym = arena_new(c->arena, Symbol, 1);
        sym->type = TYPE_ERROR_VAL;
        sym->is_mutable = false;
        sym->decl_line = name.line;
        sym->decl_column = name.column;
        symtable_define(&c->symbols, name.start, name.length, sym);
    }

    return TYPE_VOID_VAL;
}

/* ---------- Local module loading (type resolution) ----------
 *
 * The runtime loads local modules in a fresh VM and imports the requested
 * names. The checker mirrors that: the module is parsed and type-checked in
 * a fresh Checker (with its own arena), and the REQUESTED names -- breeds
 * (with their methods), functions, enums, and module-level lets -- are cloned
 * into the importing checker so annotations and calls type-check for real.
 *
 * Modules are checked once and cached by resolved path; nested imports
 * resolve relative to the importing module's directory, mirroring the VM. */

/* Set the directory used to resolve local module imports (dirname of the
 * file being checked; NULL falls back to resolving paths as-is). */
void checker_set_module_dir(const char* dir) {
    free(checker_module_dir);
    checker_module_dir = (dir != NULL) ? strdup(dir) : NULL;
}

typedef struct CheckedModule {
    char* path;              /* resolved path the module was loaded from */
    char* source;            /* module source (table keys point into it) */
    Checker* child;          /* checked module (kept alive with its arena) */
    Arena* arena;
    struct CheckedModule* next;
} CheckedModule;

static CheckedModule* checked_modules = NULL;

typedef struct LoadingFrame {
    char* path;
    struct LoadingFrame* next;
} LoadingFrame;

static LoadingFrame* loading_stack = NULL;

/* Whether a file exists (used for the .poodle extension fallback below). */
static bool file_readable(const char* path) {
    FILE* f = fopen(path, "rb");
    if (f == NULL) return false;
    fclose(f);
    return true;
}

/* Join the importer's DIRECTORY with the module path (mirrors the VM's
 * resolve_module_path, which joins the importing file's directory). The
 * importer_dir here is already the directory part. Returns malloc'd string
 * or NULL. */
static char* checker_resolve_module(const char* importer_dir,
                                    const char* module_path, int module_len) {
    char* mod = malloc((size_t)module_len + 1);
    if (mod == NULL) return NULL;
    memcpy(mod, module_path, (size_t)module_len);
    mod[module_len] = '\0';

    if (importer_dir == NULL || importer_dir[0] == '\0') return mod;

    /* Strip a leading "./" prefix */
    const char* m = mod;
    int mlen = module_len;
    if (module_len >= 2 && mod[0] == '.' && (mod[1] == '/' || mod[1] == '\\')) {
        m = mod + 2;
        mlen = module_len - 2;
    }

    size_t dir_len = strlen(importer_dir);
    /* Append a separator if the directory does not end with one */
    bool needs_sep = (importer_dir[dir_len - 1] != '/' &&
                      importer_dir[dir_len - 1] != '\\');
    size_t out_len = dir_len + (needs_sep ? 1 : 0) + (size_t)mlen;
    char* out = malloc(out_len + 1);
    if (out == NULL) { free(mod); return NULL; }
    memcpy(out, importer_dir, dir_len);
    size_t off = dir_len;
    if (needs_sep) out[off++] = '/';
    memcpy(out + off, m, (size_t)mlen);
    out[off + (size_t)mlen] = '\0';
    free(mod);
    return out;
}

/* Directory of a resolved module path (malloc'd), or NULL. */
static char* checker_dirname(const char* path) {
    const char* last_sep = NULL;
    for (const char* p = path; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\') last_sep = p;
    }
    if (last_sep == NULL) return NULL;
    size_t len = (size_t)(last_sep - path);
    char* dir = malloc(len + 1);
    if (dir == NULL) return NULL;
    memcpy(dir, path, len);
    dir[len] = '\0';
    return dir;
}

static bool path_on_loading_stack(const char* path) {
    for (LoadingFrame* f = loading_stack; f != NULL; f = f->next) {
        if (strcmp(f->path, path) == 0) return true;
    }
    return false;
}

static CheckedModule* find_checked_module(const char* path) {
    for (CheckedModule* m = checked_modules; m != NULL; m = m->next) {
        if (strcmp(m->path, path) == 0) return m;
    }
    return NULL;
}

/* Parse and type-check a module source into a fresh, live Checker.
 * The module's own directory becomes the base for nested imports.
 * Returns NULL (with *err_msg set) on failure; the returned Checker keeps
 * its arena alive for later imports. */
static Checker* check_module_source(const char* source, const char* resolved,
                                    char** err_msg) {
    char* saved_dir = checker_module_dir != NULL
        ? strdup(checker_module_dir) : NULL;
    char* module_dir = checker_dirname(resolved);
    if (module_dir != NULL) checker_set_module_dir(module_dir);
    free(module_dir);

    Arena* arena = malloc(sizeof(Arena));
    if (arena == NULL) {
        checker_set_module_dir(saved_dir);
        free(saved_dir);
        *err_msg = "out of memory";
        return NULL;
    }
    *arena = arena_create(4 * 1024 * 1024);
    Checker* mc = calloc(1, sizeof(Checker));
    if (mc == NULL) {
        arena_destroy(arena);
        free(arena);
        checker_set_module_dir(saved_dir);
        free(saved_dir);
        *err_msg = "out of memory";
        return NULL;
    }

    ParseResult pr = parse(source, arena);
    if (pr.had_error) {
        *err_msg = "parse error in module";
        free(mc);
        arena_destroy(arena);
        free(arena);
        checker_set_module_dir(saved_dir);
        free(saved_dir);
        return NULL;
    }

    mc->program = pr.program;
    mc->source = source;
    mc->arena = arena;
    mc->error_count = 0;
    mc->had_error = false;
    mc->current_fn_return = TYPE_VOID_VAL;
    mc->in_function = false;
    mc->in_method = false;
    mc->current_breed = NULL;
    mc->current_breed_len = 0;
    mc->in_override = false;
    mc->loop_depth = 0;
    mc->repl_mode = false;
    mc->repl_state = NULL;
    mc->keep_top_scope = true;

    symtable_init(&mc->symbols);
    table_init(&mc->functions);
    table_init(&mc->breeds);
    table_init(&mc->enums);
    ARRAY_INIT(mc->errors, TypeErrorInfo);

    /* Seed builtins for module checks (self-hosted modules use them). */
    register_builtin_new_blank_breed(mc);

    if (pr.program != NULL) {
        check_node(mc, pr.program, NULL);
    }

    checker_set_module_dir(saved_dir);
    free(saved_dir);
    if (mc->had_error) {
        for (int e = 0; e < mc->error_count; e++) {
            fprintf(stderr, "  [nested check] %s (line %d, col %d) in %s\n",
                    ARRAY_GET(mc->errors, TypeErrorInfo, e).message,
                    ARRAY_GET(mc->errors, TypeErrorInfo, e).line,
                    ARRAY_GET(mc->errors, TypeErrorInfo, e).column, resolved);
        }
        *err_msg = "type error in module";
        symtable_free(&mc->symbols);
        table_free(&mc->functions);
        table_free(&mc->breeds);
        table_free(&mc->enums);
        ARRAY_FREE(mc->errors);
        free(mc);
        arena_destroy(arena);
        free(arena);
        return NULL;
    }
    return mc;
}

/* Clone an arena string into the destination checker's arena. */
static char* checker_strdup_arena(Checker* c, const char* s, int len) {
    char* out = arena_new(c->arena, char, len + 1);
    memcpy(out, s, (size_t)len);
    out[len] = '\0';
    return out;
}

/* Clone a FunctionSignature (deep) into c's arena. */
static FunctionSignature* clone_signature_into(Checker* c,
                                               const FunctionSignature* fsig) {
    FunctionSignature* csig = arena_new(c->arena, FunctionSignature, 1);
    *csig = *fsig;
    csig->name = checker_strdup_arena(c, fsig->name, fsig->name_len);
    csig->param_types = NULL;
    if (fsig->param_types != NULL && fsig->param_count > 0) {
        csig->param_types = arena_new(c->arena, PepperType, fsig->param_count);
        for (int p = 0; p < fsig->param_count; p++) {
            csig->param_types[p] = *clone_type(&fsig->param_types[p], c->arena);
        }
    }
    if (fsig->has_default != NULL && fsig->param_count > 0) {
        csig->has_default = arena_new(c->arena, bool, fsig->param_count);
        memcpy(csig->has_default, fsig->has_default,
               (size_t)fsig->param_count * sizeof(bool));
    }
    if (fsig->return_type.kind != TYPE_VOID && fsig->return_type.kind != 0) {
        csig->return_type = *clone_type(&fsig->return_type, c->arena);
    }
    return csig;
}

/* Import any breeds/enums a cloned signature's types reference (e.g. a
 * function returning [Token] pulls the Token breed in transitively). */
static void import_signature_type_refs(Checker* c, Checker* mod,
                                       const PepperType* t);

/* Import a breed (with its methods) from a module into c if not present.
 * Returns true when found (already present, or freshly cloned). */
static bool import_breed_into(Checker* c, Checker* mod, const char* name, int len) {
    if (table_get(&c->breeds, name, len) != NULL) return true;
    BreedInfo* bi = (BreedInfo*)table_get(&mod->breeds, name, len);
    if (bi == NULL) return false;

    BreedInfo* copy = arena_new(c->arena, BreedInfo, 1);
    copy->name = checker_strdup_arena(c, bi->name, bi->name_len);
    copy->name_len = bi->name_len;
    copy->field_types = NULL;
    copy->field_names = NULL;
    copy->field_name_lens = NULL;
    copy->field_count = bi->field_count;
    copy->own_field_count = bi->own_field_count;
    copy->parent = NULL;
    if (bi->field_count > 0) {
        copy->field_types = arena_new(c->arena, PepperType, bi->field_count);
        copy->field_names = arena_new(c->arena, const char*, bi->field_count);
        copy->field_name_lens = arena_new(c->arena, int, bi->field_count);
        for (int f = 0; f < bi->field_count; f++) {
            copy->field_types[f] = *clone_type(&bi->field_types[f], c->arena);
            copy->field_names[f] = checker_strdup_arena(c, bi->field_names[f],
                                                        bi->field_name_lens[f]);
            copy->field_name_lens[f] = bi->field_name_lens[f];
        }
    }
    table_set(&c->breeds, copy->name, copy->name_len, copy);

    /* Method signatures "BreedName.methodName" */
    int prefix_len = bi->name_len + 1;
    char* prefix = malloc((size_t)prefix_len + 1);
    memcpy(prefix, bi->name, (size_t)bi->name_len);
    prefix[bi->name_len] = '.';
    prefix[prefix_len] = '\0';
    for (int i = 0; i < mod->functions.capacity; i++) {
        Entry* e = &mod->functions.entries[i];
        if (!e->is_occupied || e->is_tombstone || e->value == NULL) continue;
        int klen = e->key_length;
        if (klen <= prefix_len) continue;
        if (memcmp(e->key, prefix, (size_t)prefix_len) != 0) continue;
        FunctionSignature* fsig = (FunctionSignature*)e->value;
        FunctionSignature* csig = clone_signature_into(c, fsig);
        if (fsig->param_types != NULL && fsig->param_count > 0) {
            for (int p = 0; p < fsig->param_count; p++) {
                import_signature_type_refs(c, mod, &fsig->param_types[p]);
            }
        }
        if (fsig->return_type.kind != TYPE_VOID && fsig->return_type.kind != 0) {
            import_signature_type_refs(c, mod, &fsig->return_type);
        }
        table_set(&c->functions, csig->name, csig->name_len, csig);
    }
    free(prefix);
    return true;
}

/* Import any breeds/enums a cloned signature's types reference (e.g. a
 * function returning [Token] pulls the Token breed in transitively). */
static void import_signature_type_refs(Checker* c, Checker* mod,
                                       const PepperType* t) {
    if (t == NULL) return;
    switch (t->kind) {
        case TYPE_BREED:
            import_breed_into(c, mod, t->breed.name, t->breed.name_len);
            break;
        case TYPE_ENUM:
            if (table_get(&c->enums, t->enum_type.name, t->enum_type.name_len) == NULL) {
                EnumInfo* ei = (EnumInfo*)table_get(&mod->enums,
                                                    t->enum_type.name,
                                                    t->enum_type.name_len);
                if (ei != NULL) {
                    EnumInfo* copy = arena_new(c->arena, EnumInfo, 1);
                    copy->name = checker_strdup_arena(c, ei->name, ei->name_len);
                    copy->name_len = ei->name_len;
                    copy->member_count = ei->member_count;
                    if (ei->member_count > 0) {
                        copy->member_names = arena_new(c->arena, const char*, ei->member_count);
                        copy->member_name_lens = arena_new(c->arena, int, ei->member_count);
                        copy->member_values = arena_new(c->arena, int, ei->member_count);
                        for (int i = 0; i < ei->member_count; i++) {
                            copy->member_names[i] = checker_strdup_arena(c, ei->member_names[i],
                                                                         ei->member_name_lens[i]);
                            copy->member_name_lens[i] = ei->member_name_lens[i];
                            copy->member_values[i] = ei->member_values[i];
                        }
                    }
                    table_set(&c->enums, copy->name, copy->name_len, copy);
                }
            }
            break;
        case TYPE_ARRAY:
            import_signature_type_refs(c, mod, t->array.element_type);
            break;
        case TYPE_DICT:
            import_signature_type_refs(c, mod, t->dict.key_type);
            import_signature_type_refs(c, mod, t->dict.value_type);
            break;
        case TYPE_SET:
            import_signature_type_refs(c, mod, t->set.element_type);
            break;
        case TYPE_TUPLE:
            for (int i = 0; i < t->tuple.count; i++) {
                import_signature_type_refs(c, mod, &t->tuple.element_types[i]);
            }
            break;
        case TYPE_RESULT:
            import_signature_type_refs(c, mod, t->result.ok_type);
            break;
        case TYPE_MAYBE:
            import_signature_type_refs(c, mod, t->maybe.element_type);
            break;
        case TYPE_FUNCTION:
            for (int i = 0; i < t->function.param_count; i++) {
                import_signature_type_refs(c, mod, &t->function.param_types[i]);
            }
            import_signature_type_refs(c, mod, t->function.return_type);
            break;
        default:
            break;
    }
}

/* Import one requested name from a checked module into the importing
 * checker. Returns false if the module has no such member. */
static bool import_module_name(Checker* c, Checker* mod, Token name) {
/* Breed */
    if (import_breed_into(c, mod, name.start, name.length)) {
        return true;
    }

    /* Enum */
    EnumInfo* ei = (EnumInfo*)table_get(&mod->enums, name.start, name.length);
    if (ei != NULL) {
        EnumInfo* copy = arena_new(c->arena, EnumInfo, 1);
        copy->name = checker_strdup_arena(c, ei->name, ei->name_len);
        copy->name_len = ei->name_len;
        copy->member_count = ei->member_count;
        if (ei->member_count > 0) {
            copy->member_names = arena_new(c->arena, const char*, ei->member_count);
            copy->member_name_lens = arena_new(c->arena, int, ei->member_count);
            copy->member_values = arena_new(c->arena, int, ei->member_count);
            for (int i = 0; i < ei->member_count; i++) {
                copy->member_names[i] = checker_strdup_arena(c, ei->member_names[i],
                                                             ei->member_name_lens[i]);
                copy->member_name_lens[i] = ei->member_name_lens[i];
                copy->member_values[i] = ei->member_values[i];
            }
        }
        table_set(&c->enums, copy->name, copy->name_len, copy);

        /* Like locally defined enums, the name is a namespace (resolved via
         * c->enums), not a value -- no symbol is defined. */
        return true;
    }

    /* Function (a plain key, not a "Breed.method" key) */
    FunctionSignature* fsig = (FunctionSignature*)table_get(&mod->functions,
                                                            name.start, name.length);
    if (fsig != NULL) {
        FunctionSignature* csig = clone_signature_into(c, fsig);
        if (fsig->param_types != NULL && fsig->param_count > 0) {
            for (int p = 0; p < fsig->param_count; p++) {
                import_signature_type_refs(c, mod, &fsig->param_types[p]);
            }
        }
        if (fsig->return_type.kind != TYPE_VOID && fsig->return_type.kind != 0) {
            import_signature_type_refs(c, mod, &fsig->return_type);
        }
        table_set(&c->functions, csig->name, csig->name_len, csig);

        Symbol* sym = arena_new(c->arena, Symbol, 1);
        PepperType fn_type;
        fn_type.kind = TYPE_FUNCTION;
        fn_type.function.param_types = csig->param_types;
        fn_type.function.param_count = csig->param_count;
        fn_type.function.return_type = (csig->return_type.kind != TYPE_VOID &&
                                        csig->return_type.kind != 0)
            ? clone_type(&csig->return_type, c->arena) : NULL;
        sym->type = fn_type;
        sym->is_mutable = false;
        sym->decl_line = name.line;
        sym->decl_column = name.column;
        symtable_define(&c->symbols, name.start, name.length, sym);
        return true;
    }

    /* Module-level variable (let/mut) */
    Symbol* msym = symtable_lookup(&mod->symbols, name.start, name.length);
    if (msym != NULL) {
        Symbol* sym = arena_new(c->arena, Symbol, 1);
        sym->type = *clone_type(&msym->type, c->arena);
        sym->is_mutable = msym->is_mutable;
        sym->decl_line = name.line;
        sym->decl_column = name.column;
        symtable_define(&c->symbols, name.start, name.length, sym);
        return true;
    }

    return false;
}

/* Ensure a local module is loaded (checked once, cached). Returns the
 * checked module's checker or NULL (with *err_msg set on failure). */
static Checker* load_module_for_check(const char* resolved, char** err_msg) {
    CheckedModule* cached = find_checked_module(resolved);
    if (cached != NULL) return cached->child;

    if (path_on_loading_stack(resolved)) {
        *err_msg = "circular module import";
        return NULL;
    }

    char* source = read_file(resolved);
    if (source == NULL) {
        *err_msg = "module file not found";
        return NULL;
    }

    LoadingFrame frame;
    frame.path = (char*)resolved;
    frame.next = loading_stack;
    loading_stack = &frame;

char* err = NULL;
    Checker* child = check_module_source(source, resolved, &err);
    if (child == NULL) {
        *err_msg = (err != NULL) ? err : "module check failed";
        loading_stack = frame.next;
        free(source);
        return NULL;
    }

loading_stack = frame.next;

    CheckedModule* entry = malloc(sizeof(CheckedModule));
    if (entry == NULL) { *err_msg = "out of memory"; return NULL; }
    entry->path = strdup(resolved);
    entry->source = source;   /* keys point into this buffer; keep alive */
    entry->child = child;
    entry->arena = child->arena;
    entry->next = checked_modules;
    checked_modules = entry;

    return child;
}


/* ok(v) / err(msg) / something(v) / nothing. The success/element type T is
 * taken from the surrounding hint (`expected`) when available, otherwise
 * inferred from the payload (ok/something) or reported as ambiguous
 * (err/nothing, whose payload does not determine T). */
static PepperType check_constructor(Checker* c, ASTNode* node, const PepperType* expected) {
    TokenType vt = node->constructor_expr.variant_token;

    if (vt == TOKEN_NOTHING) {
        if (expected != NULL && expected->kind == TYPE_MAYBE) return *expected;
        type_error(c, node, "nothing requires a surrounding maybe[T] context.");
        return TYPE_ERROR_VAL;
    }

    if (vt == TOKEN_OK || vt == TOKEN_SOMETHING) {
        const PepperType* inner_hint = NULL;
        if (expected != NULL) {
            if (vt == TOKEN_OK && expected->kind == TYPE_RESULT)
                inner_hint = expected->result.ok_type;
            else if (vt == TOKEN_SOMETHING && expected->kind == TYPE_MAYBE)
                inner_hint = expected->maybe.element_type;
        }
        PepperType payload = check_node(c, node->constructor_expr.payload, inner_hint);
        if (payload.kind == TYPE_ERROR) return TYPE_ERROR_VAL;
        if (payload.kind == TYPE_VOID) {
            type_error(c, node, "%s(...) needs a value, not void.",
                       vt == TOKEN_OK ? "ok" : "something");
            return TYPE_ERROR_VAL;
        }
        if (inner_hint != NULL) {
            if (!types_assignable(inner_hint, &payload, &c->breeds)) {
                type_error(c, node, "type error: %s expects %s, got %s.",
                           vt == TOKEN_OK ? "ok" : "something",
                           type_name_full(inner_hint), type_name_full(&payload));
                return TYPE_ERROR_VAL;
            }
            return *expected;
        }
        return vt == TOKEN_OK ? make_result_type(c, &payload)
                                : make_maybe_type(c, &payload);
    }

    /* vt == TOKEN_ERR: the str message never determines T, so a result[T] hint
     * is required. */
    PepperType msg = check_node(c, node->constructor_expr.payload, NULL);
    if (msg.kind != TYPE_ERROR && msg.kind != TYPE_STR) {
        type_error(c, node, "err(...) requires a str message, got %s.",
                   type_name_full(&msg));
        return TYPE_ERROR_VAL;
    }
    if (expected != NULL && expected->kind == TYPE_RESULT) return *expected;
    type_error(c, node, "err(...) requires a surrounding result[T] context.");
    return TYPE_ERROR_VAL;
}

/* expr snag -- unwrap an ok result or propagate an err one. Valid only inside a
 * result[T]-returning function; yields the operand's ok type. */
static PepperType check_snag(Checker* c, ASTNode* node) {
    PepperType operand = check_node(c, node->snag_expr.operand, NULL);
    if (operand.kind == TYPE_ERROR) return TYPE_ERROR_VAL;
    if (operand.kind != TYPE_RESULT) {
        type_error(c, node, "snag can only be applied to result[T], got %s.",
                   type_name_full(&operand));
        return TYPE_ERROR_VAL;
    }
    if (c->current_fn_return.kind != TYPE_RESULT) {
        type_error(c, node, "snag can only be used inside a result[T]-returning function.");
        return TYPE_ERROR_VAL;
    }
    if (operand.result.ok_type == NULL) return TYPE_ERROR_VAL;
    return *operand.result.ok_type;
}

/* maybe_expr or else default -- yields T; default must be a T. */
static PepperType check_or_else(Checker* c, ASTNode* node) {
    PepperType lhs = check_node(c, node->or_else.maybe_expr, NULL);
    if (lhs.kind == TYPE_ERROR) return TYPE_ERROR_VAL;
    if (lhs.kind != TYPE_MAYBE) {
        type_error(c, node, "'or else' left side must be maybe[T], got %s.",
                   type_name_full(&lhs));
        return TYPE_ERROR_VAL;
    }
    if (lhs.maybe.element_type == NULL) return TYPE_ERROR_VAL;
    PepperType elem = *lhs.maybe.element_type;
    PepperType rhs = check_node(c, node->or_else.default_expr, &elem);
    if (rhs.kind == TYPE_ERROR) return TYPE_ERROR_VAL;
    if (!types_assignable(&elem, &rhs, &c->breeds)) {
        type_error(c, node, "'or else' default must be %s, got %s.",
                   type_name_full(&elem), type_name_full(&rhs));
        return TYPE_ERROR_VAL;
    }
    return elem;
}

/* Conditional expression: then_expr sniff cond else else_expr. The condition
 * must be bool, and both branches must have the same type (which the expression
 * yields). The `expected` hint flows into both branches for literal inference. */
static PepperType check_ternary(Checker* c, ASTNode* node, const PepperType* expected) {
    PepperType cond = check_node(c, node->ternary.condition, NULL);
    if (cond.kind != TYPE_BOOL && cond.kind != TYPE_ERROR) {
        type_error(c, node->ternary.condition,
                   "condition of a conditional expression must be bool, got %s.",
                   type_name_full(&cond));
        return TYPE_ERROR_VAL;
    }
    PepperType then_t = check_node(c, node->ternary.then_expr, expected);
    PepperType else_t = check_node(c, node->ternary.else_expr, expected);
    if (then_t.kind == TYPE_ERROR || else_t.kind == TYPE_ERROR) return TYPE_ERROR_VAL;
    if (!types_equal(&then_t, &else_t)) {
        type_error(c, node,
                   "both branches of a conditional expression must have the same type; got %s and %s.",
                   type_name_full(&then_t), type_name_full(&else_t));
        return TYPE_ERROR_VAL;
    }
    return then_t;
}

/* ---------- Main dispatch ---------- */

/* ---------- Type trace (--dump-types support) ----------
 * When enabled, every check_node() call records the visited node pointer and
 * its computed type. The dumper walks the AST in preorder and looks each node
 * up here, so both the C and self-hosted dumpers share one traversal. */
typedef struct TypeTraceEntry {
    const ASTNode* node;
    PepperType type;
} TypeTraceEntry;

static DynArray g_type_trace;
static bool g_type_trace_on = false;

void checker_type_trace_enable(bool on) {
    g_type_trace_on = on;
    if (on) {
        ARRAY_INIT(g_type_trace, TypeTraceEntry);
    }
}

void checker_type_trace_clear(void) {
    if (g_type_trace_on && g_type_trace.count > 0) {
        ARRAY_FREE(g_type_trace);
        ARRAY_INIT(g_type_trace, TypeTraceEntry);
    }
}

bool checker_type_trace_find(const ASTNode* node, PepperType* out) {
    if (!g_type_trace_on) return false;
    /* Last write wins: a node checked twice keeps its final type. */
    for (int i = g_type_trace.count - 1; i >= 0; i--) {
        TypeTraceEntry* e = &ARRAY_GET(g_type_trace, TypeTraceEntry, i);
        if (e->node == node) {
            *out = e->type;
            return true;
        }
    }
    return false;
}

static PepperType check_node(Checker* c, ASTNode* node, const PepperType* expected);

/* The original dispatch, renamed so the wrapper below can record every visit. */
static PepperType check_node_dispatch(Checker* c, ASTNode* node, const PepperType* expected) {
    if (node == NULL) return TYPE_ERROR_VAL;

    switch (node->type) {
        case NODE_PROGRAM:         return check_program(c, node);
        case NODE_LITERAL:         return check_literal(c, node);
        case NODE_IDENTIFIER:      return check_identifier(c, node);
        case NODE_UNARY:           return check_unary(c, node);
        case NODE_BINARY:          return check_binary(c, node);
        case NODE_GROUPING:        return check_grouping(c, node);
        case NODE_EXPRESSION_STMT: return check_node(c, node->expr_stmt.expr, NULL);
        case NODE_LET_DECL:
        case NODE_MUT_DECL:        return check_var_decl(c, node);
        case NODE_ASSIGN:          return check_assign(c, node);
        case NODE_BLOCK:           return check_block(c, node);
        case NODE_CALL:            return check_call(c, node);
        case NODE_FN_DEF:          return check_fn_def(c, node);
        case NODE_IF:              return check_if(c, node);
        case NODE_DIG:             return check_dig(c, node);
        case NODE_LOOP_RANGE:      return check_loop_range(c, node);
        case NODE_LOOP_WHILE:      return check_loop_while(c, node);
        case NODE_LOOP_EACH:       return check_loop_each(c, node);
        case NODE_RETURN:          return check_return(c, node);
        case NODE_FSTRING:         return check_fstring(c, node);
        case NODE_BREED_DEF:       return check_breed_def(c, node);
        case NODE_ENUM_DEF:        return check_enum_def(c, node);
        case NODE_RETRIEVE:        return check_retrieve(c, node);

        /* Loop control: sit (break) and stay (continue) */
        case NODE_BREAK:
            if (node->jump_label.label.length > 0) {
                if (!has_loop_label(c, node->jump_label.label)) {
                    type_error(c, node,
                               "no enclosing loop labeled '%.*s'",
                               node->jump_label.label.length,
                               node->jump_label.label.start);
                }
            } else if (c->loop_depth == 0) {
                type_error(c, node, "'sit' can only be used inside a loop");
            }
            return TYPE_VOID_VAL;
        case NODE_CONTINUE:
            if (node->jump_label.label.length > 0) {
                if (!has_loop_label(c, node->jump_label.label)) {
                    type_error(c, node,
                               "no enclosing loop labeled '%.*s'",
                               node->jump_label.label.length,
                               node->jump_label.label.start);
                }
            } else if (c->loop_depth == 0) {
                type_error(c, node, "'stay' can only be used inside a loop");
            }
            return TYPE_VOID_VAL;

        /* Indexing and member access */
        case NODE_INDEX:
            return check_index_expr(c, node);
        case NODE_MEMBER: {
            /* Enum member access: EnumName.member */
            if (node->member.object->type == NODE_IDENTIFIER &&
                symtable_lookup(&c->symbols,
                                node->member.object->identifier.name.start,
                                node->member.object->identifier.name.length) == NULL) {
                Token ename = node->member.object->identifier.name;
                EnumInfo* ei = find_enum(c, ename.start, ename.length);
                if (ei != NULL) {
                    Token mname = node->member.name;
                    int val = enum_member_value(ei, mname.start, mname.length);
                    if (val < 0) {
                        type_error(c, node, "enum '%.*s' has no member '%.*s'",
                                   ei->name_len, ei->name,
                                   mname.length, mname.start);
                        return TYPE_ERROR_VAL;
                    }
                    PepperType result;
                    result.kind = TYPE_ENUM;
                    result.enum_type.name = ei->name;
                    result.enum_type.name_len = ei->name_len;
                    return result;
                }
            }
            /* Standalone member access: expr.field */
            PepperType obj_type = check_node(c, node->member.object, NULL);
            if (obj_type.kind == TYPE_ERROR) return TYPE_ERROR_VAL;

            if (obj_type.kind == TYPE_BREED) {
                Token field_name = node->member.name;
                BreedInfo* bi = (BreedInfo*)table_get(&c->breeds,
                                                       obj_type.breed.name,
                                                       obj_type.breed.name_len);
                if (bi != NULL) {
                    for (int i = 0; i < bi->field_count; i++) {
                        if (bi->field_name_lens[i] == field_name.length &&
                            memcmp(bi->field_names[i], field_name.start,
                                   (size_t)field_name.length) == 0) {
                            return bi->field_types[i];
                        }
                    }
                    type_error(c, node, "breed '%.*s' has no field '%.*s'",
                               bi->name_len, bi->name,
                               field_name.length, field_name.start);
                    return TYPE_ERROR_VAL;
                }
            }

            type_error(c, node, "type '%s' has no fields.",
                       type_name_full(&obj_type));
            return TYPE_ERROR_VAL;
        }

        case NODE_ARRAY_LITERAL:
            return check_array_literal(c, node, expected);
        case NODE_DICT_LITERAL:
            return check_dict_literal(c, node, expected);
        case NODE_SET_LITERAL:
            return check_set_literal(c, node, expected);
        case NODE_TUPLE_LITERAL:
            return check_tuple_literal(c, node, expected);
        case NODE_TUPLE_DESTRUCTURE:
            return check_tuple_destructure(c, node);

        /* Error handling: result[T] / maybe[T] */
        case NODE_CONSTRUCTOR_EXPR:
            return check_constructor(c, node, expected);
        case NODE_SNAG_EXPR:
            return check_snag(c, node);
        case NODE_OR_ELSE:
            return check_or_else(c, node);
        case NODE_TERNARY:
            return check_ternary(c, node, expected);

        /* Nodes not yet type-checked (Phase 6+) */
        case NODE_PARAM:
        case NODE_TYPE_ANNOTATION:
            return TYPE_VOID_VAL;

        default:
            return TYPE_ERROR_VAL;
    }
}

/* Wrapper: records every visited node and its computed type when the type
 * trace is enabled (--dump-types). */
static PepperType check_node(Checker* c, ASTNode* node, const PepperType* expected) {
    PepperType t = check_node_dispatch(c, node, expected);
    if (g_type_trace_on && node != NULL) {
        TypeTraceEntry entry;
        entry.node = node;
        entry.type = t;
        ARRAY_PUSH(g_type_trace, TypeTraceEntry, entry);
    }
    return t;
}

/* ---------- Public API: check() ---------- */

CheckResult check(ASTNode* program, const char* source, Arena* arena) {
    Checker c = {0};
    c.program = program;
    c.source = source;
    c.arena = arena;
    c.error_count = 0;
    c.had_error = false;
    c.current_fn_return = TYPE_VOID_VAL;
    c.in_function = false;
    c.in_method = false;
    c.current_breed = NULL;
    c.current_breed_len = 0;
    c.in_override = false;
    c.current_override_parent_breed = NULL;
    c.current_override_parent_breed_len = 0;
    c.loop_depth = 0;
    c.repl_mode = false;
    c.repl_state = NULL;

    symtable_init(&c.symbols);
    table_init(&c.functions);
    table_init(&c.breeds);
    table_init(&c.enums);
    ARRAY_INIT(c.errors, TypeErrorInfo);

    /* Module checks (import_local_module) go through this API, so builtins
     * must be seeded here too, not only in the top-level check_program. */
    register_builtin_new_blank_breed(&c);

    if (program != NULL) {
        check_node(&c, program, NULL);
    }

    /* Build CheckResult */
    CheckResult result;
    result.had_error = c.had_error;
    result.error_count = c.error_count;

    /* Copy errors to arena-allocated array */
    if (c.error_count > 0) {
        result.errors = arena_new(arena, TypeErrorInfo, c.error_count);
        for (int i = 0; i < c.error_count; i++) {
            result.errors[i] = ARRAY_GET(c.errors, TypeErrorInfo, i);
        }
    } else {
        result.errors = NULL;
    }

    /* Cleanup */
    symtable_free(&c.symbols);
    table_free(&c.functions);
    table_free(&c.breeds);
    table_free(&c.enums);
    ARRAY_FREE(c.errors);

    return result;
}

/* ---------- Public API: REPL persistent type checking ---------- */

/* --- CheckerState lifecycle --- */

void checker_state_init(CheckerState* cs) {
    table_init(&cs->symbols);
    table_init(&cs->functions);
    table_init(&cs->breeds);
    table_init(&cs->enums);
}

void checker_state_free(CheckerState* cs) {
    /* Free all PersistentSymbol entries */
    for (int i = 0; i < cs->symbols.capacity; i++) {
        Entry* e = &cs->symbols.entries[i];
        if (!e->is_occupied || e->is_tombstone) continue;
        PersistentSymbol* psym = (PersistentSymbol*)e->value;
        free_type_malloc(&psym->type);
        free(psym);
        free((void*)e->key);
    }
    table_free(&cs->symbols);

    /* Free all PersistentFnSig entries */
    for (int i = 0; i < cs->functions.capacity; i++) {
        Entry* e = &cs->functions.entries[i];
        if (!e->is_occupied || e->is_tombstone) continue;
        PersistentFnSig* psig = (PersistentFnSig*)e->value;
        free(psig->name);
        if (psig->param_types != NULL) {
            for (int p = 0; p < psig->param_count; p++) {
                free_type_malloc(&psig->param_types[p]);
            }
            free(psig->param_types);
        }
        if (psig->has_default != NULL) free(psig->has_default);
        free_type_malloc(&psig->return_type);
        free(psig);
        free((void*)e->key);
    }
    table_free(&cs->functions);

    /* Free all PersistentBreedInfo entries */
    for (int i = 0; i < cs->breeds.capacity; i++) {
        Entry* e = &cs->breeds.entries[i];
        if (!e->is_occupied || e->is_tombstone) continue;
        PersistentBreedInfo* pbi = (PersistentBreedInfo*)e->value;
        free(pbi->name);
        if (pbi->field_types != NULL) {
            for (int f = 0; f < pbi->field_count; f++) {
                free_type_malloc(&pbi->field_types[f]);
            }
            free(pbi->field_types);
        }
        if (pbi->field_names != NULL) {
            for (int f = 0; f < pbi->field_count; f++) {
                free(pbi->field_names[f]);
            }
            free(pbi->field_names);
        }
        if (pbi->field_name_lens != NULL) free(pbi->field_name_lens);
        free(pbi);
        free((void*)e->key);
    }
    table_free(&cs->breeds);

    /* Free all PersistentEnumInfo entries */
    for (int i = 0; i < cs->enums.capacity; i++) {
        Entry* e = &cs->enums.entries[i];
        if (!e->is_occupied || e->is_tombstone) continue;
        PersistentEnumInfo* pei = (PersistentEnumInfo*)e->value;
        free(pei->name);
        if (pei->member_names != NULL) {
            for (int m = 0; m < pei->member_count; m++) {
                free(pei->member_names[m]);
            }
            free(pei->member_names);
        }
        if (pei->member_name_lens != NULL) free(pei->member_name_lens);
        if (pei->member_values != NULL) free(pei->member_values);
        free(pei);
        free((void*)e->key);
    }
    table_free(&cs->enums);
}

void checker_state_snapshot_take(const CheckerState* state,
                                 CheckerStateSnapshot* snapshot) {
    checker_state_init(&snapshot->saved);
    snapshot->active = false;

    for (int i = 0; i < state->symbols.capacity; i++) {
        Entry* entry = &state->symbols.entries[i];
        if (!entry->is_occupied || entry->is_tombstone) continue;
        PersistentSymbol* src = (PersistentSymbol*)entry->value;
        PersistentSymbol* copy = malloc(sizeof(PersistentSymbol));
        copy->type = clone_type_malloc(&src->type);
        copy->is_mutable = src->is_mutable;
        char* key = checker_strndup(entry->key, entry->key_length);
        table_set(&snapshot->saved.symbols, key, entry->key_length, copy);
    }

    for (int i = 0; i < state->functions.capacity; i++) {
        Entry* entry = &state->functions.entries[i];
        if (!entry->is_occupied || entry->is_tombstone) continue;
        PersistentFnSig* src = (PersistentFnSig*)entry->value;
        PersistentFnSig* copy = malloc(sizeof(PersistentFnSig));
        copy->name = checker_strndup(src->name, src->name_len);
        copy->name_len = src->name_len;
        copy->param_count = src->param_count;
        copy->required_param_count = src->required_param_count;
        copy->return_type = clone_type_malloc(&src->return_type);
        copy->accepts_any = src->accepts_any;
        copy->numeric_args = src->numeric_args;
        copy->is_static = src->is_static;
        if (src->param_types != NULL && src->param_count > 0) {
            copy->param_types = malloc(sizeof(PepperType) * (size_t)src->param_count);
            for (int p = 0; p < src->param_count; p++) {
                copy->param_types[p] = clone_type_malloc(&src->param_types[p]);
            }
        } else {
            copy->param_types = NULL;
        }
        if (src->has_default != NULL) {
            copy->has_default = malloc(sizeof(bool) * (size_t)src->param_count);
            memcpy(copy->has_default, src->has_default,
                   sizeof(bool) * (size_t)src->param_count);
        } else {
            copy->has_default = NULL;
        }
        char* key = checker_strndup(entry->key, entry->key_length);
        table_set(&snapshot->saved.functions, key, entry->key_length, copy);
    }

    for (int i = 0; i < state->breeds.capacity; i++) {
        Entry* entry = &state->breeds.entries[i];
        if (!entry->is_occupied || entry->is_tombstone) continue;
        PersistentBreedInfo* src = (PersistentBreedInfo*)entry->value;
        PersistentBreedInfo* copy = malloc(sizeof(PersistentBreedInfo));
        copy->name = checker_strndup(src->name, src->name_len);
        copy->name_len = src->name_len;
        copy->field_count = src->field_count;
        copy->own_field_count = src->own_field_count;
        copy->parent = NULL;
        if (src->field_count > 0) {
            copy->field_types = malloc(sizeof(PepperType) * (size_t)src->field_count);
            copy->field_names = malloc(sizeof(char*) * (size_t)src->field_count);
            copy->field_name_lens = malloc(sizeof(int) * (size_t)src->field_count);
            for (int f = 0; f < src->field_count; f++) {
                copy->field_types[f] = clone_type_malloc(&src->field_types[f]);
                copy->field_names[f] = checker_strndup(src->field_names[f],
                                                       src->field_name_lens[f]);
                copy->field_name_lens[f] = src->field_name_lens[f];
            }
        } else {
            copy->field_types = NULL;
            copy->field_names = NULL;
            copy->field_name_lens = NULL;
        }
        char* key = checker_strndup(entry->key, entry->key_length);
        table_set(&snapshot->saved.breeds, key, entry->key_length, copy);
    }
    for (int i = 0; i < state->breeds.capacity; i++) {
        Entry* entry = &state->breeds.entries[i];
        if (!entry->is_occupied || entry->is_tombstone) continue;
        PersistentBreedInfo* src = (PersistentBreedInfo*)entry->value;
        if (src->parent == NULL) continue;
        PersistentBreedInfo* copy = table_get(&snapshot->saved.breeds,
                                               entry->key, entry->key_length);
        copy->parent = table_get(&snapshot->saved.breeds,
                                 src->parent->name, src->parent->name_len);
    }

    for (int i = 0; i < state->enums.capacity; i++) {
        Entry* entry = &state->enums.entries[i];
        if (!entry->is_occupied || entry->is_tombstone) continue;
        PersistentEnumInfo* src = (PersistentEnumInfo*)entry->value;
        PersistentEnumInfo* copy = malloc(sizeof(PersistentEnumInfo));
        copy->name = checker_strndup(src->name, src->name_len);
        copy->name_len = src->name_len;
        copy->member_count = src->member_count;
        if (src->member_count > 0) {
            copy->member_names = malloc(sizeof(char*) * (size_t)src->member_count);
            copy->member_name_lens = malloc(sizeof(int) * (size_t)src->member_count);
            copy->member_values = malloc(sizeof(int) * (size_t)src->member_count);
            for (int m = 0; m < src->member_count; m++) {
                copy->member_names[m] = checker_strndup(src->member_names[m],
                                                        src->member_name_lens[m]);
                copy->member_name_lens[m] = src->member_name_lens[m];
                copy->member_values[m] = src->member_values[m];
            }
        } else {
            copy->member_names = NULL;
            copy->member_name_lens = NULL;
            copy->member_values = NULL;
        }
        char* key = checker_strndup(entry->key, entry->key_length);
        table_set(&snapshot->saved.enums, key, entry->key_length, copy);
    }

    snapshot->active = true;
}

void checker_state_snapshot_restore(CheckerState* state,
                                    CheckerStateSnapshot* snapshot) {
    if (!snapshot->active) return;
    checker_state_free(state);
    *state = snapshot->saved;
    checker_state_init(&snapshot->saved);
    snapshot->active = false;
}

void checker_state_snapshot_discard(CheckerStateSnapshot* snapshot) {
    if (!snapshot->active) return;
    checker_state_free(&snapshot->saved);
    snapshot->active = false;
}

void checker_state_preregister_natives(CheckerState* cs) {
    /* Register bark: fn(any) -> void */
    {
        PersistentFnSig* psig = malloc(sizeof(PersistentFnSig));
        psig->name = checker_strdup("bark");
        psig->name_len = 4;
        psig->param_types = NULL;
        psig->param_count = 1;
        psig->required_param_count = 1;
        psig->has_default = NULL;
        psig->return_type = TYPE_VOID_VAL;
        psig->accepts_any = true;
        psig->numeric_args = false;
        psig->is_static = false;
        char* key = checker_strdup("bark");
        table_set(&cs->functions, key, 4, psig);

        /* Also register as a symbol with TYPE_FUNCTION */
        PersistentSymbol* sym = malloc(sizeof(PersistentSymbol));
        sym->type.kind = TYPE_FUNCTION;
        sym->type.function.param_types = NULL;
        sym->type.function.param_count = 1;
        sym->type.function.return_type = NULL; /* void */
        sym->is_mutable = false;
        char* skey = checker_strdup("bark");
        table_set(&cs->symbols, skey, 4, sym);
    }

    /* Register input: fn(str) -> str */
    {
        PersistentFnSig* psig = malloc(sizeof(PersistentFnSig));
        psig->name = checker_strdup("input");
        psig->name_len = 5;
        psig->param_types = malloc(sizeof(PepperType));
        psig->param_types[0] = TYPE_STR_VAL;
        psig->param_count = 1;
        psig->required_param_count = 1;
        psig->has_default = NULL;
        psig->return_type = TYPE_STR_VAL;
        psig->accepts_any = false;
        psig->numeric_args = false;
        psig->is_static = false;
        char* key = checker_strdup("input");
        table_set(&cs->functions, key, 5, psig);

        /* Also register as a symbol with TYPE_FUNCTION */
        PersistentSymbol* sym = malloc(sizeof(PersistentSymbol));
        sym->type.kind = TYPE_FUNCTION;
        sym->type.function.param_types = malloc(sizeof(PepperType));
        sym->type.function.param_types[0] = TYPE_STR_VAL;
        sym->type.function.param_count = 1;
        PepperType* ret = malloc(sizeof(PepperType));
        *ret = TYPE_STR_VAL;
        sym->type.function.return_type = ret;
        sym->is_mutable = false;
        char* skey = checker_strdup("input");
        table_set(&cs->symbols, skey, 5, sym);
    }

    /* Register new_blank_breed: fn(any breed class) -> instance of that breed.
 * The return type is inferred at call sites (the argument's type). */
    {
        PersistentFnSig* psig = malloc(sizeof(PersistentFnSig));
        psig->name = checker_strdup("new_blank_breed");
        psig->name_len = 15;
        psig->param_types = NULL;
        psig->param_count = 1;
        psig->required_param_count = 1;
        psig->has_default = NULL;
        psig->return_type = TYPE_VOID_VAL;
        psig->accepts_any = true;
        psig->numeric_args = false;
        psig->is_static = false;
        char* key = checker_strdup("new_blank_breed");
        table_set(&cs->functions, key, 15, psig);

        PersistentSymbol* sym = malloc(sizeof(PersistentSymbol));
        sym->type.kind = TYPE_FUNCTION;
        sym->type.function.param_types = NULL;
        sym->type.function.param_count = 1;
        sym->type.function.return_type = NULL;
        sym->is_mutable = false;
        char* skey = checker_strdup("new_blank_breed");
        table_set(&cs->symbols, skey, 15, sym);
    }

    /* Register assert: fn(bool) -> void */
    {
        PersistentFnSig* psig = malloc(sizeof(PersistentFnSig));
        psig->name = checker_strdup("assert");
        psig->name_len = 6;
        psig->param_types = malloc(sizeof(PepperType));
        psig->param_types[0] = TYPE_BOOL_VAL;
        psig->param_count = 1;
        psig->required_param_count = 1;
        psig->has_default = NULL;
        psig->return_type = TYPE_VOID_VAL;
        psig->accepts_any = false;
        psig->numeric_args = false;
        psig->is_static = false;
        char* key = checker_strdup("assert");
        table_set(&cs->functions, key, 6, psig);

        PersistentSymbol* sym = malloc(sizeof(PersistentSymbol));
        sym->type.kind = TYPE_FUNCTION;
        sym->type.function.param_types = malloc(sizeof(PepperType));
        sym->type.function.param_types[0] = TYPE_BOOL_VAL;
        sym->type.function.param_count = 1;
        PepperType* aret = malloc(sizeof(PepperType));
        *aret = TYPE_VOID_VAL;
        sym->type.function.return_type = aret;
        sym->is_mutable = false;
        char* skey = checker_strdup("assert");
        table_set(&cs->symbols, skey, 6, sym);
    }
}

/* --- Seed persistent state into per-input Checker --- */

static void seed_persistent_state(Checker* c, CheckerState* state) {
    /* Seed symbols: copy PersistentSymbol -> arena-allocated Symbol */
    if (state->symbols.entries != NULL) {
        for (int i = 0; i < state->symbols.capacity; i++) {
            Entry* e = &state->symbols.entries[i];
            if (!e->is_occupied || e->is_tombstone) continue;
            PersistentSymbol* psym = (PersistentSymbol*)e->value;
            Symbol* sym = arena_new(c->arena, Symbol, 1);
            /* Clone the type into the arena for compound types */
            sym->type = psym->type;
            if (psym->type.kind == TYPE_ARRAY || psym->type.kind == TYPE_DICT ||
                psym->type.kind == TYPE_SET || psym->type.kind == TYPE_TUPLE ||
                psym->type.kind == TYPE_FUNCTION) {
                /* Deep-clone compound type onto arena */
                PepperType* cloned = clone_type(&psym->type, c->arena);
                sym->type = *cloned;
            }
            /* For TYPE_BREED, name pointer from persistent state is stable (malloc'd) */
            sym->is_mutable = psym->is_mutable;
            sym->decl_line = 0;
            sym->decl_column = 0;
            symtable_define(&c->symbols, e->key, e->key_length, sym);
        }
    }

    /* Seed functions: copy PersistentFnSig -> arena-allocated FunctionSignature */
    if (state->functions.entries != NULL) {
        for (int i = 0; i < state->functions.capacity; i++) {
            Entry* e = &state->functions.entries[i];
            if (!e->is_occupied || e->is_tombstone) continue;
            PersistentFnSig* psig = (PersistentFnSig*)e->value;
            FunctionSignature* sig = arena_new(c->arena, FunctionSignature, 1);
            /* name pointer from persistent state is stable (malloc'd) */
            sig->name = psig->name;
            sig->name_len = psig->name_len;
            sig->param_count = psig->param_count;
            sig->required_param_count = psig->required_param_count;
            sig->return_type = psig->return_type;
            sig->accepts_any = psig->accepts_any;
            sig->is_static = psig->is_static;
            sig->numeric_args = psig->numeric_args;
            sig->decl_line = 0;
            sig->decl_column = 0;

            if (psig->param_count > 0 && psig->param_types != NULL) {
                sig->param_types = arena_new(c->arena, PepperType, psig->param_count);
                for (int p = 0; p < psig->param_count; p++) {
                    sig->param_types[p] = psig->param_types[p];
                }
            } else {
                sig->param_types = NULL;
            }

            if (psig->has_default != NULL) {
                sig->has_default = arena_new(c->arena, bool, psig->param_count);
                memcpy(sig->has_default, psig->has_default,
                       sizeof(bool) * (size_t)psig->param_count);
            } else {
                sig->has_default = NULL;
            }

            table_set(&c->functions, e->key, e->key_length, sig);
        }
    }

    /* Seed breeds: copy PersistentBreedInfo -> arena-allocated BreedInfo */
    /* First pass: create BreedInfo entries without parent pointers */
    if (state->breeds.entries != NULL) {
        for (int i = 0; i < state->breeds.capacity; i++) {
            Entry* e = &state->breeds.entries[i];
            if (!e->is_occupied || e->is_tombstone) continue;
            PersistentBreedInfo* pbi = (PersistentBreedInfo*)e->value;
            BreedInfo* bi = arena_new(c->arena, BreedInfo, 1);
            /* name pointer from persistent state is stable (malloc'd) */
            bi->name = pbi->name;
            bi->name_len = pbi->name_len;
            bi->field_count = pbi->field_count;
            bi->own_field_count = pbi->own_field_count;
            bi->parent = NULL; /* Fix up in second pass */

            if (pbi->field_count > 0) {
                bi->field_types = arena_new(c->arena, PepperType, pbi->field_count);
                bi->field_names = arena_new(c->arena, const char*, pbi->field_count);
                bi->field_name_lens = arena_new(c->arena, int, pbi->field_count);
                for (int f = 0; f < pbi->field_count; f++) {
                    bi->field_types[f] = pbi->field_types[f];
                    /* field_names from persistent state are stable (malloc'd) */
                    bi->field_names[f] = pbi->field_names[f];
                    bi->field_name_lens[f] = pbi->field_name_lens[f];
                }
            } else {
                bi->field_types = NULL;
                bi->field_names = NULL;
                bi->field_name_lens = NULL;
            }

            table_set(&c->breeds, e->key, e->key_length, bi);
        }

        /* Second pass: fix up parent pointers */
        for (int i = 0; i < state->breeds.capacity; i++) {
            Entry* e = &state->breeds.entries[i];
            if (!e->is_occupied || e->is_tombstone) continue;
            PersistentBreedInfo* pbi = (PersistentBreedInfo*)e->value;
            if (pbi->parent != NULL) {
                BreedInfo* bi = (BreedInfo*)table_get(&c->breeds, e->key, e->key_length);
                /* Look up the parent by name in the checker's breeds table */
                bi->parent = (BreedInfo*)table_get(&c->breeds,
                                                    pbi->parent->name,
                                                    pbi->parent->name_len);
            }
        }
    }

    /* Seed enums: rebuild arena EnumInfo from persistent copies */
    if (state->enums.entries != NULL) {
        for (int i = 0; i < state->enums.capacity; i++) {
            Entry* e = &state->enums.entries[i];
            if (!e->is_occupied || e->is_tombstone) continue;
            PersistentEnumInfo* pei = (PersistentEnumInfo*)e->value;
            EnumInfo* ei = arena_new(c->arena, EnumInfo, 1);
            ei->name = pei->name;
            ei->name_len = pei->name_len;
            ei->member_count = pei->member_count;
            int n = ei->member_count;
            ei->member_names = arena_new(c->arena, const char*, n > 0 ? n : 1);
            ei->member_name_lens = arena_new(c->arena, int, n > 0 ? n : 1);
            ei->member_values = arena_new(c->arena, int, n > 0 ? n : 1);
            for (int m = 0; m < n; m++) {
                ei->member_names[m] = pei->member_names[m];
                ei->member_name_lens[m] = pei->member_name_lens[m];
                ei->member_values[m] = pei->member_values[m];
            }
            table_set(&c->enums, e->key, e->key_length, ei);
        }
    }
}

/* --- Harvest new definitions from Checker into CheckerState --- */

static void harvest_new_definitions(Checker* c, CheckerState* state) {
    /* Harvest symbols from scope 0 (global scope) */
    if (c->symbols.scope_count > 0) {
        Table* global_scope = &c->symbols.scopes[0];
        if (global_scope->entries != NULL) {
            for (int i = 0; i < global_scope->capacity; i++) {
                Entry* e = &global_scope->entries[i];
                if (!e->is_occupied || e->is_tombstone) continue;
                /* Skip if already in persistent state */
                if (table_get(&state->symbols, e->key, e->key_length) != NULL) continue;

                Symbol* sym = (Symbol*)e->value;
                PersistentSymbol* psym = malloc(sizeof(PersistentSymbol));
                psym->type = clone_type_malloc(&sym->type);
                psym->is_mutable = sym->is_mutable;

                char* key = checker_strndup(e->key, e->key_length);
                table_set(&state->symbols, key, e->key_length, psym);
            }
        }
    }

    /* Harvest functions */
    if (c->functions.entries != NULL) {
        for (int i = 0; i < c->functions.capacity; i++) {
            Entry* e = &c->functions.entries[i];
            if (!e->is_occupied || e->is_tombstone) continue;
            if (table_get(&state->functions, e->key, e->key_length) != NULL) continue;

            FunctionSignature* sig = (FunctionSignature*)e->value;
            PersistentFnSig* psig = malloc(sizeof(PersistentFnSig));
            psig->name = checker_strdup(sig->name);
            psig->name_len = sig->name_len;
            psig->param_count = sig->param_count;
            psig->required_param_count = sig->required_param_count;
            psig->return_type = clone_type_malloc(&sig->return_type);
            psig->accepts_any = sig->accepts_any;
            psig->numeric_args = sig->numeric_args;
            psig->is_static = sig->is_static;

            if (sig->param_count > 0 && sig->param_types != NULL) {
                psig->param_types = malloc(sizeof(PepperType) * (size_t)sig->param_count);
                for (int p = 0; p < sig->param_count; p++) {
                    psig->param_types[p] = clone_type_malloc(&sig->param_types[p]);
                }
            } else {
                psig->param_types = NULL;
            }

            if (sig->has_default != NULL) {
                psig->has_default = malloc(sizeof(bool) * (size_t)sig->param_count);
                memcpy(psig->has_default, sig->has_default,
                       sizeof(bool) * (size_t)sig->param_count);
            } else {
                psig->has_default = NULL;
            }

            char* key = checker_strndup(e->key, e->key_length);
            table_set(&state->functions, key, e->key_length, psig);
        }
    }

    /* Harvest breeds */
    if (c->breeds.entries != NULL) {
        /* First pass: create PersistentBreedInfo without parent pointers */
        for (int i = 0; i < c->breeds.capacity; i++) {
            Entry* e = &c->breeds.entries[i];
            if (!e->is_occupied || e->is_tombstone) continue;
            if (table_get(&state->breeds, e->key, e->key_length) != NULL) continue;

            BreedInfo* bi = (BreedInfo*)e->value;
            PersistentBreedInfo* pbi = malloc(sizeof(PersistentBreedInfo));
            pbi->name = checker_strdup(bi->name);
            pbi->name_len = bi->name_len;
            pbi->field_count = bi->field_count;
            pbi->own_field_count = bi->own_field_count;
            pbi->parent = NULL; /* Fix up in second pass */

            if (bi->field_count > 0) {
                pbi->field_types = malloc(sizeof(PepperType) * (size_t)bi->field_count);
                pbi->field_names = malloc(sizeof(char*) * (size_t)bi->field_count);
                pbi->field_name_lens = malloc(sizeof(int) * (size_t)bi->field_count);
                for (int f = 0; f < bi->field_count; f++) {
                    pbi->field_types[f] = clone_type_malloc(&bi->field_types[f]);
                    pbi->field_names[f] = checker_strndup(bi->field_names[f], bi->field_name_lens[f]);
                    pbi->field_name_lens[f] = bi->field_name_lens[f];
                }
            } else {
                pbi->field_types = NULL;
                pbi->field_names = NULL;
                pbi->field_name_lens = NULL;
            }

            char* key = checker_strndup(e->key, e->key_length);
            table_set(&state->breeds, key, e->key_length, pbi);
        }

        /* Second pass: fix up parent pointers for newly harvested breeds */
        for (int i = 0; i < c->breeds.capacity; i++) {
            Entry* e = &c->breeds.entries[i];
            if (!e->is_occupied || e->is_tombstone) continue;
            BreedInfo* bi = (BreedInfo*)e->value;
            if (bi->parent == NULL) continue;

            PersistentBreedInfo* pbi = (PersistentBreedInfo*)table_get(
                &state->breeds, e->key, e->key_length);
            if (pbi != NULL && pbi->parent == NULL) {
                pbi->parent = (PersistentBreedInfo*)table_get(
                    &state->breeds, bi->parent->name, bi->parent->name_len);
            }
        }
    }

    /* Harvest enums */
    if (c->enums.entries != NULL) {
        for (int i = 0; i < c->enums.capacity; i++) {
            Entry* e = &c->enums.entries[i];
            if (!e->is_occupied || e->is_tombstone) continue;
            if (table_get(&state->enums, e->key, e->key_length) != NULL) continue;

            EnumInfo* ei = (EnumInfo*)e->value;
            PersistentEnumInfo* pei = malloc(sizeof(PersistentEnumInfo));
            pei->name = checker_strdup(ei->name);
            pei->name_len = ei->name_len;
            pei->member_count = ei->member_count;
            int n = pei->member_count;
            if (n > 0) {
                pei->member_names = malloc(sizeof(char*) * (size_t)n);
                pei->member_name_lens = malloc(sizeof(int) * (size_t)n);
                pei->member_values = malloc(sizeof(int) * (size_t)n);
                for (int m = 0; m < n; m++) {
                    pei->member_names[m] = checker_strndup(ei->member_names[m], ei->member_name_lens[m]);
                    pei->member_name_lens[m] = ei->member_name_lens[m];
                    pei->member_values[m] = ei->member_values[m];
                }
            } else {
                pei->member_names = NULL;
                pei->member_name_lens = NULL;
                pei->member_values = NULL;
            }

            char* key = checker_strndup(e->key, e->key_length);
            table_set(&state->enums, key, e->key_length, pei);
        }
    }
}

/* --- check_program_repl: REPL variant of check_program --- */

static PepperType check_program_repl(Checker* c, CheckerState* state) {
    symtable_push_scope(&c->symbols);

    /* Seed persistent state BEFORE Pass 1 */
    seed_persistent_state(c, state);

    /* Pass 1: Register fn/breed signatures from CURRENT input */
    for (int i = 0; i < c->program->program.stmt_count; i++) {
        ASTNode* stmt = c->program->program.stmts[i];
        if (stmt != NULL && stmt->type == NODE_FN_DEF)
            register_function_signature(c, stmt);
        if (stmt != NULL && stmt->type == NODE_BREED_DEF)
            register_breed(c, stmt);
        if (stmt != NULL && stmt->type == NODE_ENUM_DEF)
            register_enum(c, stmt);
    }
    /* Skip register_builtin_bark/input -- already in persistent state */

    /* Pass 2: Type-check all statements */
    for (int i = 0; i < c->program->program.stmt_count; i++) {
        check_node(c, c->program->program.stmts[i], NULL);
    }

    /* Do NOT pop scope here -- harvest_new_definitions needs to read scope 0.
     * symtable_free() in check_repl will clean up all scopes. */
    return TYPE_VOID_VAL;
}

/* --- check_repl: Public API for REPL type checking --- */

CheckResult check_repl(ASTNode* program, const char* source,
                       Arena* arena, CheckerState* state) {
    Checker c = {0};
    c.program = program;
    c.source = source;
    c.arena = arena;
    c.error_count = 0;
    c.had_error = false;
    c.current_fn_return = TYPE_VOID_VAL;
    c.in_function = false;
    c.in_method = false;
    c.current_breed = NULL;
    c.current_breed_len = 0;
    c.in_override = false;
    c.current_override_parent_breed = NULL;
    c.current_override_parent_breed_len = 0;
    c.loop_depth = 0;
    c.repl_mode = true;
    c.repl_state = state;

    symtable_init(&c.symbols);
    table_init(&c.functions);
    table_init(&c.breeds);
    table_init(&c.enums);
    ARRAY_INIT(c.errors, TypeErrorInfo);

    if (program != NULL) {
        check_program_repl(&c, state);
    }

    /* Atomic commit/discard */
    if (!c.had_error && state != NULL) {
        harvest_new_definitions(&c, state);
    }
    /* On error: do nothing -- CheckerState unchanged */

    /* Build CheckResult */
    CheckResult result;
    result.had_error = c.had_error;
    result.error_count = c.error_count;

    if (c.error_count > 0) {
        result.errors = arena_new(arena, TypeErrorInfo, c.error_count);
        for (int i = 0; i < c.error_count; i++) {
            result.errors[i] = ARRAY_GET(c.errors, TypeErrorInfo, i);
        }
    } else {
        result.errors = NULL;
    }

    /* Cleanup per-input Checker */
    symtable_free(&c.symbols);
    table_free(&c.functions);
    table_free(&c.breeds);
    table_free(&c.enums);
    ARRAY_FREE(c.errors);

    return result;
}

/* ---------- Public API: format_type_error() ---------- */

/* Pick a fix suggestion for common type mismatch errors. Returns NULL if none. */
static const char* pick_type_suggestion(const char* message) {
    if (message == NULL) return NULL;
    if (strstr(message, "expected int") && strstr(message, "got str"))
        return "Try to_int() to convert the string";
    if (strstr(message, "expected str") && strstr(message, "got int"))
        return "Try using f-string interpolation: f\"{value}\"";
    if (strstr(message, "expected float") && strstr(message, "got str"))
        return "Try to_float() to convert the string";
    if (strstr(message, "expected str") && strstr(message, "got float"))
        return "Try using f-string interpolation: f\"{value}\"";
    return NULL;
}

int format_type_error(const TypeErrorInfo* error, const char* source,
                      char* buf, int buf_size) {
    if (!error || !source || !buf || buf_size <= 0) return 0;

    /* Delegate to shared diagnostic module */
    Diagnostic diag;
    diag.level = DIAG_ERROR;
    diag.message = error->message;
    diag.suggestion = pick_type_suggestion(error->message);
    diag.line = error->line;
    diag.column = error->column;
    diag.length = 0;

    return format_diagnostic(&diag, source, NULL, buf, buf_size);
}









