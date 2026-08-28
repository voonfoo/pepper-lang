#include "parser/parser.h"
#include "checker/checker.h"
#include "compiler/compiler.h"
#include "vm/vm.h"
#include "debug/debug.h"
#include "diagnostic/diagnostic.h"
#include "common/arena.h"
#include "common/file_utils.h"
#include "common/strings.h"
#include "vm/object.h"
#include "stdlib/stdlib.h"
#include "repl/repl.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

/* Version string, normally injected by CMake from the project version. */
#ifndef PEPPER_VERSION
#define PEPPER_VERSION "0.1.0"
#endif

/* Print usage information to stderr. */
static void print_usage(void) {
    fprintf(stderr,
        "Usage: pepper [file.poodle] [--disassemble] [--debug]\n"
        "       pepper run <file> [--disassemble] [--debug]\n"
        "       pepper check <file>   (type-check only, no execution)\n"
        "       pepper --dump-tokens <file>   (token stream, parity format)\n"
        "       pepper --dump-ast <file>      (S-expression AST)\n"       "       pepper --dump-types <file>    (type-annotated AST)\n"
        "       pepper                (interactive REPL)\n"
        "       pepper --version | --help\n");
}

/* Dump the token stream of a file to stdout (parity harness). Returns 0 on
 * success, 2 if the file cannot be read or contains lexer errors. */
static int dump_tokens_file(const char* file_path) {
    char* source = read_file(file_path);
    if (source == NULL) {
        fprintf(stderr, "Could not open file '%s'\n", file_path);
        return 2;
    }
    intern_table_init();
    int errors = dump_tokens(source);
    free(source);
    intern_table_free();
    return errors == 0 ? 0 : 2;
}

/* Dump the parsed AST of a file to stdout as an S-expression. Returns 0 on
 * success, 2 on read or parse errors. */
/* Type-check a file, then print one line per AST node with its computed
 * type (preorder). Deterministic: identical input -> byte-identical dump.
 * Returns 0 for clean input, 2 for parse/type errors. */

static int dump_ast_file(const char* file_path) {
    char* source = read_file(file_path);
    if (source == NULL) {
        fprintf(stderr, "Could not open file '%s'\n", file_path);
        return 2;
    }
    intern_table_init();
    Arena arena = arena_create(1024 * 1024);
    ParseResult pr = parse(source, &arena);
    if (pr.had_error) {
        print_errors(pr.errors, pr.error_count, sizeof(ParseError), source, file_path);
        arena_destroy(&arena);
        free(source);
        intern_table_free();
        return 2;
    }
    char* text = ast_to_string(pr.program);
    printf("%s", text);
    free(text);
    arena_destroy(&arena);
    free(source);
    intern_table_free();
    return 0;
}

/* Check if a file path has the Pepper extension (.poodle). */
static bool has_pepper_extension(const char* path) {
    const char* dot = strrchr(path, '.');
    if (dot == NULL) return false;
    return strcmp(dot, ".poodle") == 0;
}

/* Point the checker's module resolution at the directory of file_path so
 * local `retrieve ... from "mod.poodle"` resolves like the runtime does.
 * The compiler gets the same base so it can scan imported modules' enums. */
static void set_checker_module_base(const char* file_path) {
    char* dir = NULL;
    const char* last_sep = NULL;
    for (const char* p = file_path; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\') last_sep = p;
    }
    if (last_sep != NULL) {
        size_t len = (size_t)(last_sep - file_path);
        if (len > 0) {
            dir = malloc(len + 1);
            if (dir != NULL) {
                memcpy(dir, file_path, len);
                dir[len] = '\0';
            }
        }
    }
    checker_set_module_dir(dir);
    compiler_set_module_dir(dir);
    free(dir);
}

