/* test_regression.c
 *
 * Regression suite locking in a set of recently-fixed correctness bugs.
 * Each test pins behavior that the built `pepper` binary actually produces,
 * so a future regression (re-introducing one of these bugs) fails loudly.
 *
 * The harness helpers here are minimal copies of the ones in
 * test_integration.c (run_program + stdout capture, plus a REPL session that
 * can answer "does this input produce a type error?").
 */

#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "unity.h"
#include "parser/parser.h"
#include "checker/checker.h"
#include "compiler/compiler.h"
#include "vm/vm.h"
#include "vm/object.h"
#include "stdlib/stdlib.h"
#include "common/arena.h"
#include "repl/repl.h"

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

/* ---------- Output capture infrastructure (mirrors test_integration.c) ---------- */

static const char* CAPTURE_FILE = "test_regression_output_capture.tmp";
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

/* ---------- Pipeline helper (mirrors test_integration.c run_program) ---------- */

/* Run a complete Pepper program through the full pipeline.
 * Returns the InterpretResult. Captures bark() output into captured_output.
 * Note: native_error() (e.g. oversized repeat) writes to stderr and does NOT
 * abort the VM, so such programs still return INTERPRET_OK here. */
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

/* ---------- Minimal REPL session for type-error checks ---------- */

typedef struct {
    VM vm;
    CompilerGlobals globals;
    CheckerState checker_state;
} ReplSession;

static void repl_session_init(ReplSession* s) {
    vm_init(&s->vm);
    register_builtin_natives(&s->vm);
    register_all_stdlib();
    compiler_globals_init(&s->globals);
    compiler_globals_preregister_natives(&s->globals);
    checker_state_init(&s->checker_state);
    checker_state_preregister_natives(&s->checker_state);
}

static void repl_session_free(ReplSession* s) {
    compiler_cleanup_repl_registries();
    compiler_globals_free(&s->globals);
    checker_state_free(&s->checker_state);
    vm_free(&s->vm);
}

/* Run one REPL input for setup; ignores output. Returns InterpretResult. */
static InterpretResult repl_input_silent(ReplSession* s, const char* source) {
    Arena arena = arena_create(64 * 1024);
    ParseResult pr = parse(source, &arena);
    if (pr.had_error) { arena_destroy(&arena); return INTERPRET_COMPILE_ERROR; }

    CheckResult cr = check_repl(pr.program, source, &arena, &s->checker_state);
    if (cr.had_error) { arena_destroy(&arena); return INTERPRET_COMPILE_ERROR; }

    CompileResult comp = compile_repl_persistent(pr.program, source, &s->globals);
    arena_destroy(&arena);
    if (comp.had_error) { return INTERPRET_COMPILE_ERROR; }

    InterpretResult result = vm_interpret(&s->vm, comp.function, source, "<repl>");
    return result;
}

/* Check whether a REPL input produces a type (checker) error. */
static bool repl_input_has_type_error(ReplSession* s, const char* source) {
    Arena arena = arena_create(64 * 1024);
    ParseResult pr = parse(source, &arena);
    if (pr.had_error) { arena_destroy(&arena); return false; }
    CheckResult cr = check_repl(pr.program, source, &arena, &s->checker_state);
    bool had_type_error = cr.had_error;
    arena_destroy(&arena);
    return had_type_error;
}

/* ---------- Unity hooks ---------- */

void setUp(void) {
    intern_table_init();
    captured_output[0] = '\0';
}

void tearDown(void) {
    intern_table_free();
}

/* ========== Integer literal bases (compile + run + printed output) ========== */

