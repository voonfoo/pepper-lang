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
 *  Function definition and call tests
 * ================================================================ */

void test_fn_def_and_call(void) {
    CheckResult r = check_source(
        "fn add(a: int, b: int): int:\n"
        "    fetch a + b\n"
        "let x: int = add(1, 2)\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_fn_wrong_arg_count(void) {
    CheckResult r = check_source(
        "fn foo(a: int): int:\n"
        "    fetch a\n"
        "foo(1, 2)\n"
    );
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_EQUAL_INT(1, r.error_count);
    TEST_ASSERT_NOT_NULL(strstr(r.errors[0].message, "expects 1 argument(s), got 2"));
}

void test_fn_wrong_arg_type(void) {
    CheckResult r = check_source(
        "fn foo(a: int): int:\n"
        "    fetch a\n"
        "foo(\"hello\")\n"
    );
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_GREATER_OR_EQUAL(1, r.error_count);
    bool found = false;
    for (int i = 0; i < r.error_count; i++) {
        if (strstr(r.errors[i].message, "expected int") != NULL &&
            strstr(r.errors[i].message, "got str") != NULL) {
            found = true;
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(found, "expected 'expected int, got str' error");
}

void test_fn_return_type_mismatch(void) {
    CheckResult r = check_source(
        "fn foo(): int:\n"
        "    fetch \"hello\"\n"
    );
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_GREATER_OR_EQUAL(1, r.error_count);
    bool found = false;
    for (int i = 0; i < r.error_count; i++) {
        if (strstr(r.errors[i].message, "expected int") != NULL &&
            strstr(r.errors[i].message, "got str") != NULL) {
            found = true;
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(found, "expected return type mismatch error");
}

void test_fn_void_no_return_ok(void) {
    CheckResult r = check_source(
        "fn greet():\n"
        "    bark(\"hi\")\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_fn_void_with_bare_fetch(void) {
    CheckResult r = check_source(
        "fn greet():\n"
        "    fetch\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_fn_void_with_value_fetch_is_error(void) {
    CheckResult r = check_source(
        "fn greet():\n"
        "    fetch 42\n"
    );
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_EQUAL_INT(1, r.error_count);
    TEST_ASSERT_NOT_NULL(strstr(r.errors[0].message, "void"));
}

void test_fn_missing_return_is_error(void) {
    CheckResult r = check_source(
        "fn foo(): int:\n"
        "    let x: int = 1\n"
    );
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_GREATER_OR_EQUAL(1, r.error_count);
    bool found = false;
    for (int i = 0; i < r.error_count; i++) {
        if (strstr(r.errors[i].message, "must return a value on all code paths") != NULL) {
            found = true;
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(found, "expected 'must return a value on all code paths' error");
}

/* ================================================================
 *  Forward reference tests (two-pass)
 * ================================================================ */

void test_forward_reference(void) {
    CheckResult r = check_source(
        "let x: int = add(1, 2)\n"
        "fn add(a: int, b: int): int:\n"
        "    fetch a + b\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_mutual_forward_reference(void) {
    CheckResult r = check_source(
        "fn is_even(n: int): bool:\n"
        "    sniff n == 0:\n"
        "        fetch true\n"
        "    else:\n"
        "        fetch is_odd(n - 1)\n"
        "fn is_odd(n: int): bool:\n"
        "    sniff n == 0:\n"
        "        fetch false\n"
        "    else:\n"
        "        fetch is_even(n - 1)\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

/* ================================================================
 *  bark() built-in tests
 * ================================================================ */

void test_bark_int(void) {
    CheckResult r = check_source("bark(42)\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_bark_string(void) {
    CheckResult r = check_source("bark(\"hello\")\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_bark_bool(void) {
    CheckResult r = check_source("bark(true)\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_bark_result_is_void(void) {
    CheckResult r = check_source("let x: int = bark(42)\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_GREATER_OR_EQUAL(1, r.error_count);
    bool found = false;
    for (int i = 0; i < r.error_count; i++) {
        if (strstr(r.errors[i].message, "void") != NULL) {
            found = true;
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(found, "expected void expression error");
}

void test_bark_no_args_is_error(void) {
    CheckResult r = check_source("bark()\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_EQUAL_INT(1, r.error_count);
    TEST_ASSERT_NOT_NULL(strstr(r.errors[0].message, "expects 1 argument(s), got 0"));
}

void test_bark_two_args_is_error(void) {
    CheckResult r = check_source("bark(1, 2)\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_EQUAL_INT(1, r.error_count);
    TEST_ASSERT_NOT_NULL(strstr(r.errors[0].message, "expects 1 argument(s), got 2"));
}

/* ================================================================
 *  Control flow tests
 * ================================================================ */

void test_if_bool_condition(void) {
    CheckResult r = check_source(
        "let x: bool = true\n"
        "sniff x:\n"
        "    bark(1)\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_if_int_condition_is_error(void) {
    CheckResult r = check_source(
        "let x: int = 5\n"
        "sniff x:\n"
        "    bark(1)\n"
    );
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_GREATER_OR_EQUAL(1, r.error_count);
    bool found = false;
    for (int i = 0; i < r.error_count; i++) {
        if (strstr(r.errors[i].message, "condition must be a bool") != NULL) {
            found = true;
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(found, "expected 'condition must be a bool' error");
}

void test_if_esniff_else(void) {
    CheckResult r = check_source(
        "let x: int = 1\n"
        "sniff x > 0:\n"
        "    bark(\"pos\")\n"
        "esniff x == 0:\n"
        "    bark(\"zero\")\n"
        "else:\n"
        "    bark(\"neg\")\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_loop_range_variable_is_int(void) {
    CheckResult r = check_source(
        "loop i in 1..10:\n"
        "    let x: int = i\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_loop_range_variable_immutable(void) {
    CheckResult r = check_source(
        "loop i in 1..10:\n"
        "    i = 5\n"
    );
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_GREATER_OR_EQUAL(1, r.error_count);
    bool found = false;
    for (int i = 0; i < r.error_count; i++) {
        if (strstr(r.errors[i].message, "cannot assign to immutable") != NULL) {
            found = true;
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(found, "expected 'cannot assign to immutable' error");
}

void test_loop_range_variable_scoped(void) {
    CheckResult r = check_source(
        "loop i in 1..10:\n"
        "    bark(i)\n"
        "let x: int = i\n"
    );
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_GREATER_OR_EQUAL(1, r.error_count);
    bool found = false;
    for (int i = 0; i < r.error_count; i++) {
        if (strstr(r.errors[i].message, "undefined variable") != NULL) {
            found = true;
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(found, "expected 'undefined variable' error for out-of-scope loop var");
}

void test_loop_while_bool_condition(void) {
    CheckResult r = check_source(
        "mut x: int = 0\n"
        "loop while x < 10:\n"
        "    x = x + 1\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_loop_while_int_condition_is_error(void) {
    CheckResult r = check_source(
        "mut x: int = 5\n"
        "loop while x:\n"
        "    x = x - 1\n"
    );
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_GREATER_OR_EQUAL(1, r.error_count);
    bool found = false;
    for (int i = 0; i < r.error_count; i++) {
        if (strstr(r.errors[i].message, "condition must be a bool") != NULL) {
            found = true;
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(found, "expected 'condition must be a bool' error");
}

/* ================================================================
 *  Return path analysis tests
 * ================================================================ */

void test_all_paths_return_if_else(void) {
    CheckResult r = check_source(
        "fn foo(x: int): int:\n"
        "    sniff x > 0:\n"
        "        fetch 1\n"
        "    else:\n"
        "        fetch 0\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_missing_else_fails_return_check(void) {
    CheckResult r = check_source(
        "fn foo(x: int): int:\n"
        "    sniff x > 0:\n"
        "        fetch 1\n"
    );
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_GREATER_OR_EQUAL(1, r.error_count);
    bool found = false;
    for (int i = 0; i < r.error_count; i++) {
        if (strstr(r.errors[i].message, "must return a value on all code paths") != NULL) {
            found = true;
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(found, "expected 'must return' error for missing else");
}

void test_all_paths_return_esniff_else(void) {
    CheckResult r = check_source(
        "fn foo(x: int): int:\n"
        "    sniff x > 0:\n"
        "        fetch 1\n"
        "    esniff x == 0:\n"
        "        fetch 0\n"
        "    else:\n"
        "        fetch -1\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

/* ================================================================
 *  fetch outside function test
 * ================================================================ */

void test_fetch_outside_function(void) {
    CheckResult r = check_source("fetch 42\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_GREATER_OR_EQUAL(1, r.error_count);
    bool found = false;
    for (int i = 0; i < r.error_count; i++) {
        if (strstr(r.errors[i].message, "cannot use 'fetch' outside of a function") != NULL) {
            found = true;
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(found, "expected 'cannot use fetch outside' error");
}

/* ================================================================
 *  Scope and shadowing in functions
 * ================================================================ */

void test_param_scope(void) {
    CheckResult r = check_source(
        "fn foo(x: int): int:\n"
        "    fetch x\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_shadow_in_nested_scope(void) {
    CheckResult r = check_source(
        "let x: int = 1\n"
        "sniff true:\n"
        "    let x: str = \"hello\"\n"
        "    bark(x)\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

/* ================================================================
 *  f-string type checking
 * ================================================================ */

void test_fstring_type_is_str(void) {
    CheckResult r = check_source("let x: str = f\"hello {42} world\"\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_fstring_invalid_expr_error(void) {
    /* f-string with type error inside interpolated expression:
     * true + 1 is a type error (bool + int) */
    CheckResult r = check_source("let x: str = f\"value: {true + 1}\"\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_GREATER_OR_EQUAL(1, r.error_count);
}

/* ================================================================
 *  Multiple error reporting integration
 * ================================================================ */

void test_multiple_errors_reported(void) {
    CheckResult r = check_source(
        "let a: int = \"bad\"\n"
        "let b: int = c\n"
        "fn foo(x: int): int:\n"
        "    fetch x\n"
        "foo(\"wrong\")\n"
    );
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_EQUAL_INT(3, r.error_count);
}

/* ================================================================
 *  Empty array inference tests
 * ================================================================ */

void test_empty_array_as_fn_arg(void) {
    CheckResult r = check_source(
        "fn sum(arr: [int]): int:\n"
        "    fetch 0\n"
        "sum([])\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_empty_array_as_return_value(void) {
    CheckResult r = check_source(
        "fn empty(): [int]:\n"
        "    fetch []\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_empty_array_no_annotation_is_error(void) {
    CheckResult r = check_source("let x = []\n");
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_GREATER_OR_EQUAL(1, r.error_count);
    bool found = false;
    for (int i = 0; i < r.error_count; i++) {
        if (strstr(r.errors[i].message, "cannot infer type of empty array") != NULL) {
            found = true;
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(found, "expected empty array inference error");
}

void test_empty_array_with_annotation(void) {
    CheckResult r = check_source("let x: [int] = []\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

/* ================================================================
 *  First-class function type tests
 * ================================================================ */

void test_fn_type_annotation_parse(void) {
    CheckResult r = check_source(
        "fn id(x: int): int:\n"
        "    fetch x\n"
        "let f: fn(int): int = id\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_fn_type_return_closure(void) {
    CheckResult r = check_source(
        "fn make_adder(n: int): fn(int): int:\n"
        "    fn adder(x: int): int:\n"
        "        fetch x + n\n"
        "    fetch adder\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_fn_type_as_parameter(void) {
    CheckResult r = check_source(
        "fn apply(f: fn(int): int, x: int): int:\n"
        "    fetch f(x)\n"
        "fn double(x: int): int:\n"
        "    fetch x * 2\n"
        "apply(double, 5)\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

void test_fn_type_wrong_return_type(void) {
    CheckResult r = check_source(
        "fn make(): fn(int): int:\n"
        "    fn wrong(x: int): str:\n"
        "        fetch \"nope\"\n"
        "    fetch wrong\n"
    );
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_GREATER_OR_EQUAL(1, r.error_count);
}

void test_fn_type_wrong_arg_count_on_call(void) {
    CheckResult r = check_source(
        "fn make(): fn(int): int:\n"
        "    fn inner(x: int): int:\n"
        "        fetch x\n"
        "    fetch inner\n"
        "let f: fn(int): int = make()\n"
        "f(1, 2)\n"
    );
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_GREATER_OR_EQUAL(1, r.error_count);
    bool found = false;
    for (int i = 0; i < r.error_count; i++) {
        if (strstr(r.errors[i].message, "expects 1 argument(s), got 2") != NULL) {
            found = true;
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(found, "expected arg count mismatch error");
}

void test_fn_type_void_return(void) {
    CheckResult r = check_source(
        "fn do_nothing():\n"
        "    bark(1)\n"
        "let f: fn() = do_nothing\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

/* ================================================================
 *  Integration: complete program type checks
 * ================================================================ */

void test_fizzbuzz_typechecks(void) {
    CheckResult r = check_source(
        "fn fizzbuzz(n: int):\n"
        "    loop i in 1..n:\n"
        "        sniff i % 15 == 0:\n"
        "            bark(\"FizzBuzz\")\n"
        "        esniff i % 3 == 0:\n"
        "            bark(\"Fizz\")\n"
        "        esniff i % 5 == 0:\n"
        "            bark(\"Buzz\")\n"
        "        else:\n"
        "            bark(i)\n"
        "fizzbuzz(100)\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

/* ================================================================
 *  Main
 * ================================================================ */

int main(void) {
    UNITY_BEGIN();

    /* Function definition and call tests */
    RUN_TEST(test_fn_def_and_call);
    RUN_TEST(test_fn_wrong_arg_count);
    RUN_TEST(test_fn_wrong_arg_type);
    RUN_TEST(test_fn_return_type_mismatch);
    RUN_TEST(test_fn_void_no_return_ok);
    RUN_TEST(test_fn_void_with_bare_fetch);
    RUN_TEST(test_fn_void_with_value_fetch_is_error);
    RUN_TEST(test_fn_missing_return_is_error);

    /* Forward reference tests (two-pass) */
    RUN_TEST(test_forward_reference);
    RUN_TEST(test_mutual_forward_reference);

    /* bark() built-in tests */
    RUN_TEST(test_bark_int);
    RUN_TEST(test_bark_string);
    RUN_TEST(test_bark_bool);
    RUN_TEST(test_bark_result_is_void);
    RUN_TEST(test_bark_no_args_is_error);
    RUN_TEST(test_bark_two_args_is_error);

    /* Control flow tests */
    RUN_TEST(test_if_bool_condition);
    RUN_TEST(test_if_int_condition_is_error);
    RUN_TEST(test_if_esniff_else);
    RUN_TEST(test_loop_range_variable_is_int);
    RUN_TEST(test_loop_range_variable_immutable);
    RUN_TEST(test_loop_range_variable_scoped);
    RUN_TEST(test_loop_while_bool_condition);
    RUN_TEST(test_loop_while_int_condition_is_error);

    /* Return path analysis tests */
    RUN_TEST(test_all_paths_return_if_else);
    RUN_TEST(test_missing_else_fails_return_check);
    RUN_TEST(test_all_paths_return_esniff_else);

    /* fetch outside function */
    RUN_TEST(test_fetch_outside_function);

    /* Scope and shadowing */
    RUN_TEST(test_param_scope);
    RUN_TEST(test_shadow_in_nested_scope);

    /* f-string type checking */
    RUN_TEST(test_fstring_type_is_str);
    RUN_TEST(test_fstring_invalid_expr_error);

    /* Multiple error reporting */
    RUN_TEST(test_multiple_errors_reported);

    /* Empty array inference */
    RUN_TEST(test_empty_array_as_fn_arg);
    RUN_TEST(test_empty_array_as_return_value);
    RUN_TEST(test_empty_array_no_annotation_is_error);
    RUN_TEST(test_empty_array_with_annotation);

    /* First-class function types */
    RUN_TEST(test_fn_type_annotation_parse);
    RUN_TEST(test_fn_type_return_closure);
    RUN_TEST(test_fn_type_as_parameter);
    RUN_TEST(test_fn_type_wrong_return_type);
    RUN_TEST(test_fn_type_wrong_arg_count_on_call);
    RUN_TEST(test_fn_type_void_return);

    /* Integration */
    RUN_TEST(test_fizzbuzz_typechecks);

    return UNITY_END();
}
