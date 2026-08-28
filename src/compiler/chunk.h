#ifndef PEPPER_CHUNK_H
#define PEPPER_CHUNK_H

#include <stdint.h>
#include "common/array.h"
#include "common/value_table.h"
#include "vm/value.h"

/* Bytecode container.
 * Stores the bytecode instructions, per-byte source locations,
 * and a constant pool (DynArray of Value).
 *
 * constant_index is a lazily created hash map from constant Value to its
 * pool index, keeping chunk_add_constant O(1) instead of O(pool size).
 * Ownership note: shallow Chunk struct copies transfer index ownership to
 * the destination (zeroing/frees on the source side are then required to
 * skip it -- chunk_free on the copy releases it exactly once). */
typedef struct {
    uint8_t* code;      /* Bytecode instructions */
    int* lines;         /* Source line per instruction byte */
    int* columns;       /* Source column per instruction byte */
    int count;          /* Number of bytecode bytes */
    int capacity;       /* Allocated capacity of code/lines/columns */
    DynArray constants; /* Constant pool (elements are Value) */
    ValueTable* constant_index; /* Lazy: Value -> index into constants */
} Chunk;

/* Initialize a chunk (zero everything). */
void chunk_init(Chunk* chunk);

/* Append a byte with its source location. Grows if needed. */
void chunk_write(Chunk* chunk, uint8_t byte, int line, int column);

/* Add a constant to the pool. Returns the index of the constant. */
int chunk_add_constant(Chunk* chunk, Value value);

/* Free the chunk's code, lines, columns arrays, and constants pool. */
void chunk_free(Chunk* chunk);

#endif /* PEPPER_CHUNK_H */