/* Binary literal 0b1010 should evaluate to decimal 10. */
void test_int_literal_binary(void) {
    InterpretResult r = run_program("bark(0b1010)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("10\n", captured_output);
}

/* Hex literal 0xFF should evaluate to decimal 255. */
void test_int_literal_hex(void) {
    InterpretResult r = run_program("bark(0xFF)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("255\n", captured_output);
}

/* A leading-zero literal 0755 is decimal 755, NOT octal 493.
 * Pepper does not treat leading zeros as octal. */
void test_int_literal_leading_zero_is_decimal(void) {
    InterpretResult r = run_program("bark(0755)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("755\n", captured_output);
}

/* ========== Runtime overflow guards (must not crash) ========== */

/* INT64_MIN / -1 overflows two's complement; the VM must report a runtime
 * error instead of trapping/crashing. */
void test_int_division_overflow_runtime_error(void) {
    InterpretResult r = run_program(
        "let a: int = -9223372036854775807 - 1\n"
        "bark(a / -1)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r);
}

/* An absurdly large matrix allocation must be rejected as a runtime error,
 * not attempt the allocation and crash. */
void test_oversized_matrix_runtime_error(void) {
    InterpretResult r = run_program(
        "mut m: matrix = Matrix.zeros(100000, 100000)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r);
}

/* str.repeat with a huge count must be guarded so it does not allocate
 * gigabytes / overflow. The native_error guard prints to stderr and returns
 * an empty string WITHOUT aborting the VM, so the program completes with
 * INTERPRET_OK and bark() prints the empty result. The regression intent is
 * "guarded, does not crash" -- pinned here to the binary's real behavior. */
void test_oversized_repeat_guarded_no_crash(void) {
    InterpretResult r = run_program(
        "retrieve repeat from \"str\"\n"
        "bark(repeat(\"a\", 3000000000))\n");
    /* Guard fires non-fatally: VM finishes OK, stdout is just bark's newline. */
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("\n", captured_output);
}

/* ========== Parser robustness (compile error, must terminate quickly) ========== */

/* A breed body that erroneously uses `mut` for a field declaration must be
 * rejected with a compile/parse error -- and critically must NOT hang the
 * parser. Unity has no per-test timeout, so a hang here would stall the
 * whole suite; reaching the assertion at all proves termination. */
void test_breed_field_mut_compile_error_no_hang(void) {
    InterpretResult r = run_program(
        "breed Dog:\n"
        "    mut name: str\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

/* ========== F-strings ========== */

/* Doubled braces in an f-string collapse to a single literal brace. */
void test_fstring_doubled_braces_collapse(void) {
    InterpretResult r = run_program("bark(f\"{{x}}\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("{x}\n", captured_output);
}

/* An f-string interpolating an arithmetic expression between literal text. */
void test_fstring_inline_expression(void) {
    InterpretResult r = run_program("bark(f\"a{1+2}b\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("a3b\n", captured_output);
}

/* ========== Type checker ========== */

/* Passing a string to math.sqrt is rejected by the type checker (REPL path).
 * The REPL checker has the imported function's signature and flags the
 * non-numeric argument as a type error. */
void test_sqrt_string_arg_type_error(void) {
    ReplSession s;
    repl_session_init(&s);
    InterpretResult setup = repl_input_silent(&s, "retrieve sqrt from \"math\"\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, setup);
    TEST_ASSERT_TRUE_MESSAGE(
        repl_input_has_type_error(&s, "bark(sqrt(\"hello\"))\n"),
        "sqrt(string) should be a type error");
    repl_session_free(&s);
}

/* math.abs accepts an int argument and runs fine, printing the magnitude. */
void test_abs_int_arg_ok(void) {
    InterpretResult r = run_program(
        "retrieve abs from \"math\"\n"
        "bark(abs(-5))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("5\n", captured_output);
}

/* ========== Float formatting ========== */

/* A whole-valued float prints with a trailing .0 (not as an int). */
void test_float_whole_prints_with_decimal(void) {
    InterpretResult r = run_program("bark(3.0)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3.0\n", captured_output);
}

/* A fractional float prints its decimal digits. */
void test_float_fractional_prints(void) {
    InterpretResult r = run_program("bark(3.14)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3.14\n", captured_output);
}

/* ========== Bitwise operators ========== */

void test_bitwise_and_or_xor(void) {
    InterpretResult r = run_program("bark(12 & 10)\nbark(12 | 10)\nbark(12 ^ 10)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("8\n14\n6\n", captured_output);
}

void test_bitwise_not_and_shifts(void) {
    InterpretResult r = run_program("bark(~0)\nbark(1 << 4)\nbark(256 >> 2)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("-1\n16\n64\n", captured_output);
}

/* Bitwise binds tighter than equality: 12 & 8 == 8 parses as (12 & 8) == 8. */
void test_bitwise_binds_tighter_than_equality(void) {
    InterpretResult r = run_program("bark(12 & 8 == 8)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("true\n", captured_output);
}

void test_bitwise_requires_int(void) {
    InterpretResult r = run_program("bark(1.0 & 2)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

void test_shift_amount_out_of_range_runtime_error(void) {
    InterpretResult r = run_program("bark(1 << 99)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r);
}

/* ========== Float exponent literals ========== */

void test_exponent_float_literal(void) {
    InterpretResult r = run_program("bark(1e3)\nbark(1.5e-2)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("1000.0\n0.015\n", captured_output);
}

/* ========== Math module additions ========== */

void test_math_round_and_log2(void) {
    InterpretResult r = run_program(
        "retrieve round, log2 from \"math\"\n"
        "bark(round(3.7))\n"
        "bark(log2(8.0))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("4\n3.0\n", captured_output);
}

/* ========== Collection / string methods ========== */

void test_array_sort_int(void) {
    InterpretResult r = run_program("mut a: [int] = [5, 2, 8, 1]\na.sort()\nbark(a.join(\",\"))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("1,2,5,8\n", captured_output);
}

void test_array_sort_str(void) {
    InterpretResult r = run_program("mut a: [str] = [\"pear\", \"apple\", \"kiwi\"]\na.sort()\nbark(a.join(\",\"))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("apple,kiwi,pear\n", captured_output);
}

void test_array_reverse(void) {
    InterpretResult r = run_program("mut a: [int] = [1, 2, 3, 4]\na.reverse()\nbark(a.join(\",\"))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("4,3,2,1\n", captured_output);
}

void test_string_find(void) {
    InterpretResult r = run_program("bark(\"hello world\".find(\"world\"))\nbark(\"abc\".find(\"z\"))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("6\n-1\n", captured_output);
}

void test_array_sum(void) {
    InterpretResult r = run_program("let a: [int] = [5, 2, 8, 1]\nbark(a.sum())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("16\n", captured_output);
}

void test_array_min_max(void) {
    InterpretResult r = run_program("let a: [int] = [5, 2, 8, 1]\nbark(a.min())\nbark(a.max())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("1\n8\n", captured_output);
}

void test_array_index_of(void) {
    InterpretResult r = run_program(
        "let a: [int] = [10, 20, 30, 20]\n"
        "bark(a.index_of(20))\n"
        "bark(a.index_of(99))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("1\n-1\n", captured_output);
}

/* ========== Edge cases ========== */

/* Bitwise grouping with explicit parens overrides the default precedence. */
void test_bitwise_paren_precedence(void) {
    InterpretResult r = run_program("bark((12 | 3) & 6)\n");  /* (15) & 6 = 6 */
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("6\n", captured_output);
}

/* A negative shift amount is rejected at runtime, not undefined behavior. */
void test_negative_shift_runtime_error(void) {
    InterpretResult r = run_program("bark(1 << (0 - 1))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r);
}

/* find("") returns 0 (empty needle matches at the start). */
void test_string_find_empty_needle(void) {
    InterpretResult r = run_program("bark(\"abc\".find(\"\"))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("0\n", captured_output);
}

/* sort() and reverse() on an empty array do not crash. */
void test_array_sort_reverse_empty(void) {
    InterpretResult r = run_program("mut a: [int] = []\na.sort()\na.reverse()\nbark(a.length())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("0\n", captured_output);
}

/* min()/max() on an empty array is a clean runtime error, not a crash. */
void test_array_min_empty_runtime_error(void) {
    InterpretResult r = run_program("let a: [int] = []\nbark(a.min())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r);
}

/* ========== Core language coverage (script mode) ========== */

void test_dict_ops(void) {
    InterpretResult r = run_program(
        "mut d: dict[str, int] = {}\n"
        "d[\"a\"] = 1\n"
        "d[\"b\"] = 2\n"
        "bark(d.get(\"a\", 0) + d.get(\"b\", 0))\n"
        "bark(d.has(\"a\"))\n"
        "bark(d.length())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3\ntrue\n2\n", captured_output);
}

void test_set_ops(void) {
    InterpretResult r = run_program(
        "mut s: set[int] = {1, 2, 3}\n"
        "s.add(2)\n"
        "s.add(4)\n"
        "bark(s.length())\n"
        "bark(s.has(4))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("4\ntrue\n", captured_output);
}

void test_tuple_length(void) {
    InterpretResult r = run_program(
        "let t: (int, str, bool) = (7, \"hi\", true)\n"
        "bark(t.length())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3\n", captured_output);
}

void test_matrix_ops(void) {
    InterpretResult r = run_program(
        "mut m: matrix = [[1, 2], [3, 4]]\n"
        "bark(m.get(1, 0))\n"
        "let mt: matrix = m.transpose()\n"
        "bark(mt.get(0, 1))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3.0\n3.0\n", captured_output);
}

void test_dig_bone_match(void) {
    /* dig/bone as the sole return: recognized as returning on all paths. */
    InterpretResult r = run_program(
        "fn classify(n: int): str:\n"
        "    dig n:\n"
        "        bone 0:\n"
        "            fetch \"zero\"\n"
        "        bone 1, 2, 3:\n"
        "            fetch \"small\"\n"
        "        else:\n"
        "            fetch \"big\"\n"
        "bark(classify(0))\n"
        "bark(classify(2))\n"
        "bark(classify(99))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("zero\nsmall\nbig\n", captured_output);
}

void test_closure_capture(void) {
    InterpretResult r = run_program(
        "fn counter(): int:\n"
        "    mut c: int = 0\n"
        "    fn inc(): int:\n"
        "        c = c + 1\n"
        "        fetch c\n"
        "    let x: int = inc()\n"
        "    let y: int = inc()\n"
        "    fetch x + y\n"
        "bark(counter())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3\n", captured_output);
}

/* ========== Nested-loop break/continue patching ==========
 *
 * Pending break/continue jumps must behave like a stack: a nested loop's
 * jumps may not clobber the outer loop's registered-but-unpatched entries.
 * This regressed as silently mis-patched OP_JUMP placeholders (target
 * 65560), making an inner 'sit' abort the enclosing function. */

void test_nested_loop_break_patches(void) {
    InterpretResult r = run_program(
        "fn f(): int:\n"
        "    mut total = 0\n"
        "    mut k = 0\n"
        "    loop while k < 3:\n"
        "        sniff k == 9:\n"
        "            sit\n"
        "        mut p = 0\n"
        "        loop while p < 2:\n"
        "            sniff p == 1:\n"
        "                sit\n"
        "            total = total + 1\n"
        "            p = p + 1\n"
        "        total = total + 10\n"
        "        k = k + 1\n"
        "    fetch total\n"
        "bark(f())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("33\n", captured_output);
}

void test_nested_each_break_and_continue(void) {
    InterpretResult r = run_program(
        "mut total = 0\n"
        "loop x in [1, 2, 3]:\n"
        "    sniff x == 3:\n"
        "        sit\n"
        "    loop y in [10, 20]:\n"
        "        sniff y == 20:\n"
        "            stay\n"
        "        sniff x == 2:\n"
        "            sit\n"
        "        total += y\n"
        "    total += 1\n"
        "bark(total)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    /* x=1: inner adds 10 then stays at 20; +1 -> 11.
     * x=2: inner 'sit' at y==10 exits only the inner loop; +1 -> 12.
     * x=3: outer sit before reaching the inner loop. */
    TEST_ASSERT_EQUAL_STRING("12\n", captured_output);
}

/* ========== Compound assignment ========== */

void test_compound_assignment(void) {
    InterpretResult r = run_program(
        "mut x: int = 10\n"
        "x += 5\n"
        "x *= 2\n"
        "mut a: [int] = [1, 2, 3]\n"
        "a[0] += 100\n"
        "bark(x)\n"
        "bark(a.join(\",\"))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("30\n101,2,3\n", captured_output);
}

void test_compound_assignment_bitwise_and_str(void) {
    InterpretResult r = run_program(
        "mut b: int = 12\n"
        "b &= 10\n"
        "b <<= 2\n"
        "mut s: str = \"a\"\n"
        "s += \"bc\"\n"
        "bark(b)\n"
        "bark(s)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("32\nabc\n", captured_output);
}

/* int += str is a type error (compound assignment type-checks like the
 * desugared binary expression). */
void test_compound_assignment_type_error(void) {
    InterpretResult r = run_program("mut x: int = 1\nx += \"no\"\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

/* ========== REPL continuation detection ========== */

void test_repl_continuation_flags(void) {
    TEST_ASSERT_EQUAL_INT(0, repl_continuation_flags(NULL));
    TEST_ASSERT_EQUAL_INT(0, repl_continuation_flags(""));
    TEST_ASSERT_EQUAL_INT(1, repl_continuation_flags("bark([1, 2"));
    TEST_ASSERT_EQUAL_INT(2, repl_continuation_flags("sniff true:"));
    TEST_ASSERT_EQUAL_INT(1, repl_continuation_flags("\"\"\"multiple\nlines"));
    TEST_ASSERT_EQUAL_INT(0, repl_continuation_flags("\"\"\"colon: (\"\"\""));
    TEST_ASSERT_EQUAL_INT(1, repl_continuation_flags("#| outer #| inner |#"));
    TEST_ASSERT_EQUAL_INT(0, repl_continuation_flags("#| ([{ : #| nested |# |#"));
    TEST_ASSERT_EQUAL_INT(0, repl_continuation_flags("# ignored: ([{"));
    TEST_ASSERT_EQUAL_INT(0, repl_continuation_flags("\"colon: ([{\""));
    TEST_ASSERT_EQUAL_INT(0, repl_continuation_flags("r\"colon: ([{\""));
    TEST_ASSERT_EQUAL_INT(0, repl_continuation_flags("\"escaped \\\" quote\""));
    TEST_ASSERT_EQUAL_INT(0, repl_continuation_flags("bark(\"unterminated"));
    TEST_ASSERT_EQUAL_INT(0, repl_continuation_flags("bark(r\"unterminated"));
    TEST_ASSERT_EQUAL_INT(0, repl_continuation_flags("]"));
}

/* ---------- Runner ---------- */

int main(void) {
    UNITY_BEGIN();

    /* Integer literal bases */
    RUN_TEST(test_int_literal_binary);
    RUN_TEST(test_int_literal_hex);
    RUN_TEST(test_int_literal_leading_zero_is_decimal);

    /* Runtime overflow guards */
    RUN_TEST(test_int_division_overflow_runtime_error);
    RUN_TEST(test_oversized_matrix_runtime_error);
    RUN_TEST(test_oversized_repeat_guarded_no_crash);

    /* Parser robustness */
    RUN_TEST(test_breed_field_mut_compile_error_no_hang);

    /* F-strings */
    RUN_TEST(test_fstring_doubled_braces_collapse);
    RUN_TEST(test_fstring_inline_expression);

    /* Type checker */
    RUN_TEST(test_sqrt_string_arg_type_error);
    RUN_TEST(test_abs_int_arg_ok);

    /* Float formatting */
    RUN_TEST(test_float_whole_prints_with_decimal);
    RUN_TEST(test_float_fractional_prints);

    /* Bitwise operators */
    RUN_TEST(test_bitwise_and_or_xor);
    RUN_TEST(test_bitwise_not_and_shifts);
    RUN_TEST(test_bitwise_binds_tighter_than_equality);
    RUN_TEST(test_bitwise_requires_int);
    RUN_TEST(test_shift_amount_out_of_range_runtime_error);

    /* Float exponent literals */
    RUN_TEST(test_exponent_float_literal);

    /* Math module additions */
    RUN_TEST(test_math_round_and_log2);

    /* Collection / string methods */
    RUN_TEST(test_array_sort_int);
    RUN_TEST(test_array_sort_str);
    RUN_TEST(test_array_reverse);
    RUN_TEST(test_string_find);
    RUN_TEST(test_array_sum);
    RUN_TEST(test_array_min_max);
    RUN_TEST(test_array_index_of);

    /* Edge cases */
    RUN_TEST(test_bitwise_paren_precedence);
    RUN_TEST(test_negative_shift_runtime_error);
    RUN_TEST(test_string_find_empty_needle);
    RUN_TEST(test_array_sort_reverse_empty);
    RUN_TEST(test_array_min_empty_runtime_error);

    /* Core language coverage */
    RUN_TEST(test_dict_ops);
    RUN_TEST(test_set_ops);
    RUN_TEST(test_tuple_length);
    RUN_TEST(test_matrix_ops);
    RUN_TEST(test_dig_bone_match);
    RUN_TEST(test_closure_capture);
    RUN_TEST(test_nested_loop_break_patches);
    RUN_TEST(test_nested_each_break_and_continue);

    /* Compound assignment */
    RUN_TEST(test_compound_assignment);
    RUN_TEST(test_compound_assignment_bitwise_and_str);
    RUN_TEST(test_compound_assignment_type_error);

    /* REPL continuation detection */
    RUN_TEST(test_repl_continuation_flags);

    return UNITY_END();
}
