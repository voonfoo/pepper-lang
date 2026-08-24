#include "lexer/lexer.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/*  Scanner helpers (static -- internal to this file)                  */
/* ------------------------------------------------------------------ */

static bool is_at_end(Scanner* s) {
    return *s->current == '\0';
}

static char advance(Scanner* s) {
    char c = *s->current;
    s->current++;
    s->column++;
    return c;
}

static char peek(Scanner* s) {
    return *s->current;
}

static char peek_next(Scanner* s) {
    if (is_at_end(s)) return '\0';
    return s->current[1];
}

static bool match(Scanner* s, char expected) {
    if (is_at_end(s)) return false;
    if (*s->current != expected) return false;
    s->current++;
    s->column++;
    return true;
}

static Token make_token(Scanner* s, TokenType type) {
    Token token;
    token.type = type;
    token.start = s->start;
    token.length = (int)(s->current - s->start);
    token.line = s->line;
    token.column = (int)(s->start - s->line_start) + 1;
    return token;
}

static Token error_token(Scanner* s, const char* message) {
    Token token;
    token.type = TOKEN_ERROR;
    token.start = message;
    token.length = (int)strlen(message);
    token.line = s->line;
    token.column = s->column > 1 ? s->column - 1 : 1;
    return token;
}

static Token error_token_at(const char* message, int line, int column) {
    Token token;
    token.type = TOKEN_ERROR;
    token.start = message;
    token.length = (int)strlen(message);
    token.line = line;
    token.column = column;
    return token;
}

/* Create a synthetic INDENT or DEDENT token at the scanner's current position. */
static Token make_indent_token(Scanner* s, TokenType type) {
    Token tok;
    tok.type = type;
    tok.start = s->current;
    tok.length = 0;
    tok.line = s->line;
    tok.column = 1;
    return tok;
}

static bool is_alpha(char c) {
    return (c >= 'a' && c <= 'z') ||
           (c >= 'A' && c <= 'Z') ||
           c == '_';
}

static bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

static bool is_hex_digit(char c) {
    return is_digit(c) ||
           (c >= 'a' && c <= 'f') ||
           (c >= 'A' && c <= 'F');
}

static bool is_binary_digit(char c) {
    return c == '0' || c == '1';
}

/* Skip a nestable block comment: #| ... |#.
 * The '#' has been seen but NOT consumed; nesting is tracked so block
 * comments can be commented out wholesale. Newlines inside the comment are
 * consumed so line accounting stays correct.
 * Returns false if the comment is never closed. */
static bool skip_block_comment(Scanner* s, bool* had_newline) {
    *had_newline = false;
    advance(s); /* consume '#' */
    if (!match(s, '|')) {
        return true; /* not a block comment; caller handles line comment */
    }
    int depth = 1;
    while (depth > 0 && !is_at_end(s)) {
        char c = peek(s);
        advance(s);
        if (c == '\n') {
            *had_newline = true;
            s->line++;
            s->column = 1;
            s->line_start = s->current;
            continue;
        }
        if (c != '|' && c != '#') continue;
        /* Look for the two-character open/close sequences. */
        if (is_at_end(s)) break;
        char n = peek(s);
        if (c == '#' && n == '|') {
            advance(s);
            depth++;
        } else if (c == '|' && n == '#') {
            advance(s);
            depth--;
        }
    }
    return depth == 0;
}

static int current_line_indent(Scanner* s, bool* had_tab) {
    int indent = 0;
    *had_tab = false;
    for (const char* p = s->line_start; p < s->current; p++) {
        if (*p == ' ') {
            indent++;
        } else if (*p == '\t') {
            *had_tab = true;
            indent++;
        } else {
            break;
        }
    }
    return indent;
}

/* Skip horizontal whitespace (spaces, tabs) and comments.
 * Does NOT skip newlines. Returns false on an unterminated block comment. */
static bool skip_whitespace(Lexer* lexer) {
    Scanner* s = &lexer->scanner;
    for (;;) {
        char c = peek(s);
        switch (c) {
            case ' ':
            case '\t':
                advance(s);
                break;
            case '#':
                if (peek_next(s) == '|') {
                    /* Block comment: #| ... |# (nestable) */
                    bool had_newline;
                    if (!skip_block_comment(s, &had_newline)) return false;
                    if (had_newline && lexer->paren_depth == 0) {
                        bool had_tab;
                        lexer->pending_line_indent = current_line_indent(s, &had_tab);
                        lexer->comment_newline_pending = true;
                        return true;
                    }
                } else {
                    /* Skip to end of line (comment) */
                    while (!is_at_end(s) && peek(s) != '\n') {
                        advance(s);
                    }
                }
                break;
            default:
                return true;
        }
    }
}

/* ------------------------------------------------------------------ */
/*  Keyword recognition via trie                                       */
/* ------------------------------------------------------------------ */

