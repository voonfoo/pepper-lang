#include "stdlib/stdlib.h"
#include "vm/object.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* IO module native functions - implemented in Task 2.
 * For now, register an empty module so register_all_stdlib() compiles. */

/* --- IO module native functions --- */

static Value native_read_file(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0])) {
        native_error("read_file", "expected a string path.");
        return OBJ_VAL(copy_string("", 0));
    }
    ObjString* path = AS_STRING(args[0]);
    FILE* f = fopen(path->chars, "rb");
    if (f == NULL) {
        native_error("read_file", "could not open file.");
        return OBJ_VAL(copy_string("", 0));
    }
    fseek(f, 0L, SEEK_END);
    long size = ftell(f);
    fseek(f, 0L, SEEK_SET);
    if (size < 0) {
        fclose(f);
        native_error("read_file", "could not determine file size.");
        return OBJ_VAL(copy_string("", 0));
    }
    char* buf = (char*)malloc((size_t)size + 1);
    if (buf == NULL) {
        fclose(f);
        native_error("read_file", "file too large to read into memory.");
        return OBJ_VAL(copy_string("", 0));
    }
    size_t n = fread(buf, 1, (size_t)size, f);
    buf[n] = '\0';
    fclose(f);
    return OBJ_VAL(take_string(buf, (int)n));
}

static Value native_write_file(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0]) || !IS_STRING(args[1])) {
        native_error("write_file", "expected (path: str, content: str).");
        return BOOL_VAL(false);
    }
    ObjString* path = AS_STRING(args[0]);
    ObjString* content = AS_STRING(args[1]);
    FILE* f = fopen(path->chars, "wb");
    if (f == NULL) {
        native_error("write_file", "could not open file for writing.");
        return BOOL_VAL(false);
    }
    fwrite(content->chars, 1, (size_t)content->length, f);
    fclose(f);
    return BOOL_VAL(true);
}

/* Build an err(msg) result[T] from a C-string message. */
static Value result_err_cstr(const char* msg) {
    return OBJ_VAL(new_result_err(copy_string(msg, (int)strlen(msg))));
}

/* read_file_result(path) -> result[str] : like read_file, but returns err(msg)
 * on failure instead of raising a runtime error. */
static Value native_read_file_result(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0])) {
        return result_err_cstr("read_file_result expects a string path.");
    }
    ObjString* path = AS_STRING(args[0]);
    FILE* f = fopen(path->chars, "rb");
    if (f == NULL) {
        return result_err_cstr("could not open file.");
    }
    fseek(f, 0L, SEEK_END);
    long size = ftell(f);
    fseek(f, 0L, SEEK_SET);
    if (size < 0) {
        fclose(f);
        return result_err_cstr("could not determine file size.");
    }
    char* buf = (char*)malloc((size_t)size + 1);
    if (buf == NULL) {
        fclose(f);
        return result_err_cstr("file too large to read into memory.");
    }
    size_t n = fread(buf, 1, (size_t)size, f);
    buf[n] = '\0';
    fclose(f);
    return OBJ_VAL(new_result_ok(OBJ_VAL(take_string(buf, (int)n))));
}

/* write_file_result(path, content) -> result[bool] : like write_file, but
 * returns err(msg) on failure instead of raising a runtime error. */
static Value native_write_file_result(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0]) || !IS_STRING(args[1])) {
        return result_err_cstr("write_file_result expects (path: str, content: str).");
    }
    ObjString* path = AS_STRING(args[0]);
    ObjString* content = AS_STRING(args[1]);
    FILE* f = fopen(path->chars, "wb");
    if (f == NULL) {
        return result_err_cstr("could not open file for writing.");
    }
    fwrite(content->chars, 1, (size_t)content->length, f);
    fclose(f);
    return OBJ_VAL(new_result_ok(BOOL_VAL(true)));
}

/* --- File handle table for open/read/write/close --- */

#define MAX_FILE_HANDLES 64

static FILE* file_handles[MAX_FILE_HANDLES];
static bool handles_initialized = false;

/* Close any still-open file handles at process exit so pending writes are
 * flushed and OS file descriptors are released (the handle table is static and
 * outlives individual REPL inputs). */
static void close_all_handles(void) {
    for (int i = 0; i < MAX_FILE_HANDLES; i++) {
        if (file_handles[i] != NULL) {
            fclose(file_handles[i]);
            file_handles[i] = NULL;
        }
    }
}

static void init_handles(void) {
    if (!handles_initialized) {
        for (int i = 0; i < MAX_FILE_HANDLES; i++) {
            file_handles[i] = NULL;
        }
        atexit(close_all_handles);
        handles_initialized = true;
    }
}

static int alloc_handle(FILE* f) {
    init_handles();
    for (int i = 0; i < MAX_FILE_HANDLES; i++) {
        if (file_handles[i] == NULL) {
            file_handles[i] = f;
            return i;
        }
    }
    return -1;
}

