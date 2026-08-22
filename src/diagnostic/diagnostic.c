/* Expose fileno() on POSIX systems with strict C17 mode. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "diagnostic/diagnostic.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <io.h>
#define isatty _isatty
#define fileno _fileno
#else
#include <unistd.h>
#endif

/* ---------- ANSI color codes ---------- */

#define ANSI_RED     "\033[31m"
#define ANSI_YELLOW  "\033[33m"
#define ANSI_CYAN    "\033[36m"
#define ANSI_BOLD    "\033[1m"
#define ANSI_RESET   "\033[0m"

/* ---------- Color state ---------- */

static int use_color = 0;     /* 0 = no color, 1 = color */
static int color_forced = -1; /* -1 = auto-detect, 0 = off, 1 = on */

void diagnostic_init(void) {
    if (color_forced >= 0) {
        use_color = color_forced;
        return;
    }
    /* Auto-detect: stderr must be a terminal and NO_COLOR must not be set */
#ifdef _MSC_VER
    char* no_color = NULL;
    size_t nc_len = 0;
    _dupenv_s(&no_color, &nc_len, "NO_COLOR");
    use_color = isatty(fileno(stderr)) && (no_color == NULL);
    free(no_color);
#else
    use_color = isatty(fileno(stderr)) && (getenv("NO_COLOR") == NULL);
#endif
}

bool diagnostic_supports_color(void) {
    return use_color != 0;
}

void diagnostic_set_color(int on) {
    if (on < 0) {
        color_forced = -1;
        /* Re-detect */
#ifdef _MSC_VER
        char* no_color = NULL;
        size_t nc_len = 0;
        _dupenv_s(&no_color, &nc_len, "NO_COLOR");
        use_color = isatty(fileno(stderr)) && (no_color == NULL);
        free(no_color);
#else
        use_color = isatty(fileno(stderr)) && (getenv("NO_COLOR") == NULL);
#endif
    } else {
        color_forced = on;
        use_color = on;
    }
}

/* ---------- Dog-themed prefixes ---------- */

static const char* dog_prefixes[] = {
    "Ruh-roh!",
    "Bad fetch!",
    "No biscuit!",
    "Pawse right there!",
    "Yelp!",
};
#define DOG_PREFIX_COUNT 5

/* Deterministic prefix selection based on message hash. */
static const char* pick_dog_prefix(const char* message) {
    if (message == NULL) return dog_prefixes[0];
    unsigned int hash = 0;
    /* Use first 32 chars (or whole message if shorter) */
    for (int i = 0; i < 32 && message[i] != '\0'; i++) {
        hash += (unsigned int)(unsigned char)message[i];
    }
    return dog_prefixes[hash % DOG_PREFIX_COUNT];
}

/* ---------- Helper: write to buffer with bounds checking ---------- */

/* snprintf wrapper that tracks position. Returns new position. */
static int buf_printf(char* buf, int buf_size, int pos, const char* fmt, ...) {
    if (pos >= buf_size - 1) return pos;
    va_list args;
    va_start(args, fmt);
    int written = vsnprintf(buf + pos, (size_t)(buf_size - pos), fmt, args);
    va_end(args);
    if (written < 0) return pos;
    if (pos + written >= buf_size) return buf_size - 1;
    return pos + written;
}

/* Write a string literal to buffer. */
static int buf_str(char* buf, int buf_size, int pos, const char* s) {
    if (pos >= buf_size - 1 || s == NULL) return pos;
    int len = (int)strlen(s);
    if (pos + len >= buf_size) len = buf_size - 1 - pos;
    memcpy(buf + pos, s, (size_t)len);
    return pos + len;
}

/* ---------- Source line extraction ---------- */

/* Walk source to find the start of line N (1-based). Returns NULL if not found. */
static const char* find_line(const char* source, int target_line) {
    if (source == NULL || target_line < 1) return NULL;
    const char* ptr = source;
    int current = 1;
    while (current < target_line && *ptr != '\0') {
        if (*ptr == '\n') current++;
        ptr++;
    }
    return (current == target_line) ? ptr : NULL;
}

/* Find end of line (newline or NUL). */
static int line_len(const char* line_start) {
    if (line_start == NULL) return 0;
    const char* end = line_start;
    while (*end != '\0' && *end != '\n' && *end != '\r') end++;
    return (int)(end - line_start);
}

/* Count digits in a number for gutter alignment. */
static int digit_count(int n) {
    if (n <= 0) return 1;
    int d = 0;
    while (n > 0) { d++; n /= 10; }
    return d;
}

/* ---------- format_diagnostic ---------- */

