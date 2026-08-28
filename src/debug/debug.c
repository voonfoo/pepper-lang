#include "debug/debug.h"
#include "compiler/opcode.h"
#include "lexer/lexer.h"
#include "parser/ast.h"
#include "checker/checker.h"
#include "vm/value.h"
#include "vm/object.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE* g_dis_out = NULL;

void disassemble_set_output(FILE* stream) {
    g_dis_out = stream;
}

#define DIS_OUT() (g_dis_out != NULL ? g_dis_out : stderr)

/* ---------- Token stream dump (parity harness) ---------- */

/* Write the escaped form of a token lexeme: backslash, newline, tab, CR get
 * named escapes; other control bytes get \xNN. Appends nothing else. */
static void print_escaped_lexeme(const Token* tok) {
    for (int i = 0; i < tok->length; i++) {
        unsigned char c = (unsigned char)tok->start[i];
        switch (c) {
            case '\\': printf("\\\\"); break;
            case '\n': printf("\\n"); break;
            case '\t': printf("\\t"); break;
            case '\r': printf("\\r"); break;
            default:
                if (c < 0x20 || c == 0x7F) {
                    printf("\\x%02X", c);
                } else {
                    putchar(c);
                }
        }
    }
}

int dump_tokens(const char* source) {
    Lexer lexer;
    init_lexer(&lexer, source);
    Token* tokens = NULL;
    int count = 0;
    int error_count = 0;
    lex_all(&lexer, &tokens, &count, &error_count);
    for (int i = 0; i < count; i++) {
        const Token* t = &tokens[i];
        printf("%s\t%d:%d\t", token_type_name(t->type), t->line, t->column);
        print_escaped_lexeme(t);
        printf("\n");
    }
    free(tokens);
    return error_count;
}

/* Print a simple instruction (no operands). Returns offset + 1. */
static int simple_instruction(const char* name, int offset) {
    fprintf(DIS_OUT(), "%s\n", name);
    return offset + 1;
}

/* Print a constant instruction (1-byte operand = constant index). Returns offset + 2. */
static int constant_instruction(const char* name, Chunk* chunk, int offset) {
    uint8_t constant_idx = chunk->code[offset + 1];
    fprintf(DIS_OUT(), "%-16s %4d '", name, constant_idx);
    value_print(ARRAY_GET(chunk->constants, Value, constant_idx), DIS_OUT());
    fprintf(DIS_OUT(), "'\n");
    return offset + 2;
}

/* Print a long constant instruction (2-byte operand = 16-bit constant index). Returns offset + 3. */
static int constant_long_instruction(const char* name, Chunk* chunk, int offset) {
    uint16_t constant_idx = (uint16_t)((chunk->code[offset + 1] << 8) | chunk->code[offset + 2]);
    fprintf(DIS_OUT(), "%-16s %4d '", name, constant_idx);
    value_print(ARRAY_GET(chunk->constants, Value, constant_idx), DIS_OUT());
    fprintf(DIS_OUT(), "'\n");
    return offset + 3;
}

/* Print a byte instruction (1-byte operand = slot number). Returns offset + 2. */
static int byte_instruction(const char* name, Chunk* chunk, int offset) {
    uint8_t slot = chunk->code[offset + 1];
    fprintf(DIS_OUT(), "%-16s %4d\n", name, slot);
    return offset + 2;
}

/* Print a jump instruction (2-byte operand = 16-bit jump offset). Returns offset + 3.
 * sign: +1 for forward jumps, -1 for backward jumps (OP_LOOP). */
static int jump_instruction(const char* name, int sign, Chunk* chunk, int offset) {
    uint16_t jump = (uint16_t)((chunk->code[offset + 1] << 8) | chunk->code[offset + 2]);
    int target = offset + 3 + sign * (int)jump;
    fprintf(DIS_OUT(), "%-16s %4d -> %d\n", name, offset, target);
    return offset + 3;
}

