#include "vm/vm.h"
#include "compiler/opcode.h"
#include "common/memory.h"
#include "common/strings.h"
#include "common/arena.h"
#include "common/file_utils.h"
#include "diagnostic/diagnostic.h"
#include "parser/parser.h"
#include "checker/checker.h"
#include "compiler/compiler.h"
#include "stdlib/stdlib.h"
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <inttypes.h>
#include <math.h>

#define MAX_TUPLE_ELEMENTS  256
#define MAX_IMPORT_NAMES    256
#define PATH_BUF_SIZE      1024

/* Forward declarations for method dispatch. */
static void runtime_error(VM* vm, const char* format, ...);
static InterpretResult invoke_string_method(VM* vm, ObjString* method_name, uint8_t arg_count);
static InterpretResult invoke_array_method(VM* vm, ObjString* method_name, uint8_t arg_count);
static InterpretResult invoke_dict_method(VM* vm, ObjString* method_name, uint8_t arg_count);
static InterpretResult invoke_set_method(VM* vm, ObjString* method_name, uint8_t arg_count);
static InterpretResult invoke_tuple_method(VM* vm, ObjString* method_name, uint8_t arg_count);
#define BYTES_MAX_LEN_V (256 * 1024 * 1024)

static InterpretResult invoke_matrix_method(VM* vm, ObjString* method_name, uint8_t arg_count);
static InterpretResult invoke_bytes_method(VM* vm, ObjString* method_name, uint8_t arg_count);
static InterpretResult run(VM* vm);
static bool vm_is_stdlib_module(const char* name);
static InterpretResult load_user_module(VM* vm, const char* importer_path,
                                        const char* module_path_raw,
                                        const char** names, int name_count);

/* --- Argument count check macro --- */

#define CHECK_ARGS(vm, name, arg_count, expected) \
    if ((arg_count) != (expected)) { \
        runtime_error(vm, name "() takes exactly %d argument(s).", (expected)); \
        return INTERPRET_RUNTIME_ERROR; \
    }

/* --- Stack operations --- */

static bool push(VM* vm, Value value) {
    if (vm->stack_top >= vm->stack + STACK_MAX) {
        /* Use runtime_error for formatted output if we have a frame */
        if (vm->frame_count > 0) {
            runtime_error(vm, "Stack overflow: too many nested calls.");
        } else {
            fprintf(stderr, "runtime error: Stack overflow: too many nested calls.\n");
        }
        return false;
    }
    *vm->stack_top = value;
    vm->stack_top++;
#ifdef PEPPER_TRACK_STACK_DEPTH
    /* Track peak stack depth (diagnostics only; disabled by default so the
     * hot path does not maintain a high-water mark on every push). */
    int depth = (int)(vm->stack_top - vm->stack);
    if (depth > vm->peak_stack_depth) {
        vm->peak_stack_depth = depth;
    }
#endif
    return true;
}

static Value pop(VM* vm) {
    vm->stack_top--;
    return *vm->stack_top;
}

static Value peek(VM* vm, int distance) {
    return vm->stack_top[-1 - distance];
}

/* --- Runtime error reporting --- */

static void runtime_error(VM* vm, const char* format, ...) {
    CallFrame* frame = &vm->frames[vm->frame_count - 1];
    int offset = (int)(frame->ip - frame->chunk->code - 1);
    int line = frame->chunk->lines[offset];
    int col = frame->chunk->columns[offset];

    /* Format the error message into a temporary buffer */
    char msg_buf[512];
    va_list args;
    va_start(args, format);
    vsnprintf(msg_buf, sizeof(msg_buf), format, args);
    va_end(args);

    /* Use the diagnostic module for formatted output */
    const char* fpath = frame->file_path ? frame->file_path : "<unknown>";
    const char* src = frame->source;

    Diagnostic diag;
    diag.level = DIAG_ERROR;
    diag.message = msg_buf;
    diag.suggestion = NULL;
    diag.line = line;
    diag.column = col;
    diag.length = 0;

    char diag_buf[2048];
    int written = format_diagnostic(&diag, src, fpath, diag_buf, (int)sizeof(diag_buf));
    if (written > 0) {
        fprintf(stderr, "%s", diag_buf);
    }

    /* Stack trace (appended after the formatted diagnostic) */
    for (int i = vm->frame_count - 1; i >= 0; i--) {
        CallFrame* f = &vm->frames[i];
        int off = (int)(f->ip - f->chunk->code - 1);
        int ln = f->chunk->lines[off];
        const char* name = f->fn_name ? f->fn_name : "script";
        const char* path = f->file_path ? f->file_path : "<unknown>";
        fprintf(stderr, "  at %s (%s:%d)\n", name, path, ln);
    }
}

/* --- Integer overflow checks (pre-condition, no UB) --- */

static bool int_add_overflow(int64_t a, int64_t b) {
    return (b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b);
}

static bool int_sub_overflow(int64_t a, int64_t b) {
    return (b < 0 && a > INT64_MAX + b) || (b > 0 && a < INT64_MIN + b);
}

static bool int_mul_overflow(int64_t a, int64_t b) {
    if (a == 0 || b == 0) return false;
    if (a > 0) {
        if (b > 0) {
            return a > INT64_MAX / b;
        } else {
            return b < INT64_MIN / a;
        }
    } else {
        if (b > 0) {
            return a < INT64_MIN / b;
        } else {
            return a != 0 && b < INT64_MAX / a;
        }
    }
}

/* Validate user-supplied matrix dimensions before constructing. Ensures each
 * dimension is positive and fits in an int so the downstream cast is safe; the
 * total element-count cap is enforced inside new_matrix (which returns NULL). */
static bool check_matrix_dims(VM* vm, int64_t rows, int64_t cols) {
    if (rows <= 0 || cols <= 0) {
        runtime_error(vm, "Matrix dimensions must be positive, got %lldx%lld.",
                      (long long)rows, (long long)cols);
        return false;
    }
    if (rows > INT32_MAX || cols > INT32_MAX) {
        runtime_error(vm, "Matrix dimensions are too large.");
        return false;
    }
    return true;
}

/* --- Stack overflow reporting --- */

static void runtime_error_overflow(VM* vm) {
    fprintf(stderr, "runtime error: Stack overflow! (%d frames)\n", vm->frame_count);
    fprintf(stderr, "Last 5 calls:\n");
    int start = vm->frame_count > 5 ? vm->frame_count - 5 : 0;
    for (int i = vm->frame_count - 1; i >= start; i--) {
        CallFrame* f = &vm->frames[i];
        int off = (int)(f->ip - f->chunk->code);
        if (off > 0) off--;
        int ln = f->chunk->lines[off];
        const char* name = f->fn_name ? f->fn_name : "script";
        fprintf(stderr, "  at %s (line %d)\n", name, ln);
    }
}

/* --- String method dispatch --- */

