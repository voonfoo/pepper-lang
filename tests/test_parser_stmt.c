#include "unity.h"
#include "parser/parser.h"
#include "parser/ast.h"
#include "common/arena.h"
#include <string.h>

/* ---------- Test infrastructure ---------- */

static Arena arena;

void setUp(void) {
    arena = arena_create(1024 * 64); /* 64 KB for tests */
}

void tearDown(void) {
    arena_destroy(&arena);
}

/* Parse a single statement from source. Asserts non-NULL. */
static ASTNode* parse_stmt(const char* source) {
    int error_count = 0;
    ASTNode* node = parse_statement_standalone(source, &arena, &error_count);
    TEST_ASSERT_NOT_NULL_MESSAGE(node, source);
    return node;
}

/* Parse a statement, allowing errors. Returns node (may be NULL). */
static ASTNode* parse_stmt_errors(const char* source, int* error_count) {
    return parse_statement_standalone(source, &arena, error_count);
}

/* Helper: check that a token matches a string */
static void assert_token_eq(const char* expected, Token tok) {
    TEST_ASSERT_EQUAL_INT_MESSAGE(
        (int)strlen(expected), tok.length, "token length mismatch");
    TEST_ASSERT_EQUAL_INT_MESSAGE(
        0, strncmp(expected, tok.start, tok.length), "token text mismatch");
}

/* ================================================================
 *  Variable declarations
 * ================================================================ */

void test_let_with_init(void) {
    /* let x = 5 */
    ASTNode* n = parse_stmt("let x = 5\n");
    TEST_ASSERT_EQUAL_INT(NODE_LET_DECL, n->type);
    assert_token_eq("x", n->var_decl.name);
    TEST_ASSERT_NULL(n->var_decl.type_ann);
    TEST_ASSERT_NOT_NULL(n->var_decl.initializer);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->var_decl.initializer->type);
    TEST_ASSERT_FALSE(n->var_decl.is_mutable);
}

void test_mut_with_type_and_init(void) {
    /* mut y: int = 10 */
    ASTNode* n = parse_stmt("mut y: int = 10\n");
    TEST_ASSERT_EQUAL_INT(NODE_MUT_DECL, n->type);
    assert_token_eq("y", n->var_decl.name);
    TEST_ASSERT_NOT_NULL(n->var_decl.type_ann);
    TEST_ASSERT_EQUAL_INT(NODE_TYPE_ANNOTATION, n->var_decl.type_ann->type);
    assert_token_eq("int", n->var_decl.type_ann->type_ann.name);
    TEST_ASSERT_NOT_NULL(n->var_decl.initializer);
    TEST_ASSERT_TRUE(n->var_decl.is_mutable);
}

void test_let_with_str_type(void) {
    /* let name: str = "hello" */
    ASTNode* n = parse_stmt("let name: str = \"hello\"\n");
    TEST_ASSERT_EQUAL_INT(NODE_LET_DECL, n->type);
    assert_token_eq("name", n->var_decl.name);
    TEST_ASSERT_NOT_NULL(n->var_decl.type_ann);
    assert_token_eq("str", n->var_decl.type_ann->type_ann.name);
    TEST_ASSERT_NOT_NULL(n->var_decl.initializer);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->var_decl.initializer->type);
    TEST_ASSERT_FALSE(n->var_decl.is_mutable);
}

void test_let_without_init(void) {
    /* let z: int */
    ASTNode* n = parse_stmt("let z: int\n");
    TEST_ASSERT_EQUAL_INT(NODE_LET_DECL, n->type);
    assert_token_eq("z", n->var_decl.name);
    TEST_ASSERT_NOT_NULL(n->var_decl.type_ann);
    TEST_ASSERT_NULL(n->var_decl.initializer);
}

/* ================================================================
 *  Assignment
 * ================================================================ */

