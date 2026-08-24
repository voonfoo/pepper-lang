#include "parser/parser.h"
#include "diagnostic/diagnostic.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

/* Maximum nesting depth for recursive-descent parsing of expressions and type
 * annotations. Keeps pathological input (e.g. thousands of nested parentheses)
 * from overflowing the native call stack; emits a clean error instead. */
#define MAX_PARSE_DEPTH 512

/* ================================================================
 *  Forward declarations
 * ================================================================ */

/* Precedence levels (lowest to highest) */
typedef enum {
    PREC_NONE,
    PREC_OR,          /* or */
    PREC_PIPE,        /* |> (looser than everything but or/or else) */
    PREC_AND,         /* and */
    PREC_EQUALITY,    /* == != */
    PREC_COMPARISON,  /* < > <= >= */
    PREC_BIT_OR,      /* | */
    PREC_BIT_XOR,     /* ^ */
    PREC_BIT_AND,     /* & */
    PREC_SHIFT,       /* << >> */
    PREC_RANGE,       /* .. */
    PREC_TERM,        /* + - */
    PREC_FACTOR,      /* * / % */
    PREC_UNARY,       /* not - ~ */
    PREC_POW,         /* ** (right-assoc, tighter than unary) */
    PREC_CALL,        /* () [] . */
    PREC_PRIMARY
} Precedence;

/* Function pointer types for the parse rule table */
typedef ASTNode* (*PrefixFn)(Parser* p);
typedef ASTNode* (*InfixFn)(Parser* p, ASTNode* left);

typedef struct {
    PrefixFn prefix;
    InfixFn  infix;
    Precedence precedence;
} ParseRule;

/* Forward declarations for expression handlers */
static ASTNode* literal(Parser* p);
static ASTNode* variable(Parser* p);
static ASTNode* unary(Parser* p);
static ASTNode* grouping(Parser* p);
static ASTNode* array_lit(Parser* p);
static ASTNode* dict_or_set_lit(Parser* p);
static ASTNode* set_constructor(Parser* p);
static ASTNode* fstring(Parser* p);
static ASTNode* binary(Parser* p, ASTNode* left);
static ASTNode* pow_infix(Parser* p, ASTNode* left);
static ASTNode* call(Parser* p, ASTNode* left);
static ASTNode* index_expr(Parser* p, ASTNode* left);
static ASTNode* member(Parser* p, ASTNode* left);
static ASTNode* constructor_expr(Parser* p);   /* ok()/err()/something() */
static ASTNode* nothing_literal(Parser* p);    /* nothing */
static ASTNode* snag_postfix(Parser* p, ASTNode* left);
static ASTNode* or_infix(Parser* p, ASTNode* left);  /* `or` and `or else` */
static ASTNode* pipe_infix(Parser* p, ASTNode* left); /* `|>` */
static ASTNode* lambda_expr(Parser* p);              /* fn(params): T => expr */
static ASTNode* ternary_infix(Parser* p, ASTNode* left); /* a sniff cond else b */
static bool check_identifier(Parser* p, const char* text);

static ParseRule* get_rule(TokenType type);
static ASTNode* parse_expression(Parser* p, Precedence min_prec);
static ASTNode* expression(Parser* p);

/* Forward declarations for statement parsers */
static ASTNode* parse_declaration(Parser* p);
static ASTNode* parse_enum_def(Parser* p);
static ASTNode* parse_block(Parser* p);
static ASTNode* parse_dig(Parser* p);
static void synchronize(Parser* p);

/* ================================================================
 *  AST node creation
 * ================================================================ */

static ASTNode* make_node(Parser* p, NodeType type) {
    ASTNode* node = arena_new(p->arena, ASTNode, 1);
    node->type = type;
    node->line = p->previous.line;
    node->column = p->previous.column;
    return node;
}

/* ================================================================
 *  Parser helpers (advance / consume / check / match)
 * ================================================================ */

static void error_at(Parser* p, Token* token, const char* message) {
    if (p->panic_mode) return;  /* Suppress cascading errors */
    p->panic_mode = true;
    p->had_error = true;
    p->error_count++;

    if (p->error_count > 10) return;

    ParseError err;
    err.message = message;
    err.line = token->line;
    err.column = token->column;
    ARRAY_PUSH(p->errors, ParseError, err);
}

static void error_at_current(Parser* p, const char* message) {
    error_at(p, &p->current, message);
}

static void advance(Parser* p) {
    p->previous = p->current;
    if (p->has_pushed) {
        p->current = p->pushed;
        p->has_pushed = false;
        return;
    }
    for (;;) {
        p->current = next_token(p->lexer);
        if (p->current.type != TOKEN_ERROR) break;
        error_at_current(p, p->current.start);
    }
}

/* One-token lookahead without consuming. */
static Token peek_token(Parser* p) {
    if (!p->has_pushed) {
        for (;;) {
            p->pushed = next_token(p->lexer);
            if (p->pushed.type != TOKEN_ERROR) break;
            error_at_current(p, p->pushed.start);
        }
        p->has_pushed = true;
    }
    return p->pushed;
}

/* True when the token after the current one is '.'. */
static bool peek_is_dot(Parser* p) {
    return peek_token(p).type == TOKEN_DOT;
}

static void consume(Parser* p, TokenType type, const char* message) {
    if (p->current.type == type) {
        advance(p);
        return;
    }
    error_at_current(p, message);
}

static bool check(Parser* p, TokenType type) {
    return p->current.type == type;
}

static bool match(Parser* p, TokenType type) {
    if (!check(p, type)) return false;
    advance(p);
    return true;
}

/* ================================================================
 *  NEWLINE handling helpers
 * ================================================================ */

/* Consume a NEWLINE token at end of statement. */
static void consume_newline(Parser* p) {
    if (check(p, TOKEN_NEWLINE)) {
        advance(p);
        return;
    }
    /* At EOF or DEDENT, don't require newline */
    if (check(p, TOKEN_EOF) || check(p, TOKEN_DEDENT)) return;
    error_at_current(p, "expected newline after statement");
}

/* Skip any pending NEWLINE tokens (used between statements in blocks). */
static void skip_newlines(Parser* p) {
    while (check(p, TOKEN_NEWLINE)) {
        advance(p);
    }
}

/* ================================================================
 *  Type annotation parsing
 * ================================================================ */

static ASTNode* parse_type_annotation_inner(Parser* p);

static ASTNode* parse_type_annotation(Parser* p) {
    if (++p->depth > MAX_PARSE_DEPTH) {
        error_at_current(p, "type annotation nests too deeply.");
        p->depth--;
        return NULL;
    }
    ASTNode* t = parse_type_annotation_inner(p);
    p->depth--;
    return t;
}

static ASTNode* parse_type_annotation_inner(Parser* p) {
    /* Tuple type: (T1, T2, ...) */
    if (check(p, TOKEN_LEFT_PAREN)) {
        advance(p);
        Token paren = p->previous;
        int line = paren.line;
        int col = paren.column;

        /* Parse first element type */
        ASTNode* first_type = parse_type_annotation(p);

        /* Must have comma for tuple type (distinguishes from grouping) */
        if (!match(p, TOKEN_COMMA)) {
            error_at_current(p, "expected ',' in tuple type annotation -- single types don't need parentheses");
            return first_type;  /* Return what we have for error recovery */
        }

        DynArray elem_types;
        ARRAY_INIT(elem_types, ASTNode*);
        ARRAY_PUSH(elem_types, ASTNode*, first_type);

        /* Check for single-element tuple type: (int,) */
        if (!check(p, TOKEN_RIGHT_PAREN)) {
            do {
                ASTNode* t = parse_type_annotation(p);
                ARRAY_PUSH(elem_types, ASTNode*, t);
            } while (match(p, TOKEN_COMMA) && !check(p, TOKEN_RIGHT_PAREN));
        }

        consume(p, TOKEN_RIGHT_PAREN, "expected ')' after tuple type");

        int param_count = elem_types.count;
        ASTNode** arena_params = arena_new(p->arena, ASTNode*, param_count);
        for (int i = 0; i < param_count; i++) {
            arena_params[i] = ARRAY_GET(elem_types, ASTNode*, i);
        }
        ARRAY_FREE(elem_types);

        /* Use TOKEN_LEFT_PAREN as the name token to signal "tuple type".
         * Store element types in fn_param_types/fn_param_count (reuse fields). */
        ASTNode* node = make_node(p, NODE_TYPE_ANNOTATION);
        node->line = line;
        node->column = col;
        node->type_ann.name = paren;
        node->type_ann.inner_type = NULL;
        node->type_ann.fn_param_types = arena_params;
        node->type_ann.fn_param_count = param_count;
        node->type_ann.fn_return_type = NULL;
        return node;
    }

    /* Dict type: dict[K, V] */
    if (check(p, TOKEN_DICT_TYPE)) {
        advance(p);
        Token dict_tok = p->previous;
        int line = dict_tok.line;
        int col = dict_tok.column;

        consume(p, TOKEN_LEFT_BRACKET, "expected '[' after 'dict'");
        ASTNode* key_type = parse_type_annotation(p);
        consume(p, TOKEN_COMMA, "expected ',' between dict key and value types");
        ASTNode* val_type = parse_type_annotation(p);
        consume(p, TOKEN_RIGHT_BRACKET, "expected ']' after dict value type");

        ASTNode* node = make_node(p, NODE_TYPE_ANNOTATION);
        node->line = line;
        node->column = col;
        node->type_ann.name = dict_tok;
        node->type_ann.inner_type = key_type;         /* Key type */
        node->type_ann.fn_param_types = arena_new(p->arena, ASTNode*, 1);
        node->type_ann.fn_param_types[0] = val_type;  /* Value type */
        node->type_ann.fn_param_count = 1;             /* Signal: has value type */
        node->type_ann.fn_return_type = NULL;
        return node;
    }

    /* Set type: set[T] */
    if (check(p, TOKEN_SET_TYPE)) {
        advance(p);
        Token set_tok = p->previous;
        int line = set_tok.line;
        int col = set_tok.column;

        consume(p, TOKEN_LEFT_BRACKET, "expected '[' after 'set'");
        ASTNode* elem_type = parse_type_annotation(p);
        consume(p, TOKEN_RIGHT_BRACKET, "expected ']' after set element type");

        ASTNode* node = make_node(p, NODE_TYPE_ANNOTATION);
        node->line = line;
        node->column = col;
        node->type_ann.name = set_tok;
        node->type_ann.inner_type = elem_type;      /* Element type */
        node->type_ann.fn_param_types = NULL;
        node->type_ann.fn_param_count = 0;
        node->type_ann.fn_return_type = NULL;
        return node;
    }

    /* Contextual result[T] / maybe[T] types. `result` and `maybe` are NOT
     * reserved words (to avoid colliding with existing identifiers), so they are
     * recognized as type constructors only here, when an identifier with that
     * lexeme is immediately followed by '['. Otherwise `result`/`maybe` is a
     * plain type-name identifier (e.g. a breed). */
    if (check_identifier(p, "result") || check_identifier(p, "maybe")) {
        advance(p);  /* consume the result/maybe identifier */
        Token kw = p->previous;
        ASTNode* node = make_node(p, NODE_TYPE_ANNOTATION);
        node->type_ann.name = kw;
        node->type_ann.fn_param_types = NULL;
        node->type_ann.fn_param_count = 0;
        node->type_ann.fn_return_type = NULL;
        if (check(p, TOKEN_LEFT_BRACKET)) {
            advance(p);  /* consume '[' */
            node->type_ann.inner_type = parse_type_annotation(p);
            consume(p, TOKEN_RIGHT_BRACKET,
                    "expected ']' after result/maybe inner type.");
        } else {
            /* Bare identifier used as a type name (not result[T]/maybe[T]). */
            node->type_ann.inner_type = NULL;
        }
        return node;
    }

    /* Expect a type keyword or identifier */
    if (check(p, TOKEN_INT_TYPE) || check(p, TOKEN_FLOAT_TYPE) ||
        check(p, TOKEN_STR_TYPE) || check(p, TOKEN_BOOL_TYPE) ||
        check(p, TOKEN_MATRIX_TYPE) || check(p, TOKEN_IDENTIFIER)) {
        advance(p);
        ASTNode* node = make_node(p, NODE_TYPE_ANNOTATION);
        node->type_ann.name = p->previous;
        node->type_ann.inner_type = NULL;
        node->type_ann.fn_param_types = NULL;
        node->type_ann.fn_param_count = 0;
        node->type_ann.fn_return_type = NULL;
        return node;
    }

    /* Array type: [type] */
    if (check(p, TOKEN_LEFT_BRACKET)) {
        advance(p);
        Token bracket = p->previous;
        int line = bracket.line;
        int col = bracket.column;

        /* Parse inner type */
        ASTNode* inner = parse_type_annotation(p);
        consume(p, TOKEN_RIGHT_BRACKET, "expected ']' after array type");

        /* Create a type annotation with TOKEN_LEFT_BRACKET as name type
         * to signal "array type". The inner_type node carries the element type. */
        ASTNode* node = arena_new(p->arena, ASTNode, 1);
        node->type = NODE_TYPE_ANNOTATION;
        node->line = line;
        node->column = col;
        node->type_ann.name = bracket;
        node->type_ann.inner_type = inner;
        node->type_ann.fn_param_types = NULL;
        node->type_ann.fn_param_count = 0;
        node->type_ann.fn_return_type = NULL;
        return node;
    }

    /* Function type: fn(T1, T2): R */
    if (check(p, TOKEN_FN)) {
        advance(p);
        Token fn_tok = p->previous;
        int line = fn_tok.line;
        int col = fn_tok.column;

        consume(p, TOKEN_LEFT_PAREN, "expected '(' after 'fn' in type annotation");

        /* Parse comma-separated parameter types */
        DynArray param_types;
        ARRAY_INIT(param_types, ASTNode*);

        if (!check(p, TOKEN_RIGHT_PAREN)) {
            do {
                ASTNode* ptype = parse_type_annotation(p);
                ARRAY_PUSH(param_types, ASTNode*, ptype);
            } while (match(p, TOKEN_COMMA));
        }

        consume(p, TOKEN_RIGHT_PAREN, "expected ')' after function type parameters");

        /* Optional return type: ': T' */
        ASTNode* ret_type = NULL;
        if (match(p, TOKEN_COLON)) {
            ret_type = parse_type_annotation(p);
        }

        /* Copy params to arena */
        int param_count = param_types.count;
        ASTNode** arena_params = NULL;
        if (param_count > 0) {
            arena_params = arena_new(p->arena, ASTNode*, param_count);
            for (int i = 0; i < param_count; i++) {
                arena_params[i] = ARRAY_GET(param_types, ASTNode*, i);
            }
        }
        ARRAY_FREE(param_types);

        ASTNode* node = arena_new(p->arena, ASTNode, 1);
        node->type = NODE_TYPE_ANNOTATION;
        node->line = line;
        node->column = col;
        node->type_ann.name = fn_tok;
        node->type_ann.inner_type = NULL;
        node->type_ann.fn_param_types = arena_params;
        node->type_ann.fn_param_count = param_count;
        node->type_ann.fn_return_type = ret_type;
        return node;
    }

    error_at_current(p, "expected type name");
    return NULL;
}

