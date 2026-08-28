#include "stdlib/stdlib.h"
#include "vm/object.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

/* Maximum length of a string produced by repeat/replace (256 MB). Guards
 * against int overflow producing an undersized malloc and a NULL dereference. */
#define STR_MAX_LEN (256 * 1024 * 1024)

/* Build an err(msg) result[T] from a C-string message. */
static Value result_err_cstr(const char* msg) {
    return OBJ_VAL(new_result_err(copy_string(msg, (int)strlen(msg))));
}

/* --- String module native functions --- */

static Value native_trim(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0])) {
        native_error("trim", "expected a string.");
        return OBJ_VAL(copy_string("", 0));
    }
    ObjString* s = AS_STRING(args[0]);
    const char* start = s->chars;
    const char* end = s->chars + s->length;

    /* Skip leading whitespace */
    while (start < end && isspace((unsigned char)*start)) start++;
    /* Skip trailing whitespace */
    while (end > start && isspace((unsigned char)*(end - 1))) end--;

    return OBJ_VAL(copy_string(start, (int)(end - start)));
}

static Value native_upper(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0])) {
        native_error("upper", "expected a string.");
        return OBJ_VAL(copy_string("", 0));
    }
    ObjString* s = AS_STRING(args[0]);
    char* buf = (char*)malloc((size_t)s->length + 1);
    for (int i = 0; i < s->length; i++) {
        buf[i] = (char)toupper((unsigned char)s->chars[i]);
    }
    buf[s->length] = '\0';
    return OBJ_VAL(take_string(buf, s->length));
}

static Value native_lower(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0])) {
        native_error("lower", "expected a string.");
        return OBJ_VAL(copy_string("", 0));
    }
    ObjString* s = AS_STRING(args[0]);
    char* buf = (char*)malloc((size_t)s->length + 1);
    for (int i = 0; i < s->length; i++) {
        buf[i] = (char)tolower((unsigned char)s->chars[i]);
    }
    buf[s->length] = '\0';
    return OBJ_VAL(take_string(buf, s->length));
}

static Value native_starts_with(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0]) || !IS_STRING(args[1])) {
        native_error("starts_with", "expected two strings.");
        return BOOL_VAL(false);
    }
    ObjString* s = AS_STRING(args[0]);
    ObjString* prefix = AS_STRING(args[1]);
    if (prefix->length > s->length) return BOOL_VAL(false);
    return BOOL_VAL(memcmp(s->chars, prefix->chars, (size_t)prefix->length) == 0);
}

static Value native_ends_with(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0]) || !IS_STRING(args[1])) {
        native_error("ends_with", "expected two strings.");
        return BOOL_VAL(false);
    }
    ObjString* s = AS_STRING(args[0]);
    ObjString* suffix = AS_STRING(args[1]);
    if (suffix->length > s->length) return BOOL_VAL(false);
    return BOOL_VAL(memcmp(s->chars + s->length - suffix->length,
                            suffix->chars, (size_t)suffix->length) == 0);
}

