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

/* Parse a single expression from source. Asserts non-NULL. */
static ASTNode* parse_expr(const char* source) {
    ASTNode* node = parse_expression_standalone(source, &arena);
    TEST_ASSERT_NOT_NULL_MESSAGE(node, source);
    return node;
}

/* ---------- Literal tests ---------- */

void test_integer_literal(void) {
    ASTNode* n = parse_expr("42");
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_INT_LITERAL, n->literal.value.type);
    TEST_ASSERT_EQUAL_INT(2, n->literal.value.length);
    TEST_ASSERT_EQUAL_INT(0, strncmp("42", n->literal.value.start, 2));
}

void test_arrow_lambda(void) {
    /* fn(x: int): int => x * 2  parses to an anonymous (name length 0) fn def
     * whose body is a block with a single fetch. */
    ASTNode* n = parse_expr("fn(x: int): int => x * 2");
    TEST_ASSERT_EQUAL_INT(NODE_FN_DEF, n->type);
    TEST_ASSERT_EQUAL_INT(0, n->fn_def.name.length);   /* anonymous */
    TEST_ASSERT_EQUAL_INT(1, n->fn_def.param_count);
    TEST_ASSERT_NOT_NULL(n->fn_def.return_type);
    TEST_ASSERT_NOT_NULL(n->fn_def.body);
    TEST_ASSERT_EQUAL_INT(NODE_BLOCK, n->fn_def.body->type);
    TEST_ASSERT_EQUAL_INT(1, n->fn_def.body->block.stmt_count);
    TEST_ASSERT_EQUAL_INT(NODE_RETURN, n->fn_def.body->block.stmts[0]->type);
}

void test_arrow_lambda_no_params(void) {
    ASTNode* n = parse_expr("fn(): int => 42");
    TEST_ASSERT_EQUAL_INT(NODE_FN_DEF, n->type);
    TEST_ASSERT_EQUAL_INT(0, n->fn_def.param_count);
}

void test_conditional_expression(void) {
    /* a sniff c else b  ->  NODE_TERNARY{then=a, cond=c, else=b} */
    ASTNode* n = parse_expr("a sniff c else b");
    TEST_ASSERT_EQUAL_INT(NODE_TERNARY, n->type);
    TEST_ASSERT_NOT_NULL(n->ternary.then_expr);
    TEST_ASSERT_NOT_NULL(n->ternary.condition);
    TEST_ASSERT_NOT_NULL(n->ternary.else_expr);
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, n->ternary.then_expr->type);
}

void test_conditional_right_associative(void) {
    /* a sniff c1 else b sniff c2 else d  ->  a sniff c1 else (b sniff c2 else d) */
    ASTNode* n = parse_expr("a sniff c1 else b sniff c2 else d");
    TEST_ASSERT_EQUAL_INT(NODE_TERNARY, n->type);
    TEST_ASSERT_EQUAL_INT(NODE_TERNARY, n->ternary.else_expr->type);
}

void test_float_literal(void) {
    ASTNode* n = parse_expr("3.14");
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_FLOAT_LITERAL, n->literal.value.type);
    TEST_ASSERT_EQUAL_INT(4, n->literal.value.length);
    TEST_ASSERT_EQUAL_INT(0, strncmp("3.14", n->literal.value.start, 4));
}

void test_string_literal(void) {
    ASTNode* n = parse_expr("\"hello\"");
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_STRING, n->literal.value.type);
}

void test_bool_true(void) {
    ASTNode* n = parse_expr("true");
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_TRUE, n->literal.value.type);
}

void test_bool_false(void) {
    ASTNode* n = parse_expr("false");
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_FALSE, n->literal.value.type);
}

/* ---------- Identifier tests ---------- */

void test_identifier(void) {
    ASTNode* n = parse_expr("x");
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_IDENTIFIER, n->identifier.name.type);
    TEST_ASSERT_EQUAL_INT(1, n->identifier.name.length);
    TEST_ASSERT_EQUAL_INT(0, strncmp("x", n->identifier.name.start, 1));
}