static TokenType check_keyword(Scanner* s, int start, int length,
                                const char* rest, TokenType type) {
    if (s->current - s->start == start + length &&
        memcmp(s->start + start, rest, (size_t)length) == 0) {
        return type;
    }
    return TOKEN_IDENTIFIER;
}

static TokenType identifier_type(Scanner* s) {
    int word_len = (int)(s->current - s->start);
    if (word_len == 0) return TOKEN_IDENTIFIER;

    switch (s->start[0]) {
        case 'a': return check_keyword(s, 1, 2, "nd", TOKEN_AND);
        case 'd':
            if (word_len > 1) {
                switch (s->start[1]) {
                    case 'i':
                        if (word_len > 2) {
                            switch (s->start[2]) {
                                case 'c': return check_keyword(s, 1, 3, "ict", TOKEN_DICT_TYPE);
                                case 'g': return check_keyword(s, 1, 2, "ig", TOKEN_DIG);
                            }
                        }
                        break;
                }
            }
            break;
        case 'b':
            if (word_len > 1) {
                switch (s->start[1]) {
                    case 'a':
                        return check_keyword(s, 1, 3, "ark", TOKEN_BARK);
                    case 'o':
                        if (word_len > 2) {
                            switch (s->start[2]) {
                                case 'o': return check_keyword(s, 1, 3, "ool", TOKEN_BOOL_TYPE);
                                case 'n': return check_keyword(s, 1, 3, "one", TOKEN_BONE);
                            }
                        }
                        break;
                    case 'r': return check_keyword(s, 1, 4, "reed", TOKEN_BREED);
                }
            }
            break;
        case 'e':
            if (word_len > 1) {
                switch (s->start[1]) {
                    case 'l': return check_keyword(s, 1, 3, "lse", TOKEN_ELSE);
                    case 'n':
                        /* Disambiguate 'enum' (4) from other e-words. */
                        if (word_len == 4) return check_keyword(s, 1, 3, "num", TOKEN_ENUM);
                        break;
                    case 'r':
                        /* Disambiguate 'err' (3) from 'esniff'/'extends'. */
                        if (word_len == 3) return check_keyword(s, 1, 2, "rr", TOKEN_ERR);
                        break;
                    case 's': return check_keyword(s, 1, 5, "sniff", TOKEN_ESNIFF);
                    case 'x': return check_keyword(s, 1, 6, "xtends", TOKEN_EXTENDS);
                }
            }
            break;
        case 'f':
            if (word_len > 1) {
                switch (s->start[1]) {
                    case 'a': return check_keyword(s, 1, 4, "alse", TOKEN_FALSE);
                    case 'e': return check_keyword(s, 1, 4, "etch", TOKEN_FETCH);
                    case 'l': return check_keyword(s, 1, 4, "loat", TOKEN_FLOAT_TYPE);
                    case 'n': return check_keyword(s, 1, 1, "n", TOKEN_FN);
                    case 'r': return check_keyword(s, 1, 3, "rom", TOKEN_FROM);
                }
            }
            break;
        case 'i':
            if (word_len > 1) {
                switch (s->start[1]) {
                    case 'n':
                        /* Disambiguate: 'in' (length 2) vs 'int' (length 3) */
                        if (word_len == 2) return TOKEN_IN;
                        if (word_len == 3 && s->start[2] == 't') return TOKEN_INT_TYPE;
                        return TOKEN_IDENTIFIER;
                }
            }
            break;
        case 'l':
            if (word_len > 1) {
                switch (s->start[1]) {
                    case 'e': return check_keyword(s, 1, 2, "et", TOKEN_LET);
                    case 'o': return check_keyword(s, 1, 3, "oop", TOKEN_LOOP);
                }
            }
            break;
        case 'm':
            if (word_len > 1) {
                switch (s->start[1]) {
                    case 'u': return check_keyword(s, 1, 2, "ut", TOKEN_MUT);
                    case 'a': return check_keyword(s, 1, 5, "atrix", TOKEN_MATRIX_TYPE);
                }
            }
            break;
        case 'n':
            /* Disambiguate 'not' (3) from 'nothing' (7). */
            if (word_len == 3) return check_keyword(s, 1, 2, "ot", TOKEN_NOT);
            if (word_len == 7) return check_keyword(s, 1, 6, "othing", TOKEN_NOTHING);
            return TOKEN_IDENTIFIER;
        case 'o':
            if (word_len > 1) {
                switch (s->start[1]) {
                    case 'k': return check_keyword(s, 1, 1, "k", TOKEN_OK);
                    case 'r': return check_keyword(s, 1, 1, "r", TOKEN_OR);
                    case 'v': return check_keyword(s, 1, 7, "verride", TOKEN_OVERRIDE);
                }
            }
            break;
        case 'p': return check_keyword(s, 1, 2, "aw", TOKEN_PAW);
        case 'r': return check_keyword(s, 1, 7, "etrieve", TOKEN_RETRIEVE);
        case 's':
            if (word_len > 1) {
                switch (s->start[1]) {
                    case 'e': return check_keyword(s, 1, 2, "et", TOKEN_SET_TYPE);
                    case 'i': return check_keyword(s, 1, 2, "it", TOKEN_SIT);
                    case 'n':
                        /* Disambiguate 'sniff' (5) from 'snag' (4). */
                        if (word_len > 2) {
                            switch (s->start[2]) {
                                case 'i': return check_keyword(s, 1, 4, "niff", TOKEN_SNIFF);
                                case 'a': return check_keyword(s, 1, 3, "nag", TOKEN_SNAG);
                            }
                        }
                        break;
                    case 'o': return check_keyword(s, 1, 8, "omething", TOKEN_SOMETHING);
                    case 'u': return check_keyword(s, 1, 4, "uper", TOKEN_SUPER);
                    case 't':
                        if (word_len > 2) {
                            switch (s->start[2]) {
                                case 'a': return check_keyword(s, 1, 3, "tay", TOKEN_STAY);
                                case 'r': return check_keyword(s, 1, 2, "tr", TOKEN_STR_TYPE);
                            }
                        }
                        break;
                }
            }
            break;
        case 't':
            if (word_len > 1) {
                switch (s->start[1]) {
                    case 'r':
                        if (word_len > 2) {
                            switch (s->start[2]) {
                                case 'i': return check_keyword(s, 1, 4, "rick", TOKEN_TRICK);
                                case 'u': return check_keyword(s, 1, 3, "rue", TOKEN_TRUE);
                            }
                        }
                        break;
                }
            }
            break;
    }
    return TOKEN_IDENTIFIER;
}

