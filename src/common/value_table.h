#ifndef PEPPER_VALUE_TABLE_H
#define PEPPER_VALUE_TABLE_H

#include "vm/value.h"
#include <stdbool.h>

typedef struct {
    Value key;
    Value value;
    bool is_occupied;
    bool is_tombstone;
} ValueEntry;

typedef struct {
    ValueEntry* entries;
    int count;      /* Live entries (not tombstones) */
    int tombstones; /* Tombstone count (for load factor) */
    int capacity;   /* Power-of-2 allocated slots */
} ValueTable;

/* Iterate over live (non-tombstone) entries in a ValueTable. */
#define VALUE_TABLE_FOREACH(table, entry_var)                      \
    for (int _vt_i = 0; _vt_i < (table)->capacity; _vt_i++)       \
        if (((entry_var) = &(table)->entries[_vt_i]),              \
            (entry_var)->is_occupied && !(entry_var)->is_tombstone)

void value_table_init(ValueTable* table);
void value_table_free(ValueTable* table);

/* Set a key-value pair. Returns true if new key inserted, false if updated.
 * Does NOT retain/release keys or values -- caller manages lifetimes. */
bool value_table_set(ValueTable* table, Value key, Value value);

/* Get the value for a key. Returns true if found (stores in *out_value). */
bool value_table_get(ValueTable* table, Value key, Value* out_value);

/* Delete a key. Returns true if key was found and tombstoned. */
bool value_table_delete(ValueTable* table, Value key);

#endif /* PEPPER_VALUE_TABLE_H */
