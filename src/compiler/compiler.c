#include "compiler/compiler.h"
#include "compiler/opcode.h"
#include "vm/value.h"
#include "vm/object.h"
#include "lexer/token.h"
#include "parser/ast.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- Internal helpers ---------- */

/* Helper to get the current chunk being compiled. */
static Chunk* current_chunk(Compiler* c) {
    return &c->function->chunk;
}

static void emit_byte(Compiler* c, uint8_t byte, int line, int col) {
    chunk_write(current_chunk(c), byte, line, col);
}

static void emit_bytes(Compiler* c, uint8_t b1, uint8_t b2, int line, int col) {
    chunk_write(current_chunk(c), b1, line, col);
    chunk_write(current_chunk(c), b2, line, col);
}

static void emit_constant(Compiler* c, Value value, int line, int col) {
    int index = chunk_add_constant(current_chunk(c), value);
    if (index <= UINT8_MAX) {
        emit_bytes(c, OP_CONSTANT, (uint8_t)index, line, col);
    } else {
        emit_byte(c, OP_CONSTANT_LONG, line, col);
        emit_byte(c, (uint8_t)((index >> 8) & 0xFF), line, col);
        emit_byte(c, (uint8_t)(index & 0xFF), line, col);
    }
}

static void emit_return_op(Compiler* c, int line, int col) {
    emit_byte(c, OP_RETURN, line, col);
}

/* Emit a jump instruction with a placeholder 16-bit offset.
 * Returns the offset of the first placeholder byte for patching. */
static int emit_jump(Compiler* c, uint8_t opcode, int line, int col) {
    emit_byte(c, opcode, line, col);
    emit_byte(c, 0xFF, line, col);
    emit_byte(c, 0xFF, line, col);
    return current_chunk(c)->count - 2;
}

/* Patch a previously emitted jump instruction's offset. */
static void patch_jump(Compiler* c, int offset) {
    Chunk* chunk = current_chunk(c);
    /* Distance = current position - offset - 2 (the two placeholder bytes) */
    int jump = chunk->count - offset - 2;

    if (jump > UINT16_MAX) {
        c->had_error = true;
        fprintf(stderr, "error: jump offset too large (%d)\n", jump);
        return;
    }

    chunk->code[offset] = (uint8_t)((jump >> 8) & 0xFF);
    chunk->code[offset + 1] = (uint8_t)(jump & 0xFF);
}

/* ---------- Forward declarations ---------- */

static void emit_node(Compiler* c, ASTNode* node);

/* ---------- Expression compilation ---------- */

static void emit_literal(Compiler* c, ASTNode* node) {
    Token val = node->literal.value;
    int line = node->line;
    int col = node->column;

    switch (val.type) {
        case TOKEN_INT_LITERAL: {
            int64_t n = strtoll(val.start, NULL, 0);
            emit_constant(c, INT_VAL(n), line, col);
            break;
        }
        case TOKEN_FLOAT_LITERAL: {
            double d = strtod(val.start, NULL);
            emit_constant(c, FLOAT_VAL(d), line, col);
            break;
        }
        case TOKEN_STRING: {
            /* Skip the surrounding quotes */
            ObjString* s = copy_string(val.start + 1, val.length - 2);
            emit_constant(c, OBJ_VAL(s), line, col);
            break;
        }
        case TOKEN_GOOD:
            emit_byte(c, OP_TRUE, line, col);
            break;
        case TOKEN_BAD:
            emit_byte(c, OP_FALSE, line, col);
            break;
        default:
            c->had_error = true;
            fprintf(stderr, "error: unknown literal type %d at line %d\n",
                    val.type, line);
            break;
    }
}

static void emit_unary(Compiler* c, ASTNode* node) {
    /* Compile the operand first */
    emit_node(c, node->unary.operand);

    int line = node->line;
    int col = node->column;

    switch (node->unary.op) {
        case TOKEN_MINUS:
            emit_byte(c, OP_NEGATE, line, col);
            break;
        case TOKEN_NOT:
            emit_byte(c, OP_NOT, line, col);
            break;
        default:
            c->had_error = true;
            fprintf(stderr, "error: unknown unary operator %d at line %d\n",
                    node->unary.op, line);
            break;
    }
}

