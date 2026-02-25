#ifndef PEPPER_STDLIB_H
#define PEPPER_STDLIB_H

#include "vm/vm.h"

/* Register all built-in native functions (input, etc.) in VM globals. */
void register_builtin_natives(VM* vm);

#endif /* PEPPER_STDLIB_H */
