#ifndef PEPPER_TOKEN_H
#define PEPPER_TOKEN_H

#include <stdbool.h>

typedef enum {
    /* Single-character tokens */
    TOKEN_LEFT_PAREN,       /* ( */
    TOKEN_RIGHT_PAREN,      /* ) */
    TOKEN_LEFT_BRACKET,     /* [ */
    TOKEN_RIGHT_BRACKET,    /* ] */
    TOKEN_LEFT_BRACE,       /* { */
    TOKEN_RIGHT_BRACE,      /* } */
    TOKEN_COMMA,            /* , */
    TOKEN_DOT,              /* . */
    TOKEN_COLON,            /* : */
    TOKEN_PLUS,             /* + */
    TOKEN_MINUS,            /* - */
    TOKEN_STAR,             /* * */
    TOKEN_POW,             /* ** exponent */
    TOKEN_POW_EQUAL,       /* **= exponent-assign */
    TOKEN_SLASH,            /* / */
    TOKEN_PERCENT,          /* % */
    TOKEN_AMP,              /* & (bitwise and) */
    TOKEN_PIPE,             /* | (bitwise or) */
    TOKEN_CARET,            /* ^ (bitwise xor) */
    TOKEN_TILDE,            /* ~ (bitwise not) */
    TOKEN_SHL,              /* << (shift left) */
    TOKEN_SHR,              /* >> (shift right) */
    TOKEN_PIPE_ARROW,       /* |> (pipe / left-to-right call threading) */

    /* Compound assignment */
    TOKEN_PLUS_EQUAL,       /* += */
    TOKEN_MINUS_EQUAL,      /* -= */
    TOKEN_STAR_EQUAL,       /* *= */
    TOKEN_SLASH_EQUAL,      /* /= */
    TOKEN_PERCENT_EQUAL,    /* %= */
    TOKEN_AMP_EQUAL,        /* &= */
    TOKEN_PIPE_EQUAL,       /* |= */
    TOKEN_CARET_EQUAL,      /* ^= */
    TOKEN_SHL_EQUAL,        /* <<= */
    TOKEN_SHR_EQUAL,        /* >>= */

    /* One or two character tokens */
    TOKEN_EQUAL,            /* = */
    TOKEN_EQUAL_EQUAL,      /* == */
    TOKEN_BANG,             /* ! (used in != parsing) */
    TOKEN_BANG_EQUAL,       /* != */
    TOKEN_LESS,             /* < */
    TOKEN_LESS_EQUAL,       /* <= */
    TOKEN_GREATER,          /* > */
    TOKEN_GREATER_EQUAL,    /* >= */
    TOKEN_FAT_ARROW,        /* => (arrow-lambda body) */
    TOKEN_DOT_DOT,          /* .. (range operator) */

    /* Literals */
    TOKEN_IDENTIFIER,
    TOKEN_STRING,           /* "..." */
    TOKEN_RAW_STRING,       /* r"..." */
    TOKEN_MULTILINE_STRING, /* """...""" */
    TOKEN_INT_LITERAL,      /* 42, 0xFF, 0b1010 */
    TOKEN_FLOAT_LITERAL,    /* 3.14 */
    TOKEN_FSTRING,          /* f"..." (Phase 6+, token type defined now) */

    /* Language keywords */
    TOKEN_BARK,             /* print */
    TOKEN_RETRIEVE,         /* import */
    TOKEN_FROM,             /* from (used with retrieve) */
    TOKEN_FETCH,            /* return */
    TOKEN_SIT,              /* break */
    TOKEN_STAY,             /* continue */
    TOKEN_LOOP,             /* loop */
    TOKEN_SNIFF,            /* if */
    TOKEN_ESNIFF,           /* elif */
    TOKEN_ELSE,             /* else */
    TOKEN_TRUE,             /* true */
    TOKEN_FALSE,            /* false */
    TOKEN_BREED,
    TOKEN_ENUM,             /* enum declaration */            /* class/struct */

    /* Breed-specific keywords */
    TOKEN_PAW,              /* self-reference in breed methods */
    TOKEN_TRICK,            /* method definition in breeds */
    TOKEN_EXTENDS,          /* breed inheritance: breed Child extends Parent: */
    TOKEN_OVERRIDE,         /* method override marker: override trick speak(): */
    TOKEN_SUPER,            /* parent method call: super.speak() */

    /* Pattern matching keywords */
    TOKEN_DIG,              /* pattern match subject: dig x: */
    TOKEN_BONE,             /* pattern match arm: bone 1: / bone is Type: / bone n when ...: */

    /* Error-handling keywords (result[T] / maybe[T]).
     * Note: the type names `result` and `maybe` are NOT reserved here — they are
     * recognized contextually in type-annotation position by the parser, since
     * `result` is already widely used as an ordinary identifier. */
    TOKEN_OK,             /* result success constructor: ok(v) */
    TOKEN_ERR,              /* result failure constructor: err(msg) */
    TOKEN_SOMETHING,        /* maybe present constructor: something(v) */
    TOKEN_NOTHING,          /* maybe absent literal: nothing */
    TOKEN_SNAG,             /* postfix propagation operator: expr snag */

    /* Conventional keywords */
    TOKEN_FN,               /* function definition */
    TOKEN_LET,              /* immutable variable */
    TOKEN_MUT,              /* mutable variable */
    TOKEN_AND,              /* logical and */
    TOKEN_OR,               /* logical or */
    TOKEN_NOT,              /* logical not */
    TOKEN_IN,               /* loop iteration */
    TOKEN_INT_TYPE,         /* int type name */
    TOKEN_FLOAT_TYPE,       /* float type name */
    TOKEN_STR_TYPE,         /* str type name */
    TOKEN_BOOL_TYPE,        /* bool type name */
    TOKEN_DICT_TYPE,        /* dict type name */
    TOKEN_SET_TYPE,         /* set type name */
    TOKEN_MATRIX_TYPE,      /* matrix type name */

    /* Indentation */
    TOKEN_INDENT,           /* Indentation increased */
    TOKEN_DEDENT,           /* Indentation decreased */
    TOKEN_NEWLINE,          /* End of logical line */

    /* Special */
    TOKEN_EOF,              /* End of file */
    TOKEN_ERROR,            /* Lexer error (message in token start) */

    TOKEN_COUNT             /* Sentinel for array sizing */
} TokenType;

typedef struct {
    TokenType type;
    const char* start;      /* Pointer into source buffer */
    int length;
    int line;
    int column;
} Token;

/* Return a human-readable name for a token type.
 * E.g. TOKEN_BARK -> "bark", TOKEN_PLUS -> "+", TOKEN_INDENT -> "INDENT". */
const char* token_type_name(TokenType type);

/* Return true if the token type is a keyword. */
bool token_is_keyword(TokenType type);

/* Return true if the token type is a literal (identifier, string, number). */
bool token_is_literal(TokenType type);

#endif /* PEPPER_TOKEN_H */
