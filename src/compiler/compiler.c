#include "compiler/compiler.h"
#include "compiler/opcode.h"
#include "vm/value.h"
#include "vm/object.h"
#include "lexer/token.h"
#include "parser/ast.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <math.h>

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
    if (index > UINT16_MAX) {
        c->had_error = true;
        fprintf(stderr, "error: too many constants in one function (limit %d)\n", UINT16_MAX);
        return;
    }
    if (index <= UINT8_MAX) {
        emit_bytes(c, OP_CONSTANT, (uint8_t)index, line, col);
    } else {
        emit_byte(c, OP_CONSTANT_LONG, line, col);
        emit_byte(c, (uint8_t)((index >> 8) & 0xFF), line, col);
        emit_byte(c, (uint8_t)(index & 0xFF), line, col);
    }
}

/* Emit a constant-pool index as a single-byte operand, guarding against the
 * silent 8-bit truncation that would otherwise resolve an unrelated constant
 * once a function's pool exceeds 255 entries. */
static void emit_cidx(Compiler* c, int index, int line, int col) {
    if (index > UINT8_MAX) {
        c->had_error = true;
        fprintf(stderr, "error: too many named constants in one function (limit 256)\n");
        emit_byte(c, 0, line, col);
        return;
    }
    emit_byte(c, (uint8_t)index, line, col);
}

/* Validate a count/arity that must fit in a single-byte operand. Records a
 * compile error and returns 0 on overflow so the VM never sees a wrapped count. */
static uint8_t guard_u8_count(Compiler* c, int count, const char* what) {
    if (count < 0 || count > UINT8_MAX) {
        c->had_error = true;
        fprintf(stderr, "error: too many %s (limit %d)\n", what, UINT8_MAX);
        return 0;
    }
    return (uint8_t)count;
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

/* ---------- Breed field registry (for named-arg reordering) ---------- */

/* Simple registry so the compiler knows field declaration order for each breed.
 * Stored as a linked list in the top-level compiler. */
typedef struct BreedFieldInfo {
    const char* breed_name;
    int breed_name_len;
    const char** field_names;    /* Array of field name pointers */
    int* field_name_lens;        /* Array of field name lengths */
    int field_count;
    struct BreedFieldInfo* next;
} BreedFieldInfo;

/* Global breed registry (set during compilation of top-level program) */
static BreedFieldInfo* breed_registry = NULL;

/* REPL mode flag: when true, top-level expression statements keep their
 * value on the stack (no OP_POP) so the REPL can display the result. */
static bool compiler_repl_mode = false;

/* ---- CompilerGlobals persistent state ---- */

void compiler_globals_init(CompilerGlobals* cg) {
    cg->entries = NULL;
    cg->count = 0;
    cg->capacity = 0;
}

void compiler_globals_free(CompilerGlobals* cg) {
    free(cg->entries);
    cg->entries = NULL;
    cg->count = 0;
    cg->capacity = 0;
}

static void add_compiler_global(CompilerGlobals* cg, const char* name, int name_len, bool is_mutable) {
    if (cg->count >= cg->capacity) {
        int new_cap = cg->capacity < 8 ? 8 : cg->capacity * 2;
        cg->entries = realloc(cg->entries, sizeof(CompilerGlobal) * (size_t)new_cap);
        cg->capacity = new_cap;
    }
    cg->entries[cg->count].name = name;
    cg->entries[cg->count].name_len = name_len;
    cg->entries[cg->count].is_mutable = is_mutable;
    cg->count++;
}

void compiler_globals_preregister_natives(CompilerGlobals* cg) {
    /* Only "input" is registered via define_native() in the VM.
     * bark is a dedicated opcode (OP_BARK), not a global. */
    add_compiler_global(cg, "input", 5, false);
}

/* Find a global in the committed CompilerGlobals list. Returns NULL if not found. */
static CompilerGlobal* find_compiler_global(CompilerGlobals* cg, const char* name, int name_len) {
    for (int i = 0; i < cg->count; i++) {
        if (cg->entries[i].name_len == name_len &&
            memcmp(cg->entries[i].name, name, (size_t)name_len) == 0) {
            return &cg->entries[i];
        }
    }
    return NULL;
}

/* ---- Pending globals (atomic commit) ---- */

/* Find a global in the pending list. Returns NULL if not found. */
static CompilerGlobal* find_pending_global(Compiler* c, const char* name, int name_len) {
    for (int i = 0; i < c->pending_count; i++) {
        if (c->pending_globals[i].name_len == name_len &&
            memcmp(c->pending_globals[i].name, name, (size_t)name_len) == 0) {
            return &c->pending_globals[i];
        }
    }
    return NULL;
}

static void stage_pending_global(Compiler* c, const char* name, int name_len, bool is_mutable) {
    /* If already pending (redefinition in same input), update mutability */
    CompilerGlobal* existing = find_pending_global(c, name, name_len);
    if (existing != NULL) {
        existing->is_mutable = is_mutable;
        return;
    }
    if (c->pending_count >= c->pending_capacity) {
        int new_cap = c->pending_capacity < 8 ? 8 : c->pending_capacity * 2;
        c->pending_globals = realloc(c->pending_globals, sizeof(CompilerGlobal) * (size_t)new_cap);
        c->pending_capacity = new_cap;
    }
    c->pending_globals[c->pending_count].name = name;
    c->pending_globals[c->pending_count].name_len = name_len;
    c->pending_globals[c->pending_count].is_mutable = is_mutable;
    c->pending_count++;
}

/* Find a global in either pending or committed lists. Pending checked first. */
static CompilerGlobal* find_global_any(Compiler* c, const char* name, int name_len) {
    CompilerGlobal* g = find_pending_global(c, name, name_len);
    if (g != NULL) return g;
    if (c->repl_globals != NULL) {
        return find_compiler_global(c->repl_globals, name, name_len);
    }
    return NULL;
}

/* Commit pending globals to the persistent list (called on success). */
static void commit_pending_globals(Compiler* c) {
    if (c->repl_globals == NULL) return;
    for (int i = 0; i < c->pending_count; i++) {
        /* If already committed (redefinition across inputs), update mutability */
        CompilerGlobal* existing = find_compiler_global(
            c->repl_globals,
            c->pending_globals[i].name,
            c->pending_globals[i].name_len);
        if (existing != NULL) {
            existing->is_mutable = c->pending_globals[i].is_mutable;
            continue;
        }
        add_compiler_global(c->repl_globals,
                            c->pending_globals[i].name,
                            c->pending_globals[i].name_len,
                            c->pending_globals[i].is_mutable);
    }
    free(c->pending_globals);
    c->pending_globals = NULL;
    c->pending_count = 0;
    c->pending_capacity = 0;
}

/* Discard pending globals (called on error). */
static void discard_pending_globals(Compiler* c) {
    free(c->pending_globals);
    c->pending_globals = NULL;
    c->pending_count = 0;
    c->pending_capacity = 0;
}

static void register_breed_fields(const char* name, int name_len,
                                   const char** field_names, int* field_name_lens,
                                   int field_count) {
    BreedFieldInfo* info = malloc(sizeof(BreedFieldInfo));
    if (info == NULL) return;
    info->breed_name = name;
    info->breed_name_len = name_len;
    info->field_names = field_names;
    info->field_name_lens = field_name_lens;
    info->field_count = field_count;
    info->next = breed_registry;
    breed_registry = info;
}

static BreedFieldInfo* find_breed_fields(const char* name, int name_len) {
    for (BreedFieldInfo* info = breed_registry; info != NULL; info = info->next) {
        if (info->breed_name_len == name_len &&
            memcmp(info->breed_name, name, (size_t)name_len) == 0) {
            return info;
        }
    }
    return NULL;
}

static void free_breed_registry(void) {
    BreedFieldInfo* info = breed_registry;
    while (info != NULL) {
        BreedFieldInfo* next = info->next;
        free(info->field_names);
        free(info->field_name_lens);
        free(info);
        info = next;
    }
    breed_registry = NULL;
}

/* ---------- Function defaults registry (for call-site default filling) ---------- */

typedef struct FunctionDefaultsInfo {
    const char* name;
    int name_len;
    bool owns_name;         /* If true, name was malloc'd and should be freed */
    int param_count;
    int required_count;
    ASTNode** defaults;     /* Parallel array: NODE_LITERAL or NULL */
    Token* param_names;     /* Parameter name tokens for named arg resolution */
    struct FunctionDefaultsInfo* next;
} FunctionDefaultsInfo;

static FunctionDefaultsInfo* fn_defaults_registry = NULL;

static void register_function_defaults(const char* name, int name_len,
                                        bool owns_name,
                                        int param_count, int required_count,
                                        ASTNode** defaults, Token* param_names) {
    FunctionDefaultsInfo* info = malloc(sizeof(FunctionDefaultsInfo));
    if (info == NULL) return;
    info->name = name;
    info->name_len = name_len;
    info->owns_name = owns_name;
    info->param_count = param_count;
    info->required_count = required_count;

    /* Deep-copy defaults array so nodes survive arena destruction in REPL mode.
     * Default nodes are NODE_LITERAL whose data (Token value) is a plain struct,
     * so a shallow copy of each ASTNode is sufficient. */
    if (defaults != NULL && param_count > 0) {
        ASTNode** heap_defaults = malloc(sizeof(ASTNode*) * (size_t)param_count);
        for (int i = 0; i < param_count; i++) {
            if (defaults[i] != NULL) {
                heap_defaults[i] = malloc(sizeof(ASTNode));
                *heap_defaults[i] = *defaults[i];
            } else {
                heap_defaults[i] = NULL;
            }
        }
        info->defaults = heap_defaults;
    } else {
        info->defaults = NULL;
    }

    info->param_names = param_names;
    info->next = fn_defaults_registry;
    fn_defaults_registry = info;
}

static FunctionDefaultsInfo* find_function_defaults(const char* name, int name_len) {
    for (FunctionDefaultsInfo* info = fn_defaults_registry; info != NULL; info = info->next) {
        if (info->name_len == name_len &&
            memcmp(info->name, name, (size_t)name_len) == 0) {
            return info;
        }
    }
    return NULL;
}

static FunctionDefaultsInfo* find_method_defaults(const char* method_name, int method_name_len) {
    /* Search for any entry whose key ends with ".methodName" */
    for (FunctionDefaultsInfo* info = fn_defaults_registry; info != NULL; info = info->next) {
        /* Check if name contains a dot and the part after is the method name */
        if (info->name_len > method_name_len + 1) {
            int dot_pos = info->name_len - method_name_len - 1;
            if (info->name[dot_pos] == '.' &&
                memcmp(info->name + dot_pos + 1, method_name, (size_t)method_name_len) == 0) {
                return info;
            }
        }
    }
    return NULL;
}

static void free_fn_defaults_registry(void) {
    FunctionDefaultsInfo* info = fn_defaults_registry;
    while (info != NULL) {
        FunctionDefaultsInfo* next = info->next;
        if (info->owns_name) free((void*)info->name);
        /* Free deep-copied default nodes */
        if (info->defaults != NULL) {
            for (int i = 0; i < info->param_count; i++) {
                free(info->defaults[i]);
            }
            free(info->defaults);
        }
        free(info->param_names);
        free(info);
        info = next;
    }
    fn_defaults_registry = NULL;
}

/* ---------- Forward declarations ---------- */

static void emit_node(Compiler* c, ASTNode* node);

/* ---------- Escape sequence processing ---------- */

/* Encode a Unicode codepoint as UTF-8 into buf. Returns number of bytes written.
 * Uses unsigned char intermediary to avoid MSVC C4310 (signed truncation). */
static int encode_utf8(uint32_t codepoint, char* buf) {
    if (codepoint <= 0x7F) {
        buf[0] = (char)(unsigned char)codepoint;
        return 1;
    } else if (codepoint <= 0x7FF) {
        buf[0] = (char)(unsigned char)(0xC0 | (codepoint >> 6));
        buf[1] = (char)(unsigned char)(0x80 | (codepoint & 0x3F));
        return 2;
    } else if (codepoint <= 0xFFFF) {
        buf[0] = (char)(unsigned char)(0xE0 | (codepoint >> 12));
        buf[1] = (char)(unsigned char)(0x80 | ((codepoint >> 6) & 0x3F));
        buf[2] = (char)(unsigned char)(0x80 | (codepoint & 0x3F));
        return 3;
    } else if (codepoint <= 0x10FFFF) {
        buf[0] = (char)(unsigned char)(0xF0 | (codepoint >> 18));
        buf[1] = (char)(unsigned char)(0x80 | ((codepoint >> 12) & 0x3F));
        buf[2] = (char)(unsigned char)(0x80 | ((codepoint >> 6) & 0x3F));
        buf[3] = (char)(unsigned char)(0x80 | (codepoint & 0x3F));
        return 4;
    }
    /* Invalid codepoint — use replacement character U+FFFD */
    buf[0] = (char)(unsigned char)0xEF;
    buf[1] = (char)(unsigned char)0xBF;
    buf[2] = (char)(unsigned char)0xBD;
    return 3;
}

static int hex_digit_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 0;
}

