#ifndef PEPPER_OBJECT_H
#define PEPPER_OBJECT_H

#include "vm/value.h"
#include "common/table.h"
#include "common/array.h"
#include "common/value_table.h"
#include "compiler/chunk.h"
#include <stdint.h>

/* Forward declaration for VM (needed by NativeFn typedef; vm.h includes object.h). */
typedef struct VM VM;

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
    OBJ_CLOSURE,
    OBJ_UPVALUE,
    OBJ_ARRAY,
    OBJ_DICT,
    OBJ_SET,
    OBJ_TUPLE,
    OBJ_MATRIX,
    OBJ_CLASS,
    OBJ_INSTANCE,
    OBJ_NATIVE,
    OBJ_RESULT,
    OBJ_MAYBE,
    OBJ_BYTES,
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
    int codepoint_count; /* Cached UTF-8 length; -1 until first requested */
    uint32_t hash;     /* Cached FNV-1a hash */
    char* chars;       /* Owned null-terminated character data */
} ObjString;

/* Heap-allocated function object with its own bytecode chunk. */
typedef struct {
    Obj obj;           /* Base object (must be first field) */
    int arity;         /* Number of parameters */
    int upvalue_count; /* Number of upvalues this function captures */
    Chunk chunk;       /* Function's bytecode */
    ObjString* name;   /* Function name (NULL for top-level script) */
} ObjFunction;

/* Heap-allocated upvalue: captures a variable from an enclosing scope.
 * "Open" upvalues point to a stack slot; "closed" upvalues store the
 * value on the heap after the enclosing scope exits. */
typedef struct ObjUpvalue ObjUpvalue;
struct ObjUpvalue {
    Obj obj;
    Value* location;         /* Points to stack slot (open) or &closed (closed) */
    Value closed;            /* Heap-stored value after closing */
    struct ObjUpvalue* next; /* Linked list for VM's open upvalues */
};

/* Heap-allocated closure: wraps an ObjFunction with captured upvalues.
 * ALL user-defined functions are ObjClosure (even with 0 upvalues). */
typedef struct {
    Obj obj;
    ObjFunction* function;
    ObjUpvalue** upvalues;   /* Array of upvalue pointers */
    int upvalue_count;
} ObjClosure;

/* Heap-allocated dynamic array object. */
typedef struct {
    Obj obj;                /* Base object (must be first field) */
    ElemTypeKind element_type; /* Type of elements stored */
    DynArray elements;      /* DynArray of Value */
} ObjArray;

/* Heap-allocated dictionary object (key-value hash map). */
typedef struct {
    Obj obj;                   /* Base object (must be first field) */
    ElemTypeKind key_type;     /* Runtime type tag for keys */
    ElemTypeKind value_type;   /* Runtime type tag for values */
    ValueTable table;          /* Backing hash table */
} ObjDict;

/* Heap-allocated set object (unique value collection). */
typedef struct {
    Obj obj;                   /* Base object (must be first field) */
    ElemTypeKind element_type; /* Runtime type tag for elements */
    ValueTable table;          /* Backing hash table (values are sentinels) */
} ObjSet;

/* Heap-allocated immutable tuple object. */
typedef struct {
    Obj obj;            /* Base object (must be first field) */
    int count;          /* Number of elements (fixed at creation) */
    Value* elements;    /* Heap-allocated array of Values (fixed size, NOT DynArray) */
} ObjTuple;

/* Heap-allocated 2D matrix of float values in flat row-major layout. */
typedef struct {
    Obj obj;            /* Base object (must be first field) */
    int rows;           /* Number of rows */
    int cols;           /* Number of columns */
    double* data;       /* Flat row-major data: data[row * cols + col] */
} ObjMatrix;

/* Heap-allocated fixed-length mutable byte buffer (self-hosting support:
 * bytecode emission and binary serialization). Bytes hold raw uint8_t data,
 * NOT Values -- no reference management inside. */
typedef struct {
    Obj obj;            /* Base object (must be first field) */
    int length;         /* Number of bytes */
    uint8_t* data;      /* Owned byte data */
} ObjBytes;

/* Heap-allocated breed class (struct definition). */
typedef struct ObjClass {
    Obj obj;                /* Base object (must be first field) */
    ObjString* name;        /* Breed name */
    Table methods;          /* Method name -> ObjClosure* */
    ObjString** field_names; /* Ordered array of field name strings */
    int field_count;
    struct ObjClass* superclass;  /* NULL if no parent breed */
} ObjClass;

