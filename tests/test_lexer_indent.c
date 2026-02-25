#include "unity.h"
#include "lexer/lexer.h"
#include "lexer/token.h"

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

/* ---------- Basic indent/dedent ---------- */

void test_simple_indent(void) {
    /* sniff true:\n    bark\n -> SNIFF TRUE COLON NL INDENT BARK NL DEDENT EOF */
    Lexer l; init_lexer(&l, "sniff true:\n    bark\n");
    expect_token(&l, TOKEN_SNIFF);
    expect_token(&l, TOKEN_TRUE);
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_DEDENT);
    expect_token(&l, TOKEN_EOF);
}

void test_double_indent(void) {
    /* Two levels of indentation */
    Lexer l; init_lexer(&l, "sniff true:\n    sniff false:\n        bark\n");
    expect_token(&l, TOKEN_SNIFF);
    expect_token(&l, TOKEN_TRUE);
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);
    expect_token(&l, TOKEN_SNIFF);
    expect_token(&l, TOKEN_FALSE);
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_DEDENT);
    expect_token(&l, TOKEN_DEDENT);
    expect_token(&l, TOKEN_EOF);
}

void test_indent_then_return_to_base(void) {
    /* Indent then back to column 0 */
    Lexer l; init_lexer(&l, "sniff true:\n    bark\nbark\n");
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

void test_multiple_dedent_at_once(void) {
    /* Jump from depth 2 back to 0: two DEDENTs */
    Lexer l; init_lexer(&l, "a:\n    b:\n        c:\nd\n");
    expect_token(&l, TOKEN_IDENTIFIER); /* a */
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);     /* 0 -> 4 */
    expect_token(&l, TOKEN_IDENTIFIER); /* b */
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);     /* 4 -> 8 */
    expect_token(&l, TOKEN_IDENTIFIER); /* c */
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_DEDENT);     /* 8 -> 4 */
    expect_token(&l, TOKEN_DEDENT);     /* 4 -> 0 */
    expect_token(&l, TOKEN_IDENTIFIER); /* d */
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

/* ---------- Blank lines and comments inside blocks ---------- */

void test_blank_line_in_block(void) {
    /* Blank line does NOT cause DEDENT */
    Lexer l; init_lexer(&l, "sniff true:\n    bark\n\n    bark\n");
    expect_token(&l, TOKEN_SNIFF);
    expect_token(&l, TOKEN_TRUE);
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    /* blank line is skipped entirely */
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_DEDENT);
    expect_token(&l, TOKEN_EOF);
}

void test_comment_only_line_in_block(void) {
    /* Comment-only line does NOT cause DEDENT */
    Lexer l; init_lexer(&l, "sniff true:\n    bark\n    # comment\n    bark\n");
    expect_token(&l, TOKEN_SNIFF);
    expect_token(&l, TOKEN_TRUE);
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    /* comment line is skipped */
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_DEDENT);
    expect_token(&l, TOKEN_EOF);
}

/* ---------- EOF triggers DEDENT ---------- */

void test_eof_triggers_dedent(void) {
    /* No trailing newline -- EOF must flush all DEDENTs */
    Lexer l; init_lexer(&l, "sniff true:\n    bark");
    expect_token(&l, TOKEN_SNIFF);
    expect_token(&l, TOKEN_TRUE);
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);  /* synthetic newline before EOF */
    expect_token(&l, TOKEN_DEDENT);
    expect_token(&l, TOKEN_EOF);
}

void test_eof_triggers_multiple_dedents(void) {
    /* EOF at depth 2 -> two DEDENTs before EOF */
    Lexer l; init_lexer(&l, "a:\n    b:\n        c");
    expect_token(&l, TOKEN_IDENTIFIER); /* a */
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);     /* 0 -> 4 */
    expect_token(&l, TOKEN_IDENTIFIER); /* b */
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);     /* 4 -> 8 */
    expect_token(&l, TOKEN_IDENTIFIER); /* c */
    expect_token(&l, TOKEN_NEWLINE);    /* synthetic */
    expect_token(&l, TOKEN_DEDENT);     /* 8 -> 4 */
    expect_token(&l, TOKEN_DEDENT);     /* 4 -> 0 */
    expect_token(&l, TOKEN_EOF);
}

/* ---------- Paren/bracket suppression ---------- */

void test_paren_suppresses_indent(void) {
    /* Inside parens: no INDENT/DEDENT, newlines suppressed */
    Lexer l; init_lexer(&l, "bark(\n    42\n)");
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_LEFT_PAREN);
    /* Inside parens: newlines and indentation suppressed */
    expect_token(&l, TOKEN_INT_LITERAL);
    expect_token(&l, TOKEN_RIGHT_PAREN);
    expect_token(&l, TOKEN_NEWLINE);   /* synthetic newline before EOF */
    expect_token(&l, TOKEN_EOF);
}