/* Print an invoke instruction (constant name + 1-byte arg count). Returns offset + 3. */
static int invoke_instruction(const char* name, Chunk* chunk, int offset) {
    uint8_t constant_idx = chunk->code[offset + 1];
    uint8_t arg_count = chunk->code[offset + 2];
    fprintf(DIS_OUT(), "%-16s (%d args) %4d '", name, arg_count, constant_idx);
    value_print(ARRAY_GET(chunk->constants, Value, constant_idx), DIS_OUT());
    fprintf(DIS_OUT(), "'\n");
    return offset + 3;
}

/* Print a long invoke instruction (16-bit constant name + 1-byte arg count). Returns offset + 4. */
static int invoke_long_instruction(const char* name, Chunk* chunk, int offset) {
    int constant_idx = (chunk->code[offset + 1] << 8) | chunk->code[offset + 2];
    uint8_t arg_count = chunk->code[offset + 3];
    fprintf(DIS_OUT(), "%-16s (%d args) %4d '", name, arg_count, constant_idx);
    value_print(ARRAY_GET(chunk->constants, Value, constant_idx), DIS_OUT());
    fprintf(DIS_OUT(), "'\n");
    return offset + 4;
}


void disassemble_chunk(Chunk* chunk, const char* name) {
    fprintf(DIS_OUT(), "== %s ==\n", name);

    int offset = 0;
    while (offset < chunk->count) {
        offset = disassemble_instruction(chunk, offset);
    }
}

