#include "common/table.h"
#include "common/memory.h"
#include <string.h>

#define TABLE_MAX_LOAD 0.75
#define TABLE_INITIAL_CAPACITY 8

uint32_t fnv1a_hash(const char* key, int length) {
    uint32_t hash = 2166136261u; /* FNV offset basis */
    for (int i = 0; i < length; i++) {
        hash ^= (uint8_t)key[i];
        hash *= 16777619u; /* FNV prime */
    }
    return hash;
}

void table_init(Table* table) {
    table->entries = NULL;
    table->count = 0;
    table->capacity = 0;
}

void table_free(Table* table) {
    FREE(table->entries);
    table->entries = NULL;
    table->count = 0;
    table->capacity = 0;
}

/* Find the entry slot for a given key (or first available slot). */
static Entry* find_entry(Entry* entries, int capacity, const char* key,
                          int length, uint32_t hash) {
    uint32_t index = hash & (uint32_t)(capacity - 1);
    Entry* tombstone = NULL;

    for (;;) {
        Entry* entry = &entries[index];

        if (!entry->is_occupied && !entry->is_tombstone) {
            /* Empty slot: return tombstone if we passed one, otherwise this slot. */
            return tombstone != NULL ? tombstone : entry;
        }

        if (entry->is_tombstone) {
            /* Remember first tombstone for reuse. */
            if (tombstone == NULL) {
                tombstone = entry;
            }
        } else if (entry->key_length == length &&
                   entry->hash == hash &&
                   memcmp(entry->key, key, (size_t)length) == 0) {
            /* Found the key. */
            return entry;
        }

        index = (index + 1) & (uint32_t)(capacity - 1);
    }
}

static void adjust_capacity(Table* table, int new_capacity) {
    Entry* new_entries = ALLOC(Entry, new_capacity);
    if (new_entries == NULL) return;

    /* Zero-initialize all entries. */
    for (int i = 0; i < new_capacity; i++) {
        new_entries[i].key = NULL;
        new_entries[i].key_length = 0;
        new_entries[i].hash = 0;
        new_entries[i].value = NULL;
        new_entries[i].is_occupied = false;
        new_entries[i].is_tombstone = false;
    }

    /* Re-insert all live entries. */
    int new_count = 0;
    for (int i = 0; i < table->capacity; i++) {
        Entry* src = &table->entries[i];
        if (!src->is_occupied) continue;

        Entry* dest = find_entry(new_entries, new_capacity,
                                  src->key, src->key_length, src->hash);
        dest->key = src->key;
        dest->key_length = src->key_length;
        dest->hash = src->hash;
        dest->value = src->value;
        dest->is_occupied = true;
        dest->is_tombstone = false;
        new_count++;
    }

    FREE(table->entries);
    table->entries = new_entries;
    table->capacity = new_capacity;
    table->count = new_count;
}

bool table_set(Table* table, const char* key, int length, void* value) {
    /* Grow if load factor exceeded. */
    if (table->count + 1 > (int)(table->capacity * TABLE_MAX_LOAD)) {
        int new_capacity = GROW_CAPACITY(table->capacity);
        if (new_capacity < TABLE_INITIAL_CAPACITY) {
            new_capacity = TABLE_INITIAL_CAPACITY;
        }
        adjust_capacity(table, new_capacity);
    }

    uint32_t hash = fnv1a_hash(key, length);
    Entry* entry = find_entry(table->entries, table->capacity, key, length, hash);

    bool is_new = !entry->is_occupied;
    if (is_new && !entry->is_tombstone) {
        table->count++;
    }

    entry->key = key;
    entry->key_length = length;
    entry->hash = hash;
    entry->value = value;
    entry->is_occupied = true;
    entry->is_tombstone = false;

    return is_new;
}

void* table_get(Table* table, const char* key, int length) {
    if (table->count == 0) return NULL;

    uint32_t hash = fnv1a_hash(key, length);
    Entry* entry = find_entry(table->entries, table->capacity, key, length, hash);

    if (!entry->is_occupied) return NULL;
    return entry->value;
}

bool table_delete(Table* table, const char* key, int length) {
    if (table->count == 0) return false;

    uint32_t hash = fnv1a_hash(key, length);
    Entry* entry = find_entry(table->entries, table->capacity, key, length, hash);

    if (!entry->is_occupied) return false;

    /* Place a tombstone. */
    entry->is_occupied = false;
    entry->is_tombstone = true;
    return true;
}

const char* table_find_string(Table* table, const char* chars, int length,
                               uint32_t hash) {
    if (table->count == 0) return NULL;

    uint32_t index = hash & (uint32_t)(table->capacity - 1);

    for (;;) {
        Entry* entry = &table->entries[index];

        if (!entry->is_occupied && !entry->is_tombstone) {
            /* Empty non-tombstone slot: string not present. */
            return NULL;
        }

        if (entry->is_occupied &&
            entry->key_length == length &&
            entry->hash == hash &&
            memcmp(entry->key, chars, (size_t)length) == 0) {
            return entry->key;
        }

        index = (index + 1) & (uint32_t)(table->capacity - 1);
    }
}
