#ifndef PEPPER_OBJECT_H
#define PEPPER_OBJECT_H

#include "vm/value.h"
#include "common/table.h"
#include "common/array.h"
#include "compiler/chunk.h"
#include <stdint.h>

/* Element type tag for arrays at the runtime level.
 * Mirrors PepperTypeKind but defined here to avoid circular dependencies. */
typedef enum {
    ELEM_INT,
    ELEM_FLOAT,
    ELEM_BOOL,
    ELEM_STR,
} ElemTypeKind;

/* Object types for the heap-allocated object system. */
typedef enum {
    OBJ_STRING,
    OBJ_FUNCTION,
    OBJ_ARRAY,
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

/* Heap-allocated function object with its own bytecode chunk. */
typedef struct {
    Obj obj;           /* Base object (must be first field) */
    int arity;         /* Number of parameters */
    Chunk chunk;       /* Function's bytecode */
    ObjString* name;   /* Function name (NULL for top-level script) */
} ObjFunction;

/* Heap-allocated dynamic array object. */
typedef struct {
    Obj obj;                /* Base object (must be first field) */
    ElemTypeKind element_type; /* Type of elements stored */
    DynArray elements;      /* DynArray of Value */
} ObjArray;

/* --- Type check macros --- */
#define OBJ_TYPE(value)      (AS_OBJ(value)->type)
#define IS_STRING(value)     (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_STRING)
#define AS_STRING(value)     ((ObjString*)AS_OBJ(value))
#define AS_CSTRING(value)    (((ObjString*)AS_OBJ(value))->chars)
#define IS_FUNCTION(value)   (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_FUNCTION)
#define AS_FUNCTION(value)   ((ObjFunction*)AS_OBJ(value))
#define IS_ARRAY(value)      (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_ARRAY)
#define AS_ARRAY(value)      ((ObjArray*)AS_OBJ(value))

/* Allocate a new ObjFunction. Initializes chunk, sets arity=0, name=NULL. */
ObjFunction* new_function(void);

/* Allocate a new ObjArray. Initializes empty DynArray, sets element_type.
 * Registered in the object linked list. */
ObjArray* new_array(ElemTypeKind elem_type);

/* --- UTF-8 codepoint helpers --- */

/* Decode one UTF-8 codepoint from s (up to len bytes).
 * Stores the decoded codepoint in *codepoint. Returns bytes consumed (1-4). */
int utf8_decode(const char* s, int len, uint32_t* codepoint);

/* Count the number of UTF-8 codepoints in s (byte_len bytes). */
int utf8_codepoint_count(const char* s, int byte_len);

/* Find the byte offset of the nth codepoint (0-based) in s. */
int utf8_offset_of(const char* s, int byte_len, int codepoint_index);

/* Extract a single codepoint at the given index as a new ObjString. */
ObjString* utf8_codepoint_at(const char* s, int byte_len, int codepoint_index);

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