static InterpretResult invoke_string_method(VM* vm, ObjString* method_name, uint8_t arg_count) {
    Value receiver = peek(vm, arg_count);
    ObjString* str = AS_STRING(receiver);

    /* length() -> int */
    if (method_name == vm->str_length) {
        if (arg_count != 0) {
            runtime_error(vm, "length() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        int count = string_codepoint_count(str);
        vm->stack_top[-1] = INT_VAL(count);
        return INTERPRET_OK;
    }

    /* contains(substr) -> bool */
    if (method_name == vm->str_contains) {
        CHECK_ARGS(vm, "contains", arg_count, 1);
        Value arg = peek(vm, 0);
        if (!IS_STRING(arg)) {
            runtime_error(vm, "contains() argument must be a string.");
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjString* substr = AS_STRING(arg);
        bool found = (strstr(str->chars, substr->chars) != NULL);
        vm->stack_top -= arg_count + 1; /* pop receiver + args */
        push(vm, BOOL_VAL(found));
        return INTERPRET_OK;
    }

    /* slice(start, end) -> str */
    if (method_name == vm->str_slice) {
        CHECK_ARGS(vm, "slice", arg_count, 2);
        Value end_val = peek(vm, 0);
        Value start_val = peek(vm, 1);
        if (!IS_INT(start_val) || !IS_INT(end_val)) {
            runtime_error(vm, "slice() arguments must be int.");
            return INTERPRET_RUNTIME_ERROR;
        }
        int64_t start = AS_INT(start_val);
        int64_t end = AS_INT(end_val);
        int cp_count = string_codepoint_count(str);

        /* Clamp to valid range */
        if (start < 0) start = 0;
        if (end > cp_count) end = cp_count;
        if (start >= end) {
            vm->stack_top -= arg_count + 1;
            ObjString* empty = copy_string("", 0);
            push(vm, OBJ_VAL(empty));
            return INTERPRET_OK;
        }

        int start_byte = utf8_offset_of(str->chars, str->length, (int)start);
        int end_byte = utf8_offset_of(str->chars, str->length, (int)end);
        ObjString* result = copy_string(str->chars + start_byte, end_byte - start_byte);
        vm->stack_top -= arg_count + 1;
        push(vm, OBJ_VAL(result));
        return INTERPRET_OK;
    }

    /* chars() -> [str]: single-codepoint strings */
    if (method_name->length == 5 && memcmp(method_name->chars, "chars", 5) == 0) {
        if (arg_count != 0) {
            runtime_error(vm, "chars() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjArray* out = new_array(ELEM_STR);
        int cp_count = string_codepoint_count(str);
        for (int i = 0; i < cp_count; i++) {
            ObjString* ch = utf8_codepoint_at(str->chars, str->length, i);
            ARRAY_PUSH(out->elements, Value, OBJ_VAL(ch));
        }
        vm->stack_top[-1] = OBJ_VAL(out);
        return INTERPRET_OK;
    }

    /* split(delim) -> [str] */
    if (method_name == vm->str_split) {
        CHECK_ARGS(vm, "split", arg_count, 1);
        Value arg = peek(vm, 0);
        if (!IS_STRING(arg)) {
            runtime_error(vm, "split() argument must be a string.");
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjString* delim = AS_STRING(arg);

        /* Create result array of strings */
        ObjArray* arr = new_array(ELEM_STR);

        if (delim->length == 0) {
            /* Empty delimiter: split into individual characters */
            int cp_count = string_codepoint_count(str);
            for (int i = 0; i < cp_count; i++) {
                ObjString* ch = utf8_codepoint_at(str->chars, str->length, i);
                ARRAY_PUSH(arr->elements, Value, OBJ_VAL(ch));
            }
        } else {
            /* Split by delimiter */
            const char* start_ptr = str->chars;
            const char* end_ptr = str->chars + str->length;
            const char* found;
            while ((found = strstr(start_ptr, delim->chars)) != NULL && start_ptr <= end_ptr) {
                int part_len = (int)(found - start_ptr);
                ObjString* part = copy_string(start_ptr, part_len);
                ARRAY_PUSH(arr->elements, Value, OBJ_VAL(part));
                start_ptr = found + delim->length;
            }
            /* Add remainder */
            int remainder_len = (int)(end_ptr - start_ptr);
            ObjString* part = copy_string(start_ptr, remainder_len);
            ARRAY_PUSH(arr->elements, Value, OBJ_VAL(part));
        }

        vm->stack_top -= arg_count + 1;
        push(vm, OBJ_VAL(arr));
        return INTERPRET_OK;
    }

    /* find(sub) -> int: codepoint index of the first occurrence, or -1 */
    if (method_name->length == 4 && memcmp(method_name->chars, "find", 4) == 0) {
        CHECK_ARGS(vm, "find", arg_count, 1);
        Value sub_val = peek(vm, 0);
        if (!IS_STRING(sub_val)) {
            runtime_error(vm, "find() argument must be a string.");
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjString* sub = AS_STRING(sub_val);
        int64_t result = -1;
        if (sub->length == 0) {
            result = 0;  /* empty needle matches at the start */
        } else if (sub->length <= str->length) {
            /* Length-aware byte search (strstr would stop at an embedded NUL). */
            for (int i = 0; i + sub->length <= str->length; i++) {
                if (memcmp(str->chars + i, sub->chars, (size_t)sub->length) == 0) {
                    result = utf8_codepoint_count(str->chars, i);
                    break;
                }
            }
        }
        vm->stack_top -= arg_count + 1;
        push(vm, INT_VAL(result));
        return INTERPRET_OK;
    }

    /* count(sub) -> int : number of non-overlapping occurrences of sub */
    if (method_name->length == 5 && memcmp(method_name->chars, "count", 5) == 0) {
        CHECK_ARGS(vm, "count", arg_count, 1);
        Value sub_val = peek(vm, 0);
        if (!IS_STRING(sub_val)) {
            runtime_error(vm, "count() argument must be a string.");
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjString* sub = AS_STRING(sub_val);
        int64_t n = 0;
        if (sub->length > 0 && sub->length <= str->length) {
            int i = 0;
            while (i + sub->length <= str->length) {
                if (memcmp(str->chars + i, sub->chars, (size_t)sub->length) == 0) {
                    n++;
                    i += sub->length;  /* non-overlapping */
                } else {
                    i++;
                }
            }
        }
        vm->stack_top -= arg_count + 1;
        push(vm, INT_VAL(n));
        return INTERPRET_OK;
    }

    /* reverse() -> str : reverse by code points (UTF-8 aware) */
    if (method_name->length == 7 && memcmp(method_name->chars, "reverse", 7) == 0) {
        if (arg_count != 0) {
            runtime_error(vm, "reverse() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        int len = str->length;
        char* buf = ALLOC(char, len + 1);
        int out_pos = len;
        int i = 0;
        while (i < len) {
            uint32_t cp;
            int clen = utf8_decode(str->chars + i, len - i, &cp);
            if (clen <= 0) clen = 1;
            out_pos -= clen;
            memcpy(buf + out_pos, str->chars + i, (size_t)clen);  /* code point bytes stay in order; code points reversed */
            i += clen;
        }
        buf[len] = '\0';
        ObjString* rev = take_string(buf, len);
        vm->stack_top -= arg_count + 1;
        push(vm, OBJ_VAL(rev));
        return INTERPRET_OK;
    }

    /* char_at(i) -> str : the i-th code point as a one-character string */
    if (method_name->length == 7 && memcmp(method_name->chars, "char_at", 7) == 0) {
        CHECK_ARGS(vm, "char_at", arg_count, 1);
        Value idx_val = peek(vm, 0);
        if (!IS_INT(idx_val)) {
            runtime_error(vm, "char_at() index must be an int.");
            return INTERPRET_RUNTIME_ERROR;
        }
        int64_t idx = AS_INT(idx_val);
        int cp_count = string_codepoint_count(str);
        if (idx < 0 || idx >= cp_count) {
            runtime_error(vm, "char_at() index %lld out of range [0, %d).",
                          (long long)idx, cp_count);
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjString* ch = utf8_codepoint_at(str->chars, str->length, (int)idx);
        vm->stack_top -= arg_count + 1;
        push(vm, OBJ_VAL(ch));
        return INTERPRET_OK;
    }

    runtime_error(vm, "String has no method '%.*s'.",
                  method_name->length, method_name->chars);
    return INTERPRET_RUNTIME_ERROR;
}

/* Ascending comparator for array sort(). Elements of a typed array are
 * homogeneous; handles int, float, bool, and str (lexicographic by bytes). */
static int compare_values_asc(const void* pa, const void* pb) {
    Value a = *(const Value*)pa;
    Value b = *(const Value*)pb;
    if (IS_INT(a) && IS_INT(b)) {
        int64_t x = AS_INT(a), y = AS_INT(b);
        return (x > y) - (x < y);
    }
    if (IS_FLOAT(a) && IS_FLOAT(b)) {
        double x = AS_FLOAT(a), y = AS_FLOAT(b);
        /* Total order that keeps qsort's strict-weak-ordering contract even with
         * NaN (a plain (x>y)-(x<y) returns 0 for any NaN pair, which is not
         * transitive and is undefined behavior for qsort). NaN sorts last. */
        if (isnan(x) || isnan(y)) {
            if (isnan(x) && isnan(y)) return 0;
            return isnan(x) ? 1 : -1;
        }
        return (x > y) - (x < y);
    }
    if (IS_BOOL(a) && IS_BOOL(b)) {
        return (int)AS_BOOL(a) - (int)AS_BOOL(b);
    }
    if (IS_STRING(a) && IS_STRING(b)) {
        ObjString* sa = AS_STRING(a);
        ObjString* sb = AS_STRING(b);
        int n = sa->length < sb->length ? sa->length : sb->length;
        int cmp = memcmp(sa->chars, sb->chars, (size_t)n);
        if (cmp != 0) return cmp;
        return (sa->length > sb->length) - (sa->length < sb->length);
    }
    return 0;
}

/* Descending comparator for array sort_desc(). Inverts the ascending order. */
static int compare_values_desc(const void* pa, const void* pb) {
    int result = compare_values_asc(pa, pb);
    return (result < 0) - (result > 0);
}

/* --- Array method dispatch --- */

static InterpretResult invoke_array_method(VM* vm, ObjString* method_name, uint8_t arg_count) {
    Value receiver = peek(vm, arg_count);
    ObjArray* arr = AS_ARRAY(receiver);

    /* length() -> int */
    if (method_name == vm->str_length) {
        if (arg_count != 0) {
            runtime_error(vm, "length() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        int count = arr->elements.count;
        vm->stack_top[-1] = INT_VAL(count);
        return INTERPRET_OK;
    }

    /* push(val) -> void (returns the array for stack consistency) */
    if (method_name == vm->str_push) {
        CHECK_ARGS(vm, "push", arg_count, 1);
        Value val = vm->stack_top[-1];
        value_retain(val);
        ARRAY_PUSH(arr->elements, Value, val);
        vm->stack_top--;
        vm->stack_top[-1] = OBJ_VAL(arr);
        return INTERPRET_OK;
    }

    /* pop() -> element */
    if (method_name == vm->str_pop) {
        if (arg_count != 0) {
            runtime_error(vm, "pop() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        if (arr->elements.count == 0) {
            runtime_error(vm, "Cannot pop from an empty array.");
            return INTERPRET_RUNTIME_ERROR;
        }
        Value val = ARRAY_GET(arr->elements, Value, arr->elements.count - 1);
        arr->elements.count--;
        vm->stack_top[-1] = val;
        return INTERPRET_OK;
    }

    /* join(delim) -> str */
    if (method_name == vm->str_join) {
        CHECK_ARGS(vm, "join", arg_count, 1);
        Value delim_val = peek(vm, 0);
        if (!IS_STRING(delim_val)) {
            runtime_error(vm, "join() argument must be a string.");
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjString* delim = AS_STRING(delim_val);

        /* Build joined string */
        StringBuffer buf;
        string_buffer_init(&buf);
        for (int i = 0; i < arr->elements.count; i++) {
            if (i > 0) {
                string_buffer_append(&buf, delim->chars, delim->length);
            }
            Value elem = ARRAY_GET(arr->elements, Value, i);
            value_to_string(elem, &buf);
        }
        const char* cstr = string_buffer_to_cstr(&buf);
        ObjString* result = copy_string(cstr, buf.count);
        string_buffer_free(&buf);

        vm->stack_top -= arg_count + 1;
        push(vm, OBJ_VAL(result));
        return INTERPRET_OK;
    }

    /* elements() -> [T] -- returns self (arrays are already indexable) */
    if (method_name == vm->str_elements) {
        if (arg_count != 0) {
            runtime_error(vm, "elements() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        /* Return the array itself — receiver is already on the stack */
        vm->stack_top[-1] = OBJ_VAL(arr);
        return INTERPRET_OK;
    }

    /* sort() -> sorts the array in place (ascending), returns the array */
    if (method_name->length == 4 && memcmp(method_name->chars, "sort", 4) == 0) {
        if (arg_count != 0) {
            runtime_error(vm, "sort() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        int n = arr->elements.count;
        if (n > 1) {
            Value first = ARRAY_GET(arr->elements, Value, 0);
            if (!IS_INT(first) && !IS_FLOAT(first) && !IS_BOOL(first) && !IS_STRING(first)) {
                runtime_error(vm, "sort() only works on arrays of int, float, str, or bool.");
                return INTERPRET_RUNTIME_ERROR;
            }
            qsort(arr->elements.data, (size_t)n, sizeof(Value), compare_values_asc);
        }
        /* receiver (the array) stays on top of the stack */
        return INTERPRET_OK;
    }

    /* reverse() -> reverses the array in place, returns the array */
    if (method_name->length == 7 && memcmp(method_name->chars, "reverse", 7) == 0) {
        if (arg_count != 0) {
            runtime_error(vm, "reverse() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        int n = arr->elements.count;
        for (int i = 0; i < n / 2; i++) {
            Value* lo = (Value*)dynarray_get(&arr->elements, i);
            Value* hi = (Value*)dynarray_get(&arr->elements, n - 1 - i);
            Value tmp = *lo;
            *lo = *hi;
            *hi = tmp;
        }
        return INTERPRET_OK;
    }

    /* sort_desc() -> sorts the array in place (descending), returns the array */
    if (method_name->length == 9 && memcmp(method_name->chars, "sort_desc", 9) == 0) {
        if (arg_count != 0) {
            runtime_error(vm, "sort_desc() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        int n = arr->elements.count;
        if (n > 1) {
            Value first = ARRAY_GET(arr->elements, Value, 0);
            if (!IS_INT(first) && !IS_FLOAT(first) && !IS_BOOL(first) && !IS_STRING(first)) {
                runtime_error(vm, "sort_desc() only works on arrays of int, float, str, or bool.");
                return INTERPRET_RUNTIME_ERROR;
            }
            qsort(arr->elements.data, (size_t)n, sizeof(Value), compare_values_desc);
        }
        return INTERPRET_OK;
    }

    /* clear() -> removes all elements, returns the array */
    if (method_name->length == 5 && memcmp(method_name->chars, "clear", 5) == 0) {
        if (arg_count != 0) {
            runtime_error(vm, "clear() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        for (int i = 0; i < arr->elements.count; i++) {
            value_release(ARRAY_GET(arr->elements, Value, i));
        }
        arr->elements.count = 0;
        return INTERPRET_OK;
    }

    /* insert(index, val) -> insert at index (shifting right), returns the array */
    if (method_name->length == 6 && memcmp(method_name->chars, "insert", 6) == 0) {
        CHECK_ARGS(vm, "insert", arg_count, 2);
        Value idx_val = peek(vm, 1);
        Value val = peek(vm, 0);
        if (!IS_INT(idx_val)) {
            runtime_error(vm, "insert() index must be an integer.");
            return INTERPRET_RUNTIME_ERROR;
        }
        int64_t idx = AS_INT(idx_val);
        if (idx < 0 || idx > arr->elements.count) {
            runtime_error(vm, "insert() index out of range (%lld for length %d).",
                          (long long)idx, arr->elements.count);
            return INTERPRET_RUNTIME_ERROR;
        }
        ARRAY_PUSH(arr->elements, Value, val); /* grow; may move data */
        value_retain(val);
        /* shift elements [idx, count-2] right by one */
        for (int i = arr->elements.count - 1; i > (int)idx; i--) {
            ARRAY_GET(arr->elements, Value, i) = ARRAY_GET(arr->elements, Value, i - 1);
        }
        ARRAY_GET(arr->elements, Value, (int)idx) = val;
        vm->stack_top -= arg_count + 1;
        push(vm, OBJ_VAL(arr));
        return INTERPRET_OK;
    }

    /* remove_at(index) -> remove element at index, return it */
    if (method_name->length == 9 && memcmp(method_name->chars, "remove_at", 9) == 0) {
        CHECK_ARGS(vm, "remove_at", arg_count, 1);
        Value idx_val = peek(vm, 0);
        if (!IS_INT(idx_val)) {
            runtime_error(vm, "remove_at() index must be an integer.");
            return INTERPRET_RUNTIME_ERROR;
        }
        int64_t idx = AS_INT(idx_val);
        if (idx < 0 || idx >= arr->elements.count) {
            runtime_error(vm, "remove_at() index out of range (%lld for length %d).",
                          (long long)idx, arr->elements.count);
            return INTERPRET_RUNTIME_ERROR;
        }
        Value removed = ARRAY_GET(arr->elements, Value, (int)idx);
        for (int64_t i = idx; i < arr->elements.count - 1; i++) {
            ARRAY_GET(arr->elements, Value, (int)i) = ARRAY_GET(arr->elements, Value, (int)i + 1);
        }
        arr->elements.count--;
        vm->stack_top -= arg_count + 1;
        /* Ownership of `removed`'s reference transfers to the stack. */
        push(vm, removed);
        return INTERPRET_OK;
    }

    /* extend(other: [T]) -> append all elements of other, returns the array */
    if (method_name->length == 6 && memcmp(method_name->chars, "extend", 6) == 0) {
        CHECK_ARGS(vm, "extend", arg_count, 1);
        Value other_val = peek(vm, 0);
        if (!IS_ARRAY(other_val)) {
            runtime_error(vm, "extend() argument must be an array.");
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjArray* other = AS_ARRAY(other_val);
        int source_count = other->elements.count;
        for (int i = 0; i < source_count; i++) {
            Value e = ARRAY_GET(other->elements, Value, i);
            value_retain(e);
            ARRAY_PUSH(arr->elements, Value, e);
        }
        vm->stack_top -= arg_count + 1;
        push(vm, OBJ_VAL(arr));
        return INTERPRET_OK;
    }

    /* sum() -> int|float: sum of a numeric array (0 if empty) */
    if (method_name->length == 3 && memcmp(method_name->chars, "sum", 3) == 0) {
        if (arg_count != 0) {
            runtime_error(vm, "sum() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        int n = arr->elements.count;
        if (n == 0) {
            vm->stack_top[-1] = arr->element_type == ELEM_FLOAT
                                    ? FLOAT_VAL(0.0)
                                    : INT_VAL(0);
            return INTERPRET_OK;
        }
        Value first = ARRAY_GET(arr->elements, Value, 0);
        if (IS_INT(first)) {
            int64_t total = 0;
            for (int i = 0; i < n; i++) {
                Value e = ARRAY_GET(arr->elements, Value, i);
                if (!IS_INT(e)) { runtime_error(vm, "sum() needs a numeric array."); return INTERPRET_RUNTIME_ERROR; }
                if (int_add_overflow(total, AS_INT(e))) { runtime_error(vm, "Integer overflow in sum."); return INTERPRET_RUNTIME_ERROR; }
                total += AS_INT(e);
            }
            vm->stack_top[-1] = INT_VAL(total);
            return INTERPRET_OK;
        }
        if (IS_FLOAT(first)) {
            double total = 0.0;
            for (int i = 0; i < n; i++) {
                Value e = ARRAY_GET(arr->elements, Value, i);
                if (!IS_FLOAT(e)) { runtime_error(vm, "sum() needs a numeric array."); return INTERPRET_RUNTIME_ERROR; }
                total += AS_FLOAT(e);
            }
            vm->stack_top[-1] = FLOAT_VAL(total);
            return INTERPRET_OK;
        }
        runtime_error(vm, "sum() needs an array of int or float.");
        return INTERPRET_RUNTIME_ERROR;
    }

    /* index_of(val) -> int: index of the first element equal to val, or -1 */
    if (method_name->length == 8 && memcmp(method_name->chars, "index_of", 8) == 0) {
        CHECK_ARGS(vm, "index_of", arg_count, 1);
        Value target = peek(vm, 0);
        int64_t result = -1;
        for (int i = 0; i < arr->elements.count; i++) {
            if (values_equal(ARRAY_GET(arr->elements, Value, i), target)) {
                result = i;
                break;
            }
        }
        vm->stack_top -= arg_count + 1;
        push(vm, INT_VAL(result));
        return INTERPRET_OK;
    }

    /* count(x) -> int : number of elements equal to x */
    if (method_name->length == 5 && memcmp(method_name->chars, "count", 5) == 0) {
        CHECK_ARGS(vm, "count", arg_count, 1);
        Value target = peek(vm, 0);
        int64_t n = 0;
        for (int i = 0; i < arr->elements.count; i++) {
            if (values_equal(ARRAY_GET(arr->elements, Value, i), target)) n++;
        }
        vm->stack_top -= arg_count + 1;
        push(vm, INT_VAL(n));
        return INTERPRET_OK;
    }

    /* unique() -> [T] : a new array with duplicate elements removed,
     * preserving first-seen order. */
    if (method_name->length == 6 && memcmp(method_name->chars, "unique", 6) == 0) {
        if (arg_count != 0) {
            runtime_error(vm, "unique() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjArray* result = new_array(arr->element_type);
        for (int i = 0; i < arr->elements.count; i++) {
            Value e = ARRAY_GET(arr->elements, Value, i);
            bool seen = false;
            for (int j = 0; j < result->elements.count; j++) {
                if (values_equal(ARRAY_GET(result->elements, Value, j), e)) { seen = true; break; }
            }
            if (!seen) {
                value_retain(e);
                ARRAY_PUSH(result->elements, Value, e);
            }
        }
        vm->stack_top -= arg_count + 1;  /* pop the receiver */
        push(vm, OBJ_VAL(result));
        return INTERPRET_OK;
    }

    /* enumerate() -> [(int, T)] : pair each element with its index */
    if (method_name->length == 9 && memcmp(method_name->chars, "enumerate", 9) == 0) {
        if (arg_count != 0) {
            runtime_error(vm, "enumerate() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        /* Tuples are objects; an array of them is tagged ELEM_INT like any
         * object-element array literal (the tag is a placeholder there). */
        ObjArray* result = new_array(ELEM_INT);
        for (int i = 0; i < arr->elements.count; i++) {
            Value pair[2] = { INT_VAL(i), ARRAY_GET(arr->elements, Value, i) };
            ObjTuple* t = new_tuple(pair, 2);  /* retains the element */
            ARRAY_PUSH(result->elements, Value, OBJ_VAL(t));  /* result owns its birth ref */
        }
        vm->stack_top -= arg_count + 1;  /* pop the receiver */
        push(vm, OBJ_VAL(result));
        return INTERPRET_OK;
    }

    /* min() / max() -> element: smallest/largest of a non-empty comparable array */
    if (method_name->length == 3 &&
        (memcmp(method_name->chars, "min", 3) == 0 || memcmp(method_name->chars, "max", 3) == 0)) {
        bool want_min = (method_name->chars[1] == 'i');
        if (arg_count != 0) {
            runtime_error(vm, "min()/max() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        int n = arr->elements.count;
        if (n == 0) {
            runtime_error(vm, "min()/max() needs a non-empty array.");
            return INTERPRET_RUNTIME_ERROR;
        }
        Value best = ARRAY_GET(arr->elements, Value, 0);
        if (!IS_INT(best) && !IS_FLOAT(best) && !IS_STRING(best)) {
            runtime_error(vm, "min()/max() needs an array of int, float, or str.");
            return INTERPRET_RUNTIME_ERROR;
        }
        for (int i = 1; i < n; i++) {
            Value e = ARRAY_GET(arr->elements, Value, i);
            int cmp = compare_values_asc(&e, &best);
            if ((want_min && cmp < 0) || (!want_min && cmp > 0)) best = e;
        }
        vm->stack_top[-1] = best;
        return INTERPRET_OK;
    }

    runtime_error(vm, "Array has no method '%.*s'.",
                  method_name->length, method_name->chars);
    return INTERPRET_RUNTIME_ERROR;
}

/* --- Value to ElemTypeKind helper --- */

static ElemTypeKind value_to_elem_type(Value v) {
    switch (v.type) {
        case VAL_INT:   return ELEM_INT;
        case VAL_FLOAT: return ELEM_FLOAT;
        case VAL_BOOL:  return ELEM_BOOL;
        case VAL_OBJ:
            if (IS_STRING(v)) return ELEM_STR;
            return ELEM_INT; /* fallback */
        default: return ELEM_INT;
    }
}

/* --- Dict method dispatch --- */

static InterpretResult invoke_dict_method(VM* vm, ObjString* method_name, uint8_t arg_count) {
    Value receiver = peek(vm, arg_count);
    ObjDict* dict = AS_DICT(receiver);

    /* has(key) -> bool */
    if (method_name == vm->str_has) {
        CHECK_ARGS(vm, "has", arg_count, 1);
        Value key = peek(vm, 0);
        bool found = value_table_get(&dict->table, key, NULL);
        vm->stack_top -= arg_count + 1;
        push(vm, BOOL_VAL(found));
        return INTERPRET_OK;
    }

    /* get(key, default) -> V */
    if (method_name == vm->str_get) {
        CHECK_ARGS(vm, "get", arg_count, 2);
        Value key = peek(vm, 1);
        Value default_val = peek(vm, 0);
        Value found_val;
        bool found = value_table_get(&dict->table, key, &found_val);
        vm->stack_top -= arg_count + 1;
        push(vm, found ? found_val : default_val);
        return INTERPRET_OK;
    }

    /* find(key) -> maybe[V] : safe lookup without a default */
    if (method_name == vm->str_find) {
        CHECK_ARGS(vm, "find", arg_count, 1);
        Value key = peek(vm, 0);
        Value found_val;
        bool found = value_table_get(&dict->table, key, &found_val);
        vm->stack_top -= arg_count + 1;
        push(vm, OBJ_VAL(found ? new_maybe_something(found_val)
                               : new_maybe_nothing()));
        return INTERPRET_OK;
    }

    /* remove(key) -> void (silent no-op on missing key) */
    if (method_name == vm->str_remove) {
        CHECK_ARGS(vm, "remove", arg_count, 1);
        Value key = peek(vm, 0);
        Value old_val;
        bool found = value_table_get(&dict->table, key, &old_val);
        if (found) {
            value_table_delete(&dict->table, key);
            value_release(key);
            value_release(old_val);
        }
        vm->stack_top -= arg_count + 1;
        push(vm, INT_VAL(0));  /* Void sentinel for OP_POP */
        return INTERPRET_OK;
    }

    /* length() -> int */
    if (method_name == vm->str_length) {
        if (arg_count != 0) {
            runtime_error(vm, "length() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        int count = dict->table.count;
        vm->stack_top -= arg_count + 1;
        push(vm, INT_VAL(count));
        return INTERPRET_OK;
    }

    /* keys() -> [K] */
    if (method_name == vm->str_keys) {
        if (arg_count != 0) {
            runtime_error(vm, "keys() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjArray* arr = new_array(dict->key_type);
        int found = 0;
        ValueEntry* entry;
        VALUE_TABLE_FOREACH(&dict->table, entry) {
            value_retain(entry->key);
            ARRAY_PUSH(arr->elements, Value, entry->key);
            if (++found == dict->table.count) break;
        }
        vm->stack_top -= arg_count + 1;
        push(vm, OBJ_VAL(arr));
        return INTERPRET_OK;
    }

    /* values() -> [V] */
    if (method_name == vm->str_values) {
        if (arg_count != 0) {
            runtime_error(vm, "values() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjArray* arr = new_array(dict->value_type);
        int found = 0;
        ValueEntry* entry;
        VALUE_TABLE_FOREACH(&dict->table, entry) {
            value_retain(entry->value);
            ARRAY_PUSH(arr->elements, Value, entry->value);
            if (++found == dict->table.count) break;
        }
        vm->stack_top -= arg_count + 1;
        push(vm, OBJ_VAL(arr));
        return INTERPRET_OK;
    }

    /* items() -> [(K, V)] : array of (key, value) pairs */
    if (method_name->length == 5 && memcmp(method_name->chars, "items", 5) == 0) {
        if (arg_count != 0) {
            runtime_error(vm, "items() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjArray* arr = new_array(ELEM_INT);  /* array of tuples (object elements) */
        int found = 0;
        ValueEntry* entry;
        VALUE_TABLE_FOREACH(&dict->table, entry) {
            Value pair[2] = { entry->key, entry->value };
            ObjTuple* t = new_tuple(pair, 2);  /* retains key and value */
            ARRAY_PUSH(arr->elements, Value, OBJ_VAL(t));
            if (++found == dict->table.count) break;
        }
        vm->stack_top -= arg_count + 1;
        push(vm, OBJ_VAL(arr));
        return INTERPRET_OK;
    }

    /* merge(other) -> dict[K, V] */
    if (method_name == vm->str_merge) {
        CHECK_ARGS(vm, "merge", arg_count, 1);
        Value other_val = peek(vm, 0);
        if (!IS_DICT(other_val)) {
            runtime_error(vm, "merge() argument must be a dict.");
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjDict* other = AS_DICT(other_val);

        /* Create new dict with entries from both; other wins on conflicts */
        ObjDict* result = new_dict(dict->key_type, dict->value_type);

        /* Copy all from self */
        { int found = 0; ValueEntry* entry;
        VALUE_TABLE_FOREACH(&dict->table, entry) {
            value_retain(entry->key);
            value_retain(entry->value);
            value_table_set(&result->table, entry->key, entry->value);
            if (++found == dict->table.count) break;
        }}
        /* Overwrite with entries from other */
        { int found = 0; ValueEntry* entry;
        VALUE_TABLE_FOREACH(&other->table, entry) {
            Value old_val;
            bool had = value_table_get(&result->table, entry->key, &old_val);
            value_retain(entry->key);
            value_retain(entry->value);
            value_table_set(&result->table, entry->key, entry->value);
            if (had) {
                value_release(entry->key);  /* Duplicate key, release extra retain */
                value_release(old_val);
            }
            if (++found == other->table.count) break;
        }}

        vm->stack_top -= arg_count + 1;
        push(vm, OBJ_VAL(result));
        return INTERPRET_OK;
    }

    runtime_error(vm, "Dict has no method '%.*s'. Available methods: has, get, remove, length, keys, values, merge",
                  method_name->length, method_name->chars);
    return INTERPRET_RUNTIME_ERROR;
}

/* --- Set method dispatch --- */

static InterpretResult invoke_set_method(VM* vm, ObjString* method_name, uint8_t arg_count) {
    Value receiver = peek(vm, arg_count);
    ObjSet* set = AS_SET(receiver);

    /* add(value) -> void */
    if (method_name == vm->str_add) {
        CHECK_ARGS(vm, "add", arg_count, 1);
        Value elem = peek(vm, 0);
        bool is_new = value_table_set(&set->table, elem, BOOL_VAL(true));
        if (is_new) {
            value_retain(elem);
        }
        vm->stack_top -= arg_count + 1;
        push(vm, INT_VAL(0));  /* Void sentinel for OP_POP */
        return INTERPRET_OK;
    }

    /* remove(value) -> void (silent no-op on missing) */
    if (method_name == vm->str_remove) {
        CHECK_ARGS(vm, "remove", arg_count, 1);
        Value elem = peek(vm, 0);
        bool found = value_table_delete(&set->table, elem);
        if (found) {
            value_release(elem);
        }
        vm->stack_top -= arg_count + 1;
        push(vm, INT_VAL(0));  /* Void sentinel for OP_POP */
        return INTERPRET_OK;
    }

    /* has(value) -> bool */
    if (method_name == vm->str_has) {
        CHECK_ARGS(vm, "has", arg_count, 1);
        Value elem = peek(vm, 0);
        bool found = value_table_get(&set->table, elem, NULL);
        vm->stack_top -= arg_count + 1;
        push(vm, BOOL_VAL(found));
        return INTERPRET_OK;
    }

    /* length() -> int */
    if (method_name == vm->str_length) {
        if (arg_count != 0) {
            runtime_error(vm, "length() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        int count = set->table.count;
        vm->stack_top -= arg_count + 1;
        push(vm, INT_VAL(count));
        return INTERPRET_OK;
    }

    /* union(other) -> set[T] */
    if (method_name == vm->str_union) {
        CHECK_ARGS(vm, "union", arg_count, 1);
        Value other_val = peek(vm, 0);
        if (!IS_SET(other_val)) {
            runtime_error(vm, "union() argument must be a set.");
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjSet* other = AS_SET(other_val);
        ObjSet* result = new_set(set->element_type);

        /* Add all from self */
        { int found = 0; ValueEntry* entry;
        VALUE_TABLE_FOREACH(&set->table, entry) {
            value_retain(entry->key);
            value_table_set(&result->table, entry->key, BOOL_VAL(true));
            if (++found == set->table.count) break;
        }}
        /* Add all from other (duplicates are no-ops for the table) */
        { int found = 0; ValueEntry* entry;
        VALUE_TABLE_FOREACH(&other->table, entry) {
            bool is_new = value_table_set(&result->table, entry->key, BOOL_VAL(true));
            if (is_new) {
                value_retain(entry->key);
            }
            if (++found == other->table.count) break;
        }}

        vm->stack_top -= arg_count + 1;
        push(vm, OBJ_VAL(result));
        return INTERPRET_OK;
    }

    /* intersect(other) -> set[T] */
    if (method_name == vm->str_intersect) {
        CHECK_ARGS(vm, "intersect", arg_count, 1);
        Value other_val = peek(vm, 0);
        if (!IS_SET(other_val)) {
            runtime_error(vm, "intersect() argument must be a set.");
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjSet* other = AS_SET(other_val);
        ObjSet* result = new_set(set->element_type);

        /* Only add elements from self that also exist in other */
        { int found = 0; ValueEntry* entry;
        VALUE_TABLE_FOREACH(&set->table, entry) {
            if (value_table_get(&other->table, entry->key, NULL)) {
                value_retain(entry->key);
                value_table_set(&result->table, entry->key, BOOL_VAL(true));
            }
            if (++found == set->table.count) break;
        }}

        vm->stack_top -= arg_count + 1;
        push(vm, OBJ_VAL(result));
        return INTERPRET_OK;
    }

    /* diff(other) -> set[T] */
    if (method_name == vm->str_diff) {
        CHECK_ARGS(vm, "diff", arg_count, 1);
        Value other_val = peek(vm, 0);
        if (!IS_SET(other_val)) {
            runtime_error(vm, "diff() argument must be a set.");
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjSet* other = AS_SET(other_val);
        ObjSet* result = new_set(set->element_type);

        /* Only add elements from self that do NOT exist in other */
        { int found = 0; ValueEntry* entry;
        VALUE_TABLE_FOREACH(&set->table, entry) {
            if (!value_table_get(&other->table, entry->key, NULL)) {
                value_retain(entry->key);
                value_table_set(&result->table, entry->key, BOOL_VAL(true));
            }
            if (++found == set->table.count) break;
        }}

        vm->stack_top -= arg_count + 1;
        push(vm, OBJ_VAL(result));
        return INTERPRET_OK;
    }

    /* elements() -> [T] -- returns array of set elements */
    if (method_name == vm->str_elements) {
        if (arg_count != 0) {
            runtime_error(vm, "elements() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjArray* arr = new_array(set->element_type);
        int found = 0;
        ValueEntry* entry;
        VALUE_TABLE_FOREACH(&set->table, entry) {
            value_retain(entry->key);
            ARRAY_PUSH(arr->elements, Value, entry->key);
            if (++found == set->table.count) break;
        }
        vm->stack_top -= arg_count + 1;
        push(vm, OBJ_VAL(arr));
        return INTERPRET_OK;
    }

    runtime_error(vm, "Set has no method '%.*s'. Available methods: add, remove, has, length, union, intersect, diff, elements",
                  method_name->length, method_name->chars);
    return INTERPRET_RUNTIME_ERROR;
}

/* --- Tuple method dispatch --- */

static InterpretResult invoke_tuple_method(VM* vm, ObjString* method_name, uint8_t arg_count) {
    Value receiver = peek(vm, arg_count);
    ObjTuple* tuple = AS_TUPLE(receiver);

    /* length() -> int */
    if (method_name == vm->str_length) {
        if (arg_count != 0) {
            runtime_error(vm, "length() takes no arguments, got %d.", arg_count);
            return INTERPRET_RUNTIME_ERROR;
        }
        vm->stack_top[-1] = INT_VAL(tuple->count);
        return INTERPRET_OK;
    }

    /* elements() -> array (for for-each loop compatibility) */
    if (method_name == vm->str_elements) {
        if (arg_count != 0) {
            runtime_error(vm, "elements() takes no arguments, got %d.", arg_count);
            return INTERPRET_RUNTIME_ERROR;
        }
        /* Create a new ObjArray containing the tuple elements */
        ObjArray* arr = new_array(ELEM_INT);
        for (int i = 0; i < tuple->count; i++) {
            value_retain(tuple->elements[i]);
            ARRAY_PUSH(arr->elements, Value, tuple->elements[i]);
        }
        pop(vm);  /* Pop receiver */
        if (!push(vm, OBJ_VAL(arr))) return INTERPRET_RUNTIME_ERROR;
        return INTERPRET_OK;
    }

    runtime_error(vm, "Tuple has no method '%.*s'. Available: length, elements",
                  method_name->length, method_name->chars);
    return INTERPRET_RUNTIME_ERROR;
}

/* --- Matrix determinant helper (recursive cofactor expansion) --- */

/* Recursive cofactor expansion for determinant computation.
 * data: flat row-major array for the matrix.
 * n: matrix dimension (n x n).
 * stride: column count of the ORIGINAL matrix (for indexing into data). */
static double matrix_determinant(double* data, int n, int stride) {
    if (n == 1) return data[0];
    if (n == 2) return data[0] * data[stride + 1] - data[1] * data[stride];

    double det = 0.0;
    /* Allocate minor matrix */
    double* minor = ALLOC(double, (n - 1) * (n - 1));

    for (int col = 0; col < n; col++) {
        /* Build (n-1)x(n-1) minor by excluding row 0 and column col */
        int mi = 0;
        for (int r = 1; r < n; r++) {
            for (int c = 0; c < n; c++) {
                if (c == col) continue;
                minor[mi++] = data[r * stride + c];
            }
        }
        double cofactor = ((col % 2 == 0) ? 1.0 : -1.0) * data[col];
        det += cofactor * matrix_determinant(minor, n - 1, n - 1);
    }
    FREE(minor);
    return det;
}

/* --- Matrix method dispatch --- */

static InterpretResult invoke_matrix_method(VM* vm, ObjString* method_name, uint8_t arg_count) {
    Value receiver = peek(vm, arg_count);
    ObjMatrix* matrix = AS_MATRIX(receiver);

    /* get(row, col) -> float */
    if (method_name == vm->str_get) {
        if (arg_count != 2) {
            runtime_error(vm, "get() takes exactly 2 arguments (row, col).");
            return INTERPRET_RUNTIME_ERROR;
        }
        Value col_val = pop(vm);
        Value row_val = pop(vm);
        pop(vm);  /* Pop receiver */

        if (!IS_INT(row_val) || !IS_INT(col_val)) {
            runtime_error(vm, "Matrix indices must be integers.");
            return INTERPRET_RUNTIME_ERROR;
        }
        int r = (int)AS_INT(row_val);
        int c = (int)AS_INT(col_val);
        if (r < 0 || r >= matrix->rows || c < 0 || c >= matrix->cols) {
            runtime_error(vm, "Matrix index (%d, %d) out of bounds for %dx%d matrix.",
                          r, c, matrix->rows, matrix->cols);
            return INTERPRET_RUNTIME_ERROR;
        }
        if (!push(vm, FLOAT_VAL(matrix->data[r * matrix->cols + c]))) return INTERPRET_RUNTIME_ERROR;
        return INTERPRET_OK;
    }

    /* set(row, col, value) -> void */
    if (method_name == vm->str_set_method) {
        if (arg_count != 3) {
            runtime_error(vm, "set() takes exactly 3 arguments (row, col, value).");
            return INTERPRET_RUNTIME_ERROR;
        }
        Value val = pop(vm);
        Value col_val = pop(vm);
        Value row_val = pop(vm);
        pop(vm);  /* Pop receiver */

        if (!IS_INT(row_val) || !IS_INT(col_val)) {
            runtime_error(vm, "Matrix indices must be integers.");
            return INTERPRET_RUNTIME_ERROR;
        }
        int r = (int)AS_INT(row_val);
        int c = (int)AS_INT(col_val);
        if (r < 0 || r >= matrix->rows || c < 0 || c >= matrix->cols) {
            runtime_error(vm, "Matrix index (%d, %d) out of bounds for %dx%d matrix.",
                          r, c, matrix->rows, matrix->cols);
            return INTERPRET_RUNTIME_ERROR;
        }
        double dval;
        if (IS_INT(val)) dval = (double)AS_INT(val);
        else if (IS_FLOAT(val)) dval = AS_FLOAT(val);
        else {
            runtime_error(vm, "Matrix values must be numeric.");
            return INTERPRET_RUNTIME_ERROR;
        }
        matrix->data[r * matrix->cols + c] = dval;
        /* Push INT_VAL(0) sentinel for OP_POP compatibility (void return) */
        if (!push(vm, INT_VAL(0))) return INTERPRET_RUNTIME_ERROR;
        return INTERPRET_OK;
    }

    /* rows() -> int */
    if (method_name == vm->str_rows) {
        if (arg_count != 0) {
            runtime_error(vm, "rows() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        pop(vm);  /* Pop receiver */
        if (!push(vm, INT_VAL(matrix->rows))) return INTERPRET_RUNTIME_ERROR;
        return INTERPRET_OK;
    }

    /* cols() -> int */
    if (method_name == vm->str_cols) {
        if (arg_count != 0) {
            runtime_error(vm, "cols() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        pop(vm);  /* Pop receiver */
        if (!push(vm, INT_VAL(matrix->cols))) return INTERPRET_RUNTIME_ERROR;
        return INTERPRET_OK;
    }

    /* transpose() -> new matrix */
    if (method_name == vm->str_transpose) {
        if (arg_count != 0) {
            runtime_error(vm, "transpose() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        pop(vm);  /* Pop receiver */
        ObjMatrix* result = new_matrix(matrix->cols, matrix->rows, 0.0);
        for (int r = 0; r < matrix->rows; r++) {
            for (int c = 0; c < matrix->cols; c++) {
                result->data[c * result->cols + r] = matrix->data[r * matrix->cols + c];
            }
        }
        if (!push(vm, OBJ_VAL(result))) return INTERPRET_RUNTIME_ERROR;
        return INTERPRET_OK;
    }

    /* dot(other) -> matrix multiplication */
    if (method_name == vm->str_dot) {
        if (arg_count != 1) {
            runtime_error(vm, "dot() takes exactly 1 argument.");
            return INTERPRET_RUNTIME_ERROR;
        }
        Value other_val = pop(vm);
        pop(vm);  /* Pop receiver */

        if (!IS_MATRIX(other_val)) {
            runtime_error(vm, "dot() argument must be a matrix.");
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjMatrix* other = AS_MATRIX(other_val);
        if (matrix->cols != other->rows) {
            runtime_error(vm, "Matrix dot product dimension mismatch: %dx%d dot %dx%d (inner dimensions %d != %d).",
                          matrix->rows, matrix->cols, other->rows, other->cols,
                          matrix->cols, other->rows);
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjMatrix* result = new_matrix(matrix->rows, other->cols, 0.0);
        for (int r = 0; r < matrix->rows; r++) {
            for (int c = 0; c < other->cols; c++) {
                double sum = 0.0;
                for (int k = 0; k < matrix->cols; k++) {
                    sum += matrix->data[r * matrix->cols + k] * other->data[k * other->cols + c];
                }
                result->data[r * result->cols + c] = sum;
            }
        }
        if (!push(vm, OBJ_VAL(result))) return INTERPRET_RUNTIME_ERROR;
        return INTERPRET_OK;
    }

    /* trace() -> float (sum of diagonal, square matrices only) */
    if (method_name == vm->str_trace) {
        if (arg_count != 0) {
            runtime_error(vm, "trace() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        pop(vm);  /* Pop receiver */
        if (matrix->rows != matrix->cols) {
            runtime_error(vm, "trace() requires a square matrix, got %dx%d.",
                          matrix->rows, matrix->cols);
            return INTERPRET_RUNTIME_ERROR;
        }
        double trace = 0.0;
        for (int i = 0; i < matrix->rows; i++) {
            trace += matrix->data[i * matrix->cols + i];
        }
        if (!push(vm, FLOAT_VAL(trace))) return INTERPRET_RUNTIME_ERROR;
        return INTERPRET_OK;
    }

    /* determinant() -> float (square matrices, max 10x10) */
    if (method_name == vm->str_determinant) {
        if (arg_count != 0) {
            runtime_error(vm, "determinant() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        pop(vm);  /* Pop receiver */
        if (matrix->rows != matrix->cols) {
            runtime_error(vm, "determinant() requires a square matrix, got %dx%d.",
                          matrix->rows, matrix->cols);
            return INTERPRET_RUNTIME_ERROR;
        }
        if (matrix->rows > 10) {
            runtime_error(vm, "determinant() only supported for matrices up to 10x10, got %dx%d.",
                          matrix->rows, matrix->cols);
            return INTERPRET_RUNTIME_ERROR;
        }

        double det = matrix_determinant(matrix->data, matrix->rows, matrix->cols);
        if (!push(vm, FLOAT_VAL(det))) return INTERPRET_RUNTIME_ERROR;
        return INTERPRET_OK;
    }

    runtime_error(vm, "Matrix has no method '%.*s'. Available: get, set, rows, cols, transpose, dot, trace, determinant",
                  method_name->length, method_name->chars);
    return INTERPRET_RUNTIME_ERROR;
}

/* ---------- Bytes methods (self-hosting support) ----------
 * All multi-byte accessors are little-endian. Index bounds are inclusive of
 * the accessor width: get_u32(i) requires i + 4 <= length. */

/* Validate [idx, idx+width) fits in the buffer. Emits a runtime error and
 * returns false when out of bounds. */
static bool bytes_bounds_ok(VM* vm, ObjBytes* bytes, int64_t idx,
                            int width, const char* fn) {
    if (idx < 0 || idx + width > bytes->length) {
        runtime_error(vm, "%s() index %lld out of bounds for bytes length %d.",
                      fn, (long long)idx, bytes->length);
        return false;
    }
    return true;
}

static InterpretResult invoke_bytes_method(VM* vm, ObjString* method_name, uint8_t arg_count) {
    Value receiver = peek(vm, arg_count);
    ObjBytes* bytes = AS_BYTES(receiver);

    /* length() -> int */
    if (method_name->length == 6 && memcmp(method_name->chars, "length", 6) == 0) {
        if (arg_count != 0) {
            runtime_error(vm, "length() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        pop(vm);  /* receiver */
        if (!push(vm, INT_VAL(bytes->length))) return INTERPRET_RUNTIME_ERROR;
        return INTERPRET_OK;
    }

    /* get(index) -> int (0..255) */
    if (method_name->length == 3 && memcmp(method_name->chars, "get", 3) == 0) {
        if (arg_count != 1) {
            runtime_error(vm, "get() takes exactly 1 argument.");
            return INTERPRET_RUNTIME_ERROR;
        }
        Value idx_val = pop(vm);
        pop(vm);
        if (!IS_INT(idx_val)) {
            runtime_error(vm, "get() index must be an int.");
            return INTERPRET_RUNTIME_ERROR;
        }
        int64_t idx = AS_INT(idx_val);
        if (!bytes_bounds_ok(vm, bytes, idx, 1, "get")) return INTERPRET_RUNTIME_ERROR;
        if (!push(vm, INT_VAL(bytes->data[idx]))) return INTERPRET_RUNTIME_ERROR;
        return INTERPRET_OK;
    }

    /* set(index, value 0..255) -> void */
    if (method_name->length == 3 && memcmp(method_name->chars, "set", 3) == 0) {
        if (arg_count != 2) {
            runtime_error(vm, "set() takes exactly 2 arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        Value val = pop(vm);
        Value idx_val = pop(vm);
        pop(vm);
        if (!IS_INT(idx_val) || !IS_INT(val)) {
            runtime_error(vm, "set() arguments must be ints.");
            return INTERPRET_RUNTIME_ERROR;
        }
        int64_t idx = AS_INT(idx_val);
        int64_t v = AS_INT(val);
        if (!bytes_bounds_ok(vm, bytes, idx, 1, "set")) return INTERPRET_RUNTIME_ERROR;
        if (v < 0 || v > 255) {
            runtime_error(vm, "set() byte value must be in range 0..255, got %lld.",
                          (long long)v);
            return INTERPRET_RUNTIME_ERROR;
        }
        bytes->data[idx] = (uint8_t)v;
        push(vm, INT_VAL(0));  /* Void sentinel for OP_POP */
        return INTERPRET_OK;
    }

    /* slice(start, end) -> bytes (half-open) */
    if (method_name->length == 5 && memcmp(method_name->chars, "slice", 5) == 0) {
        if (arg_count != 2) {
            runtime_error(vm, "slice() takes exactly 2 arguments (start, end).");
            return INTERPRET_RUNTIME_ERROR;
        }
        Value end_val = pop(vm);
        Value start_val = pop(vm);
        pop(vm);
        if (!IS_INT(start_val) || !IS_INT(end_val)) {
            runtime_error(vm, "slice() arguments must be ints.");
            return INTERPRET_RUNTIME_ERROR;
        }
        int64_t start = AS_INT(start_val);
        int64_t end = AS_INT(end_val);
        if (start < 0) start = 0;
        if (end > bytes->length) end = bytes->length;
        if (start > end) start = end;
        int new_len = (int)(end - start);
        uint8_t* data = NULL;
        if (new_len > 0) {
            data = malloc((size_t)new_len);
            if (data == NULL) {
                runtime_error(vm, "Out of memory.");
                return INTERPRET_RUNTIME_ERROR;
            }
            memcpy(data, bytes->data + start, (size_t)new_len);
        }
        ObjBytes* result = new_bytes_from_data(data, new_len);
        if (result == NULL) {
            free(data);
            runtime_error(vm, "Could not allocate slice.");
            return INTERPRET_RUNTIME_ERROR;
        }
        if (!push(vm, OBJ_VAL(result))) return INTERPRET_RUNTIME_ERROR;
        return INTERPRET_OK;
    }

    /* concat(other: bytes) -> bytes */
    if (method_name->length == 6 && memcmp(method_name->chars, "concat", 6) == 0) {
        if (arg_count != 1) {
            runtime_error(vm, "concat() takes exactly 1 argument.");
            return INTERPRET_RUNTIME_ERROR;
        }
        Value other_val = pop(vm);
        pop(vm);
        if (!IS_BYTES(other_val)) {
            runtime_error(vm, "concat() argument must be bytes.");
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjBytes* other = AS_BYTES(other_val);
        int64_t total = (int64_t)bytes->length + other->length;
        if (total > BYTES_MAX_LEN_V) {
            runtime_error(vm, "concat() result is too large.");
            return INTERPRET_RUNTIME_ERROR;
        }
        uint8_t* data = malloc((size_t)total);
        if (data == NULL) {
            runtime_error(vm, "Out of memory.");
            return INTERPRET_RUNTIME_ERROR;
        }
        if (bytes->length > 0) memcpy(data, bytes->data, (size_t)bytes->length);
        if (other->length > 0) memcpy(data + bytes->length, other->data, (size_t)other->length);
        ObjBytes* result = new_bytes_from_data(data, (int)total);
        if (result == NULL) {
            free(data);
            runtime_error(vm, "Could not allocate concat result.");
            return INTERPRET_RUNTIME_ERROR;
        }
        if (!push(vm, OBJ_VAL(result))) return INTERPRET_RUNTIME_ERROR;
        return INTERPRET_OK;
    }

    /* to_array() -> [int] */
    if (method_name->length == 8 && memcmp(method_name->chars, "to_array", 8) == 0) {
        if (arg_count != 0) {
            runtime_error(vm, "to_array() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        pop(vm);
        ObjArray* arr = new_array(ELEM_INT);
        if (arr == NULL) {
            runtime_error(vm, "Out of memory.");
            return INTERPRET_RUNTIME_ERROR;
        }
        for (int i = 0; i < bytes->length; i++) {
            Value v = INT_VAL(bytes->data[i]);
            ARRAY_PUSH(arr->elements, Value, v);
        }
        if (!push(vm, OBJ_VAL(arr))) return INTERPRET_RUNTIME_ERROR;
        return INTERPRET_OK;
    }

    /* to_str() -> str : decode the raw UTF-8 bytes back to a string */
    if (method_name->length == 6 && memcmp(method_name->chars, "to_str", 6) == 0) {
        if (arg_count != 0) {
            runtime_error(vm, "to_str() takes no arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        pop(vm);
        ObjString* s = copy_string((const char*)bytes->data, bytes->length);
        if (!push(vm, OBJ_VAL(s))) return INTERPRET_RUNTIME_ERROR;
        return INTERPRET_OK;
    }

#define BYTES_INT_ACCESSOR(width, suffix, fn_name)                             \
    if (method_name->length == (int)strlen(fn_name) &&                          \
        memcmp(method_name->chars, fn_name, strlen(fn_name)) == 0) {            \
        if (arg_count != 1) {                                                   \
            runtime_error(vm, fn_name "() takes exactly 1 argument.");          \
            return INTERPRET_RUNTIME_ERROR;                                     \
        }                                                                       \
        Value idx_val = pop(vm);                                                \
        pop(vm);                                                                \
        if (!IS_INT(idx_val)) {                                                 \
            runtime_error(vm, fn_name "() index must be an int.");              \
            return INTERPRET_RUNTIME_ERROR;                                     \
        }                                                                       \
        int64_t idx = AS_INT(idx_val);                                          \
        if (!bytes_bounds_ok(vm, bytes, idx, width, fn_name))                   \
            return INTERPRET_RUNTIME_ERROR;                                     \
        uint64_t acc = 0;                                                       \
        memcpy(&acc, bytes->data + idx, width);                                 \
        if (!push(vm, INT_VAL((int64_t)acc))) return INTERPRET_RUNTIME_ERROR;   \
        return INTERPRET_OK;                                                    \
    }

    BYTES_INT_ACCESSOR(2, u16, "get_u16")
    BYTES_INT_ACCESSOR(4, u32, "get_u32")
    BYTES_INT_ACCESSOR(8, u64, "get_u64")
    BYTES_INT_ACCESSOR(8, i64, "get_i64")

#define BYTES_SETTER(width, fn_name, expr)                                     \
    if (method_name->length == (int)strlen(fn_name) &&                          \
        memcmp(method_name->chars, fn_name, strlen(fn_name)) == 0) {            \
        if (arg_count != 2) {                                                   \
            runtime_error(vm, fn_name "() takes exactly 2 arguments.");         \
            return INTERPRET_RUNTIME_ERROR;                                     \
        }                                                                       \
        Value val = pop(vm);                                                    \
        Value idx_val = pop(vm);                                                \
        pop(vm);                                                                \
        if (!IS_INT(idx_val) || !IS_INT(val)) {                                 \
            runtime_error(vm, fn_name "() arguments must be ints.");            \
            return INTERPRET_RUNTIME_ERROR;                                     \
        }                                                                       \
        int64_t idx = AS_INT(idx_val);                                          \
        if (!bytes_bounds_ok(vm, bytes, idx, width, fn_name))                   \
            return INTERPRET_RUNTIME_ERROR;                                     \
        uint64_t bits = (uint64_t)(expr);                                       \
        memcpy(bytes->data + idx, &bits, width);                                \
        push(vm, INT_VAL(0));  /* Void sentinel for OP_POP */                   \
        return INTERPRET_OK;                                                    \
    }

    BYTES_SETTER(2, "set_u16", AS_INT(val))
    BYTES_SETTER(4, "set_u32", AS_INT(val))
    BYTES_SETTER(8, "set_u64", AS_INT(val))
    BYTES_SETTER(8, "set_i64", AS_INT(val))

    /* get_f64(index) -> float */
    if (method_name->length == 7 && memcmp(method_name->chars, "get_f64", 7) == 0) {
        if (arg_count != 1) {
            runtime_error(vm, "get_f64() takes exactly 1 argument.");
            return INTERPRET_RUNTIME_ERROR;
        }
        Value idx_val = pop(vm);
        pop(vm);
        if (!IS_INT(idx_val)) {
            runtime_error(vm, "get_f64() index must be an int.");
            return INTERPRET_RUNTIME_ERROR;
        }
        int64_t idx = AS_INT(idx_val);
        if (!bytes_bounds_ok(vm, bytes, idx, 8, "get_f64")) return INTERPRET_RUNTIME_ERROR;
        double d;
        memcpy(&d, bytes->data + idx, sizeof(d));
        if (!push(vm, FLOAT_VAL(d))) return INTERPRET_RUNTIME_ERROR;
        return INTERPRET_OK;
    }

    /* set_f64(index, value: float) -> void */
    if (method_name->length == 7 && memcmp(method_name->chars, "set_f64", 7) == 0) {
        if (arg_count != 2) {
            runtime_error(vm, "set_f64() takes exactly 2 arguments.");
            return INTERPRET_RUNTIME_ERROR;
        }
        Value val = pop(vm);
        Value idx_val = pop(vm);
        pop(vm);
        if (!IS_INT(idx_val) || !IS_FLOAT(val)) {
            runtime_error(vm, "set_f64() requires an int index and float value.");
            return INTERPRET_RUNTIME_ERROR;
        }
        int64_t idx = AS_INT(idx_val);
        if (!bytes_bounds_ok(vm, bytes, idx, 8, "set_f64")) return INTERPRET_RUNTIME_ERROR;
        double d = AS_FLOAT(val);
        memcpy(bytes->data + idx, &d, sizeof(d));
        push(vm, INT_VAL(0));  /* Void sentinel for OP_POP */
        return INTERPRET_OK;
    }

    runtime_error(vm, "Bytes has no method '%.*s'. Available: length, get, set, slice, concat, to_array, "
                      "get_u16, get_u32, get_u64, get_i64, set_u16, set_u32, set_u64, set_i64, "
                      "get_f64, set_f64",
                  method_name->length, method_name->chars);
    return INTERPRET_RUNTIME_ERROR;
}

/* --- Upvalue management --- */

/* Capture a local variable as an upvalue. Deduplicates: if an open upvalue
 * already points to this slot, returns it. Otherwise creates a new one
 * and inserts it into the open_upvalues linked list in stack order. */
static ObjUpvalue* capture_upvalue(VM* vm, Value* local) {
    ObjUpvalue* prev_upvalue = NULL;
    ObjUpvalue* upvalue = vm->open_upvalues;

    /* Walk the list to find an existing upvalue or insertion point.
     * The list is sorted by location in descending stack order. */
    while (upvalue != NULL && upvalue->location > local) {
        prev_upvalue = upvalue;
        upvalue = upvalue->next;
    }

    /* If we found an existing upvalue pointing to this slot, reuse it */
    if (upvalue != NULL && upvalue->location == local) {
        return upvalue;
    }

    /* Create a new upvalue and insert it into the sorted list */
    ObjUpvalue* created_upvalue = new_upvalue(local);
    created_upvalue->next = upvalue;

    if (prev_upvalue == NULL) {
        vm->open_upvalues = created_upvalue;
    } else {
        prev_upvalue->next = created_upvalue;
    }

    return created_upvalue;
}

/* Close all open upvalues whose location is at or above 'last'.
 * Copies the stack value into the upvalue's 'closed' field and
 * redirects 'location' to point to 'closed'. */
static void close_upvalues(VM* vm, Value* last) {
    while (vm->open_upvalues != NULL &&
           vm->open_upvalues->location >= last) {
        ObjUpvalue* upvalue = vm->open_upvalues;
        upvalue->closed = *upvalue->location;
        upvalue->location = &upvalue->closed;
        vm->open_upvalues = upvalue->next;
    }
}

/* --- Matrix arithmetic helpers --- */

/* Element-wise binary operation on two matrices of the same dimensions. */
static ObjMatrix* matrix_matrix_op(ObjMatrix* a, ObjMatrix* b, char op) {
    ObjMatrix* r = new_matrix(a->rows, a->cols, 0.0);
    int n = a->rows * a->cols;
    switch (op) {
        case '+': for (int i = 0; i < n; i++) r->data[i] = a->data[i] + b->data[i]; break;
        case '-': for (int i = 0; i < n; i++) r->data[i] = a->data[i] - b->data[i]; break;
        case '*': for (int i = 0; i < n; i++) r->data[i] = a->data[i] * b->data[i]; break;
        default: break;
    }
    return r;
}

/* Scalar broadcast operation on a matrix. If scalar_left is true, op is scalar OP matrix. */
static ObjMatrix* matrix_scalar_op(ObjMatrix* m, double scalar, bool scalar_left, char op) {
    ObjMatrix* r = new_matrix(m->rows, m->cols, 0.0);
    int n = m->rows * m->cols;
    switch (op) {
        case '+': for (int i = 0; i < n; i++) r->data[i] = m->data[i] + scalar; break;
        case '-':
            if (scalar_left) {
                for (int i = 0; i < n; i++) r->data[i] = scalar - m->data[i];
            } else {
                for (int i = 0; i < n; i++) r->data[i] = m->data[i] - scalar;
            }
            break;
        case '*': for (int i = 0; i < n; i++) r->data[i] = m->data[i] * scalar; break;
        default: break;
    }
    return r;
}

/* Extract a double from a numeric Value (int or float). Returns false if not numeric. */
static bool value_as_double(Value v, double* out) {
    if (IS_FLOAT(v)) { *out = AS_FLOAT(v); return true; }
    if (IS_INT(v))   { *out = (double)AS_INT(v); return true; }
    return false;
}

/* --- The main execution loop --- */

static InterpretResult run(VM* vm) {
    CallFrame* frame = &vm->frames[vm->frame_count - 1];

    /* Cache interned method name strings for pointer-equality dispatch.
     * copy_string() returns the existing interned pointer if already present. */
    if (vm->str_length == NULL) {
        vm->str_length   = copy_string("length", 6);
        vm->str_push     = copy_string("push", 4);
        vm->str_pop      = copy_string("pop", 3);
        vm->str_join     = copy_string("join", 4);
        vm->str_elements = copy_string("elements", 8);
        vm->str_has      = copy_string("has", 3);
        vm->str_get      = copy_string("get", 3);
        vm->str_remove   = copy_string("remove", 6);
        vm->str_find     = copy_string("find", 4);
        vm->str_keys     = copy_string("keys", 4);
        vm->str_values   = copy_string("values", 6);
        vm->str_add      = copy_string("add", 3);
        vm->str_contains = copy_string("contains", 8);
        vm->str_slice    = copy_string("slice", 5);
        vm->str_split    = copy_string("split", 5);
        vm->str_merge    = copy_string("merge", 5);
        vm->str_union       = copy_string("union", 5);
        vm->str_intersect   = copy_string("intersect", 9);
        vm->str_diff        = copy_string("diff", 4);
        vm->str_rows        = copy_string("rows", 4);
        vm->str_cols        = copy_string("cols", 4);
        vm->str_transpose   = copy_string("transpose", 9);
        vm->str_dot         = copy_string("dot", 3);
        vm->str_trace       = copy_string("trace", 5);
        vm->str_determinant = copy_string("determinant", 11);
        vm->str_set_method  = copy_string("set", 3);
    }

#define READ_BYTE() (*frame->ip++)
#define READ_SHORT() \
    (frame->ip += 2, (uint16_t)((frame->ip[-2] << 8) | frame->ip[-1]))
#define READ_CONSTANT() \
    (ARRAY_GET(frame->chunk->constants, Value, READ_BYTE()))

/* Inline stack operations — bypass push()/pop()/peek() function-call overhead
 * in the hot dispatch loop. PUSH still checks for stack overflow so that
 * pathological bytecode (or tests) can't scribble past the end of the stack. */
#define PUSH(val)   do { \
    if (vm->stack_top >= vm->stack + STACK_MAX) { \
        runtime_error(vm, "Stack overflow: too many nested calls."); \
        return INTERPRET_RUNTIME_ERROR; \
    } \
    *vm->stack_top++ = (val); \
} while (0)
#define POP()       (*--vm->stack_top)
#define PEEK(dist)  (vm->stack_top[-1 - (dist)])
#define DROP()      (--vm->stack_top)

#ifdef __GNUC__
/* Computed goto dispatch — better branch prediction on GCC/Clang.
 * Labels-as-values (&&label) and goto-*-expr are GCC/Clang extensions;
 * suppress -Wpedantic for the dispatch table and every DISPATCH() call. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
static void* dispatch_table[] = {
    [OP_CONSTANT]       = &&op_OP_CONSTANT,
    [OP_CONSTANT_LONG]  = &&op_OP_CONSTANT_LONG,
    [OP_TRUE]           = &&op_OP_TRUE,
    [OP_FALSE]          = &&op_OP_FALSE,
    [OP_ADD]            = &&op_OP_ADD,
    [OP_SUBTRACT]       = &&op_OP_SUBTRACT,
    [OP_MULTIPLY]       = &&op_OP_MULTIPLY,
    [OP_DIVIDE]         = &&op_OP_DIVIDE,
    [OP_MODULO]         = &&op_OP_MODULO,
    [OP_POW]            = &&op_OP_POW,
    [OP_NEGATE]         = &&op_OP_NEGATE,
    [OP_BIT_AND]        = &&op_OP_BIT_AND,
    [OP_BIT_OR]         = &&op_OP_BIT_OR,
    [OP_BIT_XOR]        = &&op_OP_BIT_XOR,
    [OP_BIT_NOT]        = &&op_OP_BIT_NOT,
    [OP_SHL]            = &&op_OP_SHL,
    [OP_SHR]            = &&op_OP_SHR,
    [OP_EQUAL]          = &&op_OP_EQUAL,
    [OP_NOT_EQUAL]      = &&op_OP_NOT_EQUAL,
    [OP_LESS]           = &&op_OP_LESS,
    [OP_LESS_EQUAL]     = &&op_OP_LESS_EQUAL,
    [OP_GREATER]        = &&op_OP_GREATER,
    [OP_GREATER_EQUAL]  = &&op_OP_GREATER_EQUAL,
    [OP_NOT]            = &&op_OP_NOT,
    [OP_GET_LOCAL]      = &&op_OP_GET_LOCAL,
    [OP_SET_LOCAL]      = &&op_OP_SET_LOCAL,
    [OP_GET_GLOBAL]     = &&op_OP_GET_GLOBAL,
    [OP_GET_GLOBAL_LONG]     = &&op_OP_GET_GLOBAL_LONG,
    [OP_SET_GLOBAL_LONG]     = &&op_OP_SET_GLOBAL_LONG,
    [OP_DEFINE_GLOBAL_LONG]  = &&op_OP_DEFINE_GLOBAL_LONG,
    [OP_DEFINE_GLOBAL]  = &&op_OP_DEFINE_GLOBAL,
    [OP_SET_GLOBAL]     = &&op_OP_SET_GLOBAL,
    [OP_JUMP]           = &&op_OP_JUMP,
    [OP_JUMP_IF_FALSE]  = &&op_OP_JUMP_IF_FALSE,
    [OP_LOOP]           = &&op_OP_LOOP,
    [OP_POP]            = &&op_OP_POP,
    [OP_CALL]           = &&op_OP_CALL,
    [OP_RETURN]         = &&op_OP_RETURN,
    [OP_BARK]           = &&op_OP_BARK,
    [OP_ASSERT]         = &&op_OP_ASSERT,
    [OP_TO_STRING]      = &&op_OP_TO_STRING,
    [OP_INVOKE]         = &&op_OP_INVOKE,
    [OP_INVOKE_LONG]    = &&op_OP_INVOKE_LONG,
    [OP_INDEX_GET]      = &&op_OP_INDEX_GET,
    [OP_INDEX_SET]      = &&op_OP_INDEX_SET,
    [OP_ARRAY_NEW]      = &&op_OP_ARRAY_NEW,
    [OP_DICT_NEW]       = &&op_OP_DICT_NEW,
    [OP_SET_NEW]        = &&op_OP_SET_NEW,
    [OP_CLOSURE]        = &&op_OP_CLOSURE,
    [OP_CLOSURE_LONG]   = &&op_OP_CLOSURE_LONG,
    [OP_GET_UPVALUE]    = &&op_OP_GET_UPVALUE,
    [OP_SET_UPVALUE]    = &&op_OP_SET_UPVALUE,
    [OP_CLOSE_UPVALUE]  = &&op_OP_CLOSE_UPVALUE,
    [OP_CLASS]          = &&op_OP_CLASS,
    [OP_GET_PROPERTY]   = &&op_OP_GET_PROPERTY,
    [OP_SET_PROPERTY]   = &&op_OP_SET_PROPERTY,
    [OP_METHOD]         = &&op_OP_METHOD,
    [OP_METHOD_LONG]    = &&op_OP_METHOD_LONG,
    [OP_INHERIT]        = &&op_OP_INHERIT,
    [OP_SUPER_INVOKE]   = &&op_OP_SUPER_INVOKE,
    [OP_TYPE_CHECK]     = &&op_OP_TYPE_CHECK,
    [OP_TUPLE_NEW]      = &&op_OP_TUPLE_NEW,
    [OP_MATRIX_NEW]     = &&op_OP_MATRIX_NEW,
    [OP_IMPORT]         = &&op_OP_IMPORT,
    [OP_FOR_INT_INIT]   = &&op_OP_FOR_INT_INIT,
    [OP_FOR_INT_STEP]   = &&op_OP_FOR_INT_STEP,
    [OP_FOR_RANGE_INIT] = &&op_OP_FOR_RANGE_INIT,
    [OP_FOR_RANGE_STEP] = &&op_OP_FOR_RANGE_STEP,
    [OP_LENGTH]         = &&op_OP_LENGTH,
    [OP_ARRAY_PUSH]     = &&op_OP_ARRAY_PUSH,
    [OP_RESULT_NEW]     = &&op_OP_RESULT_NEW,
    [OP_MAYBE_NEW]      = &&op_OP_MAYBE_NEW,
    [OP_SNAG]           = &&op_OP_SNAG,
    [OP_OR_ELSE]        = &&op_OP_OR_ELSE,
    [OP_RESULT_CHECK]   = &&op_OP_RESULT_CHECK,
    [OP_MAYBE_CHECK]    = &&op_OP_MAYBE_CHECK,
    [OP_UNWRAP_VARIANT] = &&op_OP_UNWRAP_VARIANT,
    [OP_BYTES_NEW]      = &&op_OP_BYTES_NEW,
};
#define DISPATCH()  goto *dispatch_table[*frame->ip++]
#define CASE(op)    op_##op
#define LOOP_START  DISPATCH();
#define LOOP_END
#else
/* Fallback: standard switch dispatch for MSVC and other compilers. */
#define DISPATCH()  break
#define CASE(op)    case op
#define LOOP_START  for (;;) { uint8_t instruction = READ_BYTE(); switch (instruction) {
#define LOOP_END    default: runtime_error(vm, "Unknown opcode %d -- bad instruction.", instruction); return INTERPRET_RUNTIME_ERROR; } }
#endif

    LOOP_START

            CASE(OP_CONSTANT): {
                Value constant = READ_CONSTANT();
                PUSH(constant);
                DISPATCH();
            }

            CASE(OP_CONSTANT_LONG): {
                uint16_t index = READ_SHORT();
                Value constant = ARRAY_GET(frame->chunk->constants, Value, index);
                PUSH(constant);
                DISPATCH();
            }

            CASE(OP_TRUE): {
                PUSH(BOOL_VAL(true));
                DISPATCH();
            }

            CASE(OP_FALSE): {
                PUSH(BOOL_VAL(false));
                DISPATCH();
            }

            CASE(OP_ADD): {
                Value b = POP();
                Value a = POP();
                if (IS_INT(a) && IS_INT(b)) {
                    int64_t av = AS_INT(a), bv = AS_INT(b);
                    if (int_add_overflow(av, bv)) {
                        runtime_error(vm, "Integer overflow.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    PUSH(INT_VAL(av + bv));
                } else if (IS_FLOAT(a) && IS_FLOAT(b)) {
                    PUSH(FLOAT_VAL(AS_FLOAT(a) + AS_FLOAT(b)));
                } else if (IS_STRING(a) && IS_STRING(b)) {
                    ObjString* as = AS_STRING(a);
                    ObjString* bs = AS_STRING(b);
                    int new_length = as->length + bs->length;
                    char* chars = ALLOC(char, new_length + 1);
                    memcpy(chars, as->chars, (size_t)as->length);
                    memcpy(chars + as->length, bs->chars, (size_t)bs->length);
                    chars[new_length] = '\0';
                    ObjString* result = take_string(chars, new_length);
                    PUSH(OBJ_VAL(result));
                }
                /* Matrix + Matrix (element-wise) */
                else if (IS_MATRIX(a) && IS_MATRIX(b)) {
                    ObjMatrix* ma = AS_MATRIX(a);
                    ObjMatrix* mb = AS_MATRIX(b);
                    if (ma->rows != mb->rows || ma->cols != mb->cols) {
                        runtime_error(vm, "Matrix dimension mismatch: %dx%d vs %dx%d.",
                                      ma->rows, ma->cols, mb->rows, mb->cols);
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    PUSH(OBJ_VAL(matrix_matrix_op(ma, mb, '+')));
                }
                /* Matrix +/- scalar or scalar +/- Matrix */
                else if (IS_MATRIX(a) && (IS_FLOAT(b) || IS_INT(b))) {
                    double s; value_as_double(b, &s);
                    PUSH(OBJ_VAL(matrix_scalar_op(AS_MATRIX(a), s, false, '+')));
                }
                else if ((IS_FLOAT(a) || IS_INT(a)) && IS_MATRIX(b)) {
                    double s; value_as_double(a, &s);
                    PUSH(OBJ_VAL(matrix_scalar_op(AS_MATRIX(b), s, true, '+')));
                } else {
                    runtime_error(vm, "Can't add those types together.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                DISPATCH();
            }

            CASE(OP_SUBTRACT): {
                Value b = POP();
                Value a = POP();
                if (IS_INT(a) && IS_INT(b)) {
                    int64_t av = AS_INT(a), bv = AS_INT(b);
                    if (int_sub_overflow(av, bv)) {
                        runtime_error(vm, "Integer overflow.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    PUSH(INT_VAL(av - bv));
                } else if (IS_FLOAT(a) && IS_FLOAT(b)) {
                    PUSH(FLOAT_VAL(AS_FLOAT(a) - AS_FLOAT(b)));
                }
                /* Matrix - Matrix (element-wise) */
                else if (IS_MATRIX(a) && IS_MATRIX(b)) {
                    ObjMatrix* ma = AS_MATRIX(a);
                    ObjMatrix* mb = AS_MATRIX(b);
                    if (ma->rows != mb->rows || ma->cols != mb->cols) {
                        runtime_error(vm, "Matrix dimension mismatch: %dx%d vs %dx%d.",
                                      ma->rows, ma->cols, mb->rows, mb->cols);
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    PUSH(OBJ_VAL(matrix_matrix_op(ma, mb, '-')));
                }
                /* Matrix - scalar or scalar - Matrix */
                else if (IS_MATRIX(a) && (IS_FLOAT(b) || IS_INT(b))) {
                    double s; value_as_double(b, &s);
                    PUSH(OBJ_VAL(matrix_scalar_op(AS_MATRIX(a), s, false, '-')));
                }
                else if ((IS_FLOAT(a) || IS_INT(a)) && IS_MATRIX(b)) {
                    double s; value_as_double(a, &s);
                    PUSH(OBJ_VAL(matrix_scalar_op(AS_MATRIX(b), s, true, '-')));
                } else {
                    runtime_error(vm, "Can't subtract those types.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                DISPATCH();
            }

            CASE(OP_MULTIPLY): {
                Value b = POP();
                Value a = POP();
                if (IS_INT(a) && IS_INT(b)) {
                    int64_t av = AS_INT(a), bv = AS_INT(b);
                    if (int_mul_overflow(av, bv)) {
                        runtime_error(vm, "Integer overflow.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    PUSH(INT_VAL(av * bv));
                } else if (IS_FLOAT(a) && IS_FLOAT(b)) {
                    PUSH(FLOAT_VAL(AS_FLOAT(a) * AS_FLOAT(b)));
                }
                /* Matrix * Matrix (element-wise, NOT matmul) */
                else if (IS_MATRIX(a) && IS_MATRIX(b)) {
                    ObjMatrix* ma = AS_MATRIX(a);
                    ObjMatrix* mb = AS_MATRIX(b);
                    if (ma->rows != mb->rows || ma->cols != mb->cols) {
                        runtime_error(vm, "Matrix dimension mismatch: %dx%d vs %dx%d.",
                                      ma->rows, ma->cols, mb->rows, mb->cols);
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    PUSH(OBJ_VAL(matrix_matrix_op(ma, mb, '*')));
                }
                /* Matrix * scalar or scalar * Matrix */
                else if (IS_MATRIX(a) && (IS_FLOAT(b) || IS_INT(b))) {
                    double s; value_as_double(b, &s);
                    PUSH(OBJ_VAL(matrix_scalar_op(AS_MATRIX(a), s, false, '*')));
                }
                else if ((IS_FLOAT(a) || IS_INT(a)) && IS_MATRIX(b)) {
                    double s; value_as_double(a, &s);
                    PUSH(OBJ_VAL(matrix_scalar_op(AS_MATRIX(b), s, true, '*')));
                } else {
                    runtime_error(vm, "Can't multiply those types.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                DISPATCH();
            }

            CASE(OP_DIVIDE): {
                Value b = POP();
                Value a = POP();
                if (IS_INT(a) && IS_INT(b)) {
                    if (AS_INT(b) == 0) {
                        runtime_error(vm, "Division by zero.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    if (AS_INT(a) == INT64_MIN && AS_INT(b) == -1) {
                        runtime_error(vm, "Integer overflow.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    PUSH(INT_VAL(AS_INT(a) / AS_INT(b)));
                } else if (IS_FLOAT(a) && IS_FLOAT(b)) {
                    if (AS_FLOAT(b) == 0.0) {
                        runtime_error(vm, "Division by zero.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    PUSH(FLOAT_VAL(AS_FLOAT(a) / AS_FLOAT(b)));
                } else {
                    runtime_error(vm, "Can't divide those types.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                DISPATCH();
            }

            CASE(OP_MODULO): {
                Value b = POP();
                Value a = POP();
                if (IS_INT(a) && IS_INT(b)) {
                    if (AS_INT(b) == 0) {
                        runtime_error(vm, "Division by zero.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    if (AS_INT(a) == INT64_MIN && AS_INT(b) == -1) {
                        runtime_error(vm, "Integer overflow.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    PUSH(INT_VAL(AS_INT(a) % AS_INT(b)));
                } else {
                    runtime_error(vm, "Can't use modulo on those types.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                DISPATCH();
            }

            CASE(OP_POW): {
                Value b = POP();
                Value a = POP();
                if (IS_INT(a) && IS_INT(b)) {
                    int64_t base = AS_INT(a);
                    int64_t exp = AS_INT(b);
                    if (exp < 0) {
                        runtime_error(vm, "integer ** with a negative exponent is not supported; use math.pow for float results.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    /* Exponentiation by squaring with overflow detection. */
                    int64_t result = 1;
                    int64_t b2 = base;
                    int64_t e = exp;
                    bool overflow = false;
                    while (e > 0 && !overflow) {
                        if (e & 1) {
                            if (int_mul_overflow(result, b2)) { overflow = true; break; }
                            result *= b2;
                        }
                        e >>= 1;
                        if (e > 0) {
                            if (int_mul_overflow(b2, b2)) { overflow = true; break; }
                            b2 *= b2;
                        }
                    }
                    if (overflow) {
                        runtime_error(vm, "Integer overflow in exponentiation.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    PUSH(INT_VAL(result));
                } else if (IS_FLOAT(a) || IS_FLOAT(b)) {
                    double av = IS_FLOAT(a) ? AS_FLOAT(a) : (double)AS_INT(a);
                    double bv = IS_FLOAT(b) ? AS_FLOAT(b) : (double)AS_INT(b);
                    PUSH(FLOAT_VAL(pow(av, bv)));
                } else {
                    runtime_error(vm, "Can't apply '**' to those types.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                DISPATCH();
            }

            CASE(OP_NEGATE): {
                Value val = POP();
                if (IS_INT(val)) {
                    if (AS_INT(val) == INT64_MIN) {
                        runtime_error(vm, "Integer overflow.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    PUSH(INT_VAL(-AS_INT(val)));
                } else if (IS_FLOAT(val)) {
                    PUSH(FLOAT_VAL(-AS_FLOAT(val)));
                } else {
                    runtime_error(vm, "Can't negate that type.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                DISPATCH();
            }

            CASE(OP_BIT_AND): {
                Value b = POP();
                Value a = POP();
                if (!IS_INT(a) || !IS_INT(b)) {
                    runtime_error(vm, "Bitwise '&' needs whole numbers.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                PUSH(INT_VAL(AS_INT(a) & AS_INT(b)));
                DISPATCH();
            }

            CASE(OP_BIT_OR): {
                Value b = POP();
                Value a = POP();
                if (!IS_INT(a) || !IS_INT(b)) {
                    runtime_error(vm, "Bitwise '|' needs whole numbers.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                PUSH(INT_VAL(AS_INT(a) | AS_INT(b)));
                DISPATCH();
            }

            CASE(OP_BIT_XOR): {
                Value b = POP();
                Value a = POP();
                if (!IS_INT(a) || !IS_INT(b)) {
                    runtime_error(vm, "Bitwise '^' needs whole numbers.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                PUSH(INT_VAL(AS_INT(a) ^ AS_INT(b)));
                DISPATCH();
            }

            CASE(OP_BIT_NOT): {
                Value a = POP();
                if (!IS_INT(a)) {
                    runtime_error(vm, "Bitwise '~' needs a whole number.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                PUSH(INT_VAL(~AS_INT(a)));
                DISPATCH();
            }

            CASE(OP_SHL): {
                Value b = POP();
                Value a = POP();
                if (!IS_INT(a) || !IS_INT(b)) {
                    runtime_error(vm, "Shift '<<' needs whole numbers.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                int64_t shift = AS_INT(b);
                if (shift < 0 || shift >= 64) {
                    runtime_error(vm, "Shift amount must be between 0 and 63.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                /* Compute in unsigned to keep the shift well-defined. */
                PUSH(INT_VAL((int64_t)((uint64_t)AS_INT(a) << shift)));
                DISPATCH();
            }

            CASE(OP_SHR): {
                Value b = POP();
                Value a = POP();
                if (!IS_INT(a) || !IS_INT(b)) {
                    runtime_error(vm, "Shift '>>' needs whole numbers.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                int64_t shift = AS_INT(b);
                if (shift < 0 || shift >= 64) {
                    runtime_error(vm, "Shift amount must be between 0 and 63.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                /* Arithmetic right shift (sign-preserving) for signed ints. */
                PUSH(INT_VAL(AS_INT(a) >> shift));
                DISPATCH();
            }

            CASE(OP_EQUAL): {
                Value b = POP();
                Value a = POP();
                PUSH(BOOL_VAL(values_equal(a, b)));
                DISPATCH();
            }

            CASE(OP_NOT_EQUAL): {
                Value b = POP();
                Value a = POP();
                PUSH(BOOL_VAL(!values_equal(a, b)));
                DISPATCH();
            }

            CASE(OP_LESS): {
                Value b = POP();
                Value a = POP();
                if (IS_INT(a) && IS_INT(b)) {
                    PUSH(BOOL_VAL(AS_INT(a) < AS_INT(b)));
                } else if (IS_FLOAT(a) && IS_FLOAT(b)) {
                    PUSH(BOOL_VAL(AS_FLOAT(a) < AS_FLOAT(b)));
                } else if (IS_STRING(a) && IS_STRING(b)) {
                    ObjString* sa = AS_STRING(a);
                    ObjString* sb = AS_STRING(b);
                    int min_len = sa->length < sb->length ? sa->length : sb->length;
                    int ord = memcmp(sa->chars, sb->chars, (size_t)min_len);
                    if (ord == 0) ord = (sa->length > sb->length) - (sa->length < sb->length);
                    PUSH(BOOL_VAL(ord < 0));
                } else {
                    runtime_error(vm, "Can't compare those types.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                DISPATCH();
            }

            CASE(OP_LESS_EQUAL): {
                Value b = POP();
                Value a = POP();
                if (IS_INT(a) && IS_INT(b)) {
                    PUSH(BOOL_VAL(AS_INT(a) <= AS_INT(b)));
                } else if (IS_FLOAT(a) && IS_FLOAT(b)) {
                    PUSH(BOOL_VAL(AS_FLOAT(a) <= AS_FLOAT(b)));
                } else if (IS_STRING(a) && IS_STRING(b)) {
                    ObjString* sa = AS_STRING(a);
                    ObjString* sb = AS_STRING(b);
                    int min_len = sa->length < sb->length ? sa->length : sb->length;
                    int ord = memcmp(sa->chars, sb->chars, (size_t)min_len);
                    if (ord == 0) ord = (sa->length > sb->length) - (sa->length < sb->length);
                    PUSH(BOOL_VAL(ord <= 0));
                } else {
                    runtime_error(vm, "Can't compare those types.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                DISPATCH();
            }

            CASE(OP_GREATER): {
                Value b = POP();
                Value a = POP();
                if (IS_INT(a) && IS_INT(b)) {
                    PUSH(BOOL_VAL(AS_INT(a) > AS_INT(b)));
                } else if (IS_FLOAT(a) && IS_FLOAT(b)) {
                    PUSH(BOOL_VAL(AS_FLOAT(a) > AS_FLOAT(b)));
                } else if (IS_STRING(a) && IS_STRING(b)) {
                    ObjString* sa = AS_STRING(a);
                    ObjString* sb = AS_STRING(b);
                    int min_len = sa->length < sb->length ? sa->length : sb->length;
                    int ord = memcmp(sa->chars, sb->chars, (size_t)min_len);
                    if (ord == 0) ord = (sa->length > sb->length) - (sa->length < sb->length);
                    PUSH(BOOL_VAL(ord > 0));
                } else {
                    runtime_error(vm, "Can't compare those types.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                DISPATCH();
            }

            CASE(OP_GREATER_EQUAL): {
                Value b = POP();
                Value a = POP();
                if (IS_INT(a) && IS_INT(b)) {
                    PUSH(BOOL_VAL(AS_INT(a) >= AS_INT(b)));
                } else if (IS_FLOAT(a) && IS_FLOAT(b)) {
                    PUSH(BOOL_VAL(AS_FLOAT(a) >= AS_FLOAT(b)));
                } else if (IS_STRING(a) && IS_STRING(b)) {
                    ObjString* sa = AS_STRING(a);
                    ObjString* sb = AS_STRING(b);
                    int min_len = sa->length < sb->length ? sa->length : sb->length;
                    int ord = memcmp(sa->chars, sb->chars, (size_t)min_len);
                    if (ord == 0) ord = (sa->length > sb->length) - (sa->length < sb->length);
                    PUSH(BOOL_VAL(ord >= 0));
                } else {
                    runtime_error(vm, "Can't compare those types.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                DISPATCH();
            }

            CASE(OP_NOT): {
                Value val = POP();
                if (!IS_BOOL(val)) {
                    runtime_error(vm, "Can only use 'not' on bools.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                PUSH(BOOL_VAL(!AS_BOOL(val)));
                DISPATCH();
            }

            CASE(OP_GET_LOCAL): {
                uint8_t slot = READ_BYTE();
                PUSH(frame->slots[slot]);
                DISPATCH();
            }

            CASE(OP_SET_LOCAL): {
                uint8_t slot = READ_BYTE();
                frame->slots[slot] = PEEK(0);
                DISPATCH();
            }

            CASE(OP_GET_GLOBAL): {
                uint8_t name_idx = READ_BYTE();
                Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
                ObjString* name = AS_STRING(name_val);
                void* val = table_get(&vm->globals, name->chars, name->length);
                if (val == NULL) {
                    runtime_error(vm, "Undefined variable '%s'.", name->chars);
                    return INTERPRET_RUNTIME_ERROR;
                }
                GlobalEntry* entry = (GlobalEntry*)val;
                PUSH(entry->value);
                DISPATCH();
            }

            CASE(OP_GET_GLOBAL_LONG): {
                uint16_t name_idx = READ_SHORT();
                Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
                ObjString* name = AS_STRING(name_val);
                void* val = table_get(&vm->globals, name->chars, name->length);
                if (val == NULL) {
                    runtime_error(vm, "Undefined variable '%s'.", name->chars);
                    return INTERPRET_RUNTIME_ERROR;
                }
                GlobalEntry* entry = (GlobalEntry*)val;
                PUSH(entry->value);
                DISPATCH();
            }

            CASE(OP_DEFINE_GLOBAL): {
                uint8_t name_idx = READ_BYTE();
                uint8_t is_mutable = READ_BYTE();
                Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
                ObjString* name = AS_STRING(name_val);
                Value val = POP();

                /* Allow redefinition: overwrite existing entry (REPL iterative workflow) */
                GlobalEntry* existing = (GlobalEntry*)table_get(&vm->globals, name->chars, name->length);
                if (existing != NULL) {
                    existing->value = val;
                    existing->is_mutable = (is_mutable != 0);
                    DISPATCH();
                }

                GlobalEntry* entry = (GlobalEntry*)malloc(sizeof(GlobalEntry));
                entry->value = val;
                entry->is_mutable = (is_mutable != 0);
                table_set(&vm->globals, name->chars, name->length, entry);
                DISPATCH();
            }

            CASE(OP_SET_GLOBAL): {
                uint8_t name_idx = READ_BYTE();
                Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
                ObjString* name = AS_STRING(name_val);

                void* existing = table_get(&vm->globals, name->chars, name->length);
                if (existing == NULL) {
                    runtime_error(vm, "Undefined variable '%s'.", name->chars);
                    return INTERPRET_RUNTIME_ERROR;
                }

                GlobalEntry* entry = (GlobalEntry*)existing;
                if (!entry->is_mutable) {
                    runtime_error(vm, "Cannot assign to immutable variable '%s'.", name->chars);
                    return INTERPRET_RUNTIME_ERROR;
                }

                entry->value = PEEK(0);  /* leave value on stack */
                DISPATCH();
            }

            CASE(OP_SET_GLOBAL_LONG): {
                uint16_t name_idx = READ_SHORT();
                Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
                ObjString* name = AS_STRING(name_val);

                void* existing = table_get(&vm->globals, name->chars, name->length);
                if (existing == NULL) {
                    runtime_error(vm, "Undefined variable '%s'.", name->chars);
                    return INTERPRET_RUNTIME_ERROR;
                }

                GlobalEntry* entry = (GlobalEntry*)existing;
                if (!entry->is_mutable) {
                    runtime_error(vm, "Cannot assign to immutable variable '%s'.", name->chars);
                    return INTERPRET_RUNTIME_ERROR;
                }

                entry->value = PEEK(0);  /* leave value on stack */
                DISPATCH();
            }

            CASE(OP_DEFINE_GLOBAL_LONG): {
                uint16_t name_idx = READ_SHORT();
                uint8_t is_mutable = READ_BYTE();
                Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
                ObjString* name = AS_STRING(name_val);
                Value val = POP();

                GlobalEntry* existing = (GlobalEntry*)table_get(&vm->globals, name->chars, name->length);
                if (existing != NULL) {
                    existing->value = val;
                    existing->is_mutable = (is_mutable != 0);
                    DISPATCH();
                }

                GlobalEntry* entry = (GlobalEntry*)malloc(sizeof(GlobalEntry));
                entry->value = val;
                entry->is_mutable = (is_mutable != 0);
                table_set(&vm->globals, name->chars, name->length, entry);
                DISPATCH();
            }

            CASE(OP_POP): {
                DROP();
                DISPATCH();
            }

            CASE(OP_JUMP): {
                uint16_t offset = READ_SHORT();
                frame->ip += offset;
                DISPATCH();
            }

            CASE(OP_JUMP_IF_FALSE): {
                uint16_t offset = READ_SHORT();
                Value condition = PEEK(0);
                if (IS_BOOL(condition) && !AS_BOOL(condition)) {
                    frame->ip += offset;
                }
                DISPATCH();
            }

            CASE(OP_LOOP): {
                uint16_t offset = READ_SHORT();
                frame->ip -= offset;
                DISPATCH();
            }

            CASE(OP_BARK): {
                Value val = POP();
                value_print(val, stdout);
                printf("\n");
                DISPATCH();
            }

            CASE(OP_ASSERT): {
                uint8_t assert_args = READ_BYTE();
                Value cond = POP();
                if (!IS_BOOL(cond) || !AS_BOOL(cond)) {
                    runtime_error(vm, "Assertion failed.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                (void)assert_args;
                DISPATCH();
            }

            CASE(OP_CALL): {
                uint8_t arg_count = READ_BYTE();
                Value callee = PEEK(arg_count);

                if (IS_CLASS(callee)) {
                    /* Breed construction: create instance and populate fields */
                    ObjClass* klass = AS_CLASS(callee);

                    if (arg_count != klass->field_count) {
                        runtime_error(vm, "Breed '%s' expects %d fields but got %d.",
                                      klass->name->chars, klass->field_count, arg_count);
                        return INTERPRET_RUNTIME_ERROR;
                    }

                    ObjInstance* instance = new_instance(klass);

                    /* Arguments are on the stack in field-declaration order
                     * (compiler reordered them). Map them to named fields. */
                    for (int i = 0; i < klass->field_count; i++) {
                        ObjString* fname = klass->field_names[i];
                        Value arg_val = PEEK(arg_count - 1 - i);
                        value_table_set(&instance->fields, OBJ_VAL(fname), arg_val);
                    }

                    /* Pop all args + the class value, push the instance */
                    vm->stack_top -= arg_count + 1;
                    PUSH(OBJ_VAL(instance));
                    DISPATCH();
                }

                if (IS_NATIVE(callee)) {
                    ObjNative* native = AS_NATIVE(callee);
                    if (arg_count != native->arity) {
                        runtime_error(vm, "Expected %d arguments but got %d.",
                                      native->arity, arg_count);
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    NativeFn fn = native->function;
                    Value result = fn(vm, arg_count, vm->stack_top - arg_count);
                    vm->stack_top -= arg_count + 1; /* pop args + callee */
                    PUSH(result);
                    DISPATCH();
                }

                if (!IS_CLOSURE(callee)) {
                    runtime_error(vm, "Can only call functions.");
                    return INTERPRET_RUNTIME_ERROR;
                }

                ObjClosure* closure = AS_CLOSURE(callee);
                ObjFunction* fn = closure->function;

                if (arg_count != fn->arity) {
                    runtime_error(vm, "Expected %d arguments but got %d.",
                                  fn->arity, arg_count);
                    return INTERPRET_RUNTIME_ERROR;
                }

                if (vm->frame_count >= FRAMES_MAX) {
                    runtime_error_overflow(vm);
                    return INTERPRET_RUNTIME_ERROR;
                }

                /* Pre-check stack space for the new frame */
                if (vm->stack_top + 256 > vm->stack + STACK_MAX) {
                    runtime_error(vm, "Stack overflow: too many nested calls.");
                    return INTERPRET_RUNTIME_ERROR;
                }

                CallFrame* new_frame = &vm->frames[vm->frame_count++];
                new_frame->closure = closure;
                new_frame->chunk = &fn->chunk;
                new_frame->ip = fn->chunk.code;
                new_frame->slots = vm->stack_top - arg_count - 1;
                new_frame->fn_name = fn->name ? fn->name->chars : "script";
                new_frame->source = frame->source;
                new_frame->file_path = frame->file_path;

                frame = new_frame;
                DISPATCH();
            }

            CASE(OP_RETURN): {
                Value result = POP();

                /* Close any upvalues in this frame's slots before popping */
                close_upvalues(vm, frame->slots);

                vm->frame_count--;

                if (vm->frame_count == 0) {
                    /* Returning from top-level script -- save result for REPL */
                    vm->last_result = result;
                    vm->has_last_result = true;
                    if (vm->debug_mode) {
                        fprintf(stderr, "[debug] Objects allocated: %d\n", vm->object_count);
                        fprintf(stderr, "[debug] Stack depth at exit: %d\n",
                                (int)(vm->stack_top - vm->stack));
#ifdef PEPPER_TRACK_STACK_DEPTH
                        fprintf(stderr, "[debug] Peak stack depth: %d\n", vm->peak_stack_depth);
#else
                        fprintf(stderr, "[debug] Peak stack depth tracking disabled\n");
#endif
                    }
                    return INTERPRET_OK;
                }

                /* Returning from a function call:
                 * discard all locals + function value from caller's stack,
                 * then push the return value back */
                vm->stack_top = frame->slots;
                PUSH(result);

                /* Restore caller's frame */
                frame = &vm->frames[vm->frame_count - 1];
                DISPATCH();
            }

            CASE(OP_TO_STRING): {
                Value val = PEEK(0);
                if (IS_STRING(val)) DISPATCH();  /* Already a string, no-op */
                StringBuffer buf;
                string_buffer_init(&buf);
                value_to_string(val, &buf);
                const char* cstr = string_buffer_to_cstr(&buf);
                DROP();
                ObjString* str = copy_string(cstr, buf.count);
                PUSH(OBJ_VAL(str));
                string_buffer_free(&buf);
                DISPATCH();
            }

            CASE(OP_INVOKE_LONG): /* fall through — 16-bit name index variant */
            CASE(OP_INVOKE): {
                int name_idx;
                if (frame->ip[-1] == OP_INVOKE_LONG) {
                    uint8_t hi = READ_BYTE();
                    uint8_t lo = READ_BYTE();
                    name_idx = (hi << 8) | lo;
                } else {
                    name_idx = READ_BYTE();
                }
                uint8_t arg_count = READ_BYTE();
                Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
                ObjString* method_name = AS_STRING(name_val);

                Value receiver = PEEK(arg_count);

                /* Fast path: array length/push (most common in benchmarks) */
                if (IS_OBJ(receiver) && AS_OBJ(receiver)->type == OBJ_ARRAY) {
                    ObjArray* arr = AS_ARRAY(receiver);
                    if (method_name == vm->str_length && arg_count == 0) {
                        vm->stack_top[-1] = INT_VAL(arr->elements.count);
                        DISPATCH();
                    }
                    if (method_name == vm->str_push && arg_count == 1) {
                        Value val = vm->stack_top[-1];
                        value_retain(val);
                        ARRAY_PUSH(arr->elements, Value, val);
                        vm->stack_top--;
                        vm->stack_top[-1] = OBJ_VAL(arr);
                        DISPATCH();
                    }
                }

                /* Fast path: .length() for string, dict, set, tuple */
                if (method_name == vm->str_length && arg_count == 0 && IS_OBJ(receiver)) {
                    ObjType otype = AS_OBJ(receiver)->type;
                    if (otype == OBJ_STRING) {
                        ObjString* s = AS_STRING(receiver);
                        vm->stack_top[-1] = INT_VAL(string_codepoint_count(s));
                        DISPATCH();
                    } else if (otype == OBJ_DICT) {
                        vm->stack_top[-1] = INT_VAL(AS_DICT(receiver)->table.count);
                        DISPATCH();
                    } else if (otype == OBJ_SET) {
                        vm->stack_top[-1] = INT_VAL(AS_SET(receiver)->table.count);
                        DISPATCH();
                    } else if (otype == OBJ_TUPLE) {
                        vm->stack_top[-1] = INT_VAL(AS_TUPLE(receiver)->count);
                        DISPATCH();
                    }
                }

                /* Primitive types have no methods */
                if (!IS_OBJ(receiver)) {
                    runtime_error(vm, "Type '%s' has no methods.",
                                  IS_INT(receiver) ? "int" :
                                  IS_FLOAT(receiver) ? "float" :
                                  IS_BOOL(receiver) ? "bool" : "unknown");
                    return INTERPRET_RUNTIME_ERROR;
                }

                switch (AS_OBJ(receiver)->type) {
                    case OBJ_STRING: {
                        InterpretResult result = invoke_string_method(vm, method_name, arg_count);
                        if (result != INTERPRET_OK) return result;
                        break;
                    }
                    case OBJ_ARRAY: {
                        InterpretResult result = invoke_array_method(vm, method_name, arg_count);
                        if (result != INTERPRET_OK) return result;
                        break;
                    }
                    case OBJ_CLASS: {
                        /* Static trick call on the breed itself:
                         * Vector2.make(...) -- receiver is the class value. */
                        ObjClass* klass = AS_CLASS(receiver);
                        ObjClosure* method = (ObjClosure*)table_get(
                            &klass->methods,
                            method_name->chars, method_name->length);

                        if (method == NULL) {
                            runtime_error(vm, "breed '%s' has no static trick '%.*s'.",
                                          klass->name->chars,
                                          method_name->length, method_name->chars);
                            return INTERPRET_RUNTIME_ERROR;
                        }

                        ObjFunction* fn = method->function;

                        if (arg_count != fn->arity) {
                            runtime_error(vm, "static trick '%.*s' expects %d arguments but got %d.",
                                          method_name->chars, fn->arity, arg_count);
                            return INTERPRET_RUNTIME_ERROR;
                        }

                        if (vm->frame_count >= FRAMES_MAX) {
                            runtime_error_overflow(vm);
                            return INTERPRET_RUNTIME_ERROR;
                        }

                        CallFrame* cls_frame = &vm->frames[vm->frame_count++];
                        cls_frame->closure = method;
                        cls_frame->chunk = &fn->chunk;
                        cls_frame->ip = fn->chunk.code;
                        /* slots[0] is the class value; static bodies cannot
                         * use 'paw', so it is simply ignored. */
                        cls_frame->slots = vm->stack_top - arg_count - 1;
                        cls_frame->fn_name = fn->name ? fn->name->chars : method_name->chars;
                        cls_frame->source = frame->source;
                        cls_frame->file_path = frame->file_path;

                        frame = cls_frame;
                        DISPATCH();
                    }
                    case OBJ_INSTANCE: {
                        ObjInstance* instance = AS_INSTANCE(receiver);
                        ObjClosure* method = (ObjClosure*)table_get(
                            &instance->klass->methods,
                            method_name->chars, method_name->length);

                        if (method == NULL) {
                            runtime_error(vm, "'%s' instance has no method '%.*s'.",
                                          instance->klass->name->chars,
                                          method_name->length, method_name->chars);
                            return INTERPRET_RUNTIME_ERROR;
                        }

                        ObjFunction* fn = method->function;

                        if (arg_count != fn->arity) {
                            runtime_error(vm, "Method '%.*s' expects %d arguments but got %d.",
                                          method_name->length, method_name->chars,
                                          fn->arity, arg_count);
                            return INTERPRET_RUNTIME_ERROR;
                        }

                        if (vm->frame_count >= FRAMES_MAX) {
                            runtime_error_overflow(vm);
                            return INTERPRET_RUNTIME_ERROR;
                        }

                        /* Set up call frame for the method.
                         * The receiver (instance) is at peek(arg_count) = slots[0] = paw.
                         * Arguments are at slots[1..arg_count]. */
                        CallFrame* new_frame = &vm->frames[vm->frame_count++];
                        new_frame->closure = method;
                        new_frame->chunk = &fn->chunk;
                        new_frame->ip = fn->chunk.code;
                        new_frame->slots = vm->stack_top - arg_count - 1;
                        new_frame->fn_name = fn->name ? fn->name->chars : method_name->chars;
                        new_frame->source = frame->source;
                        new_frame->file_path = frame->file_path;

                        frame = new_frame;
                        break;
                    }
                    case OBJ_DICT: {
                        InterpretResult result = invoke_dict_method(vm, method_name, arg_count);
                        if (result != INTERPRET_OK) return result;
                        break;
                    }
                    case OBJ_SET: {
                        InterpretResult result = invoke_set_method(vm, method_name, arg_count);
                        if (result != INTERPRET_OK) return result;
                        break;
                    }
                    case OBJ_TUPLE: {
                        InterpretResult result = invoke_tuple_method(vm, method_name, arg_count);
                        if (result != INTERPRET_OK) return result;
                        break;
                    }
                    case OBJ_MATRIX: {
                        InterpretResult result = invoke_matrix_method(vm, method_name, arg_count);
                        if (result != INTERPRET_OK) return result;
                        break;
                    }
                    case OBJ_BYTES: {
                        InterpretResult result = invoke_bytes_method(vm, method_name, arg_count);
                        if (result != INTERPRET_OK) return result;
                        break;
                    }
                    default:
                        runtime_error(vm, "Type has no methods.");
                        return INTERPRET_RUNTIME_ERROR;
                }
                DISPATCH();
            }

            CASE(OP_INDEX_GET): {
                Value index_val = POP();
                Value object = POP();

                if (IS_STRING(object) && IS_INT(index_val)) {
                    ObjString* str = AS_STRING(object);
                    int64_t idx = AS_INT(index_val);
                    int cp_count = string_codepoint_count(str);

                    if (idx < 0 || idx >= cp_count) {
                        runtime_error(vm, "String index %" PRId64 " out of bounds (length %d).",
                                      idx, cp_count);
                        return INTERPRET_RUNTIME_ERROR;
                    }

                    ObjString* ch = utf8_codepoint_at(str->chars, str->length, (int)idx);
                    PUSH(OBJ_VAL(ch));
                    DISPATCH();
                }

                if (IS_ARRAY(object) && IS_INT(index_val)) {
                    ObjArray* arr = AS_ARRAY(object);
                    int64_t idx = AS_INT(index_val);

                    if (idx < 0 || idx >= arr->elements.count) {
                        runtime_error(vm, "Array index %" PRId64 " out of bounds (length %d).",
                                      idx, arr->elements.count);
                        return INTERPRET_RUNTIME_ERROR;
                    }

                    Value elem = ARRAY_GET(arr->elements, Value, (int)idx);
                    PUSH(elem);
                    DISPATCH();
                }

                if (IS_DICT(object)) {
                    ObjDict* dict = AS_DICT(object);
                    Value found_val;
                    if (!value_table_get(&dict->table, index_val, &found_val)) {
                        /* Format the key for the error message */
                        StringBuffer key_buf;
                        string_buffer_init(&key_buf);
                        if (IS_STRING(index_val)) string_buffer_append_char(&key_buf, '"');
                        value_to_string(index_val, &key_buf);
                        if (IS_STRING(index_val)) string_buffer_append_char(&key_buf, '"');
                        runtime_error(vm, "Key %s not found in dict. Use .get(key, default) for safe access.",
                                      string_buffer_to_cstr(&key_buf));
                        string_buffer_free(&key_buf);
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    PUSH(found_val);
                    DISPATCH();
                }

                if (IS_TUPLE(object) && IS_INT(index_val)) {
                    ObjTuple* tuple = AS_TUPLE(object);
                    int64_t idx = AS_INT(index_val);

                    if (idx < 0 || idx >= tuple->count) {
                        runtime_error(vm, "Tuple index %" PRId64 " out of bounds (tuple has %d elements).",
                                      idx, tuple->count);
                        return INTERPRET_RUNTIME_ERROR;
                    }

                    PUSH(tuple->elements[idx]);
                    DISPATCH();
                }

                runtime_error(vm, "Can't index that type.");
                return INTERPRET_RUNTIME_ERROR;
            }

            CASE(OP_INDEX_SET): {
                Value val = POP();
                Value index_val = POP();
                Value object = POP();

                if (IS_TUPLE(object)) {
                    runtime_error(vm, "Tuples are immutable -- can't assign to tuple elements.");
                    return INTERPRET_RUNTIME_ERROR;
                }

                if (IS_DICT(object)) {
                    ObjDict* dict = AS_DICT(object);
                    /* Check if key already exists for retain/release */
                    Value old_val;
                    bool had_old = value_table_get(&dict->table, index_val, &old_val);
                    value_retain(index_val);
                    value_retain(val);
                    value_table_set(&dict->table, index_val, val);
                    if (had_old) {
                        value_release(old_val);
                        value_release(index_val);  /* Key was already present, release extra retain */
                    }
                    /* Push value back (assignment expression result) */
                    PUSH(val);
                    DISPATCH();
                }

                if (!IS_ARRAY(object)) {
                    runtime_error(vm, "Can't set index on that type.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                if (!IS_INT(index_val)) {
                    runtime_error(vm, "Array index must be an integer.");
                    return INTERPRET_RUNTIME_ERROR;
                }

                ObjArray* arr = AS_ARRAY(object);
                int64_t idx = AS_INT(index_val);

                if (idx < 0 || idx >= arr->elements.count) {
                    runtime_error(vm, "Array index %" PRId64 " out of bounds (length %d).",
                                  idx, arr->elements.count);
                    return INTERPRET_RUNTIME_ERROR;
                }

                /* Set the element */
                Value* elem_ptr = (Value*)dynarray_get(&arr->elements, (int)idx);
                value_retain(val);
                value_release(*elem_ptr);
                *elem_ptr = val;

                /* Push value back (assignment expression result) */
                PUSH(val);
                DISPATCH();
            }

            CASE(OP_CLASS): {
                uint8_t name_idx = READ_BYTE();
                uint8_t field_count = READ_BYTE();
                Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
                ObjString* name = AS_STRING(name_val);
                ObjClass* klass = new_class(name);

                /* Read field name constants */
                klass->field_count = field_count;
                if (field_count > 0) {
                    klass->field_names = ALLOC(ObjString*, field_count);
                    for (int i = 0; i < field_count; i++) {
                        uint8_t fidx = READ_BYTE();
                        Value fname_val = ARRAY_GET(frame->chunk->constants, Value, fidx);
                        klass->field_names[i] = AS_STRING(fname_val);
                    }
                }

                PUSH(OBJ_VAL(klass));
                DISPATCH();
            }

            CASE(OP_METHOD_LONG): /* fall through - 16-bit name index variant */
            CASE(OP_METHOD): {
                int name_idx;
                if (frame->ip[-1] == OP_METHOD_LONG) {
                    uint8_t hi = READ_BYTE();
                    uint8_t lo = READ_BYTE();
                    name_idx = (hi << 8) | lo;
                } else {
                    name_idx = READ_BYTE();
                }
                Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
                ObjString* method_name = AS_STRING(name_val);

                /* Top of stack: closure. Below it: class. */
                Value closure_val = PEEK(0);
                Value class_val = PEEK(1);

                if (!IS_CLOSURE(closure_val) || !IS_CLASS(class_val)) {
                    runtime_error(vm, "Bad method binding.");
                    return INTERPRET_RUNTIME_ERROR;
                }

                ObjClass* klass = AS_CLASS(class_val);
                table_set(&klass->methods, method_name->chars, method_name->length,
                          AS_CLOSURE(closure_val));

                /* Pop the closure, leave the class on stack */
                DROP();
                DISPATCH();
            }

            CASE(OP_INHERIT): {
                /* Stack: [... child_class, parent_class(top)] */
                Value parent_val = PEEK(0);  /* top */
                Value child_val = PEEK(1);   /* below */

                ObjClass* parent = AS_CLASS(parent_val);
                ObjClass* child = AS_CLASS(child_val);

                /* Copy-down: copy all parent methods into child's method table.
                 * Child's own OP_METHOD calls come AFTER this and will overwrite
                 * entries for overridden methods. */
                for (int i = 0; i < parent->methods.capacity; i++) {
                    Entry* entry = &parent->methods.entries[i];
                    if (entry->is_occupied && !entry->is_tombstone) {
                        table_set(&child->methods, entry->key, entry->key_length, entry->value);
                    }
                }

                /* Set superclass pointer and retain reference */
                child->superclass = parent;
                obj_retain((Obj*)parent);

                /* Pop parent class from stack, leave child on top */
                DROP();
                DISPATCH();
            }

            CASE(OP_SUPER_INVOKE): {
                uint8_t name_idx = READ_BYTE();
                uint8_t parent_idx = READ_BYTE();
                uint8_t arg_count = READ_BYTE();
                Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
                ObjString* method_name = AS_STRING(name_val);
                Value parent_name_val = ARRAY_GET(frame->chunk->constants, Value, parent_idx);
                ObjString* parent_name = AS_STRING(parent_name_val);

                /* Receiver is below the arguments on the stack */
                Value receiver = PEEK(arg_count);
                ObjClass* receiver_class;
                if (IS_INSTANCE(receiver)) {
                    receiver_class = AS_INSTANCE(receiver)->klass;
                } else if (IS_CLASS(receiver)) {
                    receiver_class = AS_CLASS(receiver);
                } else {
                    runtime_error(vm, "'super' used outside breed method.");
                    return INTERPRET_RUNTIME_ERROR;
                }

                /* Resolve the parent named by the method's defining breed,
                 * rather than the dynamic receiver's immediate parent. */
                ObjClass* superclass = receiver_class;
                while (superclass != NULL &&
                       (superclass->name->length != parent_name->length ||
                        memcmp(superclass->name->chars, parent_name->chars,
                               (size_t)parent_name->length) != 0)) {
                    superclass = superclass->superclass;
                }
                if (superclass == NULL) {
                    runtime_error(vm, "Breed '%s' has no parent breed '%s'.",
                                  receiver_class->name->chars, parent_name->chars);
                    return INTERPRET_RUNTIME_ERROR;
                }

                /* Look up the method in the SUPERCLASS's method table */
                ObjClosure* method = (ObjClosure*)table_get(
                    &superclass->methods, method_name->chars, method_name->length);

                if (method == NULL) {
                    runtime_error(vm, "Parent breed '%s' has no trick '%s'.",
                                  superclass->name->chars, method_name->chars);
                    return INTERPRET_RUNTIME_ERROR;
                }

                ObjFunction* fn = method->function;

                if (arg_count != fn->arity) {
                    runtime_error(vm, "Trick '%s' expects %d arguments but got %d.",
                                  method_name->chars, fn->arity, arg_count);
                    return INTERPRET_RUNTIME_ERROR;
                }

                if (vm->frame_count >= FRAMES_MAX) {
                    runtime_error_overflow(vm);
                    return INTERPRET_RUNTIME_ERROR;
                }

                /* Set up call frame -- same as OP_INVOKE but with parent's closure */
                CallFrame* new_frame = &vm->frames[vm->frame_count++];
                new_frame->closure = method;
                new_frame->chunk = &fn->chunk;
                new_frame->ip = fn->chunk.code;
                new_frame->slots = vm->stack_top - arg_count - 1;
                new_frame->fn_name = fn->name ? fn->name->chars : method_name->chars;
                new_frame->source = frame->source;
                new_frame->file_path = frame->file_path;

                frame = new_frame;
                DISPATCH();
            }

            CASE(OP_TYPE_CHECK): {
                uint8_t name_idx = READ_BYTE();
                Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
                ObjString* type_name = AS_STRING(name_val);
                Value subject = POP();

                bool matches = false;

                /* Check primitive types */
                if (strcmp(type_name->chars, "int") == 0) {
                    matches = IS_INT(subject);
                } else if (strcmp(type_name->chars, "float") == 0) {
                    matches = IS_FLOAT(subject);
                } else if (strcmp(type_name->chars, "str") == 0) {
                    matches = IS_STRING(subject);
                } else if (strcmp(type_name->chars, "bool") == 0) {
                    matches = IS_BOOL(subject);
                }
                /* Check breed instances -- walk the class hierarchy */
                else if (IS_INSTANCE(subject)) {
                    ObjInstance* inst = AS_INSTANCE(subject);
                    ObjClass* klass = inst->klass;
                    while (klass != NULL) {
                        if (klass->name == type_name ||
                            strcmp(klass->name->chars, type_name->chars) == 0) {
                            matches = true;
                            break;
                        }
                        klass = klass->superclass;
                    }
                }

                if (!push(vm, BOOL_VAL(matches))) return INTERPRET_RUNTIME_ERROR;
                DISPATCH();
            }

            CASE(OP_GET_PROPERTY): {
                uint8_t name_idx = READ_BYTE();
                Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
                ObjString* prop_name = AS_STRING(name_val);

                Value receiver = PEEK(0);
                if (!IS_INSTANCE(receiver)) {
                    runtime_error(vm, "Only breed instances have fields.");
                    return INTERPRET_RUNTIME_ERROR;
                }

                ObjInstance* instance = AS_INSTANCE(receiver);
                Value field_val;
                if (value_table_get(&instance->fields, OBJ_VAL(prop_name), &field_val)) {
                    DROP(); /* pop the instance */
                    PUSH(field_val);
                    DISPATCH();
                }

                runtime_error(vm, "'%s' instance has no field '%.*s'.",
                              instance->klass->name->chars,
                              prop_name->length, prop_name->chars);
                return INTERPRET_RUNTIME_ERROR;
            }

            CASE(OP_SET_PROPERTY): {
                uint8_t name_idx = READ_BYTE();
                Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
                ObjString* prop_name = AS_STRING(name_val);

                /* Stack: [instance][value] with value on top */
                Value value = POP();
                Value receiver = POP();

                if (!IS_INSTANCE(receiver)) {
                    runtime_error(vm, "Only breed instances have fields.");
                    return INTERPRET_RUNTIME_ERROR;
                }

                ObjInstance* instance = AS_INSTANCE(receiver);
                value_table_set(&instance->fields, OBJ_VAL(prop_name), value);

                /* Push the value back as the assignment result */
                PUSH(value);
                DISPATCH();
            }

            CASE(OP_CLOSURE_LONG): /* fall through - 16-bit fn index variant */
            CASE(OP_CLOSURE): {
                int fn_idx;
                if (frame->ip[-1] == OP_CLOSURE_LONG) {
                    uint8_t hi = READ_BYTE();
                    uint8_t lo = READ_BYTE();
                    fn_idx = (hi << 8) | lo;
                } else {
                    fn_idx = READ_BYTE();
                }
                Value fn_val = ARRAY_GET(frame->chunk->constants, Value, fn_idx);
                ObjFunction* fn = AS_FUNCTION(fn_val);
                ObjClosure* closure = new_closure(fn);
                PUSH(OBJ_VAL(closure));

                for (int i = 0; i < closure->upvalue_count; i++) {
                    uint8_t is_local = READ_BYTE();
                    uint8_t index = READ_BYTE();
                    if (is_local) {
                        closure->upvalues[i] = capture_upvalue(vm, frame->slots + index);
                    } else {
                        closure->upvalues[i] = frame->closure->upvalues[index];
                    }
                }
                DISPATCH();
            }

            CASE(OP_GET_UPVALUE): {
                uint8_t slot = READ_BYTE();
                PUSH(*frame->closure->upvalues[slot]->location);
                DISPATCH();
            }

            CASE(OP_SET_UPVALUE): {
                uint8_t slot = READ_BYTE();
                *frame->closure->upvalues[slot]->location = PEEK(0);
                DISPATCH();
            }

            CASE(OP_CLOSE_UPVALUE): {
                close_upvalues(vm, vm->stack_top - 1);
                DROP();
                DISPATCH();
            }

            CASE(OP_ARRAY_NEW): {
                uint8_t count = READ_BYTE();
                uint8_t type_hint = READ_BYTE();

                ElemTypeKind elem_type;
                if (type_hint <= ELEM_STR) {
                    elem_type = (ElemTypeKind)type_hint;
                } else if (count > 0) {
                    Value first = PEEK(count - 1);
                    if (IS_INT(first)) elem_type = ELEM_INT;
                    else if (IS_FLOAT(first)) elem_type = ELEM_FLOAT;
                    else if (IS_BOOL(first)) elem_type = ELEM_BOOL;
                    else if (IS_STRING(first)) elem_type = ELEM_STR;
                    else elem_type = ELEM_INT;
                } else {
                    elem_type = ELEM_INT;
                }

                ObjArray* arr = new_array(elem_type);

                /* Pop elements in reverse order and add to array */
                /* Stack has: [elem0, elem1, ..., elemN-1] with elemN-1 on top */
                /* We need to add them in order: elem0 first */
                for (int i = count - 1; i >= 0; i--) {
                    Value val = PEEK(i);
                    value_retain(val);
                    ARRAY_PUSH(arr->elements, Value, val);
                }
                /* Pop all elements from stack */
                vm->stack_top -= count;

                PUSH(OBJ_VAL(arr));
                DISPATCH();
            }

            CASE(OP_DICT_NEW): {
                uint8_t count = READ_BYTE();  /* Number of key-value pairs */

                /* Determine types from first key-value pair, or default for empty */
                ElemTypeKind key_type = ELEM_INT;
                ElemTypeKind val_type = ELEM_INT;
                if (count > 0) {
                    /* Stack layout: [k0, v0, k1, v1, ...] with k0 deepest */
                    Value first_key = PEEK(count * 2 - 1);
                    key_type = value_to_elem_type(first_key);
                    Value first_val = PEEK(count * 2 - 2);
                    val_type = value_to_elem_type(first_val);
                }

                ObjDict* dict = new_dict(key_type, val_type);

                /* Pop pairs from stack and insert into table.
                 * Stack has: bottom [k0, v0, k1, v1, ... kN-1, vN-1] top
                 * We peek from the top, so peek(0) = vN-1, peek(1) = kN-1, etc. */
                for (int i = count - 1; i >= 0; i--) {
                    Value key = PEEK(i * 2 + 1);
                    Value val = PEEK(i * 2);
                    value_retain(key);
                    value_retain(val);
                    value_table_set(&dict->table, key, val);
                }
                vm->stack_top -= count * 2;

                PUSH(OBJ_VAL(dict));
                DISPATCH();
            }

            CASE(OP_SET_NEW): {
                uint8_t count = READ_BYTE();

                ElemTypeKind elem_type = ELEM_INT;
                if (count > 0) {
                    Value first = PEEK(count - 1);
                    elem_type = value_to_elem_type(first);
                }

                ObjSet* set = new_set(elem_type);

                /* Stack has: bottom [e0, e1, ..., eN-1] top */
                for (int i = count - 1; i >= 0; i--) {
                    Value elem = PEEK(i);
                    value_retain(elem);
                    value_table_set(&set->table, elem, BOOL_VAL(true));
                }
                vm->stack_top -= count;

                PUSH(OBJ_VAL(set));
                DISPATCH();
            }

            CASE(OP_TUPLE_NEW): {
                uint8_t count = READ_BYTE();
                /* Stack has: [elem0, elem1, ..., elemN-1] with elemN-1 on top */
                Value temp[MAX_TUPLE_ELEMENTS];  /* Max tuple size = 255 (uint8_t operand) */
                for (int i = count - 1; i >= 0; i--) {
                    temp[i] = PEEK(count - 1 - i);
                }
                ObjTuple* tuple = new_tuple(temp, count);
                /* Pop the elements off the stack */
                vm->stack_top -= count;
                PUSH(OBJ_VAL(tuple));
                DISPATCH();
            }

            CASE(OP_MATRIX_NEW): {
                uint8_t mode = READ_BYTE();

                if (mode == 4) {
                    /* Literal mode: pop rows*cols values, create matrix */
                    uint8_t lit_rows = READ_BYTE();
                    uint8_t lit_cols = READ_BYTE();
                    int total = lit_rows * lit_cols;

                    ObjMatrix* matrix = new_matrix(lit_rows, lit_cols, 0.0);
                    if (matrix == NULL) {
                        runtime_error(vm, "That matrix is too big to build.");
                        return INTERPRET_RUNTIME_ERROR;
                    }

                    /* Values are on stack in row-major order: first element deepest */
                    for (int i = total - 1; i >= 0; i--) {
                        Value v = POP();
                        if (IS_INT(v)) matrix->data[i] = (double)AS_INT(v);
                        else if (IS_FLOAT(v)) matrix->data[i] = AS_FLOAT(v);
                        else {
                            runtime_error(vm, "Matrix literal elements must be numeric.");
                            return INTERPRET_RUNTIME_ERROR;
                        }
                    }
                    PUSH(OBJ_VAL(matrix));
                    DISPATCH();
                }

                if (mode == 5) {
                    /* Identity: pop 1 arg (n), create NxN identity matrix */
                    Value n_val = POP();
                    if (!IS_INT(n_val)) {
                        runtime_error(vm, "Matrix.identity() argument must be an integer.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    if (!check_matrix_dims(vm, AS_INT(n_val), AS_INT(n_val))) {
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    int n = (int)AS_INT(n_val);
                    ObjMatrix* matrix = new_matrix(n, n, 0.0);
                    if (matrix == NULL) {
                        runtime_error(vm, "That matrix is too big to build.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    for (int i = 0; i < n; i++) {
                        matrix->data[i * n + i] = 1.0;
                    }
                    PUSH(OBJ_VAL(matrix));
                    DISPATCH();
                }

                if (mode == 6) {
                    /* Zeros: pop 2 args (rows, cols), create zero matrix */
                    Value cols_val = POP();
                    Value rows_val = POP();
                    if (!IS_INT(rows_val) || !IS_INT(cols_val)) {
                        runtime_error(vm, "Matrix.zeros() arguments must be integers.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    if (!check_matrix_dims(vm, AS_INT(rows_val), AS_INT(cols_val))) {
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    int zrows = (int)AS_INT(rows_val);
                    int zcols = (int)AS_INT(cols_val);
                    ObjMatrix* matrix = new_matrix(zrows, zcols, 0.0);
                    if (matrix == NULL) {
                        runtime_error(vm, "That matrix is too big to build.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    PUSH(OBJ_VAL(matrix));
                    DISPATCH();
                }

                /* Modes 2, 3: existing constructor handling */
                int rows, cols;
                double fill = 0.0;

                if (mode == 3) {
                    Value fill_val = POP();
                    Value cols_val = POP();
                    Value rows_val = POP();
                    if (!IS_INT(rows_val) || !IS_INT(cols_val)) {
                        runtime_error(vm, "Matrix rows and cols must be integers.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    if (!check_matrix_dims(vm, AS_INT(rows_val), AS_INT(cols_val))) {
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    rows = (int)AS_INT(rows_val);
                    cols = (int)AS_INT(cols_val);
                    if (IS_INT(fill_val)) fill = (double)AS_INT(fill_val);
                    else if (IS_FLOAT(fill_val)) fill = AS_FLOAT(fill_val);
                    else {
                        runtime_error(vm, "Matrix fill value must be numeric.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                } else if (mode == 2) {
                    Value cols_val = POP();
                    Value rows_val = POP();
                    if (!IS_INT(rows_val) || !IS_INT(cols_val)) {
                        runtime_error(vm, "Matrix rows and cols must be integers.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    if (!check_matrix_dims(vm, AS_INT(rows_val), AS_INT(cols_val))) {
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    rows = (int)AS_INT(rows_val);
                    cols = (int)AS_INT(cols_val);
                } else {
                    runtime_error(vm, "Matrix() takes 2 or 3 arguments.");
                    return INTERPRET_RUNTIME_ERROR;
                }

                if (rows <= 0 || cols <= 0) {
                    runtime_error(vm, "Matrix dimensions must be positive, got %dx%d.", rows, cols);
                    return INTERPRET_RUNTIME_ERROR;
                }

                ObjMatrix* matrix = new_matrix(rows, cols, fill);
                if (matrix == NULL) {
                    runtime_error(vm, "That matrix is too big to build.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                PUSH(OBJ_VAL(matrix));
                DISPATCH();
            }

            CASE(OP_IMPORT): {
                uint8_t path_idx = READ_BYTE();
                uint8_t import_name_count = READ_BYTE();
                Value path_val = ARRAY_GET(frame->chunk->constants, Value, path_idx);
                ObjString* path_str = AS_STRING(path_val);

                /* Read name constants */
                const char* import_names[MAX_IMPORT_NAMES];
                for (int i = 0; i < import_name_count; i++) {
                    uint8_t name_idx = READ_BYTE();
                    Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
                    import_names[i] = AS_STRING(name_val)->chars;
                }

                if (vm_is_stdlib_module(path_str->chars)) {
                    /* Standard library module: look up names in module registry. */
                    const NativeModule* mod = get_stdlib_module(path_str->chars);
                    if (mod == NULL) {
                        runtime_error(vm, "Standard library module '%s' "
                                      "is not registered.",
                                      path_str->chars);
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    for (int i = 0; i < import_name_count; i++) {
                        /* Find the entry in the module */
                        const NativeEntry* entry = NULL;
                        for (int j = 0; j < mod->entry_count; j++) {
                            if (strcmp(mod->entries[j].name, import_names[i]) == 0) {
                                entry = &mod->entries[j];
                                break;
                            }
                        }
                        if (entry == NULL) {
                            runtime_error(vm, "Module '%s' has no member '%s' "
                                          "-- check your spelling.",
                                          path_str->chars, import_names[i]);
                            return INTERPRET_RUNTIME_ERROR;
                        }
                        if (entry->is_constant) {
                            /* Push constant value directly */
                            PUSH(entry->constant_value);
                        } else {
                            /* Create ObjNative and push */
                            ObjNative* native = new_native(entry->function, entry->arity, entry->name);
                            PUSH(OBJ_VAL(native));
                        }
                    }
                } else {
                    /* File-based module import */
                    InterpretResult mod_result = load_user_module(
                        vm, frame->file_path, path_str->chars,
                        import_names, import_name_count);
                    if (mod_result != INTERPRET_OK) {
                        return mod_result;
                    }
                    /* load_user_module pushed the values onto the stack */
                }
                DISPATCH();
            }

            CASE(OP_BYTES_NEW): {
                uint8_t mode = READ_BYTE();
                if (mode == 0) {
                    /* bytes(n): pop int count, push zero-filled buffer */
                    Value n_val = POP();
                    if (!IS_INT(n_val)) {
                        runtime_error(vm, "bytes() argument must be an integer.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    int64_t n = AS_INT(n_val);
                    if (n < 0 || n > BYTES_MAX_LEN_V) {
                        runtime_error(vm, "bytes() size must be in range 0..%d, got %lld.",
                                      BYTES_MAX_LEN_V, (long long)n);
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    ObjBytes* b = new_bytes_zero((int)n);
                    if (b == NULL) {
                        runtime_error(vm, "Could not allocate bytes.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    PUSH(OBJ_VAL(b));
                    DISPATCH();
                }
                if (mode == 1) {
                    /* bytes.from_array(arr): pop [int], push copy as bytes */
                    Value arr_val = POP();
                    if (!IS_ARRAY(arr_val)) {
                        runtime_error(vm, "bytes.from_array() argument must be an [int] array.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    ObjArray* arr = AS_ARRAY(arr_val);
                    ObjBytes* b = new_bytes_zero(arr->elements.count);
                    if (b == NULL) {
                        runtime_error(vm, "Could not allocate bytes.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    for (int i = 0; i < arr->elements.count; i++) {
                        Value elem = ARRAY_GET(arr->elements, Value, i);
                        if (!IS_INT(elem)) {
                            obj_release((Obj*)b);
                            runtime_error(vm, "bytes.from_array() array element %d is not an int.", i);
                            return INTERPRET_RUNTIME_ERROR;
                        }
                        int64_t v = AS_INT(elem);
                        if (v < 0 || v > 255) {
                            obj_release((Obj*)b);
                            runtime_error(vm, "bytes.from_array() element %d must be in range 0..255, got %lld.",
                                          i, (long long)v);
                            return INTERPRET_RUNTIME_ERROR;
                        }
                        b->data[i] = (uint8_t)v;
                    }
                    PUSH(OBJ_VAL(b));
                    DISPATCH();
                }
                if (mode == 2) {
                    /* bytes.from_str(s): pop str, push copy of its UTF-8 bytes */
                    Value sv = POP();
                    if (!IS_STRING(sv)) {
                        runtime_error(vm, "bytes.from_str() argument must be a str.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    ObjString* s = AS_STRING(sv);
                    ObjBytes* b = new_bytes_zero(s->length);
                    if (b == NULL) {
                        runtime_error(vm, "Could not allocate bytes.");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    if (s->length > 0) {
                        memcpy(b->data, s->chars, (size_t)s->length);
                    }
                    PUSH(OBJ_VAL(b));
                    DISPATCH();
                }
                runtime_error(vm, "Unknown OP_BYTES_NEW mode %d.", mode);
                return INTERPRET_RUNTIME_ERROR;
            }

            CASE(OP_FOR_INT_INIT): {
                uint8_t var_slot = READ_BYTE();
                uint8_t end_slot = READ_BYTE();
                uint16_t offset = READ_SHORT();
                if (frame->slots[var_slot].as.integer >= frame->slots[end_slot].as.integer) {
                    frame->ip += offset;
                }
                DISPATCH();
            }

            CASE(OP_FOR_RANGE_INIT): {
                uint8_t var_slot = READ_BYTE();
                uint8_t end_slot = READ_BYTE();
                uint8_t step_slot = READ_BYTE();
                uint16_t offset = READ_SHORT();
                int64_t var = frame->slots[var_slot].as.integer;
                int64_t end = frame->slots[end_slot].as.integer;
                int64_t step = frame->slots[step_slot].as.integer;
                if (step == 0) {
                    runtime_error(vm, "loop step must not be zero");
                    return INTERPRET_RUNTIME_ERROR;
                }
                bool exhausted = (step > 0) ? (var >= end) : (var <= end);
                if (exhausted) {
                    frame->ip += offset;
                }
                DISPATCH();
            }

            CASE(OP_FOR_RANGE_STEP): {
                uint8_t var_slot = READ_BYTE();
                uint8_t step_slot = READ_BYTE();
                uint16_t offset = READ_SHORT();
                int64_t var = frame->slots[var_slot].as.integer;
                int64_t step = frame->slots[step_slot].as.integer;
                if (int_add_overflow(var, step)) {
                    runtime_error(vm, "Integer overflow in loop variable.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                frame->slots[var_slot].as.integer = var + step;
                frame->ip -= offset;
                DISPATCH();
            }

            CASE(OP_FOR_INT_STEP): {
                uint8_t var_slot = READ_BYTE();
                uint16_t offset = READ_SHORT();
                if (frame->slots[var_slot].as.integer == INT64_MAX) {
                    runtime_error(vm, "Integer overflow.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                frame->slots[var_slot].as.integer++;
                frame->ip -= offset;
                DISPATCH();
            }

            CASE(OP_LENGTH): {
                Value receiver = vm->stack_top[-1];
                if (IS_OBJ(receiver)) {
                    ObjType otype = AS_OBJ(receiver)->type;
                    if (otype == OBJ_ARRAY) {
                        vm->stack_top[-1] = INT_VAL(AS_ARRAY(receiver)->elements.count);
                        DISPATCH();
                    } else if (otype == OBJ_STRING) {
                        vm->stack_top[-1] = INT_VAL(string_codepoint_count(AS_STRING(receiver)));
                        DISPATCH();
                    } else if (otype == OBJ_DICT) {
                        vm->stack_top[-1] = INT_VAL(AS_DICT(receiver)->table.count);
                        DISPATCH();
                    } else if (otype == OBJ_SET) {
                        vm->stack_top[-1] = INT_VAL(AS_SET(receiver)->table.count);
                        DISPATCH();
                    } else if (otype == OBJ_TUPLE) {
                        vm->stack_top[-1] = INT_VAL(AS_TUPLE(receiver)->count);
                        DISPATCH();
                    }
                }
                runtime_error(vm, "Type has no length().");
                return INTERPRET_RUNTIME_ERROR;
            }

            CASE(OP_ARRAY_PUSH): {
                Value val = vm->stack_top[-1];
                Value receiver = vm->stack_top[-2];
                ObjArray* arr = AS_ARRAY(receiver);
                value_retain(val);
                ARRAY_PUSH(arr->elements, Value, val);
                vm->stack_top--;  /* pop value, leave array on stack */
                DISPATCH();
            }

            CASE(OP_RESULT_NEW): {
                uint8_t tag = READ_BYTE();
                Value payload = POP();
                if (tag == 0) {
                    /* ok(payload): new_result_ok retains the borrowed payload. */
                    PUSH(OBJ_VAL(new_result_ok(payload)));
                } else {
                    /* err(msg): payload is a str. Co-own the borrowed string so
                     * the variant's payload reference is balanced (mirrors the
                     * ok path's internal retain). */
                    obj_retain(AS_OBJ(payload));
                    PUSH(OBJ_VAL(new_result_err(AS_STRING(payload))));
                }
                DISPATCH();
            }

            CASE(OP_MAYBE_NEW): {
                uint8_t tag = READ_BYTE();
                if (tag == 0) {
                    /* something(payload) */
                    Value payload = POP();
                    PUSH(OBJ_VAL(new_maybe_something(payload)));
                } else {
                    /* nothing */
                    PUSH(OBJ_VAL(new_maybe_nothing()));
                }
                DISPATCH();
            }

            CASE(OP_SNAG): {
                Value top = PEEK(0);
                /* top is a result[T]. If ok, unwrap the payload in place and
                 * continue. If err, propagate by returning the variant to the
                 * caller — reusing the OP_RETURN machinery exactly. */
                if (AS_VARIANT(top)->flag) {
                    vm->stack_top[-1] = AS_VARIANT(top)->payload;
                    DISPATCH();
                }
                Value result = POP();
                close_upvalues(vm, frame->slots);
                vm->frame_count--;
                if (vm->frame_count == 0) {
                    /* snag at top level (checker forbids, but stay safe) */
                    vm->last_result = result;
                    vm->has_last_result = true;
                    return INTERPRET_OK;
                }
                vm->stack_top = frame->slots;
                PUSH(result);
                frame = &vm->frames[vm->frame_count - 1];
                DISPATCH();
            }

            CASE(OP_OR_ELSE): {
                uint16_t offset = READ_SHORT();
                Value top = PEEK(0);
                /* top is a maybe[T]. If something, unwrap in place and jump over
                 * the default expression; if nothing, drop it and fall through to
                 * evaluate the default. */
                if (AS_VARIANT(top)->flag) {
                    vm->stack_top[-1] = AS_VARIANT(top)->payload;
                    frame->ip += offset;
                } else {
                    DROP();
                }
                DISPATCH();
            }

            CASE(OP_RESULT_CHECK): {
                uint8_t tag = READ_BYTE();
                Value v = POP();
                bool want_ok = (tag == 0);
                PUSH(BOOL_VAL(IS_RESULT(v) && (AS_VARIANT(v)->flag == want_ok)));
                DISPATCH();
            }

            CASE(OP_MAYBE_CHECK): {
                uint8_t tag = READ_BYTE();
                Value v = POP();
                bool want_some = (tag == 0);
                PUSH(BOOL_VAL(IS_MAYBE(v) && (AS_VARIANT(v)->flag == want_some)));
                DISPATCH();
            }

            CASE(OP_UNWRAP_VARIANT): {
                Value v = POP();
                PUSH(AS_VARIANT(v)->payload);
                DISPATCH();
            }

    LOOP_END

#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif

#undef READ_BYTE
#undef READ_SHORT
#undef READ_CONSTANT
#undef PUSH
#undef POP
#undef PEEK
#undef DROP
#undef DISPATCH
#undef CASE
#undef LOOP_START
#undef LOOP_END
}

/* --- Public API --- */

/* --- Module system helpers --- */

/* vm_is_stdlib_module: delegate to shared stdlib registry. */
static bool vm_is_stdlib_module(const char* name) {
    return is_stdlib_module_name(name);
}

/* Resolve a module path relative to the importing file's directory.
 * Writes the resolved path into 'resolved' (up to resolved_size bytes).
 * Returns true on success. */
static bool resolve_module_path(const char* importer_path, const char* module_path,
                                char* resolved, int resolved_size) {
    if (importer_path == NULL) {
        /* No importer path -- use module_path as-is */
        int len = (int)strlen(module_path);
        if (len >= resolved_size) return false;
        memcpy(resolved, module_path, (size_t)len + 1);
        return true;
    }

    /* Find the last directory separator in the importer path */
    const char* last_sep = NULL;
    for (const char* p = importer_path; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\') last_sep = p;
    }

    if (last_sep == NULL) {
        /* Importer is in current directory */
        int len = (int)strlen(module_path);
        if (len >= resolved_size) return false;
        memcpy(resolved, module_path, (size_t)len + 1);
    } else {
        /* Concatenate importer's directory + module_path */
        int dir_len = (int)(last_sep - importer_path) + 1; /* include the separator */
        int mod_len = (int)strlen(module_path);
        /* Skip "./" prefix in module_path if present */
        const char* mod_start = module_path;
        int mod_start_len = mod_len;
        if (mod_len >= 2 && module_path[0] == '.' && (module_path[1] == '/' || module_path[1] == '\\')) {
            mod_start = module_path + 2;
            mod_start_len = mod_len - 2;
        }
        if (dir_len + mod_start_len >= resolved_size) return false;
        memcpy(resolved, importer_path, (size_t)dir_len);
        memcpy(resolved + dir_len, mod_start, (size_t)mod_start_len);
        resolved[dir_len + mod_start_len] = '\0';
    }

    /* Normalize backslashes to forward slashes */
    for (char* p = resolved; *p != '\0'; p++) {
        if (*p == '\\') *p = '/';
    }

    return true;
}


/* Try to open a file with extension fallback.
 * If path doesn't exist as-is and doesn't end with .poodle,
 * try appending .poodle.
 * Returns the resolved path (static buffer) or NULL. */
static const char* try_open_module_file(const char* path) {
    static char path_buf[PATH_BUF_SIZE];

    /* Try as-is first */
    FILE* f = NULL;
#ifdef _MSC_VER
    fopen_s(&f, path, "rb");
#else
    f = fopen(path, "rb");
#endif
    if (f != NULL) {
        fclose(f);
        int len = (int)strlen(path);
        if (len >= (int)sizeof(path_buf)) return NULL;
        memcpy(path_buf, path, (size_t)len + 1);
        return path_buf;
    }

    /* Check if it already has an extension */
    const char* dot = strrchr(path, '.');
    const char* sep = strrchr(path, '/');
    if (dot != NULL && (sep == NULL || dot > sep)) {
        /* Has an extension but file not found */
        return NULL;
    }

    /* Try .poodle */
    int len = (int)strlen(path);
    if (len + 7 >= (int)sizeof(path_buf)) return NULL;
    memcpy(path_buf, path, (size_t)len);
    memcpy(path_buf + len, ".poodle", 8);
#ifdef _MSC_VER
    fopen_s(&f, path_buf, "rb");
#else
    f = fopen(path_buf, "rb");
#endif
    if (f != NULL) {
        fclose(f);
        return path_buf;
    }

    return NULL;
}

/* Load and execute a user module file. Pushes imported values onto the caller VM's stack.
 * Uses a fresh temporary VM for execution, then extracts exported values by walking
 * the module's AST to map top-level declaration names to stack slot indices.
 * Returns INTERPRET_OK on success, error result on failure. */
static InterpretResult load_user_module(VM* vm, const char* importer_path,
                                        const char* module_path_raw,
                                        const char** names, int name_count) {
    char resolved[PATH_BUF_SIZE];

    /* Resolve relative path */
    if (!resolve_module_path(importer_path, module_path_raw, resolved, (int)sizeof(resolved))) {
        runtime_error(vm, "Module path too long: '%s'", module_path_raw);
        return INTERPRET_RUNTIME_ERROR;
    }

    /* Try to find the file (with extension fallback) */
    const char* actual_path_ptr = try_open_module_file(resolved);
    if (actual_path_ptr == NULL) {
        runtime_error(vm, "Cannot find module file '%s'.", resolved);
        return INTERPRET_RUNTIME_ERROR;
    }

    /* Copy immediately: try_open_module_file returns a pointer into a shared
     * static buffer that NESTED module loads overwrite; using it directly
     * would corrupt this load's cache key after a nested import runs. */
    char actual_path[PATH_BUF_SIZE];
    snprintf(actual_path, sizeof(actual_path), "%s", actual_path_ptr);

    /* Check for circular imports */
    for (int i = 0; i < vm->loading_stack_count; i++) {
        if (strcmp(vm->loading_stack[i], actual_path) == 0) {
            /* Build circular dependency chain */
            char chain[2048];
            int pos = 0;
            for (int j = i; j < vm->loading_stack_count; j++) {
                pos += snprintf(chain + pos, sizeof(chain) - (size_t)pos, "%s -> ", vm->loading_stack[j]);
            }
            snprintf(chain + pos, sizeof(chain) - (size_t)pos, "%s", actual_path);
            runtime_error(vm, "Circular import detected: %s", chain);
            return INTERPRET_RUNTIME_ERROR;
        }
    }

    /* Check cache */
    void* cached = table_get(&vm->loaded_modules, actual_path, (int)strlen(actual_path));
    if (cached != NULL) {
        /* Module already loaded -- extract requested names from cached globals */
        Table* mod_globals = (Table*)cached;
        for (int i = 0; i < name_count; i++) {
            void* val_ptr = table_get(mod_globals, names[i], (int)strlen(names[i]));
            if (val_ptr == NULL) {
                runtime_error(vm, "Module '%s' has no member '%s'.",
                              module_path_raw, names[i]);
                return INTERPRET_RUNTIME_ERROR;
            }
            if (!push(vm, *(Value*)val_ptr)) return INTERPRET_RUNTIME_ERROR;
        }
        return INTERPRET_OK;
    }

    /* Read the module file */
    char* source = read_file(actual_path);
    if (source == NULL) {
        runtime_error(vm, "Cannot read module file '%s'.", actual_path);
        return INTERPRET_RUNTIME_ERROR;
    }

    /* Push onto loading stack for circular detection */
    if (vm->loading_stack_count >= MAX_LOADING_DEPTH) {
        runtime_error(vm, "Module import depth too deep.");
        free(source);
        return INTERPRET_RUNTIME_ERROR;
    }
    size_t ap_len = strlen(actual_path) + 1;
    char* loading_path = (char*)malloc(ap_len);
    memcpy(loading_path, actual_path, ap_len);
    vm->loading_stack[vm->loading_stack_count++] = loading_path;

    InterpretResult result = INTERPRET_RUNTIME_ERROR;
    Arena arena = arena_create(1024 * 1024);
    bool mod_vm_initialized = false;
    VM mod_vm;

    /* Parse -- keep arena alive so we can walk the AST for export names */
    ParseResult pr = parse(source, &arena);
    if (pr.had_error) {
        runtime_error(vm, "Parse error in module '%s'.", actual_path);
        goto cleanup;
    }

    /* Type check -- resolve the module's own imports relative to its
     * directory, like the driver does for top-level files. */
    {
        const char* last_sep = NULL;
        for (const char* p = actual_path; *p != '\0'; p++) {
            if (*p == '/' || *p == '\\') last_sep = p;
        }
        if (last_sep != NULL) {
            size_t len = (size_t)(last_sep - actual_path);
            char* dir = malloc(len + 1);
            if (dir != NULL) {
                memcpy(dir, actual_path, len);
                dir[len] = '\0';
                checker_set_module_dir(dir);
                free(dir);
            }
        }
        CheckResult cr = check(pr.program, source, &arena);
        if (cr.had_error) {
            for (int e = 0; e < cr.error_count; e++) {
                fprintf(stderr, "  module check error: %s (line %d, col %d)\n",
                        cr.errors[e].message, cr.errors[e].line, cr.errors[e].column);
            }
            runtime_error(vm, "Type error in module '%s'.", actual_path);
            goto cleanup;
        }
        checker_set_module_dir(NULL);
    }

    /* Compile */
    CompileResult comp = compile(pr.program, source, false);
    if (comp.had_error) {
        runtime_error(vm, "Compile error in module '%s'.", actual_path);
        goto cleanup;
    }

    /* Execute the module in a fresh temporary VM. */
    vm_init(&mod_vm);
    mod_vm_initialized = true;
    /* Share the loading stack for circular detection in nested imports */
    mod_vm.loading_stack_count = vm->loading_stack_count;
    for (int i = 0; i < vm->loading_stack_count; i++) {
        mod_vm.loading_stack[i] = vm->loading_stack[i];
    }
    register_builtin_natives(&mod_vm);

    result = vm_interpret(&mod_vm, comp.function, source, actual_path);
    if (result != INTERPRET_OK) {
        goto cleanup;
    }

    /* Build export table by walking the module's AST.
     * The compiler assigns local slots sequentially for top-level declarations.
     * After vm_interpret returns, the module's locals remain on mod_vm.stack. */
    {
        Table* exports = (Table*)malloc(sizeof(Table));
        table_init(exports);

        /* The exports table is cached in vm->loaded_modules and outlives the
         * module source buffer, so table keys are copied here (owned forever;
         * a small, bounded leak per loaded module). */
        ASTNode* program = pr.program;
        int slot = 0;
        for (int i = 0; i < program->program.stmt_count; i++) {
            ASTNode* stmt = program->program.stmts[i];
            if (stmt == NULL) continue;

            if (stmt->type == NODE_LET_DECL || stmt->type == NODE_MUT_DECL) {
                Value* heap_val = (Value*)malloc(sizeof(Value));
                *heap_val = mod_vm.stack[slot];
                /* Retain: the exports cache outlives the module VM, whose
                 * vm_free would otherwise destroy these objects while the
                 * importing VM still references them. */
                value_retain(*heap_val);
                char* key = malloc((size_t)stmt->var_decl.name.length + 1);
                memcpy(key, stmt->var_decl.name.start, (size_t)stmt->var_decl.name.length);
                key[stmt->var_decl.name.length] = '\0';
                table_set(exports, key, stmt->var_decl.name.length, heap_val);
                slot++;
            } else if (stmt->type == NODE_FN_DEF) {
                Value* heap_val = (Value*)malloc(sizeof(Value));
                *heap_val = mod_vm.stack[slot];
                value_retain(*heap_val);
                char* key = malloc((size_t)stmt->fn_def.name.length + 1);
                memcpy(key, stmt->fn_def.name.start, (size_t)stmt->fn_def.name.length);
                key[stmt->fn_def.name.length] = '\0';
                table_set(exports, key, stmt->fn_def.name.length, heap_val);
                slot++;
            } else if (stmt->type == NODE_BREED_DEF) {
                Value* heap_val = (Value*)malloc(sizeof(Value));
                *heap_val = mod_vm.stack[slot];
                value_retain(*heap_val);
                char* key = malloc((size_t)stmt->breed_def.name.length + 1);
                memcpy(key, stmt->breed_def.name.start, (size_t)stmt->breed_def.name.length);
                key[stmt->breed_def.name.length] = '\0';
                table_set(exports, key, stmt->breed_def.name.length, heap_val);
                /* Only the class remains on the stack: OP_CLASS pushes it and
                 * every OP_METHOD pops its closure when binding. Method bodies
                 * live inside the class, so exactly ONE persistent slot. */
                slot += 1;
            } else if (stmt->type == NODE_RETRIEVE) {
                /* Imported names occupy slots */
                slot += stmt->retrieve.name_count;
            }
            /* Expression statements use OP_POP -- no persistent slot */
        }

        /* Cache the module exports for future imports */
        ObjString* cache_key = copy_string(actual_path, (int)strlen(actual_path));
        table_set(&vm->loaded_modules, cache_key->chars, cache_key->length, exports);

        /* Extract requested names and push onto caller VM's stack */
        for (int i = 0; i < name_count; i++) {
            void* val_ptr = table_get(exports, names[i], (int)strlen(names[i]));
            if (val_ptr == NULL) {
                runtime_error(vm, "Module '%s' has no member '%s'.",
                              module_path_raw, names[i]);
                result = INTERPRET_RUNTIME_ERROR;
                goto cleanup;
            }
            if (!push(vm, *(Value*)val_ptr)) {
                result = INTERPRET_RUNTIME_ERROR;
                goto cleanup;
            }
        }
    }

    result = INTERPRET_OK;

cleanup:
    if (mod_vm_initialized) vm_free(&mod_vm);
    arena_destroy(&arena);
    free(source);
    vm->loading_stack_count--;
    free(loading_path);
    return result;
}

void vm_init(VM* vm) {
    vm->frames = (CallFrame*)malloc(sizeof(CallFrame) * FRAMES_MAX);
    vm->frame_count = 0;
    vm->stack = (Value*)malloc(sizeof(Value) * STACK_MAX);
    vm->stack_top = vm->stack;
    table_init(&vm->globals);
    table_init(&vm->strings);
    table_init(&vm->loaded_modules);
    vm->loading_stack_count = 0;
    vm->open_upvalues = NULL;
    vm->objects = NULL;
    vm->object_count = 0;
    vm->source = NULL;
    vm->file_path = NULL;
    vm->debug_mode = false;
    vm->peak_stack_depth = 0;
    vm->last_result = BOOL_VAL(false);
    vm->has_last_result = false;

    /* Cached method name strings — initialized lazily in run() */
    vm->str_length = NULL;
    vm->str_push = NULL;
    vm->str_pop = NULL;
    vm->str_join = NULL;
    vm->str_elements = NULL;
    vm->str_has = NULL;
    vm->str_get = NULL;
    vm->str_remove = NULL;
    vm->str_find = NULL;
    vm->str_keys = NULL;
    vm->str_values = NULL;
    vm->str_add = NULL;
    vm->str_contains = NULL;
    vm->str_slice = NULL;
    vm->str_split = NULL;
    vm->str_merge = NULL;
    vm->str_union = NULL;
    vm->str_intersect = NULL;
    vm->str_diff = NULL;
    vm->str_rows = NULL;
    vm->str_cols = NULL;
    vm->str_transpose = NULL;
    vm->str_dot = NULL;
    vm->str_trace = NULL;
    vm->str_determinant = NULL;
    vm->str_set_method = NULL;
}

void vm_free(VM* vm) {
    /* Free all tracked VM-local objects */
    Obj* obj = vm->objects;
    while (obj != NULL) {
        Obj* next = obj->next;
        obj_free(obj);
        obj = next;
    }
    vm->objects = NULL;
    vm->object_count = 0;

    /* Free GlobalEntry* values in globals table before freeing the table */
    if (vm->globals.entries != NULL) {
        for (int i = 0; i < vm->globals.capacity; i++) {
            Entry* e = &vm->globals.entries[i];
            if (e->is_occupied && !e->is_tombstone && e->value != NULL) {
                free(e->value);  /* free the GlobalEntry* */
            }
        }
    }
    table_free(&vm->globals);
    table_free(&vm->strings);

    /* Free cached module export tables and their Value* entries */
    if (vm->loaded_modules.entries != NULL) {
        for (int i = 0; i < vm->loaded_modules.capacity; i++) {
            Entry* entry = &vm->loaded_modules.entries[i];
            if (entry->is_occupied && entry->value != NULL) {
                Table* mod_table = (Table*)entry->value;
                /* Free each malloc'd Value* stored in the module's export table */
                if (mod_table->entries != NULL) {
                    for (int j = 0; j < mod_table->capacity; j++) {
                        Entry* mod_entry = &mod_table->entries[j];
                        if (mod_entry->is_occupied && mod_entry->value != NULL) {
                            free(mod_entry->value);
                        }
                    }
                }
                table_free(mod_table);
                free(mod_table);
            }
        }
    }
    table_free(&vm->loaded_modules);

    vm->loading_stack_count = 0;

    free(vm->frames);
    vm->frames = NULL;
    free(vm->stack);
    vm->stack = NULL;
    vm->stack_top = NULL;
    vm->frame_count = 0;
}

InterpretResult vm_interpret(VM* vm, ObjFunction* function, const char* source, const char* file_path) {
    vm->source = source;
    vm->file_path = file_path;

    /* Reset stack */
    vm->stack_top = vm->stack;

    /* Wrap the top-level script function in an ObjClosure.
     * We don't push it on the stack (no GC to worry about with ref counting),
     * keeping backward compatibility with existing local slot indices. */
    ObjClosure* closure = new_closure(function);

    /* Set up the initial call frame (script-level) */
    CallFrame* frame = &vm->frames[0];
    frame->closure = closure;
    frame->chunk = &function->chunk;
    frame->ip = function->chunk.code;
    frame->slots = vm->stack;
    frame->fn_name = "script";
    frame->source = source;
    frame->file_path = file_path;
    vm->frame_count = 1;

    return run(vm);
}

void define_native(VM* vm, const char* name, NativeFn function, int arity) {
    ObjNative* native = new_native(function, arity, name);
    ObjString* name_str = copy_string(name, (int)strlen(name));
    GlobalEntry* entry = (GlobalEntry*)malloc(sizeof(GlobalEntry));
    entry->value = OBJ_VAL(native);
    entry->is_mutable = false;  /* natives are always immutable */
    table_set(&vm->globals, name_str->chars, name_str->length, entry);
}