int disassemble_instruction(Chunk* chunk, int offset) {
    /* Print offset (4-digit zero-padded). */
    fprintf(DIS_OUT(), "%04d ", offset);

    /* Print line number (or | for same line as previous). */
    if (offset > 0 && chunk->lines[offset] == chunk->lines[offset - 1]) {
        fprintf(DIS_OUT(), "   | ");
    } else {
        fprintf(DIS_OUT(), "%4d ", chunk->lines[offset]);
    }

    uint8_t instruction = chunk->code[offset];
    switch (instruction) {
        case OP_CONSTANT:
            return constant_instruction("OP_CONSTANT", chunk, offset);
        case OP_CONSTANT_LONG:
            return constant_long_instruction("OP_CONSTANT_LONG", chunk, offset);
        case OP_TRUE:
            return simple_instruction("OP_TRUE", offset);
        case OP_FALSE:
            return simple_instruction("OP_FALSE", offset);
        case OP_ADD:
            return simple_instruction("OP_ADD", offset);
        case OP_SUBTRACT:
            return simple_instruction("OP_SUBTRACT", offset);
        case OP_MULTIPLY:
            return simple_instruction("OP_MULTIPLY", offset);
        case OP_DIVIDE:
            return simple_instruction("OP_DIVIDE", offset);
        case OP_MODULO:
            return simple_instruction("OP_MODULO", offset);
        case OP_POW:
            return simple_instruction("OP_POW", offset);
        case OP_NEGATE:
            return simple_instruction("OP_NEGATE", offset);
        case OP_BIT_AND:
            return simple_instruction("OP_BIT_AND", offset);
        case OP_BIT_OR:
            return simple_instruction("OP_BIT_OR", offset);
        case OP_BIT_XOR:
            return simple_instruction("OP_BIT_XOR", offset);
        case OP_BIT_NOT:
            return simple_instruction("OP_BIT_NOT", offset);
        case OP_SHL:
            return simple_instruction("OP_SHL", offset);
        case OP_SHR:
            return simple_instruction("OP_SHR", offset);
        case OP_EQUAL:
            return simple_instruction("OP_EQUAL", offset);
        case OP_NOT_EQUAL:
            return simple_instruction("OP_NOT_EQUAL", offset);
        case OP_LESS:
            return simple_instruction("OP_LESS", offset);
        case OP_LESS_EQUAL:
            return simple_instruction("OP_LESS_EQUAL", offset);
        case OP_GREATER:
            return simple_instruction("OP_GREATER", offset);
        case OP_GREATER_EQUAL:
            return simple_instruction("OP_GREATER_EQUAL", offset);
        case OP_NOT:
            return simple_instruction("OP_NOT", offset);
        case OP_GET_LOCAL:
            return byte_instruction("OP_GET_LOCAL", chunk, offset);
        case OP_SET_LOCAL:
            return byte_instruction("OP_SET_LOCAL", chunk, offset);
        case OP_GET_GLOBAL:
            return constant_instruction("OP_GET_GLOBAL", chunk, offset);
        case OP_DEFINE_GLOBAL: {
            uint8_t name_idx = chunk->code[offset + 1];
            uint8_t is_mutable = chunk->code[offset + 2];
            fprintf(DIS_OUT(), "%-16s %4d '", "OP_DEFINE_GLOBAL", name_idx);
            value_print(ARRAY_GET(chunk->constants, Value, name_idx), DIS_OUT());
            fprintf(DIS_OUT(), "' %s\n", is_mutable ? "mut" : "let");
            return offset + 3;
        }
        case OP_SET_GLOBAL:
            return constant_instruction("OP_SET_GLOBAL", chunk, offset);
        case OP_JUMP:
            return jump_instruction("OP_JUMP", 1, chunk, offset);
        case OP_JUMP_IF_FALSE:
            return jump_instruction("OP_JUMP_IF_FALSE", 1, chunk, offset);
        case OP_LOOP:
            return jump_instruction("OP_LOOP", -1, chunk, offset);
        case OP_POP:
            return simple_instruction("OP_POP", offset);
        case OP_CALL:
            return byte_instruction("OP_CALL", chunk, offset);
        case OP_ASSERT:
            return byte_instruction("OP_ASSERT", chunk, offset);
        case OP_RETURN:
            return simple_instruction("OP_RETURN", offset);
        case OP_BARK:
            return simple_instruction("OP_BARK", offset);
        case OP_TO_STRING:
            return simple_instruction("OP_TO_STRING", offset);
        case OP_INVOKE:
            return invoke_instruction("OP_INVOKE", chunk, offset);
        case OP_INVOKE_LONG:
            return invoke_long_instruction("OP_INVOKE_LONG", chunk, offset);
        case OP_INDEX_GET:
            return simple_instruction("OP_INDEX_GET", offset);
        case OP_INDEX_SET:
            return simple_instruction("OP_INDEX_SET", offset);
        case OP_ARRAY_NEW: {
            uint8_t count = chunk->code[offset + 1];
            uint8_t type_hint = chunk->code[offset + 2];
            fprintf(DIS_OUT(), "%-16s count=%d type=%d\n", "OP_ARRAY_NEW", count, type_hint);
            return offset + 3;
        }
        case OP_DICT_NEW:
            return byte_instruction("OP_DICT_NEW", chunk, offset);
        case OP_SET_NEW:
            return byte_instruction("OP_SET_NEW", chunk, offset);
        case OP_TUPLE_NEW:
            return byte_instruction("OP_TUPLE_NEW", chunk, offset);
        case OP_MATRIX_NEW:
            return byte_instruction("OP_MATRIX_NEW", chunk, offset);
        case OP_CLOSURE_LONG: {
            /* OP_CLOSURE_LONG: [opcode][hi][lo] + N * [is_local][index] */
            offset++;
            int constant_idx = (chunk->code[offset] << 8) | chunk->code[offset + 1];
            offset += 2;
            fprintf(DIS_OUT(), "%-16s %4d ", "OP_CLOSURE_LONG", constant_idx);
            value_print(ARRAY_GET(chunk->constants, Value, constant_idx), DIS_OUT());
            fprintf(DIS_OUT(), "\n");

            ObjFunction* fn = AS_FUNCTION(ARRAY_GET(chunk->constants, Value, constant_idx));
            for (int j = 0; j < fn->upvalue_count; j++) {
                int is_local = chunk->code[offset++];
                int index = chunk->code[offset++];
                fprintf(DIS_OUT(), "%04d      |                     %s %d\n",
                        offset - 2, is_local ? "local" : "upvalue", index);
            }
            disassemble_chunk(&fn->chunk, fn->name ? fn->name->chars : "<anon>");
            return offset;
        }
        case OP_CLOSURE: {
            offset++;
            uint8_t constant_idx = chunk->code[offset++];
            fprintf(DIS_OUT(), "%-16s %4d ", "OP_CLOSURE", constant_idx);
            value_print(ARRAY_GET(chunk->constants, Value, constant_idx), DIS_OUT());
            fprintf(DIS_OUT(), "\n");

            ObjFunction* fn = AS_FUNCTION(ARRAY_GET(chunk->constants, Value, constant_idx));
            for (int j = 0; j < fn->upvalue_count; j++) {
                int is_local = chunk->code[offset++];
                int index = chunk->code[offset++];
                fprintf(DIS_OUT(), "%04d      |                     %s %d\n",
                        offset - 2, is_local ? "local" : "upvalue", index);
            }
            disassemble_chunk(&fn->chunk, fn->name ? fn->name->chars : "<anon>");
            return offset;
        }
        case OP_GET_UPVALUE:
            return byte_instruction("OP_GET_UPVALUE", chunk, offset);
        case OP_SET_UPVALUE:
            return byte_instruction("OP_SET_UPVALUE", chunk, offset);
        case OP_CLOSE_UPVALUE:
            return simple_instruction("OP_CLOSE_UPVALUE", offset);
        case OP_CLASS: {
            /* OP_CLASS: [opcode][name_idx][field_count][field_name_idx...] */
            uint8_t name_idx = chunk->code[offset + 1];
            uint8_t field_count = chunk->code[offset + 2];
            fprintf(DIS_OUT(), "%-16s %4d '", "OP_CLASS", name_idx);
            value_print(ARRAY_GET(chunk->constants, Value, name_idx), DIS_OUT());
            fprintf(DIS_OUT(), "' (%d fields)\n", field_count);
            return offset + 3 + field_count;
        }
        case OP_GET_PROPERTY:
            return constant_instruction("OP_GET_PROPERTY", chunk, offset);
        case OP_SET_PROPERTY:
            return constant_instruction("OP_SET_PROPERTY", chunk, offset);
        case OP_METHOD_LONG: {
            /* OP_METHOD_LONG: [opcode][hi][lo] */
            int constant_idx = (chunk->code[offset + 1] << 8) | chunk->code[offset + 2];
            fprintf(DIS_OUT(), "%-16s %4d '", "OP_METHOD_LONG", constant_idx);
            value_print(ARRAY_GET(chunk->constants, Value, constant_idx), DIS_OUT());
            fprintf(DIS_OUT(), "'\n");
            return offset + 3;
        }
        case OP_METHOD:
            return constant_instruction("OP_METHOD", chunk, offset);
        case OP_INHERIT:
            return simple_instruction("OP_INHERIT", offset);
        case OP_SUPER_INVOKE: {
            uint8_t name_idx = chunk->code[offset + 1];
            uint8_t parent_idx = chunk->code[offset + 2];
            uint8_t arg_count = chunk->code[offset + 3];
            fprintf(DIS_OUT(), "%-16s %4d '", "OP_SUPER_INVOKE", name_idx);
            value_print(ARRAY_GET(chunk->constants, Value, name_idx), DIS_OUT());
            fprintf(DIS_OUT(), "' via ");
            value_print(ARRAY_GET(chunk->constants, Value, parent_idx), DIS_OUT());
            fprintf(DIS_OUT(), " (%d args)\n", arg_count);
            return offset + 4;
        }
        case OP_TYPE_CHECK:
            return constant_instruction("OP_TYPE_CHECK", chunk, offset);
        case OP_IMPORT: {
            /* OP_IMPORT: [opcode][path_idx][name_count][name_idx...] */
            uint8_t path_idx = chunk->code[offset + 1];
            uint8_t name_count = chunk->code[offset + 2];
            fprintf(DIS_OUT(), "%-16s %4d '", "OP_IMPORT", path_idx);
            value_print(ARRAY_GET(chunk->constants, Value, path_idx), DIS_OUT());
            fprintf(DIS_OUT(), "' (%d names)\n", name_count);
            return offset + 3 + name_count;
        }
        case OP_FOR_INT_INIT: {
            uint8_t var_slot = chunk->code[offset + 1];
            uint8_t end_slot = chunk->code[offset + 2];
            uint16_t jump = (uint16_t)((chunk->code[offset + 3] << 8) | chunk->code[offset + 4]);
            int target = offset + 5 + (int)jump;
            fprintf(DIS_OUT(), "%-16s var=%d end=%d -> %d\n", "OP_FOR_INT_INIT", var_slot, end_slot, target);
            return offset + 5;
        }
        case OP_FOR_INT_STEP: {
            uint8_t var_slot = chunk->code[offset + 1];
            uint16_t jump = (uint16_t)((chunk->code[offset + 2] << 8) | chunk->code[offset + 3]);
            int target = offset + 4 - (int)jump;
            fprintf(DIS_OUT(), "%-16s var=%d -> %d\n", "OP_FOR_INT_STEP", var_slot, target);
            return offset + 4;
        }
        case OP_FOR_RANGE_INIT: {
            uint8_t var_slot = chunk->code[offset + 1];
            uint8_t end_slot = chunk->code[offset + 2];
            uint8_t step_slot = chunk->code[offset + 3];
            uint16_t jump = (uint16_t)((chunk->code[offset + 4] << 8) | chunk->code[offset + 5]);
            int target = offset + 6 + (int)jump;
            fprintf(DIS_OUT(), "%-16s var=%d end=%d step=%d -> %d\n", "OP_FOR_RANGE_INIT", var_slot, end_slot, step_slot, target);
            return offset + 6;
        }
        case OP_FOR_RANGE_STEP: {
            uint8_t var_slot = chunk->code[offset + 1];
            uint8_t step_slot = chunk->code[offset + 2];
            uint16_t jump = (uint16_t)((chunk->code[offset + 3] << 8) | chunk->code[offset + 4]);
            int target = offset + 5 - (int)jump;
            fprintf(DIS_OUT(), "%-16s var=%d step=%d -> %d\n", "OP_FOR_RANGE_STEP", var_slot, step_slot, target);
            return offset + 5;
        }
        case OP_LENGTH:
            return simple_instruction("OP_LENGTH", offset);
        case OP_ARRAY_PUSH:
            return simple_instruction("OP_ARRAY_PUSH", offset);
        case OP_RESULT_NEW:
            return byte_instruction("OP_RESULT_NEW", chunk, offset);
        case OP_MAYBE_NEW:
            return byte_instruction("OP_MAYBE_NEW", chunk, offset);
        case OP_SNAG:
            return simple_instruction("OP_SNAG", offset);
        case OP_OR_ELSE:
            return jump_instruction("OP_OR_ELSE", 1, chunk, offset);
        case OP_RESULT_CHECK:
            return byte_instruction("OP_RESULT_CHECK", chunk, offset);
        case OP_MAYBE_CHECK:
            return byte_instruction("OP_MAYBE_CHECK", chunk, offset);
        case OP_UNWRAP_VARIANT:
            return simple_instruction("OP_UNWRAP_VARIANT", offset);
        case OP_BYTES_NEW:
            return byte_instruction("OP_BYTES_NEW", chunk, offset);
        default:
            fprintf(DIS_OUT(), "Unknown opcode %d\n", instruction);
            return offset + 1;
    }
}