/* ---------- Binary expression tests ---------- */

void test_addition(void) {
    ASTNode* n = parse_expr("1 + 2");
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_PLUS, n->binary.op);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->binary.left->type);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->binary.right->type);
}

void test_precedence_mul_over_add(void) {
    /* 1 + 2 * 3 -> +(1, *(2, 3)) */
    ASTNode* n = parse_expr("1 + 2 * 3");
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_PLUS, n->binary.op);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->binary.left->type);

    ASTNode* right = n->binary.right;
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, right->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_STAR, right->binary.op);
}

void test_precedence_mul_before_add(void) {
    /* 1 * 2 + 3 -> +(*(1, 2), 3) */
    ASTNode* n = parse_expr("1 * 2 + 3");
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_PLUS, n->binary.op);

    ASTNode* left = n->binary.left;
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, left->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_STAR, left->binary.op);

    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->binary.right->type);
}

void test_left_associativity(void) {
    /* 1 - 2 - 3 -> -(-(1, 2), 3) */
    ASTNode* n = parse_expr("1 - 2 - 3");
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_MINUS, n->binary.op);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->binary.right->type);

    ASTNode* left = n->binary.left;
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, left->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_MINUS, left->binary.op);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, left->binary.left->type);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, left->binary.right->type);
}

void test_division(void) {
    ASTNode* n = parse_expr("10 / 2");
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_SLASH, n->binary.op);
}

void test_modulo(void) {
    ASTNode* n = parse_expr("10 % 3");
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_PERCENT, n->binary.op);
}

/* ---------- Unary expression tests ---------- */

void test_unary_negate(void) {
    ASTNode* n = parse_expr("-x");
    TEST_ASSERT_EQUAL_INT(NODE_UNARY, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_MINUS, n->unary.op);
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, n->unary.operand->type);
}

void test_unary_not(void) {
    ASTNode* n = parse_expr("not true");
    TEST_ASSERT_EQUAL_INT(NODE_UNARY, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_NOT, n->unary.op);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->unary.operand->type);
}

/* ---------- Grouping tests ---------- */

void test_grouping(void) {
    /* (1 + 2) * 3 -> *(grouping(+(1,2)), 3) */
    ASTNode* n = parse_expr("(1 + 2) * 3");
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_STAR, n->binary.op);

    ASTNode* left = n->binary.left;
    TEST_ASSERT_EQUAL_INT(NODE_GROUPING, left->type);

    ASTNode* inner = left->grouping.expr;
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, inner->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_PLUS, inner->binary.op);

    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->binary.right->type);
}

/* ---------- Range operator tests ---------- */

void test_range(void) {
    /* 1..10 -> binary(.., 1, 10) */
    ASTNode* n = parse_expr("1..10");
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_DOT_DOT, n->binary.op);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->binary.left->type);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->binary.right->type);
}

/* ---------- Comparison and equality tests ---------- */

void test_less_than(void) {
    ASTNode* n = parse_expr("a < b");
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_LESS, n->binary.op);
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, n->binary.left->type);
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, n->binary.right->type);
}

void test_greater_equal(void) {
    ASTNode* n = parse_expr("a >= b");
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_GREATER_EQUAL, n->binary.op);
}

void test_equality_and_logic(void) {
    /* a == b and c != d -> and(==(a,b), !=(c,d)) */
    ASTNode* n = parse_expr("a == b and c != d");
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_AND, n->binary.op);

    ASTNode* left = n->binary.left;
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, left->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_EQUAL_EQUAL, left->binary.op);

    ASTNode* right = n->binary.right;
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, right->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_BANG_EQUAL, right->binary.op);
}

void test_or_lower_than_and(void) {
    /* a or b and c -> or(a, and(b, c)) */
    ASTNode* n = parse_expr("a or b and c");
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_OR, n->binary.op);
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, n->binary.left->type);

    ASTNode* right = n->binary.right;
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, right->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_AND, right->binary.op);
}

/* ---------- Call expression tests ---------- */