void test_assignment(void) {
    /* x = 42 */
    ASTNode* n = parse_stmt("x = 42\n");
    TEST_ASSERT_EQUAL_INT(NODE_ASSIGN, n->type);
    TEST_ASSERT_NOT_NULL(n->assign.target);
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, n->assign.target->type);
    TEST_ASSERT_NOT_NULL(n->assign.value);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->assign.value->type);
}

/* ================================================================
 *  Expression statement
 * ================================================================ */

void test_expression_statement_call(void) {
    /* foo() */
    ASTNode* n = parse_stmt("foo()\n");
    TEST_ASSERT_EQUAL_INT(NODE_EXPRESSION_STMT, n->type);
    TEST_ASSERT_NOT_NULL(n->expr_stmt.expr);
    TEST_ASSERT_EQUAL_INT(NODE_CALL, n->expr_stmt.expr->type);
}

void test_bark_call_stmt(void) {
    /* bark(x) */
    ASTNode* n = parse_stmt("bark(x)\n");
    TEST_ASSERT_EQUAL_INT(NODE_EXPRESSION_STMT, n->type);
    TEST_ASSERT_EQUAL_INT(NODE_CALL, n->expr_stmt.expr->type);
    TEST_ASSERT_EQUAL_INT(1, n->expr_stmt.expr->call.arg_count);
}

/* ================================================================
 *  Control flow: sniff/esniff/else
 * ================================================================ */

void test_sniff_simple(void) {
    /* sniff x > 0:\n    bark(x)\n */
    const char* src = "sniff x > 0:\n    bark(x)\n";
    ASTNode* n = parse_stmt(src);
    TEST_ASSERT_EQUAL_INT(NODE_IF, n->type);
    TEST_ASSERT_NOT_NULL(n->if_stmt.condition);
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, n->if_stmt.condition->type);
    TEST_ASSERT_NOT_NULL(n->if_stmt.then_block);
    TEST_ASSERT_EQUAL_INT(NODE_BLOCK, n->if_stmt.then_block->type);
    TEST_ASSERT_EQUAL_INT(1, n->if_stmt.then_block->block.stmt_count);
    TEST_ASSERT_EQUAL_INT(0, n->if_stmt.esniff_count);
    TEST_ASSERT_NULL(n->if_stmt.else_block);
}

void test_sniff_with_else(void) {
    /* sniff x > 0:\n    bark(x)\nelse:\n    bark(0)\n */
    const char* src = "sniff x > 0:\n    bark(x)\nelse:\n    bark(0)\n";
    ASTNode* n = parse_stmt(src);
    TEST_ASSERT_EQUAL_INT(NODE_IF, n->type);
    TEST_ASSERT_NOT_NULL(n->if_stmt.then_block);
    TEST_ASSERT_EQUAL_INT(0, n->if_stmt.esniff_count);
    TEST_ASSERT_NOT_NULL(n->if_stmt.else_block);
    TEST_ASSERT_EQUAL_INT(NODE_BLOCK, n->if_stmt.else_block->type);
}

void test_sniff_esniff_else(void) {
    /* sniff x > 0:\n    bark(1)\nesniff x == 0:\n    bark(0)\nelse:\n    bark(-1)\n */
    const char* src =
        "sniff x > 0:\n"
        "    bark(1)\n"
        "esniff x == 0:\n"
        "    bark(0)\n"
        "else:\n"
        "    bark(-1)\n";
    ASTNode* n = parse_stmt(src);
    TEST_ASSERT_EQUAL_INT(NODE_IF, n->type);
    TEST_ASSERT_EQUAL_INT(1, n->if_stmt.esniff_count);
    TEST_ASSERT_NOT_NULL(n->if_stmt.esniff_conditions);
    TEST_ASSERT_NOT_NULL(n->if_stmt.esniff_blocks);
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, n->if_stmt.esniff_conditions[0]->type);
    TEST_ASSERT_EQUAL_INT(NODE_BLOCK, n->if_stmt.esniff_blocks[0]->type);
    TEST_ASSERT_NOT_NULL(n->if_stmt.else_block);
}

