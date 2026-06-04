#ifndef PEPPER_STDLIB_H
#define PEPPER_STDLIB_H

#include "vm/vm.h"
#include "vm/value.h"
#include <stdbool.h>
#include <stdio.h>

/* --- Native module registry types --- */

/* A single entry in a stdlib module: either a function or a constant. */
typedef struct {
    const char* name;       /* Entry name (e.g., "abs", "PI") */
    NativeFn function;      /* C function pointer (NULL for constants) */
    int arity;              /* Expected argument count (ignored for constants) */
    bool is_constant;       /* true if this entry is a constant value, not a function */
    Value constant_value;   /* The constant value (only used if is_constant is true) */
} NativeEntry;

/* A standard library module containing a set of entries. */
typedef struct {
    const char* module_name;  /* Module name (e.g., "math", "str", "io") */
    NativeEntry* entries;     /* Array of entries in this module */
    int entry_count;          /* Number of entries */
} NativeModule;

/* --- Registry API --- */

/* Get a stdlib module by name. Returns NULL if not a stdlib module. */
const NativeModule* get_stdlib_module(const char* name);

/* Check if a name refers to a standard library module. */
bool is_stdlib_module_name(const char* name);

/* Register all standard library modules. Call once before execution. */
void register_all_stdlib(void);

/* --- Internal registration helper (used by module files) --- */
void stdlib_register_module(NativeModule module);

/* --- Individual module registration (called by register_all_stdlib) --- */
void register_math_module(void);
void register_str_module(void);
void register_io_module(void);
void register_os_module(void);

/* Set the command-line arguments returned by os.args(). Called from main(). */
void os_set_args(int argc, char** argv);

/* --- Native error helper (shared by all stdlib modules) --- */

/* Print a runtime error from a native function. */
static inline void native_error(const char* func_name, const char* msg) {
    fprintf(stderr, "runtime error: Ruh-roh! %s() says: %s\n", func_name, msg);
}

/* --- Built-in native functions (non-module, e.g., input()) --- */

/* Register all built-in native functions (input, etc.) in VM globals. */
void register_builtin_natives(VM* vm);

#endif /* PEPPER_STDLIB_H */
