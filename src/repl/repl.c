/* Pepper REPL -- interactive Read-Eval-Print Loop with linenoise.
 *
 * Features:
 *   - Branded prompt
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

/* Line-editing backends. Linenoise needs termios, which exists neither on
 * Windows nor in a browser build:
 *   - _WIN32:     minimal fallback reading whole lines with fgets.
 *   - __EMSCRIPTEN__: the host page owns all line editing; run_repl() is never
 *                 called there -- web_repl_init/web_repl_eval below drive the
 *                 same pipeline one input at a time. Stubs keep the rest of
 *                 this file compiling unchanged.
 *   - otherwise:  real linenoise. */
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

#elif defined(__EMSCRIPTEN__)

static char* linenoise(const char* prompt) { (void)prompt; return NULL; }
static void linenoiseFree(void* ptr) { (void)ptr; }
static int linenoiseHistoryAdd(const char* line) { (void)line; return 0; }
static void linenoiseSetMultiLine(int ml) { (void)ml; }
static int linenoiseHistorySetMaxLen(int len) { (void)len; return 0; }

typedef struct { size_t len; char** cvec; } linenoiseCompletions;
typedef void(linenoiseCompletionCallback)(const char*, linenoiseCompletions*);
static void linenoiseSetCompletionCallback(linenoiseCompletionCallback* fn) { (void)fn; }
static void linenoiseAddCompletion(linenoiseCompletions* lc, const char* s) {
    (void)lc; (void)s;
}

#else
#include "repl/linenoise.h"
#endif

/* ---- Tab-completion keyword list ---- */

/* Shared by the linenoise callback and the WASM completion API. */
static const char* const repl_keywords[] = {
    "let", "mut", "fn", "bark", "sniff", "esniff", "else",
    "loop", "while", "in", "step", "fetch", "sit", "stay", "breed",
    "enum", "trick", "static", "paw", "extends", "override", "super",
    "dig", "bone", "true", "false", "not", "and", "or",
    "retrieve", "from", "input",
    "ok", "err", "something", "nothing", "snag", NULL
};

/* ---- Tab completion ---- */

/* Module-level VM pointer for the completion callback to access globals. */
static VM* repl_vm = NULL;