/* ---------- Type-annotated AST dump (parity harness) ---------- */

static const char* ast_kind_name(NodeType t) {
    switch (t) {
        case NODE_PROGRAM:          return "Program";
        case NODE_LITERAL:          return "Literal";
        case NODE_IDENTIFIER:       return "Identifier";
        case NODE_UNARY:            return "Unary";
        case NODE_BINARY:           return "Binary";
        case NODE_CALL:             return "Call";
        case NODE_INDEX:            return "Index";
        case NODE_MEMBER:           return "Member";
        case NODE_GROUPING:         return "Grouping";
        case NODE_CONSTRUCTOR_EXPR: return "ConstructorExpr";
        case NODE_SNAG_EXPR:        return "SnagExpr";
        case NODE_OR_ELSE:          return "OrElse";
        case NODE_TERNARY:          return "Ternary";
        case NODE_EXPRESSION_STMT:  return "ExpressionStmt";
        case NODE_LET_DECL:         return "LetDecl";
        case NODE_MUT_DECL:         return "MutDecl";
        case NODE_ASSIGN:           return "Assign";
        case NODE_BLOCK:            return "Block";
        case NODE_IF:               return "If";
        case NODE_DIG:              return "Dig";
        case NODE_LOOP_RANGE:       return "LoopRange";
        case NODE_LOOP_WHILE:       return "LoopWhile";
        case NODE_LOOP_EACH:        return "LoopEach";
        case NODE_BREAK:            return "Break";
        case NODE_CONTINUE:         return "Continue";
        case NODE_RETURN:           return "Return";
        case NODE_FN_DEF:           return "FnDef";
        case NODE_BREED_DEF:        return "BreedDef";
        case NODE_ENUM_DEF:         return "EnumDef";
        case NODE_PARAM:            return "Param";
        case NODE_TYPE_ANNOTATION:  return "TypeAnnotation";
        case NODE_ARRAY_LITERAL:    return "ArrayLiteral";
        case NODE_DICT_LITERAL:     return "DictLiteral";
        case NODE_SET_LITERAL:      return "SetLiteral";
        case NODE_TUPLE_LITERAL:    return "TupleLiteral";
        case NODE_TUPLE_DESTRUCTURE: return "TupleDestructure";
        case NODE_FSTRING:          return "FString";
        case NODE_RETRIEVE:         return "Retrieve";
    }
    return "Unknown";
}