/* ------------------------------------------------------------------ */
/*  Identifier / keyword scanning                                      */
/* ------------------------------------------------------------------ */

static Token scan_identifier(Scanner* s) {
    while (is_alpha(peek(s)) || is_digit(peek(s))) {
        advance(s);
    }
    return make_token(s, identifier_type(s));
}

/* ------------------------------------------------------------------ */
/*  Number scanning                                                    */
/* ------------------------------------------------------------------ */

static Token scan_number(Scanner* s) {
    /* Check for hex or binary prefix: 0x... or 0b... */
    if (s->start[0] == '0' && (s->current - s->start) == 1) {
        char next = peek(s);
        if (next == 'x' || next == 'X') {
            advance(s); /* consume 'x'/'X' */
            if (!is_hex_digit(peek(s))) {
                return error_token(s, "expected hex digit after '0x'");
            }
            while (is_hex_digit(peek(s))) {
                advance(s);
            }
            return make_token(s, TOKEN_INT_LITERAL);
        }
        if (next == 'b' || next == 'B') {
            advance(s); /* consume 'b'/'B' */
            if (!is_binary_digit(peek(s))) {
                return error_token(s, "expected binary digit after '0b'");
            }
            while (is_binary_digit(peek(s))) {
                advance(s);
            }
            return make_token(s, TOKEN_INT_LITERAL);
        }
    }

    /* Scan remaining decimal digits */
    while (is_digit(peek(s))) {
        advance(s);
    }

    bool is_float = false;

    /* Fractional part: '.' followed by a digit */
    if (peek(s) == '.' && is_digit(peek_next(s))) {
        is_float = true;
        advance(s); /* consume '.' */
        while (is_digit(peek(s))) {
            advance(s);
        }
    }

    /* Exponent part: e/E [+/-] digits (e.g. 1e10, 1.5e-3, 2E+8) */
    if (peek(s) == 'e' || peek(s) == 'E') {
        char after = peek_next(s);
        if (is_digit(after) || after == '+' || after == '-') {
            is_float = true;
            advance(s); /* consume 'e'/'E' */
            if (peek(s) == '+' || peek(s) == '-') {
                advance(s);
            }
            if (!is_digit(peek(s))) {
                return error_token(s, "expected digit in float exponent");
            }
            while (is_digit(peek(s))) {
                advance(s);
            }
        }
    }

    return make_token(s, is_float ? TOKEN_FLOAT_LITERAL : TOKEN_INT_LITERAL);
}

/* ------------------------------------------------------------------ */
/*  String scanning                                                    */
/* ------------------------------------------------------------------ */

/* Validate and skip one escape sequence (backslash already consumed).
 * Returns true on success, false on invalid escape. */
