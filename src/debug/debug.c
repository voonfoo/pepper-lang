#include "debug/debug.h"
#include "compiler/opcode.h"
#include "vm/value.h"
#include "vm/object.h"
#include <stdio.h>

/* Print a simple instruction (no operands). Returns offset + 1. */
static int simple_instruction(const char* name, int offset) {
    fprintf(stderr, "%s\n", name);
    return offset + 1;
}

/* Print a constant instruction (1-byte operand = constant index). Returns offset + 2. */
static int constant_instruction(const char* name, Chunk* chunk, int offset) {
    uint8_t constant_idx = chunk->code[offset + 1];
    fprintf(stderr, "%-16s %4d '", name, constant_idx);
    value_print(ARRAY_GET(chunk->constants, Value, constant_idx), stderr);
    fprintf(stderr, "'\n");
    return offset + 2;
}

/* Print a long constant instruction (2-byte operand = 16-bit constant index). Returns offset + 3. */
static int constant_long_instruction(const char* name, Chunk* chunk, int offset) {
    uint16_t constant_idx = (uint16_t)((chunk->code[offset + 1] << 8) | chunk->code[offset + 2]);
    fprintf(stderr, "%-16s %4d '", name, constant_idx);
    value_print(ARRAY_GET(chunk->constants, Value, constant_idx), stderr);
    fprintf(stderr, "'\n");
    return offset + 3;
}

/* Print a byte instruction (1-byte operand = slot number). Returns offset + 2. */
static int byte_instruction(const char* name, Chunk* chunk, int offset) {
    uint8_t slot = chunk->code[offset + 1];
    fprintf(stderr, "%-16s %4d\n", name, slot);
    return offset + 2;
}

/* Print a jump instruction (2-byte operand = 16-bit jump offset). Returns offset + 3.
 * sign: +1 for forward jumps, -1 for backward jumps (OP_LOOP). */
static int jump_instruction(const char* name, int sign, Chunk* chunk, int offset) {
    uint16_t jump = (uint16_t)((chunk->code[offset + 1] << 8) | chunk->code[offset + 2]);
    int target = offset + 3 + sign * (int)jump;
    fprintf(stderr, "%-16s %4d -> %d\n", name, offset, target);
    return offset + 3;
}

/* Print an invoke instruction (constant name + 1-byte arg count). Returns offset + 3. */
static int invoke_instruction(const char* name, Chunk* chunk, int offset) {
    uint8_t constant_idx = chunk->code[offset + 1];
    uint8_t arg_count = chunk->code[offset + 2];
    fprintf(stderr, "%-16s (%d args) %4d '", name, arg_count, constant_idx);
    value_print(ARRAY_GET(chunk->constants, Value, constant_idx), stderr);
    fprintf(stderr, "'\n");
    return offset + 3;
}

/* Print a long invoke instruction (16-bit constant name + 1-byte arg count). Returns offset + 4. */
static int invoke_long_instruction(const char* name, Chunk* chunk, int offset) {
    int constant_idx = (chunk->code[offset + 1] << 8) | chunk->code[offset + 2];
    uint8_t arg_count = chunk->code[offset + 3];
    fprintf(stderr, "%-16s (%d args) %4d '", name, arg_count, constant_idx);
    value_print(ARRAY_GET(chunk->constants, Value, constant_idx), stderr);
    fprintf(stderr, "'\n");
    return offset + 4;
}

void disassemble_chunk(Chunk* chunk, const char* name) {
    fprintf(stderr, "== %s ==\n", name);

    int offset = 0;
    while (offset < chunk->count) {
        offset = disassemble_instruction(chunk, offset);
    }
}

