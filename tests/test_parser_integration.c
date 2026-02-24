#include "unity.h"
#include "parser/parser.h"
#include "parser/ast.h"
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

/* Helper: check that a token matches a string */
static void assert_token_eq(const char* expected, Token tok) {
    TEST_ASSERT_EQUAL_INT_MESSAGE(
        (int)strlen(expected), tok.length, "token length mismatch");
    TEST_ASSERT_EQUAL_INT_MESSAGE(
        0, strncmp(expected, tok.start, tok.length), "token text mismatch");
}

/* ================================================================
 *  Test: Empty program
 * ================================================================ */

void test_empty_program(void) {
    ParseResult r = parse("", &arena);
    TEST_ASSERT_NOT_NULL(r.program);
    TEST_ASSERT_EQUAL_INT(NODE_PROGRAM, r.program->type);
    TEST_ASSERT_EQUAL_INT(0, r.program->program.stmt_count);
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);
}

/* ================================================================
 *  Test: Single variable declaration
 * ================================================================ */

void test_single_variable_declaration(void) {
    ParseResult r = parse("let x: int = 42\n", &arena);
    TEST_ASSERT_NOT_NULL(r.program);
    TEST_ASSERT_EQUAL_INT(NODE_PROGRAM, r.program->type);
    TEST_ASSERT_EQUAL_INT(1, r.program->program.stmt_count);
    TEST_ASSERT_FALSE(r.had_error);

    ASTNode* stmt = r.program->program.stmts[0];
    TEST_ASSERT_EQUAL_INT(NODE_LET_DECL, stmt->type);
    assert_token_eq("x", stmt->var_decl.name);
    TEST_ASSERT_NOT_NULL(stmt->var_decl.type_ann);
    TEST_ASSERT_NOT_NULL(stmt->var_decl.initializer);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, stmt->var_decl.initializer->type);
}

/* ================================================================
 *  Test: Multiple top-level statements
 * ================================================================ */

void test_multiple_top_level_statements(void) {
    ParseResult r = parse("let x = 1\nlet y = 2\nlet z = x + y\n", &arena);
    TEST_ASSERT_NOT_NULL(r.program);
    TEST_ASSERT_EQUAL_INT(NODE_PROGRAM, r.program->type);
    TEST_ASSERT_EQUAL_INT(3, r.program->program.stmt_count);
    TEST_ASSERT_FALSE(r.had_error);

    TEST_ASSERT_EQUAL_INT(NODE_LET_DECL, r.program->program.stmts[0]->type);
    TEST_ASSERT_EQUAL_INT(NODE_LET_DECL, r.program->program.stmts[1]->type);
    TEST_ASSERT_EQUAL_INT(NODE_LET_DECL, r.program->program.stmts[2]->type);

    /* Third statement has a binary expression initializer */
    ASTNode* init = r.program->program.stmts[2]->var_decl.initializer;
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, init->type);
}

/* ================================================================
 *  Test: Function definition with body
 * ================================================================ */

void test_function_definition(void) {
    const char* src = "fn add(a: int, b: int): int:\n    fetch a + b\n";
    ParseResult r = parse(src, &arena);
    TEST_ASSERT_NOT_NULL(r.program);
    TEST_ASSERT_EQUAL_INT(1, r.program->program.stmt_count);
    TEST_ASSERT_FALSE(r.had_error);

    ASTNode* fn = r.program->program.stmts[0];
    TEST_ASSERT_EQUAL_INT(NODE_FN_DEF, fn->type);
    assert_token_eq("add", fn->fn_def.name);
    TEST_ASSERT_EQUAL_INT(2, fn->fn_def.param_count);
    TEST_ASSERT_NOT_NULL(fn->fn_def.return_type);
    TEST_ASSERT_NOT_NULL(fn->fn_def.body);
    TEST_ASSERT_EQUAL_INT(NODE_BLOCK, fn->fn_def.body->type);
    TEST_ASSERT_EQUAL_INT(1, fn->fn_def.body->block.stmt_count);
    TEST_ASSERT_EQUAL_INT(NODE_RETURN, fn->fn_def.body->block.stmts[0]->type);
}

/* ================================================================
 *  Test: sniff/esniff/else complete chain
 * ================================================================ */