static void emit_binary(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;

    /* Short-circuit: 'and' */
    if (node->binary.op == TOKEN_AND) {
        emit_node(c, node->binary.left);
        int end_jump = emit_jump(c, OP_JUMP_IF_FALSE, line, col);
        emit_byte(c, OP_POP, line, col);
        emit_node(c, node->binary.right);
        patch_jump(c, end_jump);
        return;
    }

    /* Short-circuit: 'or' */
    if (node->binary.op == TOKEN_OR) {
        emit_node(c, node->binary.left);
        int else_jump = emit_jump(c, OP_JUMP_IF_FALSE, line, col);
        int end_jump = emit_jump(c, OP_JUMP, line, col);
        patch_jump(c, else_jump);
        emit_byte(c, OP_POP, line, col);
        emit_node(c, node->binary.right);
        patch_jump(c, end_jump);
        return;
    }

    /* Normal binary: compile left, compile right, emit operator */
    emit_node(c, node->binary.left);
    emit_node(c, node->binary.right);

    switch (node->binary.op) {
        case TOKEN_PLUS:          emit_byte(c, OP_ADD, line, col); break;
        case TOKEN_MINUS:         emit_byte(c, OP_SUBTRACT, line, col); break;
        case TOKEN_STAR:          emit_byte(c, OP_MULTIPLY, line, col); break;
        case TOKEN_SLASH:         emit_byte(c, OP_DIVIDE, line, col); break;
        case TOKEN_PERCENT:       emit_byte(c, OP_MODULO, line, col); break;
        case TOKEN_EQUAL_EQUAL:   emit_byte(c, OP_EQUAL, line, col); break;
        case TOKEN_BANG_EQUAL:    emit_byte(c, OP_NOT_EQUAL, line, col); break;
        case TOKEN_LESS:          emit_byte(c, OP_LESS, line, col); break;
        case TOKEN_LESS_EQUAL:    emit_byte(c, OP_LESS_EQUAL, line, col); break;
        case TOKEN_GREATER:       emit_byte(c, OP_GREATER, line, col); break;
        case TOKEN_GREATER_EQUAL: emit_byte(c, OP_GREATER_EQUAL, line, col); break;
        default:
            c->had_error = true;
            fprintf(stderr, "error: unknown binary operator %d at line %d\n",
                    node->binary.op, line);
            break;
    }
}

static void emit_grouping(Compiler* c, ASTNode* node) {
    emit_node(c, node->grouping.expr);
}

/* ---------- Variable compilation (Task 2) ---------- */

static int resolve_local(Compiler* c, Token* name) {
    for (int i = c->local_count - 1; i >= 0; i--) {
        Local* local = &c->locals[i];
        if (local->name.length == name->length &&
            memcmp(local->name.start, name->start, (size_t)name->length) == 0) {
            return i;
        }
    }
    return -1;
}

/* Add an upvalue to the compiler's upvalue array. Returns the upvalue index.
 * Deduplicates: if this upvalue already exists, returns the existing index. */
static int add_upvalue(Compiler* c, uint8_t index, bool is_local) {
    int upvalue_count = c->function->upvalue_count;

    /* Check for duplicates */
    for (int i = 0; i < upvalue_count; i++) {
        CompilerUpvalue* uv = &c->upvalues[i];
        if (uv->index == index && uv->is_local == is_local) {
            return i;
        }
    }

    if (upvalue_count >= 256) {
        c->had_error = true;
        fprintf(stderr, "error: too many upvalues in function\n");
        return 0;
    }

    c->upvalues[upvalue_count].is_local = is_local;
    c->upvalues[upvalue_count].index = index;
    return c->function->upvalue_count++;
}

/* Resolve a variable as an upvalue by walking enclosing compiler chain.
 * Returns upvalue index or -1 if not found. */
static int resolve_upvalue(Compiler* c, Token* name) {
    if (c->enclosing == NULL) return -1;

    /* Check if it's a local in the immediately enclosing compiler */
    int local = resolve_local(c->enclosing, name);
    if (local != -1) {
        c->enclosing->locals[local].is_captured = true;
        return add_upvalue(c, (uint8_t)local, true);
    }

    /* Check if it's an upvalue in the enclosing compiler (transitive capture) */
    int upvalue = resolve_upvalue(c->enclosing, name);
    if (upvalue != -1) {
        return add_upvalue(c, (uint8_t)upvalue, false);
    }

    return -1;
}

