#include "unity.h"
#include "parser/parser.h"
#include "checker/checker.h"
#include "compiler/compiler.h"
#include "vm/vm.h"
#include "vm/object.h"
#include "stdlib/stdlib.h"
#include "common/arena.h"

#include <stdio.h>
#include <stdlib.h>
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

/* Gate G3: bytes type exercised through the full pipeline. */

static const char* CAPTURE_FILE = "test_gate_bytes_capture.tmp";
static char captured_output[16384];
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

static InterpretResult run_program(const char* source) {
    Arena arena = arena_create(1024 * 1024);

    ParseResult pr = parse(source, &arena);
    if (pr.had_error) {
        arena_destroy(&arena);
        return INTERPRET_COMPILE_ERROR;
    }

    CheckResult cr = check(pr.program, source, &arena);
    if (cr.had_error) {
        arena_destroy(&arena);
        return INTERPRET_COMPILE_ERROR;
    }

    CompileResult comp = compile(pr.program, source, false);
    arena_destroy(&arena);
    if (comp.had_error) {
        return INTERPRET_COMPILE_ERROR;
    }

    VM vm;
    vm_init(&vm);
    register_builtin_natives(&vm);
    register_all_stdlib();

    capture_start();
    InterpretResult result = vm_interpret(&vm, comp.function, source, "test.poodle");
    capture_end();

    vm_free(&vm);
    return result;
}

void setUp(void) { intern_table_init(); }
void tearDown(void) { intern_table_free(); }

/* ---------- Construction ---------- */

void test_bytes_ctor_zero_filled(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes(4)\n"
        "bark(b.length())\n"
        "bark(b.get(0))\n"
        "bark(b.get(3))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("4\n0\n0\n", captured_output);
}

void test_bytes_empty(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes(0)\n"
        "bark(b.length())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("0\n", captured_output);
}

void test_bytes_from_array(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes.from_array([72, 105, 33])\n"
        "bark(b.length())\n"
        "bark(b.get(0))\n"
        "bark(b.get(2))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3\n72\n33\n", captured_output);
}