static bool validate_escape(Scanner* s) {
    if (is_at_end(s)) return false;
    char c = advance(s);
    switch (c) {
        case 'n': case 't': case '\\': case '"':
        case '0': case 'r':
            return true;
        case 'u': {
            /* Expect exactly 4 hex digits */
            for (int i = 0; i < 4; i++) {
                if (is_at_end(s) || !is_hex_digit(peek(s))) return false;
                advance(s);
            }
            return true;
        }
        case 'U': {
            /* Expect exactly 8 hex digits */
            for (int i = 0; i < 8; i++) {
                if (is_at_end(s) || !is_hex_digit(peek(s))) return false;
                advance(s);
            }
            return true;
        }
        default:
            return false;
    }
}

static Token scan_string(Scanner* s) {
    /* Opening '"' already consumed. Check for triple-quote. */
    if (peek(s) == '"' && peek_next(s) == '"') {
        /* Triple-quote (multiline string) """...""" */
        advance(s); /* consume second " */
        advance(s); /* consume third " */

        /* Save token-start position metadata. Newlines inside the string
         * will update s->line / s->line_start for correct *subsequent*
         * scanning, but the token itself should report the opening """. */
        int start_line = s->line;
        const char* start_line_start = s->line_start;

        while (!is_at_end(s)) {
            if (peek(s) == '\n') {
                s->line++;
                s->column = 0; /* advance will set to 1 */
                s->line_start = s->current + 1;
                advance(s);
                continue;
            }
            if (peek(s) == '"' && peek_next(s) == '"') {
                /* Safe to read current[2]: we know current[0] and current[1]
                 * are both '"', so current[2] is at worst '\0'. */
                if (s->current[2] == '"') {
                    advance(s); /* first " */
                    advance(s); /* second " */
                    advance(s); /* third " */
                    /* Build token manually with saved position metadata */
                    Token token;
                    token.type = TOKEN_MULTILINE_STRING;
                    token.start = s->start;
                    token.length = (int)(s->current - s->start);
                    token.line = start_line;
                    token.column = (int)(s->start - start_line_start) + 1;
                    return token;
                }
            }
            advance(s);
        }
        return error_token(s, "unterminated multi-line string");
    }

    /* Regular string "..." */
    while (!is_at_end(s) && peek(s) != '"') {
        if (peek(s) == '\n') {
            /* Newline inside regular string is an error */
            return error_token(s, "unterminated string");
        }
        if (peek(s) == '\\') {
            advance(s); /* consume backslash */
            if (!validate_escape(s)) {
                return error_token(s, "invalid escape sequence");
            }
            continue;
        }
        advance(s);
    }

    if (is_at_end(s)) {
        return error_token(s, "unterminated string");
    }

    /* Consume closing quote */
    advance(s);
    return make_token(s, TOKEN_STRING);
}

/* Scan a raw string: r"..." -- no escape processing. */
static Token scan_raw_string(Scanner* s) {
    /* 'r' and opening '"' already consumed */
    while (!is_at_end(s) && peek(s) != '"') {
        if (peek(s) == '\n') {
            return error_token(s, "unterminated raw string");
        }
        advance(s);
    }
    if (is_at_end(s)) {
        return error_token(s, "unterminated raw string");
    }
    advance(s); /* consume closing " */
    return make_token(s, TOKEN_RAW_STRING);
}

/* Scan an f-string: f"..." -- tokenize as single token.
 * Inside {…} interpolation blocks we must track brace depth and skip
 * over nested string literals so that characters like '"' and ',' inside
 * an expression such as  f"...{arr.join(", ")}..."  do not prematurely
 * end the f-string token or confuse the outer parser. */
static Token scan_fstring(Scanner* s) {
    /* 'f' and opening '"' already consumed */
    while (!is_at_end(s) && peek(s) != '"') {
        if (peek(s) == '\n') {
            return error_token(s, "unterminated f-string");
        }
        if (peek(s) == '\\') {
            advance(s); /* consume backslash */
            if (!is_at_end(s)) advance(s); /* consume escaped char */
            continue;
        }
        if (peek(s) == '{') {
            /* Enter interpolation block — track brace depth */
            advance(s); /* consume '{' */
            /* Handle escaped {{ (literal brace) */
            if (!is_at_end(s) && peek(s) == '{') {
                advance(s); /* consume second '{' */
                continue;
            }
            int depth = 1;
            while (!is_at_end(s) && depth > 0) {
                char c = peek(s);
                if (c == '{') {
                    depth++;
                    advance(s);
                } else if (c == '}') {
                    depth--;
                    advance(s);
                } else if (c == '"') {
                    /* Skip over nested string literal inside the expression */
                    advance(s); /* consume opening '"' */
                    while (!is_at_end(s) && peek(s) != '"') {
                        if (peek(s) == '\\') {
                            advance(s); /* consume backslash */
                            if (!is_at_end(s)) advance(s);
                            continue;
                        }
                        if (peek(s) == '\n') break; /* malformed */
                        advance(s);
                    }
                    if (!is_at_end(s) && peek(s) == '"') {
                        advance(s); /* consume closing '"' */
                    }
                } else if (c == '\'' ) {
                    /* Skip over single-quoted string if ever supported */
                    advance(s);
                    while (!is_at_end(s) && peek(s) != '\'') {
                        if (peek(s) == '\\') {
                            advance(s);
                            if (!is_at_end(s)) advance(s);
                            continue;
                        }
                        if (peek(s) == '\n') break;
                        advance(s);
                    }
                    if (!is_at_end(s) && peek(s) == '\'') {
                        advance(s);
                    }
                } else {
                    advance(s);
                }
            }
            continue; /* depth == 0: '}' already consumed, back to outer loop */
        }
        advance(s);
    }
    if (is_at_end(s)) {
        return error_token(s, "unterminated f-string");
    }
    advance(s); /* consume closing " */
    return make_token(s, TOKEN_FSTRING);
}

