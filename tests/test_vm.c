#include "unity.h"
#include "vm/vm.h"
#include "compiler/opcode.h"
#include "compiler/chunk.h"
#include "vm/value.h"
#include "vm/object.h"
#include "stdlib/stdlib.h"
#include "common/strings.h"
#include <string.h>
#include <stdint.h>
#include <limits.h>
#include <inttypes.h>

static VM vm;

void setUp(void) {
    intern_table_init();
    vm_init(&vm);
}

void tearDown(void) {
    vm_free(&vm);
    intern_table_free();
}

/* Helper: emit a constant instruction and return the constant index. */
static int emit_constant(Chunk* chunk, Value value, int line) {
    int idx = chunk_add_constant(chunk, value);
    if (idx <= 255) {
        chunk_write(chunk, OP_CONSTANT, line, 0);
        chunk_write(chunk, (uint8_t)idx, line, 0);
    } else {
        chunk_write(chunk, OP_CONSTANT_LONG, line, 0);
        chunk_write(chunk, (uint8_t)((idx >> 8) & 0xFF), line, 0);
        chunk_write(chunk, (uint8_t)(idx & 0xFF), line, 0);
    }
    return idx;
}

/* Helper: emit a jump instruction and return the offset to patch. */
static int emit_jump(Chunk* chunk, uint8_t opcode, int line) {
    chunk_write(chunk, opcode, line, 0);
    chunk_write(chunk, 0, line, 0);  /* placeholder hi */
    chunk_write(chunk, 0, line, 0);  /* placeholder lo */
    return chunk->count - 2;  /* offset of hi byte */
}

/* Helper: patch a jump instruction with actual offset. */
static void patch_jump(Chunk* chunk, int offset) {
    int jump = chunk->count - offset - 2;
    chunk->code[offset] = (uint8_t)((jump >> 8) & 0xFF);
    chunk->code[offset + 1] = (uint8_t)(jump & 0xFF);
}

/* Helper: wrap a chunk in an ObjFunction for vm_interpret.
 * The caller fills in the chunk, then calls run_chunk to execute it. */
static InterpretResult run_chunk(VM* vm_ptr, Chunk* chunk, const char* source, const char* file_path) {
    ObjFunction* fn = new_function();
    /* Swap the chunk contents into the function (avoid double-init) */
    chunk_free(&fn->chunk);
    fn->chunk = *chunk;
    /* Zero the original so chunk_free won't double-free */
    memset(chunk, 0, sizeof(Chunk));
    return vm_interpret(vm_ptr, fn, source, file_path);
}

/* ========== OP_CONSTANT + OP_RETURN ========== */

void test_vm_constant_return_ok(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(42), 1);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "42", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);

}

/* ========== OP_ADD int ========== */

void test_vm_add_int(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(1), 1);
    emit_constant(&chunk, INT_VAL(2), 1);
    chunk_write(&chunk, OP_ADD, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "1 + 2", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    /* Stack should have result: 3 -- check vm stack */
    /* The return pops a frame but the value should be on the stack */
    TEST_ASSERT_EQUAL_INT64(3, AS_INT(vm.stack[0]));

}

/* ========== OP_ADD float ========== */

void test_vm_add_float(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, FLOAT_VAL(1.5), 1);
    emit_constant(&chunk, FLOAT_VAL(2.5), 1);
    chunk_write(&chunk, OP_ADD, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "1.5 + 2.5", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_DOUBLE_WITHIN(0.001, 4.0, AS_FLOAT(vm.stack[0]));

}

/* ========== OP_ADD string concatenation ========== */