static void emit_identifier(Compiler* c, ASTNode* node) {
    Token name = node->identifier.name;
    int slot = resolve_local(c, &name);
    if (slot != -1) {
        emit_bytes(c, OP_GET_LOCAL, (uint8_t)slot, node->line, node->column);
        return;
    }

    int upvalue = resolve_upvalue(c, &name);
    if (upvalue != -1) {
        emit_bytes(c, OP_GET_UPVALUE, (uint8_t)upvalue, node->line, node->column);
        return;
    }

    c->had_error = true;
    fprintf(stderr, "error: undefined variable '%.*s' at line %d\n",
            name.length, name.start, node->line);
}

static void add_local(Compiler* c, Token name, bool is_mutable) {
    if (c->local_count >= MAX_LOCALS) {
        c->had_error = true;
        fprintf(stderr, "error: too many local variables at line %d\n", name.line);
        return;
    }
    Local* local = &c->locals[c->local_count++];
    local->name = name;
    local->depth = c->scope_depth;
    local->is_mutable = is_mutable;
    local->is_captured = false;
}

static void emit_var_decl(Compiler* c, ASTNode* node) {
    /* Compile the initializer -- its value ends up on stack at the local's slot */
    emit_node(c, node->var_decl.initializer);
    add_local(c, node->var_decl.name, node->var_decl.is_mutable);
}

static void emit_assign(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;

    /* Index assignment: arr[i] = val */
    if (node->assign.target != NULL &&
        node->assign.target->type == NODE_INDEX) {
        /* Emit the array */
        emit_node(c, node->assign.target->index_expr.object);
        /* Emit the index */
        emit_node(c, node->assign.target->index_expr.index);
        /* Emit the value */
        emit_node(c, node->assign.value);
        /* Emit OP_INDEX_SET */
        emit_byte(c, OP_INDEX_SET, line, col);
        /* Pop the result (assignment is a statement) */
        emit_byte(c, OP_POP, line, col);
        return;
    }

    /* Compile the value expression */
    emit_node(c, node->assign.value);

    /* Find the local or upvalue */
    ASTNode* target = node->assign.target;
    Token name = target->identifier.name;
    int slot = resolve_local(c, &name);
    if (slot != -1) {
        emit_bytes(c, OP_SET_LOCAL, (uint8_t)slot, line, col);
    } else {
        int upvalue = resolve_upvalue(c, &name);
        if (upvalue != -1) {
            emit_bytes(c, OP_SET_UPVALUE, (uint8_t)upvalue, line, col);
        } else {
            c->had_error = true;
            fprintf(stderr, "error: undefined variable '%.*s' at line %d\n",
                    name.length, name.start, line);
            return;
        }
    }

    /* NODE_ASSIGN is always a statement in Pepper (parser returns it unwrapped,
     * not inside NODE_EXPRESSION_STMT), so pop the result to prevent stack growth. */
    emit_byte(c, OP_POP, line, col);
}

/* ---------- Scope management ---------- */

static void begin_scope(Compiler* c) {
    c->scope_depth++;
}

static void end_scope(Compiler* c, int line, int col) {
    while (c->local_count > 0 &&
           c->locals[c->local_count - 1].depth == c->scope_depth) {
        if (c->locals[c->local_count - 1].is_captured) {
            emit_byte(c, OP_CLOSE_UPVALUE, line, col);
        } else {
            emit_byte(c, OP_POP, line, col);
        }
        c->local_count--;
    }
    c->scope_depth--;
}

static void emit_block(Compiler* c, ASTNode* node) {
    begin_scope(c);
    for (int i = 0; i < node->block.stmt_count; i++) {
        emit_node(c, node->block.stmts[i]);
    }
    int line = node->line;
    int col = node->column;
    end_scope(c, line, col);
}

/* ---------- Control flow: emit_loop_op (backward jump) ---------- */

/* Emit a backward loop jump instruction. */
static void emit_loop_op(Compiler* c, int loop_start, int line, int col) {
    emit_byte(c, OP_LOOP, line, col);

    int offset = current_chunk(c)->count - loop_start + 2;
    if (offset > UINT16_MAX) {
        c->had_error = true;
        fprintf(stderr, "error: loop body too large (%d)\n", offset);
        return;
    }

    emit_byte(c, (uint8_t)((offset >> 8) & 0xFF), line, col);
    emit_byte(c, (uint8_t)(offset & 0xFF), line, col);
}

