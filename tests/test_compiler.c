#include "unity.h"
#include "compiler/compiler.h"
#include "compiler/opcode.h"
#include "compiler/chunk.h"
#include "vm/value.h"
#include "vm/object.h"
#include "parser/parser.h"
#include "checker/checker.h"
#include "common/arena.h"
#include <stdio.h>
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
    CompileResult result = compile(pr.program, source, false);
    arena_destroy(&arena);

    TestCompileResult tr;
    tr.had_error = result.had_error;
    tr.function = result.function;
    tr.chunk = result.function ? &result.function->chunk : NULL;
    return tr;
}

static void assert_folded_int(TestCompileResult* result, int64_t expected) {
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, result->chunk->code[0]);
    uint8_t index = result->chunk->code[1];
    Value value = ARRAY_GET(result->chunk->constants, Value, index);
    TEST_ASSERT_TRUE(IS_INT(value));
    TEST_ASSERT_EQUAL_INT64(expected, AS_INT(value));
    TEST_ASSERT_EQUAL_UINT8(OP_POP, result->chunk->code[2]);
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

void test_compile_bool_true(void) {
    TestCompileResult r = compile_source("true\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* true -> OP_TRUE */
    TEST_ASSERT_EQUAL_UINT8(OP_TRUE, r.chunk->code[0]);
}

void test_compile_bool_false(void) {
    TestCompileResult r = compile_source("false\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* false -> OP_FALSE */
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
    assert_folded_int(&r, 3);
}

void test_compile_binary_subtract(void) {
    TestCompileResult r = compile_source("5 - 3\n");
    TEST_ASSERT_FALSE(r.had_error);
    assert_folded_int(&r, 2);
}

void test_compile_binary_multiply(void) {
    TestCompileResult r = compile_source("2 * 3\n");
    TEST_ASSERT_FALSE(r.had_error);
    assert_folded_int(&r, 6);
}

void test_compile_binary_divide(void) {
    TestCompileResult r = compile_source("10 / 2\n");
    TEST_ASSERT_FALSE(r.had_error);
    assert_folded_int(&r, 5);
}

void test_compile_binary_modulo(void) {
    TestCompileResult r = compile_source("10 % 3\n");
    TEST_ASSERT_FALSE(r.had_error);
    assert_folded_int(&r, 1);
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
    assert_folded_int(&r, -5);
}

void test_compile_unary_not(void) {
    TestCompileResult r = compile_source("not true\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* Expect: OP_TRUE, OP_NOT, OP_POP, OP_RETURN */
    TEST_ASSERT_EQUAL_UINT8(OP_TRUE, r.chunk->code[0]);
    TEST_ASSERT_EQUAL_UINT8(OP_NOT, r.chunk->code[1]);
}

/* ========== Task 1: Short-circuit logical tests ========== */

void test_compile_short_circuit_and(void) {
    TestCompileResult r = compile_source("true and false\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* true and false:
     * 0: OP_TRUE          (compile 'true')
     * 1: OP_JUMP_IF_FALSE (jump to end if falsey)
     * 2: hi byte
     * 3: lo byte
     * 4: OP_POP           (pop 'true' since we're evaluating 'false')
     * 5: OP_FALSE          (compile 'false')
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
    TestCompileResult r = compile_source("true or false\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* true or false:
     * 0: OP_TRUE              (compile 'true')
     * 1: OP_JUMP_IF_FALSE     (if false, skip to else)
     * 2: hi
     * 3: lo
     * 4: OP_JUMP              (if true, skip to end)
     * 5: hi
     * 6: lo
     * 7: OP_POP               (else: pop 'true')
     * 8: OP_FALSE             (compile 'false')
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
    assert_folded_int(&r, 3);
}

void test_compile_nested_arithmetic_is_folded(void) {
    TestCompileResult r = compile_source("2 + 3 * 4\n");
    TEST_ASSERT_FALSE(r.had_error);
    assert_folded_int(&r, 14);
}

void test_compile_power_is_folded(void) {
    TestCompileResult r = compile_source("2 ** 8\n");
    TEST_ASSERT_FALSE(r.had_error);
    assert_folded_int(&r, 256);
}

void test_compile_invalid_constant_operation_stays_runtime(void) {
    TestCompileResult r = compile_source("1 / 0\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[0]);
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[2]);
    TEST_ASSERT_EQUAL_UINT8(OP_DIVIDE, r.chunk->code[4]);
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
    /* Next should be OP_FALSE + OP_RETURN (end of program with void sentinel) */
    TEST_ASSERT_EQUAL_UINT8(OP_FALSE, r.chunk->code[2]);
    TEST_ASSERT_EQUAL_UINT8(OP_RETURN, r.chunk->code[3]);
}

void test_compile_variable_access(void) {
    TestCompileResult r = compile_source("let x: int = 42\nx\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* OP_CONSTANT(42) at [0,1] -- declare x (slot 0)
     * OP_GET_LOCAL(0) at [2,3] -- access x
     * OP_POP at [4] -- expression statement pop
     * OP_FALSE at [5] -- void sentinel
     * OP_RETURN at [6]
     */
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[0]);
    TEST_ASSERT_EQUAL_UINT8(OP_GET_LOCAL, r.chunk->code[2]);
    TEST_ASSERT_EQUAL_UINT8(0, r.chunk->code[3]);  /* slot 0 */
    TEST_ASSERT_EQUAL_UINT8(OP_POP, r.chunk->code[4]);
    TEST_ASSERT_EQUAL_UINT8(OP_FALSE, r.chunk->code[5]);
    TEST_ASSERT_EQUAL_UINT8(OP_RETURN, r.chunk->code[6]);
}

void test_compile_mut_assignment(void) {
    TestCompileResult r = compile_source("mut x: int = 1\nx = 2\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* OP_CONSTANT(1) at [0,1] -- declare mut x (slot 0)
     * OP_CONSTANT(2) at [2,3] -- push new value
     * OP_SET_LOCAL(0) at [4,5] -- assign to x (leaves value on stack)
     * OP_POP at [6] -- assignment is a statement, pop the result
     * OP_FALSE at [7] -- void sentinel
     * OP_RETURN at [8]
     */
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[0]);
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[2]);
    TEST_ASSERT_EQUAL_UINT8(OP_SET_LOCAL, r.chunk->code[4]);
    TEST_ASSERT_EQUAL_UINT8(0, r.chunk->code[5]);  /* slot 0 */
    TEST_ASSERT_EQUAL_UINT8(OP_POP, r.chunk->code[6]);
    TEST_ASSERT_EQUAL_UINT8(OP_FALSE, r.chunk->code[7]);
    TEST_ASSERT_EQUAL_UINT8(OP_RETURN, r.chunk->code[8]);
}

/* ========== Task 2: bark() tests ========== */

void test_compile_bark(void) {
    TestCompileResult r = compile_source("bark(42)\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* OP_CONSTANT(42) at [0,1], OP_BARK at [2], OP_FALSE at [3], OP_RETURN at [4] */
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[0]);
    TEST_ASSERT_EQUAL_UINT8(OP_BARK, r.chunk->code[2]);
    TEST_ASSERT_EQUAL_UINT8(OP_FALSE, r.chunk->code[3]);
    TEST_ASSERT_EQUAL_UINT8(OP_RETURN, r.chunk->code[4]);
}

void test_compile_bark_no_extra_pop(void) {
    TestCompileResult r = compile_source("bark(1)\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* bark should NOT emit OP_POP after OP_BARK */
    /* OP_CONSTANT(1) at [0,1], OP_BARK at [2], OP_FALSE at [3], OP_RETURN at [4] */
    TEST_ASSERT_EQUAL_UINT8(OP_BARK, r.chunk->code[2]);
    /* No OP_POP between OP_BARK and OP_FALSE+OP_RETURN */
    TEST_ASSERT_EQUAL_UINT8(OP_FALSE, r.chunk->code[3]);
    TEST_ASSERT_EQUAL_UINT8(OP_RETURN, r.chunk->code[4]);
}

/* ========== Task 2: Expression statement pop tests ========== */

void test_compile_expr_stmt_pops(void) {
    TestCompileResult r = compile_source("1 + 2\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* Folded OP_CONSTANT, OP_POP, OP_FALSE, OP_RETURN. */
    assert_folded_int(&r, 3);
    TEST_ASSERT_EQUAL_UINT8(OP_FALSE, r.chunk->code[3]);
    TEST_ASSERT_EQUAL_UINT8(OP_RETURN, r.chunk->code[4]);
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

    /* OP_CONSTANT(10) at [0,1], OP_GET_LOCAL(0) at [2,3], OP_BARK at [4], OP_FALSE at [5], OP_RETURN at [6] */
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[0]);
    TEST_ASSERT_EQUAL_UINT8(OP_GET_LOCAL, r.chunk->code[2]);
    TEST_ASSERT_EQUAL_UINT8(0, r.chunk->code[3]);
    TEST_ASSERT_EQUAL_UINT8(OP_BARK, r.chunk->code[4]);
    TEST_ASSERT_EQUAL_UINT8(OP_FALSE, r.chunk->code[5]);
    TEST_ASSERT_EQUAL_UINT8(OP_RETURN, r.chunk->code[6]);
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
        "loop while true:\n    stay\n"
    ));
}

void test_checker_sit_inside_nested_loop(void) {
    /* sit inside nested loop should pass */
    TEST_ASSERT_TRUE(checker_passes(
        "loop i in 0..5:\n    loop j in 0..3:\n        sit\n"
    ));
}

/* ========== Phase 5 Task 2: Conditional compilation tests ========== */

void test_compile_sniff_true_branch(void) {
    /* sniff true:
     *     bark(1)
     */
    TestCompileResult r = compile_source("sniff true:\n    bark(1)\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* Expected bytecode:
     * 0: OP_TRUE           (condition: true)
     * 1: OP_JUMP_IF_FALSE  (skip then-block if false)
     * 2: hi
     * 3: lo
     * 4: OP_POP            (pop condition, true path)
     * 5: OP_CONSTANT       (1)
     * 6: idx
     * 7: OP_BARK
     * 8: OP_JUMP           (jump to end)
     * 9: hi
     * 10: lo
     * 11: OP_POP           (pop condition, false path)
     * 12: OP_FALSE          (void sentinel)
     * 13: OP_RETURN
     */
    TEST_ASSERT_EQUAL_UINT8(OP_TRUE, r.chunk->code[0]);
    TEST_ASSERT_EQUAL_UINT8(OP_JUMP_IF_FALSE, r.chunk->code[1]);
    TEST_ASSERT_EQUAL_UINT8(OP_POP, r.chunk->code[4]);
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[5]);
    TEST_ASSERT_EQUAL_UINT8(OP_BARK, r.chunk->code[7]);
    TEST_ASSERT_EQUAL_UINT8(OP_JUMP, r.chunk->code[8]);
    TEST_ASSERT_EQUAL_UINT8(OP_POP, r.chunk->code[11]);
    TEST_ASSERT_EQUAL_UINT8(OP_FALSE, r.chunk->code[12]);
    TEST_ASSERT_EQUAL_UINT8(OP_RETURN, r.chunk->code[13]);
}

void test_compile_sniff_else(void) {
    /* sniff false:
     *     bark(1)
     * else:
     *     bark(2)
     */
    TestCompileResult r = compile_source("sniff false:\n    bark(1)\nelse:\n    bark(2)\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* Verify key opcodes: condition, jump-if-false, then-body, jump-to-end, pop, else-body */
    TEST_ASSERT_EQUAL_UINT8(OP_FALSE, r.chunk->code[0]);        /* condition: false */
    TEST_ASSERT_EQUAL_UINT8(OP_JUMP_IF_FALSE, r.chunk->code[1]);
    TEST_ASSERT_EQUAL_UINT8(OP_POP, r.chunk->code[4]);          /* pop condition (true) */

    /* Find the OP_JUMP (end-of-then) */
    int end_jump_offset = -1;
    for (int i = 5; i < r.chunk->count; i++) {
        if (r.chunk->code[i] == OP_JUMP) {
            end_jump_offset = i;
            break;
        }
    }
    TEST_ASSERT_NOT_EQUAL(-1, end_jump_offset);

    /* After the end-jump there should be OP_POP (false path) then else body */
    int false_pop = end_jump_offset + 3;
    TEST_ASSERT_EQUAL_UINT8(OP_POP, r.chunk->code[false_pop]);
}

void test_compile_sniff_esniff_else(void) {
    /* sniff false:
     *     bark(1)
     * esniff false:
     *     bark(2)
     * else:
     *     bark(3)
     */
    TestCompileResult r = compile_source(
        "sniff false:\n    bark(1)\nesniff false:\n    bark(2)\nelse:\n    bark(3)\n"
    );
    TEST_ASSERT_FALSE(r.had_error);

    /* Verify the program compiles without error and has two JUMP_IF_FALSE instructions
     * (one for sniff, one for esniff) */
    int jif_count = 0;
    for (int i = 0; i < r.chunk->count; i++) {
        if (r.chunk->code[i] == OP_JUMP_IF_FALSE) {
            jif_count++;
            i += 2;  /* skip the two offset bytes */
        }
    }
    TEST_ASSERT_EQUAL_INT(2, jif_count);
}

void test_compile_sniff_without_else(void) {
    /* Standalone sniff (no else) should be valid */
    TestCompileResult r = compile_source("sniff true:\n    bark(1)\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* Should have JUMP_IF_FALSE and end with OP_FALSE + OP_RETURN */
    TEST_ASSERT_EQUAL_UINT8(OP_JUMP_IF_FALSE, r.chunk->code[1]);
    TEST_ASSERT_EQUAL_UINT8(OP_RETURN, r.chunk->code[r.chunk->count - 1]);
    TEST_ASSERT_EQUAL_UINT8(OP_FALSE, r.chunk->code[r.chunk->count - 2]);
}

/* ========== Phase 5 Task 2: Loop range compilation tests ========== */

void test_compile_loop_range(void) {
    /* loop i in 0..3:
     *     bark(i)
     */
    TestCompileResult r = compile_source("loop i in 0..3:\n    bark(i)\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* The bytecode should contain:
     * - OP_CONSTANT for start (0) and end (3)
     * - OP_GET_LOCAL, OP_GET_LOCAL, OP_LESS (loop condition)
     * - OP_JUMP_IF_FALSE (exit)
     * - OP_POP (condition true path)
     * - body: OP_GET_LOCAL, OP_BARK
     * - increment: OP_GET_LOCAL, OP_CONSTANT(1), OP_ADD, OP_SET_LOCAL, OP_POP
     * - OP_LOOP (back to condition)
     * - OP_POP (condition false path)
     * - scope cleanup pops for i and $end
     */

    /* Verify key instruction patterns exist (specialized OP_FOR_INT opcodes) */
    bool has_for_init = false;
    bool has_for_step = false;
    for (int i = 0; i < r.chunk->count; i++) {
        if (r.chunk->code[i] == OP_FOR_INT_INIT) has_for_init = true;
        if (r.chunk->code[i] == OP_FOR_INT_STEP) has_for_step = true;
    }
    TEST_ASSERT_TRUE(has_for_init);
    TEST_ASSERT_TRUE(has_for_step);
}

/* ========== Phase 5 Task 2: Loop while compilation tests ========== */

void test_compile_loop_while(void) {
    /* mut x: int = 0
     * loop while x < 3:
     *     x = x + 1
     */
    TestCompileResult r = compile_source(
        "mut x: int = 0\nloop while x < 3:\n    x = x + 1\n"
    );
    TEST_ASSERT_FALSE(r.had_error);

    /* Should have: condition, JUMP_IF_FALSE, POP, body, LOOP, POP */
    bool has_loop = false;
    bool has_jif = false;
    for (int i = 0; i < r.chunk->count; i++) {
        if (r.chunk->code[i] == OP_LOOP) has_loop = true;
        if (r.chunk->code[i] == OP_JUMP_IF_FALSE) has_jif = true;
    }
    TEST_ASSERT_TRUE(has_loop);
    TEST_ASSERT_TRUE(has_jif);
}

/* ========== Phase 5 Task 2: Break (sit) compilation tests ========== */

void test_compile_break_in_while(void) {
    /* loop while true:
     *     sit
     */
    TestCompileResult r = compile_source("loop while true:\n    sit\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* sit emits OP_JUMP (forward) that gets patched past the loop */
    bool has_jump_forward = false;
    for (int i = 0; i < r.chunk->count; i++) {
        if (r.chunk->code[i] == OP_JUMP) {
            has_jump_forward = true;
            break;
        }
    }
    TEST_ASSERT_TRUE(has_jump_forward);
}

/* ========== Phase 5 Task 2: Continue (stay) compilation tests ========== */

void test_compile_continue_in_while(void) {
    /* mut x: int = 0
     * loop while x < 3:
     *     x = x + 1
     *     stay
     */
    TestCompileResult r = compile_source(
        "mut x: int = 0\nloop while x < 3:\n    x = x + 1\n    stay\n"
    );
    TEST_ASSERT_FALSE(r.had_error);

    /* stay in while loop emits OP_LOOP (backward jump to condition) */
    /* Count OP_LOOP instructions - should be at least 2 (one for stay, one for end-of-loop) */
    int loop_count = 0;
    for (int i = 0; i < r.chunk->count; i++) {
        if (r.chunk->code[i] == OP_LOOP) {
            loop_count++;
            i += 2;  /* skip offset bytes */
        }
    }
    TEST_ASSERT_GREATER_OR_EQUAL(2, loop_count);
}

void test_compile_continue_in_range(void) {
    /* loop i in 0..5:
     *     stay
     */
    TestCompileResult r = compile_source("loop i in 0..5:\n    stay\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* stay in range loop emits OP_JUMP (forward to OP_FOR_INT_STEP, patched) */
    /* Should have both OP_JUMP (for stay) and OP_FOR_INT_STEP (for backward) */
    bool has_jump = false;
    bool has_for_step = false;
    for (int i = 0; i < r.chunk->count; i++) {
        if (r.chunk->code[i] == OP_JUMP) has_jump = true;
        if (r.chunk->code[i] == OP_FOR_INT_STEP) has_for_step = true;
    }
    TEST_ASSERT_TRUE(has_jump);
    TEST_ASSERT_TRUE(has_for_step);
}

/* ========== Phase 5 Task 2: Return (fetch) compilation tests ========== */

void test_compile_fetch_with_value(void) {
    /* fn add(a: int, b: int): int:
     *     fetch a + b
     */
    TestCompileResult r = compile_source(
        "fn add(a: int, b: int): int:\n    fetch a + b\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
    /* The function definition is skipped at top level (Plan 02 will compile it) */
    /* But the program should still compile without error */
}

void test_compile_fetch_void(void) {
    /* fn greet():
     *     bark(1)
     *     fetch
     */
    TestCompileResult r = compile_source(
        "fn greet():\n    bark(1)\n    fetch\n"
    );
    TEST_ASSERT_FALSE(r.had_error);
}

/* ========== Phase 5 Plan 02 Task 1: Function definition compilation ========== */

void test_compile_fn_def_creates_obj_function(void) {
    /* Simple void function definition */
    TestCompileResult r = compile_source("fn greet():\n    bark(1)\n");
    TEST_ASSERT_FALSE(r.had_error);
    TEST_ASSERT_NOT_NULL(r.function);

    /* The script chunk should contain OP_CLOSURE (the function) + local declaration */
    TEST_ASSERT_EQUAL_UINT8(OP_CLOSURE, r.chunk->code[0]);
    uint8_t idx = r.chunk->code[1];
    Value fn_val = ARRAY_GET(r.chunk->constants, Value, idx);
    TEST_ASSERT_TRUE(IS_FUNCTION(fn_val));

    ObjFunction* fn = AS_FUNCTION(fn_val);
    TEST_ASSERT_EQUAL_INT(0, fn->arity);
    TEST_ASSERT_NOT_NULL(fn->name);
    TEST_ASSERT_EQUAL_STRING("greet", fn->name->chars);
}

void test_compile_fn_def_with_params(void) {
    /* Function with parameters */
    TestCompileResult r = compile_source("fn add(a: int, b: int): int:\n    fetch a + b\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* Find the ObjFunction in the script's constants */
    TEST_ASSERT_EQUAL_UINT8(OP_CLOSURE, r.chunk->code[0]);
    uint8_t idx = r.chunk->code[1];
    Value fn_val = ARRAY_GET(r.chunk->constants, Value, idx);
    TEST_ASSERT_TRUE(IS_FUNCTION(fn_val));

    ObjFunction* fn = AS_FUNCTION(fn_val);
    TEST_ASSERT_EQUAL_INT(2, fn->arity);
    TEST_ASSERT_EQUAL_STRING("add", fn->name->chars);

    /* Check function body: params start at slot 1 (slot 0 = fn itself)
     * Body should contain: OP_GET_LOCAL(1) [a], OP_GET_LOCAL(2) [b], OP_ADD, OP_RETURN */
    Chunk* fn_chunk = &fn->chunk;
    TEST_ASSERT_EQUAL_UINT8(OP_GET_LOCAL, fn_chunk->code[0]);
    TEST_ASSERT_EQUAL_UINT8(1, fn_chunk->code[1]);  /* a is slot 1 */
    TEST_ASSERT_EQUAL_UINT8(OP_GET_LOCAL, fn_chunk->code[2]);
    TEST_ASSERT_EQUAL_UINT8(2, fn_chunk->code[3]);  /* b is slot 2 */
    TEST_ASSERT_EQUAL_UINT8(OP_ADD, fn_chunk->code[4]);
    TEST_ASSERT_EQUAL_UINT8(OP_RETURN, fn_chunk->code[5]);
}

void test_compile_fn_call_general(void) {
    /* Function call emits: resolve callee (OP_GET_LOCAL), push args, OP_CALL */
    TestCompileResult r = compile_source(
        "fn add(a: int, b: int): int:\n    fetch a + b\nbark(add(3, 4))\n"
    );
    TEST_ASSERT_FALSE(r.had_error);

    /* Find OP_CALL in the script chunk */
    bool has_call = false;
    for (int i = 0; i < r.chunk->count; i++) {
        if (r.chunk->code[i] == OP_CALL) {
            TEST_ASSERT_EQUAL_UINT8(2, r.chunk->code[i + 1]);  /* arg_count = 2 */
            has_call = true;
            break;
        }
    }
    TEST_ASSERT_TRUE(has_call);
}

void test_compile_fn_void_implicit_return(void) {
    /* Void function should end with OP_FALSE + OP_RETURN */
    TestCompileResult r = compile_source("fn greet():\n    bark(1)\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* Get the function's chunk */
    uint8_t idx = r.chunk->code[1];
    Value fn_val = ARRAY_GET(r.chunk->constants, Value, idx);
    ObjFunction* fn = AS_FUNCTION(fn_val);
    Chunk* fn_chunk = &fn->chunk;

    /* Last two bytes should be OP_FALSE + OP_RETURN */
    int count = fn_chunk->count;
    TEST_ASSERT_EQUAL_UINT8(OP_FALSE, fn_chunk->code[count - 2]);
    TEST_ASSERT_EQUAL_UINT8(OP_RETURN, fn_chunk->code[count - 1]);
}

void test_compile_fn_explicit_return(void) {
    /* Function with explicit return */
    TestCompileResult r = compile_source("fn id(x: int): int:\n    fetch x\n");
    TEST_ASSERT_FALSE(r.had_error);

    uint8_t idx = r.chunk->code[1];
    Value fn_val = ARRAY_GET(r.chunk->constants, Value, idx);
    ObjFunction* fn = AS_FUNCTION(fn_val);
    Chunk* fn_chunk = &fn->chunk;

    /* Should contain OP_GET_LOCAL(1) [x], OP_RETURN somewhere in the body */
    TEST_ASSERT_EQUAL_UINT8(OP_GET_LOCAL, fn_chunk->code[0]);
    TEST_ASSERT_EQUAL_UINT8(1, fn_chunk->code[1]);  /* x is slot 1 */
    TEST_ASSERT_EQUAL_UINT8(OP_RETURN, fn_chunk->code[2]);
}

void test_compile_bark_still_uses_op_bark(void) {
    /* bark() should still emit OP_BARK, not OP_CALL */
    TestCompileResult r = compile_source("bark(42)\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* No OP_CALL should appear */
    bool has_call = false;
    for (int i = 0; i < r.chunk->count; i++) {
        if (r.chunk->code[i] == OP_CALL) {
            has_call = true;
            break;
        }
    }
    TEST_ASSERT_FALSE(has_call);
    TEST_ASSERT_EQUAL_UINT8(OP_BARK, r.chunk->code[2]);
}

/* ========== Phase 5 Task 2: Nested loops with break ========== */

void test_compile_nested_loop_break(void) {
    /* Nested loops: break in inner loop should not affect outer */
    TestCompileResult r = compile_source(
        "loop i in 0..5:\n    loop j in 0..3:\n        sit\n"
    );
    TEST_ASSERT_FALSE(r.had_error);

    /* Should compile without error and have multiple OP_FOR_INT_STEP instructions */
    int step_count = 0;
    for (int i = 0; i < r.chunk->count; i++) {
        if (r.chunk->code[i] == OP_FOR_INT_STEP) {
            step_count++;
            i += 3; /* skip operands: var_slot, hi, lo */
        }
    }
    /* Two nested range loops = two OP_FOR_INT_STEP instructions */
    TEST_ASSERT_EQUAL_INT(2, step_count);
}

void test_compile_more_than_32_unlabeled_loops(void) {
    char source[8192];
    size_t used = 0;
    for (int depth = 0; depth < 33; depth++) {
        int written = snprintf(source + used, sizeof(source) - used,
                               "%*sloop while false:\n", depth * 4, "");
        TEST_ASSERT_GREATER_THAN(0, written);
        used += (size_t)written;
        TEST_ASSERT_LESS_THAN(sizeof(source), used);
    }
    int written = snprintf(source + used, sizeof(source) - used,
                           "%*sbark(1)\n", 33 * 4, "");
    TEST_ASSERT_GREATER_THAN(0, written);

    TestCompileResult r = compile_source(source);
    TEST_ASSERT_FALSE(r.had_error);
}

/* ========== Phase 6 Plan 01: F-string compilation tests ========== */

void test_compile_fstring_simple(void) {
    /* f"hello {name}" with name as a string variable */
    TestCompileResult r = compile_source(
        "let name: str = \"world\"\nbark(f\"hello {name}\")\n"
    );
    TEST_ASSERT_FALSE(r.had_error);

    /* The fstring should produce:
     * constant "hello " + OP_GET_LOCAL(name) + OP_TO_STRING + OP_ADD
     */
    bool has_to_string = false;
    for (int i = 0; i < r.chunk->count; i++) {
        if (r.chunk->code[i] == OP_TO_STRING) {
            has_to_string = true;
            break;
        }
    }
    TEST_ASSERT_TRUE(has_to_string);
}

void test_compile_fstring_expression(void) {
    /* f"{x + 1}" where x is an int */
    TestCompileResult r = compile_source(
        "let x: int = 41\nbark(f\"{x + 1}\")\n"
    );
    TEST_ASSERT_FALSE(r.had_error);

    /* Should have OP_ADD (for x+1), then OP_TO_STRING */
    bool has_add = false;
    bool has_to_string = false;
    for (int i = 0; i < r.chunk->count; i++) {
        if (r.chunk->code[i] == OP_ADD) has_add = true;
        if (r.chunk->code[i] == OP_TO_STRING) has_to_string = true;
    }
    TEST_ASSERT_TRUE(has_add);
    TEST_ASSERT_TRUE(has_to_string);
}

void test_compile_fstring_empty(void) {
    /* f"" -> should produce empty string constant */
    TestCompileResult r = compile_source("bark(f\"\")\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* Should produce a constant "" followed by OP_BARK */
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, r.chunk->code[0]);
    uint8_t idx = r.chunk->code[1];
    Value v = ARRAY_GET(r.chunk->constants, Value, idx);
    TEST_ASSERT_TRUE(IS_STRING(v));
    TEST_ASSERT_EQUAL_STRING("", AS_CSTRING(v));
}

void test_compile_method_call(void) {
    /* Method names are dispatched with their runtime receiver type. */
    TestCompileResult r = compile_source(
        "let name: str = \"hello\"\nname.length()\n"
    );
    TEST_ASSERT_FALSE(r.had_error);

    bool has_invoke = false;
    for (int i = 0; i < r.chunk->count; i++) {
        if (r.chunk->code[i] == OP_INVOKE) {
            TEST_ASSERT_EQUAL_UINT8(0, r.chunk->code[i + 2]);
            has_invoke = true;
            break;
        }
    }
    TEST_ASSERT_TRUE(has_invoke);
}

void test_compile_method_call_with_arg(void) {
    /* name.contains("dog") -> OP_GET_LOCAL + constant "dog" + OP_INVOKE(contains, 1) */
    TestCompileResult r = compile_source(
        "let name: str = \"hotdog\"\nname.contains(\"dog\")\n"
    );
    TEST_ASSERT_FALSE(r.had_error);

    bool has_invoke = false;
    for (int i = 0; i < r.chunk->count; i++) {
        if (r.chunk->code[i] == OP_INVOKE) {
            has_invoke = true;
            /* arg_count should be 1 */
            uint8_t arg_count = r.chunk->code[i + 2];
            TEST_ASSERT_EQUAL_UINT8(1, arg_count);
            break;
        }
    }
    TEST_ASSERT_TRUE(has_invoke);
}

void test_compile_string_index(void) {
    /* name[0] -> OP_GET_LOCAL + OP_CONSTANT(0) + OP_INDEX_GET */
    TestCompileResult r = compile_source(
        "let name: str = \"hello\"\nname[0]\n"
    );
    TEST_ASSERT_FALSE(r.had_error);

    bool has_index_get = false;
    for (int i = 0; i < r.chunk->count; i++) {
        if (r.chunk->code[i] == OP_INDEX_GET) {
            has_index_get = true;
            break;
        }
    }
    TEST_ASSERT_TRUE(has_index_get);
}

/* ========== Phase 6 Plan 01: Checker method/index validation ========== */

void test_checker_string_method_length(void) {
    TEST_ASSERT_TRUE(checker_passes(
        "let s: str = \"hello\"\nbark(s.length())\n"
    ));
}

void test_checker_string_method_contains(void) {
    TEST_ASSERT_TRUE(checker_passes(
        "let s: str = \"hello\"\nbark(s.contains(\"ell\"))\n"
    ));
}

void test_checker_string_method_slice(void) {
    TEST_ASSERT_TRUE(checker_passes(
        "let s: str = \"hello\"\nbark(s.slice(0, 3))\n"
    ));
}

void test_checker_string_method_unknown(void) {
    TEST_ASSERT_TRUE(checker_has_error(
        "let s: str = \"hello\"\ns.foo()\n",
        "string has no method 'foo'"
    ));
}

void test_checker_string_index_valid(void) {
    TEST_ASSERT_TRUE(checker_passes(
        "let s: str = \"hello\"\nbark(s[0])\n"
    ));
}

void test_checker_string_index_wrong_type(void) {
    TEST_ASSERT_TRUE(checker_has_error(
        "let s: str = \"hello\"\ns[\"a\"]\n",
        "string index must be int"
    ));
}

/* ========== Phase 6 Plan 02: Array compilation tests ========== */

void test_compile_array_literal(void) {
    /* [1, 2, 3] -> 3 constants + OP_ARRAY_NEW(3) */
    TestCompileResult r = compile_source("let nums: [int] = [1, 2, 3]\n");
    TEST_ASSERT_FALSE(r.had_error);

    /* Should contain OP_ARRAY_NEW */
    bool has_array_new = false;
    for (int i = 0; i < r.chunk->count; i++) {
        if (r.chunk->code[i] == OP_ARRAY_NEW) {
            TEST_ASSERT_EQUAL_UINT8(3, r.chunk->code[i + 1]);  /* count = 3 */
            TEST_ASSERT_EQUAL_UINT8(ELEM_INT, r.chunk->code[i + 2]);
            has_array_new = true;
            break;
        }
    }
    TEST_ASSERT_TRUE(has_array_new);
}

void test_compile_array_index(void) {
    /* nums[0] -> OP_GET_LOCAL + constant 0 + OP_INDEX_GET */
    TestCompileResult r = compile_source("let nums: [int] = [1, 2, 3]\nnums[0]\n");
    TEST_ASSERT_FALSE(r.had_error);

    bool has_index_get = false;
    for (int i = 0; i < r.chunk->count; i++) {
        if (r.chunk->code[i] == OP_INDEX_GET) {
            has_index_get = true;
            break;
        }
    }
    TEST_ASSERT_TRUE(has_index_get);
}

void test_compile_array_method(void) {
    /* nums.push(3) uses normal receiver-aware method dispatch. */
    TestCompileResult r = compile_source("mut nums: [int] = [1, 2]\nnums.push(3)\n");
    TEST_ASSERT_FALSE(r.had_error);

    bool has_invoke = false;
    for (int i = 0; i < r.chunk->count; i++) {
        if (r.chunk->code[i] == OP_INVOKE) {
            TEST_ASSERT_EQUAL_UINT8(1, r.chunk->code[i + 2]);
            has_invoke = true;
            break;
        }
    }
    TEST_ASSERT_TRUE(has_invoke);
}

/* ========== Phase 6 Plan 02: Array checker validation tests ========== */

void test_checker_array_type_mismatch(void) {
    /* Mixed types in array literal should fail */
    TEST_ASSERT_TRUE(checker_has_error(
        "let nums: [int] = [1, \"hello\"]\n",
        "array elements must all be the same type"
    ));
}

void test_checker_array_method_push_valid(void) {
    TEST_ASSERT_TRUE(checker_passes(
        "mut nums: [int] = [1, 2]\nnums.push(3)\n"
    ));
}

void test_checker_array_method_length_valid(void) {
    TEST_ASSERT_TRUE(checker_passes(
        "let nums: [int] = [1, 2, 3]\nbark(nums.length())\n"
    ));
}

void test_checker_array_index_valid(void) {
    TEST_ASSERT_TRUE(checker_passes(
        "let nums: [int] = [1, 2, 3]\nbark(nums[0])\n"
    ));
}

void test_checker_empty_array_with_annotation(void) {
    TEST_ASSERT_TRUE(checker_passes(
        "let nums: [int] = []\n"
    ));
}

/* ========== Phase 6 Plan 04: Breed compilation tests ========== */

void test_compile_breed_def(void) {
    const char* src =
        "breed Dog:\n"
        "    name: str\n"
        "    age: int\n"
        "    trick greet(): str:\n"
        "        fetch \"woof\"\n";
    TestCompileResult r = compile_source(src);
    TEST_ASSERT_FALSE(r.had_error);

    /* Look for OP_CLASS in the bytecode */
    bool found_class = false;
    bool found_method = false;
    for (int i = 0; i < r.chunk->count; i++) {
        if (r.chunk->code[i] == OP_CLASS) found_class = true;
        if (r.chunk->code[i] == OP_METHOD) found_method = true;
    }
    TEST_ASSERT_TRUE_MESSAGE(found_class, "Expected OP_CLASS in bytecode");
    TEST_ASSERT_TRUE_MESSAGE(found_method, "Expected OP_METHOD in bytecode");
}

void test_compile_breed_construction(void) {
    const char* src =
        "breed Dog:\n"
        "    name: str\n"
        "    age: int\n"
        "let d: Dog = Dog(name: \"Rex\", age: 3)\n";
    TestCompileResult r = compile_source(src);
    TEST_ASSERT_FALSE(r.had_error);

    /* Look for OP_CALL in the bytecode (breed construction uses OP_CALL) */
    bool found_call = false;
    for (int i = 0; i < r.chunk->count; i++) {
        if (r.chunk->code[i] == OP_CALL) {
            found_call = true;
            /* Arg count should be 2 (name + age) */
            TEST_ASSERT_EQUAL_UINT8(2, r.chunk->code[i + 1]);
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(found_call, "Expected OP_CALL for breed construction");
}

void test_compile_property_access(void) {
    const char* src =
        "breed Dog:\n"
        "    name: str\n"
        "    age: int\n"
        "let d: Dog = Dog(name: \"Rex\", age: 3)\n"
        "bark(d.name)\n";
    TestCompileResult r = compile_source(src);
    TEST_ASSERT_FALSE(r.had_error);

    /* Look for OP_GET_PROPERTY in the bytecode */
    bool found_get_prop = false;
    for (int i = 0; i < r.chunk->count; i++) {
        if (r.chunk->code[i] == OP_GET_PROPERTY) {
            found_get_prop = true;
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(found_get_prop, "Expected OP_GET_PROPERTY in bytecode");
}

int main(void) {
    UNITY_BEGIN();

    /* Task 1: Literal compilation */
    RUN_TEST(test_compile_int_literal);
    RUN_TEST(test_compile_float_literal);
    RUN_TEST(test_compile_bool_true);
    RUN_TEST(test_compile_bool_false);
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
    RUN_TEST(test_compile_nested_arithmetic_is_folded);
    RUN_TEST(test_compile_power_is_folded);
    RUN_TEST(test_compile_invalid_constant_operation_stays_runtime);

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

    /* Phase 5 Task 2: Conditional compilation */
    RUN_TEST(test_compile_sniff_true_branch);
    RUN_TEST(test_compile_sniff_else);
    RUN_TEST(test_compile_sniff_esniff_else);
    RUN_TEST(test_compile_sniff_without_else);

    /* Phase 5 Task 2: Loop range compilation */
    RUN_TEST(test_compile_loop_range);

    /* Phase 5 Task 2: Loop while compilation */
    RUN_TEST(test_compile_loop_while);

    /* Phase 5 Task 2: Break (sit) compilation */
    RUN_TEST(test_compile_break_in_while);

    /* Phase 5 Task 2: Continue (stay) compilation */
    RUN_TEST(test_compile_continue_in_while);
    RUN_TEST(test_compile_continue_in_range);

    /* Phase 5 Task 2: Return (fetch) compilation */
    RUN_TEST(test_compile_fetch_with_value);
    RUN_TEST(test_compile_fetch_void);

    /* Phase 5 Task 2: Nested loops */
    RUN_TEST(test_compile_nested_loop_break);
    RUN_TEST(test_compile_more_than_32_unlabeled_loops);

    /* Phase 5 Plan 02 Task 1: Function definition compilation */
    RUN_TEST(test_compile_fn_def_creates_obj_function);
    RUN_TEST(test_compile_fn_def_with_params);
    RUN_TEST(test_compile_fn_call_general);
    RUN_TEST(test_compile_fn_void_implicit_return);
    RUN_TEST(test_compile_fn_explicit_return);
    RUN_TEST(test_compile_bark_still_uses_op_bark);

    /* Phase 6 Plan 01: F-string compilation */
    RUN_TEST(test_compile_fstring_simple);
    RUN_TEST(test_compile_fstring_expression);
    RUN_TEST(test_compile_fstring_empty);

    /* Phase 6 Plan 01: Method call compilation */
    RUN_TEST(test_compile_method_call);
    RUN_TEST(test_compile_method_call_with_arg);

    /* Phase 6 Plan 01: String index compilation */
    RUN_TEST(test_compile_string_index);

    /* Phase 6 Plan 01: Checker method/index validation */
    RUN_TEST(test_checker_string_method_length);
    RUN_TEST(test_checker_string_method_contains);
    RUN_TEST(test_checker_string_method_slice);
    RUN_TEST(test_checker_string_method_unknown);
    RUN_TEST(test_checker_string_index_valid);
    RUN_TEST(test_checker_string_index_wrong_type);

    /* Phase 6 Plan 02: Array compilation */
    RUN_TEST(test_compile_array_literal);
    RUN_TEST(test_compile_array_index);
    RUN_TEST(test_compile_array_method);

    /* Phase 6 Plan 02: Array checker validation */
    RUN_TEST(test_checker_array_type_mismatch);
    RUN_TEST(test_checker_array_method_push_valid);
    RUN_TEST(test_checker_array_method_length_valid);
    RUN_TEST(test_checker_array_index_valid);
    RUN_TEST(test_checker_empty_array_with_annotation);

    /* Phase 6 Plan 04: Breed compilation */
    RUN_TEST(test_compile_breed_def);
    RUN_TEST(test_compile_breed_construction);
    RUN_TEST(test_compile_property_access);

    return UNITY_END();
}
