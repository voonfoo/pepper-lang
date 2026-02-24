#ifndef PEPPER_TABLE_H
#define PEPPER_TABLE_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    const char* key;
    int key_length;
    uint32_t hash;
    void* value;
    bool is_occupied;   /* true if this slot holds a live entry */
    bool is_tombstone;  /* true if entry was deleted */
} Entry;

typedef struct {
    Entry* entries;
    int count;      /* live entries (not tombstones) */
    int capacity;
} Table;

/* Initialize a table (empty, no allocation). */
void table_init(Table* table);

/* Free the table's backing memory. */
void table_free(Table* table);

/* Set a key-value pair. Overwrites existing value if key matches.
 * Returns true if a new key was inserted, false if existing key was updated. */
bool table_set(Table* table, const char* key, int length, void* value);

/* Get the value for a key. Returns NULL if key not found. */
void* table_get(Table* table, const char* key, int length);

/* Delete a key from the table. Returns true if key was found and removed. */
bool table_delete(Table* table, const char* key, int length);

/* Find a string in the table by content and hash (for interning).
 * Returns the key pointer if found, NULL otherwise. */
const char* table_find_string(Table* table, const char* chars, int length, uint32_t hash);

/* Compute the FNV-1a hash for a string. */
uint32_t fnv1a_hash(const char* key, int length);

#endif /* PEPPER_TABLE_H */
