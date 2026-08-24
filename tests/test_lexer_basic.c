#include "unity.h"
#include "lexer/lexer.h"
#include "lexer/token.h"

void setUp(void) {}
void tearDown(void) {}

/* ---------- Helper ---------- */

static Token expect_token(Lexer* lexer, TokenType expected) {
    Token tok = next_token(lexer);
    TEST_ASSERT_EQUAL_INT_MESSAGE(expected, tok.type,
        token_type_name(expected));
    return tok;
}

/* ---------- Keyword tests ---------- */

void test_keyword_bark(void) {
    Lexer l; init_lexer(&l, "bark");
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_retrieve(void) {
    Lexer l; init_lexer(&l, "retrieve");
    expect_token(&l, TOKEN_RETRIEVE);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_fetch(void) {
    Lexer l; init_lexer(&l, "fetch");
    expect_token(&l, TOKEN_FETCH);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_sit(void) {
    Lexer l; init_lexer(&l, "sit");
    expect_token(&l, TOKEN_SIT);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_stay(void) {
    Lexer l; init_lexer(&l, "stay");
    expect_token(&l, TOKEN_STAY);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_loop(void) {
    Lexer l; init_lexer(&l, "loop");
    expect_token(&l, TOKEN_LOOP);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_sniff(void) {
    Lexer l; init_lexer(&l, "sniff");
    expect_token(&l, TOKEN_SNIFF);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_esniff(void) {
    Lexer l; init_lexer(&l, "esniff");
    expect_token(&l, TOKEN_ESNIFF);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_else(void) {
    Lexer l; init_lexer(&l, "else");
    expect_token(&l, TOKEN_ELSE);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_true(void) {
    Lexer l; init_lexer(&l, "true");
    expect_token(&l, TOKEN_TRUE);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_false(void) {
    Lexer l; init_lexer(&l, "false");
    expect_token(&l, TOKEN_FALSE);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_breed(void) {
    Lexer l; init_lexer(&l, "breed");
    expect_token(&l, TOKEN_BREED);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_enum(void) {
    Lexer l; init_lexer(&l, "enum");
    expect_token(&l, TOKEN_ENUM);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_fn(void) {
    Lexer l; init_lexer(&l, "fn");
    expect_token(&l, TOKEN_FN);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_let(void) {
    Lexer l; init_lexer(&l, "let");
    expect_token(&l, TOKEN_LET);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_mut(void) {
    Lexer l; init_lexer(&l, "mut");
    expect_token(&l, TOKEN_MUT);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_and(void) {
    Lexer l; init_lexer(&l, "and");
    expect_token(&l, TOKEN_AND);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_or(void) {
    Lexer l; init_lexer(&l, "or");
    expect_token(&l, TOKEN_OR);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_not(void) {
    Lexer l; init_lexer(&l, "not");
    expect_token(&l, TOKEN_NOT);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_in(void) {
    Lexer l; init_lexer(&l, "in");
    expect_token(&l, TOKEN_IN);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_int_type(void) {
    Lexer l; init_lexer(&l, "int");
    expect_token(&l, TOKEN_INT_TYPE);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_float_type(void) {
    Lexer l; init_lexer(&l, "float");
    expect_token(&l, TOKEN_FLOAT_TYPE);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_str_type(void) {
    Lexer l; init_lexer(&l, "str");
    expect_token(&l, TOKEN_STR_TYPE);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_bool_type(void) {
    Lexer l; init_lexer(&l, "bool");
    expect_token(&l, TOKEN_BOOL_TYPE);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

/* ---------- in vs int disambiguation ---------- */

void test_in_vs_int(void) {
    Lexer l; init_lexer(&l, "in int");
    expect_token(&l, TOKEN_IN);
    expect_token(&l, TOKEN_INT_TYPE);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

/* ---------- Error-handling keyword tests ---------- */

void test_keyword_ok(void) {
    Lexer l; init_lexer(&l, "ok");
    expect_token(&l, TOKEN_OK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_err(void) {
    Lexer l; init_lexer(&l, "err");
    expect_token(&l, TOKEN_ERR);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_legacy_result_names_are_identifiers(void) {
    Lexer l; init_lexer(&l, "good bad");
    expect_token(&l, TOKEN_IDENTIFIER);
    expect_token(&l, TOKEN_IDENTIFIER);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_something(void) {
    Lexer l; init_lexer(&l, "something");
    expect_token(&l, TOKEN_SOMETHING);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_nothing(void) {
    Lexer l; init_lexer(&l, "nothing");
    expect_token(&l, TOKEN_NOTHING);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_keyword_snag(void) {
    Lexer l; init_lexer(&l, "snag");
    expect_token(&l, TOKEN_SNAG);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

/* Disambiguation: new keywords must not shadow existing ones sharing a prefix. */
void test_err_vs_bark(void) {
    Lexer l; init_lexer(&l, "err err bark");
    expect_token(&l, TOKEN_ERR);
    expect_token(&l, TOKEN_ERR);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_snag_vs_sniff(void) {
    Lexer l; init_lexer(&l, "snag sniff");
    expect_token(&l, TOKEN_SNAG);
    expect_token(&l, TOKEN_SNIFF);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_not_vs_nothing(void) {
    Lexer l; init_lexer(&l, "not nothing");
    expect_token(&l, TOKEN_NOT);
    expect_token(&l, TOKEN_NOTHING);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

/* result and maybe are NOT reserved — they stay identifiers (recognized as type
 * constructors only contextually by the parser), so existing code using `result`
 * as a variable name keeps working. */
void test_result_maybe_are_identifiers(void) {
    Lexer l; init_lexer(&l, "result maybe");
    expect_token(&l, TOKEN_IDENTIFIER);
    expect_token(&l, TOKEN_IDENTIFIER);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

/* Keyword prefixes are still identifiers (e.g. "okay", "errors"). */
void test_keyword_prefix_okay(void) {
    Lexer l; init_lexer(&l, "okay error nothings orca");
    expect_token(&l, TOKEN_IDENTIFIER);
    expect_token(&l, TOKEN_IDENTIFIER);
    expect_token(&l, TOKEN_IDENTIFIER);
    expect_token(&l, TOKEN_IDENTIFIER);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

/* ---------- Identifier tests ---------- */

void test_identifier_simple(void) {
    Lexer l; init_lexer(&l, "foo");
    Token tok = expect_token(&l, TOKEN_IDENTIFIER);
    TEST_ASSERT_EQUAL_INT(3, tok.length);
}

void test_identifier_underscore(void) {
    Lexer l; init_lexer(&l, "_bar");
    Token tok = expect_token(&l, TOKEN_IDENTIFIER);
    TEST_ASSERT_EQUAL_INT(4, tok.length);
}

void test_identifier_alphanumeric(void) {
    Lexer l; init_lexer(&l, "x123");
    Token tok = expect_token(&l, TOKEN_IDENTIFIER);
    TEST_ASSERT_EQUAL_INT(4, tok.length);
}

void test_keyword_prefix_is_identifier(void) {
    /* "sniffing" should be TOKEN_IDENTIFIER, not TOKEN_SNIFF */
    Lexer l; init_lexer(&l, "sniffing");
    Token tok = expect_token(&l, TOKEN_IDENTIFIER);
    TEST_ASSERT_EQUAL_INT(8, tok.length);
}

void test_keyword_prefix_barking(void) {
    Lexer l; init_lexer(&l, "barking");
    Token tok = expect_token(&l, TOKEN_IDENTIFIER);
    TEST_ASSERT_EQUAL_INT(7, tok.length);
}

/* ---------- Single-char operator tests ---------- */

void test_operators_single_char(void) {
    Lexer l; init_lexer(&l, "+-*/%");
    expect_token(&l, TOKEN_PLUS);
    expect_token(&l, TOKEN_MINUS);
    expect_token(&l, TOKEN_STAR);
    expect_token(&l, TOKEN_SLASH);
    expect_token(&l, TOKEN_PERCENT);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_power_operator_disambiguation(void) {
    Lexer l; init_lexer(&l, "* *= ** **=");
    expect_token(&l, TOKEN_STAR);
    expect_token(&l, TOKEN_STAR_EQUAL);
    expect_token(&l, TOKEN_POW);
    expect_token(&l, TOKEN_POW_EQUAL);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_brackets_and_parens(void) {
    Lexer l; init_lexer(&l, "()[]{}");
    expect_token(&l, TOKEN_LEFT_PAREN);
    expect_token(&l, TOKEN_RIGHT_PAREN);
    expect_token(&l, TOKEN_LEFT_BRACKET);
    expect_token(&l, TOKEN_RIGHT_BRACKET);
    expect_token(&l, TOKEN_LEFT_BRACE);
    expect_token(&l, TOKEN_RIGHT_BRACE);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_punctuation(void) {
    Lexer l; init_lexer(&l, ",:.");
    expect_token(&l, TOKEN_COMMA);
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_DOT);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

/* ---------- Two-char operator tests ---------- */

void test_equal_equal(void) {
    Lexer l; init_lexer(&l, "==");
    expect_token(&l, TOKEN_EQUAL_EQUAL);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

/* => (lambda arrow) must not cannibalize = or ==. */
void test_fat_arrow(void) {
    Lexer l; init_lexer(&l, "= == =>");
    expect_token(&l, TOKEN_EQUAL);
    expect_token(&l, TOKEN_EQUAL_EQUAL);
    expect_token(&l, TOKEN_FAT_ARROW);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_pipe_arrow(void) {
    Lexer l; init_lexer(&l, "|>");
    expect_token(&l, TOKEN_PIPE_ARROW);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

/* |> must not cannibalize bare | (bitwise or) or |= (compound assign). */
void test_pipe_disambiguation(void) {
    Lexer l; init_lexer(&l, "| |= |> 12 | 10");
    expect_token(&l, TOKEN_PIPE);        /* bare | */
    expect_token(&l, TOKEN_PIPE_EQUAL);  /* |= */
    expect_token(&l, TOKEN_PIPE_ARROW);  /* |> */
    expect_token(&l, TOKEN_INT_LITERAL); /* 12 */
    expect_token(&l, TOKEN_PIPE);        /* spaced | stays bitwise-or */
    expect_token(&l, TOKEN_INT_LITERAL); /* 10 */
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_bang_equal(void) {
    Lexer l; init_lexer(&l, "!=");
    expect_token(&l, TOKEN_BANG_EQUAL);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_less_equal(void) {
    Lexer l; init_lexer(&l, "<=");
    expect_token(&l, TOKEN_LESS_EQUAL);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_greater_equal(void) {
    Lexer l; init_lexer(&l, ">=");
    expect_token(&l, TOKEN_GREATER_EQUAL);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_dot_dot(void) {
    Lexer l; init_lexer(&l, "..");
    expect_token(&l, TOKEN_DOT_DOT);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_equal_alone(void) {
    Lexer l; init_lexer(&l, "=");
    expect_token(&l, TOKEN_EQUAL);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_less_alone(void) {
    Lexer l; init_lexer(&l, "<");
    expect_token(&l, TOKEN_LESS);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_greater_alone(void) {
    Lexer l; init_lexer(&l, ">");
    expect_token(&l, TOKEN_GREATER);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

/* ---------- Comment tests ---------- */

void test_comment_inline(void) {
    Lexer l; init_lexer(&l, "bark # comment\nbark");
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_comment_only_line(void) {
    /* Comment-only lines are consumed during indentation processing.
     * No tokens emitted -- just EOF. (Updated for Plan 03 indentation.) */
    Lexer l; init_lexer(&l, "# just a comment\n");
    expect_token(&l, TOKEN_EOF);
}

void test_comment_at_eof(void) {
    /* Comment without trailing newline -- consumed during indentation processing.
     * (Updated for Plan 03 indentation.) */
    Lexer l; init_lexer(&l, "# comment at end");
    expect_token(&l, TOKEN_EOF);
}

void test_block_comment_nested_inline(void) {
    Lexer l; init_lexer(&l,
        "bark #| outer #| nested |# done |#\nbark");
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_block_comment_multiline_preserves_newline(void) {
    Lexer l; init_lexer(&l,
        "bark #| first\nsecond #| nested |#\n|# bark");
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_block_comment_closing_line_keeps_indentation(void) {
    Lexer l; init_lexer(&l,
        "sniff true:\n"
        "    #| first\n"
        "    second |# bark\n"
        "bark");
    expect_token(&l, TOKEN_SNIFF);
    expect_token(&l, TOKEN_TRUE);
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_DEDENT);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_block_comment_newline_suppressed_in_group(void) {
    Lexer l; init_lexer(&l, "bark(1 + #| note\n|# 2)");
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_LEFT_PAREN);
    expect_token(&l, TOKEN_INT_LITERAL);
    expect_token(&l, TOKEN_PLUS);
    expect_token(&l, TOKEN_INT_LITERAL);
    expect_token(&l, TOKEN_RIGHT_PAREN);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_block_comment_only_file(void) {
    Lexer l; init_lexer(&l, "#| outer\n#| nested |#\n|#");
    expect_token(&l, TOKEN_EOF);
}

/* ---------- EOF tests ---------- */

void test_empty_source(void) {
    Lexer l; init_lexer(&l, "");
    expect_token(&l, TOKEN_EOF);
}

void test_eof_repeated(void) {
    Lexer l; init_lexer(&l, "");
    expect_token(&l, TOKEN_EOF);
    /* Calling next_token again should keep returning EOF */
    expect_token(&l, TOKEN_EOF);
}

/* ---------- Newline tests ---------- */

void test_newline_basic(void) {
    Lexer l; init_lexer(&l, "a\nb");
    expect_token(&l, TOKEN_IDENTIFIER);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_IDENTIFIER);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_crlf_newline(void) {
    Lexer l; init_lexer(&l, "a\r\nb");
    expect_token(&l, TOKEN_IDENTIFIER);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_IDENTIFIER);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

/* ---------- Mixed expression tests ---------- */

void test_mixed_let_assignment(void) {
    Lexer l; init_lexer(&l, "let x = 42\n");
    expect_token(&l, TOKEN_LET);
    expect_token(&l, TOKEN_IDENTIFIER);
    expect_token(&l, TOKEN_EQUAL);
    expect_token(&l, TOKEN_INT_LITERAL);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_mixed_function_call(void) {
    Lexer l; init_lexer(&l, "bark(x + 1)");
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_LEFT_PAREN);
    expect_token(&l, TOKEN_IDENTIFIER);
    expect_token(&l, TOKEN_PLUS);
    expect_token(&l, TOKEN_INT_LITERAL);
    expect_token(&l, TOKEN_RIGHT_PAREN);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_mixed_loop(void) {
    Lexer l; init_lexer(&l, "loop i in 1..10:");
    expect_token(&l, TOKEN_LOOP);
    expect_token(&l, TOKEN_IDENTIFIER);
    expect_token(&l, TOKEN_IN);
    expect_token(&l, TOKEN_INT_LITERAL);
    expect_token(&l, TOKEN_DOT_DOT);
    expect_token(&l, TOKEN_INT_LITERAL);
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

/* ---------- Error tests ---------- */

void test_unexpected_bang(void) {
    /* '!' alone (not '!=') should produce TOKEN_ERROR */
    Lexer l; init_lexer(&l, "!");
    Token tok = next_token(&l);
    TEST_ASSERT_EQUAL_INT(TOKEN_ERROR, tok.type);
}

void test_unexpected_character(void) {
    /* '@' is not a valid Pepper character */
    Lexer l; init_lexer(&l, "@");
    Token tok = next_token(&l);
    TEST_ASSERT_EQUAL_INT(TOKEN_ERROR, tok.type);
}

/* ---------- Line/column tracking ---------- */

void test_line_tracking(void) {
    Lexer l; init_lexer(&l, "a\nb\nc");
    Token tok;
    tok = expect_token(&l, TOKEN_IDENTIFIER);
    TEST_ASSERT_EQUAL_INT(1, tok.line);
    expect_token(&l, TOKEN_NEWLINE); /* newline after a */

    tok = expect_token(&l, TOKEN_IDENTIFIER);
    TEST_ASSERT_EQUAL_INT(2, tok.line);
    expect_token(&l, TOKEN_NEWLINE); /* newline after b */

    tok = expect_token(&l, TOKEN_IDENTIFIER);
    TEST_ASSERT_EQUAL_INT(3, tok.line);
}

void test_column_tracking(void) {
    Lexer l; init_lexer(&l, "let x = 42");
    Token tok;
    tok = expect_token(&l, TOKEN_LET);
    TEST_ASSERT_EQUAL_INT(1, tok.column);

    tok = expect_token(&l, TOKEN_IDENTIFIER);
    TEST_ASSERT_EQUAL_INT(5, tok.column);

    tok = expect_token(&l, TOKEN_EQUAL);
    TEST_ASSERT_EQUAL_INT(7, tok.column);

    tok = expect_token(&l, TOKEN_INT_LITERAL);
    TEST_ASSERT_EQUAL_INT(9, tok.column);
}

/* ---------- Paren depth tracking ---------- */

void test_paren_depth_tracking(void) {
    /* Inside parens, newlines should still produce TOKEN_NEWLINE for now.
     * Paren depth tracking is verified by checking it doesn't crash. */
    Lexer l; init_lexer(&l, "(a)");
    expect_token(&l, TOKEN_LEFT_PAREN);
    expect_token(&l, TOKEN_IDENTIFIER);
    expect_token(&l, TOKEN_RIGHT_PAREN);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

/* ---------- main ---------- */

int main(void) {
    UNITY_BEGIN();

    /* Keywords (23 tests) */
    RUN_TEST(test_keyword_bark);
    RUN_TEST(test_keyword_retrieve);
    RUN_TEST(test_keyword_fetch);
    RUN_TEST(test_keyword_sit);
    RUN_TEST(test_keyword_stay);
    RUN_TEST(test_keyword_loop);
    RUN_TEST(test_keyword_sniff);
    RUN_TEST(test_keyword_esniff);
    RUN_TEST(test_keyword_else);
    RUN_TEST(test_keyword_true);
    RUN_TEST(test_keyword_false);
    RUN_TEST(test_keyword_breed);
    RUN_TEST(test_keyword_enum);
    RUN_TEST(test_keyword_fn);
    RUN_TEST(test_keyword_let);
    RUN_TEST(test_keyword_mut);
    RUN_TEST(test_keyword_and);
    RUN_TEST(test_keyword_or);
    RUN_TEST(test_keyword_not);
    RUN_TEST(test_keyword_in);
    RUN_TEST(test_keyword_int_type);
    RUN_TEST(test_keyword_float_type);
    RUN_TEST(test_keyword_str_type);
    RUN_TEST(test_keyword_bool_type);

    /* in vs int disambiguation */
    RUN_TEST(test_in_vs_int);

    /* Error-handling keywords */
    RUN_TEST(test_keyword_ok);
    RUN_TEST(test_keyword_err);
    RUN_TEST(test_legacy_result_names_are_identifiers);
    RUN_TEST(test_keyword_something);
    RUN_TEST(test_keyword_nothing);
    RUN_TEST(test_keyword_snag);
    RUN_TEST(test_err_vs_bark);
    RUN_TEST(test_snag_vs_sniff);
    RUN_TEST(test_not_vs_nothing);
    RUN_TEST(test_result_maybe_are_identifiers);
    RUN_TEST(test_keyword_prefix_okay);

    /* Identifiers */
    RUN_TEST(test_identifier_simple);
    RUN_TEST(test_identifier_underscore);
    RUN_TEST(test_identifier_alphanumeric);
    RUN_TEST(test_keyword_prefix_is_identifier);
    RUN_TEST(test_keyword_prefix_barking);

    /* Single-char operators */
    RUN_TEST(test_operators_single_char);
    RUN_TEST(test_power_operator_disambiguation);
    RUN_TEST(test_brackets_and_parens);
    RUN_TEST(test_punctuation);

    /* Two-char operators */
    RUN_TEST(test_equal_equal);
    RUN_TEST(test_fat_arrow);
    RUN_TEST(test_pipe_arrow);
    RUN_TEST(test_pipe_disambiguation);
    RUN_TEST(test_bang_equal);
    RUN_TEST(test_less_equal);
    RUN_TEST(test_greater_equal);
    RUN_TEST(test_dot_dot);
    RUN_TEST(test_equal_alone);
    RUN_TEST(test_less_alone);
    RUN_TEST(test_greater_alone);

    /* Comments */
    RUN_TEST(test_comment_inline);
    RUN_TEST(test_comment_only_line);
    RUN_TEST(test_comment_at_eof);
    RUN_TEST(test_block_comment_nested_inline);
    RUN_TEST(test_block_comment_multiline_preserves_newline);
    RUN_TEST(test_block_comment_closing_line_keeps_indentation);
    RUN_TEST(test_block_comment_newline_suppressed_in_group);
    RUN_TEST(test_block_comment_only_file);

    /* EOF */
    RUN_TEST(test_empty_source);
    RUN_TEST(test_eof_repeated);

    /* Newlines */
    RUN_TEST(test_newline_basic);
    RUN_TEST(test_crlf_newline);

    /* Mixed expressions */
    RUN_TEST(test_mixed_let_assignment);
    RUN_TEST(test_mixed_function_call);
    RUN_TEST(test_mixed_loop);

    /* Errors */
    RUN_TEST(test_unexpected_bang);
    RUN_TEST(test_unexpected_character);

    /* Line/column tracking */
    RUN_TEST(test_line_tracking);
    RUN_TEST(test_column_tracking);

    /* Paren depth */
    RUN_TEST(test_paren_depth_tracking);

    return UNITY_END();
}