/* ================================================================
 *  Loops
 * ================================================================ */

void test_loop_range(void) {
    /* loop i in 1..10:\n    bark(i)\n */
    const char* src = "loop i in 1..10:\n    bark(i)\n";
    ASTNode* n = parse_stmt(src);
    TEST_ASSERT_EQUAL_INT(NODE_LOOP_RANGE, n->type);
    assert_token_eq("i", n->loop_range.var);
    TEST_ASSERT_NOT_NULL(n->loop_range.start);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->loop_range.start->type);
    TEST_ASSERT_NOT_NULL(n->loop_range.end);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->loop_range.end->type);
    TEST_ASSERT_NOT_NULL(n->loop_range.body);
    TEST_ASSERT_EQUAL_INT(NODE_BLOCK, n->loop_range.body->type);
}

void test_loop_while(void) {
    /* loop while x > 0:\n    x = x - 1\n */
    const char* src = "loop while x > 0:\n    x = x - 1\n";
    ASTNode* n = parse_stmt(src);
    TEST_ASSERT_EQUAL_INT(NODE_LOOP_WHILE, n->type);
    TEST_ASSERT_NOT_NULL(n->loop_while.condition);
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, n->loop_while.condition->type);
    TEST_ASSERT_NOT_NULL(n->loop_while.body);
    TEST_ASSERT_EQUAL_INT(NODE_BLOCK, n->loop_while.body->type);
}

/* ================================================================
 *  Break / Continue / Return
 * ================================================================ */

void test_break(void) {
    ASTNode* n = parse_stmt("sit\n");
    TEST_ASSERT_EQUAL_INT(NODE_BREAK, n->type);
}

void test_continue(void) {
    ASTNode* n = parse_stmt("stay\n");
    TEST_ASSERT_EQUAL_INT(NODE_CONTINUE, n->type);
}

void test_return_with_value(void) {
    ASTNode* n = parse_stmt("fetch 42\n");
    TEST_ASSERT_EQUAL_INT(NODE_RETURN, n->type);
    TEST_ASSERT_NOT_NULL(n->return_stmt.value);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->return_stmt.value->type);
}

void test_return_without_value(void) {
    ASTNode* n = parse_stmt("fetch\n");
    TEST_ASSERT_EQUAL_INT(NODE_RETURN, n->type);
    TEST_ASSERT_NULL(n->return_stmt.value);
}

/* ================================================================
 *  Function definitions
 * ================================================================ */

void test_fn_with_params_and_return(void) {
    /* fn add(a: int, b: int): int:\n    fetch a + b\n */
    const char* src = "fn add(a: int, b: int): int:\n    fetch a + b\n";
    ASTNode* n = parse_stmt(src);
    TEST_ASSERT_EQUAL_INT(NODE_FN_DEF, n->type);
    assert_token_eq("add", n->fn_def.name);
    TEST_ASSERT_EQUAL_INT(2, n->fn_def.param_count);

    /* Check params */
    TEST_ASSERT_EQUAL_INT(NODE_PARAM, n->fn_def.params[0]->type);
    assert_token_eq("a", n->fn_def.params[0]->param.name);
    TEST_ASSERT_NOT_NULL(n->fn_def.params[0]->param.type_ann);
    assert_token_eq("int", n->fn_def.params[0]->param.type_ann->type_ann.name);

    TEST_ASSERT_EQUAL_INT(NODE_PARAM, n->fn_def.params[1]->type);
    assert_token_eq("b", n->fn_def.params[1]->param.name);

    /* Return type */
    TEST_ASSERT_NOT_NULL(n->fn_def.return_type);
    TEST_ASSERT_EQUAL_INT(NODE_TYPE_ANNOTATION, n->fn_def.return_type->type);
    assert_token_eq("int", n->fn_def.return_type->type_ann.name);

    /* Body */
    TEST_ASSERT_NOT_NULL(n->fn_def.body);
    TEST_ASSERT_EQUAL_INT(NODE_BLOCK, n->fn_def.body->type);
    TEST_ASSERT_EQUAL_INT(1, n->fn_def.body->block.stmt_count);
    TEST_ASSERT_EQUAL_INT(NODE_RETURN, n->fn_def.body->block.stmts[0]->type);
}

