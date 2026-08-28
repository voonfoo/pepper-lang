#ifndef PEPPER_VM_H
#define PEPPER_VM_H

#include "compiler/chunk.h"
#include "vm/value.h"
#include "vm/object.h"
#include "common/table.h"
#include <stdint.h>
#include <stdbool.h>

/* Frame/stack limits. FRAMES_MAX must comfortably exceed the recursion depth
 * of a self-hosted recursive-descent parser running on this VM (each Pepper
 * call consumes one frame); 2048 handles ~1000-deep expression nesting with
 * headroom. STACK_MAX scales with it (16 bytes per Value slot = 8 MB). */
#define FRAMES_MAX 2048
#define STACK_MAX 262144

/* Global variable entry stored in vm->globals table.
 * Both native functions and user-defined globals use this wrapper
 * so OP_GET_GLOBAL has a single uniform code path. */
typedef struct {
    Value value;       /* The stored value */
    bool is_mutable;   /* true = mut (assignable), false = let (immutable) */
} GlobalEntry;

/* A single call frame in the VM's call stack. */
typedef struct {
    ObjClosure* closure;    /* The closure being executed */
    Chunk* chunk;           /* The chunk being executed (= closure->function->chunk) */
    uint8_t* ip;            /* Instruction pointer (next byte to execute) */
    Value* slots;           /* Pointer into VM's value stack for this frame's locals */
    const char* fn_name;    /* Function name (for stack traces) */
    const char* source;     /* Source code text (for error reporting) */
    const char* file_path;  /* Source file path (for error reporting) */
} CallFrame;

/* The Pepper Virtual Machine.
 * Note: struct tag 'VM' matches the forward declaration in object.h. */
/* Maximum depth of module loading stack (circular import detection). */
#define MAX_LOADING_DEPTH 64

typedef struct VM {
    CallFrame* frames;
    int frame_count;
    Value* stack;
    Value* stack_top;
    Table globals;
    Table strings;
    ObjUpvalue* open_upvalues;  /* Linked list of open upvalues (pointing to stack) */
    Obj* objects;
    int object_count;
    const char* source;
    const char* file_path;
    bool debug_mode;        /* When true, print debug diagnostics to stderr */
    int peak_stack_depth;   /* High-water mark for stack depth */

    /* Module system */
    Table loaded_modules;           /* resolved_path -> module globals (Table*) */
    const char* loading_stack[MAX_LOADING_DEPTH]; /* Paths being loaded (circular detection) */
    int loading_stack_count;

    /* Cached interned method name strings for fast pointer-equality dispatch */
    ObjString* str_length;
    ObjString* str_push;
    ObjString* str_pop;
    ObjString* str_join;
    ObjString* str_elements;
    ObjString* str_has;
    ObjString* str_get;
    ObjString* str_remove;
    ObjString* str_find;
    ObjString* str_keys;
    ObjString* str_values;
    ObjString* str_add;
    ObjString* str_contains;
    ObjString* str_slice;
    ObjString* str_split;
    ObjString* str_merge;
    ObjString* str_union;
    ObjString* str_intersect;
    ObjString* str_diff;
    ObjString* str_rows;
    ObjString* str_cols;
    ObjString* str_transpose;
    ObjString* str_dot;
    ObjString* str_trace;
    ObjString* str_determinant;
    ObjString* str_set_method;  /* "set" for matrix.set() — avoids shadowing set type */

    /* REPL support: last script return value (set on OP_RETURN from top-level) */
    Value last_result;
    bool has_last_result;
} VM;

/* Result of interpreting bytecode. */
typedef enum {
    INTERPRET_OK,
    INTERPRET_COMPILE_ERROR,
    INTERPRET_RUNTIME_ERROR,
} InterpretResult;

/* Initialize the VM (zero/initialize all fields, init tables). */
void vm_init(VM* vm);

/* Free the VM (free all tracked objects, free tables). */
void vm_free(VM* vm);

/* Set up the initial CallFrame from an ObjFunction and run.
 * source and file_path are used for runtime error reporting. */
InterpretResult vm_interpret(VM* vm, ObjFunction* function, const char* source, const char* file_path);

/* Register a native C function in the VM's globals table.
 * Creates an ObjNative and stores it under the given name. */
void define_native(VM* vm, const char* name, NativeFn function, int arity);

#endif /* PEPPER_VM_H */
