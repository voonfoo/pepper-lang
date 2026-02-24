#include "parser/parser.h"
#include <stdlib.h>
#include <string.h>

/* ================================================================
 *  Forward declarations
 * ================================================================ */

/* Precedence levels (lowest to highest) */
typedef enum {
    PREC_NONE,
    PREC_OR,          /* or */
    PREC_AND,         /* and */
    PREC_EQUALITY,    /* == != */
    PREC_COMPARISON,  /* < > <= >= */
    PREC_RANGE,       /* .. */
    PREC_TERM,        /* + - */
    PREC_FACTOR,      /* * / % */
    PREC_UNARY,       /* not - */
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

/* Forward declarations for parse rule handlers */
static ASTNode* literal(Parser* p);
static ASTNode* variable(Parser* p);
static ASTNode* unary(Parser* p);
static ASTNode* grouping(Parser* p);
static ASTNode* array_lit(Parser* p);
static ASTNode* binary(Parser* p, ASTNode* left);
static ASTNode* call(Parser* p, ASTNode* left);
static ASTNode* index_expr(Parser* p, ASTNode* left);
static ASTNode* member(Parser* p, ASTNode* left);

static ParseRule* get_rule(TokenType type);
static ASTNode* parse_expression(Parser* p, Precedence min_prec);
static ASTNode* expression(Parser* p);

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
    for (;;) {
        p->current = next_token(p->lexer);
        if (p->current.type != TOKEN_ERROR) break;
        error_at_current(p, p->current.start);
    }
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

static ASTNode* call(Parser* p, ASTNode* left) {
    int line = p->previous.line;
    int col = p->previous.column;

    DynArray args;
    ARRAY_INIT(args, ASTNode*);

    if (!check(p, TOKEN_RIGHT_PAREN)) {
        do {
            ASTNode* arg = expression(p);
            ARRAY_PUSH(args, ASTNode*, arg);
        } while (match(p, TOKEN_COMMA));
    }

    consume(p, TOKEN_RIGHT_PAREN, "expected ')' after arguments");

    int count = args.count;
    ASTNode** arena_args = NULL;
    if (count > 0) {
        arena_args = arena_new(p->arena, ASTNode*, count);
        for (int i = 0; i < count; i++) {
            arena_args[i] = ARRAY_GET(args, ASTNode*, i);
        }
    }
    ARRAY_FREE(args);

    ASTNode* node = arena_new(p->arena, ASTNode, 1);
    node->type = NODE_CALL;
    node->line = line;
    node->column = col;
    node->call.callee = left;
    node->call.args = arena_args;
    node->call.arg_count = count;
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
    consume(p, TOKEN_IDENTIFIER, "expected field name after '.'");

    ASTNode* node = make_node(p, NODE_MEMBER);
    node->member.object = left;
    node->member.name = p->previous;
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
    [TOKEN_GOOD]          = { literal,   NULL,       PREC_NONE },
    [TOKEN_BAD]           = { literal,   NULL,       PREC_NONE },
    [TOKEN_FSTRING]       = { literal,   NULL,       PREC_NONE },

    /* Identifiers */
    [TOKEN_IDENTIFIER]    = { variable,  NULL,       PREC_NONE },

    /* bark acts as an identifier in expression context */
    [TOKEN_BARK]          = { variable,  NULL,       PREC_NONE },

    /* Arithmetic */
    [TOKEN_PLUS]          = { NULL,      binary,     PREC_TERM },
    [TOKEN_MINUS]         = { unary,     binary,     PREC_TERM },
    [TOKEN_STAR]          = { NULL,      binary,     PREC_FACTOR },
    [TOKEN_SLASH]         = { NULL,      binary,     PREC_FACTOR },
    [TOKEN_PERCENT]       = { NULL,      binary,     PREC_FACTOR },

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
    [TOKEN_OR]            = { NULL,      binary,     PREC_OR },
    [TOKEN_NOT]           = { unary,     NULL,       PREC_NONE },

    /* Grouping and postfix */
    [TOKEN_LEFT_PAREN]    = { grouping,  call,       PREC_CALL },
    [TOKEN_LEFT_BRACKET]  = { array_lit, index_expr, PREC_CALL },
    [TOKEN_DOT]           = { NULL,      member,     PREC_CALL },

    /* All other entries default to { NULL, NULL, PREC_NONE } */
};

static ParseRule* get_rule(TokenType type) {
    return &rules[type];
}

/* ================================================================
 *  Pratt expression parser core
 * ================================================================ */

static ASTNode* parse_expression(Parser* p, Precedence min_prec) {
    advance(p);
    PrefixFn prefix_rule = get_rule(p->previous.type)->prefix;
    if (prefix_rule == NULL) {
        error_at(p, &p->previous, "expected expression");
        return NULL;
    }

    ASTNode* left = prefix_rule(p);

    while (min_prec <= get_rule(p->current.type)->precedence) {
        advance(p);
        InfixFn infix_rule = get_rule(p->previous.type)->infix;
        left = infix_rule(p, left);
    }

    return left;
}

static ASTNode* expression(Parser* p) {
    return parse_expression(p, PREC_OR);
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

ASTNode* parse(const char* source, Arena* arena, DynArray* errors) {
    (void)source;
    (void)arena;
    (void)errors;
    return NULL; /* Implemented in Plan 03 */
}
