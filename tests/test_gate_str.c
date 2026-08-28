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

/* Gate G4: str code-point helpers exercised through the full pipeline.
 * chr(cp), ord_at(s, i), is_alpha/is_digit/is_ident_start/is_ident_char(c). */

static const char* CAPTURE_FILE = "test_gate_str_capture.tmp";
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

/* ---------- chr ---------- */

void test_chr_basic_ascii(void) {
    InterpretResult r = run_program(
        "retrieve chr from \"str\"\n"
        "bark(chr(65))\n"       /* A */
        "bark(chr(48))\n"       /* 0 */
        "bark(chr(95))\n");     /* _ */
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("A\n0\n_\n", captured_output);
}

void test_chr_multibyte(void) {
    InterpretResult r = run_program(
        "retrieve chr, ord_at from \"str\"\n"
        "let s: str = chr(0x3B1)\n"   /* Greek alpha */
        "bark(s.length())\n"          /* one code point */
        "bark(ord_at(s, 0))\n");      /* round-trips */
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("1\n945\n", captured_output);
}

void test_chr_out_of_range_returns_empty(void) {
    InterpretResult r = run_program(
        "retrieve chr from \"str\"\n"
        "bark(chr(-1).length())\n"
        "bark(chr(0x110000).length())\n"
        "bark(chr(0xD800).length())\n");  /* surrogate */
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("0\n0\n0\n", captured_output);
}

/* ---------- ord_at ---------- */

void test_ord_at_ascii_and_unicode(void) {
    InterpretResult r = run_program(
        "retrieve ord_at from \"str\"\n"
        "bark(ord_at(\"hi\", 0))\n"              /* 104 */
        "bark(ord_at(\"h\\u00e9llo\", 1))\n"     /* 233 */
        );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("104\n233\n", captured_output);
}

void test_ord_at_out_of_range(void) {
    InterpretResult r = run_program(
        "retrieve ord_at from \"str\"\n"
        "bark(ord_at(\"abc\", 5))\n"
        "bark(ord_at(\"\", 0))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("0\n0\n", captured_output);
}

/* ---------- classifiers ---------- */

void test_is_alpha(void) {
    InterpretResult r = run_program(
        "retrieve is_alpha from \"str\"\n"
        "bark(is_alpha(\"a\"))\n"
        "bark(is_alpha(\"Z\"))\n"
        "bark(is_alpha(\"5\"))\n"
        "bark(is_alpha(\"_\"))\n"
        "bark(is_alpha(\"ab\"))\n"     /* not single char */
        "bark(is_alpha(\"\"))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("true\ntrue\nfalse\nfalse\nfalse\nfalse\n", captured_output);
}

void test_is_digit_ascii_only(void) {
    InterpretResult r = run_program(
        "retrieve is_digit from \"str\"\n"
        "bark(is_digit(\"7\"))\n"
        "bark(is_digit(\"x\"))\n"
        /* Arabic-Indic digit U+0660 is a digit in Unicode but NOT here:
         * classification is ASCII-only by design, and this char is multi-byte
         * so it never matches a one-byte ASCII digit. */
        "bark(is_digit(\"\\u0660\"))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("true\nfalse\nfalse\n", captured_output);
}

void test_ident_helpers(void) {
    InterpretResult r = run_program(
        "retrieve is_ident_start, is_ident_char from \"str\"\n"
        "bark(is_ident_start(\"_\"))\n"
        "bark(is_ident_start(\"9\"))\n"
        "bark(is_ident_char(\"9\"))\n"
        "bark(is_ident_char(\"-\"))\n"
        "bark(is_ident_char(\"a\"))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("true\nfalse\ntrue\nfalse\ntrue\n", captured_output);
}

void test_classifiers_drive_a_tiny_scanner(void) {
    /* The actual use case: classifying characters while walking a string. */
    InterpretResult r = run_program(
        "retrieve is_alpha, is_digit from \"str\"\n"
        "let src: str = \"a1b2\"\n"
        "mut letters: int = 0\n"
        "mut digits: int = 0\n"
        "loop i in 0..src.length():\n"
        "    let c: str = src.char_at(i)\n"
        "    sniff is_alpha(c):\n"
        "        letters += 1\n"
        "    esniff is_digit(c):\n"
        "        digits += 1\n"
        "bark(f\"{letters} letters, {digits} digits\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("2 letters, 2 digits\n", captured_output);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_chr_basic_ascii);
    RUN_TEST(test_chr_multibyte);
    RUN_TEST(test_chr_out_of_range_returns_empty);
    RUN_TEST(test_ord_at_ascii_and_unicode);
    RUN_TEST(test_ord_at_out_of_range);
    RUN_TEST(test_is_alpha);
    RUN_TEST(test_is_digit_ascii_only);
    RUN_TEST(test_ident_helpers);
    RUN_TEST(test_classifiers_drive_a_tiny_scanner);
    return UNITY_END();
}
