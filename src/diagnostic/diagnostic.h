#ifndef PEPPER_DIAGNOSTIC_H
#define PEPPER_DIAGNOSTIC_H

#include <stdbool.h>

typedef enum {
    DIAG_ERROR,
    DIAG_WARNING,
    DIAG_NOTE,
} DiagLevel;

typedef struct {
    DiagLevel level;
    const char* message;       /* Main error message */
    const char* suggestion;    /* Fix suggestion (NULL if none), e.g. "Did you mean `fetch`?" */
    int line;                  /* 1-based line number */
    int column;                /* 1-based column number */
    int length;                /* Length of underline (0 or 1 = caret only) */
} Diagnostic;

/* Initialize diagnostic system (call once at startup).
 * Detects terminal support for ANSI colors. */
void diagnostic_init(void);

/* Returns true if color output is supported (stderr is terminal + NO_COLOR not set). */
bool diagnostic_supports_color(void);

/* Force color on or off (for testing). Pass -1 to reset to auto-detect. */
void diagnostic_set_color(int on);

/* Format a diagnostic into buf (up to buf_size bytes).
 * source = full source code, file_path = file name (can be NULL for "<source>").
 * Returns bytes written (excluding null terminator).
 *
 * Output format (Rust-style with dog prefix):
 *   error: Ruh-roh! Expected int but got str
 *    --> examples/demo.poodle:7:5
 *     |
 *   7 | let x = "hello" + 3
 *     |         ^^^^^^^
 *     = help: Try using to_int() to convert the string
 */
int format_diagnostic(const Diagnostic* diag, const char* source,
                      const char* file_path, char* buf, int buf_size);

/* Helper: format and print an array of errors (parse or check) to stderr.
 * Each error must have { const char* message; int line; int column; } layout.
 * 'error_size' is sizeof(one error struct), 'error_base' is a pointer to the
 * first error. This avoids depending on parser/checker headers. */
void print_errors(const void* error_base, int error_count, int error_size,
                  const char* source, const char* file_path);

#endif /* PEPPER_DIAGNOSTIC_H */
