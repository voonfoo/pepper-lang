#include "unity.h"
#include "compiler/compiler.h"
#include "compiler/opcode.h"
#include "compiler/chunk.h"
#include "vm/value.h"
#include "vm/object.h"
#include "parser/parser.h"
#include "checker/checker.h"
#include "common/arena.h"
#include <string.h>

/* ========== Test helper ========== */

/* Helper struct to hold compiled bytecode for test inspection.
 * Provides direct access to the chunk from the ObjFunction. */
typedef struct {
    bool had_error;
    Chunk* chunk;          /* Points into function->chunk (do NOT free separately) */
    ObjFunction* function; /* The compiled function (freed by intern_table_free) */
} TestCompileResult;

/* Compile a source string through the full pipeline: parse -> check -> compile.
 * Returns a TestCompileResult. The ObjFunction is freed via intern_table_free in tearDown. */
static TestCompileResult compile_source(const char* source) {
    Arena arena = arena_create(1024 * 1024);
    ParseResult pr = parse(source, &arena);
    if (pr.had_error) {
        arena_destroy(&arena);
        TestCompileResult fail = { .had_error = true, .chunk = NULL, .function = NULL };
        return fail;
    }
    CheckResult cr = check(pr.program, source, &arena);
    if (cr.had_error) {
        arena_destroy(&arena);
        TestCompileResult fail = { .had_error = true, .chunk = NULL, .function = NULL };
        return fail;
    }
    CompileResult result = compile(pr.program, source);
    arena_destroy(&arena);

    TestCompileResult tr;
    tr.had_error = result.had_error;
    tr.function = result.function;
    tr.chunk = result.function ? &result.function->chunk : NULL;
    return tr;
}

void setUp(void) {
    intern_table_init();
}

void tearDown(void) {
    intern_table_free();
}

/* ========== Task 1: Literal compilation tests ========== */

void test_compile_int_literal(void) {
    TestCompileResult r = compile_source("42\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* Expect: OP_CONSTANT(0), OP_POP, OP_RETURN */
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[0]);
    uint8_t idx = r.chunk->code[1];
    Value v = ARRAY_GET(r.chunk->constants, Value, idx);
    TEST_ASSERT_EQUAL_INT(VAL_INT, v.type);
    TEST_ASSERT_EQUAL_INT64(42, AS_INT(v));
}

void test_compile_float_literal(void) {
    TestCompileResult r = compile_source("3.14\n");
    TEST_ASSERT_FALSE(r.had_error);

    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[0]);
    uint8_t idx = r.chunk->code[1];
    Value v = ARRAY_GET(r.chunk->constants, Value, idx);
    TEST_ASSERT_EQUAL_INT(VAL_FLOAT, v.type);
    TEST_ASSERT_DOUBLE_WITHIN(0.001, 3.14, AS_FLOAT(v));
}

void test_compile_bool_good(void) {
    TestCompileResult r = compile_source("good\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* good -> OP_TRUE */
    TEST_ASSERT_EQUAL_UINT8(OP_TRUE, r.chunk->code[0]);
}

void test_compile_bool_bad(void) {
    TestCompileResult r = compile_source("bad\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* bad -> OP_FALSE */
    TEST_ASSERT_EQUAL_UINT8(OP_FALSE, r.chunk->code[0]);
}

void test_compile_string_literal(void) {
    TestCompileResult r = compile_source("\"hello\"\n");
    TEST_ASSERT_FALSE(r.had_error);

    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[0]);
    uint8_t idx = r.chunk->code[1];
    Value v = ARRAY_GET(r.chunk->constants, Value, idx);
    TEST_ASSERT_TRUE(IS_STRING(v));
    TEST_ASSERT_EQUAL_STRING("hello", AS_CSTRING(v));
}

/* ========== Task 1: Binary operator tests ========== */

void test_compile_binary_add(void) {
    TestCompileResult r = compile_source("1 + 2\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* Expect: OP_CONSTANT(1), OP_CONSTANT(2), OP_ADD, OP_POP, OP_RETURN */
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[0]);
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[2]);
    TEST_ASSERT_EQUAL_UINT8(OP_ADD, r.chunk->code[4]);
}

