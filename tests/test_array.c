#include "unity.h"
#include "common/array.h"

void setUp(void) {}
void tearDown(void) {}

void test_array_init(void) {
    DynArray arr;
    ARRAY_INIT(arr, int);

    TEST_ASSERT_NULL(arr.data);
    TEST_ASSERT_EQUAL_INT(0, arr.count);
    TEST_ASSERT_EQUAL_INT(0, arr.capacity);
    TEST_ASSERT_EQUAL_INT((int)sizeof(int), arr.elem_size);

    ARRAY_FREE(arr);
}

void test_array_push_single(void) {
    DynArray arr;
    ARRAY_INIT(arr, int);

    ARRAY_PUSH(arr, int, 42);

    TEST_ASSERT_EQUAL_INT(1, arr.count);
    TEST_ASSERT_EQUAL_INT(42, ARRAY_GET(arr, int, 0));

    ARRAY_FREE(arr);
}

void test_array_push_multiple(void) {
    DynArray arr;
    ARRAY_INIT(arr, int);

    ARRAY_PUSH(arr, int, 10);
    ARRAY_PUSH(arr, int, 20);
    ARRAY_PUSH(arr, int, 30);

    TEST_ASSERT_EQUAL_INT(3, arr.count);
    TEST_ASSERT_EQUAL_INT(10, ARRAY_GET(arr, int, 0));
    TEST_ASSERT_EQUAL_INT(20, ARRAY_GET(arr, int, 1));
    TEST_ASSERT_EQUAL_INT(30, ARRAY_GET(arr, int, 2));

    ARRAY_FREE(arr);
}

void test_array_push_triggers_growth(void) {
    DynArray arr;
    ARRAY_INIT(arr, int);

    /* Push more than initial capacity (8) to trigger growth. */
    for (int i = 0; i < 20; i++) {
        ARRAY_PUSH(arr, int, i * 100);
    }

    TEST_ASSERT_EQUAL_INT(20, arr.count);
    TEST_ASSERT_TRUE(arr.capacity >= 20);

    /* Verify all values preserved after growth. */
    for (int i = 0; i < 20; i++) {
        TEST_ASSERT_EQUAL_INT(i * 100, ARRAY_GET(arr, int, i));
    }

    ARRAY_FREE(arr);
}

void test_array_access_by_index(void) {
    DynArray arr;
    ARRAY_INIT(arr, double);

    ARRAY_PUSH(arr, double, 1.5);
    ARRAY_PUSH(arr, double, 2.5);
    ARRAY_PUSH(arr, double, 3.5);

    TEST_ASSERT_EQUAL_DOUBLE(1.5, ARRAY_GET(arr, double, 0));
    TEST_ASSERT_EQUAL_DOUBLE(2.5, ARRAY_GET(arr, double, 1));
    TEST_ASSERT_EQUAL_DOUBLE(3.5, ARRAY_GET(arr, double, 2));

    ARRAY_FREE(arr);
}

void test_array_free(void) {
    DynArray arr;
    ARRAY_INIT(arr, int);

    ARRAY_PUSH(arr, int, 1);
    ARRAY_PUSH(arr, int, 2);

    ARRAY_FREE(arr);

    TEST_ASSERT_NULL(arr.data);
    TEST_ASSERT_EQUAL_INT(0, arr.count);
    TEST_ASSERT_EQUAL_INT(0, arr.capacity);
}

void test_array_with_structs(void) {
    typedef struct {
        int x;
        int y;
    } Point;

    DynArray arr;
    ARRAY_INIT(arr, Point);

    Point p1 = {10, 20};
    Point p2 = {30, 40};

    dynarray_push(&arr, &p1);
    dynarray_push(&arr, &p2);

    TEST_ASSERT_EQUAL_INT(2, arr.count);

    Point result1 = ARRAY_GET(arr, Point, 0);
    TEST_ASSERT_EQUAL_INT(10, result1.x);
    TEST_ASSERT_EQUAL_INT(20, result1.y);

    Point result2 = ARRAY_GET(arr, Point, 1);
    TEST_ASSERT_EQUAL_INT(30, result2.x);
    TEST_ASSERT_EQUAL_INT(40, result2.y);

    ARRAY_FREE(arr);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_array_init);
    RUN_TEST(test_array_push_single);
    RUN_TEST(test_array_push_multiple);
    RUN_TEST(test_array_push_triggers_growth);
    RUN_TEST(test_array_access_by_index);
    RUN_TEST(test_array_free);
    RUN_TEST(test_array_with_structs);
    return UNITY_END();
}