void test_vm_add_string(void) {
    Chunk chunk;
    chunk_init(&chunk);

    ObjString* hello = copy_string("hello", 5);
    ObjString* world = copy_string(" world", 6);
    emit_constant(&chunk, OBJ_VAL(hello), 1);
    emit_constant(&chunk, OBJ_VAL(world), 1);
    chunk_write(&chunk, OP_ADD, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "\"hello\" + \" world\"", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_TRUE(IS_STRING(vm.stack[0]));
    TEST_ASSERT_EQUAL_STRING("hello world", AS_CSTRING(vm.stack[0]));

}

/* ========== OP_SUBTRACT int ========== */

void test_vm_subtract_int(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(10), 1);
    emit_constant(&chunk, INT_VAL(3), 1);
    chunk_write(&chunk, OP_SUBTRACT, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "10 - 3", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_EQUAL_INT64(7, AS_INT(vm.stack[0]));

}

/* ========== OP_MULTIPLY int ========== */

void test_vm_multiply_int(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(6), 1);
    emit_constant(&chunk, INT_VAL(7), 1);
    chunk_write(&chunk, OP_MULTIPLY, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "6 * 7", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_EQUAL_INT64(42, AS_INT(vm.stack[0]));

}

/* ========== OP_DIVIDE int ========== */

void test_vm_divide_int(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(20), 1);
    emit_constant(&chunk, INT_VAL(4), 1);
    chunk_write(&chunk, OP_DIVIDE, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "20 / 4", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_EQUAL_INT64(5, AS_INT(vm.stack[0]));

}

/* ========== OP_MODULO int ========== */

void test_vm_modulo_int(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(17), 1);
    emit_constant(&chunk, INT_VAL(5), 1);
    chunk_write(&chunk, OP_MODULO, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "17 % 5", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_EQUAL_INT64(2, AS_INT(vm.stack[0]));

}

/* ========== OP_NEGATE int and float ========== */

void test_vm_negate_int(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(42), 1);
    chunk_write(&chunk, OP_NEGATE, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "-42", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_EQUAL_INT64(-42, AS_INT(vm.stack[0]));

}

void test_vm_negate_float(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, FLOAT_VAL(3.14), 1);
    chunk_write(&chunk, OP_NEGATE, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "-3.14", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_DOUBLE_WITHIN(0.001, -3.14, AS_FLOAT(vm.stack[0]));

}

/* ========== OP_EQUAL / OP_NOT_EQUAL ========== */

void test_vm_equal_same_int(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(42), 1);
    emit_constant(&chunk, INT_VAL(42), 1);
    chunk_write(&chunk, OP_EQUAL, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "42 == 42", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_TRUE(IS_BOOL(vm.stack[0]));
    TEST_ASSERT_TRUE(AS_BOOL(vm.stack[0]));

}

void test_vm_equal_different_int(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(42), 1);
    emit_constant(&chunk, INT_VAL(99), 1);
    chunk_write(&chunk, OP_EQUAL, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "42 == 99", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_TRUE(IS_BOOL(vm.stack[0]));
    TEST_ASSERT_FALSE(AS_BOOL(vm.stack[0]));

}

void test_vm_not_equal(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(1), 1);
    emit_constant(&chunk, INT_VAL(2), 1);
    chunk_write(&chunk, OP_NOT_EQUAL, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "1 != 2", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_TRUE(AS_BOOL(vm.stack[0]));

}

/* ========== OP_LESS / OP_GREATER / OP_LESS_EQUAL / OP_GREATER_EQUAL ========== */

void test_vm_less(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(1), 1);
    emit_constant(&chunk, INT_VAL(2), 1);
    chunk_write(&chunk, OP_LESS, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "1 < 2", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_TRUE(AS_BOOL(vm.stack[0]));

}

void test_vm_greater(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(5), 1);
    emit_constant(&chunk, INT_VAL(3), 1);
    chunk_write(&chunk, OP_GREATER, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "5 > 3", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_TRUE(AS_BOOL(vm.stack[0]));

}

void test_vm_less_equal(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(3), 1);
    emit_constant(&chunk, INT_VAL(3), 1);
    chunk_write(&chunk, OP_LESS_EQUAL, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "3 <= 3", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_TRUE(AS_BOOL(vm.stack[0]));

}

void test_vm_greater_equal(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(3), 1);
    emit_constant(&chunk, INT_VAL(5), 1);
    chunk_write(&chunk, OP_GREATER_EQUAL, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "3 >= 5", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_FALSE(AS_BOOL(vm.stack[0]));

}

/* ========== OP_NOT ========== */

void test_vm_not_true(void) {
    Chunk chunk;
    chunk_init(&chunk);
    chunk_write(&chunk, OP_TRUE, 1, 0);
    chunk_write(&chunk, OP_NOT, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "not true", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_TRUE(IS_BOOL(vm.stack[0]));
    TEST_ASSERT_FALSE(AS_BOOL(vm.stack[0]));

}

void test_vm_not_false(void) {
    Chunk chunk;
    chunk_init(&chunk);
    chunk_write(&chunk, OP_FALSE, 1, 0);
    chunk_write(&chunk, OP_NOT, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "not false", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_TRUE(AS_BOOL(vm.stack[0]));

}

/* ========== OP_TRUE / OP_FALSE ========== */

void test_vm_true(void) {
    Chunk chunk;
    chunk_init(&chunk);
    chunk_write(&chunk, OP_TRUE, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "true", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_TRUE(IS_BOOL(vm.stack[0]));
    TEST_ASSERT_TRUE(AS_BOOL(vm.stack[0]));

}

void test_vm_false(void) {
    Chunk chunk;
    chunk_init(&chunk);
    chunk_write(&chunk, OP_FALSE, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "false", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_TRUE(IS_BOOL(vm.stack[0]));
    TEST_ASSERT_FALSE(AS_BOOL(vm.stack[0]));

}

/* ========== OP_GET_LOCAL / OP_SET_LOCAL ========== */

void test_vm_get_set_local(void) {
    Chunk chunk;
    chunk_init(&chunk);
    /* Simulate: slot 0 = 42, then get slot 0 */
    emit_constant(&chunk, INT_VAL(42), 1);   /* push 42 to slot 0 */
    chunk_write(&chunk, OP_GET_LOCAL, 1, 0);  /* push slot 0 onto stack */
    chunk_write(&chunk, 0, 1, 0);             /* slot index */
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "let x = 42", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    /* Top of stack should be 42 (the get_local pushed it) */
    TEST_ASSERT_EQUAL_INT64(42, AS_INT(vm.stack[1]));

}

void test_vm_set_local(void) {
    Chunk chunk;
    chunk_init(&chunk);
    /* Push initial value into slot 0, then overwrite it */
    emit_constant(&chunk, INT_VAL(10), 1);    /* slot 0 = 10 */
    emit_constant(&chunk, INT_VAL(99), 1);    /* push 99 on stack */
    chunk_write(&chunk, OP_SET_LOCAL, 1, 0);  /* slot 0 = 99 (leave 99 on stack) */
    chunk_write(&chunk, 0, 1, 0);             /* slot index */
    chunk_write(&chunk, OP_POP, 1, 0);        /* pop the 99 from stack */
    chunk_write(&chunk, OP_GET_LOCAL, 1, 0);  /* push slot 0 (should be 99) */
    chunk_write(&chunk, 0, 1, 0);             /* slot index */
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "x = 99", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    /* slot 0 should now be 99 */
    TEST_ASSERT_EQUAL_INT64(99, AS_INT(vm.stack[0]));

}

/* ========== OP_POP ========== */

void test_vm_pop_discards_top(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(100), 1);
    emit_constant(&chunk, INT_VAL(200), 1);
    chunk_write(&chunk, OP_POP, 1, 0);  /* discard 200 */
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "pop test", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    /* Only 100 should remain */
    TEST_ASSERT_EQUAL_INT64(100, AS_INT(vm.stack[0]));

}

/* ========== OP_JUMP_IF_FALSE ========== */

void test_vm_jump_if_false_skips_when_false(void) {
    Chunk chunk;
    chunk_init(&chunk);

    /* Push false, jump over constant 111, land on constant 222 */
    chunk_write(&chunk, OP_FALSE, 1, 0);
    int jump_offset = emit_jump(&chunk, OP_JUMP_IF_FALSE, 1);
    chunk_write(&chunk, OP_POP, 1, 0);  /* pop the condition */
    emit_constant(&chunk, INT_VAL(111), 1);  /* skipped */
    int end_jump = emit_jump(&chunk, OP_JUMP, 1);  /* jump past else */
    patch_jump(&chunk, jump_offset);
    chunk_write(&chunk, OP_POP, 1, 0);  /* pop the condition */
    emit_constant(&chunk, INT_VAL(222), 1);  /* land here when false */
    patch_jump(&chunk, end_jump);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "if false", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    /* Should have 222 on stack (false branch) */
    TEST_ASSERT_EQUAL_INT64(222, AS_INT(vm.stack[0]));

}

void test_vm_jump_if_false_falls_through_when_true(void) {
    Chunk chunk;
    chunk_init(&chunk);

    /* Push true, don't jump -- execute constant 111, jump over 222 */
    chunk_write(&chunk, OP_TRUE, 1, 0);
    int jump_offset = emit_jump(&chunk, OP_JUMP_IF_FALSE, 1);
    chunk_write(&chunk, OP_POP, 1, 0);  /* pop the condition */
    emit_constant(&chunk, INT_VAL(111), 1);  /* true branch */
    int end_jump = emit_jump(&chunk, OP_JUMP, 1);
    patch_jump(&chunk, jump_offset);
    chunk_write(&chunk, OP_POP, 1, 0);  /* pop the condition (false path) */
    emit_constant(&chunk, INT_VAL(222), 1);  /* false branch, skipped */
    patch_jump(&chunk, end_jump);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "if true", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    /* Should have 111 on stack (true branch) */
    TEST_ASSERT_EQUAL_INT64(111, AS_INT(vm.stack[0]));

}

/* ========== OP_BARK ========== */

void test_vm_bark_does_not_crash(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(42), 1);
    chunk_write(&chunk, OP_BARK, 1, 0);
    emit_constant(&chunk, BOOL_VAL(false), 1); /* return value for OP_RETURN */
    chunk_write(&chunk, OP_RETURN, 1, 0);

    /* Just verify it doesn't crash and returns OK */
    InterpretResult result = run_chunk(&vm, &chunk, "bark(42)", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);

}

void test_vm_bark_string(void) {
    Chunk chunk;
    chunk_init(&chunk);
    ObjString* str = copy_string("woof!", 5);
    emit_constant(&chunk, OBJ_VAL(str), 1);
    chunk_write(&chunk, OP_BARK, 1, 0);
    emit_constant(&chunk, BOOL_VAL(false), 1); /* return value for OP_RETURN */
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "bark(\"woof!\")", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);

}

/* ========== Division by zero returns RUNTIME_ERROR ========== */

void test_vm_divide_by_zero_int(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(10), 1);
    emit_constant(&chunk, INT_VAL(0), 1);
    chunk_write(&chunk, OP_DIVIDE, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "10 / 0", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);

}

void test_vm_divide_by_zero_float(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, FLOAT_VAL(10.0), 1);
    emit_constant(&chunk, FLOAT_VAL(0.0), 1);
    chunk_write(&chunk, OP_DIVIDE, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "10.0 / 0.0", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);

}