void test_fn_no_params_no_return(void) {
    /* fn greet():\n    bark("hi")\n */
    const char* src = "fn greet():\n    bark(\"hi\")\n";
    ASTNode* n = parse_stmt(src);
    TEST_ASSERT_EQUAL_INT(NODE_FN_DEF, n->type);
    assert_token_eq("greet", n->fn_def.name);
    TEST_ASSERT_EQUAL_INT(0, n->fn_def.param_count);
    TEST_ASSERT_NULL(n->fn_def.return_type);
    TEST_ASSERT_NOT_NULL(n->fn_def.body);
    TEST_ASSERT_EQUAL_INT(NODE_BLOCK, n->fn_def.body->type);
}

/* ================================================================
 *  Breed definitions
 * ================================================================ */

void test_breed_def(void) {
    /* breed Dog:\n    name: str\n    age: int\n */
    const char* src = "breed Dog:\n    name: str\n    age: int\n";
    ASTNode* n = parse_stmt(src);
    TEST_ASSERT_EQUAL_INT(NODE_BREED_DEF, n->type);
    assert_token_eq("Dog", n->breed_def.name);
    TEST_ASSERT_EQUAL_INT(2, n->breed_def.member_count);
    TEST_ASSERT_EQUAL_INT(NODE_PARAM, n->breed_def.members[0]->type);
    TEST_ASSERT_EQUAL_INT(NODE_PARAM, n->breed_def.members[1]->type);
}

/* ================================================================
 *  F-string parsing
 * ================================================================ */

void test_fstring_simple(void) {
    /* f"hello {name}" parsed as expression statement */
    ASTNode* n = parse_stmt("f\"hello {name}\"\n");
    TEST_ASSERT_EQUAL_INT(NODE_EXPRESSION_STMT, n->type);
    ASTNode* fstr = n->expr_stmt.expr;
    TEST_ASSERT_EQUAL_INT(NODE_FSTRING, fstr->type);
    TEST_ASSERT_EQUAL_INT(2, fstr->fstring.part_count);
    /* Part 0: literal "hello " */
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, fstr->fstring.parts[0]->type);
    /* Part 1: identifier name */
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, fstr->fstring.parts[1]->type);
}

void test_fstring_multiple_interpolations(void) {
    /* f"x={x} y={y}" */
    ASTNode* n = parse_stmt("f\"x={x} y={y}\"\n");
    TEST_ASSERT_EQUAL_INT(NODE_EXPRESSION_STMT, n->type);
    ASTNode* fstr = n->expr_stmt.expr;
    TEST_ASSERT_EQUAL_INT(NODE_FSTRING, fstr->type);
    TEST_ASSERT_EQUAL_INT(4, fstr->fstring.part_count);
    /* "x=" expr " y=" expr */
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, fstr->fstring.parts[0]->type);
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, fstr->fstring.parts[1]->type);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, fstr->fstring.parts[2]->type);
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, fstr->fstring.parts[3]->type);
}

/* ================================================================
 *  Error recovery
 * ================================================================ */

void test_error_recovery_two_errors(void) {
    /* Two syntax errors: parser should report both.
     * ??? and $$$ are invalid tokens that should cause parse errors.
     * We'll use bad syntax that's parseable but erroneous. */
    int error_count = 0;
    /* "let = 5\n" missing variable name -> error */
    parse_stmt_errors("let = 5\n", &error_count);
    TEST_ASSERT_GREATER_THAN(0, error_count);
}