void test_compile_binary_subtract(void) {
    TestCompileResult r = compile_source("5 - 3\n");
    TEST_ASSERT_FALSE(r.had_error);

    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[0]);
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[2]);
    TEST_ASSERT_EQUAL_UINT8(OP_SUBTRACT, r.chunk->code[4]);
}

void test_compile_binary_multiply(void) {
    TestCompileResult r = compile_source("2 * 3\n");
    TEST_ASSERT_FALSE(r.had_error);

    TEST_ASSERT_EQUAL_UINT8(OP_MULTIPLY, r.chunk->code[4]);
}

void test_compile_binary_divide(void) {
    TestCompileResult r = compile_source("10 / 2\n");
    TEST_ASSERT_FALSE(r.had_error);

    TEST_ASSERT_EQUAL_UINT8(OP_DIVIDE, r.chunk->code[4]);
}

void test_compile_binary_modulo(void) {
    TestCompileResult r = compile_source("10 % 3\n");
    TEST_ASSERT_FALSE(r.had_error);

    TEST_ASSERT_EQUAL_UINT8(OP_MODULO, r.chunk->code[4]);
}

/* ========== Task 1: Comparison operator tests ========== */

void test_compile_less_than(void) {
    TestCompileResult r = compile_source("1 < 2\n");
    TEST_ASSERT_FALSE(r.had_error);

    TEST_ASSERT_EQUAL_UINT8(OP_LESS, r.chunk->code[4]);
}

void test_compile_less_equal(void) {
    TestCompileResult r = compile_source("1 <= 2\n");
    TEST_ASSERT_FALSE(r.had_error);

    TEST_ASSERT_EQUAL_UINT8(OP_LESS_EQUAL, r.chunk->code[4]);
}

void test_compile_greater_than(void) {
    TestCompileResult r = compile_source("2 > 1\n");
    TEST_ASSERT_FALSE(r.had_error);

    TEST_ASSERT_EQUAL_UINT8(OP_GREATER, r.chunk->code[4]);
}

void test_compile_greater_equal(void) {
    TestCompileResult r = compile_source("2 >= 1\n");
    TEST_ASSERT_FALSE(r.had_error);

    TEST_ASSERT_EQUAL_UINT8(OP_GREATER_EQUAL, r.chunk->code[4]);
}

void test_compile_equal_equal(void) {
    TestCompileResult r = compile_source("1 == 1\n");
    TEST_ASSERT_FALSE(r.had_error);

    TEST_ASSERT_EQUAL_UINT8(OP_EQUAL, r.chunk->code[4]);
}

void test_compile_not_equal(void) {
    TestCompileResult r = compile_source("1 != 2\n");
    TEST_ASSERT_FALSE(r.had_error);

    TEST_ASSERT_EQUAL_UINT8(OP_NOT_EQUAL, r.chunk->code[4]);
}

/* ========== Task 1: Unary operator tests ========== */

void test_compile_unary_negate(void) {
    TestCompileResult r = compile_source("-5\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* Expect: OP_CONSTANT(5), OP_NEGATE, OP_POP, OP_RETURN */
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[0]);
    TEST_ASSERT_EQUAL_UINT8(OP_NEGATE, r.chunk->code[2]);
}