/* ================================================================
 *  Prefix handlers
 * ================================================================ */

static ASTNode* literal(Parser* p) {
    ASTNode* node = make_node(p, NODE_LITERAL);
    node->literal.value = p->previous;
    return node;
}

static ASTNode* variable(Parser* p) {
    ASTNode* node = make_node(p, NODE_IDENTIFIER);
    node->identifier.name = p->previous;
    return node;
}

static ASTNode* unary(Parser* p) {
    TokenType op = p->previous.type;
    int line = p->previous.line;
    int col = p->previous.column;

    ASTNode* operand = parse_expression(p, PREC_UNARY);

    ASTNode* node = arena_new(p->arena, ASTNode, 1);
    node->type = NODE_UNARY;
    node->line = line;
    node->column = col;
    node->unary.op = op;
    node->unary.operand = operand;
    return node;
}

static ASTNode* grouping(Parser* p) {
    int line = p->previous.line;
    int col = p->previous.column;

    ASTNode* expr = expression(p);

    if (match(p, TOKEN_COMMA)) {
        /* This is a tuple literal */
        DynArray elements;
        ARRAY_INIT(elements, ASTNode*);
        ARRAY_PUSH(elements, ASTNode*, expr);

        /* Check for single-element tuple: (42,) */
        if (!check(p, TOKEN_RIGHT_PAREN)) {
            do {
                ASTNode* elem = expression(p);
                ARRAY_PUSH(elements, ASTNode*, elem);
            } while (match(p, TOKEN_COMMA) && !check(p, TOKEN_RIGHT_PAREN));
        }
        consume(p, TOKEN_RIGHT_PAREN, "expected ')' after tuple elements");

        int count = elements.count;
        ASTNode** arena_elems = arena_new(p->arena, ASTNode*, count);
        for (int i = 0; i < count; i++) {
            arena_elems[i] = ARRAY_GET(elements, ASTNode*, i);
        }
        ARRAY_FREE(elements);

        ASTNode* node = make_node(p, NODE_TUPLE_LITERAL);
        node->line = line;
        node->column = col;
        node->tuple_literal.elements = arena_elems;
        node->tuple_literal.element_count = count;
        return node;
    }

    /* No comma -- standard grouping */
    consume(p, TOKEN_RIGHT_PAREN, "expected ')' after expression");

    ASTNode* node = arena_new(p->arena, ASTNode, 1);
    node->type = NODE_GROUPING;
    node->line = line;
    node->column = col;
    node->grouping.expr = expr;
    return node;
}

static ASTNode* array_lit(Parser* p) {
    int line = p->previous.line;
    int col = p->previous.column;

    DynArray elements;
    ARRAY_INIT(elements, ASTNode*);

    if (!check(p, TOKEN_RIGHT_BRACKET)) {
        do {
            ASTNode* elem = expression(p);
            ARRAY_PUSH(elements, ASTNode*, elem);
        } while (match(p, TOKEN_COMMA));
    }

    consume(p, TOKEN_RIGHT_BRACKET, "expected ']' after array elements");

    int count = elements.count;
    ASTNode** arena_elems = NULL;
    if (count > 0) {
        arena_elems = arena_new(p->arena, ASTNode*, count);
        for (int i = 0; i < count; i++) {
            arena_elems[i] = ARRAY_GET(elements, ASTNode*, i);
        }
    }
    ARRAY_FREE(elements);

    ASTNode* node = arena_new(p->arena, ASTNode, 1);
    node->type = NODE_ARRAY_LITERAL;
    node->line = line;
    node->column = col;
    node->array_literal.elements = arena_elems;
    node->array_literal.element_count = count;
    node->array_literal.element_type_hint = TOKEN_ERROR;
    return node;
}

/* ================================================================
 *  Dict / set literal parsing
 * ================================================================ */

static ASTNode* dict_or_set_lit(Parser* p) {
    /* TOKEN_LEFT_BRACE already consumed */
    int line = p->previous.line;
    int col = p->previous.column;

    /* Empty braces: {} = empty dict */
    if (match(p, TOKEN_RIGHT_BRACE)) {
        ASTNode* node = make_node(p, NODE_DICT_LITERAL);
        node->line = line;
        node->column = col;
        node->dict_literal.keys = NULL;
        node->dict_literal.values = NULL;
        node->dict_literal.count = 0;
        return node;
    }

    /* Parse first element to disambiguate */
    ASTNode* first_expr = expression(p);

    if (match(p, TOKEN_COLON)) {
        /* Dict literal: {key: value, ...} */
        ASTNode* first_value = expression(p);

        DynArray keys;
        DynArray values;
        ARRAY_INIT(keys, ASTNode*);
        ARRAY_INIT(values, ASTNode*);
        ARRAY_PUSH(keys, ASTNode*, first_expr);
        ARRAY_PUSH(values, ASTNode*, first_value);

        while (match(p, TOKEN_COMMA)) {
            if (check(p, TOKEN_RIGHT_BRACE)) break; /* trailing comma */
            ASTNode* key = expression(p);
            consume(p, TOKEN_COLON, "expected ':' after dict key");
            ASTNode* val = expression(p);
            ARRAY_PUSH(keys, ASTNode*, key);
            ARRAY_PUSH(values, ASTNode*, val);
        }
        consume(p, TOKEN_RIGHT_BRACE, "expected '}' after dict literal");

        int count = keys.count;
        ASTNode** arena_keys = arena_new(p->arena, ASTNode*, count);
        ASTNode** arena_values = arena_new(p->arena, ASTNode*, count);
        for (int i = 0; i < count; i++) {
            arena_keys[i] = ARRAY_GET(keys, ASTNode*, i);
            arena_values[i] = ARRAY_GET(values, ASTNode*, i);
        }
        ARRAY_FREE(keys);
        ARRAY_FREE(values);

        ASTNode* node = make_node(p, NODE_DICT_LITERAL);
        node->line = line;
        node->column = col;
        node->dict_literal.keys = arena_keys;
        node->dict_literal.values = arena_values;
        node->dict_literal.count = count;
        return node;
    }

    /* Set literal: {value, ...} */
    DynArray elements;
    ARRAY_INIT(elements, ASTNode*);
    ARRAY_PUSH(elements, ASTNode*, first_expr);

    while (match(p, TOKEN_COMMA)) {
        if (check(p, TOKEN_RIGHT_BRACE)) break; /* trailing comma */
        ASTNode* elem = expression(p);
        ARRAY_PUSH(elements, ASTNode*, elem);
    }
    consume(p, TOKEN_RIGHT_BRACE, "expected '}' after set literal");

    int elem_count = elements.count;
    ASTNode** arena_elems = arena_new(p->arena, ASTNode*, elem_count);
    for (int i = 0; i < elem_count; i++) {
        arena_elems[i] = ARRAY_GET(elements, ASTNode*, i);
    }
    ARRAY_FREE(elements);

    ASTNode* node = make_node(p, NODE_SET_LITERAL);
    node->line = line;
    node->column = col;
    node->set_literal.elements = arena_elems;
    node->set_literal.element_count = elem_count;
    node->set_literal.type_ann = NULL;
    return node;
}

static ASTNode* set_constructor(Parser* p) {
    /* TOKEN_SET_TYPE already consumed -- expect [T]() */
    Token set_tok = p->previous;
    int line = set_tok.line;
    int col = set_tok.column;

    consume(p, TOKEN_LEFT_BRACKET, "expected '[' after 'set' in constructor");
    ASTNode* elem_type = parse_type_annotation(p);
    consume(p, TOKEN_RIGHT_BRACKET, "expected ']' after set type parameter");
    consume(p, TOKEN_LEFT_PAREN, "expected '(' after 'set[T]'");
    consume(p, TOKEN_RIGHT_PAREN, "expected ')' after 'set[T]('");

    /* Build type annotation node for the set type */
    ASTNode* type_ann = make_node(p, NODE_TYPE_ANNOTATION);
    type_ann->line = line;
    type_ann->column = col;
    type_ann->type_ann.name = set_tok;
    type_ann->type_ann.inner_type = elem_type;
    type_ann->type_ann.fn_param_types = NULL;
    type_ann->type_ann.fn_param_count = 0;
    type_ann->type_ann.fn_return_type = NULL;

    ASTNode* node = make_node(p, NODE_SET_LITERAL);
    node->line = line;
    node->column = col;
    node->set_literal.elements = NULL;
    node->set_literal.element_count = 0;
    node->set_literal.type_ann = type_ann;
    return node;
}

/* ================================================================
 *  F-string parsing
 * ================================================================ */