/* ---------- Control flow: Conditionals (sniff/esniff/else) ---------- */

static void emit_if(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;

    /* Compile main condition */
    emit_node(c, node->if_stmt.condition);

    /* Jump to next branch if false */
    int then_jump = emit_jump(c, OP_JUMP_IF_FALSE, line, col);
    emit_byte(c, OP_POP, line, col);  /* Pop condition (true path) */

    /* Compile then block body (statements without extra scope -- block handles its own) */
    if (node->if_stmt.then_block != NULL) {
        emit_block(c, node->if_stmt.then_block);
    }

    /* We need to track all end-of-chain jumps to patch them at the very end */
    int end_jumps[256];
    int end_jump_count = 0;

    /* Jump to end after then block */
    end_jumps[end_jump_count++] = emit_jump(c, OP_JUMP, line, col);

    /* Patch then_jump to here (false path for main condition) */
    patch_jump(c, then_jump);
    emit_byte(c, OP_POP, line, col);  /* Pop condition (false path) */

    /* Process each esniff */
    for (int i = 0; i < node->if_stmt.esniff_count; i++) {
        /* Compile esniff condition */
        emit_node(c, node->if_stmt.esniff_conditions[i]);

        int esniff_jump = emit_jump(c, OP_JUMP_IF_FALSE, line, col);
        emit_byte(c, OP_POP, line, col);  /* Pop condition (true path) */

        /* Compile esniff block */
        if (node->if_stmt.esniff_blocks[i] != NULL) {
            emit_block(c, node->if_stmt.esniff_blocks[i]);
        }

        /* Jump to end */
        end_jumps[end_jump_count++] = emit_jump(c, OP_JUMP, line, col);

        /* Patch esniff false jump to here */
        patch_jump(c, esniff_jump);
        emit_byte(c, OP_POP, line, col);  /* Pop condition (false path) */
    }

    /* Compile else block (if present) */
    if (node->if_stmt.else_block != NULL) {
        emit_block(c, node->if_stmt.else_block);
    }

    /* Patch all end-of-chain jumps to here */
    for (int i = 0; i < end_jump_count; i++) {
        patch_jump(c, end_jumps[i]);
    }
}

/* ---------- Control flow: Range loop (loop i in start..end) ---------- */

static void emit_loop_range(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;

    begin_scope(c);

    /* Compile start expression -> becomes loop variable */
    emit_node(c, node->loop_range.start);
    add_local(c, node->loop_range.var, false);  /* immutable loop var */
    int var_slot = c->local_count - 1;

    /* Compile end expression -> hidden local */
    emit_node(c, node->loop_range.end);
    /* Create a synthetic token for the hidden _end variable */
    Token end_token;
    memset(&end_token, 0, sizeof(Token));
    end_token.start = "$end";
    end_token.length = 4;
    end_token.line = line;
    end_token.column = col;
    add_local(c, end_token, false);
    int end_slot = c->local_count - 1;

    /* Save previous loop context */
    int saved_loop_start = c->innermost_loop_start;
    int saved_loop_continue = c->innermost_loop_continue;
    int saved_loop_scope = c->innermost_loop_scope;
    int saved_break_count = c->break_count;
    int saved_continue_count = c->continue_jump_count;
    bool saved_is_range = c->is_range_loop;

    /* Set new loop context */
    int loop_start = current_chunk(c)->count;
    c->innermost_loop_start = loop_start;
    c->innermost_loop_continue = -1;  /* Will be set after body for range loops */
    c->innermost_loop_scope = c->scope_depth;
    c->break_count = 0;
    c->continue_jump_count = 0;
    c->is_range_loop = true;

    /* Condition: i < end */
    emit_bytes(c, OP_GET_LOCAL, (uint8_t)var_slot, line, col);
    emit_bytes(c, OP_GET_LOCAL, (uint8_t)end_slot, line, col);
    emit_byte(c, OP_LESS, line, col);

    /* Exit if false */
    int exit_jump = emit_jump(c, OP_JUMP_IF_FALSE, line, col);
    emit_byte(c, OP_POP, line, col);  /* Pop condition (true path) */

    /* Compile loop body (body is a NODE_BLOCK) */
    if (node->loop_range.body != NULL) {
        emit_block(c, node->loop_range.body);
    }

    /* Patch all pending continue jumps to HERE (before increment) */
    for (int i = 0; i < c->continue_jump_count; i++) {
        patch_jump(c, c->continue_jumps[i]);
    }

    /* Increment: i = i + 1 */
    emit_bytes(c, OP_GET_LOCAL, (uint8_t)var_slot, line, col);
    emit_constant(c, INT_VAL(1), line, col);
    emit_byte(c, OP_ADD, line, col);
    emit_bytes(c, OP_SET_LOCAL, (uint8_t)var_slot, line, col);
    emit_byte(c, OP_POP, line, col);  /* Pop the SET result */

    /* Loop back to condition */
    emit_loop_op(c, loop_start, line, col);

    /* Patch exit jump */
    patch_jump(c, exit_jump);
    emit_byte(c, OP_POP, line, col);  /* Pop condition (false exit path) */

    /* Patch all pending break jumps to here */
    for (int i = 0; i < c->break_count; i++) {
        patch_jump(c, c->break_jumps[i]);
    }

    /* Restore previous loop context */
    c->innermost_loop_start = saved_loop_start;
    c->innermost_loop_continue = saved_loop_continue;
    c->innermost_loop_scope = saved_loop_scope;
    c->break_count = saved_break_count;
    c->continue_jump_count = saved_continue_count;
    c->is_range_loop = saved_is_range;

    end_scope(c, line, col);
}

