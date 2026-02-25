#include "unity.h"
#include "compiler/opcode.h"
#include "compiler/chunk.h"
#include "vm/value.h"
#include "common/strings.h"
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

/* ========== Chunk tests ========== */

void test_chunk_init_zeros_everything(void) {
    Chunk chunk;
    chunk_init(&chunk);
    TEST_ASSERT_NULL(chunk.code);
    TEST_ASSERT_NULL(chunk.lines);
    TEST_ASSERT_NULL(chunk.columns);
    TEST_ASSERT_EQUAL_INT(0, chunk.count);
    TEST_ASSERT_EQUAL_INT(0, chunk.capacity);
    TEST_ASSERT_EQUAL_INT(0, chunk.constants.count);
    chunk_free(&chunk);
}

void test_chunk_write_stores_byte_and_location(void) {
    Chunk chunk;
    chunk_init(&chunk);

    chunk_write(&chunk, OP_RETURN, 1, 5);

    TEST_ASSERT_EQUAL_INT(1, chunk.count);
    TEST_ASSERT_EQUAL_UINT8(OP_RETURN, chunk.code[0]);
    TEST_ASSERT_EQUAL_INT(1, chunk.lines[0]);
    TEST_ASSERT_EQUAL_INT(5, chunk.columns[0]);

    chunk_free(&chunk);
}

void test_chunk_write_grows_capacity(void) {
    Chunk chunk;
    chunk_init(&chunk);

    /* Write enough bytes to trigger growth */
    for (int i = 0; i < 20; i++) {
        chunk_write(&chunk, OP_POP, i + 1, i * 2);
    }

    TEST_ASSERT_EQUAL_INT(20, chunk.count);
    TEST_ASSERT_TRUE(chunk.capacity >= 20);

    /* Verify all bytes and locations preserved */
    for (int i = 0; i < 20; i++) {
        TEST_ASSERT_EQUAL_UINT8(OP_POP, chunk.code[i]);
        TEST_ASSERT_EQUAL_INT(i + 1, chunk.lines[i]);
        TEST_ASSERT_EQUAL_INT(i * 2, chunk.columns[i]);
    }

    chunk_free(&chunk);
}

void test_chunk_write_variable_length_instruction(void) {
    Chunk chunk;
    chunk_init(&chunk);

    /* OP_CONSTANT is 2 bytes: opcode + index */
    chunk_write(&chunk, OP_CONSTANT, 10, 0);
    chunk_write(&chunk, 42, 10, 0);  /* constant index */

    TEST_ASSERT_EQUAL_INT(2, chunk.count);
    TEST_ASSERT_EQUAL_UINT8(OP_CONSTANT, chunk.code[0]);
    TEST_ASSERT_EQUAL_UINT8(42, chunk.code[1]);

    /* Both bytes share the same source location */
    TEST_ASSERT_EQUAL_INT(10, chunk.lines[0]);
    TEST_ASSERT_EQUAL_INT(10, chunk.lines[1]);

    chunk_free(&chunk);
}

void test_chunk_add_constant_returns_sequential_indices(void) {
    Chunk chunk;
    chunk_init(&chunk);

    int idx0 = chunk_add_constant(&chunk, INT_VAL(100));
    int idx1 = chunk_add_constant(&chunk, FLOAT_VAL(3.14));
    int idx2 = chunk_add_constant(&chunk, BOOL_VAL(true));

    TEST_ASSERT_EQUAL_INT(0, idx0);
    TEST_ASSERT_EQUAL_INT(1, idx1);
    TEST_ASSERT_EQUAL_INT(2, idx2);
    TEST_ASSERT_EQUAL_INT(3, chunk.constants.count);

    /* Verify values stored correctly */
    Value v0 = ARRAY_GET(chunk.constants, Value, 0);
    TEST_ASSERT_EQUAL_INT(VAL_INT, v0.type);
    TEST_ASSERT_EQUAL_INT64(100, AS_INT(v0));

    Value v1 = ARRAY_GET(chunk.constants, Value, 1);
    TEST_ASSERT_EQUAL_INT(VAL_FLOAT, v1.type);
    TEST_ASSERT_DOUBLE_WITHIN(0.001, 3.14, AS_FLOAT(v1));

    Value v2 = ARRAY_GET(chunk.constants, Value, 2);
    TEST_ASSERT_EQUAL_INT(VAL_BOOL, v2.type);
    TEST_ASSERT_TRUE(AS_BOOL(v2));

    chunk_free(&chunk);
}

/* ========== Value constructor macro tests ========== */

