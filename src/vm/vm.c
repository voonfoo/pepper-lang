#include "vm/vm.h"
#include "compiler/opcode.h"
#include "common/memory.h"
#include "common/strings.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdint.h>
#include <inttypes.h>

/* Forward declarations for method dispatch. */
static void runtime_error(VM* vm, const char* format, ...);
static InterpretResult invoke_string_method(VM* vm, ObjString* method_name, uint8_t arg_count);
static InterpretResult invoke_array_method(VM* vm, ObjString* method_name, uint8_t arg_count);

/* --- Stack operations --- */

static bool push(VM* vm, Value value) {
    if (vm->stack_top >= vm->stack + STACK_MAX) {
        /* Use runtime_error for formatted output if we have a frame */
        if (vm->frame_count > 0) {
            runtime_error(vm, "Ruh-roh! Stack overflow -- too many bones piled up!");
        } else {
            fprintf(stderr, "runtime error: Ruh-roh! Stack overflow -- too many bones piled up!\n");
        }
        return false;
    }
    *vm->stack_top = value;
    vm->stack_top++;
    /* Track peak stack depth */
    int depth = (int)(vm->stack_top - vm->stack);
    if (depth > vm->peak_stack_depth) {
        vm->peak_stack_depth = depth;
    }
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

/* Walk source string to find the Nth line (1-based). Returns pointer to start of line. */
static const char* find_source_line(const char* source, int target_line) {
    if (source == NULL) return NULL;
    const char* ptr = source;
    int current_line = 1;
    while (current_line < target_line && *ptr != '\0') {
        if (*ptr == '\n') {
            current_line++;
        }
        ptr++;
    }
    return (current_line == target_line) ? ptr : NULL;
}

/* Find the length of a line (up to newline or end of string). */
static int line_length(const char* line_start) {
    if (line_start == NULL) return 0;
    const char* end = line_start;
    while (*end != '\0' && *end != '\n' && *end != '\r') {
        end++;
    }
    return (int)(end - line_start);
}

/* Count digits in a number for alignment. */
static int count_digits(int n) {
    if (n <= 0) return 1;
    int digits = 0;
    while (n > 0) { digits++; n /= 10; }
    return digits;
}

static void runtime_error(VM* vm, const char* format, ...) {
    CallFrame* frame = &vm->frames[vm->frame_count - 1];
    int offset = (int)(frame->ip - frame->chunk->code - 1);
    int line = frame->chunk->lines[offset];
    int col = frame->chunk->columns[offset];

    /* Print error message */
    fprintf(stderr, "runtime error: ");
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fprintf(stderr, "\n");

    /* Source location with file path */
    const char* fpath = frame->file_path ? frame->file_path : "<unknown>";
    fprintf(stderr, " --> %s:%d:%d\n", fpath, line, col);

    /* Source snippet with caret pointing */
    const char* src = frame->source;
    if (src != NULL) {
        const char* line_start = find_source_line(src, line);
        if (line_start != NULL) {
            int len = line_length(line_start);
            int digits = count_digits(line);

            /* Gutter line */
            fprintf(stderr, "%*s|\n", digits + 1, "");

            /* Source line */
            fprintf(stderr, "%d | %.*s\n", line, len, line_start);

            /* Caret line */
            fprintf(stderr, "%*s|", digits + 1, "");
            for (int i = 0; i < col; i++) {
                fputc(' ', stderr);
            }
            fprintf(stderr, "^\n");
        }
    }

    /* Stack trace */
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
    if (method_name->length == 6 && memcmp(method_name->chars, "length", 6) == 0) {
        if (arg_count != 0) {
            runtime_error(vm, "length() takes no arguments, pup!");
            return INTERPRET_RUNTIME_ERROR;
        }
        int count = utf8_codepoint_count(str->chars, str->length);
        vm->stack_top -= arg_count + 1; /* pop receiver + args */
        push(vm, INT_VAL(count));
        return INTERPRET_OK;
    }

    /* contains(substr) -> bool */
    if (method_name->length == 8 && memcmp(method_name->chars, "contains", 8) == 0) {
        if (arg_count != 1) {
            runtime_error(vm, "contains() takes exactly 1 argument, pup!");
            return INTERPRET_RUNTIME_ERROR;
        }
        Value arg = peek(vm, 0);
        if (!IS_STRING(arg)) {
            runtime_error(vm, "contains() argument must be a string, pup!");
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjString* substr = AS_STRING(arg);
        bool found = (strstr(str->chars, substr->chars) != NULL);
        vm->stack_top -= arg_count + 1; /* pop receiver + args */
        push(vm, BOOL_VAL(found));
        return INTERPRET_OK;
    }

    /* slice(start, end) -> str */
    if (method_name->length == 5 && memcmp(method_name->chars, "slice", 5) == 0) {
        if (arg_count != 2) {
            runtime_error(vm, "slice() takes exactly 2 arguments, pup!");
            return INTERPRET_RUNTIME_ERROR;
        }
        Value end_val = peek(vm, 0);
        Value start_val = peek(vm, 1);
        if (!IS_INT(start_val) || !IS_INT(end_val)) {
            runtime_error(vm, "slice() arguments must be int, pup!");
            return INTERPRET_RUNTIME_ERROR;
        }
        int64_t start = AS_INT(start_val);
        int64_t end = AS_INT(end_val);
        int cp_count = utf8_codepoint_count(str->chars, str->length);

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

    /* split(delim) -> [str] */
    if (method_name->length == 5 && memcmp(method_name->chars, "split", 5) == 0) {
        if (arg_count != 1) {
            runtime_error(vm, "split() takes exactly 1 argument, pup!");
            return INTERPRET_RUNTIME_ERROR;
        }
        Value arg = peek(vm, 0);
        if (!IS_STRING(arg)) {
            runtime_error(vm, "split() argument must be a string, pup!");
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjString* delim = AS_STRING(arg);

        /* Create result array of strings */
        ObjArray* arr = new_array(ELEM_STR);

        if (delim->length == 0) {
            /* Empty delimiter: split into individual characters */
            int cp_count = utf8_codepoint_count(str->chars, str->length);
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

    runtime_error(vm, "String has no method '%.*s', pup!",
                  method_name->length, method_name->chars);
    return INTERPRET_RUNTIME_ERROR;
}

/* --- Array method dispatch --- */

static InterpretResult invoke_array_method(VM* vm, ObjString* method_name, uint8_t arg_count) {
    Value receiver = peek(vm, arg_count);
    ObjArray* arr = AS_ARRAY(receiver);

    /* length() -> int */
    if (method_name->length == 6 && memcmp(method_name->chars, "length", 6) == 0) {
        if (arg_count != 0) {
            runtime_error(vm, "length() takes no arguments, pup!");
            return INTERPRET_RUNTIME_ERROR;
        }
        int count = arr->elements.count;
        vm->stack_top -= arg_count + 1;
        push(vm, INT_VAL(count));
        return INTERPRET_OK;
    }

    /* push(val) -> void (returns the array for stack consistency) */
    if (method_name->length == 4 && memcmp(method_name->chars, "push", 4) == 0) {
        if (arg_count != 1) {
            runtime_error(vm, "push() takes exactly 1 argument, pup!");
            return INTERPRET_RUNTIME_ERROR;
        }
        Value val = peek(vm, 0);
        ARRAY_PUSH(arr->elements, Value, val);
        vm->stack_top -= arg_count + 1;
        /* Push the array back (result will be OP_POP'd by expression statement) */
        push(vm, OBJ_VAL(arr));
        return INTERPRET_OK;
    }

    /* pop() -> element */
    if (method_name->length == 3 && memcmp(method_name->chars, "pop", 3) == 0) {
        if (arg_count != 0) {
            runtime_error(vm, "pop() takes no arguments, pup!");
            return INTERPRET_RUNTIME_ERROR;
        }
        if (arr->elements.count == 0) {
            runtime_error(vm, "Ruh-roh! Cannot pop from an empty array, pup!");
            return INTERPRET_RUNTIME_ERROR;
        }
        Value val = ARRAY_GET(arr->elements, Value, arr->elements.count - 1);
        arr->elements.count--;
        vm->stack_top -= arg_count + 1;
        push(vm, val);
        return INTERPRET_OK;
    }

    /* join(delim) -> str */
    if (method_name->length == 4 && memcmp(method_name->chars, "join", 4) == 0) {
        if (arg_count != 1) {
            runtime_error(vm, "join() takes exactly 1 argument, pup!");
            return INTERPRET_RUNTIME_ERROR;
        }
        Value delim_val = peek(vm, 0);
        if (!IS_STRING(delim_val)) {
            runtime_error(vm, "join() argument must be a string, pup!");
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

    runtime_error(vm, "Array has no method '%.*s', pup!",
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

/* --- The main execution loop --- */

static InterpretResult run(VM* vm) {
    CallFrame* frame = &vm->frames[vm->frame_count - 1];

#define READ_BYTE() (*frame->ip++)
#define READ_SHORT() \
    (frame->ip += 2, (uint16_t)((frame->ip[-2] << 8) | frame->ip[-1]))
#define READ_CONSTANT() \
    (ARRAY_GET(frame->chunk->constants, Value, READ_BYTE()))

    for (;;) {
        uint8_t instruction = READ_BYTE();
        switch (instruction) {

            case OP_CONSTANT: {
                Value constant = READ_CONSTANT();
                if (!push(vm, constant)) return INTERPRET_RUNTIME_ERROR;
                break;
            }

            case OP_CONSTANT_LONG: {
                uint16_t index = READ_SHORT();
                Value constant = ARRAY_GET(frame->chunk->constants, Value, index);
                if (!push(vm, constant)) return INTERPRET_RUNTIME_ERROR;
                break;
            }

            case OP_TRUE: {
                if (!push(vm, BOOL_VAL(true))) return INTERPRET_RUNTIME_ERROR;
                break;
            }

            case OP_FALSE: {
                if (!push(vm, BOOL_VAL(false))) return INTERPRET_RUNTIME_ERROR;
                break;
            }

            case OP_ADD: {
                Value b = pop(vm);
                Value a = pop(vm);
                if (IS_INT(a) && IS_INT(b)) {
                    int64_t av = AS_INT(a), bv = AS_INT(b);
                    if (int_add_overflow(av, bv)) {
                        runtime_error(vm, "Ruh-roh! That number is too big for this pup to handle!");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    if (!push(vm, INT_VAL(av + bv))) return INTERPRET_RUNTIME_ERROR;
                } else if (IS_FLOAT(a) && IS_FLOAT(b)) {
                    if (!push(vm, FLOAT_VAL(AS_FLOAT(a) + AS_FLOAT(b)))) return INTERPRET_RUNTIME_ERROR;
                } else if (IS_STRING(a) && IS_STRING(b)) {
                    ObjString* as = AS_STRING(a);
                    ObjString* bs = AS_STRING(b);
                    int new_length = as->length + bs->length;
                    char* chars = ALLOC(char, new_length + 1);
                    memcpy(chars, as->chars, (size_t)as->length);
                    memcpy(chars + as->length, bs->chars, (size_t)bs->length);
                    chars[new_length] = '\0';
                    ObjString* result = take_string(chars, new_length);
                    if (!push(vm, OBJ_VAL(result))) return INTERPRET_RUNTIME_ERROR;
                } else {
                    runtime_error(vm, "Ruh-roh! Can't add those types together, pup!");
                    return INTERPRET_RUNTIME_ERROR;
                }
                break;
            }

            case OP_SUBTRACT: {
                Value b = pop(vm);
                Value a = pop(vm);
                if (IS_INT(a) && IS_INT(b)) {
                    int64_t av = AS_INT(a), bv = AS_INT(b);
                    if (int_sub_overflow(av, bv)) {
                        runtime_error(vm, "Ruh-roh! That number is too big for this pup to handle!");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    if (!push(vm, INT_VAL(av - bv))) return INTERPRET_RUNTIME_ERROR;
                } else if (IS_FLOAT(a) && IS_FLOAT(b)) {
                    if (!push(vm, FLOAT_VAL(AS_FLOAT(a) - AS_FLOAT(b)))) return INTERPRET_RUNTIME_ERROR;
                } else {
                    runtime_error(vm, "Ruh-roh! Can't subtract those types, pup!");
                    return INTERPRET_RUNTIME_ERROR;
                }
                break;
            }

            case OP_MULTIPLY: {
                Value b = pop(vm);
                Value a = pop(vm);
                if (IS_INT(a) && IS_INT(b)) {
                    int64_t av = AS_INT(a), bv = AS_INT(b);
                    if (int_mul_overflow(av, bv)) {
                        runtime_error(vm, "Ruh-roh! That number is too big for this pup to handle!");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    if (!push(vm, INT_VAL(av * bv))) return INTERPRET_RUNTIME_ERROR;
                } else if (IS_FLOAT(a) && IS_FLOAT(b)) {
                    if (!push(vm, FLOAT_VAL(AS_FLOAT(a) * AS_FLOAT(b)))) return INTERPRET_RUNTIME_ERROR;
                } else {
                    runtime_error(vm, "Ruh-roh! Can't multiply those types, pup!");
                    return INTERPRET_RUNTIME_ERROR;
                }
                break;
            }

            case OP_DIVIDE: {
                Value b = pop(vm);
                Value a = pop(vm);
                if (IS_INT(a) && IS_INT(b)) {
                    if (AS_INT(b) == 0) {
                        runtime_error(vm, "Ruh-roh! Division by zero -- even puppies know you can't divide by zero!");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    if (!push(vm, INT_VAL(AS_INT(a) / AS_INT(b)))) return INTERPRET_RUNTIME_ERROR;
                } else if (IS_FLOAT(a) && IS_FLOAT(b)) {
                    if (AS_FLOAT(b) == 0.0) {
                        runtime_error(vm, "Ruh-roh! Division by zero -- even puppies know you can't divide by zero!");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    if (!push(vm, FLOAT_VAL(AS_FLOAT(a) / AS_FLOAT(b)))) return INTERPRET_RUNTIME_ERROR;
                } else {
                    runtime_error(vm, "Ruh-roh! Can't divide those types, pup!");
                    return INTERPRET_RUNTIME_ERROR;
                }
                break;
            }

            case OP_MODULO: {
                Value b = pop(vm);
                Value a = pop(vm);
                if (IS_INT(a) && IS_INT(b)) {
                    if (AS_INT(b) == 0) {
                        runtime_error(vm, "Ruh-roh! Division by zero -- even puppies know you can't divide by zero!");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    if (!push(vm, INT_VAL(AS_INT(a) % AS_INT(b)))) return INTERPRET_RUNTIME_ERROR;
                } else {
                    runtime_error(vm, "Ruh-roh! Can't use modulo on those types, pup!");
                    return INTERPRET_RUNTIME_ERROR;
                }
                break;
            }

            case OP_NEGATE: {
                Value val = pop(vm);
                if (IS_INT(val)) {
                    if (AS_INT(val) == INT64_MIN) {
                        runtime_error(vm, "Ruh-roh! That number is too big for this pup to handle!");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    if (!push(vm, INT_VAL(-AS_INT(val)))) return INTERPRET_RUNTIME_ERROR;
                } else if (IS_FLOAT(val)) {
                    if (!push(vm, FLOAT_VAL(-AS_FLOAT(val)))) return INTERPRET_RUNTIME_ERROR;
                } else {
                    runtime_error(vm, "Ruh-roh! Can't negate that type, pup!");
                    return INTERPRET_RUNTIME_ERROR;
                }
                break;
            }

            case OP_EQUAL: {
                Value b = pop(vm);
                Value a = pop(vm);
                if (!push(vm, BOOL_VAL(values_equal(a, b)))) return INTERPRET_RUNTIME_ERROR;
                break;
            }

            case OP_NOT_EQUAL: {
                Value b = pop(vm);
                Value a = pop(vm);
                if (!push(vm, BOOL_VAL(!values_equal(a, b)))) return INTERPRET_RUNTIME_ERROR;
                break;
            }

            case OP_LESS: {
                Value b = pop(vm);
                Value a = pop(vm);
                if (IS_INT(a) && IS_INT(b)) {
                    if (!push(vm, BOOL_VAL(AS_INT(a) < AS_INT(b)))) return INTERPRET_RUNTIME_ERROR;
                } else if (IS_FLOAT(a) && IS_FLOAT(b)) {
                    if (!push(vm, BOOL_VAL(AS_FLOAT(a) < AS_FLOAT(b)))) return INTERPRET_RUNTIME_ERROR;
                } else {
                    runtime_error(vm, "Ruh-roh! Can't compare those types, pup!");
                    return INTERPRET_RUNTIME_ERROR;
                }
                break;
            }

            case OP_LESS_EQUAL: {
                Value b = pop(vm);
                Value a = pop(vm);
                if (IS_INT(a) && IS_INT(b)) {
                    if (!push(vm, BOOL_VAL(AS_INT(a) <= AS_INT(b)))) return INTERPRET_RUNTIME_ERROR;
                } else if (IS_FLOAT(a) && IS_FLOAT(b)) {
                    if (!push(vm, BOOL_VAL(AS_FLOAT(a) <= AS_FLOAT(b)))) return INTERPRET_RUNTIME_ERROR;
                } else {
                    runtime_error(vm, "Ruh-roh! Can't compare those types, pup!");
                    return INTERPRET_RUNTIME_ERROR;
                }
                break;
            }

            case OP_GREATER: {
                Value b = pop(vm);
                Value a = pop(vm);
                if (IS_INT(a) && IS_INT(b)) {
                    if (!push(vm, BOOL_VAL(AS_INT(a) > AS_INT(b)))) return INTERPRET_RUNTIME_ERROR;
                } else if (IS_FLOAT(a) && IS_FLOAT(b)) {
                    if (!push(vm, BOOL_VAL(AS_FLOAT(a) > AS_FLOAT(b)))) return INTERPRET_RUNTIME_ERROR;
                } else {
                    runtime_error(vm, "Ruh-roh! Can't compare those types, pup!");
                    return INTERPRET_RUNTIME_ERROR;
                }
                break;
            }

            case OP_GREATER_EQUAL: {
                Value b = pop(vm);
                Value a = pop(vm);
                if (IS_INT(a) && IS_INT(b)) {
                    if (!push(vm, BOOL_VAL(AS_INT(a) >= AS_INT(b)))) return INTERPRET_RUNTIME_ERROR;
                } else if (IS_FLOAT(a) && IS_FLOAT(b)) {
                    if (!push(vm, BOOL_VAL(AS_FLOAT(a) >= AS_FLOAT(b)))) return INTERPRET_RUNTIME_ERROR;
                } else {
                    runtime_error(vm, "Ruh-roh! Can't compare those types, pup!");
                    return INTERPRET_RUNTIME_ERROR;
                }
                break;
            }

            case OP_NOT: {
                Value val = pop(vm);
                if (!IS_BOOL(val)) {
                    runtime_error(vm, "Ruh-roh! Can only use 'not' on bools, pup!");
                    return INTERPRET_RUNTIME_ERROR;
                }
                if (!push(vm, BOOL_VAL(!AS_BOOL(val)))) return INTERPRET_RUNTIME_ERROR;
                break;
            }

            case OP_GET_LOCAL: {
                uint8_t slot = READ_BYTE();
                if (!push(vm, frame->slots[slot])) return INTERPRET_RUNTIME_ERROR;
                break;
            }

            case OP_SET_LOCAL: {
                uint8_t slot = READ_BYTE();
                frame->slots[slot] = peek(vm, 0);
                break;
            }

            case OP_POP: {
                pop(vm);
                break;
            }

            case OP_JUMP: {
                uint16_t offset = READ_SHORT();
                frame->ip += offset;
                break;
            }

            case OP_JUMP_IF_FALSE: {
                uint16_t offset = READ_SHORT();
                Value condition = peek(vm, 0);
                if (IS_BOOL(condition) && !AS_BOOL(condition)) {
                    frame->ip += offset;
                }
                break;
            }

            case OP_LOOP: {
                uint16_t offset = READ_SHORT();
                frame->ip -= offset;
                break;
            }

            case OP_BARK: {
                Value val = pop(vm);
                value_print(val, stdout);
                printf("\n");
                break;
            }

            case OP_CALL: {
                uint8_t arg_count = READ_BYTE();
                Value callee = peek(vm, arg_count);

                if (IS_CLASS(callee)) {
                    /* Breed construction: create instance and populate fields */
                    ObjClass* klass = AS_CLASS(callee);

                    if (arg_count != klass->field_count) {
                        runtime_error(vm, "Ruh-roh! Breed '%s' expects %d fields but got %d, pup!",
                                      klass->name->chars, klass->field_count, arg_count);
                        return INTERPRET_RUNTIME_ERROR;
                    }

                    ObjInstance* instance = new_instance(klass);

                    /* Arguments are on the stack in field-declaration order
                     * (compiler reordered them). Map them to named fields. */
                    for (int i = 0; i < klass->field_count; i++) {
                        ObjString* fname = klass->field_names[i];
                        Value arg_val = peek(vm, arg_count - 1 - i);
                        /* Allocate a Value on the heap for the table */
                        Value* heap_val = ALLOC(Value, 1);
                        *heap_val = arg_val;
                        table_set(&instance->fields, fname->chars, fname->length, heap_val);
                    }

                    /* Pop all args + the class value, push the instance */
                    vm->stack_top -= arg_count + 1;
                    if (!push(vm, OBJ_VAL(instance))) return INTERPRET_RUNTIME_ERROR;
                    break;
                }

                if (IS_NATIVE(callee)) {
                    ObjNative* native = AS_NATIVE(callee);
                    if (arg_count != native->arity) {
                        runtime_error(vm, "Ruh-roh! Expected %d arguments but got %d, pup!",
                                      native->arity, arg_count);
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    NativeFn fn = native->function;
                    Value result = fn(vm, arg_count, vm->stack_top - arg_count);
                    vm->stack_top -= arg_count + 1; /* pop args + callee */
                    if (!push(vm, result)) return INTERPRET_RUNTIME_ERROR;
                    break;
                }

                if (!IS_CLOSURE(callee)) {
                    runtime_error(vm, "Ruh-roh! Can only call functions, pup!");
                    return INTERPRET_RUNTIME_ERROR;
                }

                ObjClosure* closure = AS_CLOSURE(callee);
                ObjFunction* fn = closure->function;

                if (arg_count != fn->arity) {
                    runtime_error(vm, "Ruh-roh! Expected %d arguments but got %d, pup!",
                                  fn->arity, arg_count);
                    return INTERPRET_RUNTIME_ERROR;
                }

                if (vm->frame_count >= FRAMES_MAX) {
                    runtime_error_overflow(vm);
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
                break;
            }

            case OP_RETURN: {
                Value result = pop(vm);

                /* Close any upvalues in this frame's slots before popping */
                close_upvalues(vm, frame->slots);

                vm->frame_count--;

                if (vm->frame_count == 0) {
                    /* Returning from top-level script */
                    if (vm->debug_mode) {
                        fprintf(stderr, "[debug] Objects allocated: %d\n", vm->object_count);
                        fprintf(stderr, "[debug] Stack depth at exit: %d\n",
                                (int)(vm->stack_top - vm->stack));
                        fprintf(stderr, "[debug] Peak stack depth: %d\n", vm->peak_stack_depth);
                    }
                    return INTERPRET_OK;
                }

                /* Returning from a function call:
                 * discard all locals + function value from caller's stack,
                 * then push the return value back */
                vm->stack_top = frame->slots;
                if (!push(vm, result)) return INTERPRET_RUNTIME_ERROR;

                /* Restore caller's frame */
                frame = &vm->frames[vm->frame_count - 1];
                break;
            }

            case OP_TO_STRING: {
                Value val = peek(vm, 0);
                if (IS_STRING(val)) break;  /* Already a string, no-op */
                StringBuffer buf;
                string_buffer_init(&buf);
                value_to_string(val, &buf);
                const char* cstr = string_buffer_to_cstr(&buf);
                pop(vm);
                ObjString* str = copy_string(cstr, buf.count);
                if (!push(vm, OBJ_VAL(str))) {
                    string_buffer_free(&buf);
                    return INTERPRET_RUNTIME_ERROR;
                }
                string_buffer_free(&buf);
                break;
            }

            case OP_INVOKE: {
                uint8_t name_idx = READ_BYTE();
                uint8_t arg_count = READ_BYTE();
                Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
                ObjString* method_name = AS_STRING(name_val);

                Value receiver = peek(vm, arg_count);
                if (IS_STRING(receiver)) {
                    InterpretResult result = invoke_string_method(vm, method_name, arg_count);
                    if (result != INTERPRET_OK) return result;
                    break;
                }
                if (IS_ARRAY(receiver)) {
                    InterpretResult result = invoke_array_method(vm, method_name, arg_count);
                    if (result != INTERPRET_OK) return result;
                    break;
                }
                if (IS_INSTANCE(receiver)) {
                    ObjInstance* instance = AS_INSTANCE(receiver);
                    ObjClosure* method = (ObjClosure*)table_get(
                        &instance->klass->methods,
                        method_name->chars, method_name->length);

                    if (method == NULL) {
                        runtime_error(vm, "Ruh-roh! '%s' instance has no method '%.*s', pup!",
                                      instance->klass->name->chars,
                                      method_name->length, method_name->chars);
                        return INTERPRET_RUNTIME_ERROR;
                    }

                    ObjFunction* fn = method->function;

                    if (arg_count != fn->arity) {
                        runtime_error(vm, "Ruh-roh! Method '%.*s' expects %d arguments but got %d, pup!",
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

                runtime_error(vm, "Type has no methods, pup!");
                return INTERPRET_RUNTIME_ERROR;
            }

            case OP_INDEX_GET: {
                Value index_val = pop(vm);
                Value object = pop(vm);

                if (IS_STRING(object) && IS_INT(index_val)) {
                    ObjString* str = AS_STRING(object);
                    int64_t idx = AS_INT(index_val);
                    int cp_count = utf8_codepoint_count(str->chars, str->length);

                    if (idx < 0 || idx >= cp_count) {
                        runtime_error(vm, "Ruh-roh! String index %" PRId64 " out of bounds (length %d), pup!",
                                      idx, cp_count);
                        return INTERPRET_RUNTIME_ERROR;
                    }

                    ObjString* ch = utf8_codepoint_at(str->chars, str->length, (int)idx);
                    if (!push(vm, OBJ_VAL(ch))) return INTERPRET_RUNTIME_ERROR;
                    break;
                }

                if (IS_ARRAY(object) && IS_INT(index_val)) {
                    ObjArray* arr = AS_ARRAY(object);
                    int64_t idx = AS_INT(index_val);

                    if (idx < 0 || idx >= arr->elements.count) {
                        runtime_error(vm, "Ruh-roh! Array index %" PRId64 " out of bounds (length %d), pup!",
                                      idx, arr->elements.count);
                        return INTERPRET_RUNTIME_ERROR;
                    }

                    Value elem = ARRAY_GET(arr->elements, Value, (int)idx);
                    if (!push(vm, elem)) return INTERPRET_RUNTIME_ERROR;
                    break;
                }

                runtime_error(vm, "Ruh-roh! Can't index that type, pup!");
                return INTERPRET_RUNTIME_ERROR;
            }

            case OP_INDEX_SET: {
                Value val = pop(vm);
                Value index_val = pop(vm);
                Value object = pop(vm);

                if (!IS_ARRAY(object)) {
                    runtime_error(vm, "Ruh-roh! Can't set index on that type, pup!");
                    return INTERPRET_RUNTIME_ERROR;
                }
                if (!IS_INT(index_val)) {
                    runtime_error(vm, "Ruh-roh! Array index must be an integer, pup!");
                    return INTERPRET_RUNTIME_ERROR;
                }

                ObjArray* arr = AS_ARRAY(object);
                int64_t idx = AS_INT(index_val);

                if (idx < 0 || idx >= arr->elements.count) {
                    runtime_error(vm, "Ruh-roh! Array index %" PRId64 " out of bounds (length %d), pup!",
                                  idx, arr->elements.count);
                    return INTERPRET_RUNTIME_ERROR;
                }

                /* Set the element */
                Value* elem_ptr = (Value*)dynarray_get(&arr->elements, (int)idx);
                *elem_ptr = val;

                /* Push value back (assignment expression result) */
                if (!push(vm, val)) return INTERPRET_RUNTIME_ERROR;
                break;
            }

            case OP_CLASS: {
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

                if (!push(vm, OBJ_VAL(klass))) return INTERPRET_RUNTIME_ERROR;
                break;
            }

            case OP_METHOD: {
                uint8_t name_idx = READ_BYTE();
                Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
                ObjString* method_name = AS_STRING(name_val);

                /* Top of stack: closure. Below it: class. */
                Value closure_val = peek(vm, 0);
                Value class_val = peek(vm, 1);

                if (!IS_CLOSURE(closure_val) || !IS_CLASS(class_val)) {
                    runtime_error(vm, "Ruh-roh! Bad method binding, pup!");
                    return INTERPRET_RUNTIME_ERROR;
                }

                ObjClass* klass = AS_CLASS(class_val);
                table_set(&klass->methods, method_name->chars, method_name->length,
                          AS_CLOSURE(closure_val));

                /* Pop the closure, leave the class on stack */
                pop(vm);
                break;
            }

            case OP_GET_PROPERTY: {
                uint8_t name_idx = READ_BYTE();
                Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
                ObjString* prop_name = AS_STRING(name_val);

                Value receiver = peek(vm, 0);
                if (!IS_INSTANCE(receiver)) {
                    runtime_error(vm, "Ruh-roh! Only breed instances have fields, pup!");
                    return INTERPRET_RUNTIME_ERROR;
                }

                ObjInstance* instance = AS_INSTANCE(receiver);
                Value* field_val = (Value*)table_get(&instance->fields,
                                                      prop_name->chars, prop_name->length);
                if (field_val != NULL) {
                    pop(vm); /* pop the instance */
                    if (!push(vm, *field_val)) return INTERPRET_RUNTIME_ERROR;
                    break;
                }

                runtime_error(vm, "Ruh-roh! '%s' instance has no field '%.*s', pup!",
                              instance->klass->name->chars,
                              prop_name->length, prop_name->chars);
                return INTERPRET_RUNTIME_ERROR;
            }

            case OP_SET_PROPERTY: {
                uint8_t name_idx = READ_BYTE();
                Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
                ObjString* prop_name = AS_STRING(name_val);

                /* Stack: [instance][value] with value on top */
                Value value = pop(vm);
                Value receiver = pop(vm);

                if (!IS_INSTANCE(receiver)) {
                    runtime_error(vm, "Ruh-roh! Only breed instances have fields, pup!");
                    return INTERPRET_RUNTIME_ERROR;
                }

                ObjInstance* instance = AS_INSTANCE(receiver);

                /* Free old heap Value* if overwriting an existing field */
                Value* old_val = (Value*)table_get(&instance->fields,
                                                    prop_name->chars, prop_name->length);
                if (old_val != NULL) {
                    FREE(old_val);
                }

                /* Allocate a Value on the heap to store in the table */
                Value* heap_val = ALLOC(Value, 1);
                *heap_val = value;
                table_set(&instance->fields, prop_name->chars, prop_name->length, heap_val);

                /* Push the value back as the assignment result */
                if (!push(vm, value)) return INTERPRET_RUNTIME_ERROR;
                break;
            }

            case OP_CLOSURE: {
                uint8_t fn_idx = READ_BYTE();
                Value fn_val = ARRAY_GET(frame->chunk->constants, Value, fn_idx);
                ObjFunction* fn = AS_FUNCTION(fn_val);
                ObjClosure* closure = new_closure(fn);
                if (!push(vm, OBJ_VAL(closure))) return INTERPRET_RUNTIME_ERROR;

                for (int i = 0; i < closure->upvalue_count; i++) {
                    uint8_t is_local = READ_BYTE();
                    uint8_t index = READ_BYTE();
                    if (is_local) {
                        closure->upvalues[i] = capture_upvalue(vm, frame->slots + index);
                    } else {
                        closure->upvalues[i] = frame->closure->upvalues[index];
                    }
                }
                break;
            }

            case OP_GET_UPVALUE: {
                uint8_t slot = READ_BYTE();
                if (!push(vm, *frame->closure->upvalues[slot]->location))
                    return INTERPRET_RUNTIME_ERROR;
                break;
            }

            case OP_SET_UPVALUE: {
                uint8_t slot = READ_BYTE();
                *frame->closure->upvalues[slot]->location = peek(vm, 0);
                break;
            }

            case OP_CLOSE_UPVALUE: {
                close_upvalues(vm, vm->stack_top - 1);
                pop(vm);
                break;
            }

            case OP_ARRAY_NEW: {
                uint8_t count = READ_BYTE();

                /* Determine element type from first element (or default to ELEM_INT for empty) */
                ElemTypeKind elem_type = ELEM_INT;
                if (count > 0) {
                    Value first = peek(vm, count - 1);
                    if (IS_INT(first)) elem_type = ELEM_INT;
                    else if (IS_FLOAT(first)) elem_type = ELEM_FLOAT;
                    else if (IS_BOOL(first)) elem_type = ELEM_BOOL;
                    else if (IS_STRING(first)) elem_type = ELEM_STR;
                }

                ObjArray* arr = new_array(elem_type);

                /* Pop elements in reverse order and add to array */
                /* Stack has: [elem0, elem1, ..., elemN-1] with elemN-1 on top */
                /* We need to add them in order: elem0 first */
                for (int i = count - 1; i >= 0; i--) {
                    Value val = peek(vm, i);
                    ARRAY_PUSH(arr->elements, Value, val);
                }
                /* Pop all elements from stack */
                vm->stack_top -= count;

                if (!push(vm, OBJ_VAL(arr))) return INTERPRET_RUNTIME_ERROR;
                break;
            }

            default: {
                runtime_error(vm, "Ruh-roh! Unknown opcode %d -- bad instruction, pup!", instruction);
                return INTERPRET_RUNTIME_ERROR;
            }
        }
    }

#undef READ_BYTE
#undef READ_SHORT
#undef READ_CONSTANT
}

/* --- Public API --- */

void vm_init(VM* vm) {
    memset(vm, 0, sizeof(VM));
    vm->stack_top = vm->stack;
    vm->frame_count = 0;
    table_init(&vm->globals);
    table_init(&vm->strings);
    vm->open_upvalues = NULL;
    vm->objects = NULL;
    vm->object_count = 0;
    vm->source = NULL;
    vm->file_path = NULL;
    vm->debug_mode = false;
    vm->peak_stack_depth = 0;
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

    table_free(&vm->globals);
    table_free(&vm->strings);

    vm->stack_top = vm->stack;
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
    table_set(&vm->globals, name_str->chars, name_str->length, native);
}
