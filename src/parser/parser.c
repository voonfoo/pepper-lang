#include "parser/parser.h"
#include <stdlib.h>

/* Stub -- Pratt parser will be implemented in GREEN phase. */

ASTNode* parse_expression_standalone(const char* source, Arena* arena) {
    (void)source;
    (void)arena;
    return NULL; /* Stub: always returns NULL so tests fail */
}

ASTNode* parse(const char* source, Arena* arena, DynArray* errors) {
    (void)source;
    (void)arena;
    (void)errors;
    return NULL;
}