static Value native_replace(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0]) || !IS_STRING(args[1]) || !IS_STRING(args[2])) {
        native_error("replace", "expected three strings.");
        return OBJ_VAL(copy_string("", 0));
    }
    ObjString* haystack = AS_STRING(args[0]);
    ObjString* needle = AS_STRING(args[1]);
    ObjString* replacement = AS_STRING(args[2]);

    if (needle->length == 0) {
        /* Empty needle: return original string unchanged */
        return OBJ_VAL(copy_string(haystack->chars, haystack->length));
    }

    /* Count occurrences to compute result length */
    int count = 0;
    const char* p = haystack->chars;
    while ((p = strstr(p, needle->chars)) != NULL) {
        count++;
        p += needle->length;
    }

    if (count == 0) {
        return OBJ_VAL(copy_string(haystack->chars, haystack->length));
    }

    int64_t new_len64 = (int64_t)haystack->length
                      + (int64_t)count * ((int64_t)replacement->length - needle->length);
    if (new_len64 < 0 || new_len64 > STR_MAX_LEN) {
        native_error("replace", "resulting string is too large.");
        return OBJ_VAL(copy_string("", 0));
    }
    int new_len = (int)new_len64;
    char* buf = (char*)malloc((size_t)new_len + 1);
    if (buf == NULL) {
        native_error("replace", "out of memory building string.");
        return OBJ_VAL(copy_string("", 0));
    }
    char* dst = buf;
    p = haystack->chars;
    const char* prev = p;
    while ((p = strstr(prev, needle->chars)) != NULL) {
        int seg = (int)(p - prev);
        memcpy(dst, prev, (size_t)seg);
        dst += seg;
        memcpy(dst, replacement->chars, (size_t)replacement->length);
        dst += replacement->length;
        prev = p + needle->length;
    }
    /* Copy remaining */
    int remaining = haystack->length - (int)(prev - haystack->chars);
    memcpy(dst, prev, (size_t)remaining);
    dst += remaining;
    *dst = '\0';

    return OBJ_VAL(take_string(buf, new_len));
}

static Value native_repeat(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0]) || !IS_INT(args[1])) {
        native_error("repeat", "expected a string and an integer.");
        return OBJ_VAL(copy_string("", 0));
    }
    ObjString* s = AS_STRING(args[0]);
    int64_t count = AS_INT(args[1]);
    if (count <= 0) return OBJ_VAL(copy_string("", 0));

    if (s->length > 0 && count > (int64_t)STR_MAX_LEN / s->length) {
        native_error("repeat", "repeat count is too large.");
        return OBJ_VAL(copy_string("", 0));
    }
    int new_len = (int)((int64_t)s->length * count);
    char* buf = (char*)malloc((size_t)new_len + 1);
    if (buf == NULL) {
        native_error("repeat", "out of memory building string.");
        return OBJ_VAL(copy_string("", 0));
    }
    char* dst = buf;
    for (int64_t i = 0; i < count; i++) {
        memcpy(dst, s->chars, (size_t)s->length);
        dst += s->length;
    }
    *dst = '\0';

    return OBJ_VAL(take_string(buf, new_len));
}

static Value native_to_int(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0])) {
        native_error("to_int", "expected a string.");
        return INT_VAL(0);
    }
    ObjString* s = AS_STRING(args[0]);
    char* endptr = NULL;
    errno = 0;
    long long val = strtoll(s->chars, &endptr, 10);
    if (errno != 0 || endptr == s->chars || *endptr != '\0') {
        native_error("to_int", "could not parse string as integer.");
        return INT_VAL(0);
    }
    return INT_VAL((int64_t)val);
}

static Value native_to_float(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0])) {
        native_error("to_float", "expected a string.");
        return FLOAT_VAL(0.0);
    }
    ObjString* s = AS_STRING(args[0]);
    char* endptr = NULL;
    errno = 0;
    double val = strtod(s->chars, &endptr);
    if (errno != 0 || endptr == s->chars || *endptr != '\0') {
        native_error("to_float", "could not parse string as float.");
        return FLOAT_VAL(0.0);
    }
    return FLOAT_VAL(val);
}

/* try_int(s) -> result[int] : like to_int, but returns err(msg) on failure
 * instead of raising a runtime error. */
static Value native_try_int(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0])) {
        return result_err_cstr("try_int expects a string.");
    }
    ObjString* s = AS_STRING(args[0]);
    char* endptr = NULL;
    errno = 0;
    long long val = strtoll(s->chars, &endptr, 10);
    if (errno != 0 || endptr == s->chars || *endptr != '\0') {
        return result_err_cstr("could not parse string as integer.");
    }
    return OBJ_VAL(new_result_ok(INT_VAL((int64_t)val)));
}

/* try_float(s) -> result[float] : like to_float, but returns err(msg) on
 * failure instead of raising a runtime error. */