void test_sniff_esniff_else(void) {
    const char* src =
        "sniff x > 0:\n"
        "    bark(x)\n"
        "esniff x == 0:\n"
        "    bark(0)\n"
        "else:\n"
        "    bark(-1)\n";
    ParseResult r = parse(src, &arena);
    TEST_ASSERT_NOT_NULL(r.program);
    TEST_ASSERT_EQUAL_INT(1, r.program->program.stmt_count);
    TEST_ASSERT_FALSE(r.had_error);

    ASTNode* if_node = r.program->program.stmts[0];
    TEST_ASSERT_EQUAL_INT(NODE_IF, if_node->type);
    TEST_ASSERT_NOT_NULL(if_node->if_stmt.condition);
    TEST_ASSERT_NOT_NULL(if_node->if_stmt.then_block);
    TEST_ASSERT_EQUAL_INT(1, if_node->if_stmt.esniff_count);
    TEST_ASSERT_NOT_NULL(if_node->if_stmt.else_block);
}

/* ================================================================
 *  Test: Nested blocks (function containing loop containing if)
 * ================================================================ */

void test_nested_blocks(void) {
    const char* src =
        "fn process(n: int):\n"
        "    loop i in 1..n:\n"
        "        sniff i % 2 == 0:\n"
        "            bark(i)\n";
    ParseResult r = parse(src, &arena);
    TEST_ASSERT_NOT_NULL(r.program);
    TEST_ASSERT_EQUAL_INT(1, r.program->program.stmt_count);
    TEST_ASSERT_FALSE(r.had_error);

    /* fn > block > loop_range > block > if > block */
    ASTNode* fn = r.program->program.stmts[0];
    TEST_ASSERT_EQUAL_INT(NODE_FN_DEF, fn->type);

    ASTNode* fn_body = fn->fn_def.body;
    TEST_ASSERT_EQUAL_INT(NODE_BLOCK, fn_body->type);
    TEST_ASSERT_EQUAL_INT(1, fn_body->block.stmt_count);

    ASTNode* loop = fn_body->block.stmts[0];
    TEST_ASSERT_EQUAL_INT(NODE_LOOP_RANGE, loop->type);

    ASTNode* loop_body = loop->loop_range.body;
    TEST_ASSERT_EQUAL_INT(NODE_BLOCK, loop_body->type);
    TEST_ASSERT_EQUAL_INT(1, loop_body->block.stmt_count);

    ASTNode* if_node = loop_body->block.stmts[0];
    TEST_ASSERT_EQUAL_INT(NODE_IF, if_node->type);

    ASTNode* if_body = if_node->if_stmt.then_block;
    TEST_ASSERT_EQUAL_INT(NODE_BLOCK, if_body->type);
    TEST_ASSERT_EQUAL_INT(1, if_body->block.stmt_count);
}

/* ================================================================
 *  Test: FizzBuzz from PROJECT.md
 * ================================================================ */

void test_fizzbuzz(void) {
    const char* src =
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
        "\n"
        "fizzbuzz(100)\n";
    ParseResult r = parse(src, &arena);
    TEST_ASSERT_NOT_NULL(r.program);
    TEST_ASSERT_EQUAL_INT(NODE_PROGRAM, r.program->type);
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_INT(0, r.error_count);

    /* Should have 2 top-level statements: fn_def + expression_stmt */
    TEST_ASSERT_EQUAL_INT(2, r.program->program.stmt_count);

    ASTNode* fn = r.program->program.stmts[0];
    TEST_ASSERT_EQUAL_INT(NODE_FN_DEF, fn->type);
    assert_token_eq("fizzbuzz", fn->fn_def.name);
    TEST_ASSERT_EQUAL_INT(1, fn->fn_def.param_count);

    ASTNode* call_stmt = r.program->program.stmts[1];
    TEST_ASSERT_EQUAL_INT(NODE_EXPRESSION_STMT, call_stmt->type);
    TEST_ASSERT_EQUAL_INT(NODE_CALL, call_stmt->expr_stmt.expr->type);

    /* Use ast_to_string to verify the tree contains key substrings */
    char* s = ast_to_string(r.program);
    TEST_ASSERT_NOT_NULL(s);

    /* Verify key parts of the FizzBuzz S-expression */
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(s, "(fn fizzbuzz"), "missing fn fizzbuzz");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(s, "(loop-range i"), "missing loop-range");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(s, "(call (ident bark)"), "missing bark call");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(s, "(literal \"FizzBuzz\")"), "missing FizzBuzz literal");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(s, "(literal \"Fizz\")"), "missing Fizz literal");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(s, "(literal \"Buzz\")"), "missing Buzz literal");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(s, "(esniff"), "missing esniff");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(s, "(else"), "missing else");

    free(s);
}

/* ================================================================
 *  Test: Error recovery - multiple errors
 * ================================================================ */

