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

/* ---------- Output capture infrastructure ---------- */

/* Temporary file path for capturing stdout */
static const char* CAPTURE_FILE = "test_output_capture.tmp";

/* Captured output buffer */
static char captured_output[4096];

/* Saved stdout file descriptor for reliable restore. */
static int saved_stdout_fd = -1;

/* Start capturing stdout to a temp file. */
static void capture_start(void) {
    fflush(stdout);
    saved_stdout_fd = dup(fileno(stdout));
    if (!freopen(CAPTURE_FILE, "w", stdout)) {
        perror("freopen");
    }
}

/* Stop capturing stdout and read the result into captured_output.
 * Restores stdout via saved file descriptor (works in CI without a console). */
static void capture_end(void) {
    fflush(stdout);
    /* Restore stdout from saved fd */
    dup2(saved_stdout_fd, fileno(stdout));
    close(saved_stdout_fd);
    saved_stdout_fd = -1;

    /* Read captured output */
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

/* ---------- Pipeline helper ---------- */

/* Run a complete Pepper program through the full pipeline.
 * Returns the InterpretResult. Captures bark() output into captured_output. */
static InterpretResult run_program(const char* source) {
    Arena arena = arena_create(1024 * 1024);

    /* Parse */
    ParseResult pr = parse(source, &arena);
    if (pr.had_error) {
        arena_destroy(&arena);
        return INTERPRET_COMPILE_ERROR;
    }

    /* Type check */
    CheckResult cr = check(pr.program, source, &arena);
    if (cr.had_error) {
        arena_destroy(&arena);
        return INTERPRET_COMPILE_ERROR;
    }

    /* Compile */
    CompileResult comp = compile(pr.program, source, false);
    arena_destroy(&arena);

    if (comp.had_error) {
        return INTERPRET_COMPILE_ERROR;
    }

    /* Execute (with stdout capture). */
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

/* ---- VM globals snapshot/restore for runtime error recovery ---- */

typedef struct {
    Entry*        saved_entries;
    int           saved_capacity;
    int           saved_count;
    GlobalEntry** saved_global_copies;
} GlobalsSnapshot;

static GlobalsSnapshot globals_snapshot_take(Table* globals) {
    GlobalsSnapshot snap;
    snap.saved_capacity      = globals->capacity;
    snap.saved_count         = globals->count;
    snap.saved_entries       = NULL;
    snap.saved_global_copies = NULL;

    if (globals->capacity == 0) return snap;

    snap.saved_entries = malloc(sizeof(Entry) * (size_t)globals->capacity);
    memcpy(snap.saved_entries, globals->entries,
           sizeof(Entry) * (size_t)globals->capacity);

    snap.saved_global_copies = calloc((size_t)globals->capacity, sizeof(GlobalEntry*));
    for (int i = 0; i < globals->capacity; i++) {
        Entry* e = &globals->entries[i];
        if (e->is_occupied && !e->is_tombstone && e->value != NULL) {
            GlobalEntry* ge   = (GlobalEntry*)e->value;
            GlobalEntry* copy = malloc(sizeof(GlobalEntry));
            *copy = *ge;
            snap.saved_global_copies[i] = copy;
        }
    }
    return snap;
}

static void globals_snapshot_restore(Table* globals, GlobalsSnapshot* snap) {
    for (int i = 0; i < globals->capacity; i++) {
        Entry* e = &globals->entries[i];
        if (!e->is_occupied || e->is_tombstone || e->value == NULL) continue;
        bool was_in_snap = (i < snap->saved_capacity) &&
                           snap->saved_entries[i].is_occupied &&
                           !snap->saved_entries[i].is_tombstone;
        if (!was_in_snap) {
            free(e->value);
        }
    }

    free(globals->entries);
    globals->entries  = snap->saved_entries;
    globals->capacity = snap->saved_capacity;
    globals->count    = snap->saved_count;
    snap->saved_entries = NULL;

    for (int i = 0; i < globals->capacity; i++) {
        Entry* e = &globals->entries[i];
        if (e->is_occupied && !e->is_tombstone &&
            snap->saved_global_copies != NULL &&
            snap->saved_global_copies[i] != NULL) {
            GlobalEntry* live = (GlobalEntry*)e->value;
            *live = *snap->saved_global_copies[i];
            free(snap->saved_global_copies[i]);
            snap->saved_global_copies[i] = NULL;
        }
    }
    free(snap->saved_global_copies);
    snap->saved_global_copies = NULL;
}

static void globals_snapshot_discard(GlobalsSnapshot* snap) {
    if (snap->saved_global_copies != NULL) {
        for (int i = 0; i < snap->saved_capacity; i++) {
            free(snap->saved_global_copies[i]);
        }
        free(snap->saved_global_copies);
        snap->saved_global_copies = NULL;
    }
    free(snap->saved_entries);
    snap->saved_entries = NULL;
}

/* ---- REPL multi-input test infrastructure ---- */

/* State for a simulated REPL session (persists across inputs). */
typedef struct {
    VM vm;
    CompilerGlobals globals;
    CheckerState checker_state;
} ReplSession;

/* Initialize a REPL session. Call once at the start of each test. */
static void repl_session_init(ReplSession* s) {
    vm_init(&s->vm);
    register_builtin_natives(&s->vm);
    register_all_stdlib();
    compiler_globals_init(&s->globals);
    compiler_globals_preregister_natives(&s->globals);
    checker_state_init(&s->checker_state);
    checker_state_preregister_natives(&s->checker_state);
}

/* Free a REPL session. Call once at the end of each test. */
static void repl_session_free(ReplSession* s) {
    compiler_cleanup_repl_registries();
    compiler_globals_free(&s->globals);
    checker_state_free(&s->checker_state);
    vm_free(&s->vm);
}

/* Execute one REPL input in a session. Returns the InterpretResult.
 * Captures bark() output into captured_output.
 * On compile error, returns INTERPRET_COMPILE_ERROR without running the VM.
 * On runtime error, rolls back VM globals, CompilerGlobals, and CheckerState. */
static InterpretResult repl_input(ReplSession* s, const char* source) {
    Arena arena = arena_create(64 * 1024);

    /* Parse */
    ParseResult pr = parse(source, &arena);
    if (pr.had_error) {
        arena_destroy(&arena);
        return INTERPRET_COMPILE_ERROR;
    }

    CheckerStateSnapshot checker_snapshot;
    checker_state_snapshot_take(&s->checker_state, &checker_snapshot);

    /* Type-check with persistent checker state */
    CheckResult cr = check_repl(pr.program, source, &arena, &s->checker_state);
    if (cr.had_error) {
        checker_state_snapshot_discard(&checker_snapshot);
        arena_destroy(&arena);
        return INTERPRET_COMPILE_ERROR;
    }

    /* Snapshot CompilerGlobals count before compilation */
    int compiler_globals_count_snap = s->globals.count;

    CompilerRegistrySnapshot registry_snapshot;
    compiler_registry_snapshot_take(&registry_snapshot);

    /* Compile with persistent globals */
    CompileResult comp = compile_repl_persistent(pr.program, source, &s->globals);
    arena_destroy(&arena);

    if (comp.had_error) {
        checker_state_snapshot_restore(&s->checker_state, &checker_snapshot);
        compiler_registry_snapshot_restore(&registry_snapshot);
        return INTERPRET_COMPILE_ERROR;
    }

    /* Snapshot VM globals before execution */
    GlobalsSnapshot snap = globals_snapshot_take(&s->vm.globals);

    /* Execute */
    capture_start();
    InterpretResult result = vm_interpret(&s->vm, comp.function, source, "<repl>");
    capture_end();

    if (result == INTERPRET_OK) {
        globals_snapshot_discard(&snap);
        checker_state_snapshot_discard(&checker_snapshot);
    } else {
        globals_snapshot_restore(&s->vm.globals, &snap);
        s->globals.count = compiler_globals_count_snap;
        checker_state_snapshot_restore(&s->checker_state, &checker_snapshot);
        compiler_registry_snapshot_restore(&registry_snapshot);
    }

    return result;
}

/* Execute one REPL input without capture (for setup steps where we don't care about output).
 * On runtime error, rolls back VM globals, CompilerGlobals, and CheckerState. */
static InterpretResult repl_input_silent(ReplSession* s, const char* source) {
    Arena arena = arena_create(64 * 1024);
    ParseResult pr = parse(source, &arena);
    if (pr.had_error) { arena_destroy(&arena); return INTERPRET_COMPILE_ERROR; }

    CheckerStateSnapshot checker_snapshot;
    checker_state_snapshot_take(&s->checker_state, &checker_snapshot);

    CheckResult cr = check_repl(pr.program, source, &arena, &s->checker_state);
    if (cr.had_error) {
        checker_state_snapshot_discard(&checker_snapshot);
        arena_destroy(&arena);
        return INTERPRET_COMPILE_ERROR;
    }

    int compiler_globals_count_snap = s->globals.count;

    CompilerRegistrySnapshot registry_snapshot;
    compiler_registry_snapshot_take(&registry_snapshot);
    CompileResult comp = compile_repl_persistent(pr.program, source, &s->globals);
    arena_destroy(&arena);
    if (comp.had_error) {
        checker_state_snapshot_restore(&s->checker_state, &checker_snapshot);
        compiler_registry_snapshot_restore(&registry_snapshot);
        return INTERPRET_COMPILE_ERROR;
    }

    GlobalsSnapshot snap = globals_snapshot_take(&s->vm.globals);
    InterpretResult result = vm_interpret(&s->vm, comp.function, source, "<repl>");

    if (result == INTERPRET_OK) {
        globals_snapshot_discard(&snap);
        checker_state_snapshot_discard(&checker_snapshot);
    } else {
        globals_snapshot_restore(&s->vm.globals, &snap);
        s->globals.count = compiler_globals_count_snap;
        checker_state_snapshot_restore(&s->checker_state, &checker_snapshot);
        compiler_registry_snapshot_restore(&registry_snapshot);
    }

    return result;
}

/* Check if a REPL input produces a type error (without running compilation or VM).
 * Returns true if check_repl reports an error, false otherwise.
 * Used by TYPE-01 through TYPE-04 tests below. */
static bool repl_input_has_type_error(ReplSession* s, const char* source) {
    Arena arena = arena_create(64 * 1024);
    ParseResult pr = parse(source, &arena);
    if (pr.had_error) { arena_destroy(&arena); return false; /* parse error, not type error */ }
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

/* ========== PRIM-01: let/mut variables ========== */

void test_let_variable(void) {
    InterpretResult r = run_program("let x: int = 42\nbark(x)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("42\n", captured_output);
}

void test_mut_variable(void) {
    InterpretResult r = run_program("mut x: int = 1\nx = 2\nbark(x)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("2\n", captured_output);
}

/* ========== PRIM-02: all primitive types ========== */

void test_bark_int(void) {
    InterpretResult r = run_program("bark(42)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("42\n", captured_output);
}

void test_bark_float(void) {
    InterpretResult r = run_program("bark(3.14)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3.14\n", captured_output);
}

void test_bark_bool_ok(void) {
    InterpretResult r = run_program("bark(true)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("true\n", captured_output);
}

void test_bark_bool_err(void) {
    InterpretResult r = run_program("bark(false)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("false\n", captured_output);
}

void test_bark_string(void) {
    InterpretResult r = run_program("bark(\"hello\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("hello\n", captured_output);
}

/* ========== PRIM-03: arithmetic ========== */

void test_add_int(void) {
    InterpretResult r = run_program("bark(1 + 2)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3\n", captured_output);
}

void test_subtract_int(void) {
    InterpretResult r = run_program("bark(10 - 4)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("6\n", captured_output);
}

void test_multiply_int(void) {
    InterpretResult r = run_program("bark(3 * 7)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("21\n", captured_output);
}

void test_divide_int(void) {
    InterpretResult r = run_program("bark(10 / 3)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3\n", captured_output);
}

void test_modulo_int(void) {
    InterpretResult r = run_program("bark(10 % 3)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("1\n", captured_output);
}

void test_add_float(void) {
    InterpretResult r = run_program("bark(1.5 + 2.5)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("4.0\n", captured_output);
}

void test_string_concat(void) {
    InterpretResult r = run_program("bark(\"hello\" + \" world\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("hello world\n", captured_output);
}

/* ========== PRIM-04: comparison ========== */

void test_less_than(void) {
    InterpretResult r = run_program("bark(1 < 2)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("true\n", captured_output);
}

void test_greater_than(void) {
    InterpretResult r = run_program("bark(2 > 1)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("true\n", captured_output);
}

void test_equal(void) {
    InterpretResult r = run_program("bark(1 == 1)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("true\n", captured_output);
}

void test_not_equal(void) {
    InterpretResult r = run_program("bark(1 != 2)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("true\n", captured_output);
}

void test_greater_equal(void) {
    InterpretResult r = run_program("bark(1 >= 1)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("true\n", captured_output);
}

void test_less_equal_false(void) {
    InterpretResult r = run_program("bark(2 <= 1)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("false\n", captured_output);
}

/* ========== PRIM-05: logical with short-circuit ========== */

void test_and_true(void) {
    InterpretResult r = run_program("bark(true and true)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("true\n", captured_output);
}

void test_and_false(void) {
    InterpretResult r = run_program("bark(true and false)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("false\n", captured_output);
}

void test_or_true(void) {
    InterpretResult r = run_program("bark(false or true)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("true\n", captured_output);
}

void test_or_false(void) {
    InterpretResult r = run_program("bark(false or false)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("false\n", captured_output);
}

void test_not(void) {
    InterpretResult r = run_program("bark(not true)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("false\n", captured_output);
}

/* ========== PRIM-06: comments ========== */

void test_comment_ignored(void) {
    InterpretResult r = run_program("# this is a comment\nbark(42)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("42\n", captured_output);
}

/* ========== DX-03: runtime errors ========== */

void test_division_by_zero(void) {
    InterpretResult r = run_program("bark(1 / 0)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r);
}

/* ========== Multiple statements ========== */

void test_multiple_statements(void) {
    InterpretResult r = run_program("let x: int = 10\nlet y: int = 20\nbark(x + y)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("30\n", captured_output);
}

/* ========== Variable scoping ========== */

void test_multiple_barks(void) {
    InterpretResult r = run_program("let x: int = 1\nbark(x)\nlet y: int = 2\nbark(y)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("1\n2\n", captured_output);
}

/* ========== Negation ========== */

void test_negate(void) {
    InterpretResult r = run_program("bark(-5)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("-5\n", captured_output);
}

/* ========== Complex expressions ========== */

void test_complex_expression(void) {
    InterpretResult r = run_program("bark(2 + 3 * 4)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("14\n", captured_output);
}

void test_grouped_expression(void) {
    InterpretResult r = run_program("bark((2 + 3) * 4)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("20\n", captured_output);
}

/* ========== End-to-end hello world ========== */

void test_hello_world(void) {
    InterpretResult r = run_program("bark(\"Hello, world!\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("Hello, world!\n", captured_output);
}

/* ========== FLOW-01: sniff/esniff/else ========== */

void test_sniff_true(void) {
    InterpretResult r = run_program("sniff true:\n    bark(1)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("1\n", captured_output);
}

void test_sniff_false(void) {
    InterpretResult r = run_program("sniff false:\n    bark(1)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("", captured_output);
}

void test_sniff_else_true(void) {
    InterpretResult r = run_program("sniff true:\n    bark(1)\nelse:\n    bark(2)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("1\n", captured_output);
}

void test_sniff_else_false(void) {
    InterpretResult r = run_program("sniff false:\n    bark(1)\nelse:\n    bark(2)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("2\n", captured_output);
}

void test_sniff_esniff_else(void) {
    /* Test esniff chain: first true branch should win */
    InterpretResult r = run_program(
        "let x: int = 2\n"
        "sniff x == 1:\n    bark(10)\n"
        "esniff x == 2:\n    bark(20)\n"
        "else:\n    bark(30)\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("20\n", captured_output);
}

void test_sniff_esniff_else_fallthrough(void) {
    /* When no sniff/esniff matches, else runs */
    InterpretResult r = run_program(
        "let x: int = 5\n"
        "sniff x == 1:\n    bark(10)\n"
        "esniff x == 2:\n    bark(20)\n"
        "else:\n    bark(30)\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("30\n", captured_output);
}

void test_sniff_with_variable_condition(void) {
    InterpretResult r = run_program(
        "let x: int = 5\n"
        "sniff x > 3:\n    bark(x)\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("5\n", captured_output);
}

/* ========== FLOW-02: loop range ========== */

void test_loop_range_basic(void) {
    InterpretResult r = run_program("loop i in 0..3:\n    bark(i)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("0\n1\n2\n", captured_output);
}

void test_loop_range_exclusive(void) {
    /* 1..5 should iterate 1, 2, 3, 4 (exclusive) */
    InterpretResult r = run_program("loop i in 1..5:\n    bark(i)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("1\n2\n3\n4\n", captured_output);
}

void test_loop_range_empty(void) {
    /* 5..3 should not execute (start >= end) */
    InterpretResult r = run_program("loop i in 5..3:\n    bark(i)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("", captured_output);
}

/* ========== FLOW-03: loop while ========== */

void test_loop_while_basic(void) {
    InterpretResult r = run_program(
        "mut x: int = 0\n"
        "loop while x < 3:\n"
        "    bark(x)\n"
        "    x = x + 1\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("0\n1\n2\n", captured_output);
}

void test_loop_while_false_initially(void) {
    InterpretResult r = run_program(
        "loop while false:\n    bark(1)\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("", captured_output);
}

/* ========== FLOW-04: sit (break) and stay (continue) ========== */

void test_break_exits_loop(void) {
    InterpretResult r = run_program(
        "mut x: int = 0\n"
        "loop while true:\n"
        "    bark(x)\n"
        "    x = x + 1\n"
        "    sniff x == 3:\n"
        "        sit\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("0\n1\n2\n", captured_output);
}

void test_break_in_range_loop(void) {
    InterpretResult r = run_program(
        "loop i in 0..10:\n"
        "    sniff i == 3:\n"
        "        sit\n"
        "    bark(i)\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("0\n1\n2\n", captured_output);
}

void test_continue_in_while_loop(void) {
    InterpretResult r = run_program(
        "mut x: int = 0\n"
        "loop while x < 5:\n"
        "    x = x + 1\n"
        "    sniff x == 3:\n"
        "        stay\n"
        "    bark(x)\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("1\n2\n4\n5\n", captured_output);
}

void test_continue_in_range_loop(void) {
    /* stay should skip to the increment (i still gets incremented) */
    InterpretResult r = run_program(
        "loop i in 0..5:\n"
        "    sniff i == 2:\n"
        "        stay\n"
        "    bark(i)\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("0\n1\n3\n4\n", captured_output);
}

void test_nested_break_inner_only(void) {
    /* Break in inner loop should not exit outer loop */
    InterpretResult r = run_program(
        "loop i in 0..3:\n"
        "    loop j in 0..10:\n"
        "        sniff j == 2:\n"
        "            sit\n"
        "    bark(i)\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("0\n1\n2\n", captured_output);
}

/* ========== FUNC-01: Function definitions and calls ========== */

void test_fn_simple_call(void) {
    InterpretResult r = run_program(
        "fn greet():\n    bark(\"hello\")\ngreet()\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("hello\n", captured_output);
}

void test_fn_with_params(void) {
    InterpretResult r = run_program(
        "fn add(a: int, b: int): int:\n    fetch a + b\nbark(add(3, 4))\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("7\n", captured_output);
}

void test_fn_void(void) {
    InterpretResult r = run_program(
        "fn side_effect():\n    bark(\"side effect\")\nside_effect()\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("side effect\n", captured_output);
}

void test_fn_return_value(void) {
    InterpretResult r = run_program(
        "fn square(x: int): int:\n    fetch x * x\nbark(square(5))\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("25\n", captured_output);
}

void test_fn_multiple_calls(void) {
    InterpretResult r = run_program(
        "fn double(x: int): int:\n    fetch x * 2\n"
        "bark(double(3))\nbark(double(7))\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("6\n14\n", captured_output);
}

/* ========== FUNC-03: Recursion ========== */

void test_fn_recursive_factorial(void) {
    InterpretResult r = run_program(
        "fn fact(n: int): int:\n"
        "    sniff n <= 1:\n"
        "        fetch 1\n"
        "    else:\n"
        "        fetch n * fact(n - 1)\n"
        "bark(fact(5))\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("120\n", captured_output);
}

void test_fn_recursive_fibonacci(void) {
    InterpretResult r = run_program(
        "fn fib(n: int): int:\n"
        "    sniff n <= 1:\n"
        "        fetch n\n"
        "    else:\n"
        "        fetch fib(n - 1) + fib(n - 2)\n"
        "bark(fib(10))\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("55\n", captured_output);
}

void test_fn_stack_overflow(void) {
    InterpretResult r = run_program(
        "fn boom():\n    boom()\nboom()\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r);
}

/* ========== Control flow end-to-end (with functions) ========== */

void test_sniff_esniff_else_end_to_end(void) {
    InterpretResult r = run_program(
        "sniff true:\n    bark(\"yes\")\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("yes\n", captured_output);
}

void test_loop_range_end_to_end(void) {
    InterpretResult r = run_program(
        "loop i in 1..4:\n    bark(i)\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("1\n2\n3\n", captured_output);
}

void test_loop_while_end_to_end(void) {
    InterpretResult r = run_program(
        "mut x: int = 5\nloop while x > 0:\n    bark(x)\n    x = x - 1\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("5\n4\n3\n2\n1\n", captured_output);
}

void test_sit_break_end_to_end(void) {
    InterpretResult r = run_program(
        "loop i in 0..10:\n"
        "    sniff i == 3:\n"
        "        sit\n"
        "    bark(i)\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("0\n1\n2\n", captured_output);
}

void test_stay_continue_end_to_end(void) {
    InterpretResult r = run_program(
        "loop i in 0..5:\n"
        "    sniff i == 2:\n"
        "        stay\n"
        "    bark(i)\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("0\n1\n3\n4\n", captured_output);
}

/* ========== FizzBuzz acceptance test ========== */

void test_fizzbuzz(void) {
    InterpretResult r = run_program(
        "fn fizzbuzz(n: int):\n"
        "    loop i in 1..n:\n"
        "        sniff i % 15 == 0:\n"
        "            bark(\"FizzBuzz\")\n"
        "        esniff i % 3 == 0:\n"
        "            bark(\"Fizz\")\n"
        "        esniff i % 5 == 0:\n"
        "            bark(\"Buzz\")\n"
        "        else:\n"
        "            bark(i)\n"
        "fizzbuzz(16)\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING(
        "1\n2\nFizz\n4\nBuzz\nFizz\n7\n8\nFizz\nBuzz\n11\nFizz\n13\n14\nFizzBuzz\n",
        captured_output
    );
}

/* ========== IO-03: F-string interpolation ========== */

void test_fstring_basic(void) {
    InterpretResult r = run_program(
        "let name: str = \"Pepper\"\nbark(f\"Hello, {name}!\")\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("Hello, Pepper!\n", captured_output);
}

void test_fstring_expression(void) {
    InterpretResult r = run_program(
        "let x: int = 42\nbark(f\"Value: {x + 1}\")\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("Value: 43\n", captured_output);
}

void test_fstring_multiple_parts(void) {
    InterpretResult r = run_program(
        "let a: int = 1\nlet b: int = 2\nbark(f\"{a} + {b} = {a + b}\")\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("1 + 2 = 3\n", captured_output);
}

void test_fstring_nested_method(void) {
    InterpretResult r = run_program(
        "let s: str = \"hello\"\nbark(f\"Length: {s.length()}\")\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("Length: 5\n", captured_output);
}

void test_fstring_bool_value(void) {
    InterpretResult r = run_program(
        "let v: bool = true\nbark(f\"Result: {v}\")\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("Result: true\n", captured_output);
}

void test_fstring_empty(void) {
    InterpretResult r = run_program("bark(f\"\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("\n", captured_output);
}

/* ========== DATA-02: String methods ========== */

void test_string_length(void) {
    InterpretResult r = run_program(
        "let s: str = \"hello\"\nbark(s.length())\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("5\n", captured_output);
}

void test_string_length_empty(void) {
    InterpretResult r = run_program(
        "let s: str = \"\"\nbark(s.length())\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("0\n", captured_output);
}

void test_string_contains_true(void) {
    InterpretResult r = run_program(
        "let s: str = \"hello world\"\nbark(s.contains(\"world\"))\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("true\n", captured_output);
}

void test_string_contains_false(void) {
    InterpretResult r = run_program(
        "let s: str = \"hello\"\nbark(s.contains(\"xyz\"))\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("false\n", captured_output);
}

void test_string_index_first(void) {
    InterpretResult r = run_program(
        "let s: str = \"hello\"\nbark(s[0])\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("h\n", captured_output);
}

void test_string_index_last(void) {
    InterpretResult r = run_program(
        "let s: str = \"hello\"\nbark(s[4])\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("o\n", captured_output);
}

void test_string_index_bounds_error(void) {
    InterpretResult r = run_program(
        "let s: str = \"hi\"\nbark(s[5])\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r);
}

void test_string_slice(void) {
    InterpretResult r = run_program(
        "let s: str = \"hello world\"\nbark(s.slice(0, 5))\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("hello\n", captured_output);
}

void test_string_slice_middle(void) {
    InterpretResult r = run_program(
        "let s: str = \"hello world\"\nbark(s.slice(6, 11))\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("world\n", captured_output);
}

void test_string_concat_vars(void) {
    InterpretResult r = run_program(
        "let a: str = \"hello \"\nlet b: str = \"world\"\nbark(a + b)\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("hello world\n", captured_output);
}

/* Regression test: OP_INVOKE with >255 constants in the chunk.
 * Before the fix, the method name constant index was stored as uint8_t,
 * silently truncating indices > 255 and invoking the wrong method name. */
void test_invoke_long_constant_overflow(void) {
    /* Build a program that creates 130 unique string variables (each adds
     * ~2 constants: the string literal + variable name), pushing the
     * constant pool well past 256 before a method call. */
    static char src[16384];
    int pos = 0;
    for (int i = 0; i < 130; i++) {
        pos += snprintf(src + pos, sizeof(src) - (size_t)pos,
                        "let v%d: str = \"value_%d\"\n", i, i);
    }
    /* Now invoke a method — this will need OP_INVOKE_LONG */
    pos += snprintf(src + pos, sizeof(src) - (size_t)pos,
                    "let target: str = \"hello world\"\n"
                    "bark(target.contains(\"world\"))\n");

    InterpretResult r = run_program(src);
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("true\n", captured_output);
}

/* ========== DATA-01: Arrays ========== */

void test_array_creation(void) {
    InterpretResult r = run_program("let nums: [int] = [1, 2, 3]\nbark(nums)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("[1, 2, 3]\n", captured_output);
}

void test_array_index(void) {
    InterpretResult r = run_program("let nums: [int] = [10, 20, 30]\nbark(nums[1])\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("20\n", captured_output);
}

void test_array_push(void) {
    InterpretResult r = run_program("mut nums: [int] = [1, 2]\nnums.push(3)\nbark(nums)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("[1, 2, 3]\n", captured_output);
}

void test_array_pop(void) {
    InterpretResult r = run_program("mut nums: [int] = [1, 2, 3]\nlet last: int = nums.pop()\nbark(last)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3\n", captured_output);
}

void test_array_length(void) {
    InterpretResult r = run_program("let nums: [int] = [1, 2, 3]\nbark(nums.length())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3\n", captured_output);
}

void test_array_empty(void) {
    InterpretResult r = run_program("let nums: [int] = []\nbark(nums.length())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("0\n", captured_output);
}

void test_array_index_out_of_bounds(void) {
    InterpretResult r = run_program("let nums: [int] = [1]\nbark(nums[5])\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r);
}

void test_array_type_error(void) {
    /* Checker should catch mixed types */
    InterpretResult r = run_program("let nums: [int] = [1, \"hello\"]\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

void test_array_index_negative(void) {
    InterpretResult r = run_program("let nums: [int] = [1]\nbark(nums[-1])\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r);
}

void test_string_split(void) {
    InterpretResult r = run_program("let s: str = \"a,b,c\"\nlet parts: [str] = s.split(\",\")\nbark(parts.length())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3\n", captured_output);
}

void test_array_join(void) {
    InterpretResult r = run_program("let parts: [str] = [\"hello\", \"world\"]\nbark(parts.join(\" \"))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("hello world\n", captured_output);
}

/* ========== FUNC-04: Closures ========== */

void test_closure_capture_read(void) {
    /* Nested function captures variable from enclosing scope (read only) */
    InterpretResult r = run_program(
        "fn outer(): int:\n"
        "    let x: int = 10\n"
        "    fn inner(): int:\n"
        "        fetch x + 5\n"
        "    fetch inner()\n"
        "bark(outer())\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("15\n", captured_output);
}

void test_closure_capture_mutate(void) {
    /* Closure mutates captured variable */
    InterpretResult r = run_program(
        "fn make_counter(): int:\n"
        "    mut count: int = 0\n"
        "    fn increment(): int:\n"
        "        count = count + 1\n"
        "        fetch count\n"
        "    bark(increment())\n"
        "    bark(increment())\n"
        "    bark(increment())\n"
        "    fetch 0\n"
        "make_counter()\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("1\n2\n3\n", captured_output);
}

void test_closure_transitive(void) {
    /* Variable captured from grandparent scope */
    InterpretResult r = run_program(
        "fn outer(): int:\n"
        "    let x: int = 42\n"
        "    fn middle(): int:\n"
        "        fn inner(): int:\n"
        "            fetch x\n"
        "        fetch inner()\n"
        "    fetch middle()\n"
        "bark(outer())\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("42\n", captured_output);
}

void test_closure_no_capture(void) {
    /* Functions with no captures work as before (0 upvalues) */
    InterpretResult r = run_program(
        "fn add(a: int, b: int): int:\n"
        "    fetch a + b\n"
        "bark(add(10, 20))\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("30\n", captured_output);
}

void test_existing_functions_still_work(void) {
    /* Verify factorial still works after closure transition */
    InterpretResult r = run_program(
        "fn fact(n: int): int:\n"
        "    sniff n <= 1:\n"
        "        fetch 1\n"
        "    else:\n"
        "        fetch n * fact(n - 1)\n"
        "bark(fact(6))\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("720\n", captured_output);
}

void test_closure_multiple_closures_same_variable(void) {
    /* Two closures capturing the same variable */
    InterpretResult r = run_program(
        "fn test_closures(): int:\n"
        "    mut x: int = 10\n"
        "    fn reader(): int:\n"
        "        fetch x\n"
        "    fn writer():\n"
        "        x = x + 5\n"
        "    bark(reader())\n"
        "    writer()\n"
        "    bark(reader())\n"
        "    fetch 0\n"
        "test_closures()\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("10\n15\n", captured_output);
}

/* ========== DATA-03: Breeds ========== */

void test_breed_basic(void) {
    InterpretResult r = run_program(
        "breed Dog:\n"
        "    name: str\n"
        "    age: int\n"
        "let dog: Dog = Dog(name: \"Rex\", age: 3)\n"
        "bark(dog.name)\n"
        "bark(dog.age)\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("Rex\n3\n", captured_output);
}

void test_breed_named_args_reorder(void) {
    InterpretResult r = run_program(
        "breed Point:\n"
        "    x: int\n"
        "    y: int\n"
        "let p: Point = Point(y: 20, x: 10)\n"
        "bark(p.x)\n"
        "bark(p.y)\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("10\n20\n", captured_output);
}

void test_breed_method(void) {
    InterpretResult r = run_program(
        "breed Dog:\n"
        "    name: str\n"
        "    age: int\n"
        "    trick greet(): str:\n"
        "        fetch f\"Woof! I'm {paw.name}\"\n"
        "let dog: Dog = Dog(name: \"Rex\", age: 3)\n"
        "bark(dog.greet())\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("Woof! I'm Rex\n", captured_output);
}

void test_breed_method_with_params(void) {
    InterpretResult r = run_program(
        "breed Counter:\n"
        "    value: int\n"
        "    trick add(n: int): int:\n"
        "        fetch paw.value + n\n"
        "let c: Counter = Counter(value: 10)\n"
        "bark(c.add(5))\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("15\n", captured_output);
}

void test_breed_field_set(void) {
    InterpretResult r = run_program(
        "breed Counter:\n"
        "    value: int\n"
        "mut c: Counter = Counter(value: 0)\n"
        "c.value = 42\n"
        "bark(c.value)\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("42\n", captured_output);
}

void test_breed_multiple_methods(void) {
    InterpretResult r = run_program(
        "breed Rect:\n"
        "    width: int\n"
        "    height: int\n"
        "    trick area(): int:\n"
        "        fetch paw.width * paw.height\n"
        "    trick perimeter(): int:\n"
        "        fetch 2 * (paw.width + paw.height)\n"
        "let r: Rect = Rect(width: 3, height: 4)\n"
        "bark(r.area())\n"
        "bark(r.perimeter())\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("12\n14\n", captured_output);
}

void test_breed_type_error_wrong_field(void) {
    /* Checker should catch unknown field name in construction */
    InterpretResult r = run_program(
        "breed Dog:\n"
        "    name: str\n"
        "    age: int\n"
        "let d: Dog = Dog(name: \"Rex\", weight: 30)\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

void test_breed_type_error_wrong_type(void) {
    /* Checker should catch wrong field type in construction */
    InterpretResult r = run_program(
        "breed Dog:\n"
        "    name: str\n"
        "    age: int\n"
        "let d: Dog = Dog(name: \"Rex\", age: \"three\")\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

void test_breed_print(void) {
    InterpretResult r = run_program(
        "breed Dog:\n"
        "    name: str\n"
        "    age: int\n"
        "let d: Dog = Dog(name: \"Rex\", age: 3)\n"
        "bark(d)\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("<Dog instance>\n", captured_output);
}

/* ========== Empty array inference E2E ========== */

void test_empty_array_passed_to_fn(void) {
    InterpretResult r = run_program(
        "fn sum(arr: [int]): int:\n"
        "    mut total: int = 0\n"
        "    loop i in 0..arr.length():\n"
        "        total = total + arr[i]\n"
        "    fetch total\n"
        "bark(sum([]))\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("0\n", captured_output);
}

void test_empty_array_returned_from_fn(void) {
    InterpretResult r = run_program(
        "fn empty(): [int]:\n"
        "    fetch []\n"
        "let arr: [int] = empty()\n"
        "bark(arr.length())\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("0\n", captured_output);
}

/* ========== First-class function types E2E ========== */

void test_fn_type_make_adder(void) {
    InterpretResult r = run_program(
        "fn make_adder(n: int): fn(int): int:\n"
        "    fn adder(x: int): int:\n"
        "        fetch x + n\n"
        "    fetch adder\n"
        "let add5: fn(int): int = make_adder(5)\n"
        "bark(add5(10))\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("15\n", captured_output);
}

void test_fn_type_higher_order(void) {
    InterpretResult r = run_program(
        "fn apply(f: fn(int): int, x: int): int:\n"
        "    fetch f(x)\n"
        "fn double(x: int): int:\n"
        "    fetch x * 2\n"
        "bark(apply(double, 5))\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("10\n", captured_output);
}

/* ========== IO-02: input() built-in ========== */

/* Helper: check if a program type-checks successfully (returns true) or fails (false). */
static bool type_checks_ok(const char* source) {
    Arena arena = arena_create(1024 * 1024);
    ParseResult pr = parse(source, &arena);
    if (pr.had_error) {
        arena_destroy(&arena);
        return false;
    }
    CheckResult cr = check(pr.program, source, &arena);
    arena_destroy(&arena);
    return !cr.had_error;
}

void test_input_checker_accepts_str(void) {
    /* input("Enter: ") should type-check successfully */
    bool ok = type_checks_ok("let name: str = input(\"Enter name: \")\nbark(name)\n");
    TEST_ASSERT_TRUE_MESSAGE(ok, "input(str) should type-check successfully");
}

void test_input_checker_rejects_int(void) {
    /* input(42) should produce a type error */
    bool ok = type_checks_ok("let name: str = input(42)\n");
    TEST_ASSERT_FALSE_MESSAGE(ok, "input(int) should produce a type error");
}

void test_input_checker_rejects_no_args(void) {
    /* input() with no arguments should produce a type error */
    bool ok = type_checks_ok("let name: str = input()\n");
    TEST_ASSERT_FALSE_MESSAGE(ok, "input() with no args should produce an error");
}

void test_input_returns_str_type(void) {
    /* The return value of input() should be str, so assigning to int should fail */
    bool ok = type_checks_ok("let x: int = input(\"prompt\")\n");
    TEST_ASSERT_FALSE_MESSAGE(ok, "input() return type (str) assigned to int should fail");
}

/* ========== IO-04: Module system (retrieve/from) ========== */

/* Helper: write a temp file with given content. */
static void write_temp_file(const char* path, const char* content) {
    FILE* f = fopen(path, "w");
    if (f != NULL) {
        fputs(content, f);
        fclose(f);
    }
}

/* Helper: run a program that uses file imports.
 * The main source is written to a temp .poodle file and run via the full pipeline.
 * This is needed because file module imports resolve relative to the importing file. */
static InterpretResult run_program_with_file_path(const char* source, const char* file_path) {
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
    InterpretResult result = vm_interpret(&vm, comp.function, source, file_path);
    capture_end();

    vm_free(&vm);

    return result;
}

void test_retrieve_from_file(void) {
    /* Create a module file with a simple variable */
    write_temp_file("test_mod_greeting.poodle", "let greeting: str = \"hello\"\n");

    /* Main program imports from the module */
    const char* src = "retrieve greeting from \"./test_mod_greeting.poodle\"\nbark(greeting)\n";
    InterpretResult r = run_program_with_file_path(src, "test_main.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("hello\n", captured_output);

    remove("test_mod_greeting.poodle");
}

void test_retrieve_function_from_file(void) {
    /* Create a module with a function */
    write_temp_file("test_mod_fn.poodle",
        "fn double(x: int): int:\n"
        "    fetch x * 2\n"
    );

    const char* src = "retrieve double from \"./test_mod_fn.poodle\"\nbark(double(21))\n";
    InterpretResult r = run_program_with_file_path(src, "test_main.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("42\n", captured_output);

    remove("test_mod_fn.poodle");
}

void test_retrieve_multiple_names(void) {
    /* Create a module with multiple exports */
    write_temp_file("test_mod_multi.poodle",
        "let x: int = 10\n"
        "let y: int = 20\n"
    );

    const char* src = "retrieve x, y from \"./test_mod_multi.poodle\"\nbark(x + y)\n";
    InterpretResult r = run_program_with_file_path(src, "test_main.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("30\n", captured_output);

    remove("test_mod_multi.poodle");
}

void test_retrieve_circular_import_detected(void) {
    /* File A imports B, file B imports A -> circular error. The checker's
     * module loading (added with local-module type resolution) detects the
     * cycle at type-check time, so this now surfaces as a compile error
     * rather than a VM runtime error. */
    write_temp_file("test_mod_a.poodle",
        "retrieve b_val from \"./test_mod_b.poodle\"\n"
        "let a_val: int = 1\n"
    );
    write_temp_file("test_mod_b.poodle",
        "retrieve a_val from \"./test_mod_a.poodle\"\n"
        "let b_val: int = 2\n"
    );

    const char* src = "retrieve a_val from \"./test_mod_a.poodle\"\nbark(a_val)\n";
    InterpretResult r = run_program_with_file_path(src, "test_main.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);

    remove("test_mod_a.poodle");
    remove("test_mod_b.poodle");
}

void test_retrieve_module_caching(void) {
    /* Module with a bark -- import twice, should only bark once (cached) */
    write_temp_file("test_mod_cache.poodle",
        "bark(\"loaded\")\n"
        "let val: int = 42\n"
    );

    const char* src =
        "retrieve val from \"./test_mod_cache.poodle\"\n"
        "bark(val)\n";
    InterpretResult r = run_program_with_file_path(src, "test_main.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    /* "loaded" from module + "42" from main */
    TEST_ASSERT_EQUAL_STRING("loaded\n42\n", captured_output);

    remove("test_mod_cache.poodle");
}

void test_retrieve_stdlib_math_abs(void) {
    /* retrieve abs from "math" should work now that stdlib modules are registered */
    const char* src = "retrieve abs from \"math\"\nbark(abs(-5))\n";
    InterpretResult r = run_program(src);
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("5\n", captured_output);
}

void test_retrieve_stdlib_math_max(void) {
    const char* src = "retrieve max from \"math\"\nbark(max(3, 7))\n";
    InterpretResult r = run_program(src);
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("7\n", captured_output);
}

void test_retrieve_stdlib_math_pi(void) {
    /* PI is a constant, not a function -- should be pushed as float directly */
    const char* src = "retrieve PI from \"math\"\nbark(PI)\n";
    InterpretResult r = run_program(src);
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    /* Verify output starts with "3.14" */
    TEST_ASSERT_TRUE_MESSAGE(
        strncmp(captured_output, "3.14", 4) == 0,
        "PI should start with 3.14");
}

void test_retrieve_stdlib_str_upper(void) {
    const char* src = "retrieve upper from \"str\"\nbark(upper(\"hello\"))\n";
    InterpretResult r = run_program(src);
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("HELLO\n", captured_output);
}

void test_retrieve_stdlib_str_to_int(void) {
    const char* src = "retrieve to_int from \"str\"\nbark(to_int(\"42\"))\n";
    InterpretResult r = run_program(src);
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("42\n", captured_output);
}

void test_retrieve_stdlib_io_roundtrip(void) {
    /* Write a temp file and read it back using io module */
    const char* src =
        "retrieve write_file, read_file from \"io\"\n"
        "write_file(\"test_io_roundtrip.tmp\", \"hello pup\")\n"
        "let content: str = read_file(\"test_io_roundtrip.tmp\")\n"
        "bark(content)\n";
    InterpretResult r = run_program(src);
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("hello pup\n", captured_output);
    remove("test_io_roundtrip.tmp");
}

void test_retrieve_stdlib_unknown_name_error(void) {
    /* Importing unknown name from stdlib should produce a compile error */
    const char* src = "retrieve foo from \"math\"\n";
    InterpretResult r = run_program(src);
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

void test_retrieve_extension_fallback(void) {
    /* Create a module without specifying extension in import path */
    write_temp_file("test_mod_ext.poodle",
        "let answer: int = 42\n"
    );

    const char* src = "retrieve answer from \"./test_mod_ext\"\nbark(answer)\n";
    InterpretResult r = run_program_with_file_path(src, "test_main.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("42\n", captured_output);

    remove("test_mod_ext.poodle");
}

void test_retrieve_nonexistent_module_error(void) {
    /* The checker's local-module resolution rejects missing modules at
     * type-check time, so this is a compile error now. */
    const char* src = "retrieve x from \"./nonexistent.poodle\"\n";
    InterpretResult r = run_program_with_file_path(src, "test_main.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

void test_retrieve_nonexistent_name_error(void) {
    write_temp_file("test_mod_noname.poodle",
        "let x: int = 1\n"
    );

    /* Importing a name the module does not export is caught by the
     * checker's local-module member validation at type-check time. */
    const char* src = "retrieve y from \"./test_mod_noname.poodle\"\n";
    InterpretResult r = run_program_with_file_path(src, "test_main.poodle");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);

    remove("test_mod_noname.poodle");
}

/* ========== DX-04: REPL / compile_repl ========== */

void test_compile_repl_expression_returns_value(void) {
    /* compile_repl should keep expression value as return value */
    Arena arena = arena_create(64 * 1024);
    ParseResult pr = parse("3 + 4\n", &arena);
    TEST_ASSERT_FALSE(pr.had_error);

    CompileResult comp = compile_repl(pr.program, "3 + 4\n");
    arena_destroy(&arena);
    TEST_ASSERT_FALSE(comp.had_error);

    /* Execute and check the return value */
    VM vm;
    vm_init(&vm);
    register_builtin_natives(&vm);
    register_all_stdlib();

    InterpretResult result = vm_interpret(&vm, comp.function, "3 + 4\n", "<test>");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);

    /* In REPL mode, the expression result is stored in last_result */
    TEST_ASSERT_TRUE(vm.has_last_result);
    TEST_ASSERT_TRUE(IS_INT(vm.last_result));
    TEST_ASSERT_EQUAL_INT64(7, AS_INT(vm.last_result));

    vm_free(&vm);
}

void test_compile_repl_string_expression(void) {
    /* compile_repl with string expression */
    Arena arena = arena_create(64 * 1024);
    ParseResult pr = parse("\"hello\"\n", &arena);
    TEST_ASSERT_FALSE(pr.had_error);

    CompileResult comp = compile_repl(pr.program, "\"hello\"\n");
    arena_destroy(&arena);
    TEST_ASSERT_FALSE(comp.had_error);

    VM vm;
    vm_init(&vm);
    register_builtin_natives(&vm);

    InterpretResult result = vm_interpret(&vm, comp.function, "\"hello\"\n", "<test>");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);

    TEST_ASSERT_TRUE(vm.has_last_result);
    TEST_ASSERT_TRUE(IS_OBJ(vm.last_result));
    TEST_ASSERT_TRUE(IS_STRING(vm.last_result));
    TEST_ASSERT_EQUAL_STRING("hello", AS_CSTRING(vm.last_result));

    vm_free(&vm);
}

void test_compile_repl_statement_returns_void(void) {
    /* Non-expression statements should return void sentinel (false) */
    Arena arena = arena_create(64 * 1024);
    ParseResult pr = parse("bark(42)\n", &arena);
    TEST_ASSERT_FALSE(pr.had_error);

    CheckResult cr = check(pr.program, "bark(42)\n", &arena);
    TEST_ASSERT_FALSE(cr.had_error);

    CompileResult comp = compile_repl(pr.program, "bark(42)\n");
    arena_destroy(&arena);
    TEST_ASSERT_FALSE(comp.had_error);

    VM vm;
    vm_init(&vm);
    register_builtin_natives(&vm);

    capture_start();
    InterpretResult result = vm_interpret(&vm, comp.function, "bark(42)\n", "<test>");
    capture_end();

    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);
    TEST_ASSERT_EQUAL_STRING("42\n", captured_output);

    /* bark is an expression stmt but treated specially -- void return */
    TEST_ASSERT_TRUE(vm.has_last_result);
    TEST_ASSERT_TRUE(IS_BOOL(vm.last_result));
    TEST_ASSERT_FALSE(AS_BOOL(vm.last_result));

    vm_free(&vm);
}

void test_repl_variable_persistence(void) {
    /* Variables defined in one REPL input should be accessible from the VM globals
     * in the next input. The globals table carries across vm_interpret calls. */
    VM vm;
    vm_init(&vm);
    register_builtin_natives(&vm);
    register_all_stdlib();

    /* First input: define a global variable.
     * In REPL mode without checker, we compile directly.
     * Since Pepper uses locals at top level, the variable is on the stack
     * and gets lost between vm_interpret calls. For REPL persistence,
     * we need globals. This test verifies the current compile_repl behavior. */

    /* Note: For v1 REPL, variables defined with let/mut are local to the
     * script function and don't persist across inputs. This is a known
     * limitation. bark() and native function calls DO persist via VM globals. */
    Arena arena1 = arena_create(64 * 1024);
    ParseResult pr1 = parse("3 * 7\n", &arena1);
    TEST_ASSERT_FALSE(pr1.had_error);
    CompileResult comp1 = compile_repl(pr1.program, "3 * 7\n");
    arena_destroy(&arena1);
    TEST_ASSERT_FALSE(comp1.had_error);

    InterpretResult r1 = vm_interpret(&vm, comp1.function, "3 * 7\n", "<test>");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);
    TEST_ASSERT_TRUE(vm.has_last_result);
    TEST_ASSERT_EQUAL_INT64(21, AS_INT(vm.last_result));

    /* Second input: another expression */
    Arena arena2 = arena_create(64 * 1024);
    ParseResult pr2 = parse("10 + 5\n", &arena2);
    TEST_ASSERT_FALSE(pr2.had_error);
    CompileResult comp2 = compile_repl(pr2.program, "10 + 5\n");
    arena_destroy(&arena2);
    TEST_ASSERT_FALSE(comp2.had_error);

    InterpretResult r2 = vm_interpret(&vm, comp2.function, "10 + 5\n", "<test>");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_TRUE(vm.has_last_result);
    TEST_ASSERT_EQUAL_INT64(15, AS_INT(vm.last_result));

    vm_free(&vm);
}

void test_normal_compile_still_pops_expression(void) {
    /* Regular compile() should still emit OP_POP for expression statements */
    Arena arena = arena_create(64 * 1024);
    ParseResult pr = parse("3 + 4\n", &arena);
    TEST_ASSERT_FALSE(pr.had_error);

    CompileResult comp = compile(pr.program, "3 + 4\n", false);
    arena_destroy(&arena);
    TEST_ASSERT_FALSE(comp.had_error);

    VM vm;
    vm_init(&vm);
    register_builtin_natives(&vm);

    InterpretResult result = vm_interpret(&vm, comp.function, "3 + 4\n", "<test>");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, result);

    /* Normal compile returns void sentinel */
    TEST_ASSERT_TRUE(vm.has_last_result);
    TEST_ASSERT_TRUE(IS_BOOL(vm.last_result));
    TEST_ASSERT_FALSE(AS_BOOL(vm.last_result));

    vm_free(&vm);
}

/* ========== DPARM-01..05: Default parameters ========== */

void test_default_param_basic(void) {
    InterpretResult r = run_program(
        "fn greet(name: str, greeting: str = \"Hello\"):\n"
        "    bark(f\"{greeting}, {name}\")\n"
        "greet(\"world\")\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("Hello, world\n", captured_output);
}

void test_default_param_override(void) {
    InterpretResult r = run_program(
        "fn greet(name: str, greeting: str = \"Hello\"):\n"
        "    bark(f\"{greeting}, {name}\")\n"
        "greet(\"world\", \"Hi\")\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("Hi, world\n", captured_output);
}

void test_default_param_multiple(void) {
    InterpretResult r = run_program(
        "fn add(a: int, b: int = 10, c: int = 20):\n"
        "    bark(a + b + c)\n"
        "add(1)\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("31\n", captured_output);
}

void test_default_param_named(void) {
    InterpretResult r = run_program(
        "fn f(a: int, b: int = 10, c: int = 20):\n"
        "    bark(a + b + c)\n"
        "f(1, c: 5)\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("16\n", captured_output);
}

void test_default_param_type_error(void) {
    InterpretResult r = run_program(
        "fn oops(x: int = \"wrong\"):\n"
        "    bark(x)\n"
        "oops()\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

void test_default_param_ordering_error(void) {
    InterpretResult r = run_program(
        "fn oops(a: int = 5, b: int):\n"
        "    bark(a + b)\n"
        "oops(1, 2)\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

void test_default_param_breed_method(void) {
    InterpretResult r = run_program(
        "breed Logger:\n"
        "    name: str\n"
        "    trick log(msg: str, level: str = \"INFO\"):\n"
        "        bark(f\"[{level}] {paw.name}: {msg}\")\n"
        "let logger: Logger = Logger(name: \"app\")\n"
        "logger.log(\"started\")\n"
        "logger.log(\"failed\", \"ERROR\")\n"
    );
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("[INFO] app: started\n[ERROR] app: failed\n", captured_output);
}

/* ========== REPL State Persistence Tests (Phase 15) ========== */

void test_repl_let_variable_persistence(void) {
    ReplSession s;
    repl_session_init(&s);

    InterpretResult r1 = repl_input_silent(&s, "let x = 42\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    InterpretResult r2 = repl_input(&s, "bark(x)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_EQUAL_STRING("42\n", captured_output);

    repl_session_free(&s);
}

void test_repl_mut_reassignment_across_inputs(void) {
    ReplSession s;
    repl_session_init(&s);

    InterpretResult r1 = repl_input_silent(&s, "mut x = 1\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    InterpretResult r2 = repl_input_silent(&s, "x = 99\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);

    InterpretResult r3 = repl_input(&s, "bark(x)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r3);
    TEST_ASSERT_EQUAL_STRING("99\n", captured_output);

    repl_session_free(&s);
}

void test_repl_function_persistence(void) {
    ReplSession s;
    repl_session_init(&s);

    InterpretResult r1 = repl_input_silent(&s, "fn add(a: int, b: int): int:\n    fetch a + b\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    InterpretResult r2 = repl_input(&s, "bark(add(1, 2))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_EQUAL_STRING("3\n", captured_output);

    repl_session_free(&s);
}

void test_repl_breed_persistence(void) {
    ReplSession s;
    repl_session_init(&s);

    InterpretResult r1 = repl_input_silent(&s,
        "breed Dog:\n"
        "    name: str\n"
        "    age: int\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    InterpretResult r2 = repl_input(&s, "let d = Dog(\"Rex\", 5)\nbark(d.name)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_EQUAL_STRING("Rex\n", captured_output);

    repl_session_free(&s);
}

void test_repl_breed_with_tricks(void) {
    ReplSession s;
    repl_session_init(&s);

    InterpretResult r1 = repl_input_silent(&s,
        "breed Cat:\n"
        "    name: str\n"
        "    trick greet(): str:\n"
        "        fetch \"Meow, I'm \" + paw.name\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    InterpretResult r2 = repl_input(&s,
        "let c = Cat(\"Whiskers\")\n"
        "bark(c.greet())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_EQUAL_STRING("Meow, I'm Whiskers\n", captured_output);

    repl_session_free(&s);
}

void test_repl_retrieve_persistence(void) {
    ReplSession s;
    repl_session_init(&s);

    InterpretResult r1 = repl_input_silent(&s, "retrieve sqrt from \"math\"\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    InterpretResult r2 = repl_input(&s, "bark(sqrt(4.0))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_EQUAL_STRING("2.0\n", captured_output);

    repl_session_free(&s);
}

void test_repl_immutable_assign_error(void) {
    ReplSession s;
    repl_session_init(&s);

    InterpretResult r1 = repl_input_silent(&s, "let x = 42\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Assigning to immutable should be a compile error */
    InterpretResult r2 = repl_input_silent(&s, "x = 99\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r2);

    repl_session_free(&s);
}

void test_repl_atomic_failure_recovery(void) {
    ReplSession s;
    repl_session_init(&s);

    InterpretResult r1 = repl_input_silent(&s, "let x = 42\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Bad input: reference undefined variable (compile error) */
    InterpretResult r2 = repl_input_silent(&s, "bark(undefined_var)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r2);

    /* Previous state should be intact */
    InterpretResult r3 = repl_input(&s, "bark(x)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r3);
    TEST_ASSERT_EQUAL_STRING("42\n", captured_output);

    repl_session_free(&s);
}

void test_repl_multiple_variables(void) {
    ReplSession s;
    repl_session_init(&s);

    repl_input_silent(&s, "let a = 10\n");
    repl_input_silent(&s, "let b = 20\n");
    repl_input_silent(&s, "let c = 30\n");

    InterpretResult r = repl_input(&s, "bark(a + b + c)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("60\n", captured_output);

    repl_session_free(&s);
}

void test_repl_function_calling_function(void) {
    ReplSession s;
    repl_session_init(&s);

    repl_input_silent(&s, "fn double(n: int): int:\n    fetch n * 2\n");
    repl_input_silent(&s, "fn quadruple(n: int): int:\n    fetch double(double(n))\n");

    InterpretResult r = repl_input(&s, "bark(quadruple(5))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("20\n", captured_output);

    repl_session_free(&s);
}

void test_repl_function_reads_global_variable(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Define a global variable */
    InterpretResult r1 = repl_input_silent(&s, "let x = 42\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Define a function that reads the global variable */
    InterpretResult r2 = repl_input_silent(&s, "fn foo(): int:\n    fetch x\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);

    /* Call the function and verify it returns the global's value */
    InterpretResult r3 = repl_input(&s, "bark(foo())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r3);
    TEST_ASSERT_EQUAL_STRING("42\n", captured_output);

    repl_session_free(&s);
}

/* ========== TYPE-01 through TYPE-04: REPL type checking ========== */

/* TYPE-01: Compile-time type errors in REPL */

void test_repl_type_error_int_string_mismatch(void) {
    ReplSession s;
    repl_session_init(&s);
    TEST_ASSERT_TRUE(repl_input_has_type_error(&s, "let x: int = \"hello\"\n"));
    repl_session_free(&s);
}

void test_repl_type_error_str_int_mismatch(void) {
    ReplSession s;
    repl_session_init(&s);
    TEST_ASSERT_TRUE(repl_input_has_type_error(&s, "let y: str = 42\n"));
    repl_session_free(&s);
}

void test_repl_valid_input_no_false_positive(void) {
    ReplSession s;
    repl_session_init(&s);
    InterpretResult r1 = repl_input_silent(&s, "let x: int = 42\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);
    InterpretResult r2 = repl_input(&s, "bark(x)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_EQUAL_STRING("42\n", captured_output);
    repl_session_free(&s);
}

/* TYPE-02: Cross-input variable/function/breed recognition */

void test_repl_cross_input_variable_recognition(void) {
    ReplSession s;
    repl_session_init(&s);
    InterpretResult r1 = repl_input_silent(&s, "let x: int = 42\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);
    InterpretResult r2 = repl_input(&s, "let y: int = x + 1\nbark(y)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_EQUAL_STRING("43\n", captured_output);
    repl_session_free(&s);
}

void test_repl_cross_input_function_recognition(void) {
    ReplSession s;
    repl_session_init(&s);
    InterpretResult r1 = repl_input_silent(&s, "fn add(a: int, b: int): int:\n    fetch a + b\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);
    InterpretResult r2 = repl_input(&s, "bark(add(10, 20))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_EQUAL_STRING("30\n", captured_output);
    repl_session_free(&s);
}

void test_repl_cross_input_breed_recognition(void) {
    ReplSession s;
    repl_session_init(&s);
    InterpretResult r1 = repl_input_silent(&s, "breed Dog:\n    name: str\n    age: int\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);
    InterpretResult r2 = repl_input(&s, "let d = Dog(\"Rex\", 3)\nbark(d.name)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_EQUAL_STRING("Rex\n", captured_output);
    repl_session_free(&s);
}

void test_repl_cross_input_mut_variable(void) {
    ReplSession s;
    repl_session_init(&s);
    InterpretResult r1 = repl_input_silent(&s, "mut counter: int = 0\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);
    InterpretResult r2 = repl_input_silent(&s, "counter = counter + 1\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    InterpretResult r3 = repl_input(&s, "bark(counter)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r3);
    TEST_ASSERT_EQUAL_STRING("1\n", captured_output);
    repl_session_free(&s);
}

/* TYPE-03: Function call signature validation across inputs */

void test_repl_cross_input_fn_wrong_arg_type(void) {
    ReplSession s;
    repl_session_init(&s);
    repl_input_silent(&s, "fn greet(name: str): str:\n    fetch \"Hi \" + name\n");
    TEST_ASSERT_TRUE(repl_input_has_type_error(&s, "greet(42)\n"));
    repl_session_free(&s);
}

void test_repl_cross_input_fn_wrong_arg_count(void) {
    ReplSession s;
    repl_session_init(&s);
    repl_input_silent(&s, "fn add(a: int, b: int): int:\n    fetch a + b\n");
    TEST_ASSERT_TRUE(repl_input_has_type_error(&s, "add(1)\n"));
    repl_session_free(&s);
}

void test_repl_stdlib_type_check(void) {
    ReplSession s;
    repl_session_init(&s);
    repl_input_silent(&s, "retrieve sqrt from \"math\"\n");
    /* sqrt expects float, passing string should be type error */
    TEST_ASSERT_TRUE(repl_input_has_type_error(&s, "sqrt(\"hello\")\n"));
    repl_session_free(&s);
}

/* TYPE-04: Breed field access validation across inputs */

void test_repl_cross_input_breed_nonexistent_field(void) {
    ReplSession s;
    repl_session_init(&s);
    repl_input_silent(&s, "breed Dog:\n    name: str\n    age: int\n");
    repl_input_silent(&s, "let d = Dog(\"Rex\", 3)\n");
    TEST_ASSERT_TRUE(repl_input_has_type_error(&s, "bark(d.nonexistent)\n"));
    repl_session_free(&s);
}

void test_repl_cross_input_breed_field_type_valid(void) {
    ReplSession s;
    repl_session_init(&s);
    repl_input_silent(&s, "breed Dog:\n    name: str\n    age: int\n");
    InterpretResult r = repl_input(&s, "let d = Dog(\"Rex\", 3)\nlet n: str = d.name\nbark(n)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("Rex\n", captured_output);
    repl_session_free(&s);
}

/* Atomic rejection: type error preserves previous state */

void test_repl_atomic_rejection_preserves_state(void) {
    ReplSession s;
    repl_session_init(&s);
    /* Good input: define x */
    InterpretResult r1 = repl_input_silent(&s, "let x: int = 42\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);
    /* Bad input: type error (should NOT corrupt state) */
    TEST_ASSERT_TRUE(repl_input_has_type_error(&s, "let nope: int = \"oops\"\n"));
    /* Good input: use x from first input */
    InterpretResult r3 = repl_input(&s, "bark(x)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r3);
    TEST_ASSERT_EQUAL_STRING("42\n", captured_output);
    repl_session_free(&s);
}

/* ========== PARITY-01: Runtime error rollback ========== */

/* After a runtime error, a variable defined in the failed input
 * must NOT be visible in subsequent inputs (VM globals rollback). */
void test_repl_runtime_error_rolls_back_new_global(void) {
    ReplSession s;
    repl_session_init(&s);
    /* Input 1 succeeds: define x */
    InterpretResult r1 = repl_input_silent(&s, "let x: int = 10\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);
    /* Input 2 fails at runtime: defines y THEN hits division by zero.
     * y should be rolled back from all three states. */
    InterpretResult r2 = repl_input_silent(&s, "let y: int = 1\nbark(1 / 0)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r2);
    /* Input 3: x from input 1 is still accessible */
    InterpretResult r3 = repl_input(&s, "bark(x)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r3);
    TEST_ASSERT_EQUAL_STRING("10\n", captured_output);
    repl_session_free(&s);
}

/* After a runtime error, a mut variable mutation from the failed
 * input is rolled back (the variable keeps its previous value). */
void test_repl_runtime_error_rolls_back_mut_reassignment(void) {
    ReplSession s;
    repl_session_init(&s);
    /* Input 1: define mutable variable */
    InterpretResult r1 = repl_input_silent(&s, "mut z: int = 100\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);
    /* Input 2: mutate z then crash -- z should be rolled back to 100 */
    InterpretResult r2 = repl_input_silent(&s, "z = 999\nbark(1 / 0)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r2);
    /* Input 3: z should still be 100 */
    InterpretResult r3 = repl_input(&s, "bark(z)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r3);
    TEST_ASSERT_EQUAL_STRING("100\n", captured_output);
    repl_session_free(&s);
}

/* After a runtime error, the next valid input executes correctly. */
void test_repl_runtime_error_recovery_next_input_works(void) {
    ReplSession s;
    repl_session_init(&s);
    /* Input 1 fails at runtime */
    InterpretResult r1 = repl_input_silent(&s, "let a: int = 1 / 0\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r1);
    /* Input 2 should work fine -- no state corruption */
    InterpretResult r2 = repl_input(&s, "bark(42)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_EQUAL_STRING("42\n", captured_output);
    repl_session_free(&s);
}

/* On INTERPRET_OK, snapshot is discarded and new globals persist. */
void test_repl_successful_input_globals_persist(void) {
    ReplSession s;
    repl_session_init(&s);
    /* Input 1 succeeds: define variable */
    InterpretResult r1 = repl_input_silent(&s, "let p: int = 77\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);
    /* Input 2 succeeds: use variable from input 1 */
    InterpretResult r2 = repl_input(&s, "bark(p)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_EQUAL_STRING("77\n", captured_output);
    repl_session_free(&s);
}

/* ========== PARITY-01 and PARITY-03: REPL parity and recovery ========== */

/* --- Closures (3 tests) --- */

void test_repl_parity_closure_single_input(void) {
    ReplSession s;
    repl_session_init(&s);

    InterpretResult r = repl_input(&s,
        "fn apply(f: fn(int): int, x: int): int:\n"
        "    fetch f(x)\n"
        "fn double(n: int): int:\n"
        "    fetch n * 2\n"
        "bark(apply(double, 5))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("10\n", captured_output);

    repl_session_free(&s);
}

void test_repl_parity_closure_cross_input(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Input 1: define closure factory */
    InterpretResult r1 = repl_input_silent(&s,
        "fn make_adder(n: int): fn(int): int:\n"
        "    fn adder(x: int): int:\n"
        "        fetch x + n\n"
        "    fetch adder\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Input 2: create closure */
    InterpretResult r2 = repl_input_silent(&s, "let add5: fn(int): int = make_adder(5)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);

    /* Input 3: call closure */
    InterpretResult r3 = repl_input(&s, "bark(add5(3))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r3);
    TEST_ASSERT_EQUAL_STRING("8\n", captured_output);

    repl_session_free(&s);
}

void test_repl_recovery_closure_runtime_error(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Good: define counter function */
    InterpretResult r1 = repl_input_silent(&s,
        "fn make_counter(): fn(): int:\n"
        "    mut count: int = 0\n"
        "    fn inc(): int:\n"
        "        count = count + 1\n"
        "        fetch count\n"
        "    fetch inc\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    InterpretResult r1b = repl_input_silent(&s, "let counter: fn(): int = make_counter()\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1b);

    /* Bad: runtime error */
    InterpretResult r2 = repl_input_silent(&s, "bark(1 / 0)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r2);

    /* Good: counter still callable */
    InterpretResult r3 = repl_input(&s, "bark(counter())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r3);
    TEST_ASSERT_EQUAL_STRING("1\n", captured_output);

    repl_session_free(&s);
}

/* --- Arrays (3 tests) --- */

void test_repl_parity_array_single_input(void) {
    ReplSession s;
    repl_session_init(&s);

    InterpretResult r = repl_input(&s,
        "mut nums: [int] = [1, 2, 3]\n"
        "nums.push(4)\n"
        "bark(nums[3])\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("4\n", captured_output);

    repl_session_free(&s);
}

void test_repl_parity_array_cross_input(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Input 1: define array */
    InterpretResult r1 = repl_input_silent(&s, "let arr: [int] = [10, 20, 30]\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Input 2: access element */
    InterpretResult r2 = repl_input(&s, "bark(arr[1])\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_EQUAL_STRING("20\n", captured_output);

    repl_session_free(&s);
}

void test_repl_recovery_array_runtime_error(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Good: define array */
    InterpretResult r1 = repl_input_silent(&s, "let arr: [int] = [1, 2, 3]\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Bad: out-of-bounds index */
    InterpretResult r2 = repl_input_silent(&s, "bark(arr[99])\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r2);

    /* Good: arr should still be [1, 2, 3] */
    InterpretResult r3 = repl_input(&s, "bark(arr[0])\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r3);
    TEST_ASSERT_EQUAL_STRING("1\n", captured_output);

    repl_session_free(&s);
}

/* --- Dicts (2 tests) --- */

void test_repl_parity_dict_single_input(void) {
    ReplSession s;
    repl_session_init(&s);

    InterpretResult r = repl_input(&s,
        "let d: dict[str, int] = {\"score\": 42}\n"
        "bark(d[\"score\"])\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("42\n", captured_output);

    repl_session_free(&s);
}

void test_repl_parity_dict_cross_input(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Input 1: define dict */
    InterpretResult r1 = repl_input_silent(&s,
        "let d: dict[str, int] = {\"x\": 10, \"y\": 20}\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Input 2: access key */
    InterpretResult r2 = repl_input(&s, "bark(d[\"y\"])\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_EQUAL_STRING("20\n", captured_output);

    repl_session_free(&s);
}

/* --- Sets (2 tests) --- */

void test_repl_parity_set_single_input(void) {
    ReplSession s;
    repl_session_init(&s);

    InterpretResult r = repl_input(&s,
        "let s2: set[int] = {1, 2, 3}\n"
        "bark(s2.has(2))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("true\n", captured_output);

    repl_session_free(&s);
}

void test_repl_parity_set_cross_input(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Input 1: define set */
    InterpretResult r1 = repl_input_silent(&s, "let s2: set[int] = {10, 20, 30}\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Input 2: check membership */
    InterpretResult r2 = repl_input(&s, "bark(s2.has(20))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_EQUAL_STRING("true\n", captured_output);

    repl_session_free(&s);
}

/* --- Tuples (1 test) --- */

void test_repl_parity_tuple_single_input(void) {
    ReplSession s;
    repl_session_init(&s);

    InterpretResult r = repl_input(&s,
        "let t = (1, \"hello\", true)\n"
        "bark(t[1])\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("hello\n", captured_output);

    repl_session_free(&s);
}

/* --- Matrices (1 test) --- */

void test_repl_parity_matrix_single_input(void) {
    ReplSession s;
    repl_session_init(&s);

    InterpretResult r = repl_input(&s,
        "let m: matrix = [[1, 2], [3, 4]]\n"
        "bark(m.get(0, 1))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("2.0\n", captured_output);

    repl_session_free(&s);
}

/* --- Breed fields+tricks (3 tests) --- */

void test_repl_parity_breed_fields_cross_input(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Input 1: define breed */
    InterpretResult r1 = repl_input_silent(&s,
        "breed Point:\n"
        "    x: int\n"
        "    y: int\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Input 2: instantiate */
    InterpretResult r2 = repl_input_silent(&s,
        "let p = Point(10, 20)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);

    /* Input 3: access field */
    InterpretResult r3 = repl_input(&s, "bark(p.x)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r3);
    TEST_ASSERT_EQUAL_STRING("10\n", captured_output);

    repl_session_free(&s);
}

void test_repl_parity_breed_tricks_cross_input(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Input 1: define breed with trick */
    InterpretResult r1 = repl_input_silent(&s,
        "breed Greeter:\n"
        "    name: str\n"
        "    trick hello(): str:\n"
        "        fetch \"Hi, \" + paw.name\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Input 2: instantiate and call trick */
    InterpretResult r2 = repl_input(&s,
        "let g = Greeter(\"Pepper\")\n"
        "bark(g.hello())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_EQUAL_STRING("Hi, Pepper\n", captured_output);

    repl_session_free(&s);
}

void test_repl_recovery_breed_runtime_error(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Good: define breed */
    InterpretResult r1 = repl_input_silent(&s,
        "breed Dog:\n"
        "    name: str\n"
        "    age: int\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Bad: runtime error */
    InterpretResult r2 = repl_input_silent(&s, "bark(1 / 0)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r2);

    /* Good: breed still instantiable */
    InterpretResult r3 = repl_input(&s,
        "let d = Dog(\"Rex\", 3)\n"
        "bark(d.name)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r3);
    TEST_ASSERT_EQUAL_STRING("Rex\n", captured_output);

    repl_session_free(&s);
}

/* --- Breed inheritance (2 tests) --- */

void test_repl_parity_breed_inheritance_cross_input(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Input 1: define parent breed */
    InterpretResult r1 = repl_input_silent(&s,
        "breed Animal:\n"
        "    name: str\n"
        "    trick speak(): str:\n"
        "        fetch \"...\"\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Input 2: define child breed */
    InterpretResult r2 = repl_input_silent(&s,
        "breed Cat extends Animal:\n"
        "    color: str\n"
        "    override trick speak(): str:\n"
        "        fetch \"Meow!\"\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);

    /* Input 3: instantiate child and use inherited field + overridden trick */
    InterpretResult r3 = repl_input(&s,
        "let c = Cat(\"Whiskers\", \"orange\")\n"
        "bark(c.name)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r3);
    TEST_ASSERT_EQUAL_STRING("Whiskers\n", captured_output);

    repl_session_free(&s);
}

void test_repl_parity_breed_super_cross_input(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Input 1: define parent breed */
    InterpretResult r1 = repl_input_silent(&s,
        "breed Base:\n"
        "    val: int\n"
        "    trick describe(): str:\n"
        "        fetch \"base\"\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Input 2: define child with override calling super */
    InterpretResult r2 = repl_input_silent(&s,
        "breed Derived extends Base:\n"
        "    extra: int\n"
        "    override trick describe(): str:\n"
        "        fetch super.describe() + \"-derived\"\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);

    /* Input 3: instantiate and call overridden trick */
    InterpretResult r3 = repl_input(&s,
        "let d = Derived(42, 99)\n"
        "bark(d.describe())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r3);
    TEST_ASSERT_EQUAL_STRING("base-derived\n", captured_output);

    repl_session_free(&s);
}

/* --- Pattern matching dig/bone (3 tests) --- */

void test_repl_parity_pattern_value_single_input(void) {
    ReplSession s;
    repl_session_init(&s);

    InterpretResult r = repl_input(&s,
        "let x: int = 2\n"
        "dig x:\n"
        "    bone 1:\n"
        "        bark(\"one\")\n"
        "    bone 2:\n"
        "        bark(\"two\")\n"
        "    else:\n"
        "        bark(\"other\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("two\n", captured_output);

    repl_session_free(&s);
}

void test_repl_parity_pattern_type_single_input(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Simple dig with value pattern and else fallthrough */
    InterpretResult r = repl_input(&s,
        "let x: int = 99\n"
        "dig x:\n"
        "    bone 1:\n"
        "        bark(\"one\")\n"
        "    else:\n"
        "        bark(\"matched else\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("matched else\n", captured_output);

    repl_session_free(&s);
}

void test_repl_parity_pattern_guard_single_input(void) {
    ReplSession s;
    repl_session_init(&s);

    InterpretResult r = repl_input(&s,
        "let x: int = 15\n"
        "dig x:\n"
        "    bone n when n > 10:\n"
        "        bark(\"big\")\n"
        "    else:\n"
        "        bark(\"small\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("big\n", captured_output);

    repl_session_free(&s);
}

/* --- Modules retrieve (2 tests) --- */

void test_repl_parity_retrieve_cross_input(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Input 1: retrieve math */
    InterpretResult r1 = repl_input_silent(&s, "retrieve sqrt from \"math\"\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Input 2: use sqrt */
    InterpretResult r2 = repl_input(&s, "bark(sqrt(4.0))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_EQUAL_STRING("2.0\n", captured_output);

    repl_session_free(&s);
}

void test_repl_parity_retrieve_str_cross_input(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Input 1: retrieve abs from math */
    InterpretResult r1 = repl_input_silent(&s, "retrieve abs from \"math\"\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Input 2: use abs across inputs (abs takes float, returns float) */
    InterpretResult r2 = repl_input(&s, "bark(abs(-7.0))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_EQUAL_STRING("7.0\n", captured_output);

    repl_session_free(&s);
}

/* --- Default parameters (2 tests) --- */

void test_repl_parity_default_param_cross_input(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Input 1: define fn with default param */
    InterpretResult r1 = repl_input_silent(&s,
        "fn greet(name: str, greeting: str = \"Hello\"):\n"
        "    bark(f\"{greeting}, {name}\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Input 2: call with default, then with override */
    InterpretResult r2 = repl_input(&s,
        "greet(\"world\")\n"
        "greet(\"world\", \"Hi\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_EQUAL_STRING("Hello, world\nHi, world\n", captured_output);

    repl_session_free(&s);
}

void test_repl_recovery_default_param_runtime_error(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Good: define fn with default */
    InterpretResult r1 = repl_input_silent(&s,
        "fn divider(a: int, b: int = 1): int:\n"
        "    fetch a / b\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Bad: runtime error (division by zero) */
    InterpretResult r2 = repl_input_silent(&s, "bark(divider(10, 0))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r2);

    /* Good: fn still callable with default */
    InterpretResult r3 = repl_input(&s, "bark(divider(42))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r3);
    TEST_ASSERT_EQUAL_STRING("42\n", captured_output);

    repl_session_free(&s);
}

/* --- For loops range+while (2 tests) --- */

void test_repl_parity_loop_range_single_input(void) {
    ReplSession s;
    repl_session_init(&s);

    InterpretResult r = repl_input(&s,
        "mut total: int = 0\n"
        "loop i in 1..4:\n"
        "    total = total + i\n"
        "bark(total)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("6\n", captured_output);

    repl_session_free(&s);
}

void test_repl_parity_loop_while_single_input(void) {
    ReplSession s;
    repl_session_init(&s);

    InterpretResult r = repl_input(&s,
        "mut i: int = 0\n"
        "loop while i < 3:\n"
        "    i = i + 1\n"
        "bark(i)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3\n", captured_output);

    repl_session_free(&s);
}

/* --- Nested control flow (1 test) --- */

void test_repl_parity_nested_control_single_input(void) {
    ReplSession s;
    repl_session_init(&s);

    InterpretResult r = repl_input(&s,
        "fn classify(n: int): str:\n"
        "    loop i in 0..n:\n"
        "        sniff i % 2 == 0:\n"
        "            bark(f\"{i} even\")\n"
        "    fetch \"done\"\n"
        "bark(classify(4))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("0 even\n2 even\ndone\n", captured_output);

    repl_session_free(&s);
}

/* --- String methods (2 tests) --- */

void test_repl_parity_string_methods_single_input(void) {
    ReplSession s;
    repl_session_init(&s);

    InterpretResult r = repl_input(&s,
        "bark(\"hello\".length())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("5\n", captured_output);

    repl_session_free(&s);
}

void test_repl_parity_string_methods_cross_input(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Input 1: define string var */
    InterpretResult r1 = repl_input_silent(&s, "let msg: str = \"hello world\"\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Input 2: call method on it */
    InterpretResult r2 = repl_input(&s, "bark(msg.contains(\"world\"))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_EQUAL_STRING("true\n", captured_output);

    repl_session_free(&s);
}

/* --- Error message quality PARITY-03 (2 tests) --- */

void test_repl_parity03_runtime_error_returns_runtime_error(void) {
    ReplSession s;
    repl_session_init(&s);

    InterpretResult r = repl_input_silent(&s, "bark(1 / 0)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r);

    repl_session_free(&s);
}

void test_repl_parity03_multiple_inputs_after_runtime_error(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Input 1: runtime error */
    InterpretResult r1 = repl_input_silent(&s, "bark(1 / 0)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r1);

    /* Input 2: valid input succeeds */
    InterpretResult r2 = repl_input(&s, "bark(42)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);
    TEST_ASSERT_EQUAL_STRING("42\n", captured_output);

    /* Input 3: another valid input succeeds */
    InterpretResult r3 = repl_input(&s, "bark(\"ok\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r3);
    TEST_ASSERT_EQUAL_STRING("ok\n", captured_output);

    repl_session_free(&s);
}

/* --- Recovery general (3 tests) --- */

void test_repl_recovery_mut_reassignment_rollback(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Good: define mut x */
    InterpretResult r1 = repl_input_silent(&s, "mut x: int = 1\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Bad: reassign x then crash -- x should be rolled back to 1 */
    InterpretResult r2 = repl_input_silent(&s, "x = 99\nbark(1 / 0)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r2);

    /* Good: x should still be 1 */
    InterpretResult r3 = repl_input(&s, "bark(x)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r3);
    TEST_ASSERT_EQUAL_STRING("1\n", captured_output);

    repl_session_free(&s);
}

void test_repl_recovery_new_global_rollback(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Good: define y */
    InterpretResult r1 = repl_input_silent(&s, "let y: int = 10\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Bad: define z then crash -- z should not exist after rollback */
    InterpretResult r2 = repl_input_silent(&s, "let z: int = 20\nbark(1 / 0)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r2);

    /* Good: y still accessible */
    InterpretResult r3 = repl_input(&s, "bark(y)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r3);
    TEST_ASSERT_EQUAL_STRING("10\n", captured_output);

    repl_session_free(&s);
}

void test_repl_recovery_sequence_multiple_errors(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Good 1: define a */
    InterpretResult r1 = repl_input_silent(&s, "let a: int = 1\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Bad 1: runtime error */
    InterpretResult r2 = repl_input_silent(&s, "bark(1 / 0)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r2);

    /* Good 2: define b */
    InterpretResult r3 = repl_input_silent(&s, "let b: int = 2\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r3);

    /* Bad 2: another runtime error */
    InterpretResult r4 = repl_input_silent(&s, "bark(1 / 0)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r4);

    /* Good 3: both a and b still accessible */
    InterpretResult r5 = repl_input(&s, "bark(a + b)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r5);
    TEST_ASSERT_EQUAL_STRING("3\n", captured_output);

    repl_session_free(&s);
}

/* ========== Error handling: result[T] / maybe[T] ========== */

void test_eh_result_ok_dig(void) {
    InterpretResult r = run_program(
        "let res: result[int] = ok(42)\n"
        "dig res:\n"
        "    bone ok(n):\n"
        "        bark(f\"ok {n}\")\n"
        "    bone err(m):\n"
        "        bark(f\"err {m}\")\n"
        "    else:\n"
        "        bark(\"x\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("ok 42\n", captured_output);
}

void test_eh_result_err_dig(void) {
    InterpretResult r = run_program(
        "let res: result[int] = err(\"boom\")\n"
        "dig res:\n"
        "    bone ok(n):\n"
        "        bark(f\"ok {n}\")\n"
        "    bone err(m):\n"
        "        bark(f\"err {m}\")\n"
        "    else:\n"
        "        bark(\"x\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("err boom\n", captured_output);
}

void test_eh_snag_propagates_err(void) {
    InterpretResult r = run_program(
        "fn parse_pos(x: int): result[int]:\n"
        "    sniff x < 0:\n"
        "        fetch err(\"negative\")\n"
        "    fetch ok(x)\n"
        "fn dbl(x: int): result[int]:\n"
        "    let v: int = parse_pos(x) snag\n"
        "    fetch ok(v * 2)\n"
        "dig dbl(-3):\n"
        "    bone ok(n):\n"
        "        bark(f\"ok {n}\")\n"
        "    bone err(m):\n"
        "        bark(f\"err {m}\")\n"
        "    else:\n"
        "        bark(\"x\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("err negative\n", captured_output);
}

void test_eh_snag_passes_ok(void) {
    InterpretResult r = run_program(
        "fn parse_pos(x: int): result[int]:\n"
        "    sniff x < 0:\n"
        "        fetch err(\"negative\")\n"
        "    fetch ok(x)\n"
        "fn dbl(x: int): result[int]:\n"
        "    let v: int = parse_pos(x) snag\n"
        "    fetch ok(v * 2)\n"
        "dig dbl(10):\n"
        "    bone ok(n):\n"
        "        bark(f\"ok {n}\")\n"
        "    bone err(m):\n"
        "        bark(f\"err {m}\")\n"
        "    else:\n"
        "        bark(\"x\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("ok 20\n", captured_output);
}

void test_eh_maybe_or_else_present(void) {
    InterpretResult r = run_program(
        "let m: maybe[int] = something(7)\n"
        "bark(m or else 0)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("7\n", captured_output);
}

void test_eh_maybe_or_else_absent(void) {
    InterpretResult r = run_program(
        "let m: maybe[int] = nothing\n"
        "bark(m or else -1)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("-1\n", captured_output);
}

void test_eh_maybe_dig_nothing(void) {
    InterpretResult r = run_program(
        "let m: maybe[int] = nothing\n"
        "dig m:\n"
        "    bone something(v):\n"
        "        bark(f\"some {v}\")\n"
        "    bone nothing:\n"
        "        bark(\"none\")\n"
        "    else:\n"
        "        bark(\"x\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("none\n", captured_output);
}

void test_eh_try_int_snag_chain(void) {
    InterpretResult r = run_program(
        "retrieve try_int from \"str\"\n"
        "fn add_strs(a: str, b: str): result[int]:\n"
        "    let x: int = try_int(a) snag\n"
        "    let y: int = try_int(b) snag\n"
        "    fetch ok(x + y)\n"
        "dig add_strs(\"10\", \"32\"):\n"
        "    bone ok(n):\n"
        "        bark(f\"sum {n}\")\n"
        "    bone err(m):\n"
        "        bark(f\"err {m}\")\n"
        "    else:\n"
        "        bark(\"x\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("sum 42\n", captured_output);
}

void test_eh_try_int_invalid_propagates(void) {
    InterpretResult r = run_program(
        "retrieve try_int from \"str\"\n"
        "fn add_strs(a: str, b: str): result[int]:\n"
        "    let x: int = try_int(a) snag\n"
        "    let y: int = try_int(b) snag\n"
        "    fetch ok(x + y)\n"
        "dig add_strs(\"10\", \"oops\"):\n"
        "    bone ok(n):\n"
        "        bark(f\"sum {n}\")\n"
        "    bone err(m):\n"
        "        bark(\"got error\")\n"
        "    else:\n"
        "        bark(\"x\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("got error\n", captured_output);
}

void test_eh_nested_result(void) {
    InterpretResult r = run_program(
        "let rr: result[result[int]] = ok(ok(5))\n"
        "dig rr:\n"
        "    bone ok(inner):\n"
        "        dig inner:\n"
        "            bone ok(n):\n"
        "                bark(f\"n {n}\")\n"
        "            bone err(m):\n"
        "                bark(m)\n"
        "            else:\n"
        "                bark(\"x\")\n"
        "    bone err(m):\n"
        "        bark(m)\n"
        "    else:\n"
        "        bark(\"x\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("n 5\n", captured_output);
}

void test_eh_dict_find_maybe(void) {
    InterpretResult r = run_program(
        "let scores: dict[str, int] = {\"ada\": 10}\n"
        "bark(scores.find(\"ada\") or else -1)\n"
        "bark(scores.find(\"carol\") or else -1)\n"
        "dig scores.find(\"carol\"):\n"
        "    bone something(v):\n"
        "        bark(f\"got {v}\")\n"
        "    bone nothing:\n"
        "        bark(\"absent\")\n"
        "    else:\n"
        "        bark(\"x\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("10\n-1\nabsent\n", captured_output);
}

/* Backward-compat: 'result' and 'maybe' still work as ordinary identifiers. */
void test_eh_result_identifier_compat(void) {
    InterpretResult r = run_program(
        "mut result: [int] = [10, 20]\n"
        "result.push(30)\n"
        "let maybe: int = result[2]\n"
        "bark(maybe)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("30\n", captured_output);
}

/* Type errors are caught at compile time. */
void test_eh_ok_wrong_type_rejected(void) {
    InterpretResult r = run_program("let res: result[int] = ok(\"str\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

void test_eh_dig_result_missing_arm_rejected(void) {
    InterpretResult r = run_program(
        "let res: result[int] = ok(1)\n"
        "dig res:\n"
        "    bone ok(n):\n"
        "        bark(n)\n"
        "    else:\n"
        "        bark(\"x\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

void test_eh_snag_outside_result_fn_rejected(void) {
    InterpretResult r = run_program(
        "fn f(): int:\n"
        "    let res: result[int] = ok(1)\n"
        "    fetch res snag\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

/* Soundness: a stdlib safe-variant's result[T] return is enforced in FILE mode,
 * not just the REPL (regression for the register-order checker hole). */
void test_eh_stdlib_result_type_enforced(void) {
    InterpretResult r = run_program(
        "retrieve try_int from \"str\"\n"
        "let n: int = try_int(\"42\")\n"  /* try_int returns result[int], not int */
        "bark(n)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

/* Soundness: a plain stdlib return type is also enforced in file mode. */
void test_eh_stdlib_plain_type_enforced(void) {
    InterpretResult r = run_program(
        "retrieve upper from \"str\"\n"
        "let b: bool = upper(\"hi\")\n"   /* upper returns str, not bool */
        "bark(b)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

/* A correctly-typed stdlib safe variant still type-checks in file mode. */
void test_eh_stdlib_result_correct_ok(void) {
    InterpretResult r = run_program(
        "retrieve try_int from \"str\"\n"
        "let res: result[int] = try_int(\"42\")\n"
        "dig res:\n"
        "    bone ok(n):\n"
        "        bark(n)\n"
        "    bone err(m):\n"
        "        bark(m)\n"
        "    else:\n"
        "        bark(\"x\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("42\n", captured_output);
}

void test_eh_duplicate_ok_arm_rejected(void) {
    InterpretResult r = run_program(
        "let res: result[int] = ok(1)\n"
        "dig res:\n"
        "    bone ok(n):\n"
        "        bark(n)\n"
        "    bone ok(m):\n"
        "        bark(m)\n"
        "    bone err(e):\n"
        "        bark(e)\n"
        "    else:\n"
        "        bark(\"x\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

void test_eh_duplicate_nothing_arm_rejected(void) {
    InterpretResult r = run_program(
        "let m: maybe[int] = nothing\n"
        "dig m:\n"
        "    bone something(v):\n"
        "        bark(v)\n"
        "    bone nothing:\n"
        "        bark(\"a\")\n"
        "    bone nothing:\n"
        "        bark(\"b\")\n"
        "    else:\n"
        "        bark(\"x\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

/* ========== Pipe operator |> ========== */

void test_pipe_basic_thread(void) {
    InterpretResult r = run_program(
        "fn double(x: int): int:\n"
        "    fetch x * 2\n"
        "bark(5 |> double)\n");        /* double(5) */
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("10\n", captured_output);
}

void test_pipe_prepends_first_arg(void) {
    InterpretResult r = run_program(
        "fn add(a: int, b: int): int:\n"
        "    fetch a + b\n"
        "bark(3 |> add(4))\n");        /* add(3, 4) */
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("7\n", captured_output);
}

void test_pipe_chain(void) {
    InterpretResult r = run_program(
        "fn double(x: int): int:\n"
        "    fetch x * 2\n"
        "bark(5 |> double |> double)\n");  /* double(double(5)) */
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("20\n", captured_output);
}

void test_pipe_into_stdlib_member(void) {
    InterpretResult r = run_program(
        "retrieve trim from \"str\"\n"
        "bark(\"  hi  \" |> trim)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("hi\n", captured_output);
}

void test_pipe_trailing_operator(void) {
    InterpretResult r = run_program(
        "fn double(x: int): int:\n"
        "    fetch x * 2\n"
        "bark(5 |> double == 10)\n");   /* (5 |> double) == 10 */
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("true\n", captured_output);
}

/* Pipe composes with error handling: snag stays outermost. */
void test_pipe_with_snag(void) {
    InterpretResult r = run_program(
        "retrieve trim, try_int from \"str\"\n"
        "fn parse_doubled(s: str): result[int]:\n"
        "    let n: int = s |> trim |> try_int snag\n"
        "    fetch ok(n * 2)\n"
        "dig parse_doubled(\"  21  \"):\n"
        "    bone ok(v):\n"
        "        bark(f\"doubled {v}\")\n"
        "    bone err(m):\n"
        "        bark(f\"err {m}\")\n"
        "    else:\n"
        "        bark(\"x\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("doubled 42\n", captured_output);
}

/* The threaded value is positional (slot 0); a following named arg stays aligned
 * with its name -- the design's "one real correctness risk". */
void test_pipe_named_arg_alignment(void) {
    InterpretResult r = run_program(
        "fn label(prefix: str, n: int, sep: str): str:\n"
        "    fetch f\"{prefix}{sep}{n}\"\n"
        "bark(\"count\" |> label(5, sep: \": \"))\n");  /* label(\"count\", 5, sep: \": \") */
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("count: 5\n", captured_output);
}

/* Regression: bitwise | is untouched by the |> lexer change. */
void test_pipe_bitwise_or_preserved(void) {
    InterpretResult r = run_program("bark(12 | 10)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("14\n", captured_output);
}

/* A non-call/name on the right of |> is a parse (compile) error. */
void test_pipe_err_rhs_rejected(void) {
    InterpretResult r = run_program("bark(5 |> 3)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

/* ========== Math module additions: gcd / lcm / factorial / hypot ========== */

void test_math_gcd_lcm(void) {
    InterpretResult r = run_program(
        "retrieve gcd, lcm from \"math\"\n"
        "bark(gcd(48, 36))\n"   /* 12 */
        "bark(lcm(4, 6))\n");   /* 12 */
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("12\n12\n", captured_output);
}

void test_math_gcd_edges(void) {
    InterpretResult r = run_program(
        "retrieve gcd from \"math\"\n"
        "bark(gcd(0, 7))\n"     /* 7 */
        "bark(gcd(-12, 8))\n"); /* 4 (sign-independent) */
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("7\n4\n", captured_output);
}

void test_math_factorial(void) {
    InterpretResult r = run_program(
        "retrieve factorial from \"math\"\n"
        "bark(factorial(0))\n"  /* 1 */
        "bark(factorial(6))\n");/* 720 */
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("1\n720\n", captured_output);
}

void test_math_factorial_negative_guarded(void) {
    /* factorial(-1) reports a native error (to stderr) and returns the 0 default
     * without crashing -- the stdlib's non-fatal native-error convention. */
    InterpretResult r = run_program(
        "retrieve factorial from \"math\"\n"
        "bark(factorial(-1))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("0\n", captured_output);
}

void test_math_hypot(void) {
    InterpretResult r = run_program(
        "retrieve hypot from \"math\"\n"
        "bark(hypot(3.0, 4.0))\n");  /* 5.0 */
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("5.0\n", captured_output);
}

/* gcd/lcm/factorial are int-typed: a float argument is a compile error. */
void test_math_gcd_float_rejected(void) {
    InterpretResult r = run_program(
        "retrieve gcd from \"math\"\n"
        "bark(gcd(4.0, 6.0))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

/* ========== Arrow lambdas (anonymous functions) ========== */

void test_lambda_assign_and_call(void) {
    InterpretResult r = run_program(
        "let double: fn(int): int = fn(x: int): int => x * 2\n"
        "bark(double(5))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("10\n", captured_output);
}

void test_lambda_higher_order(void) {
    InterpretResult r = run_program(
        "fn apply(f: fn(int): int, x: int): int:\n"
        "    fetch f(x)\n"
        "bark(apply(fn(y: int): int => y + 1, 10))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("11\n", captured_output);
}

void test_lambda_closure_capture(void) {
    InterpretResult r = run_program(
        "let n: int = 100\n"
        "let addn: fn(int): int = fn(x: int): int => x + n\n"
        "bark(addn(5))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("105\n", captured_output);
}

void test_lambda_returned_from_fn(void) {
    InterpretResult r = run_program(
        "fn make_adder(n: int): fn(int): int:\n"
        "    fetch fn(x: int): int => x + n\n"
        "let add10: fn(int): int = make_adder(10)\n"
        "bark(add10(7))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("17\n", captured_output);
}

void test_lambda_two_params(void) {
    InterpretResult r = run_program(
        "let add: fn(int, int): int = fn(a: int, b: int): int => a + b\n"
        "bark(add(3, 4))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("7\n", captured_output);
}

/* A lambda body that violates its declared return type is a compile error. */
void test_lambda_return_type_enforced(void) {
    InterpretResult r = run_program(
        "let f: fn(int): int = fn(x: int): int => \"nope\"\n"
        "bark(f(1))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

/* ========== Array methods: count / unique ========== */

void test_arr_count(void) {
    InterpretResult r = run_program(
        "let nums: [int] = [3, 1, 3, 2, 3]\n"
        "bark(nums.count(3))\n"   /* 3 */
        "bark(nums.count(9))\n"); /* 0 */
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3\n0\n", captured_output);
}

void test_arr_unique(void) {
    InterpretResult r = run_program(
        "let nums: [int] = [3, 1, 3, 2, 1]\n"
        "bark(nums.unique())\n");   /* first-seen order preserved */
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("[3, 1, 2]\n", captured_output);
}

void test_arr_unique_strings(void) {
    InterpretResult r = run_program(
        "let words: [str] = [\"a\", \"b\", \"a\", \"c\"]\n"
        "bark(words.unique())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("[\"a\", \"b\", \"c\"]\n", captured_output);
}

/* count's argument must match the element type. */
void test_arr_count_type_enforced(void) {
    InterpretResult r = run_program(
        "let nums: [int] = [1, 2, 3]\n"
        "bark(nums.count(\"x\"))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

/* ========== String methods: count / reverse / char_at ========== */

void test_str_count(void) {
    InterpretResult r = run_program(
        "bark(\"hello world\".count(\"o\"))\n"   /* 2 */
        "bark(\"aaa\".count(\"aa\"))\n");        /* 1, non-overlapping */
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("2\n1\n", captured_output);
}

void test_str_reverse(void) {
    InterpretResult r = run_program("bark(\"hello\".reverse())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("olleh\n", captured_output);
}

void test_str_reverse_utf8(void) {
    /* reverse is code-point aware: the multi-byte é stays intact ("café"->"éfac"). */
    InterpretResult r = run_program("bark(\"caf\\u00e9\".reverse())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("éfac\n", captured_output);
}

void test_str_char_at(void) {
    InterpretResult r = run_program(
        "bark(\"hello\".char_at(0))\n"   /* h */
        "bark(\"hello\".char_at(4))\n"); /* o */
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("h\no\n", captured_output);
}

void test_str_char_at_out_of_range(void) {
    InterpretResult r = run_program("bark(\"hi\".char_at(5))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r);
}

void test_str_count_type_enforced(void) {
    InterpretResult r = run_program("bark(\"hi\".count(3))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

/* ========== Conditional expression: a sniff cond else b ========== */

void test_conditional_basic(void) {
    InterpretResult r = run_program(
        "let n: int = 7\n"
        "bark(\"positive\" sniff n > 0 else \"non-positive\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("positive\n", captured_output);
}

void test_conditional_false_branch(void) {
    InterpretResult r = run_program(
        "let n: int = 4\n"
        "bark(\"even\" sniff n % 2 == 0 else \"odd\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("even\n", captured_output);
}

void test_conditional_in_arithmetic(void) {
    InterpretResult r = run_program(
        "let n: int = 10\n"
        "bark(100 + (5 sniff n > 5 else 0))\n");   /* 105 */
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("105\n", captured_output);
}

void test_conditional_nested(void) {
    /* right-associative chain acting as if/elif/else */
    InterpretResult r = run_program(
        "fn sign_of(n: int): int:\n"
        "    fetch 1 sniff n > 0 else (-1 sniff n < 0 else 0)\n"
        "bark(sign_of(42))\n"
        "bark(sign_of(-3))\n"
        "bark(sign_of(0))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("1\n-1\n0\n", captured_output);
}

void test_conditional_type_mismatch_errors(void) {
    InterpretResult r = run_program("let x: int = 1 sniff true else \"nope\"\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

void test_conditional_non_bool_condition_errors(void) {
    InterpretResult r = run_program("bark(1 sniff 5 else 2)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

/* The if-statement (sniff/esniff/else) must still parse after adding the
 * conditional-expression infix use of `sniff`. */
void test_if_statement_still_works(void) {
    InterpretResult r = run_program(
        "fn classify(n: int): str:\n"
        "    sniff n > 0:\n"
        "        fetch \"pos\"\n"
        "    esniff n < 0:\n"
        "        fetch \"neg\"\n"
        "    else:\n"
        "        fetch \"zero\"\n"
        "bark(classify(-5))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("neg\n", captured_output);
}

/* ========== Array method: enumerate ========== */

void test_arr_enumerate(void) {
    InterpretResult r = run_program(
        "let words: [str] = [\"a\", \"b\", \"c\"]\n"
        "loop p in words.enumerate():\n"
        "    bark(f\"{p[0]}:{p[1]}\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("0:a\n1:b\n2:c\n", captured_output);
}

void test_arr_enumerate_value(void) {
    InterpretResult r = run_program(
        "let nums: [int] = [10, 20]\n"
        "bark(nums.enumerate())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("[(0, 10), (1, 20)]\n", captured_output);
}

void test_arr_enumerate_empty(void) {
    InterpretResult r = run_program(
        "let xs: [int] = []\n"
        "bark(xs.enumerate())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("[]\n", captured_output);
}

void test_arr_enumerate_type(void) {
    /* the result element is a (int, T) tuple -- indexing yields the right types */
    InterpretResult r = run_program(
        "let words: [str] = [\"x\", \"y\"]\n"
        "let pairs: [(int, str)] = words.enumerate()\n"
        "let i: int = pairs[1][0]\n"
        "let s: str = pairs[1][1]\n"
        "bark(f\"{i}{s}\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("1y\n", captured_output);
}

/* ========== Dict method: items ========== */

void test_dict_items_sum(void) {
    /* iteration order is unspecified, so sum the values rather than asserting text */
    InterpretResult r = run_program(
        "let ages: dict[str, int] = {\"alice\": 30, \"bob\": 25}\n"
        "mut total: int = 0\n"
        "loop pair in ages.items():\n"
        "    total = total + pair[1]\n"
        "bark(total)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("55\n", captured_output);
}

void test_dict_items_count(void) {
    InterpretResult r = run_program(
        "let d: dict[str, int] = {\"a\": 1, \"b\": 2, \"c\": 3}\n"
        "bark(d.items().length())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3\n", captured_output);
}

void test_dict_items_empty(void) {
    InterpretResult r = run_program(
        "let d: dict[str, int] = {}\n"
        "bark(d.items())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("[]\n", captured_output);
}

void test_dict_items_type(void) {
    /* result element is (K, V); indexing yields the declared key/value types */
    InterpretResult r = run_program(
        "let d: dict[str, int] = {\"x\": 9}\n"
        "let pairs: [(str, int)] = d.items()\n"
        "let k: str = pairs[0][0]\n"
        "let v: int = pairs[0][1]\n"
        "bark(f\"{k}={v}\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("x=9\n", captured_output);
}

/* ========== Release feature coverage ========== */

void test_nested_block_comments_execute(void) {
    InterpretResult r = run_program(
        "mut value: int = 1\n"
        "value = value + 1 #| outer\n"
        "#| nested |#\n"
        "|# value = value + 1\n"
        "sniff true:\n"
        "    #| indented\n"
        "    comment |# bark(value)\n"
        "#| first |# #| second |#\n"
        "    value = value + 1\n"
        "bark(value)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("3\n4\n", captured_output);
}

void test_range_steps_and_descending_ranges(void) {
    InterpretResult r = run_program(
        "loop i in 0..7 step 2:\n"
        "    bark(i)\n"
        "loop i in 5..0 step -2:\n"
        "    bark(i)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("0\n2\n4\n6\n5\n3\n1\n", captured_output);
}

void test_dynamic_zero_range_step_errors(void) {
    InterpretResult r = run_program(
        "let amount: int = 0\n"
        "loop i in 0..3 step amount:\n"
        "    bark(i)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r);
}

void test_invalid_range_steps_are_rejected(void) {
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, run_program(
        "loop i in 0..3 step 0:\n"
        "    bark(i)\n"));
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, run_program(
        "loop i in 0..3 step 1.5:\n"
        "    bark(i)\n"));
}

void test_stepped_range_boundaries_and_continue(void) {
    InterpretResult r = run_program(
        "mut total: int = 0\n"
        "loop outer i in 0..7 step 2:\n"
        "    sniff i == 2:\n"
        "        stay outer\n"
        "    total = total + i\n"
        "loop i in 0..5 step -1:\n"
        "    total = total + 100\n"
        "loop i in 5..0 step 1:\n"
        "    total = total + 100\n"
        "bark(total)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("10\n", captured_output);
}

void test_labeled_break_and_destructured_continue(void) {
    InterpretResult r = run_program(
        "mut stopped: int = 0\n"
        "loop outer i in 0..3:\n"
        "    loop inner j in 0..3:\n"
        "        stopped = stopped + 1\n"
        "        sniff stopped == 2:\n"
        "            sit outer\n"
        "mut continued: int = 0\n"
        "loop rows i in 0..3:\n"
        "    loop pairs (a, b) in {1: 2, 3: 4}:\n"
        "        continued = continued + 1\n"
        "        stay rows\n"
        "    continued = continued + 100\n"
        "bark(stopped)\n"
        "bark(continued)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("2\n3\n", captured_output);
}

void test_string_ordering_all_operators(void) {
    InterpretResult r = run_program(
        "bark(\"apple\" < \"banana\")\n"
        "bark(\"banana\" > \"apple\")\n"
        "bark(\"same\" <= \"same\")\n"
        "bark(\"same\" >= \"same\")\n"
        "bark(\"é\" > \"z\")\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("true\ntrue\ntrue\ntrue\ntrue\n", captured_output);
}

void test_power_precedence_associativity_and_assignment(void) {
    InterpretResult r = run_program(
        "bark(-2 ** 2)\n"
        "bark(2 ** 3 ** 2)\n"
        "mut value: int = 3\n"
        "value **= 3\n"
        "bark(value)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("-4\n512\n27\n", captured_output);
}

void test_new_collection_methods_and_chars(void) {
    InterpretResult r = run_program(
        "mut values: [int] = [3, 1, 2]\n"
        "values.sort_desc()\n"
        "bark(values)\n"
        "values.insert(1, 9)\n"
        "bark(values.remove_at(2))\n"
        "values.extend([7, 8])\n"
        "bark(values)\n"
        "values.extend(values)\n"
        "bark(values)\n"
        "values.clear()\n"
        "bark(values)\n"
        "bark(\"hé\".chars())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING(
        "[3, 2, 1]\n2\n[3, 9, 1, 7, 8]\n"
        "[3, 9, 1, 7, 8, 3, 9, 1, 7, 8]\n[]\n[\"h\", \"é\"]\n",
        captured_output);
}

void test_empty_float_array_sum_keeps_float_type(void) {
    InterpretResult r = run_program(
        "let values: [float] = []\n"
        "bark(values.sum() + 1.5)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("1.5\n", captured_output);
}

void test_array_clear_preserves_external_and_duplicate_aliases(void) {
    InterpretResult r = run_program(
        "breed Box:\n"
        "    value: int\n"
        "let box: Box = Box(value: 7)\n"
        "let replacement: Box = Box(value: 9)\n"
        "mut boxes: [Box] = [box, box]\n"
        "boxes[0] = replacement\n"
        "bark(box.value)\n"
        "boxes.clear()\n"
        "bark(box.value)\n"
        "bark(replacement.value)\n"
        "bark(boxes.length())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("7\n7\n9\n0\n", captured_output);
}

void test_new_array_method_bounds_and_types(void) {
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, run_program(
        "mut values: [int] = [1]\n"
        "values.insert(-1, 2)\n"));
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, run_program(
        "mut values: [int] = [1]\n"
        "values.insert(2, 2)\n"));
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, run_program(
        "mut values: [int] = []\n"
        "values.remove_at(0)\n"));
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, run_program(
        "mut values: [int] = [1]\n"
        "let words: [str] = [\"two\"]\n"
        "values.extend(words)\n"));
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, run_program(
        "breed Box:\n"
        "    value: int\n"
        "mut boxes: [Box] = [Box(value: 1)]\n"
        "boxes.sort_desc()\n"));
}

void test_breed_methods_named_like_collection_methods_dispatch_normally(void) {
    InterpretResult r = run_program(
        "breed Counter:\n"
        "    trick length(): int:\n"
        "        fetch 42\n"
        "    trick push(value: int): int:\n"
        "        fetch value + 1\n"
        "let counter: Counter = Counter()\n"
        "bark(counter.length())\n"
        "bark(counter.push(8))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("42\n9\n", captured_output);
}

void test_enum_forward_reference_and_explicit_values(void) {
    InterpretResult r = run_program(
        "bark(Status.Done)\n"
        "enum Status:\n"
        "    Pending\n"
        "    Running = 4\n"
        "    Done\n"
        "let current: Status = Status.Done\n"
        "bark(current == Status.Done)\n"
        "let labels: dict[Status, str] = {Status.Pending: \"pending\"}\n"
        "let active: set[Status] = {Status.Running, Status.Done}\n"
        "bark(labels[Status.Pending])\n"
        "bark(active.has(Status.Done))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("5\ntrue\npending\ntrue\n", captured_output);
}

void test_enum_name_can_be_shadowed_by_runtime_binding(void) {
    InterpretResult r = run_program(
        "enum Status:\n"
        "    First = 1\n"
        "    Second = 2\n"
        "breed Box:\n"
        "    First: Status\n"
        "fn read(Status: Box): Status:\n"
        "    fetch Status.First\n"
        "bark(read(Box(First: Status.Second)))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("2\n", captured_output);
}

void test_enum_rejects_plain_int_assignment(void) {
    InterpretResult r = run_program(
        "enum Status:\n"
        "    Pending\n"
        "let current: Status = 0\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, r);
}

void test_enum_invalid_declarations_and_uses_are_rejected(void) {
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, run_program(
        "enum Status:\n"
        "    Ready\n"
        "    Ready\n"));
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, run_program(
        "enum Status:\n"
        "    Ready = 3\n"
        "    Done = 3\n"));
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, run_program(
        "enum Status:\n"
        "    Ready\n"
        "bark(Status.Missing)\n"));
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, run_program(
        "enum Left:\n"
        "    Value\n"
        "enum Right:\n"
        "    Value\n"
        "let wrong: Left = Right.Value\n"));
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, run_program(
        "enum Limit:\n"
        "    Last = 2147483647\n"
        "    Overflow\n"));
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, run_program(
        "breed Shared:\n"
        "    value: int\n"
        "enum Shared:\n"
        "    Value\n"));
}

void test_static_super_and_lexical_instance_super(void) {
    InterpretResult r = run_program(
        "breed Base:\n"
        "    static trick score(value: int = 2): int:\n"
        "        fetch value + 1\n"
        "    trick depth(): int:\n"
        "        fetch 1\n"
        "breed Middle extends Base:\n"
        "    override static trick score(value: int = 2): int:\n"
        "        fetch super.score() + 10\n"
        "    override trick depth(): int:\n"
        "        fetch super.depth() + 1\n"
        "breed Leaf extends Middle:\n"
        "    trick leaf_only(): int:\n"
        "        fetch 0\n"
        "bark(Leaf.score())\n"
        "let leaf: Leaf = Leaf()\n"
        "bark(leaf.depth())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("13\n2\n", captured_output);
}

void test_static_trick_misuse_is_rejected(void) {
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, run_program(
        "breed Base:\n"
        "    static trick value(): int:\n"
        "        fetch 1\n"
        "let base: Base = Base()\n"
        "bark(base.value())\n"));
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, run_program(
        "breed Base:\n"
        "    trick value(): int:\n"
        "        fetch 1\n"
        "bark(Base.value())\n"));
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, run_program(
        "breed Base:\n"
        "    static trick value(): int:\n"
        "        fetch paw.value\n"));
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, run_program(
        "breed Base:\n"
        "    trick value(): int:\n"
        "        fetch 1\n"
        "breed Child extends Base:\n"
        "    override static trick value(): int:\n"
        "        fetch super.value()\n"));
}

void test_duplicate_trick_names_are_rejected(void) {
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, run_program(
        "breed Counter:\n"
        "    trick value(): int:\n"
        "        fetch 1\n"
        "    trick value(): int:\n"
        "        fetch 2\n"));
    TEST_ASSERT_EQUAL_INT(INTERPRET_COMPILE_ERROR, run_program(
        "breed Counter:\n"
        "    static trick value(): int:\n"
        "        fetch 1\n"
        "    trick value(): int:\n"
        "        fetch 2\n"));
}

void test_method_defaults_resolve_by_receiver_breed(void) {
    InterpretResult r = run_program(
        "breed Left:\n"
        "    trick value(number: int = 1): int:\n"
        "        fetch number\n"
        "breed Right:\n"
        "    trick value(number: int = 9): int:\n"
        "        fetch number\n"
        "let left: Left = Left()\n"
        "let right: Right = Right()\n"
        "bark(left.value())\n"
        "bark(right.value())\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r);
    TEST_ASSERT_EQUAL_STRING("1\n9\n", captured_output);
}

void test_repl_enum_storage_survives_source_free(void) {
    ReplSession s;
    repl_session_init(&s);

    const char* text = "enum State:\n    Ready = 7\n";
    size_t len = strlen(text);
    char* owned = malloc(len + 1);
    memcpy(owned, text, len + 1);
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, repl_input_silent(&s, owned));
    free(owned);

    char* churn = malloc(len + 1);
    memset(churn, 'x', len);
    churn[len] = '\0';
    free(churn);

    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, repl_input(&s, "bark(State.Ready)\n"));
    TEST_ASSERT_EQUAL_STRING("7\n", captured_output);
    repl_session_free(&s);
}

void test_repl_runtime_error_rolls_back_enum(void) {
    ReplSession s;
    repl_session_init(&s);
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR,
        repl_input_silent(&s,
            "enum Ghost:\n"
            "    Present\n"
            "bark(1 / 0)\n"));
    TEST_ASSERT_TRUE(repl_input_has_type_error(
        &s, "let value: Ghost = Ghost.Present\n"));
    repl_session_free(&s);
}

void test_repl_defaults_and_fields_survive_source_free(void) {
    ReplSession s;
    repl_session_init(&s);

    const char* text =
        "fn defaulted(value: int = 4): int:\n"
        "    fetch value\n"
        "breed Saved:\n"
        "    value: int\n"
        "    trick total(extra: int = 3): int:\n"
        "        fetch paw.value + extra\n";
    size_t len = strlen(text);
    char* owned = malloc(len + 1);
    memcpy(owned, text, len + 1);
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, repl_input_silent(&s, owned));
    free(owned);

    char* churn = malloc(len + 1);
    memset(churn, 'z', len);
    churn[len] = '\0';
    free(churn);

    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, repl_input(&s,
        "let saved: Saved = Saved(value: 5)\n"
        "bark(defaulted())\n"
        "bark(saved.total())\n"));
    TEST_ASSERT_EQUAL_STRING("4\n8\n", captured_output);
    repl_session_free(&s);
}

void test_repl_runtime_error_rolls_back_fn_and_breed(void) {
    ReplSession s;
    repl_session_init(&s);
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR,
        repl_input_silent(&s,
            "fn ghost(): int:\n"
            "    fetch 1\n"
            "breed Phantom:\n"
            "    trick value(): int:\n"
            "        fetch 2\n"
            "bark(1 / 0)\n"));
    TEST_ASSERT_TRUE(repl_input_has_type_error(&s, "bark(ghost())\n"));
    TEST_ASSERT_TRUE(repl_input_has_type_error(
        &s, "let phantom: Phantom = Phantom()\n"));
    repl_session_free(&s);
}

/* ========== Unity main ========== */

int main(void) {
    UNITY_BEGIN();

    /* PRIM-01: let/mut variables */
    RUN_TEST(test_let_variable);
    RUN_TEST(test_mut_variable);

    /* PRIM-02: all primitive types */
    RUN_TEST(test_bark_int);
    RUN_TEST(test_bark_float);
    RUN_TEST(test_bark_bool_ok);
    RUN_TEST(test_bark_bool_err);
    RUN_TEST(test_bark_string);

    /* PRIM-03: arithmetic */
    RUN_TEST(test_add_int);
    RUN_TEST(test_subtract_int);
    RUN_TEST(test_multiply_int);
    RUN_TEST(test_divide_int);
    RUN_TEST(test_modulo_int);
    RUN_TEST(test_add_float);
    RUN_TEST(test_string_concat);

    /* PRIM-04: comparison */
    RUN_TEST(test_less_than);
    RUN_TEST(test_greater_than);
    RUN_TEST(test_equal);
    RUN_TEST(test_not_equal);
    RUN_TEST(test_greater_equal);
    RUN_TEST(test_less_equal_false);

    /* PRIM-05: logical */
    RUN_TEST(test_and_true);
    RUN_TEST(test_and_false);
    RUN_TEST(test_or_true);
    RUN_TEST(test_or_false);
    RUN_TEST(test_not);

    /* PRIM-06: comments */
    RUN_TEST(test_comment_ignored);
    RUN_TEST(test_nested_block_comments_execute);

    /* DX-03: runtime errors */
    RUN_TEST(test_division_by_zero);

    /* Multiple statements & scoping */
    RUN_TEST(test_multiple_statements);
    RUN_TEST(test_multiple_barks);

    /* Operators */
    RUN_TEST(test_negate);
    RUN_TEST(test_complex_expression);
    RUN_TEST(test_grouped_expression);

    /* End-to-end */
    RUN_TEST(test_hello_world);

    /* FLOW-01: sniff/esniff/else */
    RUN_TEST(test_sniff_true);
    RUN_TEST(test_sniff_false);
    RUN_TEST(test_sniff_else_true);
    RUN_TEST(test_sniff_else_false);
    RUN_TEST(test_sniff_esniff_else);
    RUN_TEST(test_sniff_esniff_else_fallthrough);
    RUN_TEST(test_sniff_with_variable_condition);

    /* FLOW-02: loop range */
    RUN_TEST(test_loop_range_basic);
    RUN_TEST(test_loop_range_exclusive);
    RUN_TEST(test_loop_range_empty);

    /* FLOW-03: loop while */
    RUN_TEST(test_loop_while_basic);
    RUN_TEST(test_loop_while_false_initially);

    /* FLOW-04: sit (break) and stay (continue) */
    RUN_TEST(test_break_exits_loop);
    RUN_TEST(test_break_in_range_loop);
    RUN_TEST(test_continue_in_while_loop);
    RUN_TEST(test_continue_in_range_loop);
    RUN_TEST(test_nested_break_inner_only);

    /* FUNC-01: Function definitions and calls */
    RUN_TEST(test_fn_simple_call);
    RUN_TEST(test_fn_with_params);
    RUN_TEST(test_fn_void);
    RUN_TEST(test_fn_return_value);
    RUN_TEST(test_fn_multiple_calls);

    /* FUNC-03: Recursion */
    RUN_TEST(test_fn_recursive_factorial);
    RUN_TEST(test_fn_recursive_fibonacci);
    RUN_TEST(test_fn_stack_overflow);

    /* Control flow end-to-end */
    RUN_TEST(test_sniff_esniff_else_end_to_end);
    RUN_TEST(test_loop_range_end_to_end);
    RUN_TEST(test_loop_while_end_to_end);
    RUN_TEST(test_sit_break_end_to_end);
    RUN_TEST(test_stay_continue_end_to_end);

    /* FizzBuzz acceptance test */
    RUN_TEST(test_fizzbuzz);

    /* IO-03: F-string interpolation */
    RUN_TEST(test_fstring_basic);
    RUN_TEST(test_fstring_expression);
    RUN_TEST(test_fstring_multiple_parts);
    RUN_TEST(test_fstring_nested_method);
    RUN_TEST(test_fstring_bool_value);
    RUN_TEST(test_fstring_empty);

    /* DATA-02: String methods */
    RUN_TEST(test_string_length);
    RUN_TEST(test_string_length_empty);
    RUN_TEST(test_string_contains_true);
    RUN_TEST(test_string_contains_false);
    RUN_TEST(test_string_index_first);
    RUN_TEST(test_string_index_last);
    RUN_TEST(test_string_index_bounds_error);
    RUN_TEST(test_string_slice);
    RUN_TEST(test_string_slice_middle);
    RUN_TEST(test_string_concat_vars);

    /* DATA-01: Arrays */
    RUN_TEST(test_array_creation);
    RUN_TEST(test_array_index);
    RUN_TEST(test_array_push);
    RUN_TEST(test_array_pop);
    RUN_TEST(test_array_length);
    RUN_TEST(test_array_empty);
    RUN_TEST(test_array_index_out_of_bounds);
    RUN_TEST(test_array_type_error);
    RUN_TEST(test_array_index_negative);
    RUN_TEST(test_string_split);
    RUN_TEST(test_array_join);

    /* FUNC-04: Closures */
    RUN_TEST(test_closure_capture_read);
    RUN_TEST(test_closure_capture_mutate);
    RUN_TEST(test_closure_transitive);
    RUN_TEST(test_closure_no_capture);
    RUN_TEST(test_existing_functions_still_work);
    RUN_TEST(test_closure_multiple_closures_same_variable);

    /* DATA-03: Breeds */
    RUN_TEST(test_breed_basic);
    RUN_TEST(test_breed_named_args_reorder);
    RUN_TEST(test_breed_method);
    RUN_TEST(test_breed_method_with_params);
    RUN_TEST(test_breed_field_set);
    RUN_TEST(test_breed_multiple_methods);
    RUN_TEST(test_breed_type_error_wrong_field);
    RUN_TEST(test_breed_type_error_wrong_type);
    RUN_TEST(test_breed_print);

    /* Empty array inference E2E */
    RUN_TEST(test_empty_array_passed_to_fn);
    RUN_TEST(test_empty_array_returned_from_fn);

    /* First-class function types E2E */
    RUN_TEST(test_fn_type_make_adder);
    RUN_TEST(test_fn_type_higher_order);

    /* IO-02: input() built-in */
    RUN_TEST(test_input_checker_accepts_str);
    RUN_TEST(test_input_checker_rejects_int);
    RUN_TEST(test_input_checker_rejects_no_args);
    RUN_TEST(test_input_returns_str_type);

    /* IO-04: Module system */
    RUN_TEST(test_retrieve_from_file);
    RUN_TEST(test_retrieve_function_from_file);
    RUN_TEST(test_retrieve_multiple_names);
    RUN_TEST(test_retrieve_circular_import_detected);
    RUN_TEST(test_retrieve_module_caching);
    RUN_TEST(test_retrieve_extension_fallback);
    RUN_TEST(test_retrieve_nonexistent_module_error);
    RUN_TEST(test_retrieve_nonexistent_name_error);

    /* IO-05: Standard library modules (math, str, io) */
    RUN_TEST(test_retrieve_stdlib_math_abs);
    RUN_TEST(test_retrieve_stdlib_math_max);
    RUN_TEST(test_retrieve_stdlib_math_pi);
    RUN_TEST(test_retrieve_stdlib_str_upper);
    RUN_TEST(test_retrieve_stdlib_str_to_int);
    RUN_TEST(test_retrieve_stdlib_io_roundtrip);
    RUN_TEST(test_retrieve_stdlib_unknown_name_error);

    /* Regression: OP_INVOKE_LONG (constant pool > 255) */
    RUN_TEST(test_invoke_long_constant_overflow);

    /* DPARM-01..05: Default parameters */
    RUN_TEST(test_default_param_basic);
    RUN_TEST(test_default_param_override);
    RUN_TEST(test_default_param_multiple);
    RUN_TEST(test_default_param_named);
    RUN_TEST(test_default_param_type_error);
    RUN_TEST(test_default_param_ordering_error);
    RUN_TEST(test_default_param_breed_method);

    /* DX-04: REPL / compile_repl */
    RUN_TEST(test_compile_repl_expression_returns_value);
    RUN_TEST(test_compile_repl_string_expression);
    RUN_TEST(test_compile_repl_statement_returns_void);
    RUN_TEST(test_repl_variable_persistence);
    RUN_TEST(test_normal_compile_still_pops_expression);

    /* REPL state persistence tests (Phase 15) */
    RUN_TEST(test_repl_let_variable_persistence);
    RUN_TEST(test_repl_mut_reassignment_across_inputs);
    RUN_TEST(test_repl_function_persistence);
    RUN_TEST(test_repl_breed_persistence);
    RUN_TEST(test_repl_breed_with_tricks);
    RUN_TEST(test_repl_retrieve_persistence);
    RUN_TEST(test_repl_immutable_assign_error);
    RUN_TEST(test_repl_atomic_failure_recovery);
    RUN_TEST(test_repl_multiple_variables);
    RUN_TEST(test_repl_function_calling_function);
    RUN_TEST(test_repl_function_reads_global_variable);

    /* TYPE-01 through TYPE-04: REPL type checking */
    RUN_TEST(test_repl_type_error_int_string_mismatch);
    RUN_TEST(test_repl_type_error_str_int_mismatch);
    RUN_TEST(test_repl_valid_input_no_false_positive);
    RUN_TEST(test_repl_cross_input_variable_recognition);
    RUN_TEST(test_repl_cross_input_function_recognition);
    RUN_TEST(test_repl_cross_input_breed_recognition);
    RUN_TEST(test_repl_cross_input_mut_variable);
    RUN_TEST(test_repl_cross_input_fn_wrong_arg_type);
    RUN_TEST(test_repl_cross_input_fn_wrong_arg_count);
    RUN_TEST(test_repl_stdlib_type_check);
    RUN_TEST(test_repl_cross_input_breed_nonexistent_field);
    RUN_TEST(test_repl_cross_input_breed_field_type_valid);
    RUN_TEST(test_repl_atomic_rejection_preserves_state);

    /* PARITY-01: Runtime error rollback */
    RUN_TEST(test_repl_runtime_error_rolls_back_new_global);
    RUN_TEST(test_repl_runtime_error_rolls_back_mut_reassignment);
    RUN_TEST(test_repl_runtime_error_recovery_next_input_works);
    RUN_TEST(test_repl_successful_input_globals_persist);

    /* PARITY-01 and PARITY-03: REPL parity and recovery */
    RUN_TEST(test_repl_parity_closure_single_input);
    RUN_TEST(test_repl_parity_closure_cross_input);
    RUN_TEST(test_repl_recovery_closure_runtime_error);
    RUN_TEST(test_repl_parity_array_single_input);
    RUN_TEST(test_repl_parity_array_cross_input);
    RUN_TEST(test_repl_recovery_array_runtime_error);
    RUN_TEST(test_repl_parity_dict_single_input);
    RUN_TEST(test_repl_parity_dict_cross_input);
    RUN_TEST(test_repl_parity_set_single_input);
    RUN_TEST(test_repl_parity_set_cross_input);
    RUN_TEST(test_repl_parity_tuple_single_input);
    RUN_TEST(test_repl_parity_matrix_single_input);
    RUN_TEST(test_repl_parity_breed_fields_cross_input);
    RUN_TEST(test_repl_parity_breed_tricks_cross_input);
    RUN_TEST(test_repl_recovery_breed_runtime_error);
    RUN_TEST(test_repl_parity_breed_inheritance_cross_input);
    RUN_TEST(test_repl_parity_breed_super_cross_input);
    RUN_TEST(test_repl_parity_pattern_value_single_input);
    RUN_TEST(test_repl_parity_pattern_type_single_input);
    RUN_TEST(test_repl_parity_pattern_guard_single_input);
    RUN_TEST(test_repl_parity_retrieve_cross_input);
    RUN_TEST(test_repl_parity_retrieve_str_cross_input);
    RUN_TEST(test_repl_parity_default_param_cross_input);
    RUN_TEST(test_repl_recovery_default_param_runtime_error);
    RUN_TEST(test_repl_parity_loop_range_single_input);
    RUN_TEST(test_repl_parity_loop_while_single_input);
    RUN_TEST(test_repl_parity_nested_control_single_input);
    RUN_TEST(test_repl_parity_string_methods_single_input);
    RUN_TEST(test_repl_parity_string_methods_cross_input);
    RUN_TEST(test_repl_parity03_runtime_error_returns_runtime_error);
    RUN_TEST(test_repl_parity03_multiple_inputs_after_runtime_error);
    RUN_TEST(test_repl_recovery_mut_reassignment_rollback);
    RUN_TEST(test_repl_recovery_new_global_rollback);
    RUN_TEST(test_repl_recovery_sequence_multiple_errors);

    /* Error handling: result[T] / maybe[T] */
    RUN_TEST(test_eh_result_ok_dig);
    RUN_TEST(test_eh_result_err_dig);
    RUN_TEST(test_eh_snag_propagates_err);
    RUN_TEST(test_eh_snag_passes_ok);
    RUN_TEST(test_eh_maybe_or_else_present);
    RUN_TEST(test_eh_maybe_or_else_absent);
    RUN_TEST(test_eh_maybe_dig_nothing);
    RUN_TEST(test_eh_try_int_snag_chain);
    RUN_TEST(test_eh_try_int_invalid_propagates);
    RUN_TEST(test_eh_nested_result);
    RUN_TEST(test_eh_dict_find_maybe);
    RUN_TEST(test_eh_result_identifier_compat);
    RUN_TEST(test_eh_ok_wrong_type_rejected);
    RUN_TEST(test_eh_dig_result_missing_arm_rejected);
    RUN_TEST(test_eh_snag_outside_result_fn_rejected);
    RUN_TEST(test_eh_stdlib_result_type_enforced);
    RUN_TEST(test_eh_stdlib_plain_type_enforced);
    RUN_TEST(test_eh_stdlib_result_correct_ok);
    RUN_TEST(test_eh_duplicate_ok_arm_rejected);
    RUN_TEST(test_eh_duplicate_nothing_arm_rejected);

    /* Pipe operator |> */
    RUN_TEST(test_pipe_basic_thread);
    RUN_TEST(test_pipe_prepends_first_arg);
    RUN_TEST(test_pipe_chain);
    RUN_TEST(test_pipe_into_stdlib_member);
    RUN_TEST(test_pipe_trailing_operator);
    RUN_TEST(test_pipe_with_snag);
    RUN_TEST(test_pipe_named_arg_alignment);
    RUN_TEST(test_pipe_bitwise_or_preserved);
    RUN_TEST(test_pipe_err_rhs_rejected);

    /* Math module additions */
    RUN_TEST(test_math_gcd_lcm);
    RUN_TEST(test_math_gcd_edges);
    RUN_TEST(test_math_factorial);
    RUN_TEST(test_math_factorial_negative_guarded);
    RUN_TEST(test_math_hypot);
    RUN_TEST(test_math_gcd_float_rejected);

    /* Arrow lambdas */
    RUN_TEST(test_lambda_assign_and_call);
    RUN_TEST(test_lambda_higher_order);
    RUN_TEST(test_lambda_closure_capture);
    RUN_TEST(test_lambda_returned_from_fn);
    RUN_TEST(test_lambda_two_params);
    RUN_TEST(test_lambda_return_type_enforced);

    /* Array methods */
    RUN_TEST(test_arr_count);
    RUN_TEST(test_arr_unique);
    RUN_TEST(test_arr_unique_strings);
    RUN_TEST(test_arr_count_type_enforced);

    /* String methods */
    RUN_TEST(test_str_count);
    RUN_TEST(test_str_reverse);
    RUN_TEST(test_str_reverse_utf8);
    RUN_TEST(test_str_char_at);
    RUN_TEST(test_str_char_at_out_of_range);
    RUN_TEST(test_str_count_type_enforced);

    /* Conditional expression */
    RUN_TEST(test_conditional_basic);
    RUN_TEST(test_conditional_false_branch);
    RUN_TEST(test_conditional_in_arithmetic);
    RUN_TEST(test_conditional_nested);
    RUN_TEST(test_conditional_type_mismatch_errors);
    RUN_TEST(test_conditional_non_bool_condition_errors);
    RUN_TEST(test_if_statement_still_works);

    /* Array method: enumerate */
    RUN_TEST(test_arr_enumerate);
    RUN_TEST(test_arr_enumerate_value);
    RUN_TEST(test_arr_enumerate_empty);
    RUN_TEST(test_arr_enumerate_type);

    /* Dict method: items */
    RUN_TEST(test_dict_items_sum);
    RUN_TEST(test_dict_items_count);
    RUN_TEST(test_dict_items_empty);
    RUN_TEST(test_dict_items_type);

    /* v1.3 release features and regressions */
    RUN_TEST(test_range_steps_and_descending_ranges);
    RUN_TEST(test_dynamic_zero_range_step_errors);
    RUN_TEST(test_invalid_range_steps_are_rejected);
    RUN_TEST(test_stepped_range_boundaries_and_continue);
    RUN_TEST(test_labeled_break_and_destructured_continue);
    RUN_TEST(test_string_ordering_all_operators);
    RUN_TEST(test_power_precedence_associativity_and_assignment);
    RUN_TEST(test_new_collection_methods_and_chars);
    RUN_TEST(test_empty_float_array_sum_keeps_float_type);
    RUN_TEST(test_array_clear_preserves_external_and_duplicate_aliases);
    RUN_TEST(test_new_array_method_bounds_and_types);
    RUN_TEST(test_breed_methods_named_like_collection_methods_dispatch_normally);
    RUN_TEST(test_enum_forward_reference_and_explicit_values);
    RUN_TEST(test_enum_name_can_be_shadowed_by_runtime_binding);
    RUN_TEST(test_enum_rejects_plain_int_assignment);
    RUN_TEST(test_enum_invalid_declarations_and_uses_are_rejected);
    RUN_TEST(test_static_super_and_lexical_instance_super);
    RUN_TEST(test_static_trick_misuse_is_rejected);
    RUN_TEST(test_duplicate_trick_names_are_rejected);
    RUN_TEST(test_method_defaults_resolve_by_receiver_breed);
    RUN_TEST(test_repl_enum_storage_survives_source_free);
    RUN_TEST(test_repl_runtime_error_rolls_back_enum);
    RUN_TEST(test_repl_defaults_and_fields_survive_source_free);
    RUN_TEST(test_repl_runtime_error_rolls_back_fn_and_breed);

    return UNITY_END();
}