/* Run a Pepper source file through the full pipeline. */
static int run_file(const char* file_path, bool flag_disassemble, bool flag_debug) {
    /* Warn if file does not have a recognized Pepper extension */
    if (!has_pepper_extension(file_path)) {
        fprintf(stderr, "Warning: file '%s' does not have a .poodle extension\n", file_path);
    }

    /* Step 1: Read the source file */
    char* source = read_file(file_path);
    if (source == NULL) {
        fprintf(stderr, "Could not open file '%s'\n", file_path);
        return 2;
    }

    /* Initialize string interning */
    intern_table_init();

    /* Step 2: Create arena for AST allocation (1 MB) */
    Arena arena = arena_create(1024 * 1024);

    /* Step 3: Parse */
    ParseResult pr = parse(source, &arena);
    if (pr.had_error) {
        print_errors(pr.errors, pr.error_count, sizeof(ParseError), source, file_path);
        arena_destroy(&arena);
        free(source);
        intern_table_free();
        return 2;
    }

    /* Step 4: Type check */
    set_checker_module_base(file_path);
    CheckResult cr = check(pr.program, source, &arena);
    if (cr.had_error) {
        print_errors(cr.errors, cr.error_count, sizeof(TypeErrorInfo), source, file_path);
        arena_destroy(&arena);
        free(source);
        intern_table_free();
        return 2;
    }

    /* Step 5: Compile */
    CompileResult comp = compile(pr.program, source, false);

    /* AST no longer needed after compilation */
    arena_destroy(&arena);

    if (comp.had_error) {
        free(source);
        intern_table_free();
        return 2;
    }

    /* Step 6: Disassemble if requested */
    if (flag_disassemble) {
        disassemble_chunk(&comp.function->chunk, file_path);
    }

    /* Step 7: Execute */
    VM vm;
    vm_init(&vm);
    vm.debug_mode = flag_debug;
    register_builtin_natives(&vm);
    register_all_stdlib();

    InterpretResult result = vm_interpret(&vm, comp.function, source, file_path);

    /* Step 8: Cleanup */
    vm_free(&vm);
    free(source);
    intern_table_free();

    /* Step 9: Exit codes */
    switch (result) {
        case INTERPRET_OK:
            return 0;
        case INTERPRET_RUNTIME_ERROR:
            return 1;
        case INTERPRET_COMPILE_ERROR:
            return 2;
    }

    return 0;
}

/* Parse and type-check a file without executing it. Returns 0 if the program
 * is well-formed, 2 if there are parse or type errors. */
static int check_file(const char* file_path) {    char* source = read_file(file_path);
    if (source == NULL) {
        fprintf(stderr, "Could not open file '%s'\n", file_path);
        return 2;
    }

    intern_table_init();
    Arena arena = arena_create(1024 * 1024);

    ParseResult pr = parse(source, &arena);
    if (pr.had_error) {
        print_errors(pr.errors, pr.error_count, sizeof(ParseError), source, file_path);
        arena_destroy(&arena);
        free(source);
        intern_table_free();
        return 2;
    }

    set_checker_module_base(file_path);
    CheckResult cr = check(pr.program, source, &arena);
    if (cr.had_error) {
        print_errors(cr.errors, cr.error_count, sizeof(TypeErrorInfo), source, file_path);
        arena_destroy(&arena);
        free(source);
        intern_table_free();
        return 2;
    }

    printf("No problems found in '%s'.\n", file_path);
    arena_destroy(&arena);
    free(source);
    intern_table_free();
    return 0;
}

static int dump_types_file(const char* file_path) {
    char* source = read_file(file_path);
    if (source == NULL) {
        fprintf(stderr, "Could not open file '%s'\n", file_path);
        return 2;
    }
    intern_table_init();
    Arena arena = arena_create(4 * 1024 * 1024);
    ParseResult pr = parse(source, &arena);
    if (pr.had_error) {
        print_errors(pr.errors, pr.error_count, sizeof(ParseError), source, file_path);
        arena_destroy(&arena);
        free(source);
        intern_table_free();
        return 2;
    }

    set_checker_module_base(file_path);
    checker_type_trace_enable(true);
    CheckResult cr = check(pr.program, source, &arena);
    if (cr.had_error) {
        print_errors(cr.errors, cr.error_count, sizeof(TypeErrorInfo), source, file_path);
        arena_destroy(&arena);
        free(source);
        intern_table_free();
        return 2;
    }
    dump_types_ast(pr.program);
    arena_destroy(&arena);
    free(source);
    intern_table_free();
    return 0;
}

