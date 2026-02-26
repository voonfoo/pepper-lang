#include "common/value_table.h"
#include "common/memory.h"
#include <string.h>

#define VT_MAX_LOAD 0.75
#define VT_INITIAL_CAPACITY 8

void value_table_init(ValueTable* table) {
    table->entries = NULL;
    table->count = 0;
    table->tombstones = 0;
    table->capacity = 0;
}

void value_table_free(ValueTable* table) {
    FREE(table->entries);
    table->entries = NULL;
    table->count = 0;
    table->tombstones = 0;
    table->capacity = 0;
}

/* Find the entry slot for a given key (or first available slot). */
static ValueEntry* vt_find_entry(ValueEntry* entries, int capacity, Value key) {
    uint32_t hash = value_hash(key);
    uint32_t index = hash & (uint32_t)(capacity - 1);
    ValueEntry* tombstone = NULL;

    for (;;) {
        ValueEntry* entry = &entries[index];

        if (!entry->is_occupied && !entry->is_tombstone) {
            /* Empty slot: return tombstone if we passed one, otherwise this slot. */
            return tombstone != NULL ? tombstone : entry;
        }

        if (entry->is_tombstone) {
            /* Remember first tombstone for reuse. */
            if (tombstone == NULL) {
                tombstone = entry;
            }
        } else if (values_equal(entry->key, key)) {
            /* Found the key. */
            return entry;
        }

        index = (index + 1) & (uint32_t)(capacity - 1);
    }
}

static void vt_adjust_capacity(ValueTable* table, int new_capacity) {
    ValueEntry* new_entries = ALLOC(ValueEntry, new_capacity);
    if (new_entries == NULL) return;

    /* Zero-initialize all entries. */
    for (int i = 0; i < new_capacity; i++) {
        new_entries[i].key = INT_VAL(0);
        new_entries[i].value = INT_VAL(0);
        new_entries[i].is_occupied = false;
        new_entries[i].is_tombstone = false;
    }

    /* Re-insert all live entries. */
    int new_count = 0;
    for (int i = 0; i < table->capacity; i++) {
        ValueEntry* src = &table->entries[i];
        if (!src->is_occupied) continue;

        ValueEntry* dest = vt_find_entry(new_entries, new_capacity, src->key);
        dest->key = src->key;
        dest->value = src->value;
        dest->is_occupied = true;
        dest->is_tombstone = false;
        new_count++;
    }

    FREE(table->entries);
    table->entries = new_entries;
    table->capacity = new_capacity;
    table->count = new_count;
    table->tombstones = 0;  /* Tombstones are not carried over */
}

bool value_table_set(ValueTable* table, Value key, Value value) {
    /* Grow if load factor exceeded (count tombstones toward load). */
    if (table->count + table->tombstones + 1 > (int)(table->capacity * VT_MAX_LOAD)) {
        int new_capacity = GROW_CAPACITY(table->capacity);
        if (new_capacity < VT_INITIAL_CAPACITY) {
            new_capacity = VT_INITIAL_CAPACITY;
        }
        vt_adjust_capacity(table, new_capacity);
    }

    ValueEntry* entry = vt_find_entry(table->entries, table->capacity, key);

    bool is_new = !entry->is_occupied;
    if (is_new) {
        table->count++;
        if (entry->is_tombstone) table->tombstones--;
    }

    entry->key = key;
    entry->value = value;
    entry->is_occupied = true;
    entry->is_tombstone = false;

    return is_new;
}

bool value_table_get(ValueTable* table, Value key, Value* out_value) {
    if (table->count == 0) return false;

    ValueEntry* entry = vt_find_entry(table->entries, table->capacity, key);

    if (!entry->is_occupied) return false;
    if (out_value != NULL) *out_value = entry->value;
    return true;
}

bool value_table_delete(ValueTable* table, Value key) {
    if (table->count == 0) return false;

    ValueEntry* entry = vt_find_entry(table->entries, table->capacity, key);

    if (!entry->is_occupied) return false;

    /* Place a tombstone and decrement live count. */
    entry->is_occupied = false;
    entry->is_tombstone = true;
    table->count--;
    table->tombstones++;
    return true;
}
