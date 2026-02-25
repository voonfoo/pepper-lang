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
    }
    return "<unknown>";
}

/* ---------- Internal: Symbol ---------- */

typedef struct {
    PepperType type;
    bool is_mutable;
    int decl_line;
    int decl_column;
} Symbol;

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

/* ---------- Forward declarations for check functions ---------- */

static PepperType check_node(Checker* c, ASTNode* node);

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
        if (var_type.kind != TYPE_ERROR && init_type.kind != TYPE_ERROR &&
            var_type.kind != init_type.kind) {
            type_error(c, node, "type error: expected %s, got %s",
                       type_name(var_type.kind), type_name(init_type.kind));
            return TYPE_ERROR_VAL;
        }
    } else {
        /* No annotation -- infer from initializer */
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
    /* The target must be an identifier (for Phase 3) */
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
        value_type.kind != sym->type.kind) {
        type_error(c, node, "type error: expected %s, got %s",
                   type_name(sym->type.kind), type_name(value_type.kind));
    }

    return TYPE_VOID_VAL;
}

/* ---------- Block type checking ---------- */

static PepperType check_block(Checker* c, ASTNode* node) {
    symtable_push_scope(&c->symbols);
    for (int i = 0; i < node->block.stmt_count; i++) {
        check_node(c, node->block.stmts[i]);
    }
    symtable_pop_scope(&c->symbols);
    return TYPE_VOID_VAL;
}

/* ---------- Program type checking (simple, Plan 01 -- no two-pass) ---------- */

static PepperType check_program(Checker* c, ASTNode* node) {
    symtable_push_scope(&c->symbols);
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

        /* Stubs for nodes handled in Plan 02 */
        case NODE_IF:
        case NODE_LOOP_RANGE:
        case NODE_LOOP_WHILE:
        case NODE_BREAK:
        case NODE_CONTINUE:
        case NODE_RETURN:
        case NODE_FN_DEF:
        case NODE_BREED_DEF:
        case NODE_CALL:
        case NODE_FSTRING:
        case NODE_INDEX:
        case NODE_MEMBER:
        case NODE_ARRAY_LITERAL:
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