void test_bracket_suppresses_indent(void) {
    /* Inside brackets: no INDENT/DEDENT */
    Lexer l; init_lexer(&l, "[\n    1,\n    2\n]");
    expect_token(&l, TOKEN_LEFT_BRACKET);
    expect_token(&l, TOKEN_INT_LITERAL);
    expect_token(&l, TOKEN_COMMA);
    expect_token(&l, TOKEN_INT_LITERAL);
    expect_token(&l, TOKEN_RIGHT_BRACKET);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_brace_suppresses_indent(void) {
    /* Inside braces: no INDENT/DEDENT */
    Lexer l; init_lexer(&l, "{\n    1\n}");
    expect_token(&l, TOKEN_LEFT_BRACE);
    expect_token(&l, TOKEN_INT_LITERAL);
    expect_token(&l, TOKEN_RIGHT_BRACE);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_nested_paren_suppresses_indent(void) {
    /* Nested parens */
    Lexer l; init_lexer(&l, "bark((\n    42\n))");
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_LEFT_PAREN);
    expect_token(&l, TOKEN_LEFT_PAREN);
    expect_token(&l, TOKEN_INT_LITERAL);
    expect_token(&l, TOKEN_RIGHT_PAREN);
    expect_token(&l, TOKEN_RIGHT_PAREN);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_paren_with_indent_before_and_after(void) {
    /* Indent, then paren expression, then more indented code */
    Lexer l; init_lexer(&l, "sniff true:\n    bark(\n        42\n    )\n    bark\n");
    expect_token(&l, TOKEN_SNIFF);
    expect_token(&l, TOKEN_TRUE);
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_LEFT_PAREN);
    /* Inside parens: newlines suppressed, no INDENT */
    expect_token(&l, TOKEN_INT_LITERAL);
    expect_token(&l, TOKEN_RIGHT_PAREN);
    /* After closing paren, we're still in the indented block */
    expect_token(&l, TOKEN_NEWLINE);  /* newline after ) */
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_DEDENT);
    expect_token(&l, TOKEN_EOF);
}

/* ---------- Deep nesting ---------- */

void test_deep_nesting_3_levels(void) {
    /* 3 levels of indent, then back to 0 */
    Lexer l; init_lexer(&l, "a:\n    b:\n        c:\n            d\n");
    expect_token(&l, TOKEN_IDENTIFIER); /* a */
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);     /* level 1: 0->4 */
    expect_token(&l, TOKEN_IDENTIFIER); /* b */
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);     /* level 2: 4->8 */
    expect_token(&l, TOKEN_IDENTIFIER); /* c */
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);     /* level 3: 8->12 */
    expect_token(&l, TOKEN_IDENTIFIER); /* d */
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_DEDENT);     /* 12->8 */
    expect_token(&l, TOKEN_DEDENT);     /* 8->4 */
    expect_token(&l, TOKEN_DEDENT);     /* 4->0 */
    expect_token(&l, TOKEN_EOF);
}

void test_deep_nesting_partial_dedent(void) {
    /* 3 levels, dedent from 12 to 4 (two dedents) then stay at 4 */
    Lexer l; init_lexer(&l, "a:\n    b:\n        c:\n            d\n    e\n");
    expect_token(&l, TOKEN_IDENTIFIER); /* a */
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);     /* 0->4 */
    expect_token(&l, TOKEN_IDENTIFIER); /* b */
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);     /* 4->8 */
    expect_token(&l, TOKEN_IDENTIFIER); /* c */
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);     /* 8->12 */
    expect_token(&l, TOKEN_IDENTIFIER); /* d */
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_DEDENT);     /* 12->8 */
    expect_token(&l, TOKEN_DEDENT);     /* 8->4 */
    expect_token(&l, TOKEN_IDENTIFIER); /* e */
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_DEDENT);     /* 4->0 */
    expect_token(&l, TOKEN_EOF);
}

/* ---------- Same indentation level (no indent/dedent) ---------- */

void test_same_level_no_indent_token(void) {
    /* Two lines at same level: no INDENT, no DEDENT */
    Lexer l; init_lexer(&l, "bark\nbark\n");
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_consecutive_indented_lines(void) {
    /* Multiple lines at same indent level: only one INDENT at start */
    Lexer l; init_lexer(&l, "sniff true:\n    bark\n    bark\n    bark\n");
    expect_token(&l, TOKEN_SNIFF);
    expect_token(&l, TOKEN_TRUE);
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_DEDENT);
    expect_token(&l, TOKEN_EOF);
}

/* ---------- Multiple blank lines ---------- */

void test_multiple_blank_lines_ignored(void) {
    /* Several blank lines don't produce any tokens */
    Lexer l; init_lexer(&l, "sniff true:\n    bark\n\n\n\n    bark\n");
    expect_token(&l, TOKEN_SNIFF);
    expect_token(&l, TOKEN_TRUE);
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    /* multiple blank lines all skipped */
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_DEDENT);
    expect_token(&l, TOKEN_EOF);
}

