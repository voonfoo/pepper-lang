#ifndef PEPPER_COMPILER_H
#define PEPPER_COMPILER_H

#include "parser/ast.h"
#include "compiler/chunk.h"
#include "vm/object.h"
#include "lexer/token.h"
#include <stdbool.h>
#include <stdint.h>

/* Maximum number of local variables in a single scope. */
#define MAX_LOCALS (UINT8_MAX + 1)

/* Maximum pending break jumps in a single loop. */
#define MAX_BREAK_JUMPS 256

/* A local variable tracked at compile time. */
typedef struct {
    Token name;        /* Variable name token */
    int depth;         /* Scope depth where declared */
    bool is_mutable;   /* true for mut, false for let */
    bool is_captured;  /* true if captured by a closure (emit OP_CLOSE_UPVALUE instead of OP_POP) */
} Local;

/* Upvalue tracking for closures at compile time. */
typedef struct {
    uint8_t index;     /* Local slot (if is_local) or upvalue index (if !is_local) in enclosing */
    bool is_local;     /* true = captured from immediately enclosing scope's locals */
} CompilerUpvalue;

/* Compiler state for an AST-walking bytecode compiler.
 * Self-referencing struct to support nested function compilation. */
typedef struct Compiler Compiler;
struct Compiler {
    Compiler* enclosing;            /* Parent compiler (NULL for top-level script) */
    ObjFunction* function;          /* Function being compiled */
    Local locals[MAX_LOCALS];
    int local_count;
    int scope_depth;
    const char* source;
    bool had_error;
    CompilerUpvalue upvalues[256];  /* Upvalues captured by this function */

    /* Loop context for break/continue */
    int innermost_loop_start;       /* Bytecode offset of loop condition (-1 = not in loop) */
    int innermost_loop_continue;    /* Continue target for while loops (-1 = not in loop) */
    int innermost_loop_scope;       /* Scope depth at loop entry (-1 = not in loop) */
    int break_jumps[MAX_BREAK_JUMPS]; /* Pending break jump offsets to patch */
    int break_count;                /* Number of pending breaks */
    int continue_jumps[MAX_BREAK_JUMPS]; /* Pending continue forward-jumps (range loops only) */
    int continue_jump_count;        /* Number of pending continues */
    bool is_range_loop;             /* true if innermost loop is a range loop */
};

/* Result of compilation. */
typedef struct {
    bool had_error;            /* true if any compilation errors occurred */
    ObjFunction* function;     /* The compiled function (valid if !had_error) */
} CompileResult;

/* Compile an AST program node into bytecode.
 * Takes the root NODE_PROGRAM from the parser/checker and the original source.
 * When repl_mode is true, top-level expression statements keep their value
 * on the stack (no OP_POP) so the REPL can display "=> <value>".
 * Returns a CompileResult with the ObjFunction holding the bytecode. */
CompileResult compile(ASTNode* program, const char* source, bool repl_mode);

/* Backward-compatible macro for REPL compilation. */
#define compile_repl(p, s) compile((p), (s), true)

#endif /* PEPPER_COMPILER_H */