static void dump_types_walk(const ASTNode* node, int depth);

/* Walk one child if present. */
static void dump_types_child(const ASTNode* node, int depth) {
    if (node != NULL) dump_types_walk(node, depth);
}

static void dump_types_walk(const ASTNode* node, int depth) {
    if (node == NULL) return;
    PepperType ty;
    const char* tn = "<none>";
    if (checker_type_trace_find(node, &ty)) tn = type_name_full(&ty);
    fprintf(stdout, "%*s%s %s\n", depth * 2, "", ast_kind_name(node->type), tn);

    int d = depth + 1;
    switch (node->type) {
        case NODE_PROGRAM:
            for (int i = 0; i < node->program.stmt_count; i++) {
                dump_types_child(node->program.stmts[i], d);
            }
            break;
        case NODE_UNARY:
            dump_types_child(node->unary.operand, d);
            break;
        case NODE_BINARY:
            dump_types_child(node->binary.left, d);
            dump_types_child(node->binary.right, d);
            break;
        case NODE_CALL:
            dump_types_child(node->call.callee, d);
            for (int i = 0; i < node->call.arg_count; i++) {
                dump_types_child(node->call.args[i], d);
            }
            break;
        case NODE_INDEX:
            dump_types_child(node->index_expr.object, d);
            dump_types_child(node->index_expr.index, d);
            break;
        case NODE_MEMBER:
            dump_types_child(node->member.object, d);
            break;
        case NODE_GROUPING:
            dump_types_child(node->grouping.expr, d);
            break;
        case NODE_CONSTRUCTOR_EXPR:
            dump_types_child(node->constructor_expr.payload, d);
            break;
        case NODE_SNAG_EXPR:
            dump_types_child(node->snag_expr.operand, d);
            break;
        case NODE_OR_ELSE:
            dump_types_child(node->or_else.maybe_expr, d);
            dump_types_child(node->or_else.default_expr, d);
            break;
        case NODE_TERNARY:
            dump_types_child(node->ternary.condition, d);
            dump_types_child(node->ternary.then_expr, d);
            dump_types_child(node->ternary.else_expr, d);
            break;
        case NODE_LET_DECL:
        case NODE_MUT_DECL:
            dump_types_child(node->var_decl.type_ann, d);
            dump_types_child(node->var_decl.initializer, d);
            break;
        case NODE_ASSIGN:
            dump_types_child(node->assign.target, d);
            dump_types_child(node->assign.value, d);
            break;
        case NODE_BLOCK:
            for (int i = 0; i < node->block.stmt_count; i++) {
                dump_types_child(node->block.stmts[i], d);
            }
            break;
        case NODE_IF:
            dump_types_child(node->if_stmt.condition, d);
            dump_types_child(node->if_stmt.then_block, d);
            for (int i = 0; i < node->if_stmt.esniff_count; i++) {
                dump_types_child(node->if_stmt.esniff_conditions[i], d);
                dump_types_child(node->if_stmt.esniff_blocks[i], d);
            }
            dump_types_child(node->if_stmt.else_block, d);
            break;
        case NODE_DIG:
            dump_types_child(node->dig_stmt.subject, d);
            for (int i = 0; i < node->dig_stmt.bone_count; i++) {
                if (node->dig_stmt.bone_values[i] != NULL) {
                    for (int v = 0; v < node->dig_stmt.bone_value_counts[i]; v++) {
                        dump_types_child(node->dig_stmt.bone_values[i][v], d);
                    }
                }
                dump_types_child(node->dig_stmt.bone_guards[i], d);
                dump_types_child(node->dig_stmt.bone_bodies[i], d);
            }
            dump_types_child(node->dig_stmt.else_body, d);
            break;
        case NODE_LOOP_RANGE:
            dump_types_child(node->loop_range.start, d);
            dump_types_child(node->loop_range.end, d);
            dump_types_child(node->loop_range.step, d);
            dump_types_child(node->loop_range.body, d);
            break;
        case NODE_LOOP_WHILE:
            dump_types_child(node->loop_while.condition, d);
            dump_types_child(node->loop_while.body, d);
            break;
        case NODE_LOOP_EACH:
            dump_types_child(node->loop_each.iterable, d);
            dump_types_child(node->loop_each.body, d);
            break;
        case NODE_RETURN:
            dump_types_child(node->return_stmt.value, d);
            break;
        case NODE_FN_DEF:
            for (int i = 0; i < node->fn_def.param_count; i++) {
                dump_types_child(node->fn_def.params[i], d);
            }
            dump_types_child(node->fn_def.return_type, d);
            dump_types_child(node->fn_def.body, d);
            break;
        case NODE_BREED_DEF:
            for (int i = 0; i < node->breed_def.member_count; i++) {
                dump_types_child(node->breed_def.members[i], d);
            }
            break;
        case NODE_PARAM:
            dump_types_child(node->param.type_ann, d);
            break;
        case NODE_TYPE_ANNOTATION:
            dump_types_child(node->type_ann.inner_type, d);
            for (int i = 0; i < node->type_ann.fn_param_count; i++) {
                dump_types_child(node->type_ann.fn_param_types[i], d);
            }
            dump_types_child(node->type_ann.fn_return_type, d);
            break;
        case NODE_ARRAY_LITERAL:
        case NODE_TUPLE_LITERAL:
            for (int i = 0; i < node->array_literal.element_count; i++) {
                dump_types_child(node->array_literal.elements[i], d);
            }
            break;
        case NODE_SET_LITERAL:
            for (int i = 0; i < node->set_literal.element_count; i++) {
                dump_types_child(node->set_literal.elements[i], d);
            }
            break;
        case NODE_DICT_LITERAL:
            for (int i = 0; i < node->dict_literal.count; i++) {
                dump_types_child(node->dict_literal.keys[i], d);
                dump_types_child(node->dict_literal.values[i], d);
            }
            break;
        case NODE_TUPLE_DESTRUCTURE:
            dump_types_child(node->tuple_destructure.type_ann, d);
            dump_types_child(node->tuple_destructure.initializer, d);
            break;
        case NODE_EXPRESSION_STMT:
            dump_types_child(node->expr_stmt.expr, d);
            break;
        case NODE_FSTRING:
            for (int i = 0; i < node->fstring.part_count; i++) {
                dump_types_child(node->fstring.parts[i], d);
            }
            break;
        default:
            break;
    }
}

void dump_types_ast(const ASTNode* program) {
    dump_types_walk(program, 0);
}