/* ---------- Control flow: While loop (loop while condition:) ---------- */

static void emit_loop_while(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;

    /* Save previous loop context */
    int saved_loop_start = c->innermost_loop_start;
    int saved_loop_continue = c->innermost_loop_continue;
    int saved_loop_scope = c->innermost_loop_scope;
    int saved_break_count = c->break_count;
    int saved_continue_count = c->continue_jump_count;
    bool saved_is_range = c->is_range_loop;

    /* Record loop start (condition) */
    int loop_start = current_chunk(c)->count;
    c->innermost_loop_start = loop_start;
    c->innermost_loop_continue = loop_start;  /* Continue goes to condition */
    c->innermost_loop_scope = c->scope_depth;
    c->break_count = 0;
    c->continue_jump_count = 0;
    c->is_range_loop = false;

    /* Compile condition */
    emit_node(c, node->loop_while.condition);

    /* Exit if false */
    int exit_jump = emit_jump(c, OP_JUMP_IF_FALSE, line, col);
    emit_byte(c, OP_POP, line, col);  /* Pop condition (true path) */

    /* Compile body */
    if (node->loop_while.body != NULL) {
        emit_block(c, node->loop_while.body);
    }

    /* Loop back to condition */
    emit_loop_op(c, loop_start, line, col);

    /* Patch exit jump */
    patch_jump(c, exit_jump);
    emit_byte(c, OP_POP, line, col);  /* Pop condition (false path) */

    /* Patch all pending break jumps */
    for (int i = 0; i < c->break_count; i++) {
        patch_jump(c, c->break_jumps[i]);
    }

    /* Restore previous loop context */
    c->innermost_loop_start = saved_loop_start;
    c->innermost_loop_continue = saved_loop_continue;
    c->innermost_loop_scope = saved_loop_scope;
    c->break_count = saved_break_count;
    c->continue_jump_count = saved_continue_count;
    c->is_range_loop = saved_is_range;
}

/* ---------- Control flow: Break (sit) ---------- */

static void emit_break(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;

    if (c->innermost_loop_start == -1) {
        c->had_error = true;
        fprintf(stderr, "error: 'sit' used outside of a loop at line %d\n", line);
        return;
    }

    /* Pop locals between current scope and loop scope to clean up stack */
    for (int i = c->local_count - 1; i >= 0; i--) {
        if (c->locals[i].depth <= c->innermost_loop_scope) break;
        if (c->locals[i].is_captured) {
            emit_byte(c, OP_CLOSE_UPVALUE, line, col);
        } else {
            emit_byte(c, OP_POP, line, col);
        }
    }

    /* Emit forward jump (will be patched when loop ends) */
    int jump = emit_jump(c, OP_JUMP, line, col);

    if (c->break_count < MAX_BREAK_JUMPS) {
        c->break_jumps[c->break_count++] = jump;
    } else {
        c->had_error = true;
        fprintf(stderr, "error: too many break statements in one loop at line %d\n", line);
    }
}