static ASTNode* fstring(Parser* p) {
    int line = p->previous.line;
    int col = p->previous.column;
    Token fstr_token = p->previous;

    /* Token content is f"..." -- skip the f" prefix and trailing " */
    const char* content = fstr_token.start + 2; /* skip f" */
    int content_len = fstr_token.length - 3;    /* skip f" and trailing " */

    if (content_len < 0) content_len = 0;

    DynArray parts;
    ARRAY_INIT(parts, ASTNode*);

    int i = 0;
    while (i < content_len) {
        /* Check for interpolation */
        if (content[i] == '{') {
            /* Handle escaped brace {{ */
            if (i + 1 < content_len && content[i + 1] == '{') {
                /* Literal { -- create a string literal part for it */
                ASTNode* lit = arena_new(p->arena, ASTNode, 1);
                lit->type = NODE_LITERAL;
                lit->line = line;
                lit->column = col;
                lit->literal.value.type = TOKEN_STRING;
                lit->literal.value.start = content + i;
                lit->literal.value.length = 1;
                lit->literal.value.line = line;
                lit->literal.value.column = col;
                ARRAY_PUSH(parts, ASTNode*, lit);
                i += 2;
                continue;
            }

            /* Find matching } */
            int brace_depth = 1;
            int start = i + 1;
            int end = start;
            while (end < content_len && brace_depth > 0) {
                if (content[end] == '{') brace_depth++;
                else if (content[end] == '}') brace_depth--;
                if (brace_depth > 0) end++;
            }

            /* Parse the expression between { and } */
            int expr_len = end - start;
            if (expr_len <= 0) {
                error_at(p, &fstr_token, "empty f-string interpolation '{}' has no expression.");
            } else {
                /* Create an arena-allocated source string for the expression.
                 * Tokens in the sub-parser's AST will reference this memory,
                 * so it must live as long as the arena (not be freed early). */
                char* expr_src = arena_alloc(p->arena, (size_t)(expr_len + 1), 1);
                memcpy(expr_src, content + start, (size_t)expr_len);
                expr_src[expr_len] = '\0';

                /* Create a sub-lexer and sub-parser for the expression */
                Lexer sub_lexer;
                init_lexer(&sub_lexer, expr_src);

                Parser sub_parser;
                memset(&sub_parser, 0, sizeof(Parser));
                sub_parser.lexer = &sub_lexer;
                sub_parser.arena = p->arena;
                ARRAY_INIT(sub_parser.errors, ParseError);

                advance(&sub_parser);
                ASTNode* expr_node = expression(&sub_parser);

                /* Skip any trailing newline/dedent the sub-lexer appended. */
                while (sub_parser.current.type == TOKEN_NEWLINE ||
                       sub_parser.current.type == TOKEN_DEDENT) {
                    advance(&sub_parser);
                }

                /* Propagate sub-parse failures instead of silently dropping the
                 * interpolation, and reject leftover tokens like {1 2}. */
                if (sub_parser.had_error || expr_node == NULL) {
                    error_at(p, &fstr_token, "invalid expression inside f-string interpolation.");
                } else if (sub_parser.current.type != TOKEN_EOF) {
                    error_at(p, &fstr_token, "unexpected extra tokens inside f-string interpolation.");
                } else {
                    ARRAY_PUSH(parts, ASTNode*, expr_node);
                }

                ARRAY_FREE(sub_parser.errors);
                /* expr_src is arena-allocated; freed when arena is destroyed */
            }

            i = end + 1; /* skip past } */
            continue;
        }

        /* Literal text segment -- collect until { or end */
        int seg_start = i;
        while (i < content_len && content[i] != '{') {
            /* Handle escaped }} */
            if (content[i] == '}' && i + 1 < content_len && content[i + 1] == '}') {
                i += 2;
                continue;
            }
            i++;
        }

        int raw_len = i - seg_start;
        if (raw_len > 0) {
            /* Copy the segment into an arena buffer, collapsing '}}' -> '}'
             * (symmetric with the '{{' handling above). The compiler later
             * runs backslash-escape processing over this text. */
            char* seg = arena_alloc(p->arena, (size_t)raw_len + 1, 1);
            int sl = 0;
            for (int k = seg_start; k < i; ) {
                if (content[k] == '}' && k + 1 < i && content[k + 1] == '}') {
                    seg[sl++] = '}';
                    k += 2;
                } else {
                    seg[sl++] = content[k];
                    k++;
                }
            }
            seg[sl] = '\0';
            ASTNode* lit = arena_new(p->arena, ASTNode, 1);
            lit->type = NODE_LITERAL;
            lit->line = line;
            lit->column = col;
            lit->literal.value.type = TOKEN_STRING;
            lit->literal.value.start = seg;
            lit->literal.value.length = sl;
            lit->literal.value.line = line;
            lit->literal.value.column = col;
            ARRAY_PUSH(parts, ASTNode*, lit);
        }
    }

    /* Copy parts to arena */
    int part_count = parts.count;
    ASTNode** arena_parts = NULL;
    if (part_count > 0) {
        arena_parts = arena_new(p->arena, ASTNode*, part_count);
        for (int j = 0; j < part_count; j++) {
            arena_parts[j] = ARRAY_GET(parts, ASTNode*, j);
        }
    }
    ARRAY_FREE(parts);

    ASTNode* node = arena_new(p->arena, ASTNode, 1);
    node->type = NODE_FSTRING;
    node->line = line;
    node->column = col;
    node->fstring.parts = arena_parts;
    node->fstring.part_count = part_count;
    return node;
}

/* ================================================================
 *  Infix handlers
 * ================================================================ */

static ASTNode* binary(Parser* p, ASTNode* left) {
    TokenType op = p->previous.type;
    ParseRule* rule = get_rule(op);
    /* +1 for left-associativity */
    ASTNode* right = parse_expression(p, (Precedence)(rule->precedence + 1));

    ASTNode* node = make_node(p, NODE_BINARY);
    node->binary.op = op;
    node->binary.left = left;
    node->binary.right = right;
    return node;
}

/* Infix rule for `**`: right-associative (2**3**2 == 2**(3**2)). Same-precedence
 * recursion gives right associativity; the level sits above UNARY so -x**y
 * parses as -(x**y). */
static ASTNode* pow_infix(Parser* p, ASTNode* left) {
    ASTNode* right = parse_expression(p, PREC_POW);
    ASTNode* node = make_node(p, NODE_BINARY);
    node->binary.op = TOKEN_POW;
    node->binary.left = left;
    node->binary.right = right;
    return node;
}

/* Infix rule for `or`. Detects the two-token `or else` sequence (a quick maybe
 * unwrap) and emits NODE_OR_ELSE; otherwise falls back to a plain logical-or
 * NODE_BINARY. No new keyword is needed -- `else` is matched by token type. */
static ASTNode* or_infix(Parser* p, ASTNode* left) {
    if (p->current.type == TOKEN_ELSE) {
        advance(p);  /* consume 'else' */
        ASTNode* node = make_node(p, NODE_OR_ELSE);
        /* RHS binds like or's right operand (left-associative). */
        ASTNode* default_expr = parse_expression(p, (Precedence)(PREC_OR + 1));
        node->or_else.maybe_expr = left;
        node->or_else.default_expr = default_expr;
        return node;
    }
    ASTNode* right = parse_expression(p, (Precedence)(PREC_OR + 1));
    ASTNode* node = make_node(p, NODE_BINARY);
    node->binary.op = TOKEN_OR;
    node->binary.left = left;
    node->binary.right = right;
    return node;
}

/* Prefix rule for ok(v) / err(msg) / something(v). The constructor keyword is
 * in p->previous; parse a parenthesized payload expression. */
static ASTNode* constructor_expr(Parser* p) {
    TokenType variant = p->previous.type;
    ASTNode* node = make_node(p, NODE_CONSTRUCTOR_EXPR);
    consume(p, TOKEN_LEFT_PAREN, "expected '(' after constructor.");
    ASTNode* payload = expression(p);
    consume(p, TOKEN_RIGHT_PAREN, "expected ')' after constructor argument.");
    node->constructor_expr.variant_token = variant;
    node->constructor_expr.payload = payload;
    return node;
}

/* Prefix rule for the bare `nothing` literal (an absent maybe). */
static ASTNode* nothing_literal(Parser* p) {
    ASTNode* node = make_node(p, NODE_CONSTRUCTOR_EXPR);
    node->constructor_expr.variant_token = TOKEN_NOTHING;
    node->constructor_expr.payload = NULL;
    return node;
}

/* Postfix rule for `expr snag` (propagate an err result). The snag token is in
 * p->previous; no right operand is consumed. */
static ASTNode* snag_postfix(Parser* p, ASTNode* left) {
    ASTNode* node = make_node(p, NODE_SNAG_EXPR);
    node->snag_expr.operand = left;
    return node;
}

/* Thread `value` into `target` as the FIRST positional argument of the call it
 * denotes, returning the rewritten node (or NULL on a bad target, after
 * reporting an error):
 *   f            -> f(value)
 *   f(a, b)      -> f(value, a, b)
 *   obj.m        -> obj.m(value)            (obj stays the receiver)
 *   obj.m(a)     -> obj.m(value, a)
 *   target snag  -> (threaded target) snag  (snag stays outermost)
 * Recursing under a NODE_SNAG_EXPR lets `x |> read_file_result snag` mean
 * `read_file_result(x) snag`, since snag binds tightly to the bare name. */
static ASTNode* pipe_thread(Parser* p, ASTNode* target, ASTNode* value) {
    if (target == NULL) return NULL;

    if (target->type == NODE_SNAG_EXPR) {
        target->snag_expr.operand = pipe_thread(p, target->snag_expr.operand, value);
        return target->snag_expr.operand == NULL ? NULL : target;
    }

    if (target->type == NODE_CALL) {
        int old = target->call.arg_count;
        ASTNode** new_args = arena_new(p->arena, ASTNode*, old + 1);
        new_args[0] = value;
        for (int i = 0; i < old; i++) new_args[i + 1] = target->call.args[i];
        target->call.args = new_args;
        /* Keep args[i] <-> arg_names[i] aligned: the threaded value is a
         * positional argument (a null-start name token) in slot 0. */
        if (target->call.arg_names != NULL) {
            Token* new_names = arena_new(p->arena, Token, old + 1);
            memset(&new_names[0], 0, sizeof(Token));
            for (int i = 0; i < old; i++) new_names[i + 1] = target->call.arg_names[i];
            target->call.arg_names = new_names;
        }
        target->call.arg_count = old + 1;
        return target;
    }

    if (target->type == NODE_IDENTIFIER || target->type == NODE_MEMBER) {
        ASTNode* call_node = arena_new(p->arena, ASTNode, 1);
        call_node->type = NODE_CALL;
        call_node->line = target->line;
        call_node->column = target->column;
        ASTNode** args = arena_new(p->arena, ASTNode*, 1);
        args[0] = value;
        call_node->call.callee = target;
        call_node->call.args = args;
        call_node->call.arg_count = 1;
        call_node->call.arg_names = NULL;
        return call_node;
    }

    error_at(p, &p->previous, "the right side of '|>' must be a function call or a name.");
    return NULL;
}

/* Infix rule for the pipe operator `|>`. Desugars `left |> rhs` into a plain
 * NODE_CALL by threading `left` in as the first positional argument, so the
 * checker, compiler, and VM treat it as an ordinary call (full arity/named-arg/
 * method-dispatch correctness for free). The RHS is parsed at PREC_CALL so it
 * binds just the immediate call/name chain (incl. a trailing snag); trailing
 * binary operators apply to the pipe result. Left-associative:
 * `a |> f |> g` -> `g(f(a))`. */
static ASTNode* pipe_infix(Parser* p, ASTNode* left) {
    ASTNode* rhs = parse_expression(p, PREC_CALL);
    if (rhs == NULL) return left;  /* parse error already reported */
    ASTNode* threaded = pipe_thread(p, rhs, left);
    return threaded == NULL ? left : threaded;
}

static ASTNode* call(Parser* p, ASTNode* left) {
    int line = p->previous.line;
    int col = p->previous.column;

    DynArray args;
    ARRAY_INIT(args, ASTNode*);

    DynArray names;
    ARRAY_INIT(names, Token);
    bool has_named_args = false;

    if (!check(p, TOKEN_RIGHT_PAREN)) {
        do {
            /* Check for named argument: identifier ':' expr */
            if (check(p, TOKEN_IDENTIFIER) || check(p, TOKEN_PAW)) {
                /* Peek: if next-next is ':', this is a named arg.
                 * We need to be careful: parse the identifier, then check for ':'.
                 * But if it's not followed by ':', we need to use it as an expression. */
                /* Try: advance to get the identifier, then check for colon */
                advance(p);
                Token name_tok = p->previous;

                if (check(p, TOKEN_COLON)) {
                    /* Named argument */
                    advance(p); /* consume ':' */
                    has_named_args = true;
                    ARRAY_PUSH(names, Token, name_tok);
                    ASTNode* arg = expression(p);
                    ARRAY_PUSH(args, ASTNode*, arg);
                    continue;
                } else {
                    /* Not a named argument -- backtrack.
                     * We already advanced past the identifier. The identifier is now
                     * in p->previous. We need to produce a variable node for it and
                     * continue parsing as an expression. */
                    /* Build the identifier node from p->previous and parse rest of expression. */
                    ASTNode* id_node = make_node(p, NODE_IDENTIFIER);
                    id_node->identifier.name = name_tok;

                    /* Continue parsing infix if applicable */
                    while (PREC_OR <= get_rule(p->current.type)->precedence) {
                        advance(p);
                        InfixFn infix_rule = get_rule(p->previous.type)->infix;
                        id_node = infix_rule(p, id_node);
                    }

                    Token empty_name;
                    memset(&empty_name, 0, sizeof(Token));
                    ARRAY_PUSH(names, Token, empty_name);
                    ARRAY_PUSH(args, ASTNode*, id_node);
                    continue;
                }
            }

            Token empty_name;
            memset(&empty_name, 0, sizeof(Token));
            ARRAY_PUSH(names, Token, empty_name);
            ASTNode* arg = expression(p);
            ARRAY_PUSH(args, ASTNode*, arg);
        } while (match(p, TOKEN_COMMA));
    }

    consume(p, TOKEN_RIGHT_PAREN, "expected ')' after arguments");

    int count = args.count;
    ASTNode** arena_args = NULL;
    Token* arena_names = NULL;
    if (count > 0) {
        arena_args = arena_new(p->arena, ASTNode*, count);
        for (int i = 0; i < count; i++) {
            arena_args[i] = ARRAY_GET(args, ASTNode*, i);
        }
        if (has_named_args) {
            arena_names = arena_new(p->arena, Token, count);
            for (int i = 0; i < count; i++) {
                arena_names[i] = ARRAY_GET(names, Token, i);
            }
        }
    }
    ARRAY_FREE(args);
    ARRAY_FREE(names);

    ASTNode* node = arena_new(p->arena, ASTNode, 1);
    node->type = NODE_CALL;
    node->line = line;
    node->column = col;
    node->call.callee = left;
    node->call.args = arena_args;
    node->call.arg_count = count;
    node->call.arg_names = arena_names;
    return node;
}

