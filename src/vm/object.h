#ifndef PEPPER_OBJECT_H
#define PEPPER_OBJECT_H

#include "vm/value.h"
#include "common/table.h"
#include <stdint.h>

/* Object types for the heap-allocated object system. */
typedef enum {
    OBJ_STRING,
    /* Future: OBJ_FUNCTION, OBJ_ARRAY, OBJ_BREED_INSTANCE */
} ObjType;

/* Base struct for all heap-allocated objects.
 * Must be the first field in any Obj subtype for the C struct casting trick. */
struct Obj {
    ObjType type;
    int ref_count;
    struct Obj* next;  /* Intrusive linked list for tracking all objects */
};

/* Heap-allocated immutable string with cached hash. */
typedef struct {
    Obj obj;           /* Base object (must be first field) */
    int length;        /* String length (excluding null terminator) */
    uint32_t hash;     /* Cached FNV-1a hash */
    char* chars;       /* Owned null-terminated character data */
} ObjString;

/* --- Type check macros --- */
#define OBJ_TYPE(value)    (AS_OBJ(value)->type)
#define IS_STRING(value)   (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_STRING)
#define AS_STRING(value)   ((ObjString*)AS_OBJ(value))
#define AS_CSTRING(value)  (((ObjString*)AS_OBJ(value))->chars)

/* Initialize the string intern table. Must be called before any string operations. */
void intern_table_init(void);

/* Free the string intern table and all interned strings. */
void intern_table_free(void);

/* Create a new ObjString by copying chars. Interns the string:
 * if an identical string already exists, returns the existing one
 * (with incremented ref count). */
ObjString* copy_string(const char* chars, int length);

/* Create a new ObjString taking ownership of already-allocated chars.
 * Interns the string. If a duplicate exists, frees the passed chars
 * and returns the existing string. */
ObjString* take_string(char* chars, int length);

/* Increment the reference count of an object. */
void obj_retain(Obj* obj);

/* Decrement the reference count. Frees the object if it reaches 0. */
void obj_release(Obj* obj);

/* Free an object based on its type. */
void obj_free(Obj* obj);

#endif /* PEPPER_OBJECT_H */
