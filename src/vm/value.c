#include "vm/value.h"
#include "vm/object.h"
#include "common/strings.h"
#include "common/table.h"
#include "common/memory.h"
#include <stdio.h>
#include <string.h>
#include <inttypes.h>

static void print_object(Value value, FILE* stream) {
    switch (OBJ_TYPE(value)) {
        case OBJ_STRING:
            fprintf(stream, "%s", AS_CSTRING(value));
            break;
        case OBJ_FUNCTION: {
            ObjFunction* fn = AS_FUNCTION(value);
            if (fn->name != NULL) {
                fprintf(stream, "<fn %s>", fn->name->chars);
            } else {
                fprintf(stream, "<fn script>");
            }
            break;
        }
        case OBJ_CLOSURE: {
            ObjClosure* closure = AS_CLOSURE(value);
            ObjFunction* fn = closure->function;
            if (fn->name != NULL) {
                fprintf(stream, "<fn %s>", fn->name->chars);
            } else {
                fprintf(stream, "<fn script>");
            }
            break;
        }
        case OBJ_UPVALUE:
            fprintf(stream, "upvalue");
            break;
        case OBJ_ARRAY: {
            ObjArray* arr = AS_ARRAY(value);
            fprintf(stream, "[");
            for (int i = 0; i < arr->elements.count; i++) {
                if (i > 0) fprintf(stream, ", ");
                Value elem = ARRAY_GET(arr->elements, Value, i);
                if (IS_STRING(elem)) {
                    fprintf(stream, "\"");
                    value_print(elem, stream);
                    fprintf(stream, "\"");
                } else {
                    value_print(elem, stream);
                }
            }
            fprintf(stream, "]");
            break;
        }
        case OBJ_CLASS: {
            ObjClass* klass = AS_CLASS(value);
            fprintf(stream, "<breed %s>", klass->name->chars);
            break;
        }
        case OBJ_INSTANCE: {
            ObjInstance* instance = AS_INSTANCE(value);
            fprintf(stream, "<%s instance>", instance->klass->name->chars);
            break;
        }
        case OBJ_DICT: {
            ObjDict* dict = AS_DICT(value);
            fprintf(stream, "{");
            int printed = 0;
            for (int i = 0; i < dict->table.capacity; i++) {
                ValueEntry* entry = &dict->table.entries[i];
                if (entry->is_occupied && !entry->is_tombstone) {
                    if (printed > 0) fprintf(stream, ", ");
                    if (IS_STRING(entry->key)) {
                        fprintf(stream, "\"");
                        value_print(entry->key, stream);
                        fprintf(stream, "\"");
                    } else {
                        value_print(entry->key, stream);
                    }
                    fprintf(stream, ": ");
                    if (IS_STRING(entry->value)) {
                        fprintf(stream, "\"");
                        value_print(entry->value, stream);
                        fprintf(stream, "\"");
                    } else {
                        value_print(entry->value, stream);
                    }
                    printed++;
                }
            }
            fprintf(stream, "}");
            break;
        }
        case OBJ_SET: {
            ObjSet* set = AS_SET(value);
            fprintf(stream, "{");
            int printed = 0;
            for (int i = 0; i < set->table.capacity; i++) {
                ValueEntry* entry = &set->table.entries[i];
                if (entry->is_occupied && !entry->is_tombstone) {
                    if (printed > 0) fprintf(stream, ", ");
                    if (IS_STRING(entry->key)) {
                        fprintf(stream, "\"");
                        value_print(entry->key, stream);
                        fprintf(stream, "\"");
                    } else {
                        value_print(entry->key, stream);
                    }
                    printed++;
                }
            }
            fprintf(stream, "}");
            break;
        }
        case OBJ_TUPLE: {
            ObjTuple* tuple = AS_TUPLE(value);
            fprintf(stream, "(");
            for (int i = 0; i < tuple->count; i++) {
                if (i > 0) fprintf(stream, ", ");
                if (IS_STRING(tuple->elements[i])) {
                    fprintf(stream, "\"");
                    value_print(tuple->elements[i], stream);
                    fprintf(stream, "\"");
                } else {
                    value_print(tuple->elements[i], stream);
                }
            }
            fprintf(stream, ")");
            break;
        }
        case OBJ_MATRIX: {
            ObjMatrix* m = AS_MATRIX(value);
            fprintf(stream, "matrix(%dx%d):\n", m->rows, m->cols);

            /* Two-pass formatting: compute column widths, then print aligned */
            /* Pass 1: determine max width per column */
            int* col_widths = ALLOC(int, m->cols);
            for (int c = 0; c < m->cols; c++) col_widths[c] = 1;

            for (int r = 0; r < m->rows; r++) {
                for (int c = 0; c < m->cols; c++) {
                    char tmp[32];
                    double val = m->data[r * m->cols + c];
                    if (val == (double)(int64_t)val && val >= -1e15 && val <= 1e15) {
                        snprintf(tmp, sizeof(tmp), "%" PRId64, (int64_t)val);
                    } else {
                        snprintf(tmp, sizeof(tmp), "%.2f", val);
                    }
                    int len = (int)strlen(tmp);
                    if (len > col_widths[c]) col_widths[c] = len;
                }
            }

            /* Pass 2: print rows with alignment */
            for (int r = 0; r < m->rows; r++) {
                fprintf(stream, "| ");
                for (int c = 0; c < m->cols; c++) {
                    char tmp[32];
                    double val = m->data[r * m->cols + c];
                    if (val == (double)(int64_t)val && val >= -1e15 && val <= 1e15) {
                        snprintf(tmp, sizeof(tmp), "%" PRId64, (int64_t)val);
                    } else {
                        snprintf(tmp, sizeof(tmp), "%.2f", val);
                    }
                    fprintf(stream, "%*s", col_widths[c], tmp);
                    if (c < m->cols - 1) fprintf(stream, "  ");
                }
                fprintf(stream, " |");
                if (r < m->rows - 1) fprintf(stream, "\n");
            }
            FREE(col_widths);
            break;
        }
        case OBJ_NATIVE:
            fprintf(stream, "<native fn>");
            break;
    }
}

