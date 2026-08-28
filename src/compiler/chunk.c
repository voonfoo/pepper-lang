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
    chunk->constant_index = NULL;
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
     * constant operands stay clear of the 256-entry limit. Non-object values
     * are compared by value; objects (interned strings, functions) by
     * identity, so repeated names/literals share one slot while distinct
     * functions never merge.
     *
     * A lazy hash index (Value -> pool position) keeps lookups O(1); without
     * it, compiling functions with thousands of distinct constants degrades
     * quadratically (the self-hosted compiler is exactly such a workload). */
    if (chunk->constant_index == NULL) {
        chunk->constant_index = malloc(sizeof(ValueTable));
        if (chunk->constant_index != NULL) {
            value_table_init(chunk->constant_index);
        }
    }
    if (chunk->constant_index != NULL) {
        Value idx;
        if (value_table_get(chunk->constant_index, value, &idx)) {
            return (int)AS_INT(idx);
        }
    } else {
        /* Allocation failed: fall back to the historical linear scan. */
        for (int i = 0; i < chunk->constants.count; i++) {
            Value existing = ARRAY_GET(chunk->constants, Value, i);
            if (values_equal(existing, value)) return i;
        }
    }
    ARRAY_PUSH(chunk->constants, Value, value);
    int index = chunk->constants.count - 1;
    if (chunk->constant_index != NULL) {
        value_table_set(chunk->constant_index, value, INT_VAL(index));
    }
    return index;
}

void chunk_free(Chunk* chunk) {
    FREE(chunk->code);
    FREE(chunk->lines);
    FREE(chunk->columns);
    ARRAY_FREE(chunk->constants);
    if (chunk->constant_index != NULL) {
        value_table_free(chunk->constant_index);
        free(chunk->constant_index);
        chunk->constant_index = NULL;
    }
    chunk->code = NULL;
    chunk->lines = NULL;
    chunk->columns = NULL;
    chunk->count = 0;
    chunk->capacity = 0;
}