void test_error_recovery_multiple(void) {
    /* Source with 3 deliberate syntax errors */
    const char* src =
        "let = 1\n"      /* error: missing variable name */
        "let y = 2\n"    /* valid */
        "let = 3\n"      /* error: missing variable name */
        "let w = 4\n"    /* valid */
        "let = 5\n";     /* error: missing variable name */
    ParseResult r = parse(src, &arena);
    TEST_ASSERT_NOT_NULL(r.program);
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_GREATER_OR_EQUAL(1, r.error_count);

    /* Parser should still produce partial AST with some valid nodes */
    TEST_ASSERT_GREATER_OR_EQUAL(1, r.program->program.stmt_count);
}

/* ================================================================
 *  Test: Error formatting
 * ================================================================ */

void test_error_formatting(void) {
    /* Parse source with an error */
    const char* src = "let = 5\n";
    ParseResult r = parse(src, &arena);
    TEST_ASSERT_TRUE(r.had_error);
    TEST_ASSERT_GREATER_OR_EQUAL(1, r.error_count);

    /* Format the first error */
    char buf[512];
    int len = format_parse_error(&r.errors[0], src, buf, sizeof(buf));
    TEST_ASSERT_GREATER_THAN(0, len);

    /* Verify output contains expected format elements */
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, "error:"), "missing 'error:' prefix");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, "-->"), "missing '-->' location");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, "line"), "missing 'line' in location");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, "^"), "missing caret indicator");
}

/* ================================================================
 *  Test: Breed definition
 * ================================================================ */

void test_breed_definition(void) {
    const char* src = "breed Dog:\n    let name: str\n    let age: int\n";
    ParseResult r = parse(src, &arena);
    TEST_ASSERT_NOT_NULL(r.program);
    TEST_ASSERT_EQUAL_INT(1, r.program->program.stmt_count);
    TEST_ASSERT_FALSE(r.had_error);

    ASTNode* breed = r.program->program.stmts[0];
    TEST_ASSERT_EQUAL_INT(NODE_BREED_DEF, breed->type);
    assert_token_eq("Dog", breed->breed_def.name);
    TEST_ASSERT_EQUAL_INT(2, breed->breed_def.member_count);
    TEST_ASSERT_EQUAL_INT(NODE_LET_DECL, breed->breed_def.members[0]->type);
    TEST_ASSERT_EQUAL_INT(NODE_LET_DECL, breed->breed_def.members[1]->type);
}

/* ================================================================
 *  Test: AST debug printer
 * ================================================================ */

void test_ast_debug_printer(void) {
    /* Parse a simple expression via parse() wrapping in a program */
    const char* src = "let x = 1 + 2\n";
    ParseResult r = parse(src, &arena);
    TEST_ASSERT_NOT_NULL(r.program);
    TEST_ASSERT_FALSE(r.had_error);

    char* s = ast_to_string(r.program);
    TEST_ASSERT_NOT_NULL(s);

    /* Should produce: (program (let x (binary + (literal 1) (literal 2)))) */
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(s, "(program"), "missing (program");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(s, "(let x"), "missing (let x");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(s, "(binary +"), "missing (binary +");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(s, "(literal 1)"), "missing (literal 1)");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(s, "(literal 2)"), "missing (literal 2)");

    free(s);
}

/* ================================================================
 *  Test: AST printer handles NULL gracefully
 * ================================================================ */

void test_ast_printer_null(void) {
    char* s = ast_to_string(NULL);
    TEST_ASSERT_NOT_NULL(s);
    TEST_ASSERT_EQUAL_STRING("(null)", s);
    free(s);
}

/* ================================================================
 *  Test: AST printer for empty program
 * ================================================================ */

void test_ast_printer_empty_program(void) {
    ParseResult r = parse("", &arena);
    char* s = ast_to_string(r.program);
    TEST_ASSERT_NOT_NULL(s);
    TEST_ASSERT_EQUAL_STRING("(program)", s);
    free(s);
}

/* ================================================================
 *  Main
 * ================================================================ */

int main(void) {
    UNITY_BEGIN();

    /* End-to-end parsing tests */
    RUN_TEST(test_empty_program);
    RUN_TEST(test_single_variable_declaration);
    RUN_TEST(test_multiple_top_level_statements);
    RUN_TEST(test_function_definition);
    RUN_TEST(test_sniff_esniff_else);
    RUN_TEST(test_nested_blocks);
    RUN_TEST(test_fizzbuzz);

    /* Error handling */
    RUN_TEST(test_error_recovery_multiple);
    RUN_TEST(test_error_formatting);

    /* Definitions */
    RUN_TEST(test_breed_definition);

    /* AST debug printer */
    RUN_TEST(test_ast_debug_printer);
    RUN_TEST(test_ast_printer_null);
    RUN_TEST(test_ast_printer_empty_program);

    return UNITY_END();
}
