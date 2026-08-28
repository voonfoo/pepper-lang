#include "vm/value.h"
#include "vm/object.h"
#include "common/strings.h"
#include "common/table.h"
#include "common/memory.h"
#include <stdio.h>
#include <string.h>
#include <inttypes.h>

/* Format a float for display. Appends ".0" to whole numbers so they stay
 * visually distinct from ints (3.0 -> "3.0", not "3"); leaves values with a
 * decimal point or exponent (3.14, 1e10) and inf/nan untouched. */
static int format_float(char* buf, size_t size, double val) {
    int len = snprintf(buf, size, "%g", val);
    if (len < 0 || (size_t)len + 3 >= size) return len;
    bool has_marker = false;
    for (int i = 0; i < len; i++) {
        char ch = buf[i];
        if (ch == '.' || ch == 'e' || ch == 'E' ||
            (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')) {
            has_marker = true;
            break;
        }
    }
    if (!has_marker) {
        buf[len++] = '.';
        buf[len++] = '0';
        buf[len] = '\0';
    }
    return len;
}

/* Format a matrix value as int (if exact) or float with 2 decimals. */
static int format_matrix_value(char* buf, size_t size, double val) {
    if (val == (double)(int64_t)val && val >= -1e15 && val <= 1e15) {
        return snprintf(buf, size, "%" PRId64, (int64_t)val);
    }
    return snprintf(buf, size, "%.2f", val);
}

/* Pretty-print a matrix with column-aligned formatting. */
static void print_matrix(ObjMatrix* m, FILE* stream) {
    fprintf(stream, "matrix(%dx%d):\n", m->rows, m->cols);

    /* Two-pass formatting: compute column widths, then print aligned */
    int* col_widths = ALLOC(int, m->cols);
    for (int c = 0; c < m->cols; c++) col_widths[c] = 1;

    for (int r = 0; r < m->rows; r++) {
        for (int c = 0; c < m->cols; c++) {
            char tmp[32];
            int len = format_matrix_value(tmp, sizeof(tmp), m->data[r * m->cols + c]);
            if (len > col_widths[c]) col_widths[c] = len;
        }
    }

    for (int r = 0; r < m->rows; r++) {
        fprintf(stream, "| ");
        for (int c = 0; c < m->cols; c++) {
            char tmp[32];
            format_matrix_value(tmp, sizeof(tmp), m->data[r * m->cols + c]);
            fprintf(stream, "%*s", col_widths[c], tmp);
            if (c < m->cols - 1) fprintf(stream, "  ");
        }
        fprintf(stream, " |");
        if (r < m->rows - 1) fprintf(stream, "\n");
    }
    FREE(col_widths);
}

static void print_object(Value value, FILE* stream) {
    if (OBJ_TYPE(value) == OBJ_MATRIX) {
        /* Matrix uses special column-aligned pretty-print format */
        print_matrix(AS_MATRIX(value), stream);
        return;
    }
    /* All other object types: delegate to value_to_string */
    StringBuffer sb;
    string_buffer_init(&sb);
    value_to_string(value, &sb);
    const char* s = string_buffer_to_cstr(&sb);
    fprintf(stream, "%s", s);
    string_buffer_free(&sb);
}

void value_print(Value value, FILE* stream) {
    switch (value.type) {
        case VAL_BOOL:
            fprintf(stream, "%s", AS_BOOL(value) ? "true" : "false");
            break;
        case VAL_INT:
            fprintf(stream, "%" PRId64, AS_INT(value));
            break;
        case VAL_FLOAT: {
            char fbuf[40];
            format_float(fbuf, sizeof(fbuf), AS_FLOAT(value));
            fprintf(stream, "%s", fbuf);
            break;
        }
        case VAL_OBJ:
            print_object(value, stream);
            break;
    }
}

bool values_equal(Value a, Value b) {
    if (a.type != b.type) return false;

    switch (a.type) {
        case VAL_BOOL:   return AS_BOOL(a) == AS_BOOL(b);
        case VAL_INT:    return AS_INT(a) == AS_INT(b);
        case VAL_FLOAT:  return AS_FLOAT(a) == AS_FLOAT(b);
        case VAL_OBJ: {
            if (AS_OBJ(a) == AS_OBJ(b)) return true;  /* Same pointer = always equal */
            if (AS_OBJ(a)->type != AS_OBJ(b)->type) return false;

            /* Structural equality for dicts */
            if (IS_DICT(a)) {
                ObjDict* da = AS_DICT(a);
                ObjDict* db = AS_DICT(b);
                if (da->table.count != db->table.count) return false;
                /* Check every entry in A exists with equal value in B */
                { int found = 0; ValueEntry* entry;
                VALUE_TABLE_FOREACH(&da->table, entry) {
                    Value found_val;
                    if (!value_table_get(&db->table, entry->key, &found_val)) return false;
                    if (!values_equal(entry->value, found_val)) return false;
                    if (++found == da->table.count) break;
                }}
                return true;
            }

            /* Structural equality for sets */
            if (IS_SET(a)) {
                ObjSet* sa = AS_SET(a);
                ObjSet* sb = AS_SET(b);
                if (sa->table.count != sb->table.count) return false;
                /* Check every element in A exists in B */
                { int found = 0; ValueEntry* entry;
                VALUE_TABLE_FOREACH(&sa->table, entry) {
                    if (!value_table_get(&sb->table, entry->key, NULL)) return false;
                    if (++found == sa->table.count) break;
                }}
                return true;
            }

            /* Structural equality for tuples */
            if (IS_TUPLE(a)) {
                if (!IS_TUPLE(b)) return false;
                ObjTuple* ta = AS_TUPLE(a);
                ObjTuple* tb = AS_TUPLE(b);
                if (ta->count != tb->count) return false;
                for (int i = 0; i < ta->count; i++) {
                    if (!values_equal(ta->elements[i], tb->elements[i])) return false;
                }
                return true;
            }

            /* Structural equality for matrices */
            if (IS_MATRIX(a)) {
                if (!IS_MATRIX(b)) return false;
                ObjMatrix* ma = AS_MATRIX(a);
                ObjMatrix* mb = AS_MATRIX(b);
                if (ma->rows != mb->rows || ma->cols != mb->cols) return false;
                for (int i = 0; i < ma->rows * ma->cols; i++) {
                    if (ma->data[i] != mb->data[i]) return false;
                }
                return true;
            }

            /* Content equality for byte buffers */
            if (IS_BYTES(a)) {
                if (!IS_BYTES(b)) return false;
                ObjBytes* ba = AS_BYTES(a);
                ObjBytes* bb = AS_BYTES(b);
                if (ba->length != bb->length) return false;
                if (ba->length == 0) return true;
                return memcmp(ba->data, bb->data, (size_t)ba->length) == 0;
            }

            /* Structural equality for result[T] / maybe[T] variants:
             * same discriminant flag and equal payloads. */
            if (IS_RESULT(a) || IS_MAYBE(a)) {
                ObjVariant* va = AS_VARIANT(a);
                ObjVariant* vb = AS_VARIANT(b);
                if (va->flag != vb->flag) return false;
                return values_equal(va->payload, vb->payload);
            }

            /* String equality: pointer equality (interned) */
            /* Arrays: pointer equality (not structural) */
            return false;
        }
        default:         return false;
    }
}

void value_to_string(Value value, StringBuffer* buf) {
    char tmp[64];
    int len;

    switch (value.type) {
        case VAL_BOOL:
            if (AS_BOOL(value)) {
                string_buffer_append(buf, "true", 4);
            } else {
                string_buffer_append(buf, "false", 5);
            }
            break;
        case VAL_INT:
            len = snprintf(tmp, sizeof(tmp), "%" PRId64, AS_INT(value));
            string_buffer_append(buf, tmp, len);
            break;
        case VAL_FLOAT:
            len = format_float(tmp, sizeof(tmp), AS_FLOAT(value));
            string_buffer_append(buf, tmp, len);
            break;
        case VAL_OBJ:
            if (OBJ_TYPE(value) == OBJ_STRING) {
                ObjString* str = AS_STRING(value);
                string_buffer_append(buf, str->chars, str->length);
            } else if (OBJ_TYPE(value) == OBJ_FUNCTION) {
                ObjFunction* fn = AS_FUNCTION(value);
                if (fn->name != NULL) {
                    string_buffer_append(buf, "<fn ", 4);
                    string_buffer_append(buf, fn->name->chars, fn->name->length);
                    string_buffer_append(buf, ">", 1);
                } else {
                    string_buffer_append(buf, "<fn script>", 11);
                }
            } else if (OBJ_TYPE(value) == OBJ_CLOSURE) {
                ObjClosure* closure = AS_CLOSURE(value);
                ObjFunction* fn = closure->function;
                if (fn->name != NULL) {
                    string_buffer_append(buf, "<fn ", 4);
                    string_buffer_append(buf, fn->name->chars, fn->name->length);
                    string_buffer_append(buf, ">", 1);
                } else {
                    string_buffer_append(buf, "<fn script>", 11);
                }
            } else if (OBJ_TYPE(value) == OBJ_UPVALUE) {
                string_buffer_append(buf, "upvalue", 7);
            } else if (OBJ_TYPE(value) == OBJ_CLASS) {
                ObjClass* klass = AS_CLASS(value);
                string_buffer_append(buf, "<breed ", 7);
                string_buffer_append(buf, klass->name->chars, klass->name->length);
                string_buffer_append(buf, ">", 1);
            } else if (OBJ_TYPE(value) == OBJ_INSTANCE) {
                ObjInstance* instance = AS_INSTANCE(value);
                string_buffer_append(buf, "<", 1);
                string_buffer_append(buf, instance->klass->name->chars, instance->klass->name->length);
                string_buffer_append(buf, " instance>", 10);
            } else if (OBJ_TYPE(value) == OBJ_NATIVE) {
                string_buffer_append(buf, "<native fn>", 11);
            } else if (OBJ_TYPE(value) == OBJ_DICT) {
                ObjDict* dict = AS_DICT(value);
                string_buffer_append(buf, "{", 1);
                int printed = 0;
                ValueEntry* entry;
                VALUE_TABLE_FOREACH(&dict->table, entry) {
                    if (printed > 0) string_buffer_append(buf, ", ", 2);
                    if (IS_STRING(entry->key)) {
                        string_buffer_append(buf, "\"", 1);
                        value_to_string(entry->key, buf);
                        string_buffer_append(buf, "\"", 1);
                    } else {
                        value_to_string(entry->key, buf);
                    }
                    string_buffer_append(buf, ": ", 2);
                    if (IS_STRING(entry->value)) {
                        string_buffer_append(buf, "\"", 1);
                        value_to_string(entry->value, buf);
                        string_buffer_append(buf, "\"", 1);
                    } else {
                        value_to_string(entry->value, buf);
                    }
                    if (++printed == dict->table.count) break;
                }
                string_buffer_append(buf, "}", 1);
            } else if (OBJ_TYPE(value) == OBJ_SET) {
                ObjSet* set = AS_SET(value);
                string_buffer_append(buf, "{", 1);
                int printed = 0;
                ValueEntry* sentry;
                VALUE_TABLE_FOREACH(&set->table, sentry) {
                    if (printed > 0) string_buffer_append(buf, ", ", 2);
                    if (IS_STRING(sentry->key)) {
                        string_buffer_append(buf, "\"", 1);
                        value_to_string(sentry->key, buf);
                        string_buffer_append(buf, "\"", 1);
                    } else {
                        value_to_string(sentry->key, buf);
                    }
                    if (++printed == set->table.count) break;
                }
                string_buffer_append(buf, "}", 1);
            } else if (OBJ_TYPE(value) == OBJ_TUPLE) {
                ObjTuple* tuple = AS_TUPLE(value);
                string_buffer_append(buf, "(", 1);
                for (int i = 0; i < tuple->count; i++) {
                    if (i > 0) string_buffer_append(buf, ", ", 2);
                    if (IS_STRING(tuple->elements[i])) {
                        string_buffer_append(buf, "\"", 1);
                        value_to_string(tuple->elements[i], buf);
                        string_buffer_append(buf, "\"", 1);
                    } else {
                        value_to_string(tuple->elements[i], buf);
                    }
                }
                string_buffer_append(buf, ")", 1);
            } else if (OBJ_TYPE(value) == OBJ_MATRIX) {
                ObjMatrix* m = AS_MATRIX(value);
                string_buffer_append(buf, "[", 1);
                for (int r = 0; r < m->rows; r++) {
                    if (r > 0) string_buffer_append(buf, ", ", 2);
                    string_buffer_append(buf, "[", 1);
                    for (int c = 0; c < m->cols; c++) {
                        if (c > 0) string_buffer_append(buf, ", ", 2);
                        char mbuf[32];
                        int mlen = format_matrix_value(mbuf, sizeof(mbuf), m->data[r * m->cols + c]);
                        string_buffer_append(buf, mbuf, mlen);
                    }
                    string_buffer_append(buf, "]", 1);
                }
                string_buffer_append(buf, "]", 1);
            } else if (OBJ_TYPE(value) == OBJ_BYTES) {
                ObjBytes* bytes = AS_BYTES(value);
                len = snprintf(tmp, sizeof(tmp), "<bytes %d>", bytes->length);
                string_buffer_append(buf, tmp, len);
            } else if (OBJ_TYPE(value) == OBJ_ARRAY) {
                ObjArray* arr = AS_ARRAY(value);
                string_buffer_append(buf, "[", 1);
                for (int i = 0; i < arr->elements.count; i++) {
                    if (i > 0) string_buffer_append(buf, ", ", 2);
                    Value elem = ARRAY_GET(arr->elements, Value, i);
                    if (IS_STRING(elem)) {
                        string_buffer_append(buf, "\"", 1);
                        value_to_string(elem, buf);
                        string_buffer_append(buf, "\"", 1);
                    } else {
                        value_to_string(elem, buf);
                    }
                }
                string_buffer_append(buf, "]", 1);
            } else if (OBJ_TYPE(value) == OBJ_RESULT) {
                ObjVariant* variant = AS_VARIANT(value);
                if (variant->flag) {
                    string_buffer_append(buf, "ok(", 3);
                } else {
                    string_buffer_append(buf, "err(", 4);
                }
                if (IS_STRING(variant->payload)) {
                    string_buffer_append(buf, "\"", 1);
                    value_to_string(variant->payload, buf);
                    string_buffer_append(buf, "\"", 1);
                } else {
                    value_to_string(variant->payload, buf);
                }
                string_buffer_append(buf, ")", 1);
            } else if (OBJ_TYPE(value) == OBJ_MAYBE) {
                ObjVariant* variant = AS_VARIANT(value);
                if (variant->flag) {
                    string_buffer_append(buf, "something(", 10);
                    if (IS_STRING(variant->payload)) {
                        string_buffer_append(buf, "\"", 1);
                        value_to_string(variant->payload, buf);
                        string_buffer_append(buf, "\"", 1);
                    } else {
                        value_to_string(variant->payload, buf);
                    }
                    string_buffer_append(buf, ")", 1);
                } else {
                    string_buffer_append(buf, "nothing", 7);
                }
            }
            break;
    }
}

/* --- Hashing --- */

static uint32_t hash_int64(int64_t v) {
    uint64_t x = (uint64_t)v;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    x = x ^ (x >> 31);
    return (uint32_t)(x & 0xFFFFFFFF);
}

static uint32_t hash_double(double v) {
    if (v == 0.0) v = 0.0; /* Normalize -0.0 to +0.0 */
    uint64_t bits;
    memcpy(&bits, &v, sizeof(bits));
    if ((bits & 0x7FF0000000000000ULL) == 0x7FF0000000000000ULL &&
        (bits & 0x000FFFFFFFFFFFFFULL) != 0) {
        bits = 0x7FF8000000000000ULL; /* Canonical NaN */
    }
    memcpy(&v, &bits, sizeof(v));
    return fnv1a_hash((const char*)&v, sizeof(v));
}

uint32_t value_hash(Value value) {
    switch (value.type) {
        case VAL_BOOL:  return AS_BOOL(value) ? 1u : 0u;
        case VAL_INT:   return hash_int64(AS_INT(value));
        case VAL_FLOAT: return hash_double(AS_FLOAT(value));
        case VAL_OBJ:
            if (IS_STRING(value)) {
                return AS_STRING(value)->hash;
            }
            if (IS_TUPLE(value)) {
                ObjTuple* tuple = AS_TUPLE(value);
                uint32_t hash = 2166136261u;  /* FNV offset basis */
                for (int i = 0; i < tuple->count; i++) {
                    uint32_t elem_hash = value_hash(tuple->elements[i]);
                    hash ^= elem_hash;
                    hash *= 16777619u;  /* FNV prime */
                }
                return hash;
            }
            if (IS_BYTES(value)) {
                ObjBytes* bytes = AS_BYTES(value);
                return fnv1a_hash((const char*)bytes->data, (size_t)bytes->length);
            }
            return 0;
    }
    return 0;
}

bool value_is_hashable(Value value) {
    switch (value.type) {
        case VAL_BOOL:
        case VAL_INT:
        case VAL_FLOAT:
            return true;
        case VAL_OBJ:
            if (IS_STRING(value)) return true;
            if (IS_BYTES(value)) return true;
            if (IS_TUPLE(value)) {
                ObjTuple* tuple = AS_TUPLE(value);
                for (int i = 0; i < tuple->count; i++) {
                    if (!value_is_hashable(tuple->elements[i])) return false;
                }
                return true;
            }
            return false;
    }
    return false;
}
