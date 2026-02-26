#ifndef PEPPER_AST_H
#define PEPPER_AST_H

#include "lexer/token.h"
#include "common/strings.h"

/* ---------- Node types ---------- */

typedef enum {
    /* Expressions */
    NODE_LITERAL,          /* int, float, string, bool literals */
    NODE_IDENTIFIER,       /* variable reference */
    NODE_UNARY,            /* -expr, not expr */
    NODE_BINARY,           /* expr op expr */
    NODE_CALL,             /* expr(args...) */
    NODE_INDEX,            /* expr[index] */
    NODE_MEMBER,           /* expr.field */
    NODE_GROUPING,         /* (expr) */
    NODE_FSTRING,          /* f"text {expr} text" */
    NODE_ARRAY_LITERAL,    /* [expr, expr, ...] */
    NODE_DICT_LITERAL,     /* {key: value, ...} */
    NODE_SET_LITERAL,      /* {value, ...} */
    NODE_TUPLE_LITERAL,    /* (expr, expr, ...) */
    NODE_TUPLE_DESTRUCTURE, /* let (x, y) = expr */

    /* Statements */
    NODE_EXPRESSION_STMT,  /* expr at statement level */
    NODE_LET_DECL,         /* let x: type = expr */
    NODE_MUT_DECL,         /* mut x: type = expr */
    NODE_ASSIGN,           /* x = expr */
    NODE_BLOCK,            /* INDENT stmts DEDENT */

    /* Control flow */
    NODE_IF,               /* sniff/esniff/else */
    NODE_LOOP_RANGE,       /* loop i in expr..expr: */
    NODE_LOOP_WHILE,       /* loop while cond: */
    NODE_LOOP_EACH,        /* loop x in collection: / loop (k, v) in dict: */
    NODE_BREAK,            /* sit */
    NODE_CONTINUE,         /* stay */
    NODE_RETURN,           /* fetch expr */

    /* Definitions */
    NODE_FN_DEF,           /* fn name(params): return_type: body */
    NODE_BREED_DEF,        /* breed Name: body */
    NODE_PARAM,            /* name: type (in function params) */

    /* Types */
    NODE_TYPE_ANNOTATION,  /* type name with source location */

    /* Top-level */
    NODE_PROGRAM,          /* root: list of top-level statements */
    NODE_RETRIEVE,         /* retrieve name1, name2 from "module_path" */
} NodeType;

/* ---------- AST node ---------- */

typedef struct ASTNode ASTNode;

struct ASTNode {
    NodeType type;
    int line;
    int column;
    union {
        struct { Token value; } literal;
        struct { Token name; } identifier;
        struct { TokenType op; ASTNode* operand; } unary;
        struct { TokenType op; ASTNode* left; ASTNode* right; } binary;
        struct { ASTNode* callee; ASTNode** args; int arg_count; Token* arg_names; } call;
        struct { ASTNode* object; ASTNode* index; } index_expr;
        struct { ASTNode* object; Token name; } member;
        struct { ASTNode* expr; } grouping;
        struct {
            Token name; ASTNode* type_ann;
            ASTNode* initializer; bool is_mutable;
        } var_decl;
        struct { ASTNode* target; ASTNode* value; } assign;
        struct { ASTNode** stmts; int stmt_count; } block;
        struct {
            ASTNode* condition; ASTNode* then_block;
            ASTNode** esniff_conditions; ASTNode** esniff_blocks;
            int esniff_count; ASTNode* else_block;
        } if_stmt;
        struct { Token var; ASTNode* start; ASTNode* end; ASTNode* body; } loop_range;
        struct { ASTNode* condition; ASTNode* body; } loop_while;
        struct { ASTNode* value; } return_stmt;
        struct {
            Token name; ASTNode** params; int param_count;
            ASTNode** defaults;    /* Parallel array: defaults[i] = literal ASTNode or NULL */
            int default_count;     /* Number of params that have defaults (trailing) */
            ASTNode* return_type; ASTNode* body;
            bool is_override;      /* true if 'override trick ...' in a breed */
        } fn_def;
        struct { Token name; Token parent_name; bool has_parent; ASTNode** members; int member_count; } breed_def;
        struct { Token name; ASTNode* type_ann; } param;
        struct {
            Token name;
            ASTNode* inner_type;       /* inner_type for array types [T] */
            ASTNode** fn_param_types;  /* for fn(...): T type annotations */
            int fn_param_count;
            ASTNode* fn_return_type;   /* return type annotation (NULL = void) */
        } type_ann;
        struct { ASTNode** stmts; int stmt_count; } program;
        struct { ASTNode* expr; } expr_stmt;
        struct { ASTNode** parts; int part_count; } fstring;
        struct { ASTNode** elements; int element_count; } array_literal;
        struct {
            ASTNode** keys;    /* Array of key expression nodes */
            ASTNode** values;  /* Array of value expression nodes */
            int count;         /* Number of key-value pairs */
        } dict_literal;
        struct {
            ASTNode** elements;    /* Array of element expression nodes */
            int element_count;     /* Number of elements (0 for set[T]() constructor) */
            ASTNode* type_ann;     /* Type annotation for empty set constructor, NULL otherwise */
        } set_literal;
        struct {
            ASTNode** elements;    /* Array of element expression nodes */
            int element_count;     /* Number of elements (>= 1) */
        } tuple_literal;
        struct {
            Token* names;          /* Array of identifier tokens (or "_" for wildcard) */
            int name_count;        /* Number of bindings */
            ASTNode* type_ann;     /* Optional tuple type annotation (NULL if omitted) */
            ASTNode* initializer;  /* The tuple expression on the right side of = */
            bool is_mutable;       /* true if var (x, y) = ..., false if let */
        } tuple_destructure;
        struct {
            Token var;             /* Single loop variable (for arrays/sets) */
            Token var2;            /* Second variable for dict k,v destructuring */
            bool is_destructured;  /* true for (k,v) form */
            ASTNode* iterable;     /* The collection expression */
            ASTNode* body;         /* Loop body block */
        } loop_each;
        struct {
            Token* names;       /* Array of identifier tokens (imported names) */
            int name_count;     /* Number of imported names */
            Token path;         /* String literal token with module path */
        } retrieve;
    };
};

/* ---------- AST debug printer ---------- */

/* Print AST in S-expression format to a StringBuffer. */
void ast_print(ASTNode* node, StringBuffer* buf);

/* Convenience: print AST to a newly allocated string (caller frees). */
char* ast_to_string(ASTNode* node);

#endif /* PEPPER_AST_H */
