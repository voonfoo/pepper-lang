#ifndef PEPPER_ARENA_H
#define PEPPER_ARENA_H

#include <stddef.h>

typedef struct {
    char* base;
    char* current;
    char* end;
} Arena;

/* Create an arena with the given capacity in bytes.
 * Default recommended: 1 MB (1024 * 1024). */
Arena arena_create(size_t capacity);

/* Bump-allocate memory from the arena with alignment.
 * Returns NULL if the arena does not have enough space.
 * Memory is zero-initialized. */
void* arena_alloc(Arena* a, size_t size, size_t align);

/* Reset the arena to the beginning (keeps backing memory). */
void arena_reset(Arena* a);

/* Free the arena's backing memory. */
void arena_destroy(Arena* a);

/* Convenience macro for typed allocation from an arena. */
#define arena_new(a, type, count) \
    (type*)arena_alloc((a), sizeof(type) * (count), _Alignof(type))

#endif /* PEPPER_ARENA_H */