/* Process escape sequences in src (length src_len). Returns a malloc'd
 * buffer with processed content. Sets *out_len to the result length. */
static char* process_escapes(const char* src, int src_len, int* out_len) {
    /* Worst case: same size as input (escapes only shrink). UTF-8 can expand
     * \uXXXX (6 chars) to at most 3 bytes, so still no growth. */
    char* buf = malloc((size_t)src_len + 1);
    if (!buf) { *out_len = 0; return NULL; }

    int j = 0;
    for (int i = 0; i < src_len; i++) {
        if (src[i] == '\\' && i + 1 < src_len) {
            char esc = src[i + 1];
            switch (esc) {
                case 'n':  buf[j++] = '\n'; i++; break;
                case 't':  buf[j++] = '\t'; i++; break;
                case '\\': buf[j++] = '\\'; i++; break;
                case '"':  buf[j++] = '"';  i++; break;
                case '0':  buf[j++] = '\0'; i++; break;
                case 'r':  buf[j++] = '\r'; i++; break;
                case 'u': {
                    /* \uXXXX — 4 hex digits */
                    if (i + 5 < src_len) {
                        uint32_t cp = 0;
                        for (int k = 0; k < 4; k++)
                            cp = (cp << 4) | (uint32_t)hex_digit_val(src[i + 2 + k]);
                        j += encode_utf8(cp, buf + j);
                        i += 5; /* skip \uXXXX */
                    } else {
                        buf[j++] = src[i]; /* copy literally if malformed */
                    }
                    break;
                }
                case 'U': {
                    /* \UXXXXXXXX — 8 hex digits */
                    if (i + 9 < src_len) {
                        uint32_t cp = 0;
                        for (int k = 0; k < 8; k++)
                            cp = (cp << 4) | (uint32_t)hex_digit_val(src[i + 2 + k]);
                        j += encode_utf8(cp, buf + j);
                        i += 9; /* skip \UXXXXXXXX */
                    } else {
                        buf[j++] = src[i]; /* copy literally if malformed */
                    }
                    break;
                }
                default:
                    /* Unrecognized escape — copy literally (lexer should have caught this) */
                    buf[j++] = src[i];
                    break;
            }
        } else {
            buf[j++] = src[i];
        }
    }
    buf[j] = '\0';
    *out_len = j;
    return buf;
}

/* ---------- Expression compilation ---------- */

/* Parse an integer literal lexeme [start, start+len) with an explicit base,
 * honoring 0x / 0b prefixes and rejecting octal-via-leading-zero, malformed
 * trailing characters, and out-of-range values. strtoll with base 0 cannot be
 * used: it silently treats 0b... as 0 and 0NNN as octal. */
static int64_t parse_int_literal(Compiler* c, const char* start, int len,
                                 int line, bool* ok) {
    *ok = true;
    int base = 10;
    const char* p = start;
    const char* end_lex = start + len;
    if (len > 2 && start[0] == '0' && (start[1] == 'x' || start[1] == 'X')) {
        base = 16; p = start + 2;
    } else if (len > 2 && start[0] == '0' && (start[1] == 'b' || start[1] == 'B')) {
        base = 2; p = start + 2;
    }

    char* endptr = NULL;
    errno = 0;
    long long v = strtoll(p, &endptr, base);
    if (errno == ERANGE || endptr != end_lex) {
        c->had_error = true;
        fprintf(stderr, "error: integer literal out of range or malformed at line %d\n", line);
        *ok = false;
        return 0;
    }
    return (int64_t)v;
}