void test_compile_unary_not(void) {
    TestCompileResult r = compile_source("not good\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* Expect: OP_TRUE, OP_NOT, OP_POP, OP_RETURN */
    TEST_ASSERT_EQUAL_UINT8(OP_TRUE, r.chunk->code[0]);
    TEST_ASSERT_EQUAL_UINT8(OP_NOT, r.chunk->code[1]);
}

/* ========== Task 1: Short-circuit logical tests ========== */

void test_compile_short_circuit_and(void) {
    TestCompileResult r = compile_source("good and bad\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* good and bad:
     * 0: OP_TRUE          (compile 'good')
     * 1: OP_JUMP_IF_FALSE (jump to end if falsey)
     * 2: hi byte
     * 3: lo byte
     * 4: OP_POP           (pop 'good' since we're evaluating 'bad')
     * 5: OP_FALSE          (compile 'bad')
     * -- end target here --
     * 6: OP_POP           (expression statement pop)
     * 7: OP_RETURN
     */
    TEST_ASSERT_EQUAL_UINT8(OP_TRUE, r.chunk->code[0]);
    TEST_ASSERT_EQUAL_UINT8(OP_JUMP_IF_FALSE, r.chunk->code[1]);
    TEST_ASSERT_EQUAL_UINT8(OP_POP, r.chunk->code[4]);
    TEST_ASSERT_EQUAL_UINT8(OP_FALSE, r.chunk->code[5]);

    /* Verify jump target: should jump over OP_POP + OP_FALSE (2 bytes) */
    int jump_offset = (r.chunk->code[2] << 8) | r.chunk->code[3];
    TEST_ASSERT_EQUAL_INT(2, jump_offset);
}

void test_compile_short_circuit_or(void) {
    TestCompileResult r = compile_source("good or bad\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* good or bad:
     * 0: OP_TRUE              (compile 'good')
     * 1: OP_JUMP_IF_FALSE     (if false, skip to else)
     * 2: hi
     * 3: lo
     * 4: OP_JUMP              (if true, skip to end)
     * 5: hi
     * 6: lo
     * 7: OP_POP               (else: pop 'good')
     * 8: OP_FALSE             (compile 'bad')
     * -- end target here --
     * 9: OP_POP               (expression statement pop)
     * 10: OP_RETURN
     */
    TEST_ASSERT_EQUAL_UINT8(OP_TRUE, r.chunk->code[0]);
    TEST_ASSERT_EQUAL_UINT8(OP_JUMP_IF_FALSE, r.chunk->code[1]);
    TEST_ASSERT_EQUAL_UINT8(OP_JUMP, r.chunk->code[4]);
    TEST_ASSERT_EQUAL_UINT8(OP_POP, r.chunk->code[7]);
    TEST_ASSERT_EQUAL_UINT8(OP_FALSE, r.chunk->code[8]);

    /* OP_JUMP_IF_FALSE should jump over OP_JUMP (3 bytes) to OP_POP at offset 7 */
    int jif_offset = (r.chunk->code[2] << 8) | r.chunk->code[3];
    TEST_ASSERT_EQUAL_INT(3, jif_offset);

    /* OP_JUMP should jump over OP_POP + OP_FALSE (2 bytes) to end */
    int j_offset = (r.chunk->code[5] << 8) | r.chunk->code[6];
    TEST_ASSERT_EQUAL_INT(2, j_offset);
}

/* ========== Task 1: Grouping test ========== */

void test_compile_grouping(void) {
    TestCompileResult r = compile_source("(1 + 2)\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* Same as 1 + 2: OP_CONSTANT, OP_CONSTANT, OP_ADD */
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[0]);
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[2]);
    TEST_ASSERT_EQUAL_UINT8(OP_ADD, r.chunk->code[4]);
}

/* ========== Task 1: Source location tests ========== */

void test_compile_source_locations(void) {
    TestCompileResult r = compile_source("42\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* All bytes of the literal should reference line 1 */
    TEST_ASSERT_EQUAL_INT(1, r.chunk->lines[0]);  /* OP_CONSTANT */
    TEST_ASSERT_EQUAL_INT(1, r.chunk->lines[1]);  /* constant index */
}

/* ========== Task 1: Comment handling (PRIM-06) ========== */

void test_compile_comment_ignored(void) {
    /* Source with comment should compile identically to without */
    TestCompileResult r1 = compile_source("# this is a comment\n42\n");
    TestCompileResult r2 = compile_source("42\n");
    TEST_ASSERT_FALSE(r1.had_error);
    TEST_ASSERT_FALSE(r2.had_error);

    /* Same bytecode length */
    TEST_ASSERT_EQUAL_INT(r2.chunk->count, r1.chunk->count);

    /* Same opcodes */
    for (int i = 0; i < r1.chunk->count; i++) {
        TEST_ASSERT_EQUAL_UINT8(r2.chunk->code[i], r1.chunk->code[i]);
    }
}

/* ========== Task 2: Variable declaration tests ========== */

void test_compile_let_declaration(void) {
    TestCompileResult r = compile_source("let x: int = 42\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* Expect: OP_CONSTANT(42) -- value on stack becomes local slot 0 */
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[0]);
    uint8_t idx = r.chunk->code[1];
    Value v = ARRAY_GET(r.chunk->constants, Value, idx);
    TEST_ASSERT_EQUAL_INT64(42, AS_INT(v));

    /* No OP_POP -- the value stays on stack as the local's slot */
    /* Next should be OP_RETURN (end of program) */
    TEST_ASSERT_EQUAL_UINT8(OP_RETURN, r.chunk->code[2]);
}

void test_compile_variable_access(void) {
    TestCompileResult r = compile_source("let x: int = 42\nx\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* OP_CONSTANT(42) at [0,1] -- declare x (slot 0)
     * OP_GET_LOCAL(0) at [2,3] -- access x
     * OP_POP at [4] -- expression statement pop
     * OP_RETURN at [5]
     */
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[0]);
    TEST_ASSERT_EQUAL_UINT8(OP_GET_LOCAL, r.chunk->code[2]);
    TEST_ASSERT_EQUAL_UINT8(0, r.chunk->code[3]);  /* slot 0 */
    TEST_ASSERT_EQUAL_UINT8(OP_POP, r.chunk->code[4]);
    TEST_ASSERT_EQUAL_UINT8(OP_RETURN, r.chunk->code[5]);
}

void test_compile_mut_assignment(void) {
    TestCompileResult r = compile_source("mut x: int = 1\nx = 2\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* OP_CONSTANT(1) at [0,1] -- declare mut x (slot 0)
     * OP_CONSTANT(2) at [2,3] -- push new value
     * OP_SET_LOCAL(0) at [4,5] -- assign to x (leaves value on stack)
     * OP_POP at [6] -- assignment is a statement, pop the result
     * OP_RETURN at [7]
     */
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[0]);
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[2]);
    TEST_ASSERT_EQUAL_UINT8(OP_SET_LOCAL, r.chunk->code[4]);
    TEST_ASSERT_EQUAL_UINT8(0, r.chunk->code[5]);  /* slot 0 */
    TEST_ASSERT_EQUAL_UINT8(OP_POP, r.chunk->code[6]);
    TEST_ASSERT_EQUAL_UINT8(OP_RETURN, r.chunk->code[7]);
}

/* ========== Task 2: bark() tests ========== */

void test_compile_bark(void) {
    TestCompileResult r = compile_source("bark(42)\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* OP_CONSTANT(42) at [0,1], OP_BARK at [2], OP_RETURN at [3] */
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[0]);
    TEST_ASSERT_EQUAL_UINT8(OP_BARK, r.chunk->code[2]);
    TEST_ASSERT_EQUAL_UINT8(OP_RETURN, r.chunk->code[3]);
}

void test_compile_bark_no_extra_pop(void) {
    TestCompileResult r = compile_source("bark(1)\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* bark should NOT emit OP_POP after OP_BARK */
    /* OP_CONSTANT(1) at [0,1], OP_BARK at [2], OP_RETURN at [3] */
    TEST_ASSERT_EQUAL_UINT8(OP_BARK, r.chunk->code[2]);
    /* No OP_POP between OP_BARK and OP_RETURN */
    TEST_ASSERT_EQUAL_UINT8(OP_RETURN, r.chunk->code[3]);
}

/* ========== Task 2: Expression statement pop tests ========== */

void test_compile_expr_stmt_pops(void) {
    TestCompileResult r = compile_source("1 + 2\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* OP_CONSTANT, OP_CONSTANT, OP_ADD, OP_POP, OP_RETURN */
    TEST_ASSERT_EQUAL_UINT8(OP_ADD, r.chunk->code[4]);
    TEST_ASSERT_EQUAL_UINT8(OP_POP, r.chunk->code[5]);
    TEST_ASSERT_EQUAL_UINT8(OP_RETURN, r.chunk->code[6]);
}

/* ========== Task 2: Multiple variables with correct slot indices ========== */

void test_compile_multiple_variables(void) {
    TestCompileResult r = compile_source("let a: int = 1\nlet b: int = 2\na + b\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* OP_CONSTANT(1) at [0,1] -- a = slot 0
     * OP_CONSTANT(2) at [2,3] -- b = slot 1
     * OP_GET_LOCAL(0) at [4,5] -- get a
     * OP_GET_LOCAL(1) at [6,7] -- get b
     * OP_ADD at [8]
     * OP_POP at [9]
     * OP_RETURN at [10]
     */
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[0]);
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[2]);
    TEST_ASSERT_EQUAL_UINT8(OP_GET_LOCAL, r.chunk->code[4]);
    TEST_ASSERT_EQUAL_UINT8(0, r.chunk->code[5]);  /* a = slot 0 */
    TEST_ASSERT_EQUAL_UINT8(OP_GET_LOCAL, r.chunk->code[6]);
    TEST_ASSERT_EQUAL_UINT8(1, r.chunk->code[7]);  /* b = slot 1 */
    TEST_ASSERT_EQUAL_UINT8(OP_ADD, r.chunk->code[8]);
    TEST_ASSERT_EQUAL_UINT8(OP_POP, r.chunk->code[9]);
}

/* ========== Task 2: Comment handling through compilation ========== */

void test_compile_comment_before_bark(void) {
    /* Comment + bark should compile same as just bark */
    TestCompileResult r1 = compile_source("# this is a comment\nbark(42)\n");
    TestCompileResult r2 = compile_source("bark(42)\n");
    TEST_ASSERT_FALSE(r1.had_error);
    TEST_ASSERT_FALSE(r2.had_error);

    TEST_ASSERT_EQUAL_INT(r2.chunk->count, r1.chunk->count);
    for (int i = 0; i < r1.chunk->count; i++) {
        TEST_ASSERT_EQUAL_UINT8(r2.chunk->code[i], r1.chunk->code[i]);
    }
}

/* ========== Phase 5 Task 1: ObjFunction infrastructure ========== */

void test_compile_returns_obj_function(void) {
    /* compile() should return ObjFunction* and existing programs still produce correct bytecode */
    TestCompileResult r = compile_source("42\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_NOT_NULL(r.function);
    TEST_ASSERT_NOT_NULL(r.chunk);

    /* Script function should have NULL name */
    TEST_ASSERT_NULL(r.function->name);
    TEST_ASSERT_EQUAL_INT(0, r.function->arity);

    /* Verify bytecode is in function's chunk */
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[0]);
}

void test_compile_obj_function_bytecode_intact(void) {
    /* Existing variable + bark program still produces correct bytecodes */
    TestCompileResult r = compile_source("let x: int = 10\nbark(x)\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_NOT_NULL(r.function);

    /* OP_CONSTANT(10) at [0,1], OP_GET_LOCAL(0) at [2,3], OP_BARK at [4], OP_RETURN at [5] */
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[0]);
    TEST_ASSERT_EQUAL_UINT8(OP_GET_LOCAL, r.chunk->code[2]);
    TEST_ASSERT_EQUAL_UINT8(0, r.chunk->code[3]);
    TEST_ASSERT_EQUAL_UINT8(OP_BARK, r.chunk->code[4]);
    TEST_ASSERT_EQUAL_UINT8(OP_RETURN, r.chunk->code[5]);
}

/* ========== Phase 5 Task 1: Checker sit/stay validation ========== */

/* Helper to check for checker errors (uses parse+check pipeline) */
static bool checker_has_error(const char* source, const char* expected_msg) {
    Arena arena = arena_create(1024 * 1024);
    ParseResult pr = parse(source, &arena);
    if (pr.had_error) {
        arena_destroy(&arena);
        return false;  /* Parse error, not checker error */
    }
    CheckResult cr = check(pr.program, source, &arena);
    bool found = false;
    if (cr.had_error) {
        for (int i = 0; i < cr.error_count; i++) {
            if (strstr(cr.errors[i].message, expected_msg) != NULL) {
                found = true;
                break;
            }
        }
    }
    arena_destroy(&arena);
    return found;
}

/* Helper to check that checker passes (no errors) */
static bool checker_passes(const char* source) {
    Arena arena = arena_create(1024 * 1024);
    ParseResult pr = parse(source, &arena);
    if (pr.had_error) {
        arena_destroy(&arena);
        return false;
    }
    CheckResult cr = check(pr.program, source, &arena);
    bool ok = !cr.had_error;
    arena_destroy(&arena);
    return ok;
}

void test_checker_sit_outside_loop(void) {
    /* sit outside a loop should produce checker error */
    TEST_ASSERT_TRUE(checker_has_error(
        "sit\n",
        "'sit' can only be used inside a loop"
    ));
}

void test_checker_stay_outside_loop(void) {
    /* stay outside a loop should produce checker error */
    TEST_ASSERT_TRUE(checker_has_error(
        "stay\n",
        "'stay' can only be used inside a loop"
    ));
}

void test_checker_sit_inside_loop_range(void) {
    /* sit inside a range loop should pass */
    TEST_ASSERT_TRUE(checker_passes(
        "loop i in 0..5:\n    sit\n"
    ));
}

void test_checker_stay_inside_loop_while(void) {
    /* stay inside a while loop should pass */
    TEST_ASSERT_TRUE(checker_passes(
        "loop while good:\n    stay\n"
    ));
}

void test_checker_sit_inside_nested_loop(void) {
    /* sit inside nested loop should pass */
    TEST_ASSERT_TRUE(checker_passes(
        "loop i in 0..5:\n    loop j in 0..3:\n        sit\n"
    ));
}

int main(void) {
    UNITY_BEGIN();

    /* Task 1: Literal compilation */
    RUN_TEST(test_compile_int_literal);
    RUN_TEST(test_compile_float_literal);
    RUN_TEST(test_compile_bool_good);
    RUN_TEST(test_compile_bool_bad);
    RUN_TEST(test_compile_string_literal);

    /* Task 1: Binary operators */
    RUN_TEST(test_compile_binary_add);
    RUN_TEST(test_compile_binary_subtract);
    RUN_TEST(test_compile_binary_multiply);
    RUN_TEST(test_compile_binary_divide);
    RUN_TEST(test_compile_binary_modulo);

    /* Task 1: Comparison operators */
    RUN_TEST(test_compile_less_than);
    RUN_TEST(test_compile_less_equal);
    RUN_TEST(test_compile_greater_than);
    RUN_TEST(test_compile_greater_equal);
    RUN_TEST(test_compile_equal_equal);
    RUN_TEST(test_compile_not_equal);

    /* Task 1: Unary operators */
    RUN_TEST(test_compile_unary_negate);
    RUN_TEST(test_compile_unary_not);

    /* Task 1: Short-circuit logical */
    RUN_TEST(test_compile_short_circuit_and);
    RUN_TEST(test_compile_short_circuit_or);

    /* Task 1: Grouping */
    RUN_TEST(test_compile_grouping);

    /* Task 1: Source locations */
    RUN_TEST(test_compile_source_locations);

    /* Task 1: Comment handling (PRIM-06) */
    RUN_TEST(test_compile_comment_ignored);

    /* Task 2: Variable declarations */
    RUN_TEST(test_compile_let_declaration);
    RUN_TEST(test_compile_variable_access);
    RUN_TEST(test_compile_mut_assignment);

    /* Task 2: bark() */
    RUN_TEST(test_compile_bark);
    RUN_TEST(test_compile_bark_no_extra_pop);

    /* Task 2: Expression statement pop */
    RUN_TEST(test_compile_expr_stmt_pops);

    /* Task 2: Multiple variables */
    RUN_TEST(test_compile_multiple_variables);

    /* Task 2: Comment + bark */
    RUN_TEST(test_compile_comment_before_bark);

    /* Phase 5 Task 1: ObjFunction infrastructure */
    RUN_TEST(test_compile_returns_obj_function);
    RUN_TEST(test_compile_obj_function_bytecode_intact);

    /* Phase 5 Task 1: Checker sit/stay validation */
    RUN_TEST(test_checker_sit_outside_loop);
    RUN_TEST(test_checker_stay_outside_loop);
    RUN_TEST(test_checker_sit_inside_loop_range);
    RUN_TEST(test_checker_stay_inside_loop_while);
    RUN_TEST(test_checker_sit_inside_nested_loop);

    return UNITY_END();
}
