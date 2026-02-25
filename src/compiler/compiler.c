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

static void emit_identifier(Compiler* c, ASTNode* node) {
    Token name = node->identifier.name;
    int slot = resolve_local(c, &name);
    if (slot == -1) {
        c->had_error = true;
        fprintf(stderr, "error: undefined variable '%.*s' at line %d\n",
                name.length, name.start, node->line);
        return;
    }
    emit_bytes(c, OP_GET_LOCAL, (uint8_t)slot, node->line, node->column);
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
}

static void emit_var_decl(Compiler* c, ASTNode* node) {
    /* Compile the initializer -- its value ends up on stack at the local's slot */
    emit_node(c, node->var_decl.initializer);
    add_local(c, node->var_decl.name, node->var_decl.is_mutable);
}

static void emit_assign(Compiler* c, ASTNode* node) {
    /* Compile the value expression */
    emit_node(c, node->assign.value);

    /* Find the local */
    ASTNode* target = node->assign.target;
    Token name = target->identifier.name;
    int slot = resolve_local(c, &name);
    if (slot == -1) {
        c->had_error = true;
        fprintf(stderr, "error: undefined variable '%.*s' at line %d\n",
                name.length, name.start, node->line);
        return;
    }
    emit_bytes(c, OP_SET_LOCAL, (uint8_t)slot, node->line, node->column);

    /* NODE_ASSIGN is always a statement in Pepper (parser returns it unwrapped,
     * not inside NODE_EXPRESSION_STMT), so pop the result to prevent stack growth. */
    emit_byte(c, OP_POP, node->line, node->column);
}

/* ---------- Scope management ---------- */

static void begin_scope(Compiler* c) {
    c->scope_depth++;
}

static void end_scope(Compiler* c, int line, int col) {
    while (c->local_count > 0 &&
           c->locals[c->local_count - 1].depth == c->scope_depth) {
        emit_byte(c, OP_POP, line, col);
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

    /* General function call (future) */
    c->had_error = true;
    fprintf(stderr, "error: general function calls not yet supported at line %d\n",
            node->line);
}

/* ---------- Statement compilation ---------- */

static void emit_expr_stmt(Compiler* c, ASTNode* node) {
    ASTNode* expr = node->expr_stmt.expr;
    emit_node(c, expr);

    /* bark() already consumed its argument -- no OP_POP needed */
    if (is_bark_call(expr)) {
        return;
    }

    /* Discard the expression result to prevent stack growth */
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

        /* Program root */
        case NODE_PROGRAM: {
            for (int i = 0; i < node->program.stmt_count; i++) {
                emit_node(c, node->program.stmts[i]);
            }
            /* Emit OP_RETURN at end of program */
            int line = node->line;
            int col = node->column;
            if (node->program.stmt_count > 0) {
                ASTNode* last = node->program.stmts[node->program.stmt_count - 1];
                line = last->line;
                col = last->column;
            }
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
    memset(&compiler, 0, sizeof(Compiler));

    ObjFunction* fn = new_function();

    compiler.enclosing = NULL;
    compiler.function = fn;
    compiler.source = source;
    compiler.had_error = false;
    compiler.local_count = 0;
    compiler.scope_depth = 0;
    compiler.innermost_loop_start = -1;
    compiler.innermost_loop_continue = -1;
    compiler.innermost_loop_scope = -1;
    compiler.break_count = 0;

    emit_node(&compiler, program);

    CompileResult result;
    result.had_error = compiler.had_error;
    result.function = fn;
    return result;
}
