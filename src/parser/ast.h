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
    NODE_CONSTRUCTOR_EXPR, /* ok(v) / err(msg) / something(v) / nothing */
    NODE_SNAG_EXPR,        /* expr snag (postfix result propagation) */
    NODE_OR_ELSE,          /* maybe_expr or else default_expr */
    NODE_TERNARY,          /* then_expr sniff cond else else_expr */

    /* Statements */
    NODE_EXPRESSION_STMT,  /* expr at statement level */
    NODE_LET_DECL,         /* let x: type = expr */
    NODE_MUT_DECL,         /* mut x: type = expr */
    NODE_ASSIGN,           /* x = expr */
    NODE_BLOCK,            /* INDENT stmts DEDENT */

    /* Control flow */
    NODE_IF,               /* sniff/esniff/else */
    NODE_DIG,              /* dig/bone pattern matching */
    NODE_LOOP_RANGE,       /* loop i in expr..expr: */
    NODE_LOOP_WHILE,       /* loop while cond: */
    NODE_LOOP_EACH,        /* loop x in collection: / loop (k, v) in dict: */
    NODE_BREAK,            /* sit */
    NODE_CONTINUE,         /* stay */
    NODE_RETURN,           /* fetch expr */

    /* Definitions */
    NODE_FN_DEF,           /* fn name(params): return_type: body */
    NODE_BREED_DEF,        /* breed Name: body */
    NODE_ENUM_DEF,         /* enum Name: members with int values */
    NODE_PARAM,            /* name: type (in function params) */

    /* Types */
    NODE_TYPE_ANNOTATION,  /* type name with source location */

    /* Top-level */
    NODE_PROGRAM,          /* root: list of top-level statements */
    NODE_RETRIEVE,         /* retrieve name1, name2 from "module_path" */
} NodeType;

/* ---------- Pattern matching arm kinds ---------- */

typedef enum {
    BONE_VALUE,        /* bone 1: or bone 1, 2, 3: */
    BONE_TYPE,         /* bone is Point: or bone is Point as p: */
    BONE_BINDING,      /* bone n: or bone n when cond: */
    BONE_WILDCARD,     /* bone _: */
    BONE_RESULT_OK,  /* bone ok(n): -- binding typed T (subject result[T]) */
    BONE_RESULT_ERR,   /* bone err(msg): -- binding typed str */
    BONE_MAYBE_SOMETHING, /* bone something(v): -- binding typed T (subject maybe[T]) */
    BONE_MAYBE_NOTHING,   /* bone nothing: -- no binding */
} BonePatternKind;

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
        struct {
            ASTNode* callee;
            ASTNode** args;
            int arg_count;
            Token* arg_names;
            /* Filled by the checker for breed calls so default arguments are
             * resolved against the receiver's breed, not an unrelated method
             * with the same name. */
            Token resolved_method_owner;
        } call;
        struct { ASTNode* object; ASTNode* index; } index_expr;
        struct { ASTNode* object; Token name; } member;
        struct { ASTNode* expr; } grouping;
        /* ok(v)/err(msg)/something(v): variant_token is TOKEN_OK/ERR/SOMETHING,
         * payload is the argument. nothing: variant_token is TOKEN_NOTHING, payload NULL. */
        struct { TokenType variant_token; ASTNode* payload; } constructor_expr;
        struct { ASTNode* operand; } snag_expr;
        struct { ASTNode* maybe_expr; ASTNode* default_expr; } or_else;
        struct { ASTNode* then_expr; ASTNode* condition; ASTNode* else_expr; } ternary;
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
        struct {
            ASTNode* subject;              /* The expression after 'dig' */

            /* Bone arms (parallel arrays, bone_count elements each) */
            BonePatternKind* bone_kinds;   /* Pattern kind per arm */
            ASTNode*** bone_values;        /* For VALUE: array of literal nodes per arm (NULL for non-value) */
            int* bone_value_counts;        /* For VALUE: count of literals per arm (multi-value) */
            Token* bone_type_names;        /* For TYPE: type name token per arm */
            Token* bone_binding_names;     /* For TYPE (as) or BINDING: bound variable name token */
            ASTNode** bone_guards;         /* For BINDING: guard expression (NULL if none) */
            ASTNode** bone_bodies;         /* Block body per arm */
            int bone_count;                /* Number of bone arms (not counting else) */

            ASTNode* else_body;            /* Mandatory else block */
        } dig_stmt;
        struct { Token var; ASTNode* start; ASTNode* end; ASTNode* step;
                 Token label; ASTNode* body; } loop_range;
        struct { ASTNode* condition; Token label; ASTNode* body; } loop_while;
        struct { ASTNode* value; } return_stmt;
        struct {
            Token name; ASTNode** params; int param_count;
            ASTNode** defaults;    /* Parallel array: defaults[i] = literal ASTNode or NULL */
            int default_count;     /* Number of params that have defaults (trailing) */
            ASTNode* return_type; ASTNode* body;
            bool is_override;      /* true if 'override trick ...' in a breed */
            bool is_static;        /* true if 'static trick ...' in a breed */
        } fn_def;
        struct { Token name; Token parent_name; bool has_parent; ASTNode** members; int member_count; } breed_def;
        struct {
            Token name;            /* Enum type name */
            Token* member_names;   /* Member identifiers */
            int* member_values;    /* Resolved int value per member */
            int member_count;
        } enum_def;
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
        struct {
            ASTNode** elements;
            int element_count;
            TokenType element_type_hint; /* checker-resolved primitive type, or TOKEN_ERROR */
        } array_literal;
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
            Token label;           /* Optional loop label (zero length = none) */
            ASTNode* iterable;     /* The collection expression */
            ASTNode* body;         /* Loop body block */
        } loop_each;
        struct { Token label; } jump_label;  /* sit/stay optional loop label */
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