void test_int_val_creates_correct_value(void) {
    Value v = INT_VAL(42);
    TEST_ASSERT_EQUAL_INT(VAL_INT, v.type);
    TEST_ASSERT_EQUAL_INT64(42, v.as.integer);
}

void test_float_val_creates_correct_value(void) {
    Value v = FLOAT_VAL(3.14);
    TEST_ASSERT_EQUAL_INT(VAL_FLOAT, v.type);
    TEST_ASSERT_DOUBLE_WITHIN(0.001, 3.14, v.as.floating);
}

void test_bool_val_creates_correct_value(void) {
    Value v_true = BOOL_VAL(true);
    TEST_ASSERT_EQUAL_INT(VAL_BOOL, v_true.type);
    TEST_ASSERT_TRUE(v_true.as.boolean);

    Value v_false = BOOL_VAL(false);
    TEST_ASSERT_EQUAL_INT(VAL_BOOL, v_false.type);
    TEST_ASSERT_FALSE(v_false.as.boolean);
}

/* ========== IS_* type check macro tests ========== */

void test_is_int_returns_correct_boolean(void) {
    TEST_ASSERT_TRUE(IS_INT(INT_VAL(0)));
    TEST_ASSERT_FALSE(IS_INT(FLOAT_VAL(0.0)));
    TEST_ASSERT_FALSE(IS_INT(BOOL_VAL(true)));
}

void test_is_float_returns_correct_boolean(void) {
    TEST_ASSERT_TRUE(IS_FLOAT(FLOAT_VAL(0.0)));
    TEST_ASSERT_FALSE(IS_FLOAT(INT_VAL(0)));
    TEST_ASSERT_FALSE(IS_FLOAT(BOOL_VAL(true)));
}

void test_is_bool_returns_correct_boolean(void) {
    TEST_ASSERT_TRUE(IS_BOOL(BOOL_VAL(true)));
    TEST_ASSERT_TRUE(IS_BOOL(BOOL_VAL(false)));
    TEST_ASSERT_FALSE(IS_BOOL(INT_VAL(0)));
    TEST_ASSERT_FALSE(IS_BOOL(FLOAT_VAL(0.0)));
}

/* ========== AS_* accessor macro tests ========== */

void test_as_int_extracts_value(void) {
    TEST_ASSERT_EQUAL_INT64(42, AS_INT(INT_VAL(42)));
    TEST_ASSERT_EQUAL_INT64(-1, AS_INT(INT_VAL(-1)));
    TEST_ASSERT_EQUAL_INT64(0, AS_INT(INT_VAL(0)));
}

void test_as_float_extracts_value(void) {
    TEST_ASSERT_DOUBLE_WITHIN(0.001, 3.14, AS_FLOAT(FLOAT_VAL(3.14)));
    TEST_ASSERT_DOUBLE_WITHIN(0.001, -2.5, AS_FLOAT(FLOAT_VAL(-2.5)));
}

void test_as_bool_extracts_value(void) {
    TEST_ASSERT_TRUE(AS_BOOL(BOOL_VAL(true)));
    TEST_ASSERT_FALSE(AS_BOOL(BOOL_VAL(false)));
}

/* ========== values_equal tests ========== */

void test_values_equal_same_type_int(void) {
    TEST_ASSERT_TRUE(values_equal(INT_VAL(42), INT_VAL(42)));
    TEST_ASSERT_FALSE(values_equal(INT_VAL(42), INT_VAL(43)));
}

void test_values_equal_same_type_float(void) {
    TEST_ASSERT_TRUE(values_equal(FLOAT_VAL(3.14), FLOAT_VAL(3.14)));
    TEST_ASSERT_FALSE(values_equal(FLOAT_VAL(3.14), FLOAT_VAL(2.71)));
}

void test_values_equal_same_type_bool(void) {
    TEST_ASSERT_TRUE(values_equal(BOOL_VAL(true), BOOL_VAL(true)));
    TEST_ASSERT_TRUE(values_equal(BOOL_VAL(false), BOOL_VAL(false)));
    TEST_ASSERT_FALSE(values_equal(BOOL_VAL(true), BOOL_VAL(false)));
}

void test_values_equal_different_types(void) {
    TEST_ASSERT_FALSE(values_equal(INT_VAL(1), FLOAT_VAL(1.0)));
    TEST_ASSERT_FALSE(values_equal(INT_VAL(1), BOOL_VAL(true)));
    TEST_ASSERT_FALSE(values_equal(FLOAT_VAL(0.0), BOOL_VAL(false)));
}