static Value native_try_float(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0])) {
        return result_err_cstr("try_float expects a string.");
    }
    ObjString* s = AS_STRING(args[0]);
    char* endptr = NULL;
    errno = 0;
    double val = strtod(s->chars, &endptr);
    if (errno != 0 || endptr == s->chars || *endptr != '\0') {
        return result_err_cstr("could not parse string as float.");
    }
    return OBJ_VAL(new_result_ok(FLOAT_VAL(val)));
}

static Value native_is_numeric(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0])) {
        return BOOL_VAL(false);
    }
    ObjString* s = AS_STRING(args[0]);
    if (s->length == 0) return BOOL_VAL(false);
    char* endptr = NULL;
    errno = 0;
    strtod(s->chars, &endptr);
    return BOOL_VAL(errno == 0 && endptr != s->chars && *endptr == '\0');
}

static Value native_pad_left(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0]) || !IS_INT(args[1]) || !IS_STRING(args[2])) {
        native_error("pad_left", "expected (string, int, string).");
        return OBJ_VAL(copy_string("", 0));
    }
    ObjString* s = AS_STRING(args[0]);
    int64_t width = AS_INT(args[1]);
    ObjString* pad_char = AS_STRING(args[2]);

    if (s->length >= (int)width || pad_char->length == 0) {
        return OBJ_VAL(copy_string(s->chars, s->length));
    }

    int pad_count = (int)width - s->length;
    int new_len = pad_count + s->length;
    char* buf = (char*)malloc((size_t)new_len + 1);
    /* Fill pad characters (use first char of pad_char) */
    for (int i = 0; i < pad_count; i++) {
        buf[i] = pad_char->chars[0];
    }
    memcpy(buf + pad_count, s->chars, (size_t)s->length);
    buf[new_len] = '\0';

    return OBJ_VAL(take_string(buf, new_len));
}

static Value native_pad_right(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0]) || !IS_INT(args[1]) || !IS_STRING(args[2])) {
        native_error("pad_right", "expected (string, int, string).");
        return OBJ_VAL(copy_string("", 0));
    }
    ObjString* s = AS_STRING(args[0]);
    int64_t width = AS_INT(args[1]);
    ObjString* pad_char = AS_STRING(args[2]);

    if (s->length >= (int)width || pad_char->length == 0) {
        return OBJ_VAL(copy_string(s->chars, s->length));
    }

    int pad_count = (int)width - s->length;
    int new_len = s->length + pad_count;
    char* buf = (char*)malloc((size_t)new_len + 1);
    memcpy(buf, s->chars, (size_t)s->length);
    for (int i = 0; i < pad_count; i++) {
        buf[s->length + i] = pad_char->chars[0];
    }
    buf[new_len] = '\0';

    return OBJ_VAL(take_string(buf, new_len));
}

static Value native_contains(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0]) || !IS_STRING(args[1])) {
        native_error("contains", "expected two strings.");
        return BOOL_VAL(false);
    }
    return BOOL_VAL(strstr(AS_CSTRING(args[0]), AS_CSTRING(args[1])) != NULL);
}

/* --- Code-point helpers (self-hosting tool support) ---
 * Classification functions take a one-BYTE str and use ASCII semantics:
 * any other string (empty or multi-byte) classifies as false. Non-ASCII
 * characters are never valid in identifiers or numeric literals, so the
 * lexer never needs Unicode classification. */

static Value native_chr(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_INT(args[0])) {
        native_error("chr", "expected an int code point.");
        return OBJ_VAL(copy_string("", 0));
    }
    int64_t cp = AS_INT(args[0]);
    if (cp < 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
        native_error("chr", "code point out of range [0, 0x10FFFF] (surrogates excluded).");
        return OBJ_VAL(copy_string("", 0));
    }
    char buf[4];
    int len = 0;
    uint32_t c = (uint32_t)cp;
    if (c < 0x80) {
        buf[len++] = (char)c;
    } else if (c < 0x800) {
        buf[len++] = (char)(0xC0 | (c >> 6));
        buf[len++] = (char)(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        buf[len++] = (char)(0xE0 | (c >> 12));
        buf[len++] = (char)(0x80 | ((c >> 6) & 0x3F));
        buf[len++] = (char)(0x80 | (c & 0x3F));
    } else {
        buf[len++] = (char)(0xF0 | (c >> 18));
        buf[len++] = (char)(0x80 | ((c >> 12) & 0x3F));
        buf[len++] = (char)(0x80 | ((c >> 6) & 0x3F));
        buf[len++] = (char)(0x80 | (c & 0x3F));
    }
    return OBJ_VAL(copy_string(buf, len));
}

