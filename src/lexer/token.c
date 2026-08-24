#include "lexer/token.h"

/* Static array of token type names indexed by TokenType for O(1) lookup. */
static const char* token_names[] = {
    /* Single-character tokens */
    [TOKEN_LEFT_PAREN]      = "(",
    [TOKEN_RIGHT_PAREN]     = ")",
    [TOKEN_LEFT_BRACKET]    = "[",
    [TOKEN_RIGHT_BRACKET]   = "]",
    [TOKEN_LEFT_BRACE]      = "{",
    [TOKEN_RIGHT_BRACE]     = "}",
    [TOKEN_COMMA]           = ",",
    [TOKEN_DOT]             = ".",
    [TOKEN_COLON]           = ":",
    [TOKEN_PLUS]            = "+",
    [TOKEN_MINUS]           = "-",
    [TOKEN_STAR]            = "*",
    [TOKEN_POW]             = "**",
    [TOKEN_POW_EQUAL]       = "**=",
    [TOKEN_SLASH]           = "/",
    [TOKEN_PERCENT]         = "%",
    [TOKEN_AMP]             = "&",
    [TOKEN_PIPE]            = "|",
    [TOKEN_CARET]           = "^",
    [TOKEN_TILDE]           = "~",
    [TOKEN_SHL]             = "<<",
    [TOKEN_SHR]             = ">>",
    [TOKEN_PIPE_ARROW]      = "|>",
    [TOKEN_PLUS_EQUAL]      = "+=",
    [TOKEN_MINUS_EQUAL]     = "-=",
    [TOKEN_STAR_EQUAL]      = "*=",
    [TOKEN_SLASH_EQUAL]     = "/=",
    [TOKEN_PERCENT_EQUAL]   = "%=",
    [TOKEN_AMP_EQUAL]       = "&=",
    [TOKEN_PIPE_EQUAL]      = "|=",
    [TOKEN_CARET_EQUAL]     = "^=",
    [TOKEN_SHL_EQUAL]       = "<<=",
    [TOKEN_SHR_EQUAL]       = ">>=",

    /* One or two character tokens */
    [TOKEN_EQUAL]           = "=",
    [TOKEN_EQUAL_EQUAL]     = "==",
    [TOKEN_BANG]            = "!",
    [TOKEN_BANG_EQUAL]      = "!=",
    [TOKEN_LESS]            = "<",
    [TOKEN_LESS_EQUAL]      = "<=",
    [TOKEN_GREATER]         = ">",
    [TOKEN_GREATER_EQUAL]   = ">=",
    [TOKEN_FAT_ARROW]       = "=>",
    [TOKEN_DOT_DOT]         = "..",

    /* Literals */
    [TOKEN_IDENTIFIER]      = "IDENTIFIER",
    [TOKEN_STRING]          = "STRING",
    [TOKEN_RAW_STRING]      = "RAW_STRING",
    [TOKEN_MULTILINE_STRING]= "MULTILINE_STRING",
    [TOKEN_INT_LITERAL]     = "INT",
    [TOKEN_FLOAT_LITERAL]   = "FLOAT",
    [TOKEN_FSTRING]         = "FSTRING",

    /* Language keywords */
    [TOKEN_BARK]            = "bark",
    [TOKEN_RETRIEVE]        = "retrieve",
    [TOKEN_FROM]            = "from",
    [TOKEN_FETCH]           = "fetch",
    [TOKEN_SIT]             = "sit",
    [TOKEN_STAY]            = "stay",
    [TOKEN_LOOP]            = "loop",
    [TOKEN_SNIFF]           = "sniff",
    [TOKEN_ESNIFF]          = "esniff",
    [TOKEN_ELSE]            = "else",
    [TOKEN_TRUE]            = "true",
    [TOKEN_FALSE]           = "false",
    [TOKEN_BREED]           = "breed",
    [TOKEN_ENUM]            = "enum",

    /* Breed-specific keywords (inheritance) */
    [TOKEN_EXTENDS]         = "extends",
    [TOKEN_OVERRIDE]        = "override",
    [TOKEN_SUPER]           = "super",

    /* Pattern matching keywords */
    [TOKEN_DIG]             = "dig",
    [TOKEN_BONE]            = "bone",

    /* Error-handling keywords */
    [TOKEN_OK]            = "ok",
    [TOKEN_ERR]             = "err",
    [TOKEN_SOMETHING]       = "something",
    [TOKEN_NOTHING]         = "nothing",
    [TOKEN_SNAG]            = "snag",

    /* Conventional keywords */
    [TOKEN_FN]              = "fn",
    [TOKEN_LET]             = "let",
    [TOKEN_MUT]             = "mut",
    [TOKEN_AND]             = "and",
    [TOKEN_OR]              = "or",
    [TOKEN_NOT]             = "not",
    [TOKEN_IN]              = "in",
    [TOKEN_INT_TYPE]        = "int",
    [TOKEN_FLOAT_TYPE]      = "float",
    [TOKEN_STR_TYPE]        = "str",
    [TOKEN_BOOL_TYPE]       = "bool",
    [TOKEN_DICT_TYPE]       = "dict",
    [TOKEN_SET_TYPE]        = "set",
    [TOKEN_MATRIX_TYPE]     = "matrix",

    /* Indentation */
    [TOKEN_INDENT]          = "INDENT",
    [TOKEN_DEDENT]          = "DEDENT",
    [TOKEN_NEWLINE]         = "NEWLINE",

    /* Special */
    [TOKEN_EOF]             = "EOF",
    [TOKEN_ERROR]           = "ERROR",
};

const char* token_type_name(TokenType type) {
    if (type < 0 || type >= TOKEN_COUNT) {
        return "<unknown>";
    }
    return token_names[type];
}

bool token_is_keyword(TokenType type) {
    return (type >= TOKEN_BARK && type <= TOKEN_MATRIX_TYPE);
}

bool token_is_literal(TokenType type) {
    return (type >= TOKEN_IDENTIFIER && type <= TOKEN_FSTRING);
}