void test_bytes_type_annotation_is_enforced(void) {
    InterpretResult r = run_program(
        "let b: bytes = 42\n"
        "bark(b.length())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

void test_bytes_ctor_bad_arity(void) {
    InterpretResult r = run_program("bytes(1, 2)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

void test_bytes_ctor_wrong_type(void) {
    InterpretResult r = run_program("bytes(\"nope\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

/* ---------- get/set ---------- */

void test_bytes_set_and_get(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes(3)\n"
        "b.set(0, 65)\n"
        "b.set(1, 66)\n"
        "b.set(2, 67)\n"
        "bark(b.get(0))\n"
        "bark(b.get(1))\n"
        "bark(b.get(2))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("65\n66\n67\n", captured_output);
}

void test_bytes_set_out_of_range_value_fails(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes(1)\n"
        "b.set(0, 256)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r);
}

void test_bytes_negative_value_fails(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes(1)\n"
        "b.set(0, -1)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r);
}

void test_bytes_get_out_of_bounds_fails(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes(2)\n"
        "bark(b.get(2))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r);
}

void test_bytes_set_out_of_bounds_fails(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes(2)\n"
        "b.set(5, 1)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r);
}

/* ---------- slice / concat ---------- */

void test_bytes_slice(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes.from_array([1, 2, 3, 4, 5])\n"
        "let s: bytes = b.slice(1, 4)\n"
        "bark(s.length())\n"
        "bark(s.get(0))\n"
        "bark(s.get(2))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3\n2\n4\n", captured_output);
}

void test_bytes_slice_clamps_bounds(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes.from_array([1, 2, 3])\n"
        "let s: bytes = b.slice(-5, 99)\n"
        "bark(s.length())\n"
        "bark(s.get(0))\n"
        "bark(s.get(2))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3\n1\n3\n", captured_output);
}

void test_bytes_concat(void) {
    InterpretResult r = run_program(
        "let a: bytes = bytes.from_array([1, 2])\n"
        "let b: bytes = bytes.from_array([3, 4])\n"
        "let c: bytes = a.concat(b)\n"
        "bark(c.length())\n"
        "bark(c.get(0))\n"
        "bark(c.get(3))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("4\n1\n4\n", captured_output);
}

/* ---------- to_array ---------- */

void test_bytes_to_array(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes.from_array([10, 20, 30])\n"
        "let arr: [int] = b.to_array()\n"
        "bark(arr.length())\n"
        "bark(arr[1])\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3\n20\n", captured_output);
}

/* ---------- LE integer accessors ---------- */

void test_bytes_u16_roundtrip(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes(2)\n"
        "b.set_u16(0, 0x1234)\n"
        "bark(b.get(0))\n"
        "bark(b.get(1))\n"
        "bark(b.get_u16(0))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("52\n18\n4660\n", captured_output);
}

void test_bytes_u32_roundtrip(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes(4)\n"
        "b.set_u32(0, 0xDEADBEEF)\n"
        "bark(b.get_u32(0))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3735928559\n", captured_output);
}

void test_bytes_u64_roundtrip(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes(8)\n"
        "b.set_u64(0, 0x0102030405060708)\n"
        "bark(b.get_u64(0))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("72623859790382856\n", captured_output);
}

void test_bytes_i64_roundtrip(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes(8)\n"
        "b.set_i64(0, -123456789)\n"
        "bark(b.get_i64(0))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("-123456789\n", captured_output);
}

void test_bytes_f64_roundtrip(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes(8)\n"
        "b.set_f64(0, 3.14159)\n"
        "let d: float = b.get_f64(0)\n"
        "bark(d > 3.1415 and d < 3.1416)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("true\n", captured_output);
}

void test_bytes_wide_accessor_out_of_bounds(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes(3)\n"
        "bark(b.get_u32(0))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r);
}

void test_bytes_setter_out_of_bounds(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes(2)\n"
        "b.set_u16(1, 7)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r);
}

/* ---------- equality / hashing ---------- */

void test_bytes_equality(void) {
    InterpretResult r = run_program(
        "let a: bytes = bytes.from_array([1, 2])\n"
        "let b: bytes = bytes.from_array([1, 2])\n"
        "let c: bytes = bytes.from_array([1, 3])\n"
        "bark(a == b)\n"
        "bark(a == c)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("true\nfalse\n", captured_output);
}

void test_bytes_as_dict_key(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes.from_array([1, 2])\n"
        "let d: dict[bytes, int] = {b: 7}\n"
        "bark(d[b])\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("7\n", captured_output);
}

/* ---------- repr ---------- */

void test_bytes_repr(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes(5)\n"
        "bark(b)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("<bytes 5>\n", captured_output);
}

/* ---------- negative sizes fail at runtime ---------- */

void test_bytes_negative_size_fails(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes(-1)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r);
}

/* ---------- method type checking ---------- */

void test_bytes_method_wrong_arg_type(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes(1)\n"
        "b.get(\"x\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

void test_bytes_concat_wrong_type(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes(1)\n"
        "let c: bytes = b.concat(\"str\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

void test_bytes_unknown_method(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes(1)\n"
        "b.frobnicate()\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

void test_bytes_usable_in_functions(void) {
    InterpretResult r = run_program(
        "fn header_size(n: int): bytes:\n"
        "    let b: bytes = bytes(2)\n"
        "    b.set_u16(0, n)\n"
        "    fetch b\n"
        "\n"
        "let h: bytes = header_size(0x0102)\n"
        "bark(h.get_u16(0))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("258\n", captured_output);
}

/* ---------- from_str / to_str (byte-exact round trips) ---------- */

void test_bytes_from_str_utf8(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes.from_str(\"caf\\u00e9!\")\n"
        "bark(b.length())\n"       /* 6 UTF-8 bytes */
        "bark(b.get(0))\n"
        "bark(b.get(3))\n"         /* first byte of é */
        "bark(b.get(4))\n");       /* continuation byte of é */
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("6\n99\n195\n169\n", captured_output);
}

void test_bytes_to_str_roundtrip(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes.from_str(\"caf\\u00e9!\")\n"
        "let s: str = b.to_str()\n"
        "bark(s)\n"
        "bark(s.length())\n"       /* 5 code points */
        "bark(s == \"caf\\u00e9!\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("café!\n5\ntrue\n", captured_output);
}

void test_bytes_from_str_embedded_nul(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes.from_str(\"a\\u0000b\")\n"
        "bark(b.length())\n"
        "bark(b.get(0))\n"
        "bark(b.get(1))\n"
        "bark(b.get(2))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3\n97\n0\n98\n", captured_output);
}

void test_bytes_to_str_preserves_nul(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes.from_str(\"a\\u0000b\")\n"
        "let s: str = b.to_str()\n"
        "bark(s.length())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3\n", captured_output);
}

void test_bytes_from_str_wrong_type(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes.from_str(42)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

void test_bytes_from_str_ascii_roundtrip(void) {
    InterpretResult r = run_program(
        "let b: bytes = bytes.from_str(\"Hello, world!\")\n"
        "bark(b.length())\n"
        "bark(b.to_str())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("13\nHello, world!\n", captured_output);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_bytes_ctor_zero_filled);
    RUN_TEST(test_bytes_empty);
    RUN_TEST(test_bytes_from_array);
    RUN_TEST(test_bytes_type_annotation_is_enforced);
    RUN_TEST(test_bytes_ctor_bad_arity);
    RUN_TEST(test_bytes_ctor_wrong_type);
    RUN_TEST(test_bytes_set_and_get);
    RUN_TEST(test_bytes_set_out_of_range_value_fails);
    RUN_TEST(test_bytes_negative_value_fails);
    RUN_TEST(test_bytes_get_out_of_bounds_fails);
    RUN_TEST(test_bytes_set_out_of_bounds_fails);
    RUN_TEST(test_bytes_slice);
    RUN_TEST(test_bytes_slice_clamps_bounds);
    RUN_TEST(test_bytes_concat);
    RUN_TEST(test_bytes_to_array);
    RUN_TEST(test_bytes_u16_roundtrip);
    RUN_TEST(test_bytes_u32_roundtrip);
    RUN_TEST(test_bytes_u64_roundtrip);
    RUN_TEST(test_bytes_i64_roundtrip);
    RUN_TEST(test_bytes_f64_roundtrip);
    RUN_TEST(test_bytes_wide_accessor_out_of_bounds);
    RUN_TEST(test_bytes_setter_out_of_bounds);
    RUN_TEST(test_bytes_equality);
    RUN_TEST(test_bytes_as_dict_key);
    RUN_TEST(test_bytes_repr);
    RUN_TEST(test_bytes_negative_size_fails);
    RUN_TEST(test_bytes_method_wrong_arg_type);
    RUN_TEST(test_bytes_concat_wrong_type);
    RUN_TEST(test_bytes_unknown_method);
    RUN_TEST(test_bytes_usable_in_functions);
    RUN_TEST(test_bytes_from_str_utf8);
    RUN_TEST(test_bytes_to_str_roundtrip);
    RUN_TEST(test_bytes_from_str_embedded_nul);
    RUN_TEST(test_bytes_to_str_preserves_nul);
    RUN_TEST(test_bytes_from_str_wrong_type);
    RUN_TEST(test_bytes_from_str_ascii_roundtrip);
    return UNITY_END();
}