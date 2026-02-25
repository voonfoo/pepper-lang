#include "unity.h"
#include "parser/parser.h"
#include "checker/checker.h"
#include "diagnostic/diagnostic.h"
#include "common/arena.h"
#include "vm/object.h"

#include <stdio.h>
#include <string.h>

/* ---------- Test infrastructure ---------- */

static Arena arena;

void setUp(void) {
    arena = arena_create(1024 * 1024);
    /* Force color off for consistent test output */
    diagnostic_set_color(0);
}

void tearDown(void) {
    arena_destroy(&arena);
    diagnostic_set_color(-1);
}

/* ========== DX-01: Dog prefix in error output ========== */

void test_diagnostic_dog_prefix_in_type_error(void) {
    const char* source = "let x: int = \"hello\"\n";

    ParseResult pr = parse(source, &arena);
    TEST_ASSERT_FALSE(pr.had_error);

    CheckResult cr = check(pr.program, source, &arena);
    TEST_ASSERT_TRUE(cr.had_error);
    TEST_ASSERT_GREATER_OR_EQUAL(1, cr.error_count);

    char buf[2048];
    int len = format_type_error(&cr.errors[0], source, buf, sizeof(buf));
    TEST_ASSERT_GREATER_THAN(0, len);

    /* Verify output contains a dog-themed prefix */
    int has_dog = (
        strstr(buf, "Ruh-roh!") != NULL ||
        strstr(buf, "Bad fetch!") != NULL ||
        strstr(buf, "No biscuit!") != NULL ||
        strstr(buf, "Pawse right there!") != NULL ||
        strstr(buf, "Yelp!") != NULL
    );
    TEST_ASSERT_TRUE_MESSAGE(has_dog, "formatted error should contain a dog-themed prefix");
}

/* ========== DX-01: Source snippet in error output ========== */

void test_diagnostic_source_snippet(void) {
    const char* source = "let x: int = \"hello\"\n";

    ParseResult pr = parse(source, &arena);
    TEST_ASSERT_FALSE(pr.had_error);

    CheckResult cr = check(pr.program, source, &arena);
    TEST_ASSERT_TRUE(cr.had_error);

    char buf[2048];
    int len = format_type_error(&cr.errors[0], source, buf, sizeof(buf));
    TEST_ASSERT_GREATER_THAN(0, len);

    /* Verify location indicator and caret are present */
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, "-->"), "should contain --> location");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, "^"), "should contain underline caret");
    /* Verify gutter pipe is present (source line area) */
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, "|"), "should contain gutter pipe");
}

/* ========== DX-01: Dog prefix in parse error ========== */

void test_diagnostic_dog_prefix_in_parse_error(void) {
    const char* source = "let = 5\n";

    ParseResult pr = parse(source, &arena);
    TEST_ASSERT_TRUE(pr.had_error);
    TEST_ASSERT_GREATER_OR_EQUAL(1, pr.error_count);

    char buf[2048];
    int len = format_parse_error(&pr.errors[0], source, buf, sizeof(buf));
    TEST_ASSERT_GREATER_THAN(0, len);

    /* Verify error: prefix */
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, "error:"), "should contain 'error:' prefix");

    /* Verify dog-themed prefix */
    int has_dog = (
        strstr(buf, "Ruh-roh!") != NULL ||
        strstr(buf, "Bad fetch!") != NULL ||
        strstr(buf, "No biscuit!") != NULL ||
        strstr(buf, "Pawse right there!") != NULL ||
        strstr(buf, "Yelp!") != NULL
    );
    TEST_ASSERT_TRUE_MESSAGE(has_dog, "parse error should contain a dog-themed prefix");
}

/* ========== DX-01: Fix suggestions for type mismatches ========== */

void test_diagnostic_suggestion_for_type_mismatch(void) {
    const char* source = "let x: int = \"hello\"\n";

    ParseResult pr = parse(source, &arena);
    TEST_ASSERT_FALSE(pr.had_error);

    CheckResult cr = check(pr.program, source, &arena);
    TEST_ASSERT_TRUE(cr.had_error);

    char buf[2048];
    int len = format_type_error(&cr.errors[0], source, buf, sizeof(buf));
    TEST_ASSERT_GREATER_THAN(0, len);

    /* Check that the suggestion appears for type mismatch */
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, "help:"),
        "type mismatch should include a help suggestion");
}

/* ========== DX-01: Diagnostic format_diagnostic direct test ========== */

void test_format_diagnostic_basic(void) {
    Diagnostic diag;
    diag.level = DIAG_ERROR;
    diag.message = "test error message";
    diag.suggestion = NULL;
    diag.line = 1;
    diag.column = 5;
    diag.length = 3;

    const char* source = "let x = 42\n";
    char buf[512];
    int len = format_diagnostic(&diag, source, "test.poodle", buf, sizeof(buf));
    TEST_ASSERT_GREATER_THAN(0, len);

    /* Verify format elements */
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, "error:"), "should have error: prefix");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, "test.poodle"), "should have file path");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, ":1:5"), "should have line:column");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, "let x = 42"), "should have source line");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, "^^^"), "should have 3-char underline");
}

void test_format_diagnostic_with_suggestion(void) {
    Diagnostic diag;
    diag.level = DIAG_ERROR;
    diag.message = "test error";
    diag.suggestion = "Try doing something else";
    diag.line = 1;
    diag.column = 1;
    diag.length = 0;

    const char* source = "hello\n";
    char buf[512];
    int len = format_diagnostic(&diag, source, NULL, buf, sizeof(buf));
    TEST_ASSERT_GREATER_THAN(0, len);

    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, "= help:"), "should have help suggestion");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, "Try doing something else"),
        "should contain suggestion text");
}

void test_format_diagnostic_warning_level(void) {
    Diagnostic diag;
    diag.level = DIAG_WARNING;
    diag.message = "this is a warning";
    diag.suggestion = NULL;
    diag.line = 1;
    diag.column = 1;
    diag.length = 0;

    char buf[512];
    int len = format_diagnostic(&diag, "x\n", NULL, buf, sizeof(buf));
    TEST_ASSERT_GREATER_THAN(0, len);
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, "warning:"), "should have warning: prefix");
}

/* ========== Unity main ========== */

int main(void) {
    UNITY_BEGIN();

    RUN_TEST(test_diagnostic_dog_prefix_in_type_error);
    RUN_TEST(test_diagnostic_source_snippet);
    RUN_TEST(test_diagnostic_dog_prefix_in_parse_error);
    RUN_TEST(test_diagnostic_suggestion_for_type_mismatch);
    RUN_TEST(test_format_diagnostic_basic);
    RUN_TEST(test_format_diagnostic_with_suggestion);
    RUN_TEST(test_format_diagnostic_warning_level);

    return UNITY_END();
}
