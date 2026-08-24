#include "unity.h"
#include "compiler/opcode.h"
#include "compiler/chunk.h"
#include "vm/value.h"
#include "vm/object.h"
#include "debug/debug.h"
#include "common/strings.h"
#include "common/value_table.h"
#include <string.h>

void setUp(void) {
    intern_table_init();
}

void tearDown(void) {
    intern_table_free();
}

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

void test_value_print_bool_true(void) {
    StringBuffer buf;
    string_buffer_init(&buf);
    value_to_string(BOOL_VAL(true), &buf);
    const char* str = string_buffer_to_cstr(&buf);
    TEST_ASSERT_EQUAL_STRING("true", str);
    string_buffer_free(&buf);
}

void test_value_print_bool_false(void) {
    StringBuffer buf;
    string_buffer_init(&buf);
    value_to_string(BOOL_VAL(false), &buf);
    const char* str = string_buffer_to_cstr(&buf);
    TEST_ASSERT_EQUAL_STRING("false", str);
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
    TEST_ASSERT_EQUAL_STRING("true", str);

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

/* ========== ObjString tests ========== */

void test_copy_string_creates_objstring(void) {
    ObjString* str = copy_string("hello", 5);
    TEST_ASSERT_NOT_NULL(str);
    TEST_ASSERT_EQUAL_INT(OBJ_STRING, str->obj.type);
    TEST_ASSERT_EQUAL_INT(5, str->length);
    TEST_ASSERT_EQUAL_STRING("hello", str->chars);
    TEST_ASSERT_EQUAL_INT(1, str->obj.ref_count);
}

void test_copy_string_interning_returns_same_pointer(void) {
    ObjString* a = copy_string("hello", 5);
    ObjString* b = copy_string("hello", 5);
    /* Interning: same content should return same object */
    TEST_ASSERT_EQUAL_PTR(a, b);
    /* Ref count should be 2 (initial 1 + one retain) */
    TEST_ASSERT_EQUAL_INT(2, a->obj.ref_count);
}

void test_copy_string_different_content_different_pointer(void) {
    ObjString* a = copy_string("hello", 5);
    ObjString* b = copy_string("world", 5);
    TEST_ASSERT_NOT_EQUAL(a, b);
}

void test_string_codepoint_count_is_cached(void) {
    const char text[] = "h\xc3\xa9\xf0\x9f\x99\x82";
    ObjString* str = copy_string(text, 7);
    TEST_ASSERT_EQUAL_INT(-1, str->codepoint_count);
    TEST_ASSERT_EQUAL_INT(3, string_codepoint_count(str));
    TEST_ASSERT_EQUAL_INT(3, str->codepoint_count);
}

void test_obj_retain_increments_ref_count(void) {
    ObjString* str = copy_string("test", 4);
    TEST_ASSERT_EQUAL_INT(1, str->obj.ref_count);
    obj_retain((Obj*)str);
    TEST_ASSERT_EQUAL_INT(2, str->obj.ref_count);
    obj_retain((Obj*)str);
    TEST_ASSERT_EQUAL_INT(3, str->obj.ref_count);
}

void test_obj_release_decrements_ref_count(void) {
    ObjString* str = copy_string("test", 4);
    obj_retain((Obj*)str);  /* ref_count = 2 */
    TEST_ASSERT_EQUAL_INT(2, str->obj.ref_count);
    obj_release((Obj*)str);  /* ref_count = 1 */
    TEST_ASSERT_EQUAL_INT(1, str->obj.ref_count);
    /* Don't release to 0 here -- tearDown handles cleanup */
}

void test_is_string_macro(void) {
    ObjString* str = copy_string("hello", 5);
    Value val = OBJ_VAL(str);
    TEST_ASSERT_TRUE(IS_STRING(val));
    TEST_ASSERT_FALSE(IS_STRING(INT_VAL(42)));
    TEST_ASSERT_FALSE(IS_STRING(BOOL_VAL(true)));
}

void test_as_string_macro(void) {
    ObjString* str = copy_string("hello", 5);
    Value val = OBJ_VAL(str);
    TEST_ASSERT_EQUAL_PTR(str, AS_STRING(val));
}

void test_as_cstring_macro(void) {
    ObjString* str = copy_string("hello", 5);
    Value val = OBJ_VAL(str);
    TEST_ASSERT_EQUAL_STRING("hello", AS_CSTRING(val));
}

void test_values_equal_interned_strings(void) {
    ObjString* a = copy_string("hello", 5);
    ObjString* b = copy_string("hello", 5);
    /* Interned strings: pointer equality optimization */
    Value va = OBJ_VAL(a);
    Value vb = OBJ_VAL(b);
    TEST_ASSERT_TRUE(values_equal(va, vb));
}

void test_value_to_string_obj_string(void) {
    ObjString* str = copy_string("woof", 4);
    StringBuffer buf;
    string_buffer_init(&buf);
    value_to_string(OBJ_VAL(str), &buf);
    const char* result = string_buffer_to_cstr(&buf);
    TEST_ASSERT_EQUAL_STRING("woof", result);
    string_buffer_free(&buf);
}

/* ========== Disassembler tests ========== */

void test_disassemble_simple_instruction_returns_offset_plus_1(void) {
    Chunk chunk;
    chunk_init(&chunk);
    chunk_write(&chunk, OP_RETURN, 1, 0);
    int next = disassemble_instruction(&chunk, 0);
    TEST_ASSERT_EQUAL_INT(1, next);
    chunk_free(&chunk);
}

void test_disassemble_constant_instruction_returns_offset_plus_2(void) {
    Chunk chunk;
    chunk_init(&chunk);
    int idx = chunk_add_constant(&chunk, INT_VAL(42));
    chunk_write(&chunk, OP_CONSTANT, 1, 0);
    chunk_write(&chunk, (uint8_t)idx, 1, 0);
    int next = disassemble_instruction(&chunk, 0);
    TEST_ASSERT_EQUAL_INT(2, next);
    chunk_free(&chunk);
}

void test_disassemble_byte_instruction_returns_offset_plus_2(void) {
    Chunk chunk;
    chunk_init(&chunk);
    chunk_write(&chunk, OP_GET_LOCAL, 1, 0);
    chunk_write(&chunk, 3, 1, 0);  /* slot 3 */
    int next = disassemble_instruction(&chunk, 0);
    TEST_ASSERT_EQUAL_INT(2, next);
    chunk_free(&chunk);
}

void test_disassemble_jump_instruction_returns_offset_plus_3(void) {
    Chunk chunk;
    chunk_init(&chunk);
    chunk_write(&chunk, OP_JUMP, 1, 0);
    chunk_write(&chunk, 0, 1, 0);   /* hi byte */
    chunk_write(&chunk, 10, 1, 0);  /* lo byte */
    int next = disassemble_instruction(&chunk, 0);
    TEST_ASSERT_EQUAL_INT(3, next);
    chunk_free(&chunk);
}

void test_disassemble_constant_long_returns_offset_plus_3(void) {
    Chunk chunk;
    chunk_init(&chunk);
    int idx = chunk_add_constant(&chunk, FLOAT_VAL(2.718));
    chunk_write(&chunk, OP_CONSTANT_LONG, 1, 0);
    chunk_write(&chunk, (uint8_t)((idx >> 8) & 0xFF), 1, 0);
    chunk_write(&chunk, (uint8_t)(idx & 0xFF), 1, 0);
    int next = disassemble_instruction(&chunk, 0);
    TEST_ASSERT_EQUAL_INT(3, next);
    chunk_free(&chunk);
}

/* ========== value_hash tests ========== */

void test_value_hash_int(void) {
    uint32_t h1 = value_hash(INT_VAL(42));
    uint32_t h2 = value_hash(INT_VAL(42));
    TEST_ASSERT_EQUAL_UINT32(h1, h2); /* Consistent */
    TEST_ASSERT_NOT_EQUAL(value_hash(INT_VAL(0)), value_hash(INT_VAL(1)));
}

void test_value_hash_float(void) {
    uint32_t h1 = value_hash(FLOAT_VAL(3.14));
    uint32_t h2 = value_hash(FLOAT_VAL(3.14));
    TEST_ASSERT_EQUAL_UINT32(h1, h2); /* Consistent */
    /* -0.0 and +0.0 must hash the same */
    TEST_ASSERT_EQUAL_UINT32(value_hash(FLOAT_VAL(-0.0)), value_hash(FLOAT_VAL(0.0)));
}

void test_value_hash_bool(void) {
    TEST_ASSERT_EQUAL_UINT32(1u, value_hash(BOOL_VAL(true)));
    TEST_ASSERT_EQUAL_UINT32(0u, value_hash(BOOL_VAL(false)));
}

void test_value_hash_string(void) {
    ObjString* str = copy_string("hello", 5);
    Value val = OBJ_VAL(str);
    /* Hash of Value should match the cached ObjString hash */
    TEST_ASSERT_EQUAL_UINT32(str->hash, value_hash(val));
}

void test_value_is_hashable(void) {
    TEST_ASSERT_TRUE(value_is_hashable(INT_VAL(42)));
    TEST_ASSERT_TRUE(value_is_hashable(FLOAT_VAL(3.14)));
    TEST_ASSERT_TRUE(value_is_hashable(BOOL_VAL(true)));
    ObjString* str = copy_string("key", 3);
    TEST_ASSERT_TRUE(value_is_hashable(OBJ_VAL(str)));
    /* Arrays are not hashable */
    ObjArray* arr = new_array(ELEM_INT);
    TEST_ASSERT_FALSE(value_is_hashable(OBJ_VAL(arr)));
}

/* ========== ValueTable tests ========== */

void test_value_table_basic(void) {
    ValueTable table;
    value_table_init(&table);

    /* Insert INT_VAL(1) -> INT_VAL(100) */
    bool is_new = value_table_set(&table, INT_VAL(1), INT_VAL(100));
    TEST_ASSERT_TRUE(is_new);

    /* Get INT_VAL(1) -> should be 100 */
    Value out;
    bool found = value_table_get(&table, INT_VAL(1), &out);
    TEST_ASSERT_TRUE(found);
    TEST_ASSERT_EQUAL_INT64(100, AS_INT(out));

    /* Delete INT_VAL(1) */
    bool deleted = value_table_delete(&table, INT_VAL(1));
    TEST_ASSERT_TRUE(deleted);

    /* Get after delete -> not found */
    found = value_table_get(&table, INT_VAL(1), &out);
    TEST_ASSERT_FALSE(found);

    value_table_free(&table);
}

void test_value_table_collision(void) {
    ValueTable table;
    value_table_init(&table);

    /* Insert multiple keys -- some may hash to the same bucket */
    for (int i = 0; i < 6; i++) {
        value_table_set(&table, INT_VAL(i), INT_VAL(i * 10));
    }

    /* Verify all retrievable */
    for (int i = 0; i < 6; i++) {
        Value out;
        bool found = value_table_get(&table, INT_VAL(i), &out);
        TEST_ASSERT_TRUE(found);
        TEST_ASSERT_EQUAL_INT64(i * 10, AS_INT(out));
    }

    value_table_free(&table);
}

void test_value_table_grow(void) {
    ValueTable table;
    value_table_init(&table);

    /* Insert >6 entries to trigger grow at 75% of initial 8 */
    for (int i = 0; i < 20; i++) {
        value_table_set(&table, INT_VAL(i), INT_VAL(i * 100));
    }

    /* Verify all still retrievable after grow */
    for (int i = 0; i < 20; i++) {
        Value out;
        bool found = value_table_get(&table, INT_VAL(i), &out);
        TEST_ASSERT_TRUE(found);
        TEST_ASSERT_EQUAL_INT64(i * 100, AS_INT(out));
    }

    value_table_free(&table);
}

void test_value_table_string_key(void) {
    ValueTable table;
    value_table_init(&table);

    ObjString* key1 = copy_string("alpha", 5);
    ObjString* key2 = copy_string("beta", 4);

    value_table_set(&table, OBJ_VAL(key1), INT_VAL(1));
    value_table_set(&table, OBJ_VAL(key2), INT_VAL(2));

    Value out;
    /* Look up by the same interned key (pointer equality) */
    ObjString* lookup = copy_string("alpha", 5);
    bool found = value_table_get(&table, OBJ_VAL(lookup), &out);
    TEST_ASSERT_TRUE(found);
    TEST_ASSERT_EQUAL_INT64(1, AS_INT(out));

    found = value_table_get(&table, OBJ_VAL(key2), &out);
    TEST_ASSERT_TRUE(found);
    TEST_ASSERT_EQUAL_INT64(2, AS_INT(out));

    value_table_free(&table);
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
    RUN_TEST(test_value_print_bool_true);
    RUN_TEST(test_value_print_bool_false);

    /* value_to_string tests */
    RUN_TEST(test_value_to_string_int);
    RUN_TEST(test_value_to_string_bool);

    /* Opcode enum tests */
    RUN_TEST(test_opcode_enum_values_distinct);

    /* ObjString tests */
    RUN_TEST(test_copy_string_creates_objstring);
    RUN_TEST(test_copy_string_interning_returns_same_pointer);
    RUN_TEST(test_copy_string_different_content_different_pointer);
    RUN_TEST(test_string_codepoint_count_is_cached);
    RUN_TEST(test_obj_retain_increments_ref_count);
    RUN_TEST(test_obj_release_decrements_ref_count);
    RUN_TEST(test_is_string_macro);
    RUN_TEST(test_as_string_macro);
    RUN_TEST(test_as_cstring_macro);
    RUN_TEST(test_values_equal_interned_strings);
    RUN_TEST(test_value_to_string_obj_string);

    /* Disassembler tests */
    RUN_TEST(test_disassemble_simple_instruction_returns_offset_plus_1);
    RUN_TEST(test_disassemble_constant_instruction_returns_offset_plus_2);
    RUN_TEST(test_disassemble_byte_instruction_returns_offset_plus_2);
    RUN_TEST(test_disassemble_jump_instruction_returns_offset_plus_3);
    RUN_TEST(test_disassemble_constant_long_returns_offset_plus_3);

    /* value_hash tests */
    RUN_TEST(test_value_hash_int);
    RUN_TEST(test_value_hash_float);
    RUN_TEST(test_value_hash_bool);
    RUN_TEST(test_value_hash_string);
    RUN_TEST(test_value_is_hashable);

    /* ValueTable tests */
    RUN_TEST(test_value_table_basic);
    RUN_TEST(test_value_table_collision);
    RUN_TEST(test_value_table_grow);
    RUN_TEST(test_value_table_string_key);

    return UNITY_END();
}