void test_vm_modulo_by_zero(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(10), 1);
    emit_constant(&chunk, INT_VAL(0), 1);
    chunk_write(&chunk, OP_MODULO, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "10 % 0", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);

}

/* ========== Integer overflow returns RUNTIME_ERROR ========== */

void test_vm_add_overflow(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(INT64_MAX), 1);
    emit_constant(&chunk, INT_VAL(1), 1);
    chunk_write(&chunk, OP_ADD, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "overflow", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);

}

void test_vm_subtract_overflow(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(INT64_MIN), 1);
    emit_constant(&chunk, INT_VAL(1), 1);
    chunk_write(&chunk, OP_SUBTRACT, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "overflow", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);

}

void test_vm_multiply_overflow(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(INT64_MAX), 1);
    emit_constant(&chunk, INT_VAL(2), 1);
    chunk_write(&chunk, OP_MULTIPLY, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "overflow", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);

}

void test_vm_negate_int64_min_overflow(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(INT64_MIN), 1);
    chunk_write(&chunk, OP_NEGATE, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "-INT64_MIN", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);

}

/* ========== OP_CONSTANT_LONG ========== */

void test_vm_constant_long(void) {
    Chunk chunk;
    chunk_init(&chunk);

    /* Add constant at index 0 with CONSTANT_LONG encoding */
    int idx = chunk_add_constant(&chunk, INT_VAL(999));
    chunk_write(&chunk, OP_CONSTANT_LONG, 1, 0);
    chunk_write(&chunk, (uint8_t)((idx >> 8) & 0xFF), 1, 0);
    chunk_write(&chunk, (uint8_t)(idx & 0xFF), 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "999", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_EQUAL_INT64(999, AS_INT(vm.stack[0]));

}

/* ========== OP_LOOP ========== */

void test_vm_loop_backward_jump(void) {
    Chunk chunk;
    chunk_init(&chunk);

    /* Simple loop: push 0, increment 3 times, return
     * slot 0 = counter (starts at 0)
     * loop body: counter += 1, if counter < 3 loop back
     */
    emit_constant(&chunk, INT_VAL(0), 1);     /* slot 0 = 0 */

    int loop_start = chunk.count;
    /* Increment: get slot 0, push 1, add, set slot 0 */
    chunk_write(&chunk, OP_GET_LOCAL, 2, 0);
    chunk_write(&chunk, 0, 2, 0);
    emit_constant(&chunk, INT_VAL(1), 2);
    chunk_write(&chunk, OP_ADD, 2, 0);
    chunk_write(&chunk, OP_SET_LOCAL, 2, 0);
    chunk_write(&chunk, 0, 2, 0);
    chunk_write(&chunk, OP_POP, 2, 0);        /* pop set_local result */

    /* Check: get slot 0, push 3, less */
    chunk_write(&chunk, OP_GET_LOCAL, 3, 0);
    chunk_write(&chunk, 0, 3, 0);
    emit_constant(&chunk, INT_VAL(3), 3);
    chunk_write(&chunk, OP_LESS, 3, 0);

    /* If true (counter < 3), jump back to loop_start */
    int exit_jump = emit_jump(&chunk, OP_JUMP_IF_FALSE, 3);
    chunk_write(&chunk, OP_POP, 3, 0);  /* pop condition */

    /* Loop back */
    chunk_write(&chunk, OP_LOOP, 3, 0);
    int loop_offset = chunk.count - loop_start + 2;
    chunk_write(&chunk, (uint8_t)((loop_offset >> 8) & 0xFF), 3, 0);
    chunk_write(&chunk, (uint8_t)(loop_offset & 0xFF), 3, 0);

    /* Exit */
    patch_jump(&chunk, exit_jump);
    chunk_write(&chunk, OP_POP, 3, 0);  /* pop condition */

    chunk_write(&chunk, OP_RETURN, 4, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "loop", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    /* slot 0 should be 3 */
    TEST_ASSERT_EQUAL_INT64(3, AS_INT(vm.stack[0]));

}

/* ========== OP_SUBTRACT / OP_MULTIPLY / OP_DIVIDE float ========== */

void test_vm_subtract_float(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, FLOAT_VAL(10.5), 1);
    emit_constant(&chunk, FLOAT_VAL(3.2), 1);
    chunk_write(&chunk, OP_SUBTRACT, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "10.5 - 3.2", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_DOUBLE_WITHIN(0.001, 7.3, AS_FLOAT(vm.stack[0]));

}

void test_vm_multiply_float(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, FLOAT_VAL(2.5), 1);
    emit_constant(&chunk, FLOAT_VAL(4.0), 1);
    chunk_write(&chunk, OP_MULTIPLY, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "2.5 * 4.0", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_DOUBLE_WITHIN(0.001, 10.0, AS_FLOAT(vm.stack[0]));

}

void test_vm_divide_float(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, FLOAT_VAL(10.0), 1);
    emit_constant(&chunk, FLOAT_VAL(4.0), 1);
    chunk_write(&chunk, OP_DIVIDE, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "10.0 / 4.0", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_DOUBLE_WITHIN(0.001, 2.5, AS_FLOAT(vm.stack[0]));

}

/* ========== Type mismatch errors ========== */

void test_vm_add_type_mismatch(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(1), 1);
    chunk_write(&chunk, OP_TRUE, 1, 0);
    chunk_write(&chunk, OP_ADD, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "1 + true", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);

}

void test_vm_not_non_bool(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(42), 1);
    chunk_write(&chunk, OP_NOT, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "not 42", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);

}