static void completion_callback(const char* buf, linenoiseCompletions* lc) {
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
    for (int i = 0; repl_keywords[i] != NULL; i++) {
        if (strncmp(word, repl_keywords[i], (size_t)word_len) == 0) {
            char completion[512];
            snprintf(completion, sizeof(completion), "%.*s%s",
                     (int)(word - buf), buf, repl_keywords[i]);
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

/* String/comment-aware scan shared by check_multiline() and the WASM REPL API.
 * Returns true for unclosed delimiters, strings, or nested block comments.
 * out_trailing_colon receives whether the final code character is a block-
 * opening colon. Delimiters and colons inside strings/comments are ignored. */
static bool scan_continuation(const char* s, int len, bool* out_trailing_colon) {
    int open_parens = 0, open_brackets = 0, open_braces = 0;
    int string_delimiter = 0;
    bool raw_string = false;
    int block_comment_depth = 0;
    bool in_line_comment = false;
    char last_code_char = '\0';

    for (int i = 0; i < len; i++) {
        char ch = s[i];

        if (block_comment_depth > 0) {
            if (ch == '#' && i + 1 < len && s[i + 1] == '|') {
                block_comment_depth++;
                i++;
            } else if (ch == '|' && i + 1 < len && s[i + 1] == '#') {
                block_comment_depth--;
                i++;
            }
            continue;
        }

        if (in_line_comment) {
            if (ch == '\n' || ch == '\r') in_line_comment = false;
            continue;
        }

        if (string_delimiter != 0) {
            if (!raw_string && ch == '\\') {
                if (i + 1 < len) i++;
                continue;
            }
            if (string_delimiter == 3 && ch == '"' && i + 2 < len &&
                s[i + 1] == '"' && s[i + 2] == '"') {
                string_delimiter = 0;
                raw_string = false;
                i += 2;
            } else if (string_delimiter == 1 && ch == '"') {
                string_delimiter = 0;
                raw_string = false;
            }
            continue;
        }

        if (ch == '#') {
            if (i + 1 < len && s[i + 1] == '|') {
                block_comment_depth = 1;
                i++;
            } else {
                in_line_comment = true;
            }
            continue;
        }

        if (ch == 'r' && i + 1 < len && s[i + 1] == '"') {
            string_delimiter = 1;
            raw_string = true;
            last_code_char = '"';
            i++;
            continue;
        }

        if (ch == '"') {
            if (i + 2 < len && s[i + 1] == '"' && s[i + 2] == '"') {
                string_delimiter = 3;
                i += 2;
            } else {
                string_delimiter = 1;
            }
            last_code_char = '"';
            continue;
        }

        if (ch != ' ' && ch != '\t' && ch != '\n' && ch != '\r') {
            last_code_char = ch;
        }

        switch (ch) {
            case '(': open_parens++; break;
            case ')': open_parens--; break;
            case '[': open_brackets++; break;
            case ']': open_brackets--; break;
            case '{': open_braces++; break;
            case '}': open_braces--; break;
            default: break;
        }
    }

    if (out_trailing_colon != NULL) {
        *out_trailing_colon = string_delimiter == 0 &&
                              block_comment_depth == 0 &&
                              last_code_char == ':';
    }

    /* Regular, raw, and f-strings cannot cross a newline in the lexer. Submit
     * an unterminated one immediately so the user sees its syntax error rather
     * than being trapped in a continuation prompt. Triple strings can span
     * lines and therefore remain structurally incomplete. */
    if (string_delimiter == 1) return false;
    return open_parens > 0 || open_brackets > 0 || open_braces > 0 ||
           string_delimiter == 3 || block_comment_depth > 0;
}

int repl_continuation_flags(const char* input) {
    if (input == NULL || input[0] == '\0') return 0;
    bool trailing_colon = false;
    int flags = 0;
    if (scan_continuation(input, (int)strlen(input), &trailing_colon)) flags |= 1;
    if (trailing_colon) flags |= 2;
    return flags;
}

/* Check if the input requires continuation lines.
 * Returns a malloc'd string with the full (possibly multi-line) input.
 * Caller must free the returned string. */
static char* check_multiline(char* first_line) {
    int len = (int)strlen(first_line);

    bool trailing_colon = false;
    bool needs_more = scan_continuation(first_line, len, &trailing_colon) || trailing_colon;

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
        if (trailing_colon && cont_len == 0 &&
            !scan_continuation(result, (int)used, NULL)) {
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

        /* Re-check structural continuation. A colon reached after balancing a
         * multi-line header switches into block mode. */
        bool next_trailing_colon = false;
        bool structurally_incomplete = scan_continuation(
            result, (int)used, &next_trailing_colon);
        if (next_trailing_colon) trailing_colon = true;
        if (!trailing_colon && !structurally_incomplete) {
            linenoiseFree(cont);
            break;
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
        /* Exclude bark()/assert() calls -- they return void */
        bool is_void_builtin = (expr->type == NODE_CALL &&
                         expr->call.callee->type == NODE_IDENTIFIER &&
                         ((expr->call.callee->identifier.name.length == 4 &&
                           memcmp(expr->call.callee->identifier.name.start, "bark", 4) == 0) ||
                          (expr->call.callee->identifier.name.length == 6 &&
                           memcmp(expr->call.callee->identifier.name.start, "assert", 6) == 0)));
        is_displayable_expr = !is_void_builtin;
    }

    CheckerStateSnapshot checker_snapshot;
    checker_state_snapshot_take(checker_state, &checker_snapshot);

    /* Type-check in REPL mode with persistent checker state */
    CheckResult cr = check_repl(pr.program, input, &arena, checker_state);
    if (cr.had_error) {
        print_errors(cr.errors, cr.error_count, sizeof(TypeErrorInfo), input, "<repl>");
        checker_state_snapshot_discard(&checker_snapshot);
        arena_destroy(&arena);
        return;
    }

    /* Snapshot CompilerGlobals count before compilation.
     * If vm_interpret() later fails, we roll back to this count. */
    int compiler_globals_count_snap = globals->count;

    CompilerRegistrySnapshot registry_snapshot;
    compiler_registry_snapshot_take(&registry_snapshot);

    /* Compile in REPL mode with persistent globals state */
    CompileResult comp = compile_repl_persistent(pr.program, input, globals);
    arena_destroy(&arena);

    if (comp.had_error) {
        checker_state_snapshot_restore(checker_state, &checker_snapshot);
        compiler_registry_snapshot_restore(&registry_snapshot);
        return;
    }

    /* Snapshot VM globals immediately before execution (after successful compile). */
    GlobalsSnapshot snap = globals_snapshot_take(&vm->globals);

    /* Execute */
    InterpretResult result = vm_interpret(vm, comp.function, input, "<repl>");

    if (result == INTERPRET_OK) {
        globals_snapshot_discard(&snap);
        checker_state_snapshot_discard(&checker_snapshot);
    } else {
        /* Runtime error: restore all three persistent states to pre-input values. */
        globals_snapshot_restore(&vm->globals, &snap);

        /* Roll back CompilerGlobals: remove entries added during this input. */
        globals->count = compiler_globals_count_snap;

        checker_state_snapshot_restore(checker_state, &checker_snapshot);
        compiler_registry_snapshot_restore(&registry_snapshot);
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

    /* REPL prompt with the project mark (UTF-8 U+1F415). */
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

    printf("\nGoodbye!\n");

    /* Cleanup */
    repl_vm = NULL;
    compiler_cleanup_repl_registries();
    compiler_globals_free(&compiler_globals);
    checker_state_free(&checker_state);
    vm_free(&vm);
    intern_table_free();
}

/* ---- Web REPL API (WASM build only) ----
 *
 * The docs site's live REPL loads this module and drives the exact same
 * pipeline as run_repl() from JavaScript, one complete input at a time:
 *
 *   web_repl_init()                 once per page load; prints the banner
 *   web_repl_eval(input)            evaluate one input (multi-line inputs are
 *                                   joined with '\n' by the host)
 *   web_repl_input_incomplete(buf)  0 when buf is a complete input, otherwise
 *                                   bit flags: 1 = incomplete syntax,
 *                                   2 = trailing colon opens a block
 *   web_repl_completions(prefix)    JSON array of candidates; valid until the
 *                                   next call
 *   web_repl_shutdown()             release everything (page reload does too)
 *
 * Program output goes through stdout/stderr, which the Emscripten runtime
 * forwards to Module.print / Module.printErr on the JS side. */
#ifdef __EMSCRIPTEN__
#include <emscripten.h>

static VM g_web_vm;
static CompilerGlobals g_web_compiler_globals;
static CheckerState g_web_checker_state;
static bool g_web_initialized = false;

EMSCRIPTEN_KEEPALIVE
int web_repl_init(void) {
    if (g_web_initialized) return 1;
    diagnostic_init();

    intern_table_init();

    vm_init(&g_web_vm);
    register_builtin_natives(&g_web_vm);
    register_all_stdlib();

    compiler_globals_init(&g_web_compiler_globals);
    compiler_globals_preregister_natives(&g_web_compiler_globals);

    checker_state_init(&g_web_checker_state);
    checker_state_preregister_natives(&g_web_checker_state);

    g_web_initialized = true;
    printf("Pepper REPL v0.1.0 -- Type expressions to evaluate\n");
    fflush(stdout);
    return 0;
}

EMSCRIPTEN_KEEPALIVE
void web_repl_eval(const char* input) {
    if (!g_web_initialized || input == NULL) return;
    repl_execute(&g_web_vm, input, &g_web_compiler_globals, &g_web_checker_state);
    fflush(stdout);
    fflush(stderr);
}

EMSCRIPTEN_KEEPALIVE
int web_repl_input_incomplete(const char* input) {
    return repl_continuation_flags(input);
}

/* Append one JSON string entry ("name",) at pos, honoring cap.
 * Returns the new position; leaves dst untouched when out of room. */
static size_t web_append_json_entry(char* dst, size_t cap, size_t pos,
                                    const char* name, int name_len) {
    if (pos + (size_t)name_len + 4 >= cap) return pos;
    dst[pos++] = '"';
    memcpy(dst + pos, name, (size_t)name_len);
    pos += (size_t)name_len;
    dst[pos++] = '"';
    dst[pos++] = ',';
    return pos;
}

EMSCRIPTEN_KEEPALIVE
const char* web_repl_completions(const char* buf) {
    static char json[8192];
    size_t pos = 0;
    json[pos++] = '[';

    if (buf != NULL && buf[0] != '\0') {
        int len = (int)strlen(buf);
        /* Find the last word (after space, paren, comma, etc.) -- mirrors
         * completion_callback above so native and web behave identically. */
        const char* word = buf;
        for (int i = len - 1; i >= 0; i--) {
            if (buf[i] == ' ' || buf[i] == '(' || buf[i] == ',' || buf[i] == '.') {
                word = buf + i + 1;
                break;
            }
        }
        int word_len = (int)(buf + len - word);

        if (word_len > 0) {
            for (int i = 0; repl_keywords[i] != NULL; i++) {
                if (strncmp(word, repl_keywords[i], (size_t)word_len) == 0) {
                    pos = web_append_json_entry(json, sizeof(json), pos,
                                                repl_keywords[i],
                                                (int)strlen(repl_keywords[i]));
                }
            }

            if (g_web_initialized && g_web_vm.globals.entries != NULL) {
                for (int i = 0; i < g_web_vm.globals.capacity; i++) {
                    Entry* entry = &g_web_vm.globals.entries[i];
                    if (entry->is_occupied && !entry->is_tombstone &&
                        entry->key != NULL && entry->key_length > 0 &&
                        entry->key_length >= word_len &&
                        strncmp(word, entry->key, (size_t)word_len) == 0) {
                        pos = web_append_json_entry(json, sizeof(json), pos,
                                                    entry->key, entry->key_length);
                    }
                }
            }
        }
    }

    /* Replace trailing comma with closing bracket */
    if (pos > 1 && json[pos - 1] == ',') pos--;
    json[pos++] = ']';
    json[pos] = '\0';
    return json;
}

EMSCRIPTEN_KEEPALIVE
void web_repl_shutdown(void) {
    if (!g_web_initialized) return;
    compiler_cleanup_repl_registries();
    compiler_globals_free(&g_web_compiler_globals);
    checker_state_free(&g_web_checker_state);
    vm_free(&g_web_vm);
    intern_table_free();
    g_web_initialized = false;
}

#endif /* __EMSCRIPTEN__ */