static ASTNode* index_expr(Parser* p, ASTNode* left) {
    int line = p->previous.line;
    int col = p->previous.column;

    ASTNode* idx = expression(p);
    consume(p, TOKEN_RIGHT_BRACKET, "expected ']' after index");

    ASTNode* node = arena_new(p->arena, ASTNode, 1);
    node->type = NODE_INDEX;
    node->line = line;
    node->column = col;
    node->index_expr.object = left;
    node->index_expr.index = idx;
    return node;
}

static ASTNode* member(Parser* p, ASTNode* left) {
    /* Accept identifier or keyword tokens as member names (e.g., m.set, m.get).
     * Keywords like 'set' are valid method names after a dot. */
    if (p->current.type == TOKEN_IDENTIFIER || token_is_keyword(p->current.type)) {
        advance(p);
    } else {
        error_at_current(p, "expected field name after '.'");
    }

    ASTNode* node = make_node(p, NODE_MEMBER);
    node->member.object = left;
    node->member.name = p->previous;
    return node;
}

/* Prefix rule for an arrow lambda: `fn(params): RetType => expr`. Desugars to an
 * anonymous NODE_FN_DEF (name length 0) whose body is `BLOCK[ fetch expr ]`, so
 * the checker/compiler reuse the existing function machinery and the closure is
 * left on the stack as a value. Single-expression body only -- this sidesteps
 * indented-block-in-expression parsing entirely. */
static ASTNode* lambda_expr(Parser* p) {
    int line = p->previous.line;   /* the 'fn' token */
    int col = p->previous.column;

    consume(p, TOKEN_LEFT_PAREN, "expected '(' after 'fn' in a lambda.");

    DynArray params;
    ARRAY_INIT(params, ASTNode*);
    if (!check(p, TOKEN_RIGHT_PAREN)) {
        do {
            consume(p, TOKEN_IDENTIFIER, "expected a parameter name in the lambda.");
            Token pname = p->previous;
            consume(p, TOKEN_COLON, "expected ':' and a type after the parameter name.");
            ASTNode* ptype = parse_type_annotation(p);
            ASTNode* param = make_node(p, NODE_PARAM);
            param->param.name = pname;
            param->param.type_ann = ptype;
            ARRAY_PUSH(params, ASTNode*, param);
        } while (match(p, TOKEN_COMMA));
    }
    consume(p, TOKEN_RIGHT_PAREN, "expected ')' after lambda parameters.");
    consume(p, TOKEN_COLON, "expected ':' and a return type in the lambda.");
    ASTNode* ret_type = parse_type_annotation(p);
    consume(p, TOKEN_FAT_ARROW, "expected '=>' before the lambda body.");
    ASTNode* body_expr = expression(p);

    int count = params.count;
    ASTNode** arena_params = NULL;
    if (count > 0) {
        arena_params = arena_new(p->arena, ASTNode*, count);
        for (int i = 0; i < count; i++) arena_params[i] = ARRAY_GET(params, ASTNode*, i);
    }
    ARRAY_FREE(params);

    /* body: { fetch body_expr } */
    ASTNode* ret_stmt = arena_new(p->arena, ASTNode, 1);
    ret_stmt->type = NODE_RETURN; ret_stmt->line = line; ret_stmt->column = col;
    ret_stmt->return_stmt.value = body_expr;
    ASTNode** stmts = arena_new(p->arena, ASTNode*, 1);
    stmts[0] = ret_stmt;
    ASTNode* body = arena_new(p->arena, ASTNode, 1);
    body->type = NODE_BLOCK; body->line = line; body->column = col;
    body->block.stmts = stmts;
    body->block.stmt_count = 1;

    ASTNode* node = arena_new(p->arena, ASTNode, 1);
    node->type = NODE_FN_DEF; node->line = line; node->column = col;
    memset(&node->fn_def.name, 0, sizeof(Token));  /* anonymous: length 0 */
    node->fn_def.name.start = "";  /* non-NULL so downstream copy_string(name, 0)
                                    * never passes NULL to memcpy/hash (UBSan) */
    node->fn_def.params = arena_params;
    node->fn_def.param_count = count;
    node->fn_def.defaults = NULL;
    node->fn_def.default_count = 0;
    node->fn_def.return_type = ret_type;
    node->fn_def.body = body;
    node->fn_def.is_override = false;
    return node;
}

/* Infix rule for a conditional expression: `then_expr sniff cond else else_expr`
 * (i.e. "then_expr if cond else else_expr"). `then_expr` is the already-parsed
 * left operand; `sniff` has just been consumed. The condition is parsed at
 * PREC_OR (so it includes or/and/comparisons and stops at `else`), and the
 * else branch at PREC_OR makes chains right-associative. Single expressions on
 * both branches -- no blocks -- so it sidesteps the value-producing-block issue. */
static ASTNode* ternary_infix(Parser* p, ASTNode* left) {
    /* TOKEN_SNIFF already consumed by the Pratt loop. */
    ASTNode* node = make_node(p, NODE_TERNARY);
    ASTNode* cond = parse_expression(p, PREC_OR);
    consume(p, TOKEN_ELSE, "expected 'else' in a conditional expression (a sniff cond else b).");
    ASTNode* else_expr = parse_expression(p, PREC_OR);
    node->ternary.then_expr = left;
    node->ternary.condition = cond;
    node->ternary.else_expr = else_expr;
    return node;
}

/* ================================================================
 *  Parse rule table
 * ================================================================ */

static ParseRule rules[TOKEN_COUNT] = {
    /* Literals */
    [TOKEN_INT_LITERAL]   = { literal,   NULL,       PREC_NONE },
    [TOKEN_FLOAT_LITERAL] = { literal,   NULL,       PREC_NONE },
    [TOKEN_STRING]        = { literal,   NULL,       PREC_NONE },
    [TOKEN_RAW_STRING]    = { literal,   NULL,       PREC_NONE },
    [TOKEN_MULTILINE_STRING] = { literal, NULL,      PREC_NONE },
    [TOKEN_TRUE]          = { literal,   NULL,       PREC_NONE },
    [TOKEN_FALSE]           = { literal,   NULL,       PREC_NONE },
    [TOKEN_FSTRING]       = { fstring,   NULL,       PREC_NONE },

    /* Identifiers */
    [TOKEN_IDENTIFIER]    = { variable,  NULL,       PREC_NONE },

    /* bark acts as an identifier in expression context */
    [TOKEN_BARK]          = { variable,  NULL,       PREC_NONE },

    /* paw acts as an identifier (self-reference in breed methods) */
    [TOKEN_PAW]           = { variable,  NULL,       PREC_NONE },

    /* super acts as an identifier (parent method call in overriding tricks) */
    [TOKEN_SUPER]         = { variable,  NULL,       PREC_NONE },

    /* Arithmetic */
    [TOKEN_PLUS]          = { NULL,      binary,     PREC_TERM },
    [TOKEN_MINUS]         = { unary,     binary,     PREC_TERM },
    [TOKEN_STAR]          = { NULL,      binary,     PREC_FACTOR },
    [TOKEN_POW]           = { NULL,      pow_infix,  PREC_POW },
    [TOKEN_SLASH]         = { NULL,      binary,     PREC_FACTOR },
    [TOKEN_PERCENT]       = { NULL,      binary,     PREC_FACTOR },

    /* Bitwise */
    [TOKEN_AMP]           = { NULL,      binary,     PREC_BIT_AND },
    [TOKEN_PIPE]          = { NULL,      binary,     PREC_BIT_OR },
    [TOKEN_CARET]         = { NULL,      binary,     PREC_BIT_XOR },
    [TOKEN_SHL]           = { NULL,      binary,     PREC_SHIFT },
    [TOKEN_SHR]           = { NULL,      binary,     PREC_SHIFT },
    [TOKEN_TILDE]         = { unary,     NULL,       PREC_NONE },

    /* Range */
    [TOKEN_DOT_DOT]       = { NULL,      binary,     PREC_RANGE },

    /* Comparison */
    [TOKEN_LESS]          = { NULL,      binary,     PREC_COMPARISON },
    [TOKEN_GREATER]       = { NULL,      binary,     PREC_COMPARISON },
    [TOKEN_LESS_EQUAL]    = { NULL,      binary,     PREC_COMPARISON },
    [TOKEN_GREATER_EQUAL] = { NULL,      binary,     PREC_COMPARISON },

    /* Equality */
    [TOKEN_EQUAL_EQUAL]   = { NULL,      binary,     PREC_EQUALITY },
    [TOKEN_BANG_EQUAL]    = { NULL,      binary,     PREC_EQUALITY },

    /* Logical */
    [TOKEN_AND]           = { NULL,      binary,     PREC_AND },
    [TOKEN_OR]            = { NULL,      or_infix,   PREC_OR },
    [TOKEN_NOT]           = { unary,     NULL,       PREC_NONE },

    /* Pipe: left-to-right call threading */
    [TOKEN_PIPE_ARROW]    = { NULL,      pipe_infix, PREC_PIPE },

    /* Arrow lambda: fn(params): T => expr (anonymous function expression) */
    [TOKEN_FN]            = { lambda_expr, NULL,     PREC_NONE },

    /* Conditional expression: then sniff cond else otherwise */
    [TOKEN_SNIFF]         = { NULL,      ternary_infix, PREC_OR },

    /* Error-handling constructors and the snag postfix operator */
    [TOKEN_OK]          = { constructor_expr, NULL, PREC_NONE },
    [TOKEN_ERR]           = { constructor_expr, NULL, PREC_NONE },
    [TOKEN_SOMETHING]     = { constructor_expr, NULL, PREC_NONE },
    [TOKEN_NOTHING]       = { nothing_literal,  NULL, PREC_NONE },
    [TOKEN_SNAG]          = { NULL,      snag_postfix, PREC_CALL },

    /* Grouping and postfix */
    [TOKEN_LEFT_PAREN]    = { grouping,  call,       PREC_CALL },
    [TOKEN_LEFT_BRACKET]  = { array_lit, index_expr, PREC_CALL },
    [TOKEN_LEFT_BRACE]    = { dict_or_set_lit, NULL, PREC_NONE },
    [TOKEN_DOT]           = { NULL,      member,     PREC_CALL },

    /* Set constructor: set[T]() */
    [TOKEN_SET_TYPE]      = { set_constructor, NULL, PREC_NONE },

    /* All other entries default to { NULL, NULL, PREC_NONE } */
};

static ParseRule* get_rule(TokenType type) {
    return &rules[type];
}

/* ================================================================
 *  Pratt expression parser core
 * ================================================================ */

static ASTNode* parse_expression(Parser* p, Precedence min_prec) {
    if (++p->depth > MAX_PARSE_DEPTH) {
        error_at_current(p, "expression nests too deeply.");
        p->depth--;
        return NULL;
    }
    advance(p);
    PrefixFn prefix_rule = get_rule(p->previous.type)->prefix;
    if (prefix_rule == NULL) {
        error_at(p, &p->previous, "expected expression");
        p->depth--;
        return NULL;
    }

    ASTNode* left = prefix_rule(p);

    while (min_prec <= get_rule(p->current.type)->precedence) {
        advance(p);
        InfixFn infix_rule = get_rule(p->previous.type)->infix;
        left = infix_rule(p, left);
    }

    p->depth--;
    return left;
}

static ASTNode* expression(Parser* p) {
    return parse_expression(p, PREC_OR);
}

/* ================================================================
 *  Error recovery
 * ================================================================ */

