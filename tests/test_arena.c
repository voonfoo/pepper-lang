#include "unity.h"
#include "common/arena.h"
#include <stdint.h>

void setUp(void) {}
void tearDown(void) {}

void test_arena_create(void) {
    Arena a = arena_create(1024);
    TEST_ASSERT_NOT_NULL(a.base);
    TEST_ASSERT_EQUAL_PTR(a.base, a.current);
    TEST_ASSERT_EQUAL_PTR(a.base + 1024, a.end);
    arena_destroy(&a);
}

void test_arena_alloc_basic(void) {
    Arena a = arena_create(1024);

    int* ptr = arena_new(&a, int, 1);
    TEST_ASSERT_NOT_NULL(ptr);
    TEST_ASSERT_EQUAL_INT(0, *ptr); /* zero-initialized */

    *ptr = 42;
    TEST_ASSERT_EQUAL_INT(42, *ptr);

    arena_destroy(&a);
}

void test_arena_alloc_multiple(void) {
    Arena a = arena_create(1024);

    int* a1 = arena_new(&a, int, 1);
    int* a2 = arena_new(&a, int, 1);
    int* a3 = arena_new(&a, int, 1);

    TEST_ASSERT_NOT_NULL(a1);
    TEST_ASSERT_NOT_NULL(a2);
    TEST_ASSERT_NOT_NULL(a3);

    /* Each allocation should be at a different address. */
    TEST_ASSERT_NOT_EQUAL((uintptr_t)a1, (uintptr_t)a2);
    TEST_ASSERT_NOT_EQUAL((uintptr_t)a2, (uintptr_t)a3);

    *a1 = 1;
    *a2 = 2;
    *a3 = 3;
    TEST_ASSERT_EQUAL_INT(1, *a1);
    TEST_ASSERT_EQUAL_INT(2, *a2);
    TEST_ASSERT_EQUAL_INT(3, *a3);

    arena_destroy(&a);
}

void test_arena_alloc_alignment(void) {
    Arena a = arena_create(1024);

    /* Allocate a char to offset alignment. */
    char* c = arena_new(&a, char, 1);
    TEST_ASSERT_NOT_NULL(c);

    /* Allocate a double (typically 8-byte aligned). */
    double* d = arena_new(&a, double, 1);
    TEST_ASSERT_NOT_NULL(d);
    TEST_ASSERT_EQUAL_UINT(0, (uintptr_t)d % _Alignof(double));

    /* Allocate an int (typically 4-byte aligned). */
    int* i = arena_new(&a, int, 1);
    TEST_ASSERT_NOT_NULL(i);
    TEST_ASSERT_EQUAL_UINT(0, (uintptr_t)i % _Alignof(int));

    arena_destroy(&a);
}

void test_arena_alloc_returns_null_when_full(void) {
    Arena a = arena_create(32);

    /* Fill up the arena. */
    void* p1 = arena_alloc(&a, 16, 1);
    TEST_ASSERT_NOT_NULL(p1);

    void* p2 = arena_alloc(&a, 16, 1);
    TEST_ASSERT_NOT_NULL(p2);

    /* Arena should be full now. */
    void* p3 = arena_alloc(&a, 1, 1);
    TEST_ASSERT_NULL(p3);

    arena_destroy(&a);
}

void test_arena_reset(void) {
    Arena a = arena_create(1024);

    int* p1 = arena_new(&a, int, 1);
    TEST_ASSERT_NOT_NULL(p1);
    *p1 = 99;

    /* After reset, current should be back at base. */
    arena_reset(&a);
    TEST_ASSERT_EQUAL_PTR(a.base, a.current);

    /* Can allocate again from the start. */
    int* p2 = arena_new(&a, int, 1);
    TEST_ASSERT_NOT_NULL(p2);
    TEST_ASSERT_EQUAL_PTR(p1, p2); /* Same address since we reset */

    arena_destroy(&a);
}

void test_arena_destroy(void) {
    Arena a = arena_create(1024);
    TEST_ASSERT_NOT_NULL(a.base);

    arena_destroy(&a);
    TEST_ASSERT_NULL(a.base);
    TEST_ASSERT_NULL(a.current);
    TEST_ASSERT_NULL(a.end);
}

void test_arena_alloc_array(void) {
    Arena a = arena_create(4096);

    int* arr = arena_new(&a, int, 100);
    TEST_ASSERT_NOT_NULL(arr);

    /* All zero-initialized. */
    for (int i = 0; i < 100; i++) {
        TEST_ASSERT_EQUAL_INT(0, arr[i]);
    }

    /* Write and read back. */
    for (int i = 0; i < 100; i++) {
        arr[i] = i * 10;
    }
    for (int i = 0; i < 100; i++) {
        TEST_ASSERT_EQUAL_INT(i * 10, arr[i]);
    }

    arena_destroy(&a);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_arena_create);
    RUN_TEST(test_arena_alloc_basic);
    RUN_TEST(test_arena_alloc_multiple);
    RUN_TEST(test_arena_alloc_alignment);
    RUN_TEST(test_arena_alloc_returns_null_when_full);
    RUN_TEST(test_arena_reset);
    RUN_TEST(test_arena_destroy);
    RUN_TEST(test_arena_alloc_array);
    return UNITY_END();
}