static Value native_file_open(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0]) || !IS_STRING(args[1])) {
        native_error("open", "expected (path: str, mode: str).");
        return INT_VAL(-1);
    }
    ObjString* path = AS_STRING(args[0]);
    ObjString* mode = AS_STRING(args[1]);
    FILE* f = fopen(path->chars, mode->chars);
    if (f == NULL) {
        native_error("open", "could not open file.");
        return INT_VAL(-1);
    }
    int handle = alloc_handle(f);
    if (handle < 0) {
        fclose(f);
        native_error("open", "too many open files.");
        return INT_VAL(-1);
    }
    return INT_VAL(handle);
}

static Value native_file_read(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_INT(args[0])) {
        native_error("read", "expected an integer file handle.");
        return OBJ_VAL(copy_string("", 0));
    }
    int handle = (int)AS_INT(args[0]);
    init_handles();
    if (handle < 0 || handle >= MAX_FILE_HANDLES || file_handles[handle] == NULL) {
        native_error("read", "invalid file handle.");
        return OBJ_VAL(copy_string("", 0));
    }
    FILE* f = file_handles[handle];
    /* Read entire file from current position */
    long start = ftell(f);
    fseek(f, 0L, SEEK_END);
    long end = ftell(f);
    long size = end - start;
    fseek(f, start, SEEK_SET);
    if (size <= 0) return OBJ_VAL(copy_string("", 0));
    char* buf = (char*)malloc((size_t)size + 1);
    if (buf == NULL) {
        native_error("read", "file too large to read into memory.");
        return OBJ_VAL(copy_string("", 0));
    }
    size_t n = fread(buf, 1, (size_t)size, f);
    buf[n] = '\0';
    return OBJ_VAL(take_string(buf, (int)n));
}

static Value native_file_write(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_INT(args[0]) || !IS_STRING(args[1])) {
        native_error("write", "expected (handle: int, content: str).");
        return BOOL_VAL(false);
    }
    int handle = (int)AS_INT(args[0]);
    init_handles();
    /* Handle 1 is stdout unless a file actually occupies that slot. */
    if (handle == 1 && file_handles[1] == NULL) {
        ObjString* content = AS_STRING(args[1]);
        fwrite(content->chars, 1, (size_t)content->length, stdout);
        fflush(stdout);
        return BOOL_VAL(true);
    }
    if (handle < 0 || handle >= MAX_FILE_HANDLES || file_handles[handle] == NULL) {
        native_error("write", "invalid file handle.");
        return BOOL_VAL(false);
    }
    ObjString* content = AS_STRING(args[1]);
    fwrite(content->chars, 1, (size_t)content->length, file_handles[handle]);
    return BOOL_VAL(true);
}

static Value native_file_close(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_INT(args[0])) {
        native_error("close", "expected an integer file handle.");
        return BOOL_VAL(false);
    }
    int handle = (int)AS_INT(args[0]);
    init_handles();
    if (handle < 0 || handle >= MAX_FILE_HANDLES || file_handles[handle] == NULL) {
        native_error("close", "invalid file handle.");
        return BOOL_VAL(false);
    }
    fclose(file_handles[handle]);
    file_handles[handle] = NULL;
    return BOOL_VAL(true);
}

static Value native_file_read_line(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_INT(args[0])) {
        native_error("read_line", "expected an integer file handle.");
        return OBJ_VAL(copy_string("", 0));
    }
    int handle = (int)AS_INT(args[0]);
    init_handles();
    if (handle < 0 || handle >= MAX_FILE_HANDLES || file_handles[handle] == NULL) {
        native_error("read_line", "invalid file handle.");
        return OBJ_VAL(copy_string("", 0));
    }
    char buffer[4096];
    if (fgets(buffer, (int)sizeof(buffer), file_handles[handle]) == NULL) {
        return OBJ_VAL(copy_string("", 0));
    }
    /* Strip trailing newline */
    int len = (int)strlen(buffer);
    while (len > 0 && (buffer[len - 1] == '\n' || buffer[len - 1] == '\r')) {
        len--;
    }
    return OBJ_VAL(copy_string(buffer, len));
}

/* file_readable(path) -> bool : true when the path names an openable file.
 * Existence probe for module loaders (no error spam on miss). */
static Value native_file_readable(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_STRING(args[0])) {
        native_error("file_readable", "expected a string path.");
        return BOOL_VAL(false);
    }
    FILE* f = fopen(AS_STRING(args[0])->chars, "rb");
    if (f == NULL) {
        return BOOL_VAL(false);
    }
    fclose(f);
    return BOOL_VAL(true);
}

/* --- IO module entries --- */

static NativeEntry io_entries[] = {
    { "read_file",  native_read_file,      1, false, {0} },
    { "write_file", native_write_file,      2, false, {0} },
    { "open",       native_file_open,       2, false, {0} },
    { "read",       native_file_read,       1, false, {0} },
    { "write",      native_file_write,      2, false, {0} },
    { "close",      native_file_close,      1, false, {0} },
    { "read_line",  native_file_read_line,  1, false, {0} },
    { "read_file_result",  native_read_file_result,  1, false, {0} },
    { "write_file_result", native_write_file_result, 2, false, {0} },
    { "file_readable",     native_file_readable,     1, false, {0} },
};

void register_io_module(void) {
    NativeModule mod;
    mod.module_name = "io";
    mod.entries = io_entries;
    mod.entry_count = (int)(sizeof(io_entries) / sizeof(io_entries[0]));
    stdlib_register_module(mod);
}
