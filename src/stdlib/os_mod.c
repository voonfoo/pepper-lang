#include "stdlib/stdlib.h"
#include "vm/object.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if defined(_WIN32) && !defined(_UCRT)
#include <windows.h>
#endif

/* --- OS module native functions --- */

/* Command-line arguments, set by main() before execution. */
static int g_argc = 0;
static char** g_argv = NULL;

void os_set_args(int argc, char** argv) {
    g_argc = argc;
    g_argv = argv;
}

/* args() -> [str] : the command-line arguments the program was started with. */
static Value native_args(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count; (void)args;
    ObjArray* arr = new_array(ELEM_STR);
    for (int i = 0; i < g_argc; i++) {
        ObjString* s = copy_string(g_argv[i], (int)strlen(g_argv[i]));
        ARRAY_PUSH(arr->elements, Value, OBJ_VAL(s));
    }
    return OBJ_VAL(arr);
}

/* getenv(name) -> str : value of an environment variable, or "" if unset. */
static Value native_os_getenv(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0])) {
        native_error("getenv", "expected a string name.");
        return OBJ_VAL(copy_string("", 0));
    }
    const char* val = getenv(AS_STRING(args[0])->chars);
    if (val == NULL) return OBJ_VAL(copy_string("", 0));
    return OBJ_VAL(copy_string(val, (int)strlen(val)));
}

/* exit(code) -> void : terminate the process with the given status code. */
static Value native_os_exit(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    int code = 0;
    if (IS_INT(args[0])) code = (int)AS_INT(args[0]);
    exit(code);
    /* exit() does not return (no statement here, to avoid MSVC C4702). */
}

/* clock() -> float : wall-clock time in seconds (with sub-second fraction),
 * suitable for timing/benchmarking by differencing two readings. */
static Value native_clock(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count; (void)args;
#if defined(_WIN32) && !defined(_UCRT)
    /* MSVCRT-based MinGW headers do not declare timespec_get. */
    FILETIME ft;
    ULARGE_INTEGER u;
    GetSystemTimeAsFileTime(&ft);
    u.LowPart = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    /* 100 ns ticks since 1601-01-01 -> seconds since Unix epoch. */
    return FLOAT_VAL((double)(u.QuadPart - 116444736000000000ULL) / 10000000.0);
#else
    struct timespec ts;
    if (timespec_get(&ts, TIME_UTC) == 0) {
        return FLOAT_VAL(0.0);
    }
    return FLOAT_VAL((double)ts.tv_sec + (double)ts.tv_nsec / 1e9);
#endif
}

/* --- OS module entries --- */

static NativeEntry os_entries[] = {
    { "args",   native_args,       0, false, {0} },
    { "getenv", native_os_getenv,  1, false, {0} },
    { "exit",   native_os_exit,    1, false, {0} },
    { "clock",  native_clock,      0, false, {0} },
};

void register_os_module(void) {
    NativeModule mod;
    mod.module_name = "os";
    mod.entries = os_entries;
    mod.entry_count = (int)(sizeof(os_entries) / sizeof(os_entries[0]));
    stdlib_register_module(mod);
}
