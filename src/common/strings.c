#include "common/strings.h"
#include "common/memory.h"
#include <string.h>

void string_buffer_init(StringBuffer* buf) {
    buf->data = NULL;
    buf->count = 0;
    buf->capacity = 0;
}

static void string_buffer_ensure(StringBuffer* buf, int additional) {
    int needed = buf->count + additional + 1; /* +1 for null terminator space */
    if (needed <= buf->capacity) return;

    int new_capacity = GROW_CAPACITY(buf->capacity);
    if (new_capacity < needed) {
        new_capacity = needed;
    }

    buf->data = REALLOC(buf->data, char, buf->capacity, new_capacity);
    buf->capacity = new_capacity;
}

void string_buffer_append(StringBuffer* buf, const char* str, int length) {
    string_buffer_ensure(buf, length);
    memcpy(buf->data + buf->count, str, (size_t)length);
    buf->count += length;
}

void string_buffer_append_char(StringBuffer* buf, char c) {
    string_buffer_ensure(buf, 1);
    buf->data[buf->count] = c;
    buf->count++;
}

const char* string_buffer_to_cstr(StringBuffer* buf) {
    string_buffer_ensure(buf, 0); /* Ensure space for null terminator */
    buf->data[buf->count] = '\0';
    return buf->data;
}

void string_buffer_free(StringBuffer* buf) {
    FREE(buf->data);
    buf->data = NULL;
    buf->count = 0;
    buf->capacity = 0;
}

const char* string_intern(Table* table, const char* str, int length) {
    uint32_t hash = fnv1a_hash(str, length);

    /* Check if already interned. */
    const char* existing = table_find_string(table, str, length, hash);
    if (existing != NULL) {
        return existing;
    }

    /* Allocate a copy to own the string. */
    char* copy = ALLOC(char, length + 1);
    if (copy == NULL) return NULL;
    memcpy(copy, str, (size_t)length);
    copy[length] = '\0';

    /* Insert into the table. The key is the copy we just made. */
    table_set(table, copy, length, NULL);
    return copy;
}