/* Heap-allocated breed instance. */
typedef struct {
    Obj obj;                /* Base object (must be first field) */
    ObjClass* klass;        /* Pointer to the breed definition */
    ValueTable fields;      /* Field-name ObjString -> Value */
} ObjInstance;

/* Native function signature: receives VM pointer, argument count, and pointer
 * to the first argument on the stack. Returns a Value. */
typedef Value (*NativeFn)(VM* vm, int arg_count, Value* args);

/* Heap-allocated native function object (C function callable from Pepper). */
typedef struct {
    Obj obj;                /* Base object (must be first field) */
    NativeFn function;      /* Pointer to the C function */
    int arity;              /* Expected argument count */
    const char* name;       /* Function name (points to static string, NOT owned) */
} ObjNative;

/* Heap-allocated tagged variant, shared by result[T] (OBJ_RESULT) and
 * maybe[T] (OBJ_MAYBE). The `flag` is the discriminant: for OBJ_RESULT it is
 * is_ok (true => ok payload, false => err error string); for OBJ_MAYBE it is
 * has_value (true => something payload, false => nothing). `payload` holds the
 * success/present value, or the error ObjString* (result, flag=false), or an
 * unused sentinel (maybe, flag=false). */
typedef struct {
    Obj   obj;       /* Base object (must be first field) */
    bool  flag;      /* is_ok (result) / has_value (maybe) */
    Value payload;   /* success/present value, or error string */
} ObjVariant;

/* --- Type check macros --- */
#define OBJ_TYPE(value)      (AS_OBJ(value)->type)
#define IS_STRING(value)     (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_STRING)
#define AS_STRING(value)     ((ObjString*)AS_OBJ(value))
#define AS_CSTRING(value)    (((ObjString*)AS_OBJ(value))->chars)
#define IS_FUNCTION(value)   (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_FUNCTION)
#define AS_FUNCTION(value)   ((ObjFunction*)AS_OBJ(value))
#define IS_CLOSURE(value)    (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_CLOSURE)
#define AS_CLOSURE(value)    ((ObjClosure*)AS_OBJ(value))
#define IS_UPVALUE(value)    (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_UPVALUE)
#define AS_UPVALUE(value)    ((ObjUpvalue*)AS_OBJ(value))
#define IS_ARRAY(value)      (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_ARRAY)
#define AS_ARRAY(value)      ((ObjArray*)AS_OBJ(value))
#define IS_DICT(value)       (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_DICT)
#define AS_DICT(value)       ((ObjDict*)AS_OBJ(value))
#define IS_SET(value)        (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_SET)
#define AS_SET(value)        ((ObjSet*)AS_OBJ(value))
#define IS_TUPLE(value)      (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_TUPLE)
#define AS_TUPLE(value)      ((ObjTuple*)AS_OBJ(value))
#define IS_MATRIX(value)     (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_MATRIX)
#define AS_MATRIX(value)     ((ObjMatrix*)AS_OBJ(value))
#define IS_BYTES(value)      (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_BYTES)
#define AS_BYTES(value)      ((ObjBytes*)AS_OBJ(value))
#define IS_CLASS(value)      (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_CLASS)
#define AS_CLASS(value)      ((ObjClass*)AS_OBJ(value))
#define IS_INSTANCE(value)   (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_INSTANCE)
#define AS_INSTANCE(value)   ((ObjInstance*)AS_OBJ(value))
#define IS_NATIVE(value)     (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_NATIVE)
#define AS_NATIVE(value)     ((ObjNative*)AS_OBJ(value))
#define IS_RESULT(value)     (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_RESULT)
#define IS_MAYBE(value)      (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_MAYBE)
#define IS_VARIANT(value)    (IS_OBJ(value) && (OBJ_TYPE(value) == OBJ_RESULT || OBJ_TYPE(value) == OBJ_MAYBE))
#define AS_VARIANT(value)    ((ObjVariant*)AS_OBJ(value))
#define AS_RESULT(value)     ((ObjVariant*)AS_OBJ(value))
#define AS_MAYBE(value)      ((ObjVariant*)AS_OBJ(value))
#define OBJ_RESULT_OK(value) (AS_VARIANT(value)->flag)
#define OBJ_MAYBE_HAS(value) (AS_VARIANT(value)->flag)