static void synchronize(Parser* p) {
    p->panic_mode = false;

    while (p->current.type != TOKEN_EOF) {
        /* Synchronize at statement boundaries */
        if (p->previous.type == TOKEN_NEWLINE) return;
        if (p->previous.type == TOKEN_DEDENT) return;

        /* Statement-starting keywords are sync points */
        switch (p->current.type) {
            case TOKEN_FN:
            case TOKEN_LET:
            case TOKEN_MUT:
            case TOKEN_SNIFF:
            case TOKEN_LOOP:
            case TOKEN_FETCH:
            case TOKEN_BARK:
            case TOKEN_BREED:
            case TOKEN_ENUM:
            case TOKEN_DIG:
            case TOKEN_SIT:
            case TOKEN_STAY:
                return;
            default:
                advance(p);
        }
    }
}

/* ================================================================
 *  Statement parsing functions
 * ================================================================ */

/* --- Variable declaration: let / mut --- */

static ASTNode* parse_let_or_mut(Parser* p, bool is_mutable) {
    /* TOKEN_LET or TOKEN_MUT already consumed */
    int line = p->previous.line;
    int col = p->previous.column;

    /* Tuple destructuring: let (x, y) = expr */
    if (check(p, TOKEN_LEFT_PAREN)) {
        advance(p);  /* consume ( */

        DynArray names;
        ARRAY_INIT(names, Token);

        /* Parse first name */
        consume(p, TOKEN_IDENTIFIER, "expected variable name in destructuring pattern");
        Token first_name = p->previous;
        ARRAY_PUSH(names, Token, first_name);

        /* Parse remaining names separated by commas */
        while (match(p, TOKEN_COMMA)) {
            if (check(p, TOKEN_RIGHT_PAREN)) break;  /* trailing comma */
            consume(p, TOKEN_IDENTIFIER, "expected variable name in destructuring pattern");
            ARRAY_PUSH(names, Token, p->previous);
        }
        consume(p, TOKEN_RIGHT_PAREN, "expected ')' after destructuring pattern");

        /* Optional type annotation */
        ASTNode* type_ann = NULL;
        if (match(p, TOKEN_COLON)) {
            type_ann = parse_type_annotation(p);
        }

        /* Required initializer */
        consume(p, TOKEN_EQUAL, "expected '=' in destructuring binding");
        ASTNode* init = expression(p);
        consume_newline(p);

        /* Copy names to arena */
        int name_count = names.count;
        Token* arena_names = arena_new(p->arena, Token, name_count);
        for (int i = 0; i < name_count; i++) {
            arena_names[i] = ARRAY_GET(names, Token, i);
        }
        ARRAY_FREE(names);

        ASTNode* node = make_node(p, NODE_TUPLE_DESTRUCTURE);
        node->line = line;
        node->column = col;
        node->tuple_destructure.names = arena_names;
        node->tuple_destructure.name_count = name_count;
        node->tuple_destructure.type_ann = type_ann;
        node->tuple_destructure.initializer = init;
        node->tuple_destructure.is_mutable = is_mutable;
        return node;
    }

    /* Standard variable declaration: let x: type = expr */
    consume(p, TOKEN_IDENTIFIER, "expected variable name");
    Token name = p->previous;

    /* Optional type annotation */
    ASTNode* type_ann = NULL;
    if (match(p, TOKEN_COLON)) {
        type_ann = parse_type_annotation(p);
    }

    /* Optional initializer */
    ASTNode* init = NULL;
    if (match(p, TOKEN_EQUAL)) {
        init = expression(p);
    }

    consume_newline(p);

    NodeType nt = is_mutable ? NODE_MUT_DECL : NODE_LET_DECL;
    ASTNode* node = make_node(p, nt);
    /* Anchor to the variable name, not p->previous: consume_newline() above made
     * p->previous the NEWLINE token, whose coordinates point at the *next* line
     * (column 0). Diagnostics on this declaration must point at the name. */
    node->line = name.line;
    node->column = name.column;
    node->var_decl.name = name;
    node->var_decl.type_ann = type_ann;
    node->var_decl.initializer = init;
    node->var_decl.is_mutable = is_mutable;
    return node;
}

/* --- Assignment or expression statement --- */

/* Map a compound-assignment token (e.g. +=) to its base binary operator token
 * (e.g. +). Returns TOKEN_EOF if the token is not a compound assignment. */
static TokenType compound_assign_base_op(TokenType t) {
    switch (t) {
        case TOKEN_PLUS_EQUAL:    return TOKEN_PLUS;
        case TOKEN_MINUS_EQUAL:   return TOKEN_MINUS;
        case TOKEN_STAR_EQUAL:    return TOKEN_STAR;
        case TOKEN_SLASH_EQUAL:   return TOKEN_SLASH;
        case TOKEN_PERCENT_EQUAL: return TOKEN_PERCENT;
        case TOKEN_AMP_EQUAL:     return TOKEN_AMP;
        case TOKEN_PIPE_EQUAL:    return TOKEN_PIPE;
        case TOKEN_CARET_EQUAL:   return TOKEN_CARET;
        case TOKEN_SHL_EQUAL:     return TOKEN_SHL;
        case TOKEN_SHR_EQUAL:     return TOKEN_SHR;
        case TOKEN_POW_EQUAL:     return TOKEN_POW;
        default:                  return TOKEN_EOF;
    }
}

static ASTNode* parse_expression_statement(Parser* p) {
    ASTNode* expr = expression(p);

    /* If next token is '=', this is an assignment */
    if (match(p, TOKEN_EQUAL)) {
        ASTNode* value = expression(p);
        consume_newline(p);

        ASTNode* node = make_node(p, NODE_ASSIGN);
        node->assign.target = expr;
        node->assign.value = value;
        return node;
    }

    /* Compound assignment: `lhs op= rhs` desugars to `lhs = lhs op rhs`.
     * The lhs is evaluated twice (once to read, once to write). For a plain
     * variable this is invisible, but for an index or member target with a
     * side-effecting sub-expression the two evaluations can differ (e.g.
     * `a[next()] += 1` calls next() twice), and `dict[k] op= v` raises a
     * runtime error if `k` is absent (the read happens first). */
    TokenType base_op = compound_assign_base_op(p->current.type);
    if (base_op != TOKEN_EOF) {
        advance(p); /* consume the compound-assignment operator */
        ASTNode* rhs = expression(p);
        consume_newline(p);

        ASTNode* binary_node = make_node(p, NODE_BINARY);
        binary_node->binary.op = base_op;
        binary_node->binary.left = expr;
        binary_node->binary.right = rhs;

        ASTNode* node = make_node(p, NODE_ASSIGN);
        node->assign.target = expr;
        node->assign.value = binary_node;
        return node;
    }

    /* Otherwise it's an expression statement */
    consume_newline(p);

    ASTNode* node = make_node(p, NODE_EXPRESSION_STMT);
    node->expr_stmt.expr = expr;
    return node;
}

/* --- Block parsing: INDENT stmts DEDENT --- */

static ASTNode* parse_block(Parser* p) {
    consume(p, TOKEN_INDENT, "expected indented block");

    DynArray stmts;
    ARRAY_INIT(stmts, ASTNode*);

    /* Skip leading newlines */
    skip_newlines(p);

    while (!check(p, TOKEN_DEDENT) && !check(p, TOKEN_EOF)) {
        ASTNode* stmt = parse_declaration(p);
        if (stmt != NULL) {
            ARRAY_PUSH(stmts, ASTNode*, stmt);
        }
        if (p->panic_mode) synchronize(p);
        /* Skip newlines between statements */
        skip_newlines(p);
    }

    consume(p, TOKEN_DEDENT, "expected end of indented block");

    /* Copy to arena */
    int count = stmts.count;
    ASTNode** arena_stmts = NULL;
    if (count > 0) {
        arena_stmts = arena_new(p->arena, ASTNode*, count);
        for (int i = 0; i < count; i++) {
            arena_stmts[i] = ARRAY_GET(stmts, ASTNode*, i);
        }
    }
    ARRAY_FREE(stmts);

    ASTNode* node = make_node(p, NODE_BLOCK);
    node->block.stmts = arena_stmts;
    node->block.stmt_count = count;
    return node;
}

/* --- sniff/esniff/else --- */

static ASTNode* parse_if(Parser* p) {
    /* TOKEN_SNIFF already consumed */
    ASTNode* condition = expression(p);
    consume(p, TOKEN_COLON, "expected ':' after sniff condition");
    consume_newline(p);
    ASTNode* then_block = parse_block(p);

    /* Collect esniff chains */
    DynArray esniff_conds, esniff_blocks;
    ARRAY_INIT(esniff_conds, ASTNode*);
    ARRAY_INIT(esniff_blocks, ASTNode*);

    while (match(p, TOKEN_ESNIFF)) {
        ASTNode* econd = expression(p);
        consume(p, TOKEN_COLON, "expected ':' after esniff condition");
        consume_newline(p);
        ASTNode* eblock = parse_block(p);
        ARRAY_PUSH(esniff_conds, ASTNode*, econd);
        ARRAY_PUSH(esniff_blocks, ASTNode*, eblock);
    }

    ASTNode* else_block = NULL;
    if (match(p, TOKEN_ELSE)) {
        consume(p, TOKEN_COLON, "expected ':' after else");
        consume_newline(p);
        else_block = parse_block(p);
    }

    /* Copy esniff arrays to arena */
    int esniff_count = esniff_conds.count;
    ASTNode** arena_esniff_conds = NULL;
    ASTNode** arena_esniff_blocks = NULL;
    if (esniff_count > 0) {
        arena_esniff_conds = arena_new(p->arena, ASTNode*, esniff_count);
        arena_esniff_blocks = arena_new(p->arena, ASTNode*, esniff_count);
        for (int i = 0; i < esniff_count; i++) {
            arena_esniff_conds[i] = ARRAY_GET(esniff_conds, ASTNode*, i);
            arena_esniff_blocks[i] = ARRAY_GET(esniff_blocks, ASTNode*, i);
        }
    }
    ARRAY_FREE(esniff_conds);
    ARRAY_FREE(esniff_blocks);

    ASTNode* node = make_node(p, NODE_IF);
    node->if_stmt.condition = condition;
    node->if_stmt.then_block = then_block;
    node->if_stmt.esniff_conditions = arena_esniff_conds;
    node->if_stmt.esniff_blocks = arena_esniff_blocks;
    node->if_stmt.esniff_count = esniff_count;
    node->if_stmt.else_block = else_block;
    return node;
}

/* --- Loops --- */

/* Check if current token is an identifier with the given text. */
static bool check_identifier(Parser* p, const char* text) {
    if (p->current.type != TOKEN_IDENTIFIER) return false;
    int len = (int)strlen(text);
    return p->current.length == len &&
           memcmp(p->current.start, text, len) == 0;
}

static ASTNode* parse_destructured_loop(Parser* p, Token label) {
    advance(p); /* consume ( */
    consume(p, TOKEN_IDENTIFIER, "expected first variable name in destructuring");
    Token var1 = p->previous;
    consume(p, TOKEN_COMMA, "expected ',' in destructuring pattern");
    consume(p, TOKEN_IDENTIFIER, "expected second variable name in destructuring");
    Token var2 = p->previous;
    consume(p, TOKEN_RIGHT_PAREN, "expected ')' after destructuring pattern");
    consume(p, TOKEN_IN, "expected 'in' after destructuring pattern");
    ASTNode* iterable = expression(p);
    consume(p, TOKEN_COLON, "expected ':' after loop iterable");
    consume_newline(p);
    ASTNode* body = parse_block(p);

    ASTNode* node = make_node(p, NODE_LOOP_EACH);
    node->loop_each.var = var1;
    node->loop_each.var2 = var2;
    node->loop_each.is_destructured = true;
    node->loop_each.label = label;
    node->loop_each.iterable = iterable;
    node->loop_each.body = body;
    return node;
}

