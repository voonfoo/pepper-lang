#include "unity.h"
#include "checker/checker.h"
#include "parser/parser.h"
#include "common/arena.h"
#include <string.h>
#include <stdlib.h>

/* ---------- Test infrastructure ---------- */

static Arena arena;

void setUp(void) {
    arena = arena_create(1024 * 64); /* 64 KB for tests */
}

void tearDown(void) {
    arena_destroy(&arena);
}

/* Helper: parse source then type-check, return CheckResult.
 * Asserts parse succeeds (no parse errors). */
static CheckResult check_source(const char* src) {
    ParseResult pr = parse(src, &arena);
    TEST_ASSERT_NOT_NULL_MESSAGE(pr.program, "parse returned NULL program");
    TEST_ASSERT_FALSE_MESSAGE(pr.had_error, "parse had errors");
    return check(pr.program, src, &arena);
}

/* ================================================================
 *  Literal type tests
 * ================================================================ */

void test_int_literal_type(void) {
    CheckResult r = check_source("let x: int = 42\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_float_literal_type(void) {
    CheckResult r = check_source("let x: float = 3.14\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_string_literal_type(void) {
    CheckResult r = check_source("let x: str = \"hello\"\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_bool_literal_type(void) {
    CheckResult r = check_source("let x: bool = true\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

/* ================================================================
 *  Type mismatch tests
 * ================================================================ */

void test_int_assigned_to_float_is_error(void) {
    CheckResult r = check_source("let x: float = 5\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_EQUAL_INT(1, r.error_count);
    TEST_ASSERT_NOT_NULL(strstr(r.errors[0].message, "expected float"));
    TEST_ASSERT_NOT_NULL(strstr(r.errors[0].message, "got int"));
}

void test_string_assigned_to_int_is_error(void) {
    CheckResult r = check_source("let x: int = \"hello\"\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_EQUAL_INT(1, r.error_count);
    TEST_ASSERT_NOT_NULL(strstr(r.errors[0].message, "expected int"));
    TEST_ASSERT_NOT_NULL(strstr(r.errors[0].message, "got str"));
}

void test_bool_assigned_to_str_is_error(void) {
    CheckResult r = check_source("let x: str = true\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_EQUAL_INT(1, r.error_count);
}

/* ================================================================
 *  Type inference tests
 * ================================================================ */

void test_infer_int_from_literal(void) {
    CheckResult r = check_source("let x = 42\nlet y: int = x\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_infer_float_from_literal(void) {
    CheckResult r = check_source("let x = 3.14\nlet y: float = x\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_infer_string_from_literal(void) {
    CheckResult r = check_source("let x = \"hi\"\nlet y: str = x\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_infer_bool_from_literal(void) {
    CheckResult r = check_source("let x = true\nlet y: bool = x\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

/* ================================================================
 *  Arithmetic operator tests
 * ================================================================ */

void test_int_addition(void) {
    CheckResult r = check_source("let x: int = 1 + 2\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_float_addition(void) {
    CheckResult r = check_source("let x: float = 1.0 + 2.0\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_string_concatenation(void) {
    CheckResult r = check_source("let x: str = \"a\" + \"b\"\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_int_plus_float_is_error(void) {
    CheckResult r = check_source("let x = 1 + 2.0\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_EQUAL_INT(1, r.error_count);
}

void test_int_plus_string_is_error(void) {
    CheckResult r = check_source("let x = 1 + \"hello\"\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_EQUAL_INT(1, r.error_count);
}

void test_string_minus_is_error(void) {
    CheckResult r = check_source("let x = \"a\" - \"b\"\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_EQUAL_INT(1, r.error_count);
}

/* ================================================================
 *  Comparison operator tests
 * ================================================================ */

void test_int_comparison_returns_bool(void) {
    CheckResult r = check_source("let x: bool = 1 < 2\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_float_comparison(void) {
    CheckResult r = check_source("let x: bool = 1.0 >= 2.0\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_string_equality(void) {
    CheckResult r = check_source("let x: bool = \"a\" == \"b\"\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_string_ordering_is_error(void) {
    CheckResult r = check_source("let x = \"a\" < \"b\"\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_EQUAL_INT(1, r.error_count);
}

void test_bool_equality(void) {
    CheckResult r = check_source("let x: bool = true == false\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_bool_ordering_is_error(void) {
    CheckResult r = check_source("let x = true < false\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_EQUAL_INT(1, r.error_count);
}

void test_mixed_type_comparison_is_error(void) {
    CheckResult r = check_source("let x = 1 == \"one\"\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_EQUAL_INT(1, r.error_count);
}

/* ================================================================
 *  Logical operator tests
 * ================================================================ */

void test_bool_and(void) {
    CheckResult r = check_source("let x: bool = true and false\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_bool_or(void) {
    CheckResult r = check_source("let x: bool = true or false\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_not_bool(void) {
    CheckResult r = check_source("let x: bool = not true\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_int_and_is_error(void) {
    CheckResult r = check_source("let x = 1 and 2\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_EQUAL_INT(1, r.error_count);
}

void test_not_int_is_error(void) {
    CheckResult r = check_source("let x = not 5\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_EQUAL_INT(1, r.error_count);
}

/* ================================================================
 *  Unary minus tests
 * ================================================================ */

void test_negate_int(void) {
    CheckResult r = check_source("let x: int = -5\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_negate_float(void) {
    CheckResult r = check_source("let x: float = -3.14\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_negate_string_is_error(void) {
    CheckResult r = check_source("let x = -\"hello\"\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_EQUAL_INT(1, r.error_count);
}

/* ================================================================
 *  Variable scope tests
 * ================================================================ */

void test_undefined_variable(void) {
    CheckResult r = check_source("let x: int = y\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_GREATER_OR_EQUAL(1, r.error_count);
    /* Should contain "undefined variable" somewhere in the errors */
    bool found = false;
    for (int i = 0; i < r.error_count; i++) {
        if (strstr(r.errors[i].message, "undefined variable") != NULL) {
            found = true;
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(found, "expected 'undefined variable' error");
}

void test_redeclaration_same_scope(void) {
    CheckResult r = check_source("let x: int = 1\nlet x: int = 2\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_GREATER_OR_EQUAL(1, r.error_count);
    bool found = false;
    for (int i = 0; i < r.error_count; i++) {
        if (strstr(r.errors[i].message, "already declared") != NULL) {
            found = true;
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(found, "expected 'already declared' error");
}

/* ================================================================
 *  Immutability tests
 * ================================================================ */

void test_let_reassign_is_error(void) {
    CheckResult r = check_source("let x: int = 1\nx = 2\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_EQUAL_INT(1, r.error_count);
    TEST_ASSERT_NOT_NULL(strstr(r.errors[0].message, "cannot assign to immutable"));
}

void test_mut_reassign_ok(void) {
    CheckResult r = check_source("mut x: int = 1\nx = 2\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_assign_wrong_type(void) {
    CheckResult r = check_source("mut x: int = 1\nx = \"hello\"\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_EQUAL_INT(1, r.error_count);
    TEST_ASSERT_NOT_NULL(strstr(r.errors[0].message, "expected int"));
    TEST_ASSERT_NOT_NULL(strstr(r.errors[0].message, "got str"));
}

/* ================================================================
 *  Poison propagation tests
 * ================================================================ */

void test_poison_suppresses_cascading(void) {
    /* y is undefined -> x gets poison type.
     * z: int = x should NOT produce a second error because x is poison. */
    CheckResult r = check_source("let x = y + 1\nlet z: int = x\n");
    TEST_ASSERT_TRUE(r.had_error);
    /* Should have exactly 1 error: 'undefined variable y' */
    TEST_ASSERT_EQUAL_INT(1, r.error_count);
    TEST_ASSERT_NOT_NULL(strstr(r.errors[0].message, "undefined variable"));
}

void test_poison_in_binary(void) {
    /* y and z are both undefined -- each identifier lookup produces an error.
     * But the + operation itself produces no additional error (both operands are poison). */
    CheckResult r = check_source("let x = y + z\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_EQUAL_INT(2, r.error_count);
    /* Both errors should be "undefined variable" */
    TEST_ASSERT_NOT_NULL(strstr(r.errors[0].message, "undefined variable"));
    TEST_ASSERT_NOT_NULL(strstr(r.errors[1].message, "undefined variable"));
}

/* ================================================================
 *  Multiple independent errors test
 * ================================================================ */

void test_multiple_independent_errors(void) {
    /* Two unrelated type errors */
    CheckResult r = check_source(
        "let x: int = \"hello\"\n"
        "let y: str = 42\n"
    );
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_EQUAL_INT(2, r.error_count);
}

/* ================================================================
 *  format_type_error test
 * ================================================================ */

void test_format_type_error(void) {
    const char* source = "let x: int = \"hello\"\n";
    TypeErrorInfo err;
    err.message = "type error: expected int, got str";
    err.line = 1;
    err.column = 1;

    char buf[512];
    int len = format_type_error(&err, source, buf, sizeof(buf));
    TEST_ASSERT_GREATER_THAN(0, len);

    /* Verify output contains expected format elements */
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, "error:"), "missing 'error:' prefix");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, "-->"), "missing '-->' location");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, ":1:"), "missing ':line:' in location");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, "^"), "missing caret indicator");
}

/* ================================================================
 *  Main
 * ================================================================ */

int main(void) {
    UNITY_BEGIN();

    /* Literal type tests */
    RUN_TEST(test_int_literal_type);
    RUN_TEST(test_float_literal_type);
    RUN_TEST(test_string_literal_type);
    RUN_TEST(test_bool_literal_type);

    /* Type mismatch tests */
    RUN_TEST(test_int_assigned_to_float_is_error);
    RUN_TEST(test_string_assigned_to_int_is_error);
    RUN_TEST(test_bool_assigned_to_str_is_error);

    /* Type inference tests */
    RUN_TEST(test_infer_int_from_literal);
    RUN_TEST(test_infer_float_from_literal);
    RUN_TEST(test_infer_string_from_literal);
    RUN_TEST(test_infer_bool_from_literal);

    /* Arithmetic operator tests */
    RUN_TEST(test_int_addition);
    RUN_TEST(test_float_addition);
    RUN_TEST(test_string_concatenation);
    RUN_TEST(test_int_plus_float_is_error);
    RUN_TEST(test_int_plus_string_is_error);
    RUN_TEST(test_string_minus_is_error);

    /* Comparison operator tests */
    RUN_TEST(test_int_comparison_returns_bool);
    RUN_TEST(test_float_comparison);
    RUN_TEST(test_string_equality);
    RUN_TEST(test_string_ordering_is_error);
    RUN_TEST(test_bool_equality);
    RUN_TEST(test_bool_ordering_is_error);
    RUN_TEST(test_mixed_type_comparison_is_error);

    /* Logical operator tests */
    RUN_TEST(test_bool_and);
    RUN_TEST(test_bool_or);
    RUN_TEST(test_not_bool);
    RUN_TEST(test_int_and_is_error);
    RUN_TEST(test_not_int_is_error);

    /* Unary minus tests */
    RUN_TEST(test_negate_int);
    RUN_TEST(test_negate_float);
    RUN_TEST(test_negate_string_is_error);

    /* Variable scope tests */
    RUN_TEST(test_undefined_variable);
    RUN_TEST(test_redeclaration_same_scope);

    /* Immutability tests */
    RUN_TEST(test_let_reassign_is_error);
    RUN_TEST(test_mut_reassign_ok);
    RUN_TEST(test_assign_wrong_type);

    /* Poison propagation tests */
    RUN_TEST(test_poison_suppresses_cascading);
    RUN_TEST(test_poison_in_binary);

    /* Multiple independent errors */
    RUN_TEST(test_multiple_independent_errors);

    /* format_type_error */
    RUN_TEST(test_format_type_error);

    return UNITY_END();
}
