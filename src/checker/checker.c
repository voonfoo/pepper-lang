#include "checker/checker.h"
#include "parser/ast.h"
#include "common/arena.h"
#include "common/array.h"
#include "common/table.h"
#include "lexer/token.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- Type name utility ---------- */

const char* type_name(PepperTypeKind kind) {
    switch (kind) {
        case TYPE_INT:   return "int";
        case TYPE_FLOAT: return "float";
        case TYPE_BOOL:  return "bool";
        case TYPE_STR:   return "str";
        case TYPE_VOID:  return "void";
        case TYPE_ERROR: return "<error>";
        case TYPE_ARRAY: return "[?]";
    }
    return "<unknown>";
}

const char* type_name_full(const PepperType* type) {
    static char buf[256];
    if (type->kind == TYPE_ARRAY && type->array.element_type != NULL) {
        const char* inner = type_name_full(type->array.element_type);
        size_t inner_len = strlen(inner);
        if (inner_len + 3 > sizeof(buf)) inner_len = sizeof(buf) - 3;
        buf[0] = '[';
        memcpy(buf + 1, inner, inner_len);
        buf[1 + inner_len] = ']';
        buf[2 + inner_len] = '\0';
        return buf;
    }
    return type_name(type->kind);
}

bool types_equal(const PepperType* a, const PepperType* b) {
    if (a->kind != b->kind) return false;
    if (a->kind == TYPE_ARRAY) {
        if (a->array.element_type == NULL || b->array.element_type == NULL) {
            return a->array.element_type == b->array.element_type;
        }
        return types_equal(a->array.element_type, b->array.element_type);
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
    PepperType return_type;
    bool accepts_any;          /* For bark() built-in */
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
}

static void symtable_push_scope(SymbolTable* st) {
    if (st->scope_count >= st->scope_capacity) {
        int new_cap = st->scope_capacity * 2;
        Table* new_scopes = calloc((size_t)new_cap, sizeof(Table));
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

/* ---------- Internal: Checker state ---------- */

typedef struct {
    ASTNode* program;
    const char* source;
    Arena* arena;
    SymbolTable symbols;
    Table functions;
    DynArray errors;
    int error_count;
    bool had_error;
    PepperType current_fn_return;
    bool in_function;
    int loop_depth;        /* 0 = not in loop, >0 = nested loop depth */
} Checker;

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

/* ---------- Type resolution from annotation ---------- */

static PepperType resolve_type(Checker* c, ASTNode* type_ann) {
    if (type_ann == NULL) return TYPE_VOID_VAL;

    Token name = type_ann->type_ann.name;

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

    /* Match token type directly for known type keywords */
    switch (name.type) {
        case TOKEN_INT_TYPE:   return TYPE_INT_VAL;
        case TOKEN_FLOAT_TYPE: return TYPE_FLOAT_VAL;
        case TOKEN_STR_TYPE:   return TYPE_STR_VAL;
        case TOKEN_BOOL_TYPE:  return TYPE_BOOL_VAL;
        default: break;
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

    /* Create and store signature */
    FunctionSignature* sig = arena_new(c->arena, FunctionSignature, 1);
    sig->name = name.start;
    sig->name_len = name.length;
    sig->param_types = param_types;
    sig->param_count = param_count;
    sig->return_type = return_type;
    sig->accepts_any = false;
    sig->decl_line = fn_def->line;
    sig->decl_column = fn_def->column;

    table_set(&c->functions, name.start, name.length, sig);
}

static void register_builtin_bark(Checker* c) {
    FunctionSignature* sig = arena_new(c->arena, FunctionSignature, 1);
    sig->name = "bark";
    sig->name_len = 4;
    sig->param_types = NULL;
    sig->param_count = 1;
    sig->return_type = TYPE_VOID_VAL;
    sig->accepts_any = true;
    sig->decl_line = 0;
    sig->decl_column = 0;

    table_set(&c->functions, "bark", 4, sig);
}

static FunctionSignature* lookup_function(Checker* c, const char* name,
                                          int name_len) {
    void* val = table_get(&c->functions, name, name_len);
    return (FunctionSignature*)val;
}

/* ---------- Forward declarations for check functions ---------- */

static PepperType check_node(Checker* c, ASTNode* node);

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
        case TOKEN_GOOD:
        case TOKEN_BAD:              return TYPE_BOOL_VAL;
        default:                     return TYPE_ERROR_VAL;
    }
}

/* ---------- Identifier type checking ---------- */

static PepperType check_identifier(Checker* c, ASTNode* node) {
    Token name = node->identifier.name;
    Symbol* sym = symtable_lookup(&c->symbols, name.start, name.length);
    if (sym == NULL) {
        type_error(c, node, "undefined variable '%.*s'", name.length, name.start);
        return TYPE_ERROR_VAL;
    }
    return sym->type;
}

/* ---------- Unary operator type checking ---------- */

static PepperType check_unary(Checker* c, ASTNode* node) {
    PepperType operand_type = check_node(c, node->unary.operand);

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

        default:
            type_error(c, node, "unknown unary operator");
            return TYPE_ERROR_VAL;
    }
}

/* ---------- Binary operator type checking ---------- */

static PepperType check_binary(Checker* c, ASTNode* node) {
    PepperType left_type  = check_node(c, node->binary.left);
    PepperType right_type = check_node(c, node->binary.right);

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
            if (left_type.kind == TYPE_INT && right_type.kind == TYPE_INT)
                return TYPE_INT_VAL;
            if (left_type.kind == TYPE_FLOAT && right_type.kind == TYPE_FLOAT)
                return TYPE_FLOAT_VAL;
            /* String concatenation only for + */
            if (op == TOKEN_PLUS && left_type.kind == TYPE_STR &&
                right_type.kind == TYPE_STR)
                return TYPE_STR_VAL;
            type_error(c, node,
                       "type error: operator '%s' not supported for %s and %s",
                       token_type_name(op),
                       type_name(left_type.kind),
                       type_name(right_type.kind));
            return TYPE_ERROR_VAL;

        /* Comparison: ==, !=, <, >, <=, >= */
        case TOKEN_EQUAL_EQUAL:
        case TOKEN_BANG_EQUAL:
            /* Same-type equality for int, float, str, bool */
            if (left_type.kind == right_type.kind &&
                (left_type.kind == TYPE_INT || left_type.kind == TYPE_FLOAT ||
                 left_type.kind == TYPE_STR || left_type.kind == TYPE_BOOL))
                return TYPE_BOOL_VAL;
            type_error(c, node,
                       "type error: operator '%s' not supported for %s and %s",
                       token_type_name(op),
                       type_name(left_type.kind),
                       type_name(right_type.kind));
            return TYPE_ERROR_VAL;

        case TOKEN_LESS:
        case TOKEN_LESS_EQUAL:
        case TOKEN_GREATER:
        case TOKEN_GREATER_EQUAL:
            /* Ordering only for int, float */
            if (left_type.kind == right_type.kind &&
                (left_type.kind == TYPE_INT || left_type.kind == TYPE_FLOAT))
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

    /* Check the initializer expression */
    PepperType init_type = check_node(c, node->var_decl.initializer);

    /* Determine the variable's type */
    PepperType var_type;
    if (node->var_decl.type_ann != NULL) {
        /* Explicit type annotation -- initializer must match exactly */
        var_type = resolve_type(c, node->var_decl.type_ann);

        /* Special case: empty array literal [] with annotation [T] */
        if (var_type.kind == TYPE_ARRAY && init_type.kind == TYPE_ARRAY &&
            init_type.array.element_type == NULL) {
            /* Empty array -- use annotation's element type. OK. */
        } else if (var_type.kind != TYPE_ERROR && init_type.kind != TYPE_ERROR &&
            !types_equal(&var_type, &init_type)) {
            type_error(c, node, "type error: expected %s, got %s",
                       type_name_full(&var_type), type_name_full(&init_type));
            return TYPE_ERROR_VAL;
        }
    } else {
        /* No annotation -- infer from initializer */
        if (init_type.kind == TYPE_ARRAY && init_type.array.element_type == NULL) {
            type_error(c, node, "cannot infer type of empty array, pup! Add a type annotation");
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
        PepperType obj_type = check_node(c, node->assign.target->index_expr.object);
        PepperType idx_type = check_node(c, node->assign.target->index_expr.index);
        PepperType val_type = check_node(c, node->assign.value);

        if (obj_type.kind == TYPE_ERROR || idx_type.kind == TYPE_ERROR ||
            val_type.kind == TYPE_ERROR) {
            return TYPE_VOID_VAL;
        }

        if (obj_type.kind != TYPE_ARRAY) {
            type_error(c, node, "only arrays support index assignment, pup!");
            return TYPE_ERROR_VAL;
        }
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

    /* The target must be an identifier */
    if (node->assign.target == NULL ||
        node->assign.target->type != NODE_IDENTIFIER) {
        type_error(c, node, "invalid assignment target");
        return TYPE_ERROR_VAL;
    }

    Token name = node->assign.target->identifier.name;
    Symbol* sym = symtable_lookup(&c->symbols, name.start, name.length);

    if (sym == NULL) {
        type_error(c, node, "undefined variable '%.*s'", name.length, name.start);
        return TYPE_ERROR_VAL;
    }

    /* Enforce immutability: let variables cannot be reassigned */
    if (!sym->is_mutable) {
        type_error(c, node, "cannot assign to immutable variable '%.*s'",
                   name.length, name.start);
        return TYPE_ERROR_VAL;
    }

    /* Check the assigned value's type matches the variable's type */
    PepperType value_type = check_node(c, node->assign.value);
    if (value_type.kind != TYPE_ERROR && sym->type.kind != TYPE_ERROR &&
        !types_equal(&value_type, &sym->type)) {
        type_error(c, node, "type error: expected %s, got %s",
                   type_name_full(&sym->type), type_name_full(&value_type));
    }

    return TYPE_VOID_VAL;
}

/* ---------- Block type checking (no scope push -- callers manage scope) ---------- */

static PepperType check_block_stmts(Checker* c, ASTNode* node) {
    for (int i = 0; i < node->block.stmt_count; i++) {
        check_node(c, node->block.stmts[i]);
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
    PepperType recv_type = check_node(c, receiver);
    if (recv_type.kind == TYPE_ERROR) return TYPE_ERROR_VAL;

    if (recv_type.kind == TYPE_STR) {
        /* String methods */
        if (method_name.length == 6 && memcmp(method_name.start, "length", 6) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "length() takes no arguments, pup!");
                return TYPE_ERROR_VAL;
            }
            return TYPE_INT_VAL;
        }
        if (method_name.length == 8 && memcmp(method_name.start, "contains", 8) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "contains() takes exactly 1 argument, pup!");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0]);
            if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_STR) {
                type_error(c, node->call.args[0],
                           "contains() argument must be str, got %s",
                           type_name(arg_type.kind));
                return TYPE_ERROR_VAL;
            }
            return TYPE_BOOL_VAL;
        }
        if (method_name.length == 5 && memcmp(method_name.start, "slice", 5) == 0) {
            if (node->call.arg_count != 2) {
                type_error(c, node, "slice() takes exactly 2 arguments, pup!");
                return TYPE_ERROR_VAL;
            }
            for (int i = 0; i < 2; i++) {
                PepperType arg_type = check_node(c, node->call.args[i]);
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
                type_error(c, node, "split() takes exactly 1 argument, pup!");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0]);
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
        if (method_name.length == 4 && memcmp(method_name.start, "join", 4) == 0) {
            type_error(c, node, "join() is not available on strings, pup! (use on arrays)");
            return TYPE_ERROR_VAL;
        }
        type_error(c, node, "string has no method '%.*s', pup!",
                   method_name.length, method_name.start);
        return TYPE_ERROR_VAL;
    }

    if (recv_type.kind == TYPE_ARRAY) {
        /* Array methods */
        if (method_name.length == 6 && memcmp(method_name.start, "length", 6) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "length() takes no arguments, pup!");
                return TYPE_ERROR_VAL;
            }
            return TYPE_INT_VAL;
        }
        if (method_name.length == 4 && memcmp(method_name.start, "push", 4) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "push() takes exactly 1 argument, pup!");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0]);
            if (arg_type.kind != TYPE_ERROR && recv_type.array.element_type != NULL &&
                !types_equal(&arg_type, recv_type.array.element_type)) {
                type_error(c, node->call.args[0],
                           "push() argument must be %s, got %s",
                           type_name_full(recv_type.array.element_type),
                           type_name_full(&arg_type));
                return TYPE_ERROR_VAL;
            }
            return TYPE_VOID_VAL;
        }
        if (method_name.length == 3 && memcmp(method_name.start, "pop", 3) == 0) {
            if (node->call.arg_count != 0) {
                type_error(c, node, "pop() takes no arguments, pup!");
                return TYPE_ERROR_VAL;
            }
            if (recv_type.array.element_type != NULL) {
                return *recv_type.array.element_type;
            }
            return TYPE_ERROR_VAL;
        }
        if (method_name.length == 4 && memcmp(method_name.start, "join", 4) == 0) {
            if (node->call.arg_count != 1) {
                type_error(c, node, "join() takes exactly 1 argument, pup!");
                return TYPE_ERROR_VAL;
            }
            PepperType arg_type = check_node(c, node->call.args[0]);
            if (arg_type.kind != TYPE_ERROR && arg_type.kind != TYPE_STR) {
                type_error(c, node->call.args[0],
                           "join() argument must be str, got %s",
                           type_name(arg_type.kind));
                return TYPE_ERROR_VAL;
            }
            return TYPE_STR_VAL;
        }
        type_error(c, node, "array has no method '%.*s', pup!",
                   method_name.length, method_name.start);
        return TYPE_ERROR_VAL;
    }

    type_error(c, node, "type '%s' has no methods, pup!",
               type_name(recv_type.kind));
    return TYPE_ERROR_VAL;
}

