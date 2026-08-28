/* Chunked arena allocator.
 *
 * Historically a single fixed buffer: exhausting it returned NULL, and most
 * callers do not check, so large inputs crashed far from the cause. The arena
 * is now a linked list of blocks -- allocations never move (pointers handed
 * out stay valid), and a full block simply chains a new one sized to fit the
 * request. The requested capacity sizes the FIRST block. */

#include "common/arena.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

typedef struct ArenaBlock {
    struct ArenaBlock* next;
    size_t capacity;
    size_t used;
    char* memory;
} ArenaBlock;

static ArenaBlock* block_new(size_t capacity) {
    ArenaBlock* b = (ArenaBlock*)malloc(sizeof(ArenaBlock));
    if (b == NULL) return NULL;
    b->memory = (char*)malloc(capacity);
    if (b->memory == NULL) {
        free(b);
        return NULL;
    }
    b->next = NULL;
    b->capacity = capacity;
    b->used = 0;
    return b;
}

Arena arena_create(size_t capacity) {
    Arena a;
    a.head = NULL;
    a.tail = NULL;
    a.block_size = capacity;
    ArenaBlock* first = block_new(capacity);
    if (first != NULL) {
        a.head = first;
        a.tail = first;
    }
    return a;
}

void* arena_alloc(Arena* a, size_t size, size_t align) {
    if (a->head == NULL) {
        return NULL;
    }

    /* Bump-allocate in the tail block when it fits. */
    ArenaBlock* tail = a->tail;
    uintptr_t addr = (uintptr_t)tail->memory + (uintptr_t)tail->used;
    uintptr_t padding = (align - (addr % align)) % align;
    if (tail->capacity - tail->used >= padding + size) {
        void* ptr = tail->memory + tail->used + padding;
        tail->used += padding + size;
        memset(ptr, 0, size);
        return ptr;
    }

    /* Chain a new block large enough for the request. */
    size_t want = a->block_size;
    if (want < size + align) want = size + align;
    ArenaBlock* nb = block_new(want);
    if (nb == NULL) return NULL;
    a->tail->next = nb;
    a->tail = nb;

    addr = (uintptr_t)nb->memory;
    uintptr_t pad2 = (align - (addr % align)) % align;
    void* ptr = nb->memory + pad2;
    nb->used = pad2 + size;
    memset(ptr, 0, size);
    return ptr;
}

void arena_reset(Arena* a) {
    /* Free every block after the first and rewind it. Pointers into later
     * blocks become invalid, matching the old reset semantics. */
    ArenaBlock* b = a->head;
    if (b == NULL) return;
    while (b->next != NULL) {
        ArenaBlock* next = b->next;
        free(next->memory);
        free(next);
    }
    b->next = NULL;
    b->used = 0;
    a->tail = b;
}

void arena_destroy(Arena* a) {
    ArenaBlock* b = a->head;
    while (b != NULL) {
        ArenaBlock* next = b->next;
        free(b->memory);
        free(b);
        b = next;
    }
    a->head = NULL;
    a->tail = NULL;
}
