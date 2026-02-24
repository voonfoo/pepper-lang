#include "unity.h"
#include "lexer/lexer.h"
#include "lexer/token.h"
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

/* ---------- Helper ---------- */

static Token expect_token(Lexer* lexer, TokenType expected) {
    Token tok = next_token(lexer);
    TEST_ASSERT_EQUAL_INT_MESSAGE(expected, tok.type,
        token_type_name(expected));
    return tok;
}

/* ---------- Decimal integers ---------- */

void test_int_decimal_42(void) {
    Lexer l; init_lexer(&l, "42");
    Token tok = expect_token(&l, TOKEN_INT_LITERAL);
    TEST_ASSERT_EQUAL_INT(2, tok.length);
}

void test_int_decimal_zero(void) {
    Lexer l; init_lexer(&l, "0");
    Token tok = expect_token(&l, TOKEN_INT_LITERAL);
    TEST_ASSERT_EQUAL_INT(1, tok.length);
}

void test_int_decimal_large(void) {
    Lexer l; init_lexer(&l, "1000000");
    Token tok = expect_token(&l, TOKEN_INT_LITERAL);
    TEST_ASSERT_EQUAL_INT(7, tok.length);
}

/* ---------- Hex integers ---------- */

void test_int_hex_ff(void) {
    Lexer l; init_lexer(&l, "0xFF");
    Token tok = expect_token(&l, TOKEN_INT_LITERAL);
    TEST_ASSERT_EQUAL_INT(4, tok.length);
}

void test_int_hex_1a(void) {
    Lexer l; init_lexer(&l, "0x1A");
    Token tok = expect_token(&l, TOKEN_INT_LITERAL);
    TEST_ASSERT_EQUAL_INT(4, tok.length);
}

void test_int_hex_upper(void) {
    Lexer l; init_lexer(&l, "0XDEAD");
    Token tok = expect_token(&l, TOKEN_INT_LITERAL);
    TEST_ASSERT_EQUAL_INT(6, tok.length);
}

/* ---------- Binary integers ---------- */

void test_int_binary(void) {
    Lexer l; init_lexer(&l, "0b1010");
    Token tok = expect_token(&l, TOKEN_INT_LITERAL);
    TEST_ASSERT_EQUAL_INT(6, tok.length);
}

void test_int_binary_upper(void) {
    Lexer l; init_lexer(&l, "0B11110000");
    Token tok = expect_token(&l, TOKEN_INT_LITERAL);
    TEST_ASSERT_EQUAL_INT(10, tok.length);
}

/* ---------- Float ---------- */

void test_float_pi(void) {
    Lexer l; init_lexer(&l, "3.14");
    Token tok = expect_token(&l, TOKEN_FLOAT_LITERAL);
    TEST_ASSERT_EQUAL_INT(4, tok.length);
}

void test_float_half(void) {
    Lexer l; init_lexer(&l, "0.5");
    Token tok = expect_token(&l, TOKEN_FLOAT_LITERAL);
    TEST_ASSERT_EQUAL_INT(3, tok.length);
}

void test_not_float_dot_method(void) {
    /* "42.method" should be INT, DOT, IDENTIFIER */
    Lexer l; init_lexer(&l, "42.method");
    expect_token(&l, TOKEN_INT_LITERAL);
    expect_token(&l, TOKEN_DOT);
    expect_token(&l, TOKEN_IDENTIFIER);
}

void test_not_float_dot_dot(void) {
    /* "1..10" should be INT, DOT_DOT, INT (range syntax) */
    Lexer l; init_lexer(&l, "1..10");
    expect_token(&l, TOKEN_INT_LITERAL);
    expect_token(&l, TOKEN_DOT_DOT);
    expect_token(&l, TOKEN_INT_LITERAL);
}

/* ---------- String literals ---------- */

void test_string_hello(void) {
    Lexer l; init_lexer(&l, "\"hello\"");
    Token tok = expect_token(&l, TOKEN_STRING);
    /* Token span includes the quotes */
    TEST_ASSERT_EQUAL_INT(7, tok.length);
}

void test_string_empty(void) {
    Lexer l; init_lexer(&l, "\"\"");
    Token tok = expect_token(&l, TOKEN_STRING);
    TEST_ASSERT_EQUAL_INT(2, tok.length);
}

void test_string_with_escapes(void) {
    Lexer l; init_lexer(&l, "\"hello\\nworld\"");
    Token tok = expect_token(&l, TOKEN_STRING);
    TEST_ASSERT_EQUAL_INT(14, tok.length);
}

void test_string_escape_tab(void) {
    Lexer l; init_lexer(&l, "\"a\\tb\"");
    Token tok = expect_token(&l, TOKEN_STRING);
    TEST_ASSERT_EQUAL_INT(6, tok.length);
}

void test_string_escape_backslash(void) {
    Lexer l; init_lexer(&l, "\"a\\\\b\"");
    Token tok = expect_token(&l, TOKEN_STRING);
    TEST_ASSERT_EQUAL_INT(6, tok.length);
}

void test_string_escape_quote(void) {
    Lexer l; init_lexer(&l, "\"a\\\"b\"");
    Token tok = expect_token(&l, TOKEN_STRING);
    TEST_ASSERT_EQUAL_INT(6, tok.length);
}

void test_string_escape_null(void) {
    Lexer l; init_lexer(&l, "\"a\\0b\"");
    Token tok = expect_token(&l, TOKEN_STRING);
    TEST_ASSERT_EQUAL_INT(6, tok.length);
}

