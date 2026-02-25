#include "vm/vm.h"
#include "compiler/opcode.h"
#include "common/memory.h"
#include "common/strings.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdint.h>
#include <inttypes.h>

/* --- Stack operations --- */

/* Forward declaration for runtime_error (needed by push). */
static void runtime_error(VM* vm, const char* format, ...);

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

                if (!IS_FUNCTION(callee)) {
                    runtime_error(vm, "Ruh-roh! Can only call functions, pup!");
                    return INTERPRET_RUNTIME_ERROR;
                }

                ObjFunction* fn = AS_FUNCTION(callee);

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

    /* Set up the initial call frame (script-level) */
    CallFrame* frame = &vm->frames[0];
    frame->chunk = &function->chunk;
    frame->ip = function->chunk.code;
    frame->slots = vm->stack;
    frame->fn_name = "script";
    frame->source = source;
    frame->file_path = file_path;
    vm->frame_count = 1;

    return run(vm);
}