/* ---------- Edge cases ---------- */

void test_only_blank_lines(void) {
    /* Source with only blank lines -> EOF */
    Lexer l; init_lexer(&l, "\n\n\n");
    expect_token(&l, TOKEN_EOF);
}

void test_indent_at_very_start(void) {
    /* Indentation at the very start of source (no prior line) should produce INDENT */
    Lexer l; init_lexer(&l, "    bark\n");
    expect_token(&l, TOKEN_INDENT);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_DEDENT);
    expect_token(&l, TOKEN_EOF);
}

void test_empty_block_with_pass(void) {
    /* Block followed immediately by dedent */
    Lexer l; init_lexer(&l, "a:\n    b\nc\n");
    expect_token(&l, TOKEN_IDENTIFIER); /* a */
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);
    expect_token(&l, TOKEN_IDENTIFIER); /* b */
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_DEDENT);
    expect_token(&l, TOKEN_IDENTIFIER); /* c */
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_EOF);
}

void test_comment_at_different_indent(void) {
    /* Comment at column 0 inside an indented block should not cause dedent */
    Lexer l; init_lexer(&l, "sniff true:\n    bark\n# comment at col 0\n    bark\n");
    expect_token(&l, TOKEN_SNIFF);
    expect_token(&l, TOKEN_TRUE);
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    /* comment-only line skipped regardless of its indentation */
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_DEDENT);
    expect_token(&l, TOKEN_EOF);
}

void test_trailing_whitespace_on_blank_line(void) {
    /* Blank line with trailing spaces still treated as blank */
    Lexer l; init_lexer(&l, "sniff true:\n    bark\n   \n    bark\n");
    expect_token(&l, TOKEN_SNIFF);
    expect_token(&l, TOKEN_TRUE);
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    /* blank line with spaces is still blank */
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_DEDENT);
    expect_token(&l, TOKEN_EOF);
}

void test_indent_with_mixed_expressions(void) {
    /* Real-world-ish: if/else with expressions */
    Lexer l; init_lexer(&l, "sniff true:\n    let x = 42\n    bark\nelse:\n    let y = 10\n");
    expect_token(&l, TOKEN_SNIFF);
    expect_token(&l, TOKEN_TRUE);
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);
    expect_token(&l, TOKEN_LET);
    expect_token(&l, TOKEN_IDENTIFIER); /* x */
    expect_token(&l, TOKEN_EQUAL);
    expect_token(&l, TOKEN_INT_LITERAL); /* 42 */
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_BARK);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_DEDENT);
    expect_token(&l, TOKEN_ELSE);
    expect_token(&l, TOKEN_COLON);
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_INDENT);
    expect_token(&l, TOKEN_LET);
    expect_token(&l, TOKEN_IDENTIFIER); /* y */
    expect_token(&l, TOKEN_EQUAL);
    expect_token(&l, TOKEN_INT_LITERAL); /* 10 */
    expect_token(&l, TOKEN_NEWLINE);
    expect_token(&l, TOKEN_DEDENT);
    expect_token(&l, TOKEN_EOF);
}

/* ---------- main ---------- */

int main(void) {
    UNITY_BEGIN();

    /* Basic indent/dedent */
    RUN_TEST(test_simple_indent);
    RUN_TEST(test_double_indent);
    RUN_TEST(test_indent_then_return_to_base);
    RUN_TEST(test_multiple_dedent_at_once);

    /* Blank lines and comments in blocks */
    RUN_TEST(test_blank_line_in_block);
    RUN_TEST(test_comment_only_line_in_block);

    /* EOF triggers DEDENT */
    RUN_TEST(test_eof_triggers_dedent);
    RUN_TEST(test_eof_triggers_multiple_dedents);

    /* Paren/bracket suppression */
    RUN_TEST(test_paren_suppresses_indent);
    RUN_TEST(test_bracket_suppresses_indent);
    RUN_TEST(test_brace_suppresses_indent);
    RUN_TEST(test_nested_paren_suppresses_indent);
    RUN_TEST(test_paren_with_indent_before_and_after);

    /* Deep nesting */
    RUN_TEST(test_deep_nesting_3_levels);
    RUN_TEST(test_deep_nesting_partial_dedent);

    /* Same level */
    RUN_TEST(test_same_level_no_indent_token);
    RUN_TEST(test_consecutive_indented_lines);

    /* Multiple blank lines */
    RUN_TEST(test_multiple_blank_lines_ignored);

    /* Edge cases */
    RUN_TEST(test_only_blank_lines);
    RUN_TEST(test_indent_at_very_start);
    RUN_TEST(test_empty_block_with_pass);
    RUN_TEST(test_comment_at_different_indent);
    RUN_TEST(test_trailing_whitespace_on_blank_line);
    RUN_TEST(test_indent_with_mixed_expressions);

    return UNITY_END();
}
