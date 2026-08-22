#include "common/arena.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

Arena arena_create(size_t capacity) {
    Arena a;
    a.base = (char*)malloc(capacity);
    if (a.base == NULL) {
        a.current = NULL;
        a.end = NULL;
        return a;
    }
    a.current = a.base;
    a.end = a.base + capacity;
    return a;
}

void* arena_alloc(Arena* a, size_t size, size_t align) {
    if (a->current == NULL) {
        return NULL;
    }

    /* Calculate padding needed for alignment */
    uintptr_t current_addr = (uintptr_t)a->current;
    uintptr_t padding = (align - (current_addr % align)) % align;
    size_t total = padding + size;

    /* Check if there is enough space */
    if ((size_t)(a->end - a->current) < total) {
        return NULL;
    }

    void* ptr = a->current + padding;
    a->current += total;

    /* Zero-initialize */
    memset(ptr, 0, size);

    return ptr;
}

void arena_reset(Arena* a) {
    a->current = a->base;
}

void arena_destroy(Arena* a) {
    free(a->base);
    a->base = NULL;
    a->current = NULL;
    a->end = NULL;
}