/* ------------------------------------------------------------------ */
/*  Main scan dispatch (flat tokens only -- no indentation logic)      */
/* ------------------------------------------------------------------ */

static Token scan_token(Lexer* lexer) {
    Scanner* s = &lexer->scanner;

scan_restart:
    if (!skip_whitespace(lexer)) {
        lexer->last_type = TOKEN_ERROR;
        return error_token_at(
            "unterminated block comment (missing '|#')", s->line, 1);
    }
    if (lexer->comment_newline_pending) {
        lexer->comment_newline_pending = false;
        s->start = s->current;
        return make_indent_token(s, TOKEN_NEWLINE);
    }
    s->start = s->current;

    if (is_at_end(s)) {
        /* Emit synthetic newline before EOF if source had content and
         * the last token was not already a newline. This ensures every
         * logical line is terminated for the indentation algorithm. */
        if (!lexer->eof_newline_emitted && s->current != s->source &&
            lexer->last_type != TOKEN_EOF &&
            lexer->last_type != TOKEN_NEWLINE &&
            lexer->last_type != TOKEN_DEDENT) {
            lexer->eof_newline_emitted = true;
            return make_token(s, TOKEN_NEWLINE);
        }
        return make_token(s, TOKEN_EOF);
    }

    char c = advance(s);

    /* Newline handling */
    if (c == '\n') {
        s->line++;
        s->column = 1;
        s->line_start = s->current;
        /* Inside parens/brackets/braces: suppress newlines */
        if (lexer->paren_depth > 0) {
            /* Recurse to get the next real token, skipping this newline */
            goto scan_restart;
        }
        return make_token(s, TOKEN_NEWLINE);
    }
    if (c == '\r') {
        if (peek(s) == '\n') {
            advance(s); /* consume \n of \r\n */
        }
        s->line++;
        s->column = 1;
        s->line_start = s->current;
        if (lexer->paren_depth > 0) {
            goto scan_restart;
        }
        return make_token(s, TOKEN_NEWLINE);
    }

    /* Identifiers and keywords */
    if (is_alpha(c)) {
        /* Check for raw string prefix: single 'r' followed by '"' */
        if (c == 'r' && peek(s) == '"') {
            advance(s); /* consume '"' */
            return scan_raw_string(s);
        }
        /* Check for f-string prefix: single 'f' followed by '"' */
        if (c == 'f' && peek(s) == '"') {
            advance(s); /* consume '"' */
            return scan_fstring(s);
        }
        return scan_identifier(s);
    }

    /* Number literals */
    if (is_digit(c)) {
        return scan_number(s);
    }

    /* Single and multi-character tokens */
    switch (c) {
        case '(':
            lexer->paren_depth++;
            return make_token(s, TOKEN_LEFT_PAREN);
        case ')':
            if (lexer->paren_depth > 0) lexer->paren_depth--;
            return make_token(s, TOKEN_RIGHT_PAREN);
        case '[':
            lexer->paren_depth++;
            return make_token(s, TOKEN_LEFT_BRACKET);
        case ']':
            if (lexer->paren_depth > 0) lexer->paren_depth--;
            return make_token(s, TOKEN_RIGHT_BRACKET);
        case '{':
            lexer->paren_depth++;
            return make_token(s, TOKEN_LEFT_BRACE);
        case '}':
            if (lexer->paren_depth > 0) lexer->paren_depth--;
            return make_token(s, TOKEN_RIGHT_BRACE);
        case ',': return make_token(s, TOKEN_COMMA);
        case ':': return make_token(s, TOKEN_COLON);
        case '+': return make_token(s, match(s, '=') ? TOKEN_PLUS_EQUAL : TOKEN_PLUS);
        case '-': return make_token(s, match(s, '=') ? TOKEN_MINUS_EQUAL : TOKEN_MINUS);
        case '*':
            if (match(s, '*')) {
                return make_token(s, match(s, '=') ? TOKEN_POW_EQUAL : TOKEN_POW);
            }
            return make_token(s, match(s, '=') ? TOKEN_STAR_EQUAL : TOKEN_STAR);
        case '/': return make_token(s, match(s, '=') ? TOKEN_SLASH_EQUAL : TOKEN_SLASH);
        case '%': return make_token(s, match(s, '=') ? TOKEN_PERCENT_EQUAL : TOKEN_PERCENT);
        case '&': return make_token(s, match(s, '=') ? TOKEN_AMP_EQUAL : TOKEN_AMP);
        case '|':
            /* Check '=' first (|=), then '>' (|>), else bare '|'. Only forms
             * |> when '>' immediately follows, so `12 | 10` stays TOKEN_PIPE. */
            if (match(s, '=')) return make_token(s, TOKEN_PIPE_EQUAL);
            if (match(s, '>')) return make_token(s, TOKEN_PIPE_ARROW);
            return make_token(s, TOKEN_PIPE);
        case '^': return make_token(s, match(s, '=') ? TOKEN_CARET_EQUAL : TOKEN_CARET);
        case '~': return make_token(s, TOKEN_TILDE);

        case '.':
            if (match(s, '.')) return make_token(s, TOKEN_DOT_DOT);
            return make_token(s, TOKEN_DOT);

        case '=':
            if (match(s, '=')) return make_token(s, TOKEN_EQUAL_EQUAL);
            if (match(s, '>')) return make_token(s, TOKEN_FAT_ARROW);
            return make_token(s, TOKEN_EQUAL);

        case '!':
            if (match(s, '=')) return make_token(s, TOKEN_BANG_EQUAL);
            return error_token(s, "unexpected character '!'");

        case '<':
            if (match(s, '<')) {
                return make_token(s, match(s, '=') ? TOKEN_SHL_EQUAL : TOKEN_SHL);
            }
            if (match(s, '=')) return make_token(s, TOKEN_LESS_EQUAL);
            return make_token(s, TOKEN_LESS);

        case '>':
            if (match(s, '>')) {
                return make_token(s, match(s, '=') ? TOKEN_SHR_EQUAL : TOKEN_SHR);
            }
            if (match(s, '=')) return make_token(s, TOKEN_GREATER_EQUAL);
            return make_token(s, TOKEN_GREATER);

        case '"':
            return scan_string(s);
    }

    return error_token(s, "unexpected character");
}

