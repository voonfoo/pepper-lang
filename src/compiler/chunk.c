#include "compiler/chunk.h"
#include "common/memory.h"
#include <string.h>

void chunk_init(Chunk* chunk) {
    chunk->code = NULL;
    chunk->lines = NULL;
    chunk->columns = NULL;
    chunk->count = 0;
    chunk->capacity = 0;
    ARRAY_INIT(chunk->constants, Value);
}

void chunk_write(Chunk* chunk, uint8_t byte, int line, int column) {
    if (chunk->count >= chunk->capacity) {
        int new_capacity = GROW_CAPACITY(chunk->capacity);
        chunk->code = REALLOC(chunk->code, uint8_t, new_capacity);
        chunk->lines = REALLOC(chunk->lines, int, new_capacity);
        chunk->columns = REALLOC(chunk->columns, int, new_capacity);
        chunk->capacity = new_capacity;
    }

    chunk->code[chunk->count] = byte;
    chunk->lines[chunk->count] = line;
    chunk->columns[chunk->count] = column;
    chunk->count++;
}

int chunk_add_constant(Chunk* chunk, Value value) {
    /* Deduplicate constants so a function's pool stays small and single-byte
     * constant operands stay clear of the 256-entry limit. Non-object values are
     * compared by value; objects (interned strings, functions) by identity, so
     * repeated names/literals share one slot while distinct functions never
     * merge. The pool is small in practice, so the linear scan is cheap. */
    for (int i = 0; i < chunk->constants.count; i++) {
        Value existing = ARRAY_GET(chunk->constants, Value, i);
        if (value.type == VAL_OBJ) {
            if (existing.type == VAL_OBJ && existing.as.obj == value.as.obj) {
                return i;
            }
        } else if (values_equal(existing, value)) {
            return i;
        }
    }
    ARRAY_PUSH(chunk->constants, Value, value);
    return chunk->constants.count - 1;
}

void chunk_free(Chunk* chunk) {
    FREE(chunk->code);
    FREE(chunk->lines);
    FREE(chunk->columns);
    ARRAY_FREE(chunk->constants);
    chunk->code = NULL;
    chunk->lines = NULL;
    chunk->columns = NULL;
    chunk->count = 0;
    chunk->capacity = 0;
}