/* ---------- Index expression type checking ---------- */

static PepperType check_index_expr(Checker* c, ASTNode* node) {
    PepperType obj_type = check_node(c, node->index_expr.object);
    PepperType idx_type = check_node(c, node->index_expr.index);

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

    type_error(c, node, "type '%s' is not indexable, pup!",
               type_name(obj_type.kind));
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

    /* Look up function in registry */
    FunctionSignature* sig = lookup_function(c, fn_name, fn_name_len);
    if (sig == NULL) {
        type_error(c, node, "undefined function '%.*s'", fn_name_len, fn_name);
        return TYPE_ERROR_VAL;
    }

    /* Check argument count */
    if (node->call.arg_count != sig->param_count) {
        type_error(c, node, "'%.*s' expects %d argument(s), got %d",
                   fn_name_len, fn_name,
                   sig->param_count, node->call.arg_count);
        return TYPE_ERROR_VAL;
    }

    /* For bark (accepts_any): type-check arguments for internal errors
     * but accept any type (except void) */
    if (sig->accepts_any) {
        for (int i = 0; i < node->call.arg_count; i++) {
            PepperType arg_type = check_node(c, node->call.args[i]);
            if (arg_type.kind == TYPE_VOID) {
                type_error(c, node->call.args[i],
                           "cannot pass void expression as argument to '%.*s'",
                           fn_name_len, fn_name);
            }
        }
        return sig->return_type;
    }

    /* For regular functions: check each argument type */
    for (int i = 0; i < node->call.arg_count; i++) {
        PepperType arg_type = check_node(c, node->call.args[i]);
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
            arg_type.kind != sig->param_types[i].kind) {
            type_error(c, node->call.args[i],
                       "argument %d of '%.*s': expected %s, got %s",
                       i + 1, fn_name_len, fn_name,
                       type_name(sig->param_types[i].kind),
                       type_name(arg_type.kind));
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

    return TYPE_VOID_VAL;
}

/* ---------- If statement type checking ---------- */

static PepperType check_if(Checker* c, ASTNode* node) {
    /* Check condition -- must be bool */
    PepperType cond_type = check_node(c, node->if_stmt.condition);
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
        PepperType esniff_cond = check_node(c, node->if_stmt.esniff_conditions[i]);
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

/* ---------- Loop range type checking ---------- */

static PepperType check_loop_range(Checker* c, ASTNode* node) {
    /* Check start and end expressions -- both must be int */
    PepperType start_type = check_node(c, node->loop_range.start);
    PepperType end_type = check_node(c, node->loop_range.end);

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

    /* Push scope for loop body */
    symtable_push_scope(&c->symbols);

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

    /* Pop loop scope */
    symtable_pop_scope(&c->symbols);

    return TYPE_VOID_VAL;
}

/* ---------- Loop while type checking ---------- */

static PepperType check_loop_while(Checker* c, ASTNode* node) {
    /* Check condition -- must be bool */
    PepperType cond_type = check_node(c, node->loop_while.condition);
    if (cond_type.kind != TYPE_BOOL && cond_type.kind != TYPE_ERROR) {
        type_error(c, node->loop_while.condition,
                   "condition must be a bool expression, got %s",
                   type_name(cond_type.kind));
    }

    /* Check body */
    c->loop_depth++;
    if (node->loop_while.body != NULL) {
        symtable_push_scope(&c->symbols);
        check_block_stmts(c, node->loop_while.body);
        symtable_pop_scope(&c->symbols);
    }
    c->loop_depth--;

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
        PepperType value_type = check_node(c, node->return_stmt.value);
        if (c->current_fn_return.kind == TYPE_VOID) {
            type_error(c, node, "'fetch' with a value in a void function");
        } else if (value_type.kind != TYPE_ERROR &&
                   c->current_fn_return.kind != TYPE_ERROR &&
                   value_type.kind != c->current_fn_return.kind) {
            type_error(c, node, "type error: expected %s, got %s",
                       type_name(c->current_fn_return.kind),
                       type_name(value_type.kind));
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
            check_node(c, part);
        }
    }
    return TYPE_STR_VAL;
}

/* ---------- Array literal type checking ---------- */

static PepperType check_array_literal(Checker* c, ASTNode* node) {
    int count = node->array_literal.element_count;

    if (count == 0) {
        /* Empty array literal -- return TYPE_ARRAY with NULL element_type.
         * check_var_decl will fill in element type from annotation context.
         * If used without annotation context, the NULL element_type signals
         * "unknown element type" which can be reported as an error. */
        PepperType result;
        result.kind = TYPE_ARRAY;
        result.array.element_type = NULL;
        return result;
    }

    /* Check first element to determine array type */
    PepperType first_type = check_node(c, node->array_literal.elements[0]);
    if (first_type.kind == TYPE_ERROR) return TYPE_ERROR_VAL;

    /* All elements must have the same type */
    for (int i = 1; i < count; i++) {
        PepperType elem_type = check_node(c, node->array_literal.elements[i]);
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

/* ---------- Breed definition type checking (minimal for Phase 3) ---------- */

static PepperType check_breed_def(Checker* c, ASTNode* node) {
    symtable_push_scope(&c->symbols);
    for (int i = 0; i < node->breed_def.member_count; i++) {
        check_node(c, node->breed_def.members[i]);
    }
    symtable_pop_scope(&c->symbols);
    return TYPE_VOID_VAL;
}

/* ---------- Program type checking (two-pass) ---------- */

static PepperType check_program(Checker* c, ASTNode* node) {
    symtable_push_scope(&c->symbols);

    /* Pass 1: Collect all function signatures */
    for (int i = 0; i < node->program.stmt_count; i++) {
        ASTNode* stmt = node->program.stmts[i];
        if (stmt != NULL && stmt->type == NODE_FN_DEF) {
            register_function_signature(c, stmt);
        }
    }

    /* Register built-in: bark() accepts any type, returns void */
    register_builtin_bark(c);

    /* Pass 2: Type-check all statements (including function bodies) */
    for (int i = 0; i < node->program.stmt_count; i++) {
        check_node(c, node->program.stmts[i]);
    }

    symtable_pop_scope(&c->symbols);
    return TYPE_VOID_VAL;
}

/* ---------- Grouping ---------- */

static PepperType check_grouping(Checker* c, ASTNode* node) {
    return check_node(c, node->grouping.expr);
}

/* ---------- Main dispatch ---------- */

static PepperType check_node(Checker* c, ASTNode* node) {
    if (node == NULL) return TYPE_ERROR_VAL;

    switch (node->type) {
        case NODE_PROGRAM:         return check_program(c, node);
        case NODE_LITERAL:         return check_literal(c, node);
        case NODE_IDENTIFIER:      return check_identifier(c, node);
        case NODE_UNARY:           return check_unary(c, node);
        case NODE_BINARY:          return check_binary(c, node);
        case NODE_GROUPING:        return check_grouping(c, node);
        case NODE_EXPRESSION_STMT: return check_node(c, node->expr_stmt.expr);
        case NODE_LET_DECL:
        case NODE_MUT_DECL:        return check_var_decl(c, node);
        case NODE_ASSIGN:          return check_assign(c, node);
        case NODE_BLOCK:           return check_block(c, node);
        case NODE_CALL:            return check_call(c, node);
        case NODE_FN_DEF:          return check_fn_def(c, node);
        case NODE_IF:              return check_if(c, node);
        case NODE_LOOP_RANGE:      return check_loop_range(c, node);
        case NODE_LOOP_WHILE:      return check_loop_while(c, node);
        case NODE_RETURN:          return check_return(c, node);
        case NODE_FSTRING:         return check_fstring(c, node);
        case NODE_BREED_DEF:       return check_breed_def(c, node);

        /* Loop control: sit (break) and stay (continue) */
        case NODE_BREAK:
            if (c->loop_depth == 0) {
                type_error(c, node, "'sit' can only be used inside a loop");
            }
            return TYPE_VOID_VAL;
        case NODE_CONTINUE:
            if (c->loop_depth == 0) {
                type_error(c, node, "'stay' can only be used inside a loop");
            }
            return TYPE_VOID_VAL;

        /* Indexing and member access */
        case NODE_INDEX:
            return check_index_expr(c, node);
        case NODE_MEMBER:
            /* Standalone member access (not method call) -- not yet supported */
            return TYPE_VOID_VAL;

        case NODE_ARRAY_LITERAL:
            return check_array_literal(c, node);

        /* Nodes not yet type-checked (Phase 6+) */
        case NODE_PARAM:
        case NODE_TYPE_ANNOTATION:
            return TYPE_VOID_VAL;

        default:
            return TYPE_ERROR_VAL;
    }
}

/* ---------- Public API: check() ---------- */

CheckResult check(ASTNode* program, const char* source, Arena* arena) {
    Checker c;
    c.program = program;
    c.source = source;
    c.arena = arena;
    c.error_count = 0;
    c.had_error = false;
    c.current_fn_return = TYPE_VOID_VAL;
    c.in_function = false;
    c.loop_depth = 0;

    symtable_init(&c.symbols);
    table_init(&c.functions);
    ARRAY_INIT(c.errors, TypeErrorInfo);

    if (program != NULL) {
        check_node(&c, program);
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
    ARRAY_FREE(c.errors);

    return result;
}

/* ---------- Public API: format_type_error() ---------- */

int format_type_error(const TypeErrorInfo* error, const char* source,
                      char* buf, int buf_size) {
    if (!error || !source || !buf || buf_size <= 0) return 0;

    const char* message = error->message;
    int line = error->line;
    int col = error->column;

    /* Walk to the Nth line in source */
    const char* line_ptr = source;
    int current_line = 1;
    while (current_line < line && *line_ptr != '\0') {
        if (*line_ptr == '\n') {
            current_line++;
        }
        line_ptr++;
    }

    /* Find end of line */
    const char* line_end = line_ptr;
    while (*line_end != '\0' && *line_end != '\n' && *line_end != '\r') {
        line_end++;
    }
    int line_len = (int)(line_end - line_ptr);

    /* Count digits in line number for alignment */
    int line_digits = 0;
    { int tmp = line; while (tmp > 0) { line_digits++; tmp /= 10; } }
    if (line_digits == 0) line_digits = 1;

    /* Format:
     * error: <message>
     *  --> line N, column C
     *   |
     * N | <source line>
     *   |   ^
     */
    int written = snprintf(buf, (size_t)buf_size,
        "error: %s\n"
        " --> line %d, column %d\n"
        "%*s|\n"
        "%d | %.*s\n"
        "%*s|",
        message,
        line, col,
        line_digits + 1, "",
        line, line_len, line_ptr,
        line_digits + 1, "");

    if (written < 0 || written >= buf_size) return written;

    /* Add spaces for the caret position */
    int pos = written;
    for (int i = 0; i < col; i++) {
        if (pos < buf_size - 1) {
            buf[pos++] = ' ';
        }
    }
    if (pos < buf_size - 1) {
        buf[pos++] = '^';
    }
    if (pos < buf_size - 1) {
        buf[pos++] = '\n';
    }
    buf[pos] = '\0';

    return pos;
}
