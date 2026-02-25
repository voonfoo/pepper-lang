#include "parser/parser.h"
#include "checker/checker.h"
#include "compiler/compiler.h"
#include "vm/vm.h"
#include "debug/debug.h"
#include "diagnostic/diagnostic.h"
#include "common/arena.h"
#include "vm/object.h"
#include "stdlib/stdlib.h"
#include "repl/repl.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

/* Read an entire file into a malloc'd null-terminated buffer.
 * Opens in binary mode for cross-platform consistency (Pitfall 6).
 * Returns NULL on failure (prints error to stderr). */
static char* read_file(const char* path) {
    FILE* file = NULL;
#ifdef _MSC_VER
    fopen_s(&file, path, "rb");
#else
    file = fopen(path, "rb");
#endif
    if (file == NULL) {
        fprintf(stderr, "Ruh-roh! Could not open file '%s' -- is it buried somewhere else?\n", path);
        return NULL;
    }

    fseek(file, 0L, SEEK_END);
    long file_size = ftell(file);
    fseek(file, 0L, SEEK_SET);

    if (file_size < 0) {
        fprintf(stderr, "Ruh-roh! Could not determine size of file '%s'\n", path);
        fclose(file);
        return NULL;
    }

    char* buffer = (char*)malloc((size_t)file_size + 1);
    if (buffer == NULL) {
        fprintf(stderr, "Ruh-roh! Not enough memory to read file '%s'\n", path);
        fclose(file);
        return NULL;
    }

    size_t bytes_read = fread(buffer, 1, (size_t)file_size, file);
    buffer[bytes_read] = '\0';
    fclose(file);

    return buffer;
}

/* Print usage information to stderr. */
static void print_usage(void) {
    fprintf(stderr,
        "Usage: pepper [file.poodle] [--disassemble] [--debug]\n"
        "       pepper run <file> [--disassemble] [--debug]\n"
        "       pepper             (interactive REPL)\n");
}

/* Check if a file path has the Pepper extension (.poodle). */
static bool has_pepper_extension(const char* path) {
    const char* dot = strrchr(path, '.');
    if (dot == NULL) return false;
    return strcmp(dot, ".poodle") == 0;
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
        return 2;
    }

    /* Initialize string interning */
    intern_table_init();

    /* Step 2: Create arena for AST allocation (1 MB) */
    Arena arena = arena_create(1024 * 1024);

    /* Step 3: Parse */
    ParseResult pr = parse(source, &arena);
    if (pr.had_error) {
        char buf[2048];
        for (int i = 0; i < pr.error_count; i++) {
            Diagnostic diag;
            diag.level = DIAG_ERROR;
            diag.message = pr.errors[i].message;
            diag.suggestion = NULL;
            diag.line = pr.errors[i].line;
            diag.column = pr.errors[i].column;
            diag.length = 0;
            int written = format_diagnostic(&diag, source, file_path, buf, (int)sizeof(buf));
            if (written > 0) {
                fprintf(stderr, "%s", buf);
            }
        }
        arena_destroy(&arena);
        free(source);
        intern_table_free();
        return 2;
    }

    /* Step 4: Type check */
    CheckResult cr = check(pr.program, source, &arena);
    if (cr.had_error) {
        char buf[2048];
        for (int i = 0; i < cr.error_count; i++) {
            Diagnostic diag;
            diag.level = DIAG_ERROR;
            diag.message = cr.errors[i].message;
            diag.suggestion = NULL;
            diag.line = cr.errors[i].line;
            diag.column = cr.errors[i].column;
            diag.length = 0;
            int written = format_diagnostic(&diag, source, file_path, buf, (int)sizeof(buf));
            if (written > 0) {
                fprintf(stderr, "%s", buf);
            }
        }
        arena_destroy(&arena);
        free(source);
        intern_table_free();
        return 2;
    }

    /* Step 5: Compile */
    CompileResult comp = compile(pr.program, source);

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

int main(int argc, char* argv[]) {
    /* Initialize diagnostic system (color detection) */
    diagnostic_init();

    /* No arguments -> launch REPL */
    if (argc == 1) {
        run_repl();
        return 0;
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

    /* Parse optional flags */
    for (int i = flags_start; i < argc; i++) {
        if (strcmp(argv[i], "--disassemble") == 0) {
            flag_disassemble = true;
        } else if (strcmp(argv[i], "--debug") == 0) {
            flag_debug = true;
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            print_usage();
            return 2;
        }
    }

    return run_file(file_path, flag_disassemble, flag_debug);
}