/* ---------- Control flow: Continue (stay) ---------- */

static void emit_continue(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;

    if (c->innermost_loop_start == -1) {
        c->had_error = true;
        fprintf(stderr, "error: 'stay' used outside of a loop at line %d\n", line);
        return;
    }

    /* Pop locals between current scope and loop scope to clean up stack */
    for (int i = c->local_count - 1; i >= 0; i--) {
        if (c->locals[i].depth <= c->innermost_loop_scope) break;
        if (c->locals[i].is_captured) {
            emit_byte(c, OP_CLOSE_UPVALUE, line, col);
        } else {
            emit_byte(c, OP_POP, line, col);
        }
    }

    if (c->is_range_loop) {
        /* For range loops: emit forward jump to be patched to the increment section */
        int jump = emit_jump(c, OP_JUMP, line, col);
        if (c->continue_jump_count < MAX_BREAK_JUMPS) {
            c->continue_jumps[c->continue_jump_count++] = jump;
        } else {
            c->had_error = true;
            fprintf(stderr, "error: too many continue statements in one loop at line %d\n", line);
        }
    } else {
        /* For while loops: backward jump to condition */
        emit_loop_op(c, c->innermost_loop_continue, line, col);
    }
}

/* ---------- Control flow: Return (fetch) ---------- */

static void emit_fetch(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;

    if (node->return_stmt.value != NULL) {
        /* fetch with value */
        emit_node(c, node->return_stmt.value);
    } else {
        /* fetch without value (void) -- push false as sentinel */
        emit_byte(c, OP_FALSE, line, col);
    }
    emit_return_op(c, line, col);
}

/* ---------- Function definition compilation ---------- */

static void init_compiler(Compiler* c, Compiler* enclosing, const char* source) {
    memset(c, 0, sizeof(Compiler));
    c->enclosing = enclosing;
    c->source = source;
    c->had_error = false;
    c->local_count = 0;
    c->scope_depth = 0;
    c->innermost_loop_start = -1;
    c->innermost_loop_continue = -1;
    c->innermost_loop_scope = -1;
    c->break_count = 0;
    c->continue_jump_count = 0;
    c->is_range_loop = false;
}

static void emit_fn_def(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;

    /* Create child compiler for function body */
    Compiler child;
    init_compiler(&child, c, c->source);

    /* Create a new ObjFunction */
    ObjFunction* fn = new_function();
    fn->arity = node->fn_def.param_count;
    fn->name = copy_string(node->fn_def.name.start, node->fn_def.name.length);

    child.function = fn;

    /* Function body starts at scope depth 1 */
    child.scope_depth = 1;

    /* Slot 0: reserved for the function itself (clox pattern) */
    Token fn_token = node->fn_def.name;
    add_local(&child, fn_token, false);

    /* Add each parameter as a local (slot 1+) */
    for (int i = 0; i < node->fn_def.param_count; i++) {
        ASTNode* param = node->fn_def.params[i];
        add_local(&child, param->param.name, false);
    }

    /* Compile function body statements */
    if (node->fn_def.body != NULL) {
        for (int j = 0; j < node->fn_def.body->block.stmt_count; j++) {
            emit_node(&child, node->fn_def.body->block.stmts[j]);
        }
    }

    /* Implicit void return at end of body:
     * For void functions, emit OP_FALSE + OP_RETURN.
     * For non-void functions, the type checker guarantees all paths return,
     * but we still emit an implicit void return as a safety net. */
    int end_line = line;
    int end_col = col;
    if (node->fn_def.body != NULL && node->fn_def.body->block.stmt_count > 0) {
        ASTNode* last = node->fn_def.body->block.stmts[node->fn_def.body->block.stmt_count - 1];
        end_line = last->line;
        end_col = last->column;
    }
    emit_byte(&child, OP_FALSE, end_line, end_col);
    emit_return_op(&child, end_line, end_col);

    /* Propagate errors from child to parent */
    if (child.had_error) {
        c->had_error = true;
    }

    /* In the parent compiler: emit OP_CLOSURE with ObjFunction as constant,
     * followed by upvalue descriptors (is_local, index) for each upvalue. */
    int fn_constant = chunk_add_constant(current_chunk(c), OBJ_VAL(fn));
    emit_bytes(c, OP_CLOSURE, (uint8_t)fn_constant, line, col);

    for (int i = 0; i < fn->upvalue_count; i++) {
        emit_byte(c, child.upvalues[i].is_local ? 1 : 0, line, col);
        emit_byte(c, child.upvalues[i].index, line, col);
    }

    /* Add the function name as a local variable in the parent scope */
    add_local(c, node->fn_def.name, false);
}