/* ------------------------------------------------------------------ */
/*  Indentation processing                                             */
/* ------------------------------------------------------------------ */

/* Measure the number of leading spaces at the current position.
 * If a tab is found, sets *had_tab to true.
 * Advances the scanner past the measured whitespace. */
static int measure_indentation(Scanner* s, bool* had_tab) {
    int spaces = 0;
    *had_tab = false;
    while (!is_at_end(s)) {
        if (*s->current == ' ') {
            s->current++;
            s->column++;
            spaces++;
        } else if (*s->current == '\t') {
            *had_tab = true;
            s->current++;
            s->column++;
            spaces++; /* treat tab as single space for recovery */
        } else {
            break;
        }
    }
    return spaces;
}

/* Process the measured indentation level against the indent stack.
 * Returns a Token: TOKEN_INDENT, TOKEN_DEDENT, or TOKEN_ERROR.
 * If indentation is unchanged, returns a sentinel with type TOKEN_EOF
 * to signal "no indentation token needed". */
static Token handle_indentation(Lexer* lexer, int indent) {
    Scanner* s = &lexer->scanner;
    int stack_top = lexer->indent_stack[lexer->indent_depth];

    if (indent > stack_top) {
        /* Indent must be exactly stack_top + 4 */
        if (indent != stack_top + 4) {
            return error_token_at(
                "indentation must be exactly 4 spaces per level",
                s->line, 1);
        }
        /* Push new level */
        if (lexer->indent_depth + 1 >= MAX_INDENT_LEVELS) {
            return error_token_at( "too many indentation levels",
                                  s->line, 1);
        }
        lexer->indent_depth++;
        lexer->indent_stack[lexer->indent_depth] = indent;
        s->start = s->current;
        return make_indent_token(s, TOKEN_INDENT);
    } else if (indent < stack_top) {
        /* Pop levels until we match */
        int dedents = 0;
        while (lexer->indent_depth > 0 &&
               lexer->indent_stack[lexer->indent_depth] > indent) {
            lexer->indent_depth--;
            dedents++;
        }
        /* Check that we landed on an existing level */
        if (lexer->indent_stack[lexer->indent_depth] != indent) {
            return error_token_at(
                "dedent does not match any outer indentation level",
                s->line, 1);
        }
        /* First DEDENT is returned directly, rest via pending_dedents */
        lexer->pending_dedents = dedents - 1;
        return make_indent_token(s, TOKEN_DEDENT);
    }

    /* indent == stack_top: no change. Return sentinel (TOKEN_EOF signals "no token"). */
    return make_indent_token(s, TOKEN_EOF);
}

