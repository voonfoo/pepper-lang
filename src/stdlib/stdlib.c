#include "stdlib/stdlib.h"
#include "vm/object.h"
#include <stdio.h>
#include <string.h>

/* --- Module registry --- */

#define MAX_STDLIB_MODULES 8

static NativeModule stdlib_modules[MAX_STDLIB_MODULES];
static int stdlib_module_count = 0;

/* Register a module in the registry. Called by register_*_module functions.
 * Public so that individual module files (math_mod.c, etc.) can call it. */
void stdlib_register_module(NativeModule module) {
    if (stdlib_module_count < MAX_STDLIB_MODULES) {
        stdlib_modules[stdlib_module_count++] = module;
    }
}

const NativeModule* get_stdlib_module(const char* name) {
    for (int i = 0; i < stdlib_module_count; i++) {
        if (strcmp(stdlib_modules[i].module_name, name) == 0) {
            return &stdlib_modules[i];
        }
    }
    return NULL;
}

bool is_stdlib_module_name(const char* name) {
    return get_stdlib_module(name) != NULL;
}

void register_all_stdlib(void) {
    /* Reset in case called multiple times (e.g., in tests) */
    stdlib_module_count = 0;
    register_math_module();
    register_str_module();
    register_io_module();
    register_os_module();
}

/* --- Native function: input(prompt) ---
 * Prints prompt to stdout, reads one line from stdin, returns str.
 * On EOF returns empty string. */
static Value native_input(VM* vm, int arg_count, Value* args) {
    (void)vm;
    (void)arg_count;

    /* Defensive: validate that the argument is a string. */
    if (!IS_STRING(args[0])) {
        /* Checker should prevent this; return empty string as fallback. */
        return OBJ_VAL(copy_string("", 0));
    }

    ObjString* prompt = AS_STRING(args[0]);

    /* Print prompt (no trailing newline). */
    printf("%s", prompt->chars);
    fflush(stdout);

    /* Read one line from stdin. */
    char buffer[4096];
    if (fgets(buffer, (int)sizeof(buffer), stdin) == NULL) {
        /* EOF or error: return empty string. */
        return OBJ_VAL(copy_string("", 0));
    }

    /* Strip trailing \n and \r. */
    int len = (int)strlen(buffer);
    while (len > 0 && (buffer[len - 1] == '\n' || buffer[len - 1] == '\r')) {
        len--;
    }

    return OBJ_VAL(copy_string(buffer, len));
}

/* Create a breed instance with NO fields set (empty field table).
 * Used by self-hosted code to build placeholder instances of recursive
 * breeds, whose constructors otherwise cannot terminate. */
static Value native_new_blank_breed(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_CLASS(args[0])) {
        native_error("new_blank_breed", "expected a breed class.");
        return args[0];
    }
    return OBJ_VAL(new_instance(AS_CLASS(args[0])));
}

void register_builtin_natives(VM* vm) {
    define_native(vm, "input", native_input, 1);
    define_native(vm, "new_blank_breed", native_new_blank_breed, 1);
}
