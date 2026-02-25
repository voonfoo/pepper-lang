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
        chunk->code = REALLOC(chunk->code, uint8_t, chunk->capacity, new_capacity);
        chunk->lines = REALLOC(chunk->lines, int, chunk->capacity, new_capacity);
        chunk->columns = REALLOC(chunk->columns, int, chunk->capacity, new_capacity);
        chunk->capacity = new_capacity;
    }

    chunk->code[chunk->count] = byte;
    chunk->lines[chunk->count] = line;
    chunk->columns[chunk->count] = column;
    chunk->count++;
}

int chunk_add_constant(Chunk* chunk, Value value) {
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
