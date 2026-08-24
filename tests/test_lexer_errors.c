#include "unity.h"
#include "lexer/lexer.h"
#include "lexer/token.h"
#include "common/array.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

void setUp(void) {}
void tearDown(void) {}

/* ---------- Helper ---------- */

static Token expect_token(Lexer* lexer, TokenType expected) {
    Token tok = next_token(lexer);
    char msg[128];
    snprintf(msg, sizeof(msg), "expected %s but got %s (line %d, col %d)",
             token_type_name(expected), token_type_name(tok.type),
             tok.line, tok.column);
    TEST_ASSERT_EQUAL_INT_MESSAGE(expected, tok.type, msg);
    return tok;
}

static Token expect_error_containing(Lexer* lexer, const char* substring) {
    Token tok = next_token(lexer);
    char msg[512];
    snprintf(msg, sizeof(msg), "expected TOKEN_ERROR but got %s",
             token_type_name(tok.type));
    TEST_ASSERT_EQUAL_INT_MESSAGE(TOKEN_ERROR, tok.type, msg);
    /* Check that error message contains expected substring */
    TEST_ASSERT_NOT_NULL(tok.start);
    /* tok.start points to static error message, tok.length is message length */
    char buf[256];
    int len = tok.length < 255 ? tok.length : 255;
    memcpy(buf, tok.start, (size_t)len);
    buf[len] = '\0';
    snprintf(msg, sizeof(msg), "error message \"%s\" should contain \"%s\"",
             buf, substring);
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, substring), msg);
    return tok;
}

/* ---------- Tab character error ---------- */

void test_tab_character_error(void) {
    /* Tab at start of line produces an error */
    Lexer l; init_lexer(&l, "\tbark");
    expect_error_containing(&l, "tab");
}

/* ---------- Wrong indentation (not 4 spaces) ---------- */

void test_wrong_indent_2_spaces(void) {
    /* 2 spaces instead of 4 produces an error */
    Lexer l; init_lexer(&l, "sniff true:\n  bark\n");
    expect_token(&l, TOKEN_SNIFF);
    expect_token(&l, TOKEN_TRUE);
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    /* 2 spaces: not a multiple of 4, error */
    expect_error_containing(&l, "indent");
}

void test_wrong_indent_6_spaces(void) {
    /* 6 spaces instead of 4 on first indent level */
    Lexer l; init_lexer(&l, "sniff true:\n      bark\n");
    expect_token(&l, TOKEN_SNIFF);
    expect_token(&l, TOKEN_TRUE);
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_error_containing(&l, "indent");
}

void test_wrong_indent_3_spaces(void) {
    /* 3 spaces instead of 4 on first indent level */
    Lexer l; init_lexer(&l, "sniff true:\n   bark\n");
    expect_token(&l, TOKEN_SNIFF);
    expect_token(&l, TOKEN_TRUE);
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_error_containing(&l, "indent");
}

/* ---------- Mismatched DEDENT ---------- */

void test_mismatched_dedent(void) {
    /* Dedent to 2 which was never an indent level */
    Lexer l; init_lexer(&l, "sniff true:\n    bark\n  bark\n");
    expect_token(&l, TOKEN_SNIFF);
    expect_token(&l, TOKEN_TRUE);
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    /* dedent to 2: not on the stack -> error */
    expect_error_containing(&l, "dedent");
}

/* ---------- Unterminated string ---------- */

void test_unterminated_string(void) {
    Lexer l; init_lexer(&l, "\"hello");
    Token tok = next_token(&l);
    TEST_ASSERT_EQUAL_INT(TOKEN_ERROR, tok.type);
}

void test_unterminated_block_comment(void) {
    Lexer l; init_lexer(&l, "bark #| outer\n#| nested |#\n");
    expect_token(&l, TOKEN_BARK);
    expect_error_containing(&l, "unterminated block comment");
}

/* ---------- Invalid escape in string ---------- */

void test_invalid_escape_in_string(void) {
    Lexer l; init_lexer(&l, "\"\\q\"");
    Token tok = next_token(&l);
    TEST_ASSERT_EQUAL_INT(TOKEN_ERROR, tok.type);
}

/* ---------- Unknown character ---------- */

void test_unknown_character(void) {
    Lexer l; init_lexer(&l, "@");
    Token tok = next_token(&l);
    TEST_ASSERT_EQUAL_INT(TOKEN_ERROR, tok.type);
    /* Should have "unexpected character" message */
    TEST_ASSERT_NOT_NULL(strstr(tok.start, "unexpected character"));
}

/* ---------- Multiple errors in one file ---------- */