static ASTNode* parse_loop(Parser* p) {
    /* TOKEN_LOOP already consumed */
    Token loop_label = {0};

    /* Unlabeled while loop: `loop while cond:` ("while" is an identifier) */
    if (check_identifier(p, "while")) {
        advance(p);
        ASTNode* condition = expression(p);
        consume(p, TOKEN_COLON, "expected ':' after loop while condition");
        consume_newline(p);
        ASTNode* body = parse_block(p);

        ASTNode* node = make_node(p, NODE_LOOP_WHILE);
        node->loop_while.condition = condition;
        node->loop_while.label = (Token){0};
        node->loop_while.body = body;
        return node;
    }

    /* Unlabeled destructured form: `loop (k, v) in collection:` */
    if (check(p, TOKEN_LEFT_PAREN)) {
        return parse_destructured_loop(p, (Token){0});
    }

    /* Remaining forms all begin with an identifier. It is either the loop
     * variable (`loop i in ...`) or a label followed by the variable, by
     * "while", or by a destructured pattern (`loop outer i in ...`). */
    consume(p, TOKEN_IDENTIFIER, "expected loop variable name");
    Token first = p->previous;

    if (check(p, TOKEN_LEFT_PAREN)) {
        return parse_destructured_loop(p, first);
    }

    if (check_identifier(p, "while")) {
        /* Labeled while loop: `loop name while cond:` */
        loop_label = first;
        advance(p);
        ASTNode* condition = expression(p);
        consume(p, TOKEN_COLON, "expected ':' after loop while condition");
        consume_newline(p);
        ASTNode* body = parse_block(p);

        ASTNode* node = make_node(p, NODE_LOOP_WHILE);
        node->loop_while.condition = condition;
        node->loop_while.label = loop_label;
        node->loop_while.body = body;
        return node;
    }

    Token var;
    if (check(p, TOKEN_IDENTIFIER)) {
        /* Two identifiers: first was a label. */
        loop_label = first;
        advance(p);
        var = p->previous;
    } else {
        var = first;
    }

    consume(p, TOKEN_IN, "expected 'in' after loop variable");

    /* Parse the range/iterable expression */
    ASTNode* range_expr = expression(p);

    /* Extract start and end from range binary node */
    if (range_expr != NULL && range_expr->type == NODE_BINARY &&
        range_expr->binary.op == TOKEN_DOT_DOT) {
        /* Range loop: loop i in start..end [step s]: */
        ASTNode* start = range_expr->binary.left;
        ASTNode* end = range_expr->binary.right;

        /* Optional step clause: `step <int expr>` */
        ASTNode* step_expr = NULL;
        if (check_identifier(p, "step")) {
            advance(p); /* consume "step" */
            step_expr = expression(p);
        }

        consume(p, TOKEN_COLON, "expected ':' after loop range");
        consume_newline(p);
        ASTNode* body = parse_block(p);

        ASTNode* node = make_node(p, NODE_LOOP_RANGE);
        node->loop_range.var = var;
        node->loop_range.start = start;
        node->loop_range.end = end;
        node->loop_range.step = step_expr;
        node->loop_range.label = loop_label;
        node->loop_range.body = body;
        return node;
    } else {
        /* For-each loop: loop x in collection: */
        consume(p, TOKEN_COLON, "expected ':' after loop iterable");
        consume_newline(p);
        ASTNode* body = parse_block(p);

        ASTNode* node = make_node(p, NODE_LOOP_EACH);
        node->loop_each.var = var;
        node->loop_each.var2 = (Token){0};  /* No second variable */
        node->loop_each.is_destructured = false;
        node->loop_each.label = loop_label;
        node->loop_each.iterable = range_expr;
        node->loop_each.body = body;
        return node;
    }
}

/* --- Break / Continue / Return --- */

static ASTNode* parse_break(Parser* p) {
    /* TOKEN_SIT already consumed */
    ASTNode* node = make_node(p, NODE_BREAK);
    /* Optional loop label: `sit outer` */
    if (check(p, TOKEN_IDENTIFIER)) {
        advance(p);
        node->jump_label.label = p->previous;
    } else {
        node->jump_label.label = (Token){0};
    }
    consume_newline(p);
    return node;
}

static ASTNode* parse_continue(Parser* p) {
    /* TOKEN_STAY already consumed */
    ASTNode* node = make_node(p, NODE_CONTINUE);
    /* Optional loop label: `stay outer` */
    if (check(p, TOKEN_IDENTIFIER)) {
        advance(p);
        node->jump_label.label = p->previous;
    } else {
        node->jump_label.label = (Token){0};
    }
    consume_newline(p);
    return node;
}

static ASTNode* parse_return(Parser* p) {
    /* TOKEN_FETCH already consumed */
    ASTNode* value = NULL;

    /* If not at newline/EOF/DEDENT, parse return value */
    if (!check(p, TOKEN_NEWLINE) && !check(p, TOKEN_EOF) && !check(p, TOKEN_DEDENT)) {
        value = expression(p);
    }

    consume_newline(p);

    ASTNode* node = make_node(p, NODE_RETURN);
    node->return_stmt.value = value;
    return node;
}

/* --- Function definition --- */

static ASTNode* parse_fn(Parser* p) {
    /* TOKEN_FN already consumed */
    consume(p, TOKEN_IDENTIFIER, "expected function name");
    Token name = p->previous;

    consume(p, TOKEN_LEFT_PAREN, "expected '(' after function name");

    /* Parse parameter list */
    DynArray params;
    ARRAY_INIT(params, ASTNode*);
    DynArray defaults;
    ARRAY_INIT(defaults, ASTNode*);
    bool seen_default = false;
    int default_count = 0;

    if (!check(p, TOKEN_RIGHT_PAREN)) {
        do {
            consume(p, TOKEN_IDENTIFIER, "expected parameter name");
            Token pname = p->previous;
            consume(p, TOKEN_COLON, "expected ':' after parameter name");
            ASTNode* ptype = parse_type_annotation(p);

            /* Check for default value */
            ASTNode* default_val = NULL;
            if (match(p, TOKEN_EQUAL)) {
                /* Only allow literal tokens as defaults */
                if (check(p, TOKEN_INT_LITERAL) || check(p, TOKEN_FLOAT_LITERAL) ||
                    check(p, TOKEN_STRING) || check(p, TOKEN_TRUE) || check(p, TOKEN_FALSE)) {
                    advance(p);
                    default_val = make_node(p, NODE_LITERAL);
                    default_val->literal.value = p->previous;
                } else {
                    error_at_current(p, "default parameter value must be a literal (int, float, str, or bool)");
                }
                seen_default = true;
                default_count++;
            } else if (seen_default) {
                error_at_current(p, "non-default parameter cannot follow a default parameter");
            }

            ASTNode* param = make_node(p, NODE_PARAM);
            param->param.name = pname;
            param->param.type_ann = ptype;
            ARRAY_PUSH(params, ASTNode*, param);
            ARRAY_PUSH(defaults, ASTNode*, default_val);
        } while (match(p, TOKEN_COMMA));
    }

    consume(p, TOKEN_RIGHT_PAREN, "expected ')' after parameters");

    /* Disambiguation: after ), expect : for either return type or block start.
     * If next is : followed by a type keyword/identifier (not NEWLINE/INDENT),
     * parse as return type. Then expect another : for block start. */
    ASTNode* ret_type = NULL;
    if (match(p, TOKEN_COLON)) {
        /* Check what follows the colon */
        if (!check(p, TOKEN_NEWLINE) && !check(p, TOKEN_INDENT) &&
            !check(p, TOKEN_EOF)) {
            /* This colon introduces a return type annotation */
            ret_type = parse_type_annotation(p);
            /* Now expect the block-starting colon */
            consume(p, TOKEN_COLON, "expected ':' before function body");
        }
        /* else: this colon IS the block-start colon, no return type */
    }

    consume_newline(p);
    ASTNode* body = parse_block(p);

    /* Copy params to arena */
    int param_count = params.count;
    ASTNode** arena_params = NULL;
    if (param_count > 0) {
        arena_params = arena_new(p->arena, ASTNode*, param_count);
        for (int i = 0; i < param_count; i++) {
            arena_params[i] = ARRAY_GET(params, ASTNode*, i);
        }
    }
    ARRAY_FREE(params);

    /* Copy defaults to arena */
    ASTNode** arena_defaults = NULL;
    if (param_count > 0) {
        arena_defaults = arena_new(p->arena, ASTNode*, param_count);
        for (int i = 0; i < param_count; i++) {
            arena_defaults[i] = ARRAY_GET(defaults, ASTNode*, i);
        }
    }
    ARRAY_FREE(defaults);

    ASTNode* node = make_node(p, NODE_FN_DEF);
    node->fn_def.name = name;
    node->fn_def.params = arena_params;
    node->fn_def.param_count = param_count;
    node->fn_def.defaults = arena_defaults;
    node->fn_def.default_count = default_count;
    node->fn_def.return_type = ret_type;
    node->fn_def.body = body;
    return node;
}

/* --- Breed field declaration: name: type --- */

static ASTNode* parse_breed_field(Parser* p) {
    /* Identifier already consumed (TOKEN_IDENTIFIER in p->previous) */
    Token name = p->previous;

    consume(p, TOKEN_COLON, "expected ':' after field name");
    ASTNode* type_ann = parse_type_annotation(p);

    consume_newline(p);

    ASTNode* node = make_node(p, NODE_PARAM);
    node->param.name = name;
    node->param.type_ann = type_ann;
    return node;
}

/* --- Breed method: trick method_name(params) -> return_type: body --- */

static ASTNode* parse_trick(Parser* p) {
    /* TOKEN_TRICK already consumed */
    consume(p, TOKEN_IDENTIFIER, "expected method name after 'trick'");
    Token name = p->previous;

    consume(p, TOKEN_LEFT_PAREN, "expected '(' after method name");

    /* Parse parameter list */
    DynArray params;
    ARRAY_INIT(params, ASTNode*);
    DynArray defaults;
    ARRAY_INIT(defaults, ASTNode*);
    bool seen_default = false;
    int default_count = 0;

    if (!check(p, TOKEN_RIGHT_PAREN)) {
        do {
            consume(p, TOKEN_IDENTIFIER, "expected parameter name");
            Token pname = p->previous;
            consume(p, TOKEN_COLON, "expected ':' after parameter name");
            ASTNode* ptype = parse_type_annotation(p);

            /* Check for default value */
            ASTNode* default_val = NULL;
            if (match(p, TOKEN_EQUAL)) {
                /* Only allow literal tokens as defaults */
                if (check(p, TOKEN_INT_LITERAL) || check(p, TOKEN_FLOAT_LITERAL) ||
                    check(p, TOKEN_STRING) || check(p, TOKEN_TRUE) || check(p, TOKEN_FALSE)) {
                    advance(p);
                    default_val = make_node(p, NODE_LITERAL);
                    default_val->literal.value = p->previous;
                } else {
                    error_at_current(p, "default parameter value must be a literal (int, float, str, or bool)");
                }
                seen_default = true;
                default_count++;
            } else if (seen_default) {
                error_at_current(p, "non-default parameter cannot follow a default parameter");
            }

            ASTNode* param = make_node(p, NODE_PARAM);
            param->param.name = pname;
            param->param.type_ann = ptype;
            ARRAY_PUSH(params, ASTNode*, param);
            ARRAY_PUSH(defaults, ASTNode*, default_val);
        } while (match(p, TOKEN_COMMA));
    }

    consume(p, TOKEN_RIGHT_PAREN, "expected ')' after parameters");

    /* Optional return type: -> type */
    ASTNode* ret_type = NULL;
    if (match(p, TOKEN_COLON)) {
        /* Check what follows the colon */
        if (!check(p, TOKEN_NEWLINE) && !check(p, TOKEN_INDENT) &&
            !check(p, TOKEN_EOF)) {
            /* This colon introduces a return type annotation */
            ret_type = parse_type_annotation(p);
            /* Now expect the block-starting colon */
            consume(p, TOKEN_COLON, "expected ':' before method body");
        }
        /* else: this colon IS the block-start colon, no return type */
    }

    consume_newline(p);
    ASTNode* body = parse_block(p);

    /* Copy params to arena */
    int param_count = params.count;
    ASTNode** arena_params = NULL;
    if (param_count > 0) {
        arena_params = arena_new(p->arena, ASTNode*, param_count);
        for (int i = 0; i < param_count; i++) {
            arena_params[i] = ARRAY_GET(params, ASTNode*, i);
        }
    }
    ARRAY_FREE(params);

    /* Copy defaults to arena */
    ASTNode** arena_defaults = NULL;
    if (param_count > 0) {
        arena_defaults = arena_new(p->arena, ASTNode*, param_count);
        for (int i = 0; i < param_count; i++) {
            arena_defaults[i] = ARRAY_GET(defaults, ASTNode*, i);
        }
    }
    ARRAY_FREE(defaults);

    ASTNode* node = make_node(p, NODE_FN_DEF);
    node->fn_def.name = name;
    node->fn_def.params = arena_params;
    node->fn_def.param_count = param_count;
    node->fn_def.defaults = arena_defaults;
    node->fn_def.default_count = default_count;
    node->fn_def.return_type = ret_type;
    node->fn_def.body = body;
    return node;
}

/* --- Enum definition --- */