/* Allocate a new ObjFunction. Initializes chunk, sets arity=0, upvalue_count=0, name=NULL. */
ObjFunction* new_function(void);

/* Allocate a new ObjClosure wrapping the given function.
 * Mallocs the upvalue pointer array (size = function->upvalue_count).
 * Registered in the object linked list. */
ObjClosure* new_closure(ObjFunction* function);

/* Allocate a new ObjUpvalue pointing to the given stack slot.
 * Sets location=slot, closed=FALSE_VAL, next=NULL.
 * Registered in the object linked list. */
ObjUpvalue* new_upvalue(Value* slot);

/* Allocate a new ObjArray. Initializes empty DynArray, sets element_type.
 * Registered in the object linked list. */
ObjArray* new_array(ElemTypeKind elem_type);

/* Allocate a new ObjDict. Initializes empty ValueTable, sets key/value types.
 * Registered in the object linked list. */
ObjDict* new_dict(ElemTypeKind key_type, ElemTypeKind val_type);

/* Allocate a new ObjSet. Initializes empty ValueTable, sets element type.
 * Registered in the object linked list. */
ObjSet* new_set(ElemTypeKind elem_type);

/* Allocate a new ObjTuple. Copies elements into a new allocation, retains each.
 * Registered in the object linked list. */
ObjTuple* new_tuple(Value* elements, int count);

/* Allocate a new ObjMatrix with given dimensions, filled with fill_value.
 * Data is flat double* (row-major). No ref-counted Values inside.
 * Registered in the object linked list. */
ObjMatrix* new_matrix(int rows, int cols, double fill_value);

/* Allocate a new ObjBytes of `length` zero-filled bytes. Registered. */
ObjBytes* new_bytes_zero(int length);

/* Allocate a new ObjBytes taking ownership of `data` (malloc'd by caller,
 * exactly `length` bytes). Registered in the object linked list. */
ObjBytes* new_bytes_from_data(uint8_t* data, int length);

/* Allocate a new ObjClass with the given name.
 * Initializes methods table, sets field_names=NULL, field_count=0.
 * Registered in the object linked list. */
ObjClass* new_class(ObjString* name);

/* Allocate a new ObjInstance for the given class.
 * Initializes fields table. Registered in the object linked list. */
ObjInstance* new_instance(ObjClass* klass);

/* Allocate a new ObjNative wrapping a C function.
 * The name string is NOT owned (must be a static/persistent string).
 * Registered in the object linked list. */
ObjNative* new_native(NativeFn function, int arity, const char* name);

/* --- result[T] / maybe[T] variant constructors --- */

/* ok(v): a successful result[T]. Retains v. Registered in the object list. */
ObjVariant* new_result_ok(Value v);

/* err(msg): a failed result[T]. Takes ownership of the caller's reference to
 * msg (copy_string/take_string already set ref_count = 1, so no extra retain).
 * Registered in the object list. */
ObjVariant* new_result_err(ObjString* msg);

/* something(v): a present maybe[T]. Retains v. Registered in the object list. */
ObjVariant* new_maybe_something(Value v);

/* nothing: an absent maybe[T]. Payload is an unused sentinel.
 * Registered in the object list. */
ObjVariant* new_maybe_nothing(void);

/* --- UTF-8 codepoint helpers --- */

/* Decode one UTF-8 codepoint from s (up to len bytes).
 * Stores the decoded codepoint in *codepoint. Returns bytes consumed (1-4). */
int utf8_decode(const char* s, int len, uint32_t* codepoint);

/* Count the number of UTF-8 codepoints in s (byte_len bytes). */
int utf8_codepoint_count(const char* s, int byte_len);

/* Return an immutable string's cached UTF-8 codepoint count. */
int string_codepoint_count(ObjString* string);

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

/* Retain a Value if it wraps a heap object. No-op for primitives. */
static inline void value_retain(Value v) {
    if (IS_OBJ(v)) obj_retain(AS_OBJ(v));
}

/* Release a Value if it wraps a heap object. No-op for primitives. */
static inline void value_release(Value v) {
    if (IS_OBJ(v)) obj_release(AS_OBJ(v));
}

#endif /* PEPPER_OBJECT_H */
