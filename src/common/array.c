#include "common/array.h"
#include "common/memory.h"
#include <string.h>

void dynarray_init(DynArray* arr, int elem_size) {
    arr->data = NULL;
    arr->count = 0;
    arr->capacity = 0;
    arr->elem_size = elem_size;
}

int dynarray_push(DynArray* arr, const void* element) {
    if (arr->count >= arr->capacity) {
        int new_capacity = GROW_CAPACITY(arr->capacity);
        void* new_data = realloc(arr->data, (size_t)new_capacity * (size_t)arr->elem_size);
        if (new_data == NULL) {
            return -1;
        }
        arr->data = new_data;
        arr->capacity = new_capacity;
    }

    char* dest = (char*)arr->data + (size_t)arr->count * (size_t)arr->elem_size;
    memcpy(dest, element, (size_t)arr->elem_size);
    arr->count++;
    return 0;
}

void* dynarray_get(DynArray* arr, int index) {
    return (char*)arr->data + (size_t)index * (size_t)arr->elem_size;
}

void dynarray_free(DynArray* arr) {
    FREE(arr->data);
    arr->data = NULL;
    arr->count = 0;
    arr->capacity = 0;
}