static ASTNode* parse_enum_def(Parser* p) {
    /* TOKEN_ENUM already consumed */
    consume(p, TOKEN_IDENTIFIER, "expected enum name");
    Token name = p->previous;
    consume(p, TOKEN_COLON, "expected ':' after enum name");
    consume_newline(p);

    /* Expect an indented block of members */
    consume(p, TOKEN_INDENT, "expected indented enum members");

    DynArray member_names;
    ARRAY_INIT(member_names, Token);
    DynArray member_values;
    ARRAY_INIT(member_values, int);
    long long next_value = 0;

    for (;;) {
        while (match(p, TOKEN_NEWLINE)) {}
        if (check(p, TOKEN_DEDENT) || check(p, TOKEN_EOF)) break;

        consume(p, TOKEN_IDENTIFIER, "expected enum member name");
        Token member = p->previous;

        int value = 0;
        if (next_value > INT_MAX) {
            error_at(p, &member, "enum member value exceeds the supported int range");
        } else {
            value = (int)next_value;
        }
        if (match(p, TOKEN_EQUAL)) {
            consume(p, TOKEN_INT_LITERAL, "enum member value must be an integer literal");
            Token vtok = p->previous;
            long long parsed = 0;
            bool valid = true;
            if (vtok.length > 1 && vtok.start[0] == '0' &&
                (vtok.start[1] == 'x' || vtok.start[1] == 'X' ||
                 vtok.start[1] == 'b' || vtok.start[1] == 'B')) {
                error_at(p, &vtok, "enum member values must use decimal integer literals");
                valid = false;
            }
            for (int i = 0; valid && i < vtok.length; i++) {
                int digit = vtok.start[i] - '0';
                if (parsed > (INT_MAX - digit) / 10LL) {
                    error_at(p, &vtok, "enum member value exceeds the supported int range");
                    valid = false;
                    break;
                }
                parsed = parsed * 10 + digit;
            }
            if (valid) value = (int)parsed;
        }
        next_value = (long long)value + 1;

        ARRAY_PUSH(member_names, Token, member);
        ARRAY_PUSH(member_values, int, value);

        if (!match(p, TOKEN_NEWLINE)) {
            if (!check(p, TOKEN_DEDENT) && !check(p, TOKEN_EOF)) {
                error_at_current(p, "expected newline after enum member");
            }
        }

        if (member_names.count > 255) {
            error_at(p, &member, "too many enum members (max 255)");
        }
    }
    consume(p, TOKEN_DEDENT, "expected dedent after enum body");

    ASTNode* node = make_node(p, NODE_ENUM_DEF);
    node->enum_def.name = name;
    node->enum_def.member_count = member_names.count;
    if (member_names.count > 0) {
        node->enum_def.member_names = arena_alloc(p->arena, sizeof(Token) * (size_t)member_names.count, 1);
        memcpy(node->enum_def.member_names, member_names.data, sizeof(Token) * (size_t)member_names.count);
        node->enum_def.member_values = arena_alloc(p->arena, sizeof(int) * (size_t)member_values.count, 1);
        memcpy(node->enum_def.member_values, member_values.data, sizeof(int) * (size_t)member_values.count);
    } else {
        node->enum_def.member_names = NULL;
        node->enum_def.member_values = NULL;
    }
    ARRAY_FREE(member_names);
    ARRAY_FREE(member_values);
    return node;
}

/* --- Breed definition --- */

static ASTNode* parse_breed(Parser* p) {
    /* TOKEN_BREED already consumed */
    consume(p, TOKEN_IDENTIFIER, "expected breed name");
    Token name = p->previous;

    /* Check for 'extends ParentName' */
    Token parent_name;
    memset(&parent_name, 0, sizeof(Token));
    bool has_parent = false;
    if (match(p, TOKEN_EXTENDS)) {
        consume(p, TOKEN_IDENTIFIER, "expected parent breed name after 'extends'");
        parent_name = p->previous;
        has_parent = true;
    }

    consume(p, TOKEN_COLON, "expected ':' after breed name");
    consume_newline(p);

    /* Parse body: INDENT members DEDENT */
    consume(p, TOKEN_INDENT, "expected indented block");

    DynArray members;
    ARRAY_INIT(members, ASTNode*);

    skip_newlines(p);

    while (!check(p, TOKEN_DEDENT) && !check(p, TOKEN_EOF)) {
        bool is_override = false;
        bool is_static = false;
        if (match(p, TOKEN_OVERRIDE)) {
            is_override = true;
            if (check_identifier(p, "static")) {
                advance(p);
                is_static = true;
            }
            if (!check(p, TOKEN_TRICK)) {
                error_at_current(p, "expected 'trick' after 'override' or 'override static'");
                if (p->panic_mode) synchronize(p);
                skip_newlines(p);
                continue;
            }
        } else if (check_identifier(p, "static")) {
            advance(p); /* consume "static" */
            is_static = true;
            if (!check(p, TOKEN_TRICK)) {
                error_at_current(p, "expected 'trick' after 'static'");
                if (p->panic_mode) synchronize(p);
                skip_newlines(p);
                continue;
            }
        }
        if (match(p, TOKEN_TRICK)) {
            /* Method definition */
            ASTNode* method = parse_trick(p);
            if (method != NULL) {
                method->fn_def.is_override = is_override;
                method->fn_def.is_static = is_static;
                ARRAY_PUSH(members, ASTNode*, method);
            }
        } else if (check(p, TOKEN_IDENTIFIER)) {
            /* Field declaration: name: type */
            advance(p); /* consume the identifier */
            ASTNode* field = parse_breed_field(p);
            if (field != NULL) {
                ARRAY_PUSH(members, ASTNode*, field);
            }
        } else if (check(p, TOKEN_LET) || check(p, TOKEN_MUT)) {
            /* Common mistake: `mut name: type`. Fields have no let/mut prefix. */
            error_at_current(p, "breed fields are declared as 'name: type', without 'let' or 'mut'");
            advance(p); /* consume let/mut so the loop makes progress */
            if (p->panic_mode) synchronize(p);
        } else {
            error_at_current(p, "expected field declaration or 'trick' method");
            const char* before = p->current.start;
            if (p->panic_mode) synchronize(p);
            /* Guarantee forward progress: synchronize() stops *on* statement
             * keywords without consuming them, which would otherwise spin this
             * loop forever and exhaust memory. */
            if (p->current.start == before &&
                !check(p, TOKEN_DEDENT) && !check(p, TOKEN_EOF)) {
                advance(p);
            }
        }
        skip_newlines(p);
    }

    consume(p, TOKEN_DEDENT, "expected end of breed body");

    /* Copy to arena */
    int count = members.count;
    ASTNode** arena_members = NULL;
    if (count > 0) {
        arena_members = arena_new(p->arena, ASTNode*, count);
        for (int i = 0; i < count; i++) {
            arena_members[i] = ARRAY_GET(members, ASTNode*, i);
        }
    }
    ARRAY_FREE(members);

    ASTNode* node = make_node(p, NODE_BREED_DEF);
    node->breed_def.name = name;
    node->breed_def.parent_name = parent_name;
    node->breed_def.has_parent = has_parent;
    node->breed_def.members = arena_members;
    node->breed_def.member_count = count;
    return node;
}

/* --- Retrieve statement: retrieve name1, name2 from "module_path" --- */

static ASTNode* parse_retrieve(Parser* p) {
    /* TOKEN_RETRIEVE already consumed */
    DynArray names;
    ARRAY_INIT(names, Token);

    /* Parse first identifier */
    consume(p, TOKEN_IDENTIFIER, "expected identifier after 'retrieve'");
    Token first_name = p->previous;
    ARRAY_PUSH(names, Token, first_name);

    /* Parse additional comma-separated identifiers */
    while (match(p, TOKEN_COMMA)) {
        consume(p, TOKEN_IDENTIFIER, "expected identifier after ','");
        Token name = p->previous;
        ARRAY_PUSH(names, Token, name);
    }

    /* Consume 'from' keyword */
    consume(p, TOKEN_FROM, "expected 'from' after import names");

    /* Consume module path string */
    consume(p, TOKEN_STRING, "expected module path string after 'from'");
    Token path = p->previous;

    /* Create NODE_RETRIEVE */
    ASTNode* node = make_node(p, NODE_RETRIEVE);
    node->retrieve.name_count = names.count;
    node->retrieve.path = path;

    /* Copy name tokens to arena */
    Token* arena_names = arena_new(p->arena, Token, names.count);
    for (int i = 0; i < names.count; i++) {
        arena_names[i] = ARRAY_GET(names, Token, i);
    }
    node->retrieve.names = arena_names;

    ARRAY_FREE(names);

    consume_newline(p);

    return node;
}

/* --- dig/bone pattern matching --- */