void test_string_escape_cr(void) {
    Lexer l; init_lexer(&l, "\"a\\rb\"");
    Token tok = expect_token(&l, TOKEN_STRING);
    TEST_ASSERT_EQUAL_INT(6, tok.length);
}

void test_string_unterminated(void) {
    Lexer l; init_lexer(&l, "\"hello");
    Token tok = next_token(&l);
    TEST_ASSERT_EQUAL_INT(TOKEN_ERROR, tok.type);
}

void test_string_invalid_escape(void) {
    Lexer l; init_lexer(&l, "\"\\q\"");
    Token tok = next_token(&l);
    TEST_ASSERT_EQUAL_INT(TOKEN_ERROR, tok.type);
}

/* ---------- Unicode escapes in strings ---------- */

void test_string_unicode_4(void) {
    Lexer l; init_lexer(&l, "\"\\u0041\"");
    Token tok = expect_token(&l, TOKEN_STRING);
    TEST_ASSERT_EQUAL_INT(8, tok.length);
}

void test_string_unicode_8(void) {
    Lexer l; init_lexer(&l, "\"\\U0001F600\"");
    Token tok = expect_token(&l, TOKEN_STRING);
    TEST_ASSERT_EQUAL_INT(12, tok.length);
}

void test_string_unicode_incomplete(void) {
    /* \u followed by fewer than 4 hex digits */
    Lexer l; init_lexer(&l, "\"\\u12\"");
    Token tok = next_token(&l);
    TEST_ASSERT_EQUAL_INT(TOKEN_ERROR, tok.type);
}

/* ---------- Multi-line strings ---------- */

void test_multiline_string(void) {
    Lexer l; init_lexer(&l, "\"\"\"hello\nworld\"\"\"");
    Token tok = expect_token(&l, TOKEN_MULTILINE_STRING);
    /* """hello\nworld""" = 17 chars */
    TEST_ASSERT_EQUAL_INT(17, tok.length);
}

void test_multiline_string_empty(void) {
    Lexer l; init_lexer(&l, "\"\"\"\"\"\"");
    Token tok = expect_token(&l, TOKEN_MULTILINE_STRING);
    TEST_ASSERT_EQUAL_INT(6, tok.length);
}

/* ---------- Raw strings ---------- */

void test_raw_string(void) {
    Lexer l; init_lexer(&l, "r\"no\\escapes\"");
    Token tok = expect_token(&l, TOKEN_RAW_STRING);
    /* r"no\escapes" = 13 chars including 'r' prefix */
    TEST_ASSERT_EQUAL_INT(13, tok.length);
}

/* ---------- F-strings ---------- */

void test_fstring(void) {
    Lexer l; init_lexer(&l, "f\"hello\"");
    Token tok = expect_token(&l, TOKEN_FSTRING);
    /* f"hello" = 8 chars including 'f' prefix */
    TEST_ASSERT_EQUAL_INT(8, tok.length);
}

/* ---------- Edge cases ---------- */

void test_number_before_dot_ident(void) {
    /* 42.method -> INT, DOT, IDENTIFIER */
    Lexer l; init_lexer(&l, "42.method");
    Token tok = expect_token(&l, TOKEN_INT_LITERAL);
    TEST_ASSERT_EQUAL_INT(2, tok.length);
    expect_token(&l, TOKEN_DOT);
    expect_token(&l, TOKEN_IDENTIFIER);
}

void test_multiple_strings(void) {
    Lexer l; init_lexer(&l, "\"a\" \"b\"");
    expect_token(&l, TOKEN_STRING);
    expect_token(&l, TOKEN_STRING);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

/* ---------- main ---------- */

int main(void) {
    UNITY_BEGIN();

    /* Decimal integers */
    RUN_TEST(test_int_decimal_42);
    RUN_TEST(test_int_decimal_zero);
    RUN_TEST(test_int_decimal_large);

    /* Hex integers */
    RUN_TEST(test_int_hex_ff);
    RUN_TEST(test_int_hex_1a);
    RUN_TEST(test_int_hex_upper);

    /* Binary integers */
    RUN_TEST(test_int_binary);
    RUN_TEST(test_int_binary_upper);

    /* Floats */
    RUN_TEST(test_float_pi);
    RUN_TEST(test_float_half);
    RUN_TEST(test_not_float_dot_method);
    RUN_TEST(test_not_float_dot_dot);

    /* Strings */
    RUN_TEST(test_string_hello);
    RUN_TEST(test_string_empty);
    RUN_TEST(test_string_with_escapes);
    RUN_TEST(test_string_escape_tab);
    RUN_TEST(test_string_escape_backslash);
    RUN_TEST(test_string_escape_quote);
    RUN_TEST(test_string_escape_null);
    RUN_TEST(test_string_escape_cr);
    RUN_TEST(test_string_unterminated);
    RUN_TEST(test_string_invalid_escape);

    /* Unicode escapes */
    RUN_TEST(test_string_unicode_4);
    RUN_TEST(test_string_unicode_8);
    RUN_TEST(test_string_unicode_incomplete);

    /* Multi-line strings */
    RUN_TEST(test_multiline_string);
    RUN_TEST(test_multiline_string_empty);

    /* Raw strings */
    RUN_TEST(test_raw_string);

    /* F-strings */
    RUN_TEST(test_fstring);

    /* Edge cases */
    RUN_TEST(test_number_before_dot_ident);
    RUN_TEST(test_multiple_strings);

    return UNITY_END();
}