void test_call_no_args(void) {
    ASTNode* n = parse_expr("foo()");
    TEST_ASSERT_EQUAL_INT(NODE_CALL, n->type);
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, n->call.callee->type);
    TEST_ASSERT_EQUAL_INT(0, n->call.arg_count);
}

void test_call_with_args(void) {
    ASTNode* n = parse_expr("foo(1, 2)");
    TEST_ASSERT_EQUAL_INT(NODE_CALL, n->type);
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, n->call.callee->type);
    TEST_ASSERT_EQUAL_INT(2, n->call.arg_count);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->call.args[0]->type);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->call.args[1]->type);
}

/* ---------- Index expression tests ---------- */

void test_index(void) {
    ASTNode* n = parse_expr("arr[0]");
    TEST_ASSERT_EQUAL_INT(NODE_INDEX, n->type);
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, n->index_expr.object->type);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->index_expr.index->type);
}

/* ---------- Member access tests ---------- */

void test_member(void) {
    ASTNode* n = parse_expr("obj.field");
    TEST_ASSERT_EQUAL_INT(NODE_MEMBER, n->type);
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, n->member.object->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_IDENTIFIER, n->member.name.type);
    TEST_ASSERT_EQUAL_INT(0, strncmp("field", n->member.name.start, 5));
}

/* ---------- Postfix chaining tests ---------- */

void test_postfix_chain(void) {
    /* a.b(c)[d] -> index(call(member(a, b), [c]), d) */
    ASTNode* n = parse_expr("a.b(c)[d]");

    /* Outermost: index */
    TEST_ASSERT_EQUAL_INT(NODE_INDEX, n->type);
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, n->index_expr.index->type);

    /* Middle: call */
    ASTNode* call_node = n->index_expr.object;
    TEST_ASSERT_EQUAL_INT(NODE_CALL, call_node->type);
    TEST_ASSERT_EQUAL_INT(1, call_node->call.arg_count);
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, call_node->call.args[0]->type);

    /* Inner: member */
    ASTNode* member_node = call_node->call.callee;
    TEST_ASSERT_EQUAL_INT(NODE_MEMBER, member_node->type);
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, member_node->member.object->type);
    TEST_ASSERT_EQUAL_INT(0, strncmp("b", member_node->member.name.start, 1));
}

/* ---------- Array literal tests ---------- */

void test_array_literal(void) {
    ASTNode* n = parse_expr("[1, 2, 3]");
    TEST_ASSERT_EQUAL_INT(NODE_ARRAY_LITERAL, n->type);
    TEST_ASSERT_EQUAL_INT(3, n->array_literal.element_count);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->array_literal.elements[0]->type);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->array_literal.elements[1]->type);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->array_literal.elements[2]->type);
}

void test_empty_array_literal(void) {
    ASTNode* n = parse_expr("[]");
    TEST_ASSERT_EQUAL_INT(NODE_ARRAY_LITERAL, n->type);
    TEST_ASSERT_EQUAL_INT(0, n->array_literal.element_count);
}

/* ---------- bark as callable identifier ---------- */

void test_bark_call(void) {
    /* bark(x) -> call(identifier(bark), [identifier(x)]) */
    ASTNode* n = parse_expr("bark(x)");
    TEST_ASSERT_EQUAL_INT(NODE_CALL, n->type);
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, n->call.callee->type);
    TEST_ASSERT_EQUAL_INT(1, n->call.arg_count);
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, n->call.args[0]->type);
}

/* ---------- Precedence: range below arithmetic ---------- */

void test_range_precedence(void) {
    /* 1 + 2..10 - 1 -> ..( +(1,2), -(10,1) ) */
    ASTNode* n = parse_expr("1 + 2..10 - 1");
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_DOT_DOT, n->binary.op);

    ASTNode* left = n->binary.left;
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, left->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_PLUS, left->binary.op);

    ASTNode* right = n->binary.right;
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, right->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_MINUS, right->binary.op);
}

/* ---------- Unary has higher precedence than binary ---------- */