/* Compile a file and print the recursive chunk disassembly to stdout.
 * Deterministic; used by the Phase 3 bytecode-parity harness. */
static int dump_chunks_file(const char* file_path) {
    char* source = read_file(file_path);
    if (source == NULL) {
        fprintf(stderr, "Could not open file '%s'\n", file_path);
        return 2;
    }
    intern_table_init();
    Arena arena = arena_create(4 * 1024 * 1024);
    ParseResult pr = parse(source, &arena);
    if (pr.had_error) {
        print_errors(pr.errors, pr.error_count, sizeof(ParseError), source, file_path);
        arena_destroy(&arena);
        free(source);
        intern_table_free();
        return 2;
    }

    set_checker_module_base(file_path);
    CheckResult cr = check(pr.program, source, &arena);
    if (cr.had_error) {
        print_errors(cr.errors, cr.error_count, sizeof(TypeErrorInfo), source, file_path);
        arena_destroy(&arena);
        free(source);
        intern_table_free();
        return 2;
    }

    CompileResult comp = compile(pr.program, source, false);
    arena_destroy(&arena);
    if (comp.had_error) {
        free(source);
        intern_table_free();
        return 2;
    }

    disassemble_set_output(stdout);
    disassemble_chunk(&comp.function->chunk, file_path);
    disassemble_set_output(NULL);
    free(source);
    intern_table_free();
    return 0;
}

int main(int argc, char* argv[]) {
    /* Initialize diagnostic system (color detection) */
    diagnostic_init();

    /* No arguments -> launch REPL */
    if (argc == 1) {
        run_repl();
        return 0;
    }

    if (strcmp(argv[1], "--version") == 0 || strcmp(argv[1], "-v") == 0) {
        printf("pepper %s\n", PEPPER_VERSION);
        return 0;
    }

    if (strcmp(argv[1], "check") == 0) {
        if (argc < 3) {
            print_usage();
            return 2;
        }
        return check_file(argv[2]);
    }

    if (strcmp(argv[1], "--dump-tokens") == 0) {
        if (argc < 3) {
            print_usage();
            return 2;
        }
        return dump_tokens_file(argv[2]);
    }

    if (strcmp(argv[1], "--dump-ast") == 0) {
        if (argc < 3) {
            print_usage();
            return 2;
        }
        return dump_ast_file(argv[2]);
    }

    if (strcmp(argv[1], "--dump-types") == 0) {
        if (argc < 3) {
            print_usage();
            return 2;
        }
        return dump_types_file(argv[2]);
    }

    if (strcmp(argv[1], "--dump-chunks") == 0) {
        if (argc < 3) {
            print_usage();
            return 2;
        }
        return dump_chunks_file(argv[2]);
    }

    const char* file_path = NULL;
    bool flag_disassemble = false;
    bool flag_debug = false;
    int flags_start = 0;

    if (strcmp(argv[1], "run") == 0) {
        /* Explicit 'run' subcommand (backward compatible) */
        if (argc < 3) {
            print_usage();
            return 2;
        }
        file_path = argv[2];
        flags_start = 3;
    } else if (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0) {
        print_usage();
        return 0;
    } else if (argv[1][0] == '-') {
        /* Flag without file -- error */
        fprintf(stderr, "Error: expected a file path, got '%s'\n", argv[1]);
        print_usage();
        return 2;
    } else {
        /* First argument is a file path (direct invocation) */
        file_path = argv[1];
        flags_start = 2;
    }

    /* Parse optional pepper flags, then treat the rest as program arguments
     * (exposed to the script via os.args()). Pepper flags must precede them. */
    int prog_args_start = argc;
    for (int i = flags_start; i < argc; i++) {
        if (strcmp(argv[i], "--disassemble") == 0) {
            flag_disassemble = true;
        } else if (strcmp(argv[i], "--debug") == 0) {
            flag_debug = true;
        } else {
            prog_args_start = i;
            break;
        }
    }
    os_set_args(argc - prog_args_start, &argv[prog_args_start]);

    return run_file(file_path, flag_disassemble, flag_debug);
}