/* ------------------------------------------------------------------ */
/*  Public API                                                         */
/* ------------------------------------------------------------------ */

void init_lexer(Lexer* lexer, const char* source) {
    lexer->scanner.start = source;
    lexer->scanner.current = source;
    lexer->scanner.source = source;
    lexer->scanner.line_start = source;
    lexer->scanner.line = 1;
    lexer->scanner.column = 1;
    lexer->indent_stack[0] = 0;
    lexer->indent_depth = 0;
    lexer->pending_dedents = 0;
    lexer->at_line_start = true;
    lexer->paren_depth = 0;
    lexer->comment_newline_pending = false;
    lexer->pending_line_indent = -1;
    lexer->eof_newline_emitted = false;
    lexer->last_type = TOKEN_EOF; /* sentinel: no token emitted yet */
}

Token next_token(Lexer* lexer) {
    Scanner* s = &lexer->scanner;

    /* 1. If there are pending DEDENTs, return one immediately. */
    if (lexer->pending_dedents > 0) {
        lexer->pending_dedents--;
        lexer->last_type = TOKEN_DEDENT;
        return make_indent_token(s, TOKEN_DEDENT);
    }

    /* 2. If at the start of a line and not inside parens, process indentation. */
    if (lexer->at_line_start && lexer->paren_depth == 0) {
        lexer->at_line_start = false;

        /* Measure indentation (spaces). A multiline block comment may have
         * consumed the beginning of this physical line already. */
        bool had_tab = false;
        int indent;
        if (lexer->pending_line_indent >= 0) {
            indent = lexer->pending_line_indent;
            lexer->pending_line_indent = -1;
            while (!is_at_end(s) && (peek(s) == ' ' || peek(s) == '\t')) {
                if (peek(s) == '\t') had_tab = true;
                advance(s);
            }
        } else {
            indent = measure_indentation(s, &had_tab);
        }

        if (had_tab) {
            /* Emit error for tab character, but continue scanning */
            lexer->last_type = TOKEN_ERROR;
            return error_token_at(
                "tab character found, Pepper uses spaces", s->line, 1);
        }

        /* Peek at what follows the indentation */
        if (!is_at_end(s) && peek(s) == '\n') {
            /* Blank line: skip it (don't touch indent stack).
             * Consume the newline and set at_line_start for next line. */
            s->start = s->current;
            advance(s); /* consume \n */
            s->line++;
            s->column = 1;
            s->line_start = s->current;
            lexer->at_line_start = true;
            /* Recurse to process next line */
            return next_token(lexer);
        }
        if (!is_at_end(s) && peek(s) == '\r') {
            /* Blank line (CRLF) */
            s->start = s->current;
            advance(s);
            if (!is_at_end(s) && peek(s) == '\n') advance(s);
            s->line++;
            s->column = 1;
            s->line_start = s->current;
            lexer->at_line_start = true;
            return next_token(lexer);
        }
        if (is_at_end(s)) {
            /* End of file at start of line -- treat as blank, fall through to EOF handling */
            /* Don't process indentation -- just let scan_token handle EOF */
        } else if (peek(s) == '#' && peek_next(s) != '|') {
            /* Comment-only line: skip to end of line, don't touch indent stack */
            while (!is_at_end(s) && peek(s) != '\n') {
                advance(s);
            }
            if (!is_at_end(s)) {
                advance(s); /* consume \n */
                s->line++;
                s->column = 1;
                s->line_start = s->current;
            }
            lexer->at_line_start = true;
            return next_token(lexer);
        } else {
            while (peek(s) == '#' && peek_next(s) == '|') {
                bool had_newline;
                if (!skip_block_comment(s, &had_newline)) {
                    lexer->last_type = TOKEN_ERROR;
                    return error_token_at(
                        "unterminated block comment (missing '|#')",
                        s->line, 1);
                }
                if (had_newline) {
                    indent = current_line_indent(s, &had_tab);
                }
                while (!is_at_end(s) && (peek(s) == ' ' || peek(s) == '\t')) {
                    if (peek(s) == '\t') had_tab = true;
                    advance(s);
                }
                if (had_tab) {
                    lexer->last_type = TOKEN_ERROR;
                    return error_token_at(
                        "tab character found, Pepper uses spaces", s->line, 1);
                }
                if (is_at_end(s) || peek(s) == '\n' ||
                    (peek(s) == '#' && peek_next(s) != '|')) {
                    while (!is_at_end(s) && peek(s) != '\n') advance(s);
                    if (!is_at_end(s)) {
                        advance(s);
                        s->line++;
                        s->column = 1;
                        s->line_start = s->current;
                    }
                    lexer->at_line_start = true;
                    return next_token(lexer);
                }
            }

            /* Real line -- process indentation */
            Token indent_tok = handle_indentation(lexer, indent);
            if (indent_tok.type == TOKEN_INDENT ||
                indent_tok.type == TOKEN_DEDENT ||
                indent_tok.type == TOKEN_ERROR) {
                lexer->last_type = indent_tok.type;
                /* For INDENT and ERROR, at_line_start stays false (already set above).
                 * For DEDENT, we're still at line start conceptually, but the
                 * next call handles any remaining pending_dedents or continues scanning. */
                return indent_tok;
            }
            /* Otherwise (sentinel EOF = no change), fall through to scan_token */
        }
    }

    /* 3. Scan the next flat token */
    Token token = scan_token(lexer);

    /* 4. EOF handling: flush remaining indentation before EOF */
    if (token.type == TOKEN_EOF && lexer->indent_depth > 0) {
        lexer->pending_dedents = lexer->indent_depth - 1;
        lexer->indent_depth = 0;
        lexer->last_type = TOKEN_DEDENT;
        return make_indent_token(s, TOKEN_DEDENT);
    }

    /* Track at_line_start for next call */
    if (token.type == TOKEN_NEWLINE) {
        lexer->at_line_start = true;
    } else if (token.type != TOKEN_EOF) {
        lexer->at_line_start = false;
    }

    lexer->last_type = token.type;
    return token;
}