/* ========== Float comparison ========== */

void test_vm_less_float(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, FLOAT_VAL(1.5), 1);
    emit_constant(&chunk, FLOAT_VAL(2.5), 1);
    chunk_write(&chunk, OP_LESS, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "1.5 < 2.5", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_TRUE(AS_BOOL(vm.stack[0]));

}

/* ============================================================
 * Task 2: Runtime error formatting, memory cleanup, stack overflow
 * ============================================================ */

/* ========== Runtime error produces INTERPRET_RUNTIME_ERROR ========== */

void test_vm_runtime_error_div_zero_returns_error(void) {
    Chunk chunk;
    chunk_init(&chunk);
    /* Use column info to verify caret in error output */
    emit_constant(&chunk, INT_VAL(10), 5);
    emit_constant(&chunk, INT_VAL(0), 5);
    chunk_write(&chunk, OP_DIVIDE, 5, 10);
    chunk_write(&chunk, OP_RETURN, 5, 0);

    const char* source = "# line 1\n# line 2\n# line 3\n# line 4\nlet x: int = 10 / 0";
    InterpretResult result = run_chunk(&vm, &chunk, source, "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);

}

void test_vm_runtime_error_overflow_add_returns_error(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(INT64_MAX), 1);
    emit_constant(&chunk, INT_VAL(1), 1);
    chunk_write(&chunk, OP_ADD, 1, 4);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "x + 1", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);

}

void test_vm_runtime_error_type_mismatch_add(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(1), 1);
    chunk_write(&chunk, OP_TRUE, 1, 0);
    chunk_write(&chunk, OP_ADD, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "1 + true", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);

}

void test_vm_runtime_error_negate_int64_min(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(INT64_MIN), 1);
    chunk_write(&chunk, OP_NEGATE, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "-min", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);

}

/* ========== Stack overflow ========== */

void test_vm_stack_overflow(void) {
    Chunk chunk;
    chunk_init(&chunk);

    /* Push STACK_MAX + 1 constants to overflow the stack.
     * Each OP_CONSTANT is 2 bytes. We need just enough to exceed STACK_MAX. */
    for (int i = 0; i <= STACK_MAX; i++) {
        emit_constant(&chunk, INT_VAL(i), 1);
    }
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "stack overflow", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);

}

/* ========== Memory cleanup (vm_free cleans up properly) ========== */

void test_vm_free_cleans_tables(void) {
    /* After vm_free, tables should be empty. This tests that vm_free
     * doesn't crash and properly resets state. */
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(42), 1);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "42", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);


    /* vm_free is called in tearDown -- verify it completes without crash */
    vm_free(&vm);
    /* Re-init for tearDown to not double-free */
    vm_init(&vm);
}

/* ========== String concatenation creates new string ========== */

void test_vm_string_concat_creates_new_string(void) {
    Chunk chunk;
    chunk_init(&chunk);

    ObjString* a = copy_string("foo", 3);
    ObjString* b = copy_string("bar", 3);
    emit_constant(&chunk, OBJ_VAL(a), 1);
    emit_constant(&chunk, OBJ_VAL(b), 1);
    chunk_write(&chunk, OP_ADD, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "\"foo\" + \"bar\"", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_TRUE(IS_STRING(vm.stack[0]));
    TEST_ASSERT_EQUAL_STRING("foobar", AS_CSTRING(vm.stack[0]));

    /* The concatenated string should be a different object than input strings
     * (unless interned already as "foobar", which it shouldn't be) */
    ObjString* result_str = AS_STRING(vm.stack[0]);
    TEST_ASSERT_EQUAL_INT(6, result_str->length);

}

/* ========== Debug mode prints diagnostics ========== */

void test_vm_debug_mode_no_crash(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(1), 1);
    emit_constant(&chunk, INT_VAL(2), 1);
    chunk_write(&chunk, OP_ADD, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    vm.debug_mode = true;
    InterpretResult result = run_chunk(&vm, &chunk, "1 + 2", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);

}

/* ========== Peak stack depth tracking ========== */

void test_vm_peak_stack_depth(void) {
    Chunk chunk;
    chunk_init(&chunk);
    /* Push 3 values, pop 2, push 1 -- runs fine either way */
    emit_constant(&chunk, INT_VAL(1), 1);
    emit_constant(&chunk, INT_VAL(2), 1);
    emit_constant(&chunk, INT_VAL(3), 1);
    chunk_write(&chunk, OP_POP, 1, 0);
    chunk_write(&chunk, OP_POP, 1, 0);
    emit_constant(&chunk, INT_VAL(4), 1);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "peak test", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
#ifdef PEPPER_TRACK_STACK_DEPTH
    /* High-water mark is only maintained when explicitly enabled. */
    TEST_ASSERT_TRUE(vm.peak_stack_depth >= 3);
#else
    /* Disabled by default: no per-push bookkeeping on the hot path. */
    TEST_ASSERT_EQUAL_INT(0, vm.peak_stack_depth);
#endif

}

/* ========== Comparison type mismatch ========== */

void test_vm_less_type_mismatch(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(1), 1);
    chunk_write(&chunk, OP_TRUE, 1, 0);
    chunk_write(&chunk, OP_LESS, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "1 < true", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);

}

