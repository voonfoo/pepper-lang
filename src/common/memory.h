#ifndef PEPPER_MEMORY_H
#define PEPPER_MEMORY_H

#include <stddef.h>
#include <stdlib.h>

/* Memory utility macros */
#define ALLOC(type, count) \
    ((type*)malloc(sizeof(type) * (count)))

#define REALLOC(ptr, type, old_count, new_count) \
    ((type*)realloc((ptr), sizeof(type) * (new_count)))

#define FREE(ptr) \
    free(ptr)

/* Grow capacity with geometric growth (start 8, double when full) */
#define GROW_CAPACITY(capacity) \
    ((capacity) < 8 ? 8 : (capacity) * 2)

#endif /* PEPPER_MEMORY_H */