static void emit_literal(Compiler* c, ASTNode* node) {
    Token val = node->literal.value;
    int line = node->line;
    int col = node->column;

    switch (val.type) {
        case TOKEN_INT_LITERAL: {
            bool ok;
            int64_t n = parse_int_literal(c, val.start, val.length, line, &ok);
            if (ok) emit_constant(c, INT_VAL(n), line, col);
            break;
        }
        case TOKEN_FLOAT_LITERAL: {
            errno = 0;
            double d = strtod(val.start, NULL);
            if (errno == ERANGE && (d == HUGE_VAL || d == -HUGE_VAL)) {
                c->had_error = true;
                fprintf(stderr, "error: float literal out of range at line %d\n", line);
                break;
            }
            emit_constant(c, FLOAT_VAL(d), line, col);
            break;
        }
        case TOKEN_STRING: {
            /* Skip the surrounding quotes, then process escape sequences */
            int processed_len;
            char* processed = process_escapes(val.start + 1, val.length - 2, &processed_len);
            ObjString* s = copy_string(processed, processed_len);
            free(processed);
            emit_constant(c, OBJ_VAL(s), line, col);
            break;
        }
        case TOKEN_RAW_STRING: {
            /* Raw string: r"..." -- skip the r" prefix and trailing " (no escape processing) */
            ObjString* s = copy_string(val.start + 2, val.length - 3);
            emit_constant(c, OBJ_VAL(s), line, col);
            break;
        }
        case TOKEN_MULTILINE_STRING: {
            /* Triple-quoted string: """...""" -- skip delimiters, process escapes */
            int processed_len;
            char* processed = process_escapes(val.start + 3, val.length - 6, &processed_len);
            ObjString* s = copy_string(processed, processed_len);
            free(processed);
            emit_constant(c, OBJ_VAL(s), line, col);
            break;
        }
        case TOKEN_TRUE:
            emit_byte(c, OP_TRUE, line, col);
            break;
        case TOKEN_FALSE:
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
        case TOKEN_TILDE:
            emit_byte(c, OP_BIT_NOT, line, col);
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
        case TOKEN_AMP:           emit_byte(c, OP_BIT_AND, line, col); break;
        case TOKEN_PIPE:          emit_byte(c, OP_BIT_OR, line, col); break;
        case TOKEN_CARET:         emit_byte(c, OP_BIT_XOR, line, col); break;
        case TOKEN_SHL:           emit_byte(c, OP_SHL, line, col); break;
        case TOKEN_SHR:           emit_byte(c, OP_SHR, line, col); break;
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

/* Check if identifier is a known native built-in function (registered in VM globals). */
static bool is_native_builtin(const char* name, int length) {
    return (length == 5 && memcmp(name, "input", 5) == 0);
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

    /* REPL mode: check pending + committed globals */
    if (c->repl_globals != NULL) {
        CompilerGlobal* g = find_global_any(c, name.start, name.length);
        if (g != NULL) {
            ObjString* str = copy_string(name.start, name.length);
            int idx = chunk_add_constant(current_chunk(c), OBJ_VAL(str));
            emit_bytes(c, OP_GET_GLOBAL, (uint8_t)idx, node->line, node->column);
            return;
        }
    }

    /* Script mode: check hardcoded native builtins (unchanged path) */
    if (c->repl_globals == NULL && is_native_builtin(name.start, name.length)) {
        ObjString* str = copy_string(name.start, name.length);
        int idx = chunk_add_constant(current_chunk(c), OBJ_VAL(str));
        emit_bytes(c, OP_GET_GLOBAL, (uint8_t)idx, node->line, node->column);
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

static void emit_matrix_literal(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;
    int row_count = node->array_literal.element_count;
    int col_count = node->array_literal.elements[0]->array_literal.element_count;

    /* Emit all elements in row-major order */
    for (int r = 0; r < row_count; r++) {
        ASTNode* row = node->array_literal.elements[r];
        for (int ci = 0; ci < col_count; ci++) {
            emit_node(c, row->array_literal.elements[ci]);
        }
    }

    /* Emit: OP_MATRIX_NEW, mode=4 (literal), rows_byte, cols_byte */
    emit_byte(c, OP_MATRIX_NEW, line, col);
    emit_byte(c, 4, line, col);  /* mode 4 = literal */
    emit_byte(c, (uint8_t)row_count, line, col);
    emit_byte(c, (uint8_t)col_count, line, col);
}

static void emit_var_decl(Compiler* c, ASTNode* node) {
    /* Check for matrix literal: let m: matrix = [[...], [...]] */
    if (node->var_decl.type_ann != NULL &&
        node->var_decl.type_ann->type_ann.name.type == TOKEN_MATRIX_TYPE &&
        node->var_decl.initializer != NULL &&
        node->var_decl.initializer->type == NODE_ARRAY_LITERAL) {
        emit_matrix_literal(c, node->var_decl.initializer);
    } else {
        /* Compile the initializer -- its value ends up on stack at the local's slot */
        emit_node(c, node->var_decl.initializer);
    }

    if (c->scope_depth == 0 && c->repl_globals != NULL) {
        /* REPL top-level: define as global instead of local */
        Token name = node->var_decl.name;
        ObjString* name_str = copy_string(name.start, name.length);
        int name_idx = chunk_add_constant(current_chunk(c), OBJ_VAL(name_str));
        emit_byte(c, OP_DEFINE_GLOBAL, node->line, node->column);
        emit_cidx(c, name_idx, node->line, node->column);
        emit_byte(c, node->var_decl.is_mutable ? 1 : 0, node->line, node->column);
        stage_pending_global(c, name_str->chars, name_str->length, node->var_decl.is_mutable);
    } else {
        add_local(c, node->var_decl.name, node->var_decl.is_mutable);
    }
}

static void emit_assign(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;

    /* Member assignment: obj.field = val */
    if (node->assign.target != NULL &&
        node->assign.target->type == NODE_MEMBER) {
        /* Emit the object */
        emit_node(c, node->assign.target->member.object);
        /* Emit the value */
        emit_node(c, node->assign.value);
        /* Emit OP_SET_PROPERTY with field name constant */
        Token field_name = node->assign.target->member.name;
        ObjString* name_str = copy_string(field_name.start, field_name.length);
        int name_idx = chunk_add_constant(current_chunk(c), OBJ_VAL(name_str));
        emit_bytes(c, OP_SET_PROPERTY, (uint8_t)name_idx, line, col);
        /* Pop the result (assignment is a statement) */
        emit_byte(c, OP_POP, line, col);
        return;
    }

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

    /* Find the local, upvalue, or global */
    ASTNode* target = node->assign.target;
    Token name = target->identifier.name;
    int slot = resolve_local(c, &name);
    if (slot != -1) {
        emit_bytes(c, OP_SET_LOCAL, (uint8_t)slot, line, col);
    } else {
        int upvalue = resolve_upvalue(c, &name);
        if (upvalue != -1) {
            emit_bytes(c, OP_SET_UPVALUE, (uint8_t)upvalue, line, col);
        } else if (c->repl_globals != NULL) {
            /* REPL mode: check pending + committed globals */
            CompilerGlobal* g = find_global_any(c, name.start, name.length);
            if (g != NULL) {
                if (!g->is_mutable) {
                    c->had_error = true;
                    fprintf(stderr, "error: cannot assign to immutable variable '%.*s' at line %d\n",
                            name.length, name.start, line);
                    return;
                }
                ObjString* str = copy_string(name.start, name.length);
                int idx = chunk_add_constant(current_chunk(c), OBJ_VAL(str));
                emit_bytes(c, OP_SET_GLOBAL, (uint8_t)idx, line, col);
            } else {
                c->had_error = true;
                fprintf(stderr, "error: undefined variable '%.*s' at line %d\n",
                        name.length, name.start, line);
                return;
            }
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
    if (node->if_stmt.esniff_count > 254) {
        c->had_error = true;
        fprintf(stderr, "error: too many esniff branches in one chain (limit 254)\n");
        return;
    }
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

/* ---------- Pattern matching: dig/bone ---------- */

static void emit_dig(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;

    /* Open outer scope for the hidden subject local */
    begin_scope(c);

    /* Evaluate subject expression and store in hidden local */
    emit_node(c, node->dig_stmt.subject);
    Token dig_tmp;
    memset(&dig_tmp, 0, sizeof(Token));
    dig_tmp.start = "$dig";
    dig_tmp.length = 4;
    dig_tmp.line = line;
    dig_tmp.column = col;
    add_local(c, dig_tmp, false);  /* immutable hidden local */
    int subject_slot = c->local_count - 1;

    /* Track end-of-chain jumps (same pattern as emit_if) */
    if (node->dig_stmt.bone_count > 255) {
        c->had_error = true;
        fprintf(stderr, "error: too many bone arms in one dig (limit 255)\n");
        return;
    }
    int end_jumps[256];
    int end_jump_count = 0;

    for (int i = 0; i < node->dig_stmt.bone_count; i++) {
        switch (node->dig_stmt.bone_kinds[i]) {

            case BONE_VALUE: {
                /* Multi-value OR chain: bone 1, 2, 3: */
                int count = node->dig_stmt.bone_value_counts[i];
                if (count > 64) {
                    c->had_error = true;
                    fprintf(stderr, "error: too many values in one bone arm (limit 64)\n");
                    return;
                }
                int arm_body_jumps[64];
                int arm_body_count = 0;

                for (int v = 0; v < count; v++) {
                    /* Push subject copy and literal, compare */
                    emit_bytes(c, OP_GET_LOCAL, (uint8_t)subject_slot, line, col);
                    emit_node(c, node->dig_stmt.bone_values[i][v]);
                    emit_byte(c, OP_EQUAL, line, col);

                    if (v < count - 1) {
                        /* Not the last value: if true, jump to arm body */
                        int false_jump = emit_jump(c, OP_JUMP_IF_FALSE, line, col);
                        emit_byte(c, OP_POP, line, col);  /* pop true */
                        arm_body_jumps[arm_body_count++] = emit_jump(c, OP_JUMP, line, col);
                        patch_jump(c, false_jump);
                        emit_byte(c, OP_POP, line, col);  /* pop false */
                    } else {
                        /* Last value: if false, jump to next arm */
                        int false_jump = emit_jump(c, OP_JUMP_IF_FALSE, line, col);
                        emit_byte(c, OP_POP, line, col);  /* pop true */

                        /* Patch all early-match jumps to here (arm body start) */
                        for (int j = 0; j < arm_body_count; j++) {
                            patch_jump(c, arm_body_jumps[j]);
                        }

                        /* Arm body */
                        emit_block(c, node->dig_stmt.bone_bodies[i]);
                        end_jumps[end_jump_count++] = emit_jump(c, OP_JUMP, line, col);

                        /* Patch false jump to here (next arm or else) */
                        patch_jump(c, false_jump);
                        emit_byte(c, OP_POP, line, col);  /* pop false */
                    }
                }
                break;
            }

            case BONE_TYPE: {
                /* Type check: push subject, OP_TYPE_CHECK with type name constant */
                emit_bytes(c, OP_GET_LOCAL, (uint8_t)subject_slot, line, col);

                Token type_tok = node->dig_stmt.bone_type_names[i];
                ObjString* type_str = copy_string(type_tok.start, type_tok.length);
                int type_idx = chunk_add_constant(current_chunk(c), OBJ_VAL(type_str));
                emit_bytes(c, OP_TYPE_CHECK, (uint8_t)type_idx, line, col);

                int false_jump = emit_jump(c, OP_JUMP_IF_FALSE, line, col);
                emit_byte(c, OP_POP, line, col);  /* pop true */

                /* Optional type binding with 'as' */
                Token binding = node->dig_stmt.bone_binding_names[i];
                if (binding.length > 0) {
                    begin_scope(c);
                    /* Push subject copy and bind as local */
                    emit_bytes(c, OP_GET_LOCAL, (uint8_t)subject_slot, line, col);
                    add_local(c, binding, false);  /* immutable */

                    emit_block(c, node->dig_stmt.bone_bodies[i]);
                    end_scope(c, line, col);
                } else {
                    emit_block(c, node->dig_stmt.bone_bodies[i]);
                }

                end_jumps[end_jump_count++] = emit_jump(c, OP_JUMP, line, col);

                patch_jump(c, false_jump);
                emit_byte(c, OP_POP, line, col);  /* pop false */
                break;
            }

            case BONE_BINDING: {
                if (node->dig_stmt.bone_guards[i] != NULL) {
                    /*
                     * Binding with guard -- TWO cleanup paths needed.
                     *
                     * Bytecode:
                     *   GET_LOCAL(subject_slot)     ; push subject copy
                     *   [binding added as local]    ; compiler tracks it
                     *   ... compile guard ...
                     *   JUMP_IF_FALSE(cleanup)
                     *   POP                         ; pop guard true
                     *   ... arm body (emit_block opens its own scope) ...
                     *   POP                         ; pop binding (end_scope)
                     *   JUMP(end)
                     *   cleanup:
                     *   POP                         ; pop guard false
                     *   POP                         ; pop binding value
                     */

                    begin_scope(c);

                    /* Push subject and bind */
                    emit_bytes(c, OP_GET_LOCAL, (uint8_t)subject_slot, line, col);
                    add_local(c, node->dig_stmt.bone_binding_names[i], false);

                    /* Compile guard */
                    emit_node(c, node->dig_stmt.bone_guards[i]);
                    int guard_fail = emit_jump(c, OP_JUMP_IF_FALSE, line, col);
                    emit_byte(c, OP_POP, line, col);  /* pop true */

                    /* Guard passed -- emit arm body and close scope normally */
                    emit_block(c, node->dig_stmt.bone_bodies[i]);
                    end_scope(c, line, col);  /* pops binding from stack */
                    end_jumps[end_jump_count++] = emit_jump(c, OP_JUMP, line, col);

                    /* Guard failed -- cleanup path */
                    patch_jump(c, guard_fail);
                    emit_byte(c, OP_POP, line, col);  /* pop guard false */
                    emit_byte(c, OP_POP, line, col);  /* pop binding value */

                } else {
                    /* Binding without guard -- always matches */
                    begin_scope(c);
                    emit_bytes(c, OP_GET_LOCAL, (uint8_t)subject_slot, line, col);
                    add_local(c, node->dig_stmt.bone_binding_names[i], false);

                    emit_block(c, node->dig_stmt.bone_bodies[i]);
                    end_scope(c, line, col);
                    end_jumps[end_jump_count++] = emit_jump(c, OP_JUMP, line, col);
                }
                break;
            }

            case BONE_WILDCARD: {
                /* Wildcard always matches -- unconditional arm body */
                emit_block(c, node->dig_stmt.bone_bodies[i]);
                end_jumps[end_jump_count++] = emit_jump(c, OP_JUMP, line, col);
                break;
            }

            case BONE_RESULT_GOOD:
            case BONE_RESULT_BAD:
            case BONE_MAYBE_SOMETHING:
            case BONE_MAYBE_NOTHING: {
                /* Variant arm: check the discriminant, then (for binding arms)
                 * unwrap the payload into an immutable local for the body.
                 * Mirrors the BONE_TYPE shape. */
                BonePatternKind bk = node->dig_stmt.bone_kinds[i];
                bool is_result = (bk == BONE_RESULT_GOOD || bk == BONE_RESULT_BAD);
                uint8_t check_op = is_result ? OP_RESULT_CHECK : OP_MAYBE_CHECK;
                /* tag 0 = good/something, tag 1 = bad/nothing */
                uint8_t tag = (bk == BONE_RESULT_BAD || bk == BONE_MAYBE_NOTHING) ? 1 : 0;
                bool has_binding = (bk != BONE_MAYBE_NOTHING);

                emit_bytes(c, OP_GET_LOCAL, (uint8_t)subject_slot, line, col);
                emit_bytes(c, check_op, tag, line, col);

                int false_jump = emit_jump(c, OP_JUMP_IF_FALSE, line, col);
                emit_byte(c, OP_POP, line, col);  /* pop true */

                if (has_binding) {
                    begin_scope(c);
                    emit_bytes(c, OP_GET_LOCAL, (uint8_t)subject_slot, line, col);
                    emit_byte(c, OP_UNWRAP_VARIANT, line, col);  /* push payload */
                    add_local(c, node->dig_stmt.bone_binding_names[i], false);
                    emit_block(c, node->dig_stmt.bone_bodies[i]);
                    end_scope(c, line, col);  /* pops the binding */
                } else {
                    emit_block(c, node->dig_stmt.bone_bodies[i]);
                }

                end_jumps[end_jump_count++] = emit_jump(c, OP_JUMP, line, col);

                patch_jump(c, false_jump);
                emit_byte(c, OP_POP, line, col);  /* pop false */
                break;
            }
        }
    }

    /* Else body (reached if no arm matched) */
    if (node->dig_stmt.else_body != NULL) {
        emit_block(c, node->dig_stmt.else_body);
    }

    /* Patch all end-of-chain jumps to here */
    for (int i = 0; i < end_jump_count; i++) {
        patch_jump(c, end_jumps[i]);
    }

    /* Close outer scope (pops hidden $dig local) */
    end_scope(c, line, col);
}

/* ---------- Loop context save/restore helpers ---------- */

typedef struct {
    int loop_start;
    int loop_continue;
    int loop_scope;
    int break_count;
    int continue_count;
    bool is_range;
} LoopContext;

static LoopContext save_loop_context(Compiler* c) {
    LoopContext ctx;
    ctx.loop_start = c->innermost_loop_start;
    ctx.loop_continue = c->innermost_loop_continue;
    ctx.loop_scope = c->innermost_loop_scope;
    ctx.break_count = c->break_count;
    ctx.continue_count = c->continue_jump_count;
    ctx.is_range = c->is_range_loop;
    return ctx;
}

static void restore_loop_context(Compiler* c, LoopContext ctx) {
    c->innermost_loop_start = ctx.loop_start;
    c->innermost_loop_continue = ctx.loop_continue;
    c->innermost_loop_scope = ctx.loop_scope;
    c->break_count = ctx.break_count;
    c->continue_jump_count = ctx.continue_count;
    c->is_range_loop = ctx.is_range;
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

    LoopContext saved = save_loop_context(c);

    /* OP_FOR_INT_INIT: [opcode][var_slot][end_slot][hi][lo]
     * If var >= end, jump forward by offset (past body + OP_FOR_INT_STEP). */
    int loop_start = current_chunk(c)->count;
    c->innermost_loop_start = loop_start;
    c->innermost_loop_continue = -1;  /* Will be set after body */
    c->innermost_loop_scope = c->scope_depth;
    c->break_count = 0;
    c->continue_jump_count = 0;
    c->is_range_loop = true;

    emit_byte(c, OP_FOR_INT_INIT, line, col);
    emit_byte(c, (uint8_t)var_slot, line, col);
    emit_byte(c, (uint8_t)end_slot, line, col);
    int init_offset = current_chunk(c)->count;
    emit_byte(c, 0xFF, line, col);  /* placeholder hi */
    emit_byte(c, 0xFF, line, col);  /* placeholder lo */

    /* Compile loop body (body is a NODE_BLOCK) */
    if (node->loop_range.body != NULL) {
        emit_block(c, node->loop_range.body);
    }

    /* Patch all pending continue jumps to HERE (the step opcode) */
    for (int i = 0; i < c->continue_jump_count; i++) {
        patch_jump(c, c->continue_jumps[i]);
    }

    /* OP_FOR_INT_STEP: [opcode][var_slot][hi][lo]
     * Increments var by 1, then jumps backward to OP_FOR_INT_INIT. */
    int step_start = current_chunk(c)->count;
    emit_byte(c, OP_FOR_INT_STEP, line, col);
    emit_byte(c, (uint8_t)var_slot, line, col);
    /* Backward jump offset: from after this instruction back to loop_start */
    int back_offset = current_chunk(c)->count + 2 - loop_start;
    if (back_offset > UINT16_MAX) {
        c->had_error = true;
        fprintf(stderr, "error: loop body too large (%d)\n", back_offset);
    }
    emit_byte(c, (uint8_t)((back_offset >> 8) & 0xFF), line, col);
    emit_byte(c, (uint8_t)(back_offset & 0xFF), line, col);

    /* Patch OP_FOR_INT_INIT's forward jump to HERE (after OP_FOR_INT_STEP) */
    int forward_offset = current_chunk(c)->count - init_offset - 2;
    if (forward_offset > UINT16_MAX) {
        c->had_error = true;
        fprintf(stderr, "error: loop body too large (%d)\n", forward_offset);
    }
    current_chunk(c)->code[init_offset] = (uint8_t)((forward_offset >> 8) & 0xFF);
    current_chunk(c)->code[init_offset + 1] = (uint8_t)(forward_offset & 0xFF);

    /* Patch all pending break jumps to here (after the step) */
    for (int i = 0; i < c->break_count; i++) {
        patch_jump(c, c->break_jumps[i]);
    }

    restore_loop_context(c, saved);

    (void)step_start; /* suppress unused warning */
    end_scope(c, line, col);
}

/* ---------- Control flow: While loop (loop while condition:) ---------- */

static void emit_loop_while(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;

    LoopContext saved = save_loop_context(c);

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

    restore_loop_context(c, saved);
}

/* ---------- Control flow: For-each loop (loop x in collection:) ---------- */

static void emit_loop_each(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;

    begin_scope(c);

    /* Step 1: Emit iterable -> hidden _coll local */
    emit_node(c, node->loop_each.iterable);
    Token coll_token;
    memset(&coll_token, 0, sizeof(Token));
    coll_token.start = "$coll";
    coll_token.length = 5;
    coll_token.line = line;
    coll_token.column = col;
    add_local(c, coll_token, false);
    int coll_slot = c->local_count - 1;

    int indexable_slot;  /* Slot of the array we iterate by index */

    if (node->loop_each.is_destructured) {
        /* Dict for-each: _keys = _dict.keys() */
        emit_bytes(c, OP_GET_LOCAL, (uint8_t)coll_slot, line, col);
        ObjString* keys_str = copy_string("keys", 4);
        int keys_idx = chunk_add_constant(current_chunk(c), OBJ_VAL(keys_str));
        emit_byte(c, OP_INVOKE, line, col);
        emit_cidx(c, keys_idx, line, col);
        emit_byte(c, 0, line, col);  /* 0 args */
        Token keys_token;
        memset(&keys_token, 0, sizeof(Token));
        keys_token.start = "$keys";
        keys_token.length = 5;
        keys_token.line = line;
        keys_token.column = col;
        add_local(c, keys_token, false);
        indexable_slot = c->local_count - 1;
    } else {
        /* Emit .elements() to get an indexable array.
         * Arrays return self; sets return an array of their elements.
         * The compiler can't distinguish types, so we always call it. */
        emit_bytes(c, OP_GET_LOCAL, (uint8_t)coll_slot, line, col);
        ObjString* elems_str = copy_string("elements", 8);
        int elems_idx = chunk_add_constant(current_chunk(c), OBJ_VAL(elems_str));
        emit_byte(c, OP_INVOKE, line, col);
        emit_cidx(c, elems_idx, line, col);
        emit_byte(c, 0, line, col);  /* 0 args */
        Token elems_token;
        memset(&elems_token, 0, sizeof(Token));
        elems_token.start = "$elems";
        elems_token.length = 6;
        elems_token.line = line;
        elems_token.column = col;
        add_local(c, elems_token, false);
        indexable_slot = c->local_count - 1;
    }

    /* Step 2: _len = indexable.length() */
    emit_bytes(c, OP_GET_LOCAL, (uint8_t)indexable_slot, line, col);
    ObjString* len_str = copy_string("length", 6);
    int len_idx = chunk_add_constant(current_chunk(c), OBJ_VAL(len_str));
    emit_byte(c, OP_INVOKE, line, col);
    emit_cidx(c, len_idx, line, col);
    emit_byte(c, 0, line, col);
    Token len_token;
    memset(&len_token, 0, sizeof(Token));
    len_token.start = "$len";
    len_token.length = 4;
    len_token.line = line;
    len_token.column = col;
    add_local(c, len_token, false);
    int len_slot = c->local_count - 1;

    /* Step 3: _i = 0 */
    emit_constant(c, INT_VAL(0), line, col);
    Token i_token;
    memset(&i_token, 0, sizeof(Token));
    i_token.start = "$i";
    i_token.length = 2;
    i_token.line = line;
    i_token.column = col;
    add_local(c, i_token, false);
    int i_slot = c->local_count - 1;

    LoopContext saved = save_loop_context(c);

    /* Set new loop context */
    int loop_start = current_chunk(c)->count;
    c->innermost_loop_start = loop_start;
    c->innermost_loop_continue = -1;  /* Will be set via continue_jumps */
    c->innermost_loop_scope = c->scope_depth;
    c->break_count = 0;
    c->continue_jump_count = 0;
    c->is_range_loop = true;  /* Use forward-jump continue (like range loops) */

    /* Condition: _i < _len */
    emit_bytes(c, OP_GET_LOCAL, (uint8_t)i_slot, line, col);
    emit_bytes(c, OP_GET_LOCAL, (uint8_t)len_slot, line, col);
    emit_byte(c, OP_LESS, line, col);

    /* Exit if false */
    int exit_jump = emit_jump(c, OP_JUMP_IF_FALSE, line, col);
    emit_byte(c, OP_POP, line, col);  /* Pop condition (true path) */

    /* Begin inner scope for user variables (so continue/break clean them up) */
    begin_scope(c);

    if (node->loop_each.is_destructured) {
        /* Dict destructured: k = _keys[_i]; v = _dict[k] */
        /* k = _keys[_i] */
        emit_bytes(c, OP_GET_LOCAL, (uint8_t)indexable_slot, line, col);
        emit_bytes(c, OP_GET_LOCAL, (uint8_t)i_slot, line, col);
        emit_byte(c, OP_INDEX_GET, line, col);
        add_local(c, node->loop_each.var, false);
        int k_slot = c->local_count - 1;

        /* v = _dict[k] */
        emit_bytes(c, OP_GET_LOCAL, (uint8_t)coll_slot, line, col);
        emit_bytes(c, OP_GET_LOCAL, (uint8_t)k_slot, line, col);
        emit_byte(c, OP_INDEX_GET, line, col);
        add_local(c, node->loop_each.var2, false);
    } else {
        /* Simple for-each: x = indexable[_i] */
        emit_bytes(c, OP_GET_LOCAL, (uint8_t)indexable_slot, line, col);
        emit_bytes(c, OP_GET_LOCAL, (uint8_t)i_slot, line, col);
        emit_byte(c, OP_INDEX_GET, line, col);
        add_local(c, node->loop_each.var, false);
    }

    /* Compile loop body (body is a NODE_BLOCK) */
    if (node->loop_each.body != NULL) {
        emit_block(c, node->loop_each.body);
    }

    /* End inner scope: pops user variables (x, or k/v) */
    end_scope(c, line, col);

    /* Patch all pending continue jumps to HERE (before increment, after user var cleanup) */
    for (int i = 0; i < c->continue_jump_count; i++) {
        patch_jump(c, c->continue_jumps[i]);
    }

    /* Increment: _i = _i + 1 */
    emit_bytes(c, OP_GET_LOCAL, (uint8_t)i_slot, line, col);
    emit_constant(c, INT_VAL(1), line, col);
    emit_byte(c, OP_ADD, line, col);
    emit_bytes(c, OP_SET_LOCAL, (uint8_t)i_slot, line, col);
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

    restore_loop_context(c, saved);

    end_scope(c, line, col);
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
    child.repl_globals = c->repl_globals;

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

    /* Register defaults for call-site filling */
    if (node->fn_def.default_count > 0) {
        Token* pnames = malloc(sizeof(Token) * (size_t)node->fn_def.param_count);
        if (pnames == NULL) return;
        for (int i = 0; i < node->fn_def.param_count; i++) {
            pnames[i] = node->fn_def.params[i]->param.name;
        }
        register_function_defaults(node->fn_def.name.start, node->fn_def.name.length,
                                    false,  /* name points to source, not owned */
                                    node->fn_def.param_count,
                                    node->fn_def.param_count - node->fn_def.default_count,
                                    node->fn_def.defaults, pnames);
    }

    /* An anonymous fn (arrow lambda) is an expression value: OP_CLOSURE already
     * left it on the stack, so don't bind it to a name. */
    if (node->fn_def.name.length == 0) {
        return;
    }

    if (c->scope_depth == 0 && c->repl_globals != NULL) {
        /* REPL top-level: define function as immutable global */
        Token name = node->fn_def.name;
        ObjString* name_str = copy_string(name.start, name.length);
        int name_idx = chunk_add_constant(current_chunk(c), OBJ_VAL(name_str));
        emit_byte(c, OP_DEFINE_GLOBAL, node->line, node->column);
        emit_cidx(c, name_idx, node->line, node->column);
        emit_byte(c, 0, node->line, node->column);  /* is_mutable = false */
        stage_pending_global(c, name_str->chars, name_str->length, false);
    } else {
        /* Script mode / nested scope: keep as local */
        add_local(c, node->fn_def.name, false);
    }
}

/* ---------- Breed definition compilation ---------- */

/* Copy inherited method defaults from parent breed(s) to child breed prefix.
 * This ensures that calling inherited methods with defaults on child instances
 * finds the right defaults via "ChildName.methodName" lookup. */
static void copy_inherited_defaults(const char* child_name, int child_name_len,
                                     const char* parent_name, int parent_name_len) {
    /* Collect child's own method names to skip overrides */
    for (FunctionDefaultsInfo* di = fn_defaults_registry; di != NULL; di = di->next) {
        /* Check if this entry is prefixed with parent breed name + "." */
        if (di->name_len > parent_name_len + 1 &&
            memcmp(di->name, parent_name, (size_t)parent_name_len) == 0 &&
            di->name[parent_name_len] == '.') {

            const char* method_part = di->name + parent_name_len + 1;
            int method_part_len = di->name_len - parent_name_len - 1;

            /* Build child key: "ChildName.methodName" */
            int child_key_len = child_name_len + 1 + method_part_len;
            char* child_key = malloc((size_t)(child_key_len + 1));
            memcpy(child_key, child_name, (size_t)child_name_len);
            child_key[child_name_len] = '.';
            memcpy(child_key + child_name_len + 1, method_part, (size_t)method_part_len);
            child_key[child_key_len] = '\0';

            /* Check if child already has this method (don't overwrite overrides) */
            FunctionDefaultsInfo* existing = find_function_defaults(child_key, child_key_len);
            if (existing == NULL) {
                /* Copy param_names array so each entry owns its own copy */
                Token* copied_pnames = NULL;
                if (di->param_names != NULL && di->param_count > 0) {
                    copied_pnames = malloc(sizeof(Token) * (size_t)di->param_count);
                    memcpy(copied_pnames, di->param_names, sizeof(Token) * (size_t)di->param_count);
                }
                /* Register inherited defaults under child prefix */
                register_function_defaults(child_key, child_key_len,
                                           true,  /* owns_name: child_key was malloc'd */
                                           di->param_count, di->required_count,
                                           di->defaults, copied_pnames);
            } else {
                free(child_key);
            }
        }
    }
}

static void emit_breed_def(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;

    /* --- Build merged field list: parent fields first, then child fields --- */

    /* Count child's own fields */
    int own_field_count = 0;
    for (int i = 0; i < node->breed_def.member_count; i++) {
        if (node->breed_def.members[i]->type == NODE_PARAM) {
            own_field_count++;
        }
    }

    /* Get parent's field info from breed_registry */
    int parent_field_count = 0;
    BreedFieldInfo* parent_info = NULL;
    if (node->breed_def.has_parent) {
        parent_info = find_breed_fields(node->breed_def.parent_name.start,
                                         node->breed_def.parent_name.length);
        if (parent_info != NULL) {
            parent_field_count = parent_info->field_count;
        }
    }

    int total_field_count = parent_field_count + own_field_count;

    /* Build merged field name arrays (for breed_registry and OP_CLASS) */
    const char** merged_field_names = NULL;
    int* merged_field_name_lens = NULL;
    if (total_field_count > 0) {
        merged_field_names = malloc(sizeof(const char*) * (size_t)total_field_count);
        if (merged_field_names == NULL) return;
        merged_field_name_lens = malloc(sizeof(int) * (size_t)total_field_count);
        if (merged_field_name_lens == NULL) { free(merged_field_names); return; }

        /* Copy parent fields first */
        for (int i = 0; i < parent_field_count; i++) {
            merged_field_names[i] = parent_info->field_names[i];
            merged_field_name_lens[i] = parent_info->field_name_lens[i];
        }

        /* Then child's own fields */
        int fi = parent_field_count;
        for (int i = 0; i < node->breed_def.member_count; i++) {
            ASTNode* member = node->breed_def.members[i];
            if (member->type == NODE_PARAM) {
                merged_field_names[fi] = member->param.name.start;
                merged_field_name_lens[fi] = member->param.name.length;
                fi++;
            }
        }
    }

    /* Register merged fields in breed_registry for named-arg reordering */
    register_breed_fields(node->breed_def.name.start, node->breed_def.name.length,
                          merged_field_names, merged_field_name_lens, total_field_count);

    /* Emit OP_CLASS with breed name as constant + MERGED field count + MERGED field names */
    ObjString* name_str = copy_string(node->breed_def.name.start,
                                       node->breed_def.name.length);
    int name_idx = chunk_add_constant(current_chunk(c), OBJ_VAL(name_str));
    emit_bytes(c, OP_CLASS, (uint8_t)name_idx, line, col);

    /* Emit field count and field name constants so the VM can populate ObjClass */
    emit_byte(c, (uint8_t)total_field_count, line, col);
    for (int i = 0; i < total_field_count; i++) {
        ObjString* fname = copy_string(merged_field_names[i], merged_field_name_lens[i]);
        int fidx = chunk_add_constant(current_chunk(c), OBJ_VAL(fname));
        emit_cidx(c, fidx, line, col);
    }

    /* --- Emit OP_INHERIT if this breed extends a parent --- */
    if (node->breed_def.has_parent) {
        /* The parent breed is a local variable in the enclosing scope.
         * It must have been defined earlier in source order (checked by type checker). */
        Token parent_token = node->breed_def.parent_name;

        /* Look up parent as a local, upvalue, or global */
        int parent_slot = resolve_local(c, &parent_token);
        if (parent_slot != -1) {
            emit_bytes(c, OP_GET_LOCAL, (uint8_t)parent_slot, line, col);
        } else {
            int upvalue_idx = resolve_upvalue(c, &parent_token);
            if (upvalue_idx != -1) {
                emit_bytes(c, OP_GET_UPVALUE, (uint8_t)upvalue_idx, line, col);
            } else if (c->repl_globals != NULL) {
                /* REPL: parent breed should be a known global */
                CompilerGlobal* pg = find_global_any(c, parent_token.start, parent_token.length);
                if (pg != NULL) {
                    ObjString* parent_str = copy_string(parent_token.start, parent_token.length);
                    int pidx = chunk_add_constant(current_chunk(c), OBJ_VAL(parent_str));
                    emit_bytes(c, OP_GET_GLOBAL, (uint8_t)pidx, line, col);
                } else {
                    c->had_error = true;
                    fprintf(stderr, "error: undefined breed '%.*s' at line %d\n",
                            parent_token.length, parent_token.start, line);
                }
            } else {
                /* Script mode: assume global (existing behavior for native/late-bound) */
                ObjString* parent_str = copy_string(parent_token.start, parent_token.length);
                int pidx = chunk_add_constant(current_chunk(c), OBJ_VAL(parent_str));
                emit_bytes(c, OP_GET_GLOBAL, (uint8_t)pidx, line, col);
            }
        }
        emit_byte(c, OP_INHERIT, line, col);
        /* After OP_INHERIT: parent is popped, child stays on stack */
    }

    /* Add the breed name as a local variable (the class object is on the stack) */
    add_local(c, node->breed_def.name, false);

    /* Compile each trick method as a closure and emit OP_METHOD */
    for (int i = 0; i < node->breed_def.member_count; i++) {
        ASTNode* member = node->breed_def.members[i];
        if (member->type != NODE_FN_DEF) continue;

        /* Create child compiler for method body */
        Compiler child;
        init_compiler(&child, c, c->source);
        child.repl_globals = c->repl_globals;

        ObjFunction* fn = new_function();
        fn->arity = member->fn_def.param_count;
        fn->name = copy_string(member->fn_def.name.start, member->fn_def.name.length);

        child.function = fn;
        child.scope_depth = 1;

        /* Slot 0: reserved for the instance (paw) */
        Token paw_token;
        memset(&paw_token, 0, sizeof(Token));
        paw_token.start = "paw";
        paw_token.length = 3;
        paw_token.line = member->line;
        paw_token.column = member->column;
        add_local(&child, paw_token, false);

        /* Add each parameter as a local (slot 1+) */
        for (int j = 0; j < member->fn_def.param_count; j++) {
            ASTNode* param = member->fn_def.params[j];
            add_local(&child, param->param.name, false);
        }

        /* Compile method body statements */
        if (member->fn_def.body != NULL) {
            for (int j = 0; j < member->fn_def.body->block.stmt_count; j++) {
                emit_node(&child, member->fn_def.body->block.stmts[j]);
            }
        }

        /* Implicit void return at end of method body */
        int end_line = member->line;
        int end_col = member->column;
        if (member->fn_def.body != NULL && member->fn_def.body->block.stmt_count > 0) {
            ASTNode* last = member->fn_def.body->block.stmts[member->fn_def.body->block.stmt_count - 1];
            end_line = last->line;
            end_col = last->column;
        }
        emit_byte(&child, OP_FALSE, end_line, end_col);
        emit_return_op(&child, end_line, end_col);

        if (child.had_error) {
            c->had_error = true;
        }

        /* In the parent compiler: emit OP_CLOSURE with ObjFunction as constant */
        int fn_constant = chunk_add_constant(current_chunk(c), OBJ_VAL(fn));
        emit_bytes(c, OP_CLOSURE, (uint8_t)fn_constant, line, col);

        for (int j = 0; j < fn->upvalue_count; j++) {
            emit_byte(c, child.upvalues[j].is_local ? 1 : 0, line, col);
            emit_byte(c, child.upvalues[j].index, line, col);
        }

        /* Register defaults for breed method (keyed as "BreedName.methodName") */
        if (member->fn_def.default_count > 0) {
            int key_len = node->breed_def.name.length + 1 + member->fn_def.name.length;
            char* method_key = malloc((size_t)(key_len + 1));
            if (method_key == NULL) return;
            memcpy(method_key, node->breed_def.name.start, (size_t)node->breed_def.name.length);
            method_key[node->breed_def.name.length] = '.';
            memcpy(method_key + node->breed_def.name.length + 1,
                   member->fn_def.name.start, (size_t)member->fn_def.name.length);
            method_key[key_len] = '\0';

            Token* mpnames = malloc(sizeof(Token) * (size_t)member->fn_def.param_count);
            if (mpnames == NULL) { free(method_key); return; }
            for (int j = 0; j < member->fn_def.param_count; j++) {
                mpnames[j] = member->fn_def.params[j]->param.name;
            }
            register_function_defaults(method_key, key_len,
                                        true,  /* method_key was malloc'd, owns_name */
                                        member->fn_def.param_count,
                                        member->fn_def.param_count - member->fn_def.default_count,
                                        member->fn_def.defaults, mpnames);
        }

        /* Emit OP_METHOD with method name constant */
        ObjString* method_name = copy_string(member->fn_def.name.start,
                                              member->fn_def.name.length);
        int method_name_idx = chunk_add_constant(current_chunk(c), OBJ_VAL(method_name));
        emit_bytes(c, OP_METHOD, (uint8_t)method_name_idx, line, col);
    }

    /* Copy inherited method defaults from parent(s) to child prefix */
    if (node->breed_def.has_parent) {
        copy_inherited_defaults(node->breed_def.name.start, node->breed_def.name.length,
                                node->breed_def.parent_name.start, node->breed_def.parent_name.length);
    }

    /* REPL mode: also define the breed as a global so it persists across inputs.
     * The class is already on the stack as a local. Push a copy via OP_GET_LOCAL
     * and consume it with OP_DEFINE_GLOBAL. The local stays on the stack and is
     * cleaned up when the chunk returns. */
    if (c->scope_depth == 0 && c->repl_globals != NULL) {
        Token bname = node->breed_def.name;
        /* Find the local slot for the breed (just added above) */
        int breed_slot = resolve_local(c, &bname);
        if (breed_slot != -1) {
            emit_bytes(c, OP_GET_LOCAL, (uint8_t)breed_slot, line, col);
            ObjString* bname_str = copy_string(bname.start, bname.length);
            int bname_idx = chunk_add_constant(current_chunk(c), OBJ_VAL(bname_str));
            emit_byte(c, OP_DEFINE_GLOBAL, line, col);
            emit_cidx(c, bname_idx, line, col);
            emit_byte(c, 0, line, col);  /* is_mutable = false */
            stage_pending_global(c, bname_str->chars, bname_str->length, false);
        }
    }
}

/* ---------- Property access compilation ---------- */

static void emit_get_property(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;

    /* Emit the object */
    emit_node(c, node->member.object);

    /* Emit OP_GET_PROPERTY with property name constant */
    ObjString* name_str = copy_string(node->member.name.start,
                                       node->member.name.length);
    int name_idx = chunk_add_constant(current_chunk(c), OBJ_VAL(name_str));
    emit_bytes(c, OP_GET_PROPERTY, (uint8_t)name_idx, line, col);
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
            /* Text segment -- process escape sequences, no quote stripping */
            int processed_len;
            char* processed = process_escapes(part->literal.value.start,
                                              part->literal.value.length,
                                              &processed_len);
            ObjString* s = copy_string(processed, processed_len);
            free(processed);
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
    Token mname = member_node->member.name;

    /* Fast path: .length() with 0 args -> OP_LENGTH */
    if (node->call.arg_count == 0 &&
        mname.length == 6 && memcmp(mname.start, "length", 6) == 0) {
        emit_node(c, member_node->member.object);
        emit_byte(c, OP_LENGTH, line, col);
        return;
    }

    /* Fast path: .push(val) with 1 arg -> OP_ARRAY_PUSH */
    if (node->call.arg_count == 1 &&
        mname.length == 4 && memcmp(mname.start, "push", 4) == 0) {
        emit_node(c, member_node->member.object);
        emit_node(c, node->call.args[0]);
        emit_byte(c, OP_ARRAY_PUSH, line, col);
        return;
    }

    /* --- Check for super.method() call --- */
    ASTNode* recv_obj = member_node->member.object;
    if (recv_obj->type == NODE_IDENTIFIER &&
        recv_obj->identifier.name.length == 5 &&
        memcmp(recv_obj->identifier.name.start, "super", 5) == 0) {

        /* Emit receiver (paw = slot 0 of current method) */
        emit_bytes(c, OP_GET_LOCAL, 0, line, col);

        /* Check for method defaults that need filling for super call */
        FunctionDefaultsInfo* fd = find_method_defaults(mname.start, mname.length);
        int emit_arg_count = node->call.arg_count;

        if (fd != NULL && node->call.arg_count < fd->param_count) {
            for (int i = 0; i < node->call.arg_count; i++) {
                emit_node(c, node->call.args[i]);
            }
            for (int i = node->call.arg_count; i < fd->param_count; i++) {
                emit_node(c, fd->defaults[i]);
            }
            emit_arg_count = fd->param_count;
        } else {
            for (int i = 0; i < node->call.arg_count; i++) {
                emit_node(c, node->call.args[i]);
            }
        }

        /* Emit OP_SUPER_INVOKE with method name constant and arg count */
        ObjString* name_str = copy_string(mname.start, mname.length);
        int name_idx = chunk_add_constant(current_chunk(c), OBJ_VAL(name_str));
        emit_bytes(c, OP_SUPER_INVOKE, (uint8_t)name_idx, line, col);
        emit_byte(c, (uint8_t)emit_arg_count, line, col);
        return;
    }

    /* --- Regular method invocation --- */

    /* Emit the receiver object */
    emit_node(c, member_node->member.object);

    /* Check for method defaults that need filling */
    FunctionDefaultsInfo* fd = find_method_defaults(mname.start, mname.length);

    int emit_arg_count = node->call.arg_count;

    if (fd != NULL && node->call.arg_count < fd->param_count) {
        /* Fill defaults for method call: emit explicit args then defaults */
        for (int i = 0; i < node->call.arg_count; i++) {
            emit_node(c, node->call.args[i]);
        }
        /* Fill remaining slots with defaults */
        for (int i = node->call.arg_count; i < fd->param_count; i++) {
            emit_node(c, fd->defaults[i]);
        }
        emit_arg_count = fd->param_count;
    } else {
        /* Emit each argument normally */
        for (int i = 0; i < node->call.arg_count; i++) {
            emit_node(c, node->call.args[i]);
        }
    }

    /* Emit OP_INVOKE with method name as constant and arg count */
    ObjString* name_str = copy_string(mname.start, mname.length);
    int name_idx = chunk_add_constant(current_chunk(c), OBJ_VAL(name_str));

    if (name_idx <= UINT8_MAX) {
        emit_byte(c, OP_INVOKE, line, col);
        emit_cidx(c, name_idx, line, col);
    } else {
        emit_byte(c, OP_INVOKE_LONG, line, col);
        emit_byte(c, (uint8_t)((name_idx >> 8) & 0xFF), line, col);
        emit_byte(c, (uint8_t)(name_idx & 0xFF), line, col);
    }
    emit_byte(c, (uint8_t)emit_arg_count, line, col);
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
    emit_bytes(c, OP_ARRAY_NEW, guard_u8_count(c, count, "array literal elements"), line, col);
}

/* ---------- Dict literal compilation ---------- */

static void emit_dict_literal(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;
    int count = node->dict_literal.count;

    /* Push all key-value pairs onto stack in order: k0, v0, k1, v1, ... */
    for (int i = 0; i < count; i++) {
        emit_node(c, node->dict_literal.keys[i]);
        emit_node(c, node->dict_literal.values[i]);
    }

    /* Emit OP_DICT_NEW with pair count */
    emit_byte(c, OP_DICT_NEW, line, col);
    emit_byte(c, guard_u8_count(c, count, "dict literal pairs"), line, col);
}

/* ---------- Set literal compilation ---------- */

static void emit_set_literal(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;
    int count = node->set_literal.element_count;

    /* Push all elements onto stack */
    for (int i = 0; i < count; i++) {
        emit_node(c, node->set_literal.elements[i]);
    }

    /* Emit OP_SET_NEW with element count */
    emit_byte(c, OP_SET_NEW, line, col);
    emit_byte(c, guard_u8_count(c, count, "set literal elements"), line, col);
}

/* ---------- Tuple literal compilation ---------- */

static void emit_tuple_literal(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;
    int count = node->tuple_literal.element_count;

    /* Push all elements onto the stack in order */
    for (int i = 0; i < count; i++) {
        emit_node(c, node->tuple_literal.elements[i]);
    }

    /* Emit OP_TUPLE_NEW with count operand */
    emit_bytes(c, OP_TUPLE_NEW, guard_u8_count(c, count, "tuple elements"), line, col);
}

/* ---------- Tuple destructuring compilation ---------- */

static void emit_tuple_destructure(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;

    /* Emit the initializer (pushes tuple value onto stack) */
    emit_node(c, node->tuple_destructure.initializer);

    /* Store tuple in a hidden local (so we can index it repeatedly) */
    Token hidden;
    memset(&hidden, 0, sizeof(Token));
    hidden.start = "$tup";
    hidden.length = 4;
    hidden.line = line;
    hidden.column = col;
    add_local(c, hidden, false);
    int tup_slot = c->local_count - 1;

    /* For each binding: emit hidden_tuple[i], then bind as local */
    for (int i = 0; i < node->tuple_destructure.name_count; i++) {
        Token name = node->tuple_destructure.names[i];
        bool is_wildcard = (name.length == 1 && name.start[0] == '_');

        /* Emit: GET_LOCAL(tup_slot), CONSTANT(i), INDEX_GET */
        emit_bytes(c, OP_GET_LOCAL, (uint8_t)tup_slot, line, col);
        emit_constant(c, INT_VAL(i), line, col);
        emit_byte(c, OP_INDEX_GET, line, col);

        if (is_wildcard) {
            /* Discard the value -- don't create a binding */
            emit_byte(c, OP_POP, line, col);
        } else {
            /* Bind as a new local variable */
            add_local(c, name, node->tuple_destructure.is_mutable);
        }
    }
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

    /* Static Matrix constructors: Matrix.identity(n), Matrix.zeros(r, c) */
    if (node->call.callee != NULL && node->call.callee->type == NODE_MEMBER &&
        node->call.callee->member.object->type == NODE_IDENTIFIER) {
        Token receiver_name = node->call.callee->member.object->identifier.name;
        if (receiver_name.length == 6 && memcmp(receiver_name.start, "Matrix", 6) == 0) {
            Token method = node->call.callee->member.name;

            if (method.length == 8 && memcmp(method.start, "identity", 8) == 0) {
                /* Emit the size argument */
                emit_node(c, node->call.args[0]);
                /* OP_MATRIX_NEW mode=5 (identity) */
                emit_bytes(c, OP_MATRIX_NEW, 5, node->line, node->column);
                return;
            }

            if (method.length == 5 && memcmp(method.start, "zeros", 5) == 0) {
                /* Emit rows and cols arguments */
                emit_node(c, node->call.args[0]);
                emit_node(c, node->call.args[1]);
                /* OP_MATRIX_NEW mode=6 (zeros) */
                emit_bytes(c, OP_MATRIX_NEW, 6, node->line, node->column);
                return;
            }
        }
    }

    /* Method call: callee is NODE_MEMBER -> emit OP_INVOKE */
    if (node->call.callee != NULL && node->call.callee->type == NODE_MEMBER) {
        emit_invoke(c, node);
        return;
    }

    /* Built-in Matrix constructor: Matrix(rows, cols [, fill]) -> OP_MATRIX_NEW */
    if (node->call.callee->type == NODE_IDENTIFIER) {
        Token callee_name_tok = node->call.callee->identifier.name;
        if (callee_name_tok.length == 6 && memcmp(callee_name_tok.start, "Matrix", 6) == 0) {
            for (int i = 0; i < node->call.arg_count; i++) {
                emit_node(c, node->call.args[i]);
            }
            emit_bytes(c, OP_MATRIX_NEW, (uint8_t)node->call.arg_count, node->line, node->column);
            return;
        }
    }

    /* General function call: compile callee (pushes function value),
     * compile each argument, emit OP_CALL with arg count.
     * If this is a breed construction (has arg_names), reorder arguments
     * to match field declaration order. */
    emit_node(c, node->call.callee);

    /* Check if callee has defaults that need filling */
    Token callee_name = {0};
    if (node->call.callee->type == NODE_IDENTIFIER) {
        callee_name = node->call.callee->identifier.name;
    }

    FunctionDefaultsInfo* fd = NULL;
    if (callee_name.start != NULL) {
        fd = find_function_defaults(callee_name.start, callee_name.length);
    }

    if (fd != NULL && (node->call.arg_count < fd->param_count ||
                       node->call.arg_names != NULL)) {
        /* Call-site default filling: build full argument list in parameter order.
         * Fill positional args left-to-right, named args by matching param names,
         * then fill remaining empty slots with defaults. */
        if (fd->param_count > 256 || node->call.arg_count > 256) {
            c->had_error = true;
            fprintf(stderr, "error: too many parameters/arguments (limit 256)\n");
            return;
        }
        bool slot_filled[256] = {0};
        ASTNode* slot_args[256] = {0};

        /* Fill positional args */
        int positional_count = 0;
        for (int i = 0; i < node->call.arg_count; i++) {
            if (node->call.arg_names == NULL || node->call.arg_names[i].start == NULL) {
                slot_args[positional_count] = node->call.args[i];
                slot_filled[positional_count] = true;
                positional_count++;
            }
        }

        /* Fill named args */
        if (node->call.arg_names != NULL) {
            for (int i = 0; i < node->call.arg_count; i++) {
                if (node->call.arg_names[i].start != NULL) {
                    /* Find matching param by name */
                    for (int p = 0; p < fd->param_count; p++) {
                        if (fd->param_names[p].length == node->call.arg_names[i].length &&
                            memcmp(fd->param_names[p].start, node->call.arg_names[i].start,
                                   (size_t)node->call.arg_names[i].length) == 0) {
                            slot_args[p] = node->call.args[i];
                            slot_filled[p] = true;
                            break;
                        }
                    }
                }
            }
        }

        /* Emit all slots in order: explicit arg or default literal */
        for (int i = 0; i < fd->param_count; i++) {
            if (slot_filled[i]) {
                emit_node(c, slot_args[i]);
            } else {
                /* Emit the default literal as a constant */
                emit_node(c, fd->defaults[i]);
            }
        }

        /* OP_CALL with full param count to maintain arg_count == arity invariant */
        emit_bytes(c, OP_CALL, (uint8_t)fd->param_count, node->line, node->column);
    } else if (node->call.arg_names != NULL && node->call.arg_count > 0) {
        /* Named argument call (breed construction) -- no defaults.
         * Look up field declaration order and emit args in that order. */
        BreedFieldInfo* info = NULL;
        if (callee_name.start != NULL) {
            info = find_breed_fields(callee_name.start, callee_name.length);
        }

        if (info != NULL) {
            /* Reorder: for each field in declaration order, find the matching named arg */
            for (int fi = 0; fi < info->field_count; fi++) {
                bool found = false;
                for (int ai = 0; ai < node->call.arg_count; ai++) {
                    Token arg_name = node->call.arg_names[ai];
                    if (arg_name.length == info->field_name_lens[fi] &&
                        memcmp(arg_name.start, info->field_names[fi], (size_t)arg_name.length) == 0) {
                        emit_node(c, node->call.args[ai]);
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    /* Should not happen if checker validated, but emit error */
                    c->had_error = true;
                    fprintf(stderr, "error: missing field '%.*s' in breed construction at line %d\n",
                            info->field_name_lens[fi], info->field_names[fi], node->line);
                }
            }
        } else {
            /* Fallback: emit in call order */
            for (int i = 0; i < node->call.arg_count; i++) {
                emit_node(c, node->call.args[i]);
            }
        }
        emit_bytes(c, OP_CALL, (uint8_t)node->call.arg_count, node->line, node->column);
    } else {
        for (int i = 0; i < node->call.arg_count; i++) {
            emit_node(c, node->call.args[i]);
        }
        emit_bytes(c, OP_CALL, (uint8_t)node->call.arg_count, node->line, node->column);
    }
}

/* ---------- Statement compilation ---------- */

static void emit_expr_stmt(Compiler* c, ASTNode* node) {
    ASTNode* expr = node->expr_stmt.expr;
    emit_node(c, expr);

    /* bark() already consumed its argument -- no OP_POP needed */
    if (is_bark_call(expr)) {
        return;
    }

    /* In REPL mode at top level, keep the expression value on the stack
     * so the REPL can display it with "=> " prefix. */
    if (compiler_repl_mode && c->enclosing == NULL) {
        return;
    }

    /* Discard the expression result to prevent stack growth.
     * This handles general function calls too -- OP_RETURN pushes
     * the return value (or void sentinel) which needs to be popped. */
    emit_byte(c, OP_POP, node->line, node->column);
}

/* ---------- Retrieve (import) compilation ---------- */

static void emit_retrieve(Compiler* c, ASTNode* node) {
    int line = node->line;
    int col = node->column;

    /* Add the module path string to the constant pool (strip quotes) */
    Token path_tok = node->retrieve.path;
    ObjString* path_str = copy_string(path_tok.start + 1, path_tok.length - 2);
    int path_idx = chunk_add_constant(current_chunk(c), OBJ_VAL(path_str));

    /* Emit OP_IMPORT with path constant, name count, then each name constant */
    emit_byte(c, OP_IMPORT, line, col);
    emit_cidx(c, path_idx, line, col);
    emit_byte(c, (uint8_t)node->retrieve.name_count, line, col);

    for (int i = 0; i < node->retrieve.name_count; i++) {
        Token name_tok = node->retrieve.names[i];
        ObjString* name_str = copy_string(name_tok.start, name_tok.length);
        int name_idx = chunk_add_constant(current_chunk(c), OBJ_VAL(name_str));
        emit_cidx(c, name_idx, line, col);
    }

    /* After OP_IMPORT, the VM pushes each imported value onto the stack.
     * In REPL mode, define them as globals; in script mode, add as locals. */
    if (c->scope_depth == 0 && c->repl_globals != NULL) {
        /* REPL: OP_IMPORT pushed values in order [name0, name1, ...nameN-1].
         * nameN-1 is on top. Emit OP_DEFINE_GLOBAL in reverse order
         * so each pop matches the correct name. */
        for (int i = node->retrieve.name_count - 1; i >= 0; i--) {
            Token iname = node->retrieve.names[i];
            ObjString* iname_str = copy_string(iname.start, iname.length);
            int iname_idx = chunk_add_constant(current_chunk(c), OBJ_VAL(iname_str));
            emit_byte(c, OP_DEFINE_GLOBAL, node->line, node->column);
            emit_cidx(c, iname_idx, node->line, node->column);
            emit_byte(c, 0, node->line, node->column);  /* is_mutable = false */
            stage_pending_global(c, iname_str->chars, iname_str->length, false);
        }
    } else {
        /* Script mode: add each imported name as a local */
        for (int i = 0; i < node->retrieve.name_count; i++) {
            add_local(c, node->retrieve.names[i], false);
        }
    }
}

/* ---------- Main dispatch ---------- */

/* good(v)/bad(msg)/something(v)/nothing -> construct the variant on the stack. */
static void emit_constructor(Compiler* c, ASTNode* node) {
    int line = node->line, col = node->column;
    switch (node->constructor_expr.variant_token) {
        case TOKEN_GOOD:
            emit_node(c, node->constructor_expr.payload);
            emit_bytes(c, OP_RESULT_NEW, 0, line, col);  /* good */
            break;
        case TOKEN_BAD:
            emit_node(c, node->constructor_expr.payload);
            emit_bytes(c, OP_RESULT_NEW, 1, line, col);  /* bad */
            break;
        case TOKEN_SOMETHING:
            emit_node(c, node->constructor_expr.payload);
            emit_bytes(c, OP_MAYBE_NEW, 0, line, col);   /* something */
            break;
        case TOKEN_NOTHING:
            emit_bytes(c, OP_MAYBE_NEW, 1, line, col);   /* nothing (no payload) */
            break;
        default:
            c->had_error = true;
            break;
    }
}

/* expr snag -> evaluate operand, then OP_SNAG (unwrap good / propagate bad). */
static void emit_snag(Compiler* c, ASTNode* node) {
    emit_node(c, node->snag_expr.operand);
    emit_byte(c, OP_SNAG, node->line, node->column);
}

/* maybe or else default -> OP_OR_ELSE skips the default when the maybe has a
 * value (unwrapping it in place); otherwise the default expression runs. */
static void emit_or_else(Compiler* c, ASTNode* node) {
    int line = node->line, col = node->column;
    emit_node(c, node->or_else.maybe_expr);
    int skip = emit_jump(c, OP_OR_ELSE, line, col);
    emit_node(c, node->or_else.default_expr);
    patch_jump(c, skip);
}

/* Conditional expression: leaves exactly one branch's value on the stack.
 * OP_JUMP_IF_FALSE does not pop the condition, so pop it on both paths. */
static void emit_ternary(Compiler* c, ASTNode* node) {
    int line = node->line, col = node->column;
    emit_node(c, node->ternary.condition);
    int else_jump = emit_jump(c, OP_JUMP_IF_FALSE, line, col);
    emit_byte(c, OP_POP, line, col);   /* discard condition (true path) */
    emit_node(c, node->ternary.then_expr);
    int end_jump = emit_jump(c, OP_JUMP, line, col);
    patch_jump(c, else_jump);
    emit_byte(c, OP_POP, line, col);   /* discard condition (false path) */
    emit_node(c, node->ternary.else_expr);
    patch_jump(c, end_jump);
}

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
        case NODE_DICT_LITERAL:
            emit_dict_literal(c, node);
            break;
        case NODE_SET_LITERAL:
            emit_set_literal(c, node);
            break;
        case NODE_TUPLE_LITERAL:
            emit_tuple_literal(c, node);
            break;
        case NODE_TUPLE_DESTRUCTURE:
            emit_tuple_destructure(c, node);
            break;

        /* Error handling: result[T] / maybe[T] */
        case NODE_CONSTRUCTOR_EXPR:
            emit_constructor(c, node);
            break;
        case NODE_SNAG_EXPR:
            emit_snag(c, node);
            break;
        case NODE_OR_ELSE:
            emit_or_else(c, node);
            break;
        case NODE_TERNARY:
            emit_ternary(c, node);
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
        case NODE_DIG:
            emit_dig(c, node);
            break;
        case NODE_LOOP_RANGE:
            emit_loop_range(c, node);
            break;
        case NODE_LOOP_WHILE:
            emit_loop_while(c, node);
            break;
        case NODE_LOOP_EACH:
            emit_loop_each(c, node);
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
        case NODE_BREED_DEF:
            emit_breed_def(c, node);
            break;

        /* Property access (non-call context) */
        case NODE_MEMBER:
            emit_get_property(c, node);
            break;

        /* Module imports */
        case NODE_RETRIEVE:
            emit_retrieve(c, node);
            break;

        /* Program root */
        case NODE_PROGRAM: {
            for (int i = 0; i < node->program.stmt_count; i++) {
                emit_node(c, node->program.stmts[i]);
            }
            int line = node->line;
            int col = node->column;
            if (node->program.stmt_count > 0) {
                ASTNode* last = node->program.stmts[node->program.stmt_count - 1];
                line = last->line;
                col = last->column;
            }

            /* In REPL mode, if the last statement was an expression statement
             * (and not bark), the expression value is on the stack -- return it
             * directly so the REPL can display it. */
            if (compiler_repl_mode && node->program.stmt_count > 0) {
                ASTNode* last = node->program.stmts[node->program.stmt_count - 1];
                if (last->type == NODE_EXPRESSION_STMT && !is_bark_call(last->expr_stmt.expr)) {
                    /* Expression value already on stack; return it directly */
                    emit_return_op(c, line, col);
                    break;
                }
            }

            /* Default: emit implicit void return (OP_FALSE sentinel + OP_RETURN) */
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

CompileResult compile(ASTNode* program, const char* source, bool repl_mode) {
    Compiler compiler;
    init_compiler(&compiler, NULL, source);

    ObjFunction* fn = new_function();
    compiler.function = fn;

    compiler_repl_mode = repl_mode;
    emit_node(&compiler, program);
    compiler_repl_mode = false;

    /* Clean up registries */
    free_breed_registry();
    free_fn_defaults_registry();

    CompileResult result;
    result.had_error = compiler.had_error;
    result.function = fn;
    return result;
}

CompileResult compile_repl_persistent(ASTNode* program, const char* source,
                                       CompilerGlobals* globals) {
    Compiler compiler;
    init_compiler(&compiler, NULL, source);

    ObjFunction* fn = new_function();
    compiler.function = fn;

    /* Thread persistent globals into the compiler */
    compiler.repl_globals = globals;

    compiler_repl_mode = true;
    emit_node(&compiler, program);
    compiler_repl_mode = false;

    /* Atomic commit: only persist new globals if compilation succeeded */
    if (!compiler.had_error) {
        commit_pending_globals(&compiler);
    } else {
        discard_pending_globals(&compiler);
    }

    /* In REPL mode, do NOT free breed_registry and fn_defaults_registry.
     * They must persist across inputs so breed instantiation with named args
     * and method calls with default params work in subsequent inputs. */

    CompileResult result;
    result.had_error = compiler.had_error;
    result.function = fn;
    return result;
}

void compiler_cleanup_repl_registries(void) {
    free_breed_registry();
    free_fn_defaults_registry();
}