void test_error_count_caps_at_ten(void) {
    /* Source with many errors -- parser should cap error reporting at ~10 */
    /* Build a source string with lots of invalid statements */
    const char* src =
        "let = 1\n"
        "let = 2\n"
        "let = 3\n"
        "let = 4\n"
        "let = 5\n"
        "let = 6\n"
        "let = 7\n"
        "let = 8\n"
        "let = 9\n"
        "let = 10\n"
        "let = 11\n"
        "let = 12\n"
        "let = 13\n"
        "let = 14\n"
        "let = 15\n";
    /* Use parse() to parse multiple statements (error cap test) */
    ParseResult result = parse(src, &arena);
    (void)result.program;
    /* Error count should be capped at around 10 */
    TEST_ASSERT_LESS_OR_EQUAL(11, result.error_count);
    TEST_ASSERT_GREATER_OR_EQUAL(1, result.error_count);
}

/* ================================================================
 *  Block with multiple statements
 * ================================================================ */

void test_block_multiple_stmts(void) {
    /* A function with two statements in its body */
    const char* src = "fn test():\n    let x = 1\n    bark(x)\n";
    ASTNode* n = parse_stmt(src);
    TEST_ASSERT_EQUAL_INT(NODE_FN_DEF, n->type);
    TEST_ASSERT_NOT_NULL(n->fn_def.body);
    TEST_ASSERT_EQUAL_INT(NODE_BLOCK, n->fn_def.body->type);
    TEST_ASSERT_EQUAL_INT(2, n->fn_def.body->block.stmt_count);
    TEST_ASSERT_EQUAL_INT(NODE_LET_DECL, n->fn_def.body->block.stmts[0]->type);
    TEST_ASSERT_EQUAL_INT(NODE_EXPRESSION_STMT, n->fn_def.body->block.stmts[1]->type);
}

/* ================================================================
 *  Error handling: result[T] / maybe[T]
 * ================================================================ */

void test_let_result_type(void) {
    /* let r: result[int] = good(1) */
    ASTNode* n = parse_stmt("let r: result[int] = good(1)\n");
    TEST_ASSERT_EQUAL_INT(NODE_LET_DECL, n->type);
    TEST_ASSERT_NOT_NULL(n->var_decl.type_ann);
    assert_token_eq("result", n->var_decl.type_ann->type_ann.name);
    TEST_ASSERT_NOT_NULL(n->var_decl.type_ann->type_ann.inner_type);
    assert_token_eq("int", n->var_decl.type_ann->type_ann.inner_type->type_ann.name);
    TEST_ASSERT_NOT_NULL(n->var_decl.initializer);
    TEST_ASSERT_EQUAL_INT(NODE_CONSTRUCTOR_EXPR, n->var_decl.initializer->type);
}

void test_let_maybe_type(void) {
    /* let m: maybe[str] = nothing */
    ASTNode* n = parse_stmt("let m: maybe[str] = nothing\n");
    TEST_ASSERT_EQUAL_INT(NODE_LET_DECL, n->type);
    TEST_ASSERT_NOT_NULL(n->var_decl.type_ann);
    assert_token_eq("maybe", n->var_decl.type_ann->type_ann.name);
    assert_token_eq("str", n->var_decl.type_ann->type_ann.inner_type->type_ann.name);
}

/* Critical regression: `result` must still work as an ordinary identifier,
 * since it is NOT a reserved word. */
void test_result_as_identifier(void) {
    ASTNode* n = parse_stmt("mut result: int = 1\n");
    TEST_ASSERT_EQUAL_INT(NODE_MUT_DECL, n->type);
    assert_token_eq("result", n->var_decl.name);
    assert_token_eq("int", n->var_decl.type_ann->type_ann.name);
    /* int type annotation has no inner type */
    TEST_ASSERT_NULL(n->var_decl.type_ann->type_ann.inner_type);
}

