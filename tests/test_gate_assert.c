#include "unity.h"
#include "vm/vm.h"
#include "compiler/opcode.h"
#include "compiler/chunk.h"
#include "compiler/compiler.h"
#include "parser/parser.h"
#include "checker/checker.h"
#include "common/arena.h"
#include "stdlib/stdlib.h"
#include "vm/value.h"
#include "vm/object.h"
#include <string.h>

#ifdef _WIN32
#include <io.h>
#define dup _dup
#define dup2 _dup2
#define fileno _fileno
#define close _close
#else
#include <unistd.h>
#endif

/* Gate G6: assert(cond) builtin.
 * assert compiles to OP_ASSERT with arg_count byte 1. It pops a bool;
 * true -> continue, false/non-bool -> runtime error. */

static VM vm;

void setUp(void) {
    intern_table_init();
    vm_init(&vm);
}

void tearDown(void) {
    vm_free(&vm);
    intern_table_free();
}

/* Helper: wrap a chunk in an ObjFunction for vm_interpret. */
static InterpretResult run_chunk(VM* vm_ptr, Chunk* chunk, const char* source, const char* file_path) {
    ObjFunction* fn = new_function();
    chunk_free(&fn->chunk);
    fn->chunk = *chunk;
    memset(chunk, 0, sizeof(Chunk));
    return vm_interpret(vm_ptr, fn, source, file_path);
}

void test_assert_true_passes(void) {
    Chunk chunk;
    chunk_init(&chunk);
    chunk_write(&chunk, OP_TRUE, 1, 0);
    chunk_write(&chunk, OP_ASSERT, 1, 0);
    chunk_write(&chunk, 1, 1, 0);   /* arg_count */
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "assert(true)", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
}

void test_assert_false_fails(void) {
    Chunk chunk;
    chunk_init(&chunk);
    chunk_write(&chunk, OP_FALSE, 1, 0);
    chunk_write(&chunk, OP_ASSERT, 1, 0);
    chunk_write(&chunk, 1, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "assert(false)", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);
}

void test_assert_non_bool_fails(void) {
    Chunk chunk;
    chunk_init(&chunk);
    int idx = chunk_add_constant(&chunk, INT_VAL(42));
    chunk_write(&chunk, OP_CONSTANT, 1, 0);
    chunk_write(&chunk, (uint8_t)idx, 1, 0);
    chunk_write(&chunk, OP_ASSERT, 1, 0);
    chunk_write(&chunk, 1, 1, 0);
    chunk_write(&chunk, OP_RETURN, 1, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "assert(42)", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, result);
}

void test_assert_pops_condition_on_success(void) {
    /* Stack must be balanced after a passing assert: push true, assert,
     * then return -- if assert left anything behind, OP_RETURN still works,
     * so instead verify via a second value round-trip: push 7, true, assert,
     * RETURN returns top-of-stack which must be 7 (assert popped only the bool). */
    Chunk chunk;
    chunk_init(&chunk);
    int idx = chunk_add_constant(&chunk, INT_VAL(7));
    chunk_write(&chunk, OP_CONSTANT, 1, 0);
    chunk_write(&chunk, (uint8_t)idx, 1, 0);
    chunk_write(&chunk, OP_TRUE, 1, 0);
    chunk_write(&chunk, OP_ASSERT, 1, 0);
    chunk_write(&chunk, 1, 1, 0);
    chunk_write(&chunk, OP_RETURN, 2, 0);

    InterpretResult result = run_chunk(&vm, &chunk, "assert(true)", "test.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_TRUE(vm.has_last_result);
    TEST_ASSERT_TRUE(IS_INT(vm.last_result));
    TEST_ASSERT_EQUAL_INT64(7, AS_INT(vm.last_result));
}

/* ---------- Pipeline-level tests (checker + compiler paths) ---------- */

static const char* CAPTURE_FILE = "test_gate_assert_capture.tmp";
static char captured_output[4096];
static int saved_stdout_fd = -1;

static void capture_start(void) {
    fflush(stdout);
    saved_stdout_fd = dup(fileno(stdout));
    if (!freopen(CAPTURE_FILE, "w", stdout)) {
        perror("freopen");
    }
}

static void capture_end(void) {
    fflush(stdout);
    dup2(saved_stdout_fd, fileno(stdout));
    close(saved_stdout_fd);
    saved_stdout_fd = -1;

    FILE* f = fopen(CAPTURE_FILE, "r");
    if (f != NULL) {
        size_t n = fread(captured_output, 1, sizeof(captured_output) - 1, f);
        captured_output[n] = '\0';
        fclose(f);
    } else {
        captured_output[0] = '\0';
    }
    remove(CAPTURE_FILE);
}

/* Full pipeline; returns result and captures bark output. */
static InterpretResult run_program(const char* source) {
    Arena arena = arena_create(1024 * 1024);

    ParseResult pr = parse(source, &arena);
    if (pr.had_error) { arena_destroy(&arena); return INTERPRET_COMPILE_ERROR; }

    CheckResult cr = check(pr.program, source, &arena);
    if (cr.had_error) { arena_destroy(&arena); return INTERPRET_COMPILE_ERROR; }

    CompileResult comp = compile(pr.program, source, false);
    arena_destroy(&arena);
    if (comp.had_error) { return INTERPRET_COMPILE_ERROR; }

    VM local;
    vm_init(&local);
    register_builtin_natives(&local);

    capture_start();
    InterpretResult result = vm_interpret(&local, comp.function, source, "assert_test.poodle");
    capture_end();

    vm_free(&local);
    return result;
}

void test_assert_in_source_passes(void) {
    InterpretResult r = run_program(
        "fn positive(n: int): bool:\n"
        "    fetch n > 0\n"
        "\n"
        "bark(positive(3))\n"
        "assert(positive(5))\n"
        "assert(true)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("true\n", captured_output);
}

void test_assert_first_statement_no_underflow(void) {
    /* Regression: assert as the very first top-level statement used to pop
     * below the stack base and corrupt the heap. */
    InterpretResult r = run_program("assert(true)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("", captured_output);

    InterpretResult g = run_program("assert(1 == 1)\nbark(\"after\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, g);
    TEST_ASSERT_EQUAL_STRING("after\n", captured_output);
}

void test_assert_type_checked(void) {
    /* assert(int) must be rejected by the checker. */
    Arena arena = arena_create(1024 * 1024);
    ParseResult pr = parse("assert(42)\n", &arena);
    TEST_ASSERT_FALSE(pr.had_error);
    CheckResult cr = check(pr.program, "assert(42)\n", &arena);
    TEST_ASSERT_TRUE(cr.had_error);
    arena_destroy(&arena);
}

void test_assert_arity_checked(void) {
    Arena arena = arena_create(1024 * 1024);
    ParseResult pr = parse("assert(true, true)\n", &arena);
    TEST_ASSERT_FALSE(pr.had_error);
    CheckResult cr = check(pr.program, "assert(true, true)\n", &arena);
    TEST_ASSERT_TRUE(cr.had_error);
    arena_destroy(&arena);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_assert_true_passes);
    RUN_TEST(test_assert_false_fails);
    RUN_TEST(test_assert_non_bool_fails);
    RUN_TEST(test_assert_pops_condition_on_success);
    RUN_TEST(test_assert_in_source_passes);
    RUN_TEST(test_assert_first_statement_no_underflow);
    RUN_TEST(test_assert_type_checked);
    RUN_TEST(test_assert_arity_checked);
    return UNITY_END();
}
