/* Pepper REPL -- interactive Read-Eval-Print Loop with linenoise.
 *
 * Features:
 *   - Dog emoji prompt
 *   - Expression result display with "=> " prefix
 *   - Multi-line input (trailing colon / unbalanced brackets)
 *   - Command history (up/down arrows)
 *   - Tab completion (keywords + user-defined globals from VM)
 *   - Persistent VM state across REPL inputs
 */

#include "repl/repl.h"
#include "parser/parser.h"
#include "checker/checker.h"
#include "compiler/compiler.h"
#include "vm/vm.h"
#include "vm/object.h"
#include "vm/value.h"
#include "stdlib/stdlib.h"
#include "diagnostic/diagnostic.h"
#include "common/arena.h"
#include "common/table.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* On Windows, linenoise is not available (no termios).
 * Provide a minimal fallback using fgets. */
#ifdef _WIN32

static char repl_buf[4096];

static char* linenoise(const char* prompt) {
    printf("%s", prompt);
    fflush(stdout);
    if (fgets(repl_buf, (int)sizeof(repl_buf), stdin) == NULL) {
        return NULL;
    }
    /* Strip trailing newline */
    size_t len = strlen(repl_buf);
    if (len > 0 && repl_buf[len - 1] == '\n') repl_buf[len - 1] = '\0';
    size_t slen = strlen(repl_buf);
    char* copy = malloc(slen + 1);
    if (copy) memcpy(copy, repl_buf, slen + 1);
    return copy;
}

static void linenoiseFree(void* ptr) { free(ptr); }
static int linenoiseHistoryAdd(const char* line) { (void)line; return 0; }
static void linenoiseSetMultiLine(int ml) { (void)ml; }
static int linenoiseHistorySetMaxLen(int len) { (void)len; return 0; }

/* No-op completion types for Windows */
typedef struct { size_t len; char** cvec; } linenoiseCompletions;
typedef void(linenoiseCompletionCallback)(const char*, linenoiseCompletions*);
static void linenoiseSetCompletionCallback(linenoiseCompletionCallback* fn) { (void)fn; }
static void linenoiseAddCompletion(linenoiseCompletions* lc, const char* s) {
    (void)lc; (void)s;
}

#else
#include "repl/linenoise.h"
#endif

/* ---- Tab completion ---- */

/* Module-level VM pointer for the completion callback to access globals. */
static VM* repl_vm = NULL;

static void completion_callback(const char* buf, linenoiseCompletions* lc) {
    static const char* keywords[] = {
        "let", "mut", "fn", "bark", "sniff", "esniff", "else",
        "loop", "while", "in", "fetch", "sit", "stay", "breed",
        "trick", "paw", "true", "false", "not", "and", "or",
        "retrieve", "from", "input", NULL
    };

    int len = (int)strlen(buf);
    if (len == 0) return;

    /* Find the last word (after space, paren, comma, etc.) */
    const char* word = buf;
    for (int i = len - 1; i >= 0; i--) {
        if (buf[i] == ' ' || buf[i] == '(' || buf[i] == ',' || buf[i] == '.') {
            word = buf + i + 1;
            break;
        }
    }
    int word_len = (int)(buf + len - word);
    if (word_len == 0) return;

    /* 1. Complete keywords */
    for (int i = 0; keywords[i] != NULL; i++) {
        if (strncmp(word, keywords[i], (size_t)word_len) == 0) {
            char completion[512];
            snprintf(completion, sizeof(completion), "%.*s%s",
                     (int)(word - buf), buf, keywords[i]);
            linenoiseAddCompletion(lc, completion);
        }
    }

    /* 2. Complete user-defined variable names from VM globals table */
    if (repl_vm != NULL && repl_vm->globals.entries != NULL) {
        for (int i = 0; i < repl_vm->globals.capacity; i++) {
            Entry* entry = &repl_vm->globals.entries[i];
            if (entry->is_occupied && !entry->is_tombstone &&
                entry->key != NULL && entry->key_length > 0) {
                const char* name = entry->key;
                int name_len = entry->key_length;
                if (name_len >= word_len &&
                    strncmp(word, name, (size_t)word_len) == 0) {
                    char completion[512];
                    snprintf(completion, sizeof(completion), "%.*s%.*s",
                             (int)(word - buf), buf, name_len, name);
                    linenoiseAddCompletion(lc, completion);
                }
            }
        }
    }
}

/* ---- Multi-line detection ---- */

/* Check if the input requires continuation lines.
 * Returns a malloc'd string with the full (possibly multi-line) input.
 * Caller must free the returned string. */