static ASTNode* parse_dig(Parser* p) {
    /* TOKEN_DIG already consumed */
    ASTNode* subject = expression(p);
    consume(p, TOKEN_COLON, "expected ':' after dig subject");
    consume_newline(p);
    consume(p, TOKEN_INDENT, "expected indented block after dig");

    /* Collect bone arms using DynArrays */
    DynArray kinds, values, value_counts, type_names, binding_names, guards, bodies;
    ARRAY_INIT(kinds, BonePatternKind);
    ARRAY_INIT(values, ASTNode**);
    ARRAY_INIT(value_counts, int);
    ARRAY_INIT(type_names, Token);
    ARRAY_INIT(binding_names, Token);
    ARRAY_INIT(guards, ASTNode*);
    ARRAY_INIT(bodies, ASTNode*);

    while (match(p, TOKEN_BONE)) {
        Token zero_token;
        memset(&zero_token, 0, sizeof(Token));

        if (check_identifier(p, "is")) {
            /* Type pattern: bone is Type: or bone is Type as name: */
            advance(p); /* consume "is" */

            /* The type name could be a keyword token (int, str, float, bool)
             * or an identifier (breed name). Accept either. */
            Token type_name;
            if (check(p, TOKEN_INT_TYPE) || check(p, TOKEN_FLOAT_TYPE) ||
                check(p, TOKEN_STR_TYPE) || check(p, TOKEN_BOOL_TYPE) ||
                check(p, TOKEN_IDENTIFIER)) {
                type_name = p->current;
                advance(p);
            } else {
                error_at_current(p, "expected type name after 'is' in bone arm");
                type_name = zero_token;
            }

            Token binding = zero_token;
            if (check_identifier(p, "as")) {
                advance(p); /* consume "as" */
                consume(p, TOKEN_IDENTIFIER, "expected variable name after 'as'");
                binding = p->previous;
            }

            consume(p, TOKEN_COLON, "expected ':' after bone type pattern");

            ARRAY_PUSH(kinds, BonePatternKind, BONE_TYPE);
            ARRAY_PUSH(values, ASTNode**, NULL);
            ARRAY_PUSH(value_counts, int, 0);
            ARRAY_PUSH(type_names, Token, type_name);
            ARRAY_PUSH(binding_names, Token, binding);
            ARRAY_PUSH(guards, ASTNode*, NULL);

        } else if (check(p, TOKEN_OK) || check(p, TOKEN_ERR) ||
                   check(p, TOKEN_SOMETHING)) {
            /* Variant arm with a binding: bone ok(n): / err(m): / something(v): */
            TokenType vt = p->current.type;
            advance(p); /* consume constructor keyword */
            consume(p, TOKEN_LEFT_PAREN, "expected '(' after variant pattern.");
            consume(p, TOKEN_IDENTIFIER, "expected binding name in variant pattern.");
            Token binding = p->previous;
            consume(p, TOKEN_RIGHT_PAREN, "expected ')' after variant binding.");
            consume(p, TOKEN_COLON, "expected ':' after bone variant pattern");

            BonePatternKind bk = (vt == TOKEN_OK)      ? BONE_RESULT_OK
                               : (vt == TOKEN_ERR)       ? BONE_RESULT_ERR
                               :                           BONE_MAYBE_SOMETHING;
            ARRAY_PUSH(kinds, BonePatternKind, bk);
            ARRAY_PUSH(values, ASTNode**, NULL);
            ARRAY_PUSH(value_counts, int, 0);
            ARRAY_PUSH(type_names, Token, zero_token);
            ARRAY_PUSH(binding_names, Token, binding);
            ARRAY_PUSH(guards, ASTNode*, NULL);

        } else if (check(p, TOKEN_NOTHING)) {
            /* Variant arm with no binding: bone nothing: */
            advance(p); /* consume 'nothing' */
            consume(p, TOKEN_COLON, "expected ':' after bone nothing pattern");

            ARRAY_PUSH(kinds, BonePatternKind, BONE_MAYBE_NOTHING);
            ARRAY_PUSH(values, ASTNode**, NULL);
            ARRAY_PUSH(value_counts, int, 0);
            ARRAY_PUSH(type_names, Token, zero_token);
            ARRAY_PUSH(binding_names, Token, zero_token);
            ARRAY_PUSH(guards, ASTNode*, NULL);

        } else if (check(p, TOKEN_IDENTIFIER) && p->current.length == 1 &&
                   p->current.start[0] == '_') {
            /* Wildcard: bone _: */
            advance(p); /* consume "_" */
            consume(p, TOKEN_COLON, "expected ':' after bone wildcard");

            ARRAY_PUSH(kinds, BonePatternKind, BONE_WILDCARD);
            ARRAY_PUSH(values, ASTNode**, NULL);
            ARRAY_PUSH(value_counts, int, 0);
            ARRAY_PUSH(type_names, Token, zero_token);
            ARRAY_PUSH(binding_names, Token, zero_token);
            ARRAY_PUSH(guards, ASTNode*, NULL);

        } else if (check(p, TOKEN_INT_LITERAL) || check(p, TOKEN_FLOAT_LITERAL) ||
                   check(p, TOKEN_STRING) || check(p, TOKEN_TRUE) || check(p, TOKEN_FALSE) ||
                   (check(p, TOKEN_MINUS) /* negative literal */)) {
            /* Value pattern: bone 1: or bone 1, 2, 3: */
            DynArray vals;
            ARRAY_INIT(vals, ASTNode*);

            ASTNode* val = expression(p);
            ARRAY_PUSH(vals, ASTNode*, val);

            while (match(p, TOKEN_COMMA)) {
                val = expression(p);
                ARRAY_PUSH(vals, ASTNode*, val);
            }

            consume(p, TOKEN_COLON, "expected ':' after bone value pattern");

            int count = vals.count;
            ASTNode** val_array = arena_new(p->arena, ASTNode*, count);
            for (int vi = 0; vi < count; vi++) {
                val_array[vi] = ARRAY_GET(vals, ASTNode*, vi);
            }
            ARRAY_FREE(vals);

            ARRAY_PUSH(kinds, BonePatternKind, BONE_VALUE);
            ARRAY_PUSH(values, ASTNode**, val_array);
            ARRAY_PUSH(value_counts, int, count);
            ARRAY_PUSH(type_names, Token, zero_token);
            ARRAY_PUSH(binding_names, Token, zero_token);
            ARRAY_PUSH(guards, ASTNode*, NULL);

        } else if (check(p, TOKEN_IDENTIFIER) && peek_is_dot(p)) {
            /* Enum member value pattern: bone Color.red: (also comma lists) */
            DynArray vals;
            ARRAY_INIT(vals, ASTNode*);

            advance(p); /* consume enum name identifier */
            ASTNode* id_node = make_node(p, NODE_IDENTIFIER);
            id_node->identifier.name = p->previous;
            advance(p); /* consume '.' */
            consume(p, TOKEN_IDENTIFIER, "expected enum member after '.'");
            ASTNode* member_node = make_node(p, NODE_MEMBER);
            member_node->member.object = id_node;
            member_node->member.name = p->previous;

            ASTNode* val = member_node;
            ARRAY_PUSH(vals, ASTNode*, val);

            while (match(p, TOKEN_COMMA)) {
                val = expression(p);
                ARRAY_PUSH(vals, ASTNode*, val);
            }

            consume(p, TOKEN_COLON, "expected ':' after bone value pattern");

            int count = vals.count;
            ASTNode** val_array = arena_new(p->arena, ASTNode*, count);
            for (int vi = 0; vi < count; vi++) {
                val_array[vi] = ARRAY_GET(vals, ASTNode*, vi);
            }
            ARRAY_FREE(vals);

            ARRAY_PUSH(kinds, BonePatternKind, BONE_VALUE);
            ARRAY_PUSH(values, ASTNode**, val_array);
            ARRAY_PUSH(value_counts, int, count);
            ARRAY_PUSH(type_names, Token, zero_token);
            ARRAY_PUSH(binding_names, Token, zero_token);
            ARRAY_PUSH(guards, ASTNode*, NULL);

        } else if (check(p, TOKEN_IDENTIFIER)) {
            /* Binding pattern: bone n: or bone n when cond: */
            Token binding = p->current;
            advance(p);

            ASTNode* guard = NULL;
            if (check_identifier(p, "when")) {
                advance(p); /* consume "when" */
                guard = expression(p);
            }

            consume(p, TOKEN_COLON, "expected ':' after bone binding pattern");

            ARRAY_PUSH(kinds, BonePatternKind, BONE_BINDING);
            ARRAY_PUSH(values, ASTNode**, NULL);
            ARRAY_PUSH(value_counts, int, 0);
            ARRAY_PUSH(type_names, Token, zero_token);
            ARRAY_PUSH(binding_names, Token, binding);
            ARRAY_PUSH(guards, ASTNode*, guard);

        } else {
            error_at_current(p, "expected pattern after 'bone' (literal, 'is Type', identifier, or '_')");
            if (p->panic_mode) synchronize(p);
            skip_newlines(p);
            continue;
        }

        /* Parse arm body block */
        consume_newline(p);
        ASTNode* body = parse_block(p);
        ARRAY_PUSH(bodies, ASTNode*, body);

        skip_newlines(p);
    }

    /* Mandatory else */
    if (!match(p, TOKEN_ELSE)) {
        error_at_current(p, "dig requires an 'else:' arm -- every dig must handle all cases");
    }
    consume(p, TOKEN_COLON, "expected ':' after else");
    consume_newline(p);
    ASTNode* else_body = parse_block(p);

    consume(p, TOKEN_DEDENT, "expected dedent after dig block");

    /* Build NODE_DIG */
    int bone_count = kinds.count;
    ASTNode* node = make_node(p, NODE_DIG);

    node->dig_stmt.subject = subject;
    node->dig_stmt.bone_count = bone_count;
    node->dig_stmt.else_body = else_body;

    /* Copy DynArrays to arena-allocated arrays */
    if (bone_count > 0) {
        node->dig_stmt.bone_kinds = arena_new(p->arena, BonePatternKind, bone_count);
        for (int i = 0; i < bone_count; i++) {
            node->dig_stmt.bone_kinds[i] = ARRAY_GET(kinds, BonePatternKind, i);
        }

        node->dig_stmt.bone_values = arena_new(p->arena, ASTNode**, bone_count);
        for (int i = 0; i < bone_count; i++) {
            node->dig_stmt.bone_values[i] = ARRAY_GET(values, ASTNode**, i);
        }

        node->dig_stmt.bone_value_counts = arena_new(p->arena, int, bone_count);
        for (int i = 0; i < bone_count; i++) {
            node->dig_stmt.bone_value_counts[i] = ARRAY_GET(value_counts, int, i);
        }

        node->dig_stmt.bone_type_names = arena_new(p->arena, Token, bone_count);
        for (int i = 0; i < bone_count; i++) {
            node->dig_stmt.bone_type_names[i] = ARRAY_GET(type_names, Token, i);
        }

        node->dig_stmt.bone_binding_names = arena_new(p->arena, Token, bone_count);
        for (int i = 0; i < bone_count; i++) {
            node->dig_stmt.bone_binding_names[i] = ARRAY_GET(binding_names, Token, i);
        }

        node->dig_stmt.bone_guards = arena_new(p->arena, ASTNode*, bone_count);
        for (int i = 0; i < bone_count; i++) {
            node->dig_stmt.bone_guards[i] = ARRAY_GET(guards, ASTNode*, i);
        }

        node->dig_stmt.bone_bodies = arena_new(p->arena, ASTNode*, bone_count);
        for (int i = 0; i < bone_count; i++) {
            node->dig_stmt.bone_bodies[i] = ARRAY_GET(bodies, ASTNode*, i);
        }
    } else {
        node->dig_stmt.bone_kinds = NULL;
        node->dig_stmt.bone_values = NULL;
        node->dig_stmt.bone_value_counts = NULL;
        node->dig_stmt.bone_type_names = NULL;
        node->dig_stmt.bone_binding_names = NULL;
        node->dig_stmt.bone_guards = NULL;
        node->dig_stmt.bone_bodies = NULL;
    }

    /* Free DynArrays (data was copied to arena) */
    ARRAY_FREE(kinds);
    ARRAY_FREE(values);
    ARRAY_FREE(value_counts);
    ARRAY_FREE(type_names);
    ARRAY_FREE(binding_names);
    ARRAY_FREE(guards);
    ARRAY_FREE(bodies);

    return node;
}

/* --- Top-level declaration dispatcher --- */

static ASTNode* parse_declaration(Parser* p) {
    if (match(p, TOKEN_LET))      return parse_let_or_mut(p, false);
    if (match(p, TOKEN_MUT))      return parse_let_or_mut(p, true);
    if (match(p, TOKEN_FN))       return parse_fn(p);
    if (match(p, TOKEN_SNIFF))    return parse_if(p);
    if (match(p, TOKEN_LOOP))     return parse_loop(p);
    if (match(p, TOKEN_SIT))      return parse_break(p);
    if (match(p, TOKEN_STAY))     return parse_continue(p);
    if (match(p, TOKEN_FETCH))    return parse_return(p);
    if (match(p, TOKEN_BREED))    return parse_breed(p);
    if (match(p, TOKEN_ENUM))     return parse_enum_def(p);
    if (match(p, TOKEN_DIG))     return parse_dig(p);
    if (match(p, TOKEN_RETRIEVE)) return parse_retrieve(p);

    return parse_expression_statement(p);
}

/* ================================================================
 *  Public API
 * ================================================================ */

ASTNode* parse_expression_standalone(const char* source, Arena* arena) {
    Lexer lexer;
    init_lexer(&lexer, source);

    Parser parser;
    memset(&parser, 0, sizeof(Parser));
    parser.lexer = &lexer;
    parser.arena = arena;
    ARRAY_INIT(parser.errors, ParseError);

    /* Prime the parser with the first token */
    advance(&parser);

    ASTNode* result = expression(&parser);

    ARRAY_FREE(parser.errors);
    return result;
}

ASTNode* parse_statement_standalone(const char* source, Arena* arena,
                                    int* error_count) {
    Lexer lexer;
    init_lexer(&lexer, source);

    Parser parser;
    memset(&parser, 0, sizeof(Parser));
    parser.lexer = &lexer;
    parser.arena = arena;
    ARRAY_INIT(parser.errors, ParseError);

    /* Prime the parser with the first token */
    advance(&parser);

    ASTNode* result = parse_declaration(&parser);

    if (error_count != NULL) {
        *error_count = parser.error_count;
    }

    ARRAY_FREE(parser.errors);
    return result;
}

ParseResult parse(const char* source, Arena* arena) {
    Lexer lexer;
    init_lexer(&lexer, source);

    Parser parser;
    memset(&parser, 0, sizeof(Parser));
    parser.lexer = &lexer;
    parser.arena = arena;
    ARRAY_INIT(parser.errors, ParseError);

    /* Prime the parser with the first token */
    advance(&parser);

    DynArray stmts;
    ARRAY_INIT(stmts, ASTNode*);

    /* Skip leading newlines */
    skip_newlines(&parser);

    while (!check(&parser, TOKEN_EOF)) {
        ASTNode* stmt = parse_declaration(&parser);
        if (stmt != NULL) {
            ARRAY_PUSH(stmts, ASTNode*, stmt);
        }
        if (parser.panic_mode) synchronize(&parser);
        skip_newlines(&parser);
    }

    /* Copy statements to arena */
    int count = stmts.count;
    ASTNode** arena_stmts = NULL;
    if (count > 0) {
        arena_stmts = arena_new(arena, ASTNode*, count);
        for (int i = 0; i < count; i++) {
            arena_stmts[i] = ARRAY_GET(stmts, ASTNode*, i);
        }
    }
    ARRAY_FREE(stmts);

    ASTNode* prog = arena_new(arena, ASTNode, 1);
    prog->type = NODE_PROGRAM;
    prog->line = 1;
    prog->column = 1;
    prog->program.stmts = arena_stmts;
    prog->program.stmt_count = count;

    /* Copy errors to arena-allocated array */
    int err_count = parser.errors.count;
    ParseError* arena_errors = NULL;
    if (err_count > 0) {
        arena_errors = arena_new(arena, ParseError, err_count);
        for (int i = 0; i < err_count; i++) {
            arena_errors[i] = ARRAY_GET(parser.errors, ParseError, i);
        }
    }

    ParseResult result;
    result.program = prog;
    result.had_error = parser.had_error;
    result.error_count = err_count;
    result.errors = arena_errors;

    ARRAY_FREE(parser.errors);
    return result;
}

/* ================================================================
 *  Error formatting
 * ================================================================ */

int format_parse_error(const ParseError* error, const char* source,
                       char* buf, int buf_size) {
    if (!error || !source || !buf || buf_size <= 0) return 0;

    /* Delegate to shared diagnostic module */
    Diagnostic diag;
    diag.level = DIAG_ERROR;
    diag.message = error->message;
    diag.suggestion = NULL;
    diag.line = error->line;
    diag.column = error->column;
    diag.length = 0;

    return format_diagnostic(&diag, source, NULL, buf, buf_size);
}
