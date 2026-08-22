#ifndef PEPPER_ARRAY_H
#define PEPPER_ARRAY_H

#include <stddef.h>

/* Generic dynamic array.
 * Uses void* data with element size for type-agnostic storage.
 * Use the typed macros (ARRAY_*) for safe access. */
typedef struct {
    void* data;
    int count;
    int capacity;
    int elem_size;
} DynArray;

/* Initialize a dynamic array for elements of the given size. */
void dynarray_init(DynArray* arr, int elem_size);

/* Push an element (copied from src) onto the end of the array.
 * Grows the array if needed. Returns 0 on success, -1 on allocation failure. */
int dynarray_push(DynArray* arr, const void* element);

/* Get a pointer to the element at index. No bounds checking. */
void* dynarray_get(DynArray* arr, int index);

/* Free the array's backing memory. */
void dynarray_free(DynArray* arr);

/* --- Type-safe macros --- */

/* Declare a typed array variable and initialize it. */
#define ARRAY_INIT(arr, type) \
    dynarray_init(&(arr), (int)sizeof(type))

/* Push an element of a known type. */
#define ARRAY_PUSH(arr, type, value) \
    do { \
        type _tmp = (value); \
        dynarray_push(&(arr), &_tmp); \
    } while (0)

/* Get a typed pointer to the element at index. */
#define ARRAY_GET(arr, type, index) \
    (*(type*)dynarray_get(&(arr), (index)))

/* Free the array. */
#define ARRAY_FREE(arr) \
    dynarray_free(&(arr))

#endif /* PEPPER_ARRAY_H */