/* ---------- F-string compilation ---------- */

static void emit_fstring(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;

    if (node->fstring.part_count == 0) {
        /* Empty f-string -> push empty string constant */
        ObjString* empty = copy_string("", 0);
        emit_constant(c, OBJ_VAL(empty), line, col);
        return;
    }

    for (int i = 0; i < node->fstring.part_count; i++) {
        ASTNode* part = node->fstring.parts[i];

        /* F-string literal parts are NODE_LITERAL with TOKEN_STRING
         * but their start/length point to raw text (NO surrounding quotes).
         * We must handle them specially -- do NOT route through emit_literal
         * which strips quotes. */
        if (part->type == NODE_LITERAL &&
            part->literal.value.type == TOKEN_STRING) {
            /* Raw text segment -- create ObjString directly without quote stripping */
            ObjString* s = copy_string(part->literal.value.start,
                                       part->literal.value.length);
            emit_constant(c, OBJ_VAL(s), part->line, part->column);
        } else {
            /* Expression part -- emit the expression, then convert to string */
            emit_node(c, part);
            emit_byte(c, OP_TO_STRING, part->line, part->column);
        }

        /* Concatenate with previous part (if not the first) */
        if (i > 0) {
            emit_byte(c, OP_ADD, line, col);
        }
    }
}

/* ---------- Method invocation compilation ---------- */

static void emit_invoke(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;

    /* node is NODE_CALL whose callee is NODE_MEMBER */
    ASTNode* member_node = node->call.callee;

    /* Emit the receiver object */
    emit_node(c, member_node->member.object);

    /* Emit each argument */
    for (int i = 0; i < node->call.arg_count; i++) {
        emit_node(c, node->call.args[i]);
    }

    /* Emit OP_INVOKE with method name as constant and arg count */
    Token method_name = member_node->member.name;
    ObjString* name_str = copy_string(method_name.start, method_name.length);
    int name_idx = chunk_add_constant(current_chunk(c), OBJ_VAL(name_str));

    emit_byte(c, OP_INVOKE, line, col);
    emit_byte(c, (uint8_t)name_idx, line, col);
    emit_byte(c, (uint8_t)node->call.arg_count, line, col);
}

/* ---------- Array literal compilation ---------- */

static void emit_array_literal(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;
    int count = node->array_literal.element_count;

    /* Emit each element expression */
    for (int i = 0; i < count; i++) {
        emit_node(c, node->array_literal.elements[i]);
    }

    /* Emit OP_ARRAY_NEW with element count */
    emit_bytes(c, OP_ARRAY_NEW, (uint8_t)count, line, col);
}

/* ---------- Index expression compilation ---------- */

static void emit_index(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;

    /* Emit the object being indexed */
    emit_node(c, node->index_expr.object);
    /* Emit the index expression */
    emit_node(c, node->index_expr.index);
    /* Emit OP_INDEX_GET */
    emit_byte(c, OP_INDEX_GET, line, col);
}

/* ---------- Call compilation ---------- */

static bool is_bark_call(ASTNode* node) {
    if (node->type != NODE_CALL) return false;
    ASTNode* callee = node->call.callee;
    if (callee->type != NODE_IDENTIFIER) return false;
    Token name = callee->identifier.name;
    return name.length == 4 && memcmp(name.start, "bark", 4) == 0;
}

