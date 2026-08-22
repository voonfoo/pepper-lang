#ifndef PEPPER_VALUE_H
#define PEPPER_VALUE_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "common/strings.h"

/* Forward declaration -- full definition in object.h */
typedef struct Obj Obj;

/* Value types for the tagged union. */
typedef enum {
    VAL_BOOL,
    VAL_INT,
    VAL_FLOAT,
    VAL_OBJ,
} ValueType;

/* Tagged-union value representation.
 * Primitives (bool, int, float) live directly in the union.
 * Heap objects (strings, functions, etc.) are referenced via Obj pointer. */
typedef struct {
    ValueType type;
    union {
        bool boolean;
        int64_t integer;
        double floating;
        Obj* obj;
    } as;
} Value;

/* --- Constructor macros --- */
#define BOOL_VAL(value)  ((Value){VAL_BOOL,  {.boolean = (value)}})
#define INT_VAL(value)   ((Value){VAL_INT,   {.integer = (value)}})
#define FLOAT_VAL(value) ((Value){VAL_FLOAT, {.floating = (value)}})
#define OBJ_VAL(object)  ((Value){VAL_OBJ,   {.obj = (Obj*)(object)}})

/* --- Type check macros --- */
#define IS_BOOL(value)   ((value).type == VAL_BOOL)
#define IS_INT(value)    ((value).type == VAL_INT)
#define IS_FLOAT(value)  ((value).type == VAL_FLOAT)
#define IS_OBJ(value)    ((value).type == VAL_OBJ)

/* --- Accessor macros --- */
#define AS_BOOL(value)   ((value).as.boolean)
#define AS_INT(value)    ((value).as.integer)
#define AS_FLOAT(value)  ((value).as.floating)
#define AS_OBJ(value)    ((value).as.obj)

/* Print a human-readable representation of a value to the given stream.
 * int prints as integer, float as decimal, bool as "true"/"false",
 * string as its content. */
void value_print(Value value, FILE* stream);

/* Structural equality: same type required.
 * String equality compares by content (or pointer if interned). */
bool values_equal(Value a, Value b);

/* Convert any value to its string representation.
 * Appends to the given StringBuffer. */
void value_to_string(Value value, StringBuffer* buf);

/* Hash a Value for use as a dict/set key. Returns a uint32_t hash.
 * Only valid for hashable types (int, float, str, bool). */
uint32_t value_hash(Value value);

/* Check if a Value is hashable (can be used as a dict/set key). */
bool value_is_hashable(Value value);

#endif /* PEPPER_VALUE_H */