static Value native_ord_at(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0]) || !IS_INT(args[1])) {
        native_error("ord_at", "expected (str, int).");
        return INT_VAL(0);
    }
    ObjString* s = AS_STRING(args[0]);
    int64_t idx = AS_INT(args[1]);
    int count = string_codepoint_count(s);
    if (idx < 0 || idx >= count) {
        native_error("ord_at", "code point index out of range.");
        return INT_VAL(0);
    }
    int offset = utf8_offset_of(s->chars, s->length, (int)idx);
    uint32_t cp = 0;
    utf8_decode(s->chars + offset, s->length - offset, &cp);
    return INT_VAL((int64_t)cp);
}

/* Shared guard: true when args[0] is exactly one ASCII byte. */
static bool one_ascii_char(Value v) {
    if (!IS_STRING(v)) return false;
    ObjString* s = AS_STRING(v);
    if (s->length != 1) return false;
    return true;
}

#define DEFINE_CLASSIFIER(name, expr)                                        \
    static Value native_##name(VM* vm, int arg_count, Value* args) {         \
        (void)vm; (void)arg_count;                                           \
        if (!IS_STRING(args[0])) {                                           \
            native_error(#name, "expected a single-character string.");      \
            return BOOL_VAL(false);                                          \
        }                                                                    \
        if (!one_ascii_char(args[0])) return BOOL_VAL(false);                \
        unsigned char c = (unsigned char)AS_STRING(args[0])->chars[0];       \
        return BOOL_VAL(expr);                                               \
    }

DEFINE_CLASSIFIER(is_alpha,       (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'))
DEFINE_CLASSIFIER(is_digit,       (c >= '0' && c <= '9'))
DEFINE_CLASSIFIER(is_ident_start, (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_')
DEFINE_CLASSIFIER(is_ident_char,  (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                                  (c >= '0' && c <= '9') || c == '_')

/* --- String module entries --- */

static NativeEntry str_entries[] = {
    { "trim",        native_trim,        1, false, {0} },
    { "upper",       native_upper,       1, false, {0} },
    { "lower",       native_lower,       1, false, {0} },
    { "contains",    native_contains,    2, false, {0} },
    { "starts_with", native_starts_with, 2, false, {0} },
    { "ends_with",   native_ends_with,   2, false, {0} },
    { "replace",     native_replace,     3, false, {0} },
    { "repeat",      native_repeat,      2, false, {0} },
    { "to_int",      native_to_int,      1, false, {0} },
    { "to_float",    native_to_float,    1, false, {0} },
    { "try_int",     native_try_int,     1, false, {0} },
    { "try_float",   native_try_float,   1, false, {0} },
    { "is_numeric",  native_is_numeric,  1, false, {0} },
    { "pad_left",    native_pad_left,    3, false, {0} },
    { "pad_right",   native_pad_right,   3, false, {0} },
    { "chr",            native_chr,            1, false, {0} },
    { "ord_at",         native_ord_at,         2, false, {0} },
    { "is_alpha",       native_is_alpha,       1, false, {0} },
    { "is_digit",       native_is_digit,       1, false, {0} },
    { "is_ident_start", native_is_ident_start, 1, false, {0} },
    { "is_ident_char",  native_is_ident_char,  1, false, {0} },
};

void register_str_module(void) {
    NativeModule mod;
    mod.module_name = "str";
    mod.entries = str_entries;
    mod.entry_count = (int)(sizeof(str_entries) / sizeof(str_entries[0]));
    stdlib_register_module(mod);
}