static char* check_multiline(char* first_line) {
    int len = (int)strlen(first_line);

    /* Count unbalanced brackets/parens/braces */
    int open_parens = 0, open_brackets = 0, open_braces = 0;
    bool in_string = false;

    for (int i = 0; i < len; i++) {
        char ch = first_line[i];
        if (ch == '"' && (i == 0 || first_line[i - 1] != '\\')) {
            in_string = !in_string;
            continue;
        }
        if (in_string) continue;

        switch (ch) {
            case '(': open_parens++; break;
            case ')': open_parens--; break;
            case '[': open_brackets++; break;
            case ']': open_brackets--; break;
            case '{': open_braces++; break;
            case '}': open_braces--; break;
        }
    }

    /* Check for trailing colon (block opener) */
    bool trailing_colon = false;
    if (!in_string) {
        for (int i = len - 1; i >= 0; i--) {
            if (first_line[i] == ' ' || first_line[i] == '\t') continue;
            if (first_line[i] == ':') trailing_colon = true;
            break;
        }
    }

    bool needs_more = (open_parens > 0 || open_brackets > 0 || open_braces > 0 || trailing_colon);

    if (!needs_more) {
        /* Single line: return a copy */
        char* copy = malloc((size_t)len + 1);
        if (copy) {
            memcpy(copy, first_line, (size_t)len);
            copy[len] = '\0';
        }
        return copy;
    }

    /* Accumulate lines */
    size_t capacity = 1024;
    size_t used = (size_t)len;
    char* result = malloc(capacity);
    if (!result) return NULL;
    memcpy(result, first_line, (size_t)len);

    while (true) {
        char* cont = linenoise("...> ");
        if (cont == NULL) break; /* EOF / Ctrl+D */

        int cont_len = (int)strlen(cont);

        /* For block mode (trailing colon): empty line ends the block */
        if (trailing_colon && cont_len == 0) {
            linenoiseFree(cont);
            break;
        }

        /* Ensure capacity for newline + cont_len + null */
        while (used + 1 + (size_t)cont_len + 1 > capacity) {
            capacity *= 2;
            char* tmp = realloc(result, capacity);
            if (!tmp) { linenoiseFree(cont); break; }
            result = tmp;
        }

        result[used] = '\n';
        used++;
        memcpy(result + used, cont, (size_t)cont_len);
        used += (size_t)cont_len;

        /* Re-check balance for bracket continuation */
        if (!trailing_colon) {
            in_string = false;
            open_parens = 0;
            open_brackets = 0;
            open_braces = 0;
            for (size_t i = 0; i < used; i++) {
                char ch = result[i];
                if (ch == '"' && (i == 0 || result[i - 1] != '\\')) {
                    in_string = !in_string;
                    continue;
                }
                if (in_string) continue;
                switch (ch) {
                    case '(': open_parens++; break;
                    case ')': open_parens--; break;
                    case '[': open_brackets++; break;
                    case ']': open_brackets--; break;
                    case '{': open_braces++; break;
                    case '}': open_braces--; break;
                }
            }
            if (open_parens <= 0 && open_brackets <= 0 && open_braces <= 0) {
                linenoiseFree(cont);
                break;
            }
        }

        linenoiseFree(cont);
    }

    result[used] = '\0';
    return result;
}

/* ---- VM globals snapshot/restore for runtime error recovery ---- */