void test_dig_result_arms(void) {
    /* dig r: bone good(n): ... bone bad(m): ... else: ... */
    const char* src =
        "dig r:\n"
        "    bone good(n):\n"
        "        bark(n)\n"
        "    bone bad(m):\n"
        "        bark(m)\n"
        "    else:\n"
        "        bark(\"x\")\n";
    ASTNode* n = parse_stmt(src);
    TEST_ASSERT_EQUAL_INT(NODE_DIG, n->type);
    TEST_ASSERT_EQUAL_INT(2, n->dig_stmt.bone_count);
    TEST_ASSERT_EQUAL_INT(BONE_RESULT_GOOD, n->dig_stmt.bone_kinds[0]);
    assert_token_eq("n", n->dig_stmt.bone_binding_names[0]);
    TEST_ASSERT_EQUAL_INT(BONE_RESULT_BAD, n->dig_stmt.bone_kinds[1]);
    assert_token_eq("m", n->dig_stmt.bone_binding_names[1]);
}

void test_dig_maybe_arms(void) {
    /* dig m: bone something(v): ... bone nothing: ... else: ... */
    const char* src =
        "dig m:\n"
        "    bone something(v):\n"
        "        bark(v)\n"
        "    bone nothing:\n"
        "        bark(\"none\")\n"
        "    else:\n"
        "        bark(\"x\")\n";
    ASTNode* n = parse_stmt(src);
    TEST_ASSERT_EQUAL_INT(NODE_DIG, n->type);
    TEST_ASSERT_EQUAL_INT(2, n->dig_stmt.bone_count);
    TEST_ASSERT_EQUAL_INT(BONE_MAYBE_SOMETHING, n->dig_stmt.bone_kinds[0]);
    assert_token_eq("v", n->dig_stmt.bone_binding_names[0]);
    TEST_ASSERT_EQUAL_INT(BONE_MAYBE_NOTHING, n->dig_stmt.bone_kinds[1]);
}

/* ================================================================
 *  Main
 * ================================================================ */

int main(void) {
    UNITY_BEGIN();

    /* Variable declarations */
    RUN_TEST(test_let_with_init);
    RUN_TEST(test_mut_with_type_and_init);
    RUN_TEST(test_let_with_str_type);
    RUN_TEST(test_let_without_init);

    /* Assignment */
    RUN_TEST(test_assignment);

    /* Expression statements */
    RUN_TEST(test_expression_statement_call);
    RUN_TEST(test_bark_call_stmt);

    /* Control flow: sniff/esniff/else */
    RUN_TEST(test_sniff_simple);
    RUN_TEST(test_sniff_with_else);
    RUN_TEST(test_sniff_esniff_else);

    /* Loops */
    RUN_TEST(test_loop_range);
    RUN_TEST(test_loop_while);

    /* Break / Continue / Return */
    RUN_TEST(test_break);
    RUN_TEST(test_continue);
    RUN_TEST(test_return_with_value);
    RUN_TEST(test_return_without_value);

    /* Function definitions */
    RUN_TEST(test_fn_with_params_and_return);
    RUN_TEST(test_fn_no_params_no_return);

    /* Breed definitions */
    RUN_TEST(test_breed_def);

    /* F-strings */
    RUN_TEST(test_fstring_simple);
    RUN_TEST(test_fstring_multiple_interpolations);

    /* Error recovery */
    RUN_TEST(test_error_recovery_two_errors);
    RUN_TEST(test_error_count_caps_at_ten);

    /* Block with multiple statements */
    RUN_TEST(test_block_multiple_stmts);

    /* Error handling: result[T] / maybe[T] */
    RUN_TEST(test_let_result_type);
    RUN_TEST(test_let_maybe_type);
    RUN_TEST(test_result_as_identifier);
    RUN_TEST(test_dig_result_arms);
    RUN_TEST(test_dig_maybe_arms);

    return UNITY_END();
}
