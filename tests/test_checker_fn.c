#include "unity.h"
#include "checker/checker.h"
#include "parser/parser.h"
#include "common/arena.h"
#include <string.h>
#include <stdlib.h>

/* ---------- Test infrastructure ---------- */

static Arena arena;

void setUp(void) {
    arena = arena_create(1024 * 64); /* 64 KB for tests */
}

void tearDown(void) {
    arena_destroy(&arena);
}

/* Placeholder -- full tests added in Task 2 */
void test_placeholder(void) {
    TEST_PASS();
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_placeholder);
    return UNITY_END();
}