typedef struct {
    Entry*        saved_entries;       /* malloc'd copy of vm->globals.entries array */
    int           saved_capacity;
    int           saved_count;
    GlobalEntry** saved_global_copies; /* malloc'd array[saved_capacity] of copied GlobalEntry structs */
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
    /* Free GlobalEntry* objects that are NEW (not present in snapshot). */
    for (int i = 0; i < globals->capacity; i++) {
        Entry* e = &globals->entries[i];
        if (!e->is_occupied || e->is_tombstone || e->value == NULL) continue;
        bool was_in_snap = (i < snap->saved_capacity) &&
                           snap->saved_entries[i].is_occupied &&
                           !snap->saved_entries[i].is_tombstone;
        if (!was_in_snap) {
            free(e->value); /* free the new GlobalEntry* */
        }
    }

    /* Restore the entries array. */
    free(globals->entries);
    globals->entries  = snap->saved_entries;
    globals->capacity = snap->saved_capacity;
    globals->count    = snap->saved_count;
    snap->saved_entries = NULL;

    /* Write saved GlobalEntry values back to pre-existing live entries. */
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

/* ---- REPL execution ---- */

/* Execute a single REPL input. The VM persists across calls.
 * If the input is a single expression statement, display its value with "=> ". */
static void repl_execute(VM* vm, const char* input, CompilerGlobals* globals, CheckerState* checker_state) {
    /* Create per-iteration arena (64 KB) */
    Arena arena = arena_create(64 * 1024);

    /* Parse */
    ParseResult pr = parse(input, &arena);
    if (pr.had_error) {
        print_errors(pr.errors, pr.error_count, sizeof(ParseError), input, "<repl>");
        arena_destroy(&arena);
        return;
    }

    /* Detect if input is a single expression statement (not a bark/function call
     * that returns void). Only these should display "=> result". */
    bool is_displayable_expr = false;
    if (pr.program != NULL &&
        pr.program->type == NODE_PROGRAM &&
        pr.program->program.stmt_count == 1 &&
        pr.program->program.stmts[0]->type == NODE_EXPRESSION_STMT) {
        ASTNode* expr = pr.program->program.stmts[0]->expr_stmt.expr;
        /* Exclude bark() calls -- they print output but return void */
        bool is_bark = (expr->type == NODE_CALL &&
                        expr->call.callee->type == NODE_IDENTIFIER &&
                        expr->call.callee->identifier.name.length == 4 &&
                        memcmp(expr->call.callee->identifier.name.start, "bark", 4) == 0);
        is_displayable_expr = !is_bark;
    }

    /* Snapshot CheckerState entry counts before type-checking.
     * If vm_interpret() later fails, we roll back to these counts. */
    int symbols_count_snap   = checker_state->symbols.count;
    int functions_count_snap = checker_state->functions.count;
    int breeds_count_snap    = checker_state->breeds.count;

    /* Type-check in REPL mode with persistent checker state */
    CheckResult cr = check_repl(pr.program, input, &arena, checker_state);
    if (cr.had_error) {
        print_errors(cr.errors, cr.error_count, sizeof(TypeErrorInfo), input, "<repl>");
        arena_destroy(&arena);
        return;
    }

    /* Snapshot CompilerGlobals count before compilation.
     * If vm_interpret() later fails, we roll back to this count. */
    int compiler_globals_count_snap = globals->count;

    /* Compile in REPL mode with persistent globals state */
    CompileResult comp = compile_repl_persistent(pr.program, input, globals);
    arena_destroy(&arena);

    if (comp.had_error) {
        return;
    }

    /* Snapshot VM globals immediately before execution (after successful compile). */
    GlobalsSnapshot snap = globals_snapshot_take(&vm->globals);

    /* Execute */
    InterpretResult result = vm_interpret(vm, comp.function, input, "<repl>");

    if (result == INTERPRET_OK) {
        globals_snapshot_discard(&snap);
    } else {
        /* Runtime error: restore all three persistent states to pre-input values. */
        globals_snapshot_restore(&vm->globals, &snap);

        /* Roll back CompilerGlobals: remove entries added during this input. */
        globals->count = compiler_globals_count_snap;

        /* Roll back CheckerState: remove entries added beyond snapshot counts. */
        checker_state->symbols.count   = symbols_count_snap;
        checker_state->functions.count = functions_count_snap;
        checker_state->breeds.count    = breeds_count_snap;
    }

    /* Display expression result if applicable.
     * In compile_repl mode, expression statements return their value directly
     * (no OP_FALSE void sentinel). Always print for expressions. */
    if (is_displayable_expr && result == INTERPRET_OK && vm->has_last_result) {
        printf("=> ");
        value_print(vm->last_result, stdout);
        printf("\n");
    }
}

/* ---- Main REPL entry point ---- */

void run_repl(void) {
    /* Print welcome banner */
    printf("Pepper REPL v0.1.0 -- Type expressions to evaluate, Ctrl+D to exit\n");

    /* Initialize string interning */
    intern_table_init();

    /* Initialize VM with persistent state */
    VM vm;
    vm_init(&vm);
    register_builtin_natives(&vm);
    register_all_stdlib();

    /* Initialize persistent compiler state for REPL globals */
    CompilerGlobals compiler_globals;
    compiler_globals_init(&compiler_globals);
    compiler_globals_preregister_natives(&compiler_globals);

    /* Initialize persistent checker state for REPL type checking */
    CheckerState checker_state;
    checker_state_init(&checker_state);
    checker_state_preregister_natives(&checker_state);

    /* Set up linenoise */
    linenoiseSetMultiLine(1);
    linenoiseHistorySetMaxLen(256);

    /* Set up tab completion */
    repl_vm = &vm;
    linenoiseSetCompletionCallback(completion_callback);

    /* REPL prompt with dog emoji (UTF-8: F0 9F 90 95 = U+1F415 DOG) */
    const char* prompt = "\xF0\x9F\x90\x95 pepper> ";

    /* Main loop */
    char* line;
    while ((line = linenoise(prompt)) != NULL) {
        /* Skip empty lines */
        if (line[0] == '\0') {
            linenoiseFree(line);
            continue;
        }

        /* Check for multi-line input */
        char* full_input = check_multiline(line);
        linenoiseFree(line);

        if (full_input == NULL) continue;

        /* Add to history (guard against NULL/corrupt input) */
        if (full_input != NULL && full_input[0] != '\0') {
            linenoiseHistoryAdd(full_input);
        }

        /* Execute */
        repl_execute(&vm, full_input, &compiler_globals, &checker_state);

        free(full_input);
    }

    printf("\nGoodbye! Woof!\n");

    /* Cleanup */
    repl_vm = NULL;
    compiler_cleanup_repl_registries();
    compiler_globals_free(&compiler_globals);
    checker_state_free(&checker_state);
    vm_free(&vm);
    intern_table_free();
}
