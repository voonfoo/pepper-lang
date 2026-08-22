#ifndef PEPPER_STRINGS_H
#define PEPPER_STRINGS_H

#include <stddef.h>
#include "common/table.h"

/* StringBuffer for building strings incrementally (e.g., error messages). */
typedef struct {
    char* data;
    int count;
    int capacity;
} StringBuffer;

/* Initialize a string buffer. */
void string_buffer_init(StringBuffer* buf);

/* Append a string (with length) to the buffer. */
void string_buffer_append(StringBuffer* buf, const char* str, int length);

/* Append a single character to the buffer. */
void string_buffer_append_char(StringBuffer* buf, char c);

/* Convert the buffer to a null-terminated C string.
 * The returned pointer is valid until the next buffer operation or free.
 * This appends a null terminator without incrementing count. */
const char* string_buffer_to_cstr(StringBuffer* buf);

/* Free the string buffer's backing memory. */
void string_buffer_free(StringBuffer* buf);

/* Intern a string: returns a pointer to the deduplicated string.
 * If the string was already interned, returns the existing pointer.
 * The interned string pointer is stored as the key in the table.
 * The caller must ensure the input string remains valid or is copied. */
const char* string_intern(Table* table, const char* str, int length);

#endif /* PEPPER_STRINGS_H */
