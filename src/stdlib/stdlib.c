#include "stdlib/stdlib.h"
#include "vm/object.h"
#include <stdio.h>
#include <string.h>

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

void register_builtin_natives(VM* vm) {
    define_native(vm, "input", native_input, 1);
}