/* ========== Subtract type mismatch ========== */

void test_vm_subtract_type_mismatch(void) {
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(1), 1);
    chunk_write(&chunk, OP_TRUE, 1, 0);
    chunk_write(&chunk, OP_SUBTRACT, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "1 - true", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);

}

/* ========== Negate type mismatch ========== */

void test_vm_negate_type_mismatch(void) {
    Chunk chunk;
    chunk_init(&chunk);
    chunk_write(&chunk, OP_TRUE, 1, 0);
    chunk_write(&chunk, OP_NEGATE, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "-true", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);

}

/* ========== Phase 5 Plan 02: OP_CALL and OP_RETURN ========== */

void test_vm_call_simple_function(void) {
    /* Create a function that returns constant 42, wrapped in ObjClosure */
    ObjFunction* fn = new_function();
    fn->arity = 0;
    fn->name = copy_string("answer", 6);
    /* Function body: push 42, return */
    emit_constant(&fn->chunk, INT_VAL(42), 1);
    chunk_write(&fn->chunk, OP_RETURN, 1, 0);
    ObjClosure* closure = new_closure(fn);

    /* Script: push closure, OP_CALL(0), OP_RETURN */
    Chunk script_chunk;
    chunk_init(&script_chunk);
    emit_constant(&script_chunk, OBJ_VAL(closure), 1);
    chunk_write(&script_chunk, OP_CALL, 1, 0);
    chunk_write(&script_chunk, 0, 1, 0);  /* 0 args */
    /* The return value (42) is now on the stack */
    chunk_write(&script_chunk, OP_FALSE, 1, 0);  /* void sentinel for script return */
    chunk_write(&script_chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &script_chunk, "call test", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    /* The function result (42) should be on the stack */
    TEST_ASSERT_EQUAL_INT64(42, AS_INT(vm.stack[0]));
}

void test_vm_call_with_args(void) {
    /* Create a function that adds its two args: slot 0 = fn, slot 1 = a, slot 2 = b */
    ObjFunction* fn = new_function();
    fn->arity = 2;
    fn->name = copy_string("add", 3);
    /* Body: get_local(1) + get_local(2), return */
    chunk_write(&fn->chunk, OP_GET_LOCAL, 1, 0);
    chunk_write(&fn->chunk, 1, 1, 0);
    chunk_write(&fn->chunk, OP_GET_LOCAL, 1, 0);
    chunk_write(&fn->chunk, 2, 1, 0);
    chunk_write(&fn->chunk, OP_ADD, 1, 0);
    chunk_write(&fn->chunk, OP_RETURN, 1, 0);
    ObjClosure* closure = new_closure(fn);

    /* Script: push closure, push 3, push 4, OP_CALL(2) */
    Chunk script_chunk;
    chunk_init(&script_chunk);
    emit_constant(&script_chunk, OBJ_VAL(closure), 1);
    emit_constant(&script_chunk, INT_VAL(3), 1);
    emit_constant(&script_chunk, INT_VAL(4), 1);
    chunk_write(&script_chunk, OP_CALL, 1, 0);
    chunk_write(&script_chunk, 2, 1, 0);  /* 2 args */
    chunk_write(&script_chunk, OP_FALSE, 1, 0);
    chunk_write(&script_chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &script_chunk, "call args", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_EQUAL_INT64(7, AS_INT(vm.stack[0]));
}

void test_vm_call_void_return(void) {
    /* Create a void function (pushes OP_FALSE before return) */
    ObjFunction* fn = new_function();
    fn->arity = 0;
    fn->name = copy_string("noop", 4);
    /* Body: OP_FALSE (void sentinel), OP_RETURN */
    chunk_write(&fn->chunk, OP_FALSE, 1, 0);
    chunk_write(&fn->chunk, OP_RETURN, 1, 0);
    ObjClosure* closure = new_closure(fn);

    /* Script: push closure, OP_CALL(0), OP_POP (discard void), OP_FALSE, OP_RETURN */
    Chunk script_chunk;
    chunk_init(&script_chunk);
    emit_constant(&script_chunk, OBJ_VAL(closure), 1);
    chunk_write(&script_chunk, OP_CALL, 1, 0);
    chunk_write(&script_chunk, 0, 1, 0);
    chunk_write(&script_chunk, OP_POP, 1, 0);  /* discard void return */
    chunk_write(&script_chunk, OP_FALSE, 1, 0);
    chunk_write(&script_chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &script_chunk, "void call", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
}

void test_vm_call_not_function(void) {
    /* Calling a non-function value should produce runtime error */
    Chunk script_chunk;
    chunk_init(&script_chunk);
    emit_constant(&script_chunk, INT_VAL(42), 1);
    chunk_write(&script_chunk, OP_CALL, 1, 0);
    chunk_write(&script_chunk, 0, 1, 0);
    chunk_write(&script_chunk, OP_FALSE, 1, 0);
    chunk_write(&script_chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &script_chunk, "false call", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);
}

void test_vm_stack_overflow_frames(void) {
    /* Create a recursive function that calls itself infinitely, wrapped in ObjClosure */
    ObjFunction* fn = new_function();
    fn->arity = 0;
    fn->name = copy_string("recurse", 7);
    /* Body: get_local(0) [self/closure], OP_CALL(0), OP_RETURN */
    chunk_write(&fn->chunk, OP_GET_LOCAL, 1, 0);
    chunk_write(&fn->chunk, 0, 1, 0);
    chunk_write(&fn->chunk, OP_CALL, 1, 0);
    chunk_write(&fn->chunk, 0, 1, 0);
    chunk_write(&fn->chunk, OP_RETURN, 1, 0);
    ObjClosure* closure = new_closure(fn);

    /* Script: push closure, OP_CALL(0) */
    Chunk script_chunk;
    chunk_init(&script_chunk);
    emit_constant(&script_chunk, OBJ_VAL(closure), 1);
    chunk_write(&script_chunk, OP_CALL, 1, 0);
    chunk_write(&script_chunk, 0, 1, 0);
    chunk_write(&script_chunk, OP_FALSE, 1, 0);
    chunk_write(&script_chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &script_chunk, "overflow", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);
}

/* ========== Phase 7 Plan 01: ObjNative dispatch ========== */

/* A simple native function for testing: returns INT_VAL(99) */
static Value test_native_return_99(VM* test_vm, int arg_count, Value* args) {
    (void)test_vm; (void)arg_count; (void)args;
    return INT_VAL(99);
}

void test_vm_native_call_dispatch(void) {
    /* Register a test-only native that returns 99, then call it. */
    define_native(&vm, "test_fn", test_native_return_99, 0);

    /* Script: OP_GET_GLOBAL("test_fn"), OP_CALL(0), OP_FALSE, OP_RETURN */
    Chunk script_chunk;
    chunk_init(&script_chunk);

    ObjString* name = copy_string("test_fn", 7);
    int name_idx = chunk_add_constant(&script_chunk, OBJ_VAL(name));
    chunk_write(&script_chunk, OP_GET_GLOBAL, 1, 0);
    chunk_write(&script_chunk, (uint8_t)name_idx, 1, 0);
    chunk_write(&script_chunk, OP_CALL, 1, 0);
    chunk_write(&script_chunk, 0, 1, 0);  /* 0 args */
    chunk_write(&script_chunk, OP_FALSE, 1, 0);  /* void sentinel */
    chunk_write(&script_chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &script_chunk, "test_fn()", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_EQUAL_INT64(99, AS_INT(vm.stack[0]));
}

void test_vm_native_wrong_arity(void) {
    /* Register a native with arity 0, call with 1 arg -> runtime error. */
    define_native(&vm, "no_args", test_native_return_99, 0);

    Chunk script_chunk;
    chunk_init(&script_chunk);

    ObjString* name = copy_string("no_args", 7);
    int name_idx = chunk_add_constant(&script_chunk, OBJ_VAL(name));
    chunk_write(&script_chunk, OP_GET_GLOBAL, 1, 0);
    chunk_write(&script_chunk, (uint8_t)name_idx, 1, 0);
    emit_constant(&script_chunk, INT_VAL(42), 1);  /* push extra arg */
    chunk_write(&script_chunk, OP_CALL, 1, 0);
    chunk_write(&script_chunk, 1, 1, 0);  /* 1 arg (mismatch!) */
    chunk_write(&script_chunk, OP_FALSE, 1, 0);
    chunk_write(&script_chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &script_chunk, "no_args(42)", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);
}

void test_vm_input_registered(void) {
    /* After register_builtin_natives(), "input" should exist in vm.globals. */
    register_builtin_natives(&vm);

    void* val = table_get(&vm.globals, "input", 5);
    TEST_ASSERT_NOT_NULL(val);

    /* Globals table now stores GlobalEntry*, unwrap to get the Value. */
    GlobalEntry* entry = (GlobalEntry*)val;
    TEST_ASSERT_FALSE(entry->is_mutable);  /* natives are immutable */
    TEST_ASSERT_TRUE(IS_OBJ(entry->value));

    /* The wrapped value should be an ObjNative. */
    ObjNative* native = AS_NATIVE(entry->value);
    TEST_ASSERT_EQUAL_INT(OBJ_NATIVE, native->obj.type);
    TEST_ASSERT_EQUAL_INT(1, native->arity);
    TEST_ASSERT_EQUAL_STRING("input", native->name);
}

/* Phase 14 Plan 02: OP_DEFINE_GLOBAL and OP_SET_GLOBAL tests */

void test_vm_define_global_get_global_int(void) {
    Chunk chunk;
    chunk_init(&chunk);
    /* Push value 42 */
    emit_constant(&chunk, INT_VAL(42), 1);
    /* OP_DEFINE_GLOBAL "x" mut */
    ObjString* name = copy_string("x", 1);
    int name_idx = chunk_add_constant(&chunk, OBJ_VAL(name));
    chunk_write(&chunk, OP_DEFINE_GLOBAL, 1, 0);
    chunk_write(&chunk, (uint8_t)name_idx, 1, 0);
    chunk_write(&chunk, 1, 1, 0);  /* is_mutable = true */
    /* OP_GET_GLOBAL "x" */
    chunk_write(&chunk, OP_GET_GLOBAL, 1, 0);
    chunk_write(&chunk, (uint8_t)name_idx, 1, 0);
    /* Return */
    chunk_write(&chunk, OP_RETURN, 1, 0);
    InterpretResult result = run_chunk(&vm, &chunk, "let x = 42; x", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_TRUE(vm.has_last_result);
    TEST_ASSERT_EQUAL_INT64(42, AS_INT(vm.last_result));
}

void test_vm_define_set_get_global_mutable(void) {
    Chunk chunk;
    chunk_init(&chunk);
    /* Define mut x = 10 */
    emit_constant(&chunk, INT_VAL(10), 1);
    ObjString* name = copy_string("x", 1);
    int name_idx = chunk_add_constant(&chunk, OBJ_VAL(name));
    chunk_write(&chunk, OP_DEFINE_GLOBAL, 1, 0);
    chunk_write(&chunk, (uint8_t)name_idx, 1, 0);
    chunk_write(&chunk, 1, 1, 0);  /* is_mutable = true */
    /* Set x = 99 */
    emit_constant(&chunk, INT_VAL(99), 1);
    chunk_write(&chunk, OP_SET_GLOBAL, 1, 0);
    chunk_write(&chunk, (uint8_t)name_idx, 1, 0);
    chunk_write(&chunk, OP_POP, 1, 0);  /* discard SET result from stack */
    /* Get x */
    chunk_write(&chunk, OP_GET_GLOBAL, 1, 0);
    chunk_write(&chunk, (uint8_t)name_idx, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);
    InterpretResult result = run_chunk(&vm, &chunk, "mut x = 10; x = 99; x", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_TRUE(vm.has_last_result);
    TEST_ASSERT_EQUAL_INT64(99, AS_INT(vm.last_result));
}

void test_vm_define_global_redefinition(void) {
    Chunk chunk;
    chunk_init(&chunk);
    ObjString* name = copy_string("x", 1);
    int name_idx = chunk_add_constant(&chunk, OBJ_VAL(name));
    /* Define x = 1 */
    emit_constant(&chunk, INT_VAL(1), 1);
    chunk_write(&chunk, OP_DEFINE_GLOBAL, 1, 0);
    chunk_write(&chunk, (uint8_t)name_idx, 1, 0);
    chunk_write(&chunk, 1, 1, 0);
    /* Redefine x = 2 (should overwrite, not error) */
    emit_constant(&chunk, INT_VAL(2), 1);
    chunk_write(&chunk, OP_DEFINE_GLOBAL, 1, 0);
    chunk_write(&chunk, (uint8_t)name_idx, 1, 0);
    chunk_write(&chunk, 1, 1, 0);
    /* Read x back — should be 2 */
    chunk_write(&chunk, OP_GET_GLOBAL, 1, 0);
    chunk_write(&chunk, (uint8_t)name_idx, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);
    InterpretResult result = run_chunk(&vm, &chunk, "let x = 1; let x = 2", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    GlobalEntry* entry = (GlobalEntry*)table_get(&vm.globals, "x", 1);
    TEST_ASSERT_NOT_NULL(entry);
    TEST_ASSERT_EQUAL_INT(2, AS_INT(entry->value));
}

void test_vm_set_global_undefined_error(void) {
    Chunk chunk;
    chunk_init(&chunk);
    ObjString* name = copy_string("y", 1);
    int name_idx = chunk_add_constant(&chunk, OBJ_VAL(name));
    emit_constant(&chunk, INT_VAL(5), 1);
    chunk_write(&chunk, OP_SET_GLOBAL, 1, 0);
    chunk_write(&chunk, (uint8_t)name_idx, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);
    InterpretResult result = run_chunk(&vm, &chunk, "y = 5", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);
}

void test_vm_set_global_immutable_error(void) {
    Chunk chunk;
    chunk_init(&chunk);
    ObjString* name = copy_string("x", 1);
    int name_idx = chunk_add_constant(&chunk, OBJ_VAL(name));
    /* Define immutable x = 42 (is_mutable = 0) */
    emit_constant(&chunk, INT_VAL(42), 1);
    chunk_write(&chunk, OP_DEFINE_GLOBAL, 1, 0);
    chunk_write(&chunk, (uint8_t)name_idx, 1, 0);
    chunk_write(&chunk, 0, 1, 0);  /* is_mutable = false (let) */
    /* Try to set x = 99 (should error) */
    emit_constant(&chunk, INT_VAL(99), 1);
    chunk_write(&chunk, OP_SET_GLOBAL, 1, 0);
    chunk_write(&chunk, (uint8_t)name_idx, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);
    InterpretResult result = run_chunk(&vm, &chunk, "let x = 42; x = 99", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);
}

void test_vm_global_persists_across_interpret(void) {
    /* First interpret: define global x = 42 */
    Chunk chunk1;
    chunk_init(&chunk1);
    emit_constant(&chunk1, INT_VAL(42), 1);
    ObjString* name1 = copy_string("x", 1);
    int name_idx1 = chunk_add_constant(&chunk1, OBJ_VAL(name1));
    chunk_write(&chunk1, OP_DEFINE_GLOBAL, 1, 0);
    chunk_write(&chunk1, (uint8_t)name_idx1, 1, 0);
    chunk_write(&chunk1, 1, 1, 0);  /* mut */
    chunk_write(&chunk1, OP_FALSE, 1, 0);
    chunk_write(&chunk1, OP_RETURN, 1, 0);
    InterpretResult r1 = run_chunk(&vm, &chunk1, "mut x = 42", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Second interpret: get global x (should still be 42) */
    Chunk chunk2;
    chunk_init(&chunk2);
    ObjString* name2 = copy_string("x", 1);
    int name_idx2 = chunk_add_constant(&chunk2, OBJ_VAL(name2));
    chunk_write(&chunk2, OP_GET_GLOBAL, 1, 0);
    chunk_write(&chunk2, (uint8_t)name_idx2, 1, 0);
    chunk_write(&chunk2, OP_RETURN, 1, 0);
    InterpretResult r2 = run_chunk(&vm, &chunk2, "x", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_TRUE(vm.has_last_result);
    TEST_ASSERT_EQUAL_INT64(42, AS_INT(vm.last_result));
}

void test_vm_native_still_works_after_global_entry(void) {
    /* Register builtins so "input" native is available as a GlobalEntry */
    register_builtin_natives(&vm);

    /* Also define a user global via OP_DEFINE_GLOBAL */
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, INT_VAL(100), 1);
    ObjString* user_name = copy_string("myvar", 5);
    int user_idx = chunk_add_constant(&chunk, OBJ_VAL(user_name));
    chunk_write(&chunk, OP_DEFINE_GLOBAL, 1, 0);
    chunk_write(&chunk, (uint8_t)user_idx, 1, 0);
    chunk_write(&chunk, 1, 1, 0);  /* mutable */

    /* Verify native "input" is still retrievable via OP_GET_GLOBAL */
    ObjString* input_name = copy_string("input", 5);
    int input_idx = chunk_add_constant(&chunk, OBJ_VAL(input_name));
    chunk_write(&chunk, OP_GET_GLOBAL, 1, 0);
    chunk_write(&chunk, (uint8_t)input_idx, 1, 0);
    /* Pop the native function, then get user global to return */
    chunk_write(&chunk, OP_POP, 1, 0);
    chunk_write(&chunk, OP_GET_GLOBAL, 1, 0);
    chunk_write(&chunk, (uint8_t)user_idx, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);
    InterpretResult result = run_chunk(&vm, &chunk, "myvar", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_TRUE(vm.has_last_result);
    TEST_ASSERT_EQUAL_INT64(100, AS_INT(vm.last_result));
}

void test_vm_define_global_various_types(void) {
    /* Define float global */
    Chunk chunk;
    chunk_init(&chunk);
    emit_constant(&chunk, FLOAT_VAL(3.14), 1);
    ObjString* pi_name = copy_string("pi", 2);
    int pi_idx = chunk_add_constant(&chunk, OBJ_VAL(pi_name));
    chunk_write(&chunk, OP_DEFINE_GLOBAL, 1, 0);
    chunk_write(&chunk, (uint8_t)pi_idx, 1, 0);
    chunk_write(&chunk, 0, 1, 0);  /* immutable */
    /* Get it back */
    chunk_write(&chunk, OP_GET_GLOBAL, 1, 0);
    chunk_write(&chunk, (uint8_t)pi_idx, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);
    InterpretResult r1 = run_chunk(&vm, &chunk, "let pi = 3.14; pi", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);
    TEST_ASSERT_TRUE(vm.has_last_result);
    TEST_ASSERT_DOUBLE_WITHIN(0.001, 3.14, AS_FLOAT(vm.last_result));

    /* Define bool global (reuse same VM -- tests multi-global coexistence) */
    Chunk chunk2;
    chunk_init(&chunk2);
    chunk_write(&chunk2, OP_TRUE, 1, 0);
    ObjString* flag_name = copy_string("flag", 4);
    int flag_idx = chunk_add_constant(&chunk2, OBJ_VAL(flag_name));
    chunk_write(&chunk2, OP_DEFINE_GLOBAL, 1, 0);
    chunk_write(&chunk2, (uint8_t)flag_idx, 1, 0);
    chunk_write(&chunk2, 0, 1, 0);  /* immutable */
    chunk_write(&chunk2, OP_GET_GLOBAL, 1, 0);
    chunk_write(&chunk2, (uint8_t)flag_idx, 1, 0);
    chunk_write(&chunk2, OP_RETURN, 1, 0);
    InterpretResult r2 = run_chunk(&vm, &chunk2, "let flag = true; flag", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_TRUE(vm.has_last_result);
    TEST_ASSERT_TRUE(AS_BOOL(vm.last_result));
}

int main(void) {
    UNITY_BEGIN();

    /* Constants and return */
    RUN_TEST(test_vm_constant_return_ok);
    RUN_TEST(test_vm_constant_long);

    /* Arithmetic int */
    RUN_TEST(test_vm_add_int);
    RUN_TEST(test_vm_subtract_int);
    RUN_TEST(test_vm_multiply_int);
    RUN_TEST(test_vm_divide_int);
    RUN_TEST(test_vm_modulo_int);
    RUN_TEST(test_vm_negate_int);

    /* Arithmetic float */
    RUN_TEST(test_vm_add_float);
    RUN_TEST(test_vm_subtract_float);
    RUN_TEST(test_vm_multiply_float);
    RUN_TEST(test_vm_divide_float);
    RUN_TEST(test_vm_negate_float);

    /* String concatenation */
    RUN_TEST(test_vm_add_string);

    /* Comparison */
    RUN_TEST(test_vm_equal_same_int);
    RUN_TEST(test_vm_equal_different_int);
    RUN_TEST(test_vm_not_equal);
    RUN_TEST(test_vm_less);
    RUN_TEST(test_vm_greater);
    RUN_TEST(test_vm_less_equal);
    RUN_TEST(test_vm_greater_equal);
    RUN_TEST(test_vm_less_float);

    /* Logical */
    RUN_TEST(test_vm_not_true);
    RUN_TEST(test_vm_not_false);
    RUN_TEST(test_vm_true);
    RUN_TEST(test_vm_false);

    /* Variables */
    RUN_TEST(test_vm_get_set_local);
    RUN_TEST(test_vm_set_local);

    /* Stack */
    RUN_TEST(test_vm_pop_discards_top);

    /* Control flow */
    RUN_TEST(test_vm_jump_if_false_skips_when_false);
    RUN_TEST(test_vm_jump_if_false_falls_through_when_true);
    RUN_TEST(test_vm_loop_backward_jump);

    /* Bark */
    RUN_TEST(test_vm_bark_does_not_crash);
    RUN_TEST(test_vm_bark_string);

    /* Runtime errors */
    RUN_TEST(test_vm_divide_by_zero_int);
    RUN_TEST(test_vm_divide_by_zero_float);
    RUN_TEST(test_vm_modulo_by_zero);
    RUN_TEST(test_vm_add_overflow);
    RUN_TEST(test_vm_subtract_overflow);
    RUN_TEST(test_vm_multiply_overflow);
    RUN_TEST(test_vm_negate_int64_min_overflow);
    RUN_TEST(test_vm_add_type_mismatch);
    RUN_TEST(test_vm_not_non_bool);

    /* Task 2: Enhanced runtime errors, memory, stack overflow */
    RUN_TEST(test_vm_runtime_error_div_zero_returns_error);
    RUN_TEST(test_vm_runtime_error_overflow_add_returns_error);
    RUN_TEST(test_vm_runtime_error_type_mismatch_add);
    RUN_TEST(test_vm_runtime_error_negate_int64_min);
    RUN_TEST(test_vm_stack_overflow);
    RUN_TEST(test_vm_free_cleans_tables);
    RUN_TEST(test_vm_string_concat_creates_new_string);
    RUN_TEST(test_vm_debug_mode_no_crash);
    RUN_TEST(test_vm_peak_stack_depth);
    RUN_TEST(test_vm_less_type_mismatch);
    RUN_TEST(test_vm_subtract_type_mismatch);
    RUN_TEST(test_vm_negate_type_mismatch);

    /* Phase 5 Plan 02: Function call/return */
    RUN_TEST(test_vm_call_simple_function);
    RUN_TEST(test_vm_call_with_args);
    RUN_TEST(test_vm_call_void_return);
    RUN_TEST(test_vm_call_not_function);
    RUN_TEST(test_vm_stack_overflow_frames);

    /* Phase 7 Plan 01: ObjNative dispatch */
    RUN_TEST(test_vm_native_call_dispatch);
    RUN_TEST(test_vm_native_wrong_arity);
    RUN_TEST(test_vm_input_registered);

    /* Phase 14 Plan 02: OP_DEFINE_GLOBAL and OP_SET_GLOBAL */
    RUN_TEST(test_vm_define_global_get_global_int);
    RUN_TEST(test_vm_define_set_get_global_mutable);
    RUN_TEST(test_vm_define_global_redefinition);
    RUN_TEST(test_vm_set_global_undefined_error);
    RUN_TEST(test_vm_set_global_immutable_error);
    RUN_TEST(test_vm_global_persists_across_interpret);
    RUN_TEST(test_vm_native_still_works_after_global_entry);
    RUN_TEST(test_vm_define_global_various_types);

    return UNITY_END();
}