/* ------------------------------------------------------------------ */
/*  Convenience: lex_all                                               */
/* ------------------------------------------------------------------ */

void lex_all(Lexer* lexer, Token** tokens, int* count, int* error_count) {
    int capacity = 64;
    int n = 0;
    int errors = 0;
    Token* arr = (Token*)malloc(sizeof(Token) * (size_t)capacity);
    if (!arr) {
        *tokens = NULL;
        *count = 0;
        *error_count = 0;
        return;
    }

    for (;;) {
        Token tok = next_token(lexer);
        if (n >= capacity) {
            capacity *= 2;
            Token* new_arr = (Token*)realloc(arr, sizeof(Token) * (size_t)capacity);
            if (!new_arr) {
                free(arr);
                *tokens = NULL;
                *count = 0;
                *error_count = 0;
                return;
            }
            arr = new_arr;
        }
        arr[n++] = tok;
        if (tok.type == TOKEN_ERROR) {
            errors++;
        }
        if (tok.type == TOKEN_EOF) {
            break;
        }
    }

    *tokens = arr;
    *count = n;
    *error_count = errors;
}

/* ------------------------------------------------------------------ */
/*  Error formatting                                                   */
/* ------------------------------------------------------------------ */

/* Find the end of the line containing position `pos` (not including newline). */
static const char* find_line_end(const char* pos) {
    const char* p = pos;
    while (*p != '\0' && *p != '\n' && *p != '\r') {
        p++;
    }
    return p;
}

int format_lex_error(const Token* error, const Lexer* lexer,
                     char* buf, int buf_size) {
    if (!error || !lexer || !buf || buf_size <= 0) return 0;
    if (error->type != TOKEN_ERROR) return 0;

    /* Extract the error message from the token */
    const char* message = error->start;
    int msg_len = error->length;

    int line = error->line;
    int col = error->column;

    /* Find the source line for context.
     * We use the lexer's scanner.source and walk to the error's line. */
    const char* src = lexer->scanner.source;
    const char* line_ptr = src;
    int current_line = 1;
    while (current_line < line && *line_ptr != '\0') {
        if (*line_ptr == '\n') {
            current_line++;
        }
        line_ptr++;
    }
    /* line_ptr now points to the start of the error's line */
    const char* line_end = find_line_end(line_ptr);
    int line_len = (int)(line_end - line_ptr);

    /* Count digits in line number for alignment */
    int line_digits = 0;
    { int tmp = line; while (tmp > 0) { line_digits++; tmp /= 10; } }
    if (line_digits == 0) line_digits = 1;

    /* Prefix for source line: "N | " has (line_digits + 3) characters.
     * Prefix for gutter lines: pad to same width + "| ". */
    int prefix_width = line_digits + 3; /* e.g., "1 | " = 4 chars */

    /* Format:
     * error: <message>
     *  --> line N, column C
     *   |
     * N | <source line>
     *   |   ^
     */
    int written = snprintf(buf, (size_t)buf_size,
        "error: %.*s\n"
        " --> line %d, column %d\n"
        "%*s|\n"
        "%d | %.*s\n"
        "%*s|",
        msg_len, message,
        line, col,
        line_digits + 1, "",    /* gutter: spaces + | */
        line, line_len, line_ptr,
        line_digits + 1, "");   /* caret line: spaces + | */

    if (written < 0 || written >= buf_size) return written;

    /* Add spaces for the caret. The source line content starts at column 1,
     * which is (prefix_width) chars from the left. We need to add a space
     * after | and then (col - 1) more spaces to reach the error column. */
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

    (void)prefix_width;
    return pos;
}