void value_print(Value value, FILE* stream) {
    switch (value.type) {
        case VAL_BOOL:
            fprintf(stream, "%s", AS_BOOL(value) ? "true" : "false");
            break;
        case VAL_INT:
            fprintf(stream, "%" PRId64, AS_INT(value));
            break;
        case VAL_FLOAT:
            fprintf(stream, "%g", AS_FLOAT(value));
            break;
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
                for (int i = 0; i < da->table.capacity; i++) {
                    ValueEntry* entry = &da->table.entries[i];
                    if (!entry->is_occupied || entry->is_tombstone) continue;
                    Value found_val;
                    if (!value_table_get(&db->table, entry->key, &found_val)) return false;
                    if (!values_equal(entry->value, found_val)) return false;
                }
                return true;
            }

            /* Structural equality for sets */
            if (IS_SET(a)) {
                ObjSet* sa = AS_SET(a);
                ObjSet* sb = AS_SET(b);
                if (sa->table.count != sb->table.count) return false;
                /* Check every element in A exists in B */
                for (int i = 0; i < sa->table.capacity; i++) {
                    ValueEntry* entry = &sa->table.entries[i];
                    if (!entry->is_occupied || entry->is_tombstone) continue;
                    if (!value_table_get(&sb->table, entry->key, NULL)) return false;
                }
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
            len = snprintf(tmp, sizeof(tmp), "%g", AS_FLOAT(value));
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
                for (int i = 0; i < dict->table.capacity; i++) {
                    ValueEntry* entry = &dict->table.entries[i];
                    if (entry->is_occupied && !entry->is_tombstone) {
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
                        printed++;
                    }
                }
                string_buffer_append(buf, "}", 1);
            } else if (OBJ_TYPE(value) == OBJ_SET) {
                ObjSet* set = AS_SET(value);
                string_buffer_append(buf, "{", 1);
                int printed = 0;
                for (int i = 0; i < set->table.capacity; i++) {
                    ValueEntry* entry = &set->table.entries[i];
                    if (entry->is_occupied && !entry->is_tombstone) {
                        if (printed > 0) string_buffer_append(buf, ", ", 2);
                        if (IS_STRING(entry->key)) {
                            string_buffer_append(buf, "\"", 1);
                            value_to_string(entry->key, buf);
                            string_buffer_append(buf, "\"", 1);
                        } else {
                            value_to_string(entry->key, buf);
                        }
                        printed++;
                    }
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
                        double val = m->data[r * m->cols + c];
                        if (val == (double)(int64_t)val && val >= -1e15 && val <= 1e15) {
                            snprintf(mbuf, sizeof(mbuf), "%" PRId64, (int64_t)val);
                        } else {
                            snprintf(mbuf, sizeof(mbuf), "%.2f", val);
                        }
                        string_buffer_append(buf, mbuf, (int)strlen(mbuf));
                    }
                    string_buffer_append(buf, "]", 1);
                }
                string_buffer_append(buf, "]", 1);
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
