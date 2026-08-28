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

/* A known global variable tracked by the compiler across REPL inputs. */
typedef struct {
    const char* name;      /* Pointer into interned string (ObjString->chars) */
    int name_len;
    bool is_mutable;       /* true = mut, false = let/fn/breed/retrieve */
} CompilerGlobal;

/* Persistent compiler state across REPL inputs.
 * Owned by the REPL loop, passed into compile(). NULL in script mode. */
typedef struct {
    CompilerGlobal* entries;
    int count;
    int capacity;
} CompilerGlobals;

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
    Token super_breed;              /* Lexical parent for super calls in a method */

    /* Loop context for break/continue */
    int innermost_loop_start;       /* Bytecode offset of loop condition (-1 = not in loop) */
    int innermost_loop_continue;    /* Continue target for while loops (-1 = not in loop) */
    int innermost_loop_scope;       /* Scope depth at loop entry (-1 = not in loop) */
    int break_jumps[MAX_BREAK_JUMPS]; /* Pending break jump offsets to patch */
    int break_count;                /* Number of pending breaks */
    int continue_jumps[MAX_BREAK_JUMPS]; /* Pending continue forward-jumps (range loops only) */
    int continue_jump_count;        /* Number of pending continues */
    bool is_range_loop;             /* true if innermost loop is a range loop */

    /* Labeled-loop frames (for `sit label` / `stay label`) and the pending
     * labeled jumps that target them. Frames nest; each compiled loop pushes
     * one and patches jumps addressed to its frame id when it ends. */
#define MAX_LOOP_FRAMES 32
#define MAX_LABELED_JUMPS 256
    struct {
        Token label;       /* zero length = unlabeled */
        int scope_depth;   /* scope depth at loop entry (locals <= this survive) */
        int frame_id;      /* unique per compiled loop */
        bool is_range;     /* range loops defer continues to their step opcode */
        int continue_target; /* non-range: bytecode offset of continue landing point */
    } loop_frames[MAX_LOOP_FRAMES];
    int loop_frame_count;
    int next_loop_frame_id;
    struct {
        int offset;        /* emitted OP_JUMP/OP_LOOP site to patch or fixed */
        int target_frame;  /* frame id of the matched loop */
        uint8_t kind;      /* 0 = break, 1 = continue */
    } labeled_jumps[MAX_LABELED_JUMPS];
    int labeled_jump_count;

    /* REPL globals state (NULL in script mode) */
    CompilerGlobals* repl_globals;

    /* Pending globals for current compilation (atomic commit on success) */
    CompilerGlobal* pending_globals;
    int pending_count;
    int pending_capacity;
};

/* Result of compilation. */
typedef struct {
    bool had_error;            /* true if any compilation errors occurred */
    ObjFunction* function;     /* The compiled function (valid if !had_error) */
} CompileResult;

/* Opaque heads for the REPL-only compiler registries. A snapshot lets the
 * REPL roll declarations back when execution fails after successful compile. */
typedef struct {
    void* breed_registry;
    void* enum_registry;
    void* fn_defaults_registry;
} CompilerRegistrySnapshot;

/* Compile an AST program node into bytecode.
 * Takes the root NODE_PROGRAM from the parser/checker and the original source.
 * When repl_mode is true, top-level expression statements keep their value
 * on the stack (no OP_POP) so the REPL can display "=> <value>".
 * Returns a CompileResult with the ObjFunction holding the bytecode. */
CompileResult compile(ASTNode* program, const char* source, bool repl_mode);

/* Base directory for resolving local-module imports (dirname of the main
 * source file). NULL/empty means resolve relative to the process CWD. */
void compiler_set_module_dir(const char* dir);

/* Backward-compatible macro for REPL compilation. */
#define compile_repl(p, s) compile((p), (s), true)

/* Initialize/free persistent compiler globals state for REPL. */
void compiler_globals_init(CompilerGlobals* cg);
void compiler_globals_free(CompilerGlobals* cg);

/* Pre-register native function names in the compiler globals list.
 * Must be called after compiler_globals_init(). */
void compiler_globals_preregister_natives(CompilerGlobals* cg);

void compiler_registry_snapshot_take(CompilerRegistrySnapshot* snapshot);
void compiler_registry_snapshot_restore(const CompilerRegistrySnapshot* snapshot);

/* Compile with persistent REPL globals state.
 * On success, new globals are committed to `globals`.
 * On failure, `globals` is unchanged (atomic). */
CompileResult compile_repl_persistent(ASTNode* program, const char* source,
                                       CompilerGlobals* globals);

/* Free breed/fn_defaults registries that persist during REPL mode.
 * Call once when the REPL exits. */
void compiler_cleanup_repl_registries(void);

#endif /* PEPPER_COMPILER_H */
