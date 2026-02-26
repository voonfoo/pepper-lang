#ifndef PEPPER_FILE_UTILS_H
#define PEPPER_FILE_UTILS_H

/* Read an entire file into a malloc'd null-terminated buffer.
 * Opens in binary mode for cross-platform consistency.
 * Returns NULL on failure. */
char* read_file(const char* path);

#endif /* PEPPER_FILE_UTILS_H */