void test_unary_precedence(void) {
    /* -a * b -> *((-a), b) */
    ASTNode* n = parse_expr("-a * b");
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_STAR, n->binary.op);

    ASTNode* left = n->binary.left;
    TEST_ASSERT_EQUAL_INT(NODE_UNARY, left->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_MINUS, left->unary.op);
}

/* ---------- Source location tracking ---------- */

void test_source_location(void) {
    ASTNode* n = parse_expr("42");
    TEST_ASSERT_EQUAL_INT(1, n->line);
    TEST_ASSERT_EQUAL_INT(1, n->column);
}

/* ---------- Error-handling expressions ---------- */

void test_constructor_good(void) {
    ASTNode* n = parse_expr("good(42)");
    TEST_ASSERT_EQUAL_INT(NODE_CONSTRUCTOR_EXPR, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_GOOD, n->constructor_expr.variant_token);
    TEST_ASSERT_NOT_NULL(n->constructor_expr.payload);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->constructor_expr.payload->type);
}

void test_constructor_bad(void) {
    ASTNode* n = parse_expr("bad(\"oops\")");
    TEST_ASSERT_EQUAL_INT(NODE_CONSTRUCTOR_EXPR, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_BAD, n->constructor_expr.variant_token);
    TEST_ASSERT_NOT_NULL(n->constructor_expr.payload);
}

void test_constructor_something(void) {
    ASTNode* n = parse_expr("something(x)");
    TEST_ASSERT_EQUAL_INT(NODE_CONSTRUCTOR_EXPR, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_SOMETHING, n->constructor_expr.variant_token);
}

void test_literal_nothing(void) {
    ASTNode* n = parse_expr("nothing");
    TEST_ASSERT_EQUAL_INT(NODE_CONSTRUCTOR_EXPR, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_NOTHING, n->constructor_expr.variant_token);
    TEST_ASSERT_NULL(n->constructor_expr.payload);
}

void test_snag_postfix(void) {
    /* `f() snag` -- snag binds the whole call chain as its operand. */
    ASTNode* n = parse_expr("f() snag");
    TEST_ASSERT_EQUAL_INT(NODE_SNAG_EXPR, n->type);
    TEST_ASSERT_EQUAL_INT(NODE_CALL, n->snag_expr.operand->type);
}

void test_or_else(void) {
    ASTNode* n = parse_expr("m or else 0");
    TEST_ASSERT_EQUAL_INT(NODE_OR_ELSE, n->type);
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, n->or_else.maybe_expr->type);
    TEST_ASSERT_EQUAL_INT(NODE_LITERAL, n->or_else.default_expr->type);
}

void test_plain_or_still_binary(void) {
    /* `a or b` (no else) must remain a plain logical-or, not or-else. */
    ASTNode* n = parse_expr("a or b");
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_OR, n->binary.op);
}

/* ---------- Pipe operator |> (desugars to NODE_CALL) ---------- */

void test_pipe_into_name(void) {
    /* `x |> f`  ->  f(x) */
    ASTNode* n = parse_expr("x |> f");
    TEST_ASSERT_EQUAL_INT(NODE_CALL, n->type);
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, n->call.callee->type);
    TEST_ASSERT_EQUAL_INT(1, n->call.arg_count);
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, n->call.args[0]->type);  /* x */
}

void test_pipe_into_call_prepends_arg(void) {
    /* `x |> f(a)`  ->  f(x, a) */
    ASTNode* n = parse_expr("x |> f(a)");
    TEST_ASSERT_EQUAL_INT(NODE_CALL, n->type);
    TEST_ASSERT_EQUAL_INT(2, n->call.arg_count);
    /* threaded value is first, original arg second */
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, n->call.args[0]->type);  /* x */
    TEST_ASSERT_EQUAL_INT(NODE_IDENTIFIER, n->call.args[1]->type);  /* a */
}