/* ========== value_print tests ========== */
/* Use value_to_string to verify print output (tmpfile() fails on Windows). */

void test_value_print_int(void) {
    StringBuffer buf;
    string_buffer_init(&buf);
    value_to_string(INT_VAL(42), &buf);
    const char* str = string_buffer_to_cstr(&buf);
    TEST_ASSERT_EQUAL_STRING("42", str);
    string_buffer_free(&buf);
}

void test_value_print_float(void) {
    StringBuffer buf;
    string_buffer_init(&buf);
    value_to_string(FLOAT_VAL(3.14), &buf);
    const char* str = string_buffer_to_cstr(&buf);
    TEST_ASSERT_NOT_NULL(strstr(str, "3.14"));
    string_buffer_free(&buf);
}

void test_value_print_bool_good(void) {
    StringBuffer buf;
    string_buffer_init(&buf);
    value_to_string(BOOL_VAL(true), &buf);
    const char* str = string_buffer_to_cstr(&buf);
    TEST_ASSERT_EQUAL_STRING("good", str);
    string_buffer_free(&buf);
}

void test_value_print_bool_bad(void) {
    StringBuffer buf;
    string_buffer_init(&buf);
    value_to_string(BOOL_VAL(false), &buf);
    const char* str = string_buffer_to_cstr(&buf);
    TEST_ASSERT_EQUAL_STRING("bad", str);
    string_buffer_free(&buf);
}

/* ========== value_to_string tests ========== */

void test_value_to_string_int(void) {
    StringBuffer buf;
    string_buffer_init(&buf);

    value_to_string(INT_VAL(42), &buf);
    const char* str = string_buffer_to_cstr(&buf);
    TEST_ASSERT_EQUAL_STRING("42", str);

    string_buffer_free(&buf);
}

void test_value_to_string_bool(void) {
    StringBuffer buf;
    string_buffer_init(&buf);

    value_to_string(BOOL_VAL(true), &buf);
    const char* str = string_buffer_to_cstr(&buf);
    TEST_ASSERT_EQUAL_STRING("good", str);

    string_buffer_free(&buf);
}

/* ========== Opcode enum tests ========== */

void test_opcode_enum_values_distinct(void) {
    /* Ensure key opcodes have distinct values */
    TEST_ASSERT_NOT_EQUAL((int)OP_CONSTANT, (int)OP_ADD);
    TEST_ASSERT_NOT_EQUAL((int)OP_ADD, (int)OP_RETURN);
    TEST_ASSERT_NOT_EQUAL((int)OP_JUMP, (int)OP_LOOP);
    TEST_ASSERT_NOT_EQUAL((int)OP_BARK, (int)OP_POP);
}

int main(void) {
    UNITY_BEGIN();

    /* Chunk tests */
    RUN_TEST(test_chunk_init_zeros_everything);
    RUN_TEST(test_chunk_write_stores_byte_and_location);
    RUN_TEST(test_chunk_write_grows_capacity);
    RUN_TEST(test_chunk_write_variable_length_instruction);
    RUN_TEST(test_chunk_add_constant_returns_sequential_indices);

    /* Value constructor macro tests */
    RUN_TEST(test_int_val_creates_correct_value);
    RUN_TEST(test_float_val_creates_correct_value);
    RUN_TEST(test_bool_val_creates_correct_value);

    /* IS_* type check tests */
    RUN_TEST(test_is_int_returns_correct_boolean);
    RUN_TEST(test_is_float_returns_correct_boolean);
    RUN_TEST(test_is_bool_returns_correct_boolean);

    /* AS_* accessor tests */
    RUN_TEST(test_as_int_extracts_value);
    RUN_TEST(test_as_float_extracts_value);
    RUN_TEST(test_as_bool_extracts_value);

    /* values_equal tests */
    RUN_TEST(test_values_equal_same_type_int);
    RUN_TEST(test_values_equal_same_type_float);
    RUN_TEST(test_values_equal_same_type_bool);
    RUN_TEST(test_values_equal_different_types);

    /* value_print tests */
    RUN_TEST(test_value_print_int);
    RUN_TEST(test_value_print_float);
    RUN_TEST(test_value_print_bool_good);
    RUN_TEST(test_value_print_bool_bad);

    /* value_to_string tests */
    RUN_TEST(test_value_to_string_int);
    RUN_TEST(test_value_to_string_bool);

    /* Opcode enum tests */
    RUN_TEST(test_opcode_enum_values_distinct);

    return UNITY_END();
}