void test_multiple_errors_in_one_file(void) {
    /* Source with 2+ errors -- lexer should not stop at first error */
    Lexer l; init_lexer(&l, "@\n$\n");
    Token tok1 = next_token(&l);
    TEST_ASSERT_EQUAL_INT(TOKEN_ERROR, tok1.type);
    /* After the error, continue scanning */
    /* newline after @ */
    expect_token(&l, TOKEN_NEWLINE);
    /* $ is another error */
    Token tok2 = next_token(&l);
    TEST_ASSERT_EQUAL_INT(TOKEN_ERROR, tok2.type);
    /* should still reach EOF */
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

/* ---------- Error token has correct line and column ---------- */

void test_error_line_column(void) {
    /* Error on line 2, column 5 */
    Lexer l; init_lexer(&l, "bark\nlet @");
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_LET);
    Token tok = next_token(&l);
    TEST_ASSERT_EQUAL_INT(TOKEN_ERROR, tok.type);
    TEST_ASSERT_EQUAL_INT(2, tok.line);
}

/* ---------- Trailing whitespace silently stripped ---------- */

void test_trailing_whitespace_stripped(void) {
    /* Trailing spaces after token should not produce any error */
    Lexer l; init_lexer(&l, "bark   \n");
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

/* ---------- lex_all convenience function ---------- */

void test_lex_all_basic(void) {
    /* lex_all scans entire source and returns token array */
    Lexer l; init_lexer(&l, "bark\n");
    Token* tokens = NULL;
    int count = 0;
    int error_count = 0;
    lex_all(&l, &tokens, &count, &error_count);
    TEST_ASSERT_NOT_NULL(tokens);
    TEST_ASSERT_GREATER_THAN(0, count);
    TEST_ASSERT_EQUAL_INT(0, error_count);
    /* First token should be BARK */
    TEST_ASSERT_EQUAL_INT(TOKEN_BARK, tokens[0].type);
    /* Last token should be EOF */
    TEST_ASSERT_EQUAL_INT(TOKEN_EOF, tokens[count - 1].type);
    free(tokens);
}

void test_lex_all_with_errors(void) {
    /* lex_all with source containing errors */
    Lexer l; init_lexer(&l, "@\nbark\n$\n");
    Token* tokens = NULL;
    int count = 0;
    int error_count = 0;
    lex_all(&l, &tokens, &count, &error_count);
    TEST_ASSERT_NOT_NULL(tokens);
    TEST_ASSERT_EQUAL_INT(2, error_count);
    /* Should still have all tokens including errors */
    TEST_ASSERT_GREATER_THAN(2, count);
    free(tokens);
}

/* ---------- Error formatting ---------- */

void test_format_lex_error_basic(void) {
    /* format_lex_error should produce Rust-style error message */
    const char* source = "let x = @value\n";
    Lexer l; init_lexer(&l, source);
    expect_token(&l, TOKEN_LET);
    expect_token(&l, TOKEN_IDENTIFIER); /* x */
    expect_token(&l, TOKEN_EQUAL);
    Token err = next_token(&l);
    TEST_ASSERT_EQUAL_INT(TOKEN_ERROR, err.type);

    char buf[512];
    int len = format_lex_error(&err, &l, buf, sizeof(buf));
    TEST_ASSERT_GREATER_THAN(0, len);
    /* Should contain "error:" */
    TEST_ASSERT_NOT_NULL(strstr(buf, "error:"));
    /* Should contain line reference */
    TEST_ASSERT_NOT_NULL(strstr(buf, "line"));
    /* Should contain the caret */
    TEST_ASSERT_NOT_NULL(strstr(buf, "^"));
}

/* ---------- Tab in middle of indentation ---------- */

void test_tab_in_middle_of_spaces(void) {
    /* Mixed tabs and spaces: tab after some spaces */
    Lexer l; init_lexer(&l, "sniff true:\n  \tbark\n");
    expect_token(&l, TOKEN_SNIFF);
    expect_token(&l, TOKEN_TRUE);
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    /* Tab found during indentation measurement -> error */
    expect_error_containing(&l, "tab");
}

/* ---------- main ---------- */

int main(void) {
    UNITY_BEGIN();

    /* Tab character */
    RUN_TEST(test_tab_character_error);

    /* Wrong indentation */
    RUN_TEST(test_wrong_indent_2_spaces);
    RUN_TEST(test_wrong_indent_6_spaces);
    RUN_TEST(test_wrong_indent_3_spaces);

    /* Mismatched DEDENT */
    RUN_TEST(test_mismatched_dedent);

    /* String errors */
    RUN_TEST(test_unterminated_string);
    RUN_TEST(test_invalid_escape_in_string);
    RUN_TEST(test_unterminated_block_comment);

    /* Unknown character */
    RUN_TEST(test_unknown_character);

    /* Multi-error */
    RUN_TEST(test_multiple_errors_in_one_file);

    /* Error location */
    RUN_TEST(test_error_line_column);

    /* Trailing whitespace */
    RUN_TEST(test_trailing_whitespace_stripped);

    /* lex_all */
    RUN_TEST(test_lex_all_basic);
    RUN_TEST(test_lex_all_with_errors);

    /* Error formatting */
    RUN_TEST(test_format_lex_error_basic);

    /* Tab in mixed indentation */
    RUN_TEST(test_tab_in_middle_of_spaces);

    return UNITY_END();
}