static void emit_call(Compiler* c, ASTNode* node) {
    if (is_bark_call(node)) {
        /* bark(arg) -> compile arg, emit OP_BARK */
        if (node->call.arg_count >= 1) {
            emit_node(c, node->call.args[0]);
        }
        emit_byte(c, OP_BARK, node->line, node->column);
        return;
    }

    /* Method call: callee is NODE_MEMBER -> emit OP_INVOKE */
    if (node->call.callee != NULL && node->call.callee->type == NODE_MEMBER) {
        emit_invoke(c, node);
        return;
    }

    /* General function call: compile callee (pushes function value),
     * compile each argument, emit OP_CALL with arg count */
    emit_node(c, node->call.callee);
    for (int i = 0; i < node->call.arg_count; i++) {
        emit_node(c, node->call.args[i]);
    }
    emit_bytes(c, OP_CALL, (uint8_t)node->call.arg_count, node->line, node->column);
}

/* ---------- Statement compilation ---------- */

static void emit_expr_stmt(Compiler* c, ASTNode* node) {
    ASTNode* expr = node->expr_stmt.expr;
    emit_node(c, expr);

    /* bark() already consumed its argument -- no OP_POP needed */
    if (is_bark_call(expr)) {
        return;
    }

    /* Discard the expression result to prevent stack growth.
     * This handles general function calls too -- OP_RETURN pushes
     * the return value (or void sentinel) which needs to be popped. */
    emit_byte(c, OP_POP, node->line, node->column);
}

/* ---------- Main dispatch ---------- */

static void emit_node(Compiler* c, ASTNode* node) {
    if (node == NULL || c->had_error) return;

    switch (node->type) {
        /* Expressions */
        case NODE_LITERAL:
            emit_literal(c, node);
            break;
        case NODE_IDENTIFIER:
            emit_identifier(c, node);
            break;
        case NODE_UNARY:
            emit_unary(c, node);
            break;
        case NODE_BINARY:
            emit_binary(c, node);
            break;
        case NODE_GROUPING:
            emit_grouping(c, node);
            break;
        case NODE_CALL:
            emit_call(c, node);
            break;
        case NODE_FSTRING:
            emit_fstring(c, node);
            break;
        case NODE_INDEX:
            emit_index(c, node);
            break;
        case NODE_ARRAY_LITERAL:
            emit_array_literal(c, node);
            break;

        /* Statements */
        case NODE_EXPRESSION_STMT:
            emit_expr_stmt(c, node);
            break;
        case NODE_LET_DECL:
        case NODE_MUT_DECL:
            emit_var_decl(c, node);
            break;
        case NODE_ASSIGN:
            emit_assign(c, node);
            break;
        case NODE_BLOCK:
            emit_block(c, node);
            break;

        /* Control flow */
        case NODE_IF:
            emit_if(c, node);
            break;
        case NODE_LOOP_RANGE:
            emit_loop_range(c, node);
            break;
        case NODE_LOOP_WHILE:
            emit_loop_while(c, node);
            break;
        case NODE_BREAK:
            emit_break(c, node);
            break;
        case NODE_CONTINUE:
            emit_continue(c, node);
            break;
        case NODE_RETURN:
            emit_fetch(c, node);
            break;

        /* Definitions */
        case NODE_FN_DEF:
            emit_fn_def(c, node);
            break;

        /* Program root */
        case NODE_PROGRAM: {
            for (int i = 0; i < node->program.stmt_count; i++) {
                emit_node(c, node->program.stmts[i]);
            }
            /* Emit implicit void return at end of program:
             * OP_FALSE (void sentinel) + OP_RETURN */
            int line = node->line;
            int col = node->column;
            if (node->program.stmt_count > 0) {
                ASTNode* last = node->program.stmts[node->program.stmt_count - 1];
                line = last->line;
                col = last->column;
            }
            emit_byte(c, OP_FALSE, line, col);
            emit_return_op(c, line, col);
            break;
        }

        default:
            c->had_error = true;
            fprintf(stderr, "error: unhandled node type %d at line %d\n",
                    node->type, node->line);
            break;
    }
}

/* ---------- Public API ---------- */

CompileResult compile(ASTNode* program, const char* source) {
    Compiler compiler;
    init_compiler(&compiler, NULL, source);

    ObjFunction* fn = new_function();
    compiler.function = fn;

    emit_node(&compiler, program);

    CompileResult result;
    result.had_error = compiler.had_error;
    result.function = fn;
    return result;
}
