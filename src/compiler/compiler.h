#ifndef PEPPER_COMPILER_H
#define PEPPER_COMPILER_H

#include "parser/ast.h"
#include "compiler/chunk.h"
#include "lexer/token.h"
#include <stdbool.h>
#include <stdint.h>

/* Maximum number of local variables in a single scope. */
#define MAX_LOCALS (UINT8_MAX + 1)

/* A local variable tracked at compile time. */
typedef struct {
    Token name;        /* Variable name token */
    int depth;         /* Scope depth where declared */
    bool is_mutable;   /* true for mut, false for let */
} Local;

/* Compiler state for an AST-walking bytecode compiler. */
typedef struct {
    Local locals[MAX_LOCALS];
    int local_count;
    int scope_depth;
    Chunk* chunk;
    const char* source;
    bool had_error;
} Compiler;

/* Result of compilation. */
typedef struct {
    bool had_error;    /* true if any compilation errors occurred */
    Chunk chunk;       /* The compiled bytecode (valid if !had_error) */
} CompileResult;

/* Compile an AST program node into bytecode.
 * Takes the root NODE_PROGRAM from the parser/checker and the original source.
 * Returns a CompileResult with the bytecode chunk. */
CompileResult compile(ASTNode* program, const char* source);

#endif /* PEPPER_COMPILER_H */