int format_diagnostic(const Diagnostic* diag, const char* source,
                      const char* file_path, char* buf, int buf_size) {
    if (!diag || !buf || buf_size <= 0) return 0;

    int pos = 0;
    const char* fp = file_path ? file_path : "<source>";
    const char* msg = diag->message ? diag->message : "unknown error";
    const char* dog = pick_dog_prefix(msg);

    int line = diag->line;
    int col = diag->column;
    int uline_len = diag->length;  /* underline length */

    int gutter_width = digit_count(line);

    /* --- Line 1: level prefix + dog prefix + message --- */
    if (diag->level == DIAG_ERROR) {
        if (use_color) {
            pos = buf_str(buf, buf_size, pos, ANSI_BOLD ANSI_RED "error" ANSI_RESET ANSI_BOLD ": ");
        } else {
            pos = buf_str(buf, buf_size, pos, "error: ");
        }
    } else if (diag->level == DIAG_WARNING) {
        if (use_color) {
            pos = buf_str(buf, buf_size, pos, ANSI_BOLD ANSI_YELLOW "warning" ANSI_RESET ANSI_BOLD ": ");
        } else {
            pos = buf_str(buf, buf_size, pos, "warning: ");
        }
    } else {
        if (use_color) {
            pos = buf_str(buf, buf_size, pos, ANSI_BOLD ANSI_CYAN "note" ANSI_RESET ANSI_BOLD ": ");
        } else {
            pos = buf_str(buf, buf_size, pos, "note: ");
        }
    }

    /* Dog prefix + message */
    pos = buf_str(buf, buf_size, pos, dog);
    pos = buf_str(buf, buf_size, pos, " ");
    pos = buf_str(buf, buf_size, pos, msg);
    if (use_color) {
        pos = buf_str(buf, buf_size, pos, ANSI_RESET);
    }
    pos = buf_str(buf, buf_size, pos, "\n");

    /* --- Line 2: location -->  --- */
    if (use_color) {
        pos = buf_printf(buf, buf_size, pos, " " ANSI_CYAN "-->" ANSI_RESET " %s:%d:%d\n", fp, line, col);
    } else {
        pos = buf_printf(buf, buf_size, pos, " --> %s:%d:%d\n", fp, line, col);
    }

    /* --- Line 3: empty gutter separator --- */
    if (use_color) {
        pos = buf_printf(buf, buf_size, pos, "%*s" ANSI_CYAN "|" ANSI_RESET "\n", gutter_width + 1, "");
    } else {
        pos = buf_printf(buf, buf_size, pos, "%*s|\n", gutter_width + 1, "");
    }

    /* --- Line 4: source line --- */
    if (source != NULL) {
        const char* line_start = find_line(source, line);
        if (line_start != NULL) {
            int len = line_len(line_start);
            /* Truncate very long lines */
            int display_len = len;
            bool truncated = false;
            if (display_len > 120) {
                display_len = 117;
                truncated = true;
            }

            if (use_color) {
                pos = buf_printf(buf, buf_size, pos, ANSI_CYAN "%d" ANSI_RESET " " ANSI_CYAN "|" ANSI_RESET " ", line);
            } else {
                pos = buf_printf(buf, buf_size, pos, "%d | ", line);
            }
            /* Write the source line text */
            if (pos + display_len < buf_size) {
                memcpy(buf + pos, line_start, (size_t)display_len);
                pos += display_len;
            }
            if (truncated) {
                pos = buf_str(buf, buf_size, pos, "...");
            }
            pos = buf_str(buf, buf_size, pos, "\n");

            /* --- Line 5: underline --- */
            if (use_color) {
                pos = buf_printf(buf, buf_size, pos, "%*s" ANSI_CYAN "|" ANSI_RESET, gutter_width + 1, "");
            } else {
                pos = buf_printf(buf, buf_size, pos, "%*s|", gutter_width + 1, "");
            }

            /* Spaces to reach caret position */
            for (int i = 0; i < col; i++) {
                if (pos < buf_size - 1) buf[pos++] = ' ';
            }

            /* Underline carets */
            int caret_count = (uline_len > 1) ? uline_len : 1;
            if (use_color) {
                pos = buf_str(buf, buf_size, pos, ANSI_RED);
            }
            for (int i = 0; i < caret_count; i++) {
                if (pos < buf_size - 1) buf[pos++] = '^';
            }
            if (use_color) {
                pos = buf_str(buf, buf_size, pos, ANSI_RESET);
            }
            pos = buf_str(buf, buf_size, pos, "\n");
        }
    }

    /* --- Optional: help suggestion --- */
    if (diag->suggestion != NULL) {
        if (use_color) {
            pos = buf_printf(buf, buf_size, pos, "%*s" ANSI_CYAN "=" ANSI_RESET " help: %s\n",
                             gutter_width + 1, "", diag->suggestion);
        } else {
            pos = buf_printf(buf, buf_size, pos, "%*s= help: %s\n",
                             gutter_width + 1, "", diag->suggestion);
        }
    }

    /* Null-terminate */
    if (pos < buf_size) {
        buf[pos] = '\0';
    } else {
        buf[buf_size - 1] = '\0';
    }

    return pos;
}

/* Generic error printer for arrays of {message, line, column} structs. */
void print_errors(const void* error_base, int error_count, int error_size,
                  const char* source, const char* file_path) {
    char buf[2048];
    const char* ptr = (const char*)error_base;
    for (int i = 0; i < error_count; i++) {
        /* All error structs start with { const char* message; int line; int column; } */
        const char* message;
        int line, column;
        memcpy(&message, ptr, sizeof(const char*));
        memcpy(&line, ptr + sizeof(const char*), sizeof(int));
        memcpy(&column, ptr + sizeof(const char*) + sizeof(int), sizeof(int));

        Diagnostic diag;
        diag.level = DIAG_ERROR;
        diag.message = message;
        diag.suggestion = NULL;
        diag.line = line;
        diag.column = column;
        diag.length = 0;
        int written = format_diagnostic(&diag, source, file_path, buf, (int)sizeof(buf));
        if (written > 0) {
            fprintf(stderr, "%s", buf);
        }
        ptr += error_size;
    }
}