void test_pipe_chain_left_assoc(void) {
    /* `a |> f |> g`  ->  g(f(a)) : outer call is g, its arg is f(a) */
    ASTNode* n = parse_expr("a |> f |> g");
    TEST_ASSERT_EQUAL_INT(NODE_CALL, n->type);
    TEST_ASSERT_EQUAL_INT(1, n->call.arg_count);
    ASTNode* inner = n->call.args[0];
    TEST_ASSERT_EQUAL_INT(NODE_CALL, inner->type);  /* f(a) */
    TEST_ASSERT_EQUAL_INT(1, inner->call.arg_count);
}

void test_pipe_into_member_call(void) {
    /* `x |> p.dist(a)`  ->  call whose callee is a member, with x prepended */
    ASTNode* n = parse_expr("x |> p.dist(a)");
    TEST_ASSERT_EQUAL_INT(NODE_CALL, n->type);
    TEST_ASSERT_EQUAL_INT(NODE_MEMBER, n->call.callee->type);
    TEST_ASSERT_EQUAL_INT(2, n->call.arg_count);  /* x, a */
}

void test_pipe_trailing_operator_binds_result(void) {
    /* `x |> f == 1`  ->  (x |> f) == 1 : top node is the comparison */
    ASTNode* n = parse_expr("x |> f == 1");
    TEST_ASSERT_EQUAL_INT(NODE_BINARY, n->type);
    TEST_ASSERT_EQUAL_INT(TOKEN_EQUAL_EQUAL, n->binary.op);
    TEST_ASSERT_EQUAL_INT(NODE_CALL, n->binary.left->type);  /* f(x) */
}

/* ---------- Main ---------- */

int main(void) {
    UNITY_BEGIN();

    /* Literals */
    RUN_TEST(test_integer_literal);
    RUN_TEST(test_arrow_lambda);
    RUN_TEST(test_arrow_lambda_no_params);
    RUN_TEST(test_conditional_expression);
    RUN_TEST(test_conditional_right_associative);
    RUN_TEST(test_float_literal);
    RUN_TEST(test_string_literal);
    RUN_TEST(test_bool_true);
    RUN_TEST(test_bool_false);

    /* Identifiers */
    RUN_TEST(test_identifier);

    /* Binary expressions */
    RUN_TEST(test_addition);
    RUN_TEST(test_precedence_mul_over_add);
    RUN_TEST(test_precedence_mul_before_add);
    RUN_TEST(test_left_associativity);
    RUN_TEST(test_division);
    RUN_TEST(test_modulo);

    /* Unary expressions */
    RUN_TEST(test_unary_negate);
    RUN_TEST(test_unary_not);

    /* Grouping */
    RUN_TEST(test_grouping);

    /* Range */
    RUN_TEST(test_range);

    /* Comparison and logic */
    RUN_TEST(test_less_than);
    RUN_TEST(test_greater_equal);
    RUN_TEST(test_equality_and_logic);
    RUN_TEST(test_or_lower_than_and);

    /* Call, index, member */
    RUN_TEST(test_call_no_args);
    RUN_TEST(test_call_with_args);
    RUN_TEST(test_index);
    RUN_TEST(test_member);
    RUN_TEST(test_postfix_chain);

    /* Array literals */
    RUN_TEST(test_array_literal);
    RUN_TEST(test_empty_array_literal);

    /* bark as callable */
    RUN_TEST(test_bark_call);

    /* Precedence */
    RUN_TEST(test_range_precedence);
    RUN_TEST(test_unary_precedence);

    /* Source location */
    RUN_TEST(test_source_location);

    /* Error-handling expressions */
    RUN_TEST(test_constructor_good);
    RUN_TEST(test_constructor_bad);
    RUN_TEST(test_constructor_something);
    RUN_TEST(test_literal_nothing);
    RUN_TEST(test_snag_postfix);
    RUN_TEST(test_or_else);
    RUN_TEST(test_plain_or_still_binary);

    /* Pipe operator */
    RUN_TEST(test_pipe_into_name);
    RUN_TEST(test_pipe_into_call_prepends_arg);
    RUN_TEST(test_pipe_chain_left_assoc);
    RUN_TEST(test_pipe_into_member_call);
    RUN_TEST(test_pipe_trailing_operator_binds_result);

    return UNITY_END();
}
