#ifndef PEPPER_ARENA_H
#define PEPPER_ARENA_H

#include <stddef.h>

typedef struct ArenaBlock ArenaBlock;

typedef struct Arena {
    ArenaBlock* head;
    ArenaBlock* tail;
    size_t block_size; /* size for blocks allocated after the first */
} Arena;

/* Create an arena with the given capacity in bytes (first block size; the
 * arena grows by chaining more blocks when full, so allocations never fail
 * due to capacity). */
Arena arena_create(size_t capacity);

/* Bump-allocate memory from the arena with alignment.
 * Returns NULL only on out-of-memory.
 * Memory is zero-initialized. Pointers never move once handed out. */
void* arena_alloc(Arena* a, size_t size, size_t align);

/* Reset the arena to the beginning (keeps backing memory). */
void arena_reset(Arena* a);

/* Free the arena's backing memory. */
void arena_destroy(Arena* a);

/* Convenience macro for typed allocation from an arena. */
#define arena_new(a, type, count) \
    (type*)arena_alloc((a), sizeof(type) * (count), _Alignof(type))

#endif /* PEPPER_ARENA_H */
