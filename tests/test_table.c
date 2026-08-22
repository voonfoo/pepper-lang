#include "unity.h"
#include "common/table.h"
#include "common/strings.h"
#include <string.h>
#include <stdlib.h>

static Table table;

void setUp(void) {
    table_init(&table);
}

void tearDown(void) {
    table_free(&table);
}

void test_table_init(void) {
    TEST_ASSERT_NULL(table.entries);
    TEST_ASSERT_EQUAL_INT(0, table.count);
    TEST_ASSERT_EQUAL_INT(0, table.capacity);
}

void test_table_set_and_get(void) {
    int value1 = 100;
    int value2 = 200;

    bool inserted = table_set(&table, "hello", 5, &value1);
    TEST_ASSERT_TRUE(inserted);

    inserted = table_set(&table, "world", 5, &value2);
    TEST_ASSERT_TRUE(inserted);

    void* result = table_get(&table, "hello", 5);
    TEST_ASSERT_NOT_NULL(result);
    TEST_ASSERT_EQUAL_INT(100, *(int*)result);

    result = table_get(&table, "world", 5);
    TEST_ASSERT_NOT_NULL(result);
    TEST_ASSERT_EQUAL_INT(200, *(int*)result);
}

void test_table_overwrite_existing(void) {
    int value1 = 100;
    int value2 = 999;

    bool inserted = table_set(&table, "key", 3, &value1);
    TEST_ASSERT_TRUE(inserted);

    /* Overwrite with new value. */
    inserted = table_set(&table, "key", 3, &value2);
    TEST_ASSERT_FALSE(inserted); /* Not a new key. */

    void* result = table_get(&table, "key", 3);
    TEST_ASSERT_NOT_NULL(result);
    TEST_ASSERT_EQUAL_INT(999, *(int*)result);
}

void test_table_get_missing(void) {
    void* result = table_get(&table, "missing", 7);
    TEST_ASSERT_NULL(result);

    /* Add one key, then get a different key. */
    int value = 42;
    table_set(&table, "present", 7, &value);
    result = table_get(&table, "absent", 6);
    TEST_ASSERT_NULL(result);
}

void test_table_delete(void) {
    int value = 42;
    table_set(&table, "key", 3, &value);

    bool deleted = table_delete(&table, "key", 3);
    TEST_ASSERT_TRUE(deleted);

    void* result = table_get(&table, "key", 3);
    TEST_ASSERT_NULL(result);

    /* Delete non-existent key. */
    deleted = table_delete(&table, "nope", 4);
    TEST_ASSERT_FALSE(deleted);
}

void test_table_many_entries(void) {
    /* Insert enough entries to trigger table growth. */
    int values[20];
    char keys[20][8];

    for (int i = 0; i < 20; i++) {
        values[i] = i * 10;
        int len = snprintf(keys[i], sizeof(keys[i]), "key%d", i);
        table_set(&table, keys[i], len, &values[i]);
    }

    /* Verify all entries. */
    for (int i = 0; i < 20; i++) {
        int len = (int)strlen(keys[i]);
        void* result = table_get(&table, keys[i], len);
        TEST_ASSERT_NOT_NULL(result);
        TEST_ASSERT_EQUAL_INT(i * 10, *(int*)result);
    }
}

void test_table_fnv1a_hash(void) {
    /* Known FNV-1a values for basic strings. */
    uint32_t h1 = fnv1a_hash("", 0);
    TEST_ASSERT_EQUAL_UINT32(2166136261u, h1);

    /* Different strings should produce different hashes. */
    uint32_t h2 = fnv1a_hash("hello", 5);
    uint32_t h3 = fnv1a_hash("world", 5);
    TEST_ASSERT_NOT_EQUAL(h2, h3);

    /* Same string should produce same hash. */
    uint32_t h4 = fnv1a_hash("hello", 5);
    TEST_ASSERT_EQUAL_UINT32(h2, h4);
}

void test_table_find_string(void) {
    const char* key = "test_string";
    int len = (int)strlen(key);
    uint32_t hash = fnv1a_hash(key, len);

    /* Not found initially. */
    const char* result = table_find_string(&table, key, len, hash);
    TEST_ASSERT_NULL(result);

    /* Insert it. */
    int value = 1;
    table_set(&table, key, len, &value);

    /* Now found. */
    result = table_find_string(&table, key, len, hash);
    TEST_ASSERT_NOT_NULL(result);
    TEST_ASSERT_EQUAL_STRING("test_string", result);
}

void test_string_intern_deduplication(void) {
    Table intern_table;
    table_init(&intern_table);

    /* Intern the same string content twice. */
    const char* s1 = string_intern(&intern_table, "hello", 5);
    const char* s2 = string_intern(&intern_table, "hello", 5);

    /* Should return the exact same pointer. */
    TEST_ASSERT_NOT_NULL(s1);
    TEST_ASSERT_NOT_NULL(s2);
    TEST_ASSERT_EQUAL_PTR(s1, s2);
    TEST_ASSERT_EQUAL_STRING("hello", s1);

    /* Different strings should return different pointers. */
    const char* s3 = string_intern(&intern_table, "world", 5);
    TEST_ASSERT_NOT_NULL(s3);
    TEST_ASSERT_NOT_EQUAL((uintptr_t)s1, (uintptr_t)s3);
    TEST_ASSERT_EQUAL_STRING("world", s3);

    /* Clean up: free interned strings (they were malloc'd by string_intern).
     * In production, interned strings would live in an arena. Here we must
     * free them explicitly to avoid leaks detected by ASan. */
    for (int i = 0; i < intern_table.capacity; i++) {
        if (intern_table.entries[i].is_occupied) {
            free((void*)intern_table.entries[i].key);
        }
    }
    table_free(&intern_table);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_table_init);
    RUN_TEST(test_table_set_and_get);
    RUN_TEST(test_table_overwrite_existing);
    RUN_TEST(test_table_get_missing);
    RUN_TEST(test_table_delete);
    RUN_TEST(test_table_many_entries);
    RUN_TEST(test_table_fnv1a_hash);
    RUN_TEST(test_table_find_string);
    RUN_TEST(test_string_intern_deduplication);
    return UNITY_END();
}