int disassemble_instruction(Chunk* chunk, int offset) {
    /* Print offset (4-digit zero-padded). */
    fprintf(stderr, "%04d ", offset);

    /* Print line number (or | for same line as previous). */
    if (offset > 0 && chunk->lines[offset] == chunk->lines[offset - 1]) {
        fprintf(stderr, "   | ");
    } else {
        fprintf(stderr, "%4d ", chunk->lines[offset]);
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
            fprintf(stderr, "%-16s %4d '", "OP_DEFINE_GLOBAL", name_idx);
            value_print(ARRAY_GET(chunk->constants, Value, name_idx), stderr);
            fprintf(stderr, "' %s\n", is_mutable ? "mut" : "let");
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
            fprintf(stderr, "%-16s count=%d type=%d\n", "OP_ARRAY_NEW", count, type_hint);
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
        case OP_CLOSURE: {
            offset++;
            uint8_t constant_idx = chunk->code[offset++];
            fprintf(stderr, "%-16s %4d ", "OP_CLOSURE", constant_idx);
            value_print(ARRAY_GET(chunk->constants, Value, constant_idx), stderr);
            fprintf(stderr, "\n");

            ObjFunction* fn = AS_FUNCTION(ARRAY_GET(chunk->constants, Value, constant_idx));
            for (int j = 0; j < fn->upvalue_count; j++) {
                int is_local = chunk->code[offset++];
                int index = chunk->code[offset++];
                fprintf(stderr, "%04d      |                     %s %d\n",
                        offset - 2, is_local ? "local" : "upvalue", index);
            }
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
            fprintf(stderr, "%-16s %4d '", "OP_CLASS", name_idx);
            value_print(ARRAY_GET(chunk->constants, Value, name_idx), stderr);
            fprintf(stderr, "' (%d fields)\n", field_count);
            return offset + 3 + field_count;
        }
        case OP_GET_PROPERTY:
            return constant_instruction("OP_GET_PROPERTY", chunk, offset);
        case OP_SET_PROPERTY:
            return constant_instruction("OP_SET_PROPERTY", chunk, offset);
        case OP_METHOD:
            return constant_instruction("OP_METHOD", chunk, offset);
        case OP_INHERIT:
            return simple_instruction("OP_INHERIT", offset);
        case OP_SUPER_INVOKE: {
            uint8_t name_idx = chunk->code[offset + 1];
            uint8_t parent_idx = chunk->code[offset + 2];
            uint8_t arg_count = chunk->code[offset + 3];
            fprintf(stderr, "%-16s %4d '", "OP_SUPER_INVOKE", name_idx);
            value_print(ARRAY_GET(chunk->constants, Value, name_idx), stderr);
            fprintf(stderr, "' via ");
            value_print(ARRAY_GET(chunk->constants, Value, parent_idx), stderr);
            fprintf(stderr, " (%d args)\n", arg_count);
            return offset + 4;
        }
        case OP_TYPE_CHECK:
            return constant_instruction("OP_TYPE_CHECK", chunk, offset);
        case OP_IMPORT: {
            /* OP_IMPORT: [opcode][path_idx][name_count][name_idx...] */
            uint8_t path_idx = chunk->code[offset + 1];
            uint8_t name_count = chunk->code[offset + 2];
            fprintf(stderr, "%-16s %4d '", "OP_IMPORT", path_idx);
            value_print(ARRAY_GET(chunk->constants, Value, path_idx), stderr);
            fprintf(stderr, "' (%d names)\n", name_count);
            return offset + 3 + name_count;
        }
        case OP_FOR_INT_INIT: {
            uint8_t var_slot = chunk->code[offset + 1];
            uint8_t end_slot = chunk->code[offset + 2];
            uint16_t jump = (uint16_t)((chunk->code[offset + 3] << 8) | chunk->code[offset + 4]);
            int target = offset + 5 + (int)jump;
            fprintf(stderr, "%-16s var=%d end=%d -> %d\n", "OP_FOR_INT_INIT", var_slot, end_slot, target);
            return offset + 5;
        }
        case OP_FOR_INT_STEP: {
            uint8_t var_slot = chunk->code[offset + 1];
            uint16_t jump = (uint16_t)((chunk->code[offset + 2] << 8) | chunk->code[offset + 3]);
            int target = offset + 4 - (int)jump;
            fprintf(stderr, "%-16s var=%d -> %d\n", "OP_FOR_INT_STEP", var_slot, target);
            return offset + 4;
        }
        case OP_FOR_RANGE_INIT: {
            uint8_t var_slot = chunk->code[offset + 1];
            uint8_t end_slot = chunk->code[offset + 2];
            uint8_t step_slot = chunk->code[offset + 3];
            uint16_t jump = (uint16_t)((chunk->code[offset + 4] << 8) | chunk->code[offset + 5]);
            int target = offset + 6 + (int)jump;
            fprintf(stderr, "%-16s var=%d end=%d step=%d -> %d\n", "OP_FOR_RANGE_INIT", var_slot, end_slot, step_slot, target);
            return offset + 6;
        }
        case OP_FOR_RANGE_STEP: {
            uint8_t var_slot = chunk->code[offset + 1];
            uint8_t step_slot = chunk->code[offset + 2];
            uint16_t jump = (uint16_t)((chunk->code[offset + 3] << 8) | chunk->code[offset + 4]);
            int target = offset + 5 - (int)jump;
            fprintf(stderr, "%-16s var=%d step=%d -> %d\n", "OP_FOR_RANGE_STEP", var_slot, step_slot, target);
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
        default:
            fprintf(stderr, "Unknown opcode %d\n", instruction);
            return offset + 1;
    }
}
