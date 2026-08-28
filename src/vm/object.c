#include "vm/object.h"
#include "compiler/chunk.h"
#include "common/memory.h"
#include <string.h>
#include <stdio.h>

/* Global intern table for string deduplication. */
static Table intern_table;

/* Global linked list of all heap objects (for tracking). */
static Obj* objects = NULL;

/* Initialize object header and link into the global object list. */
#define INIT_OBJ(ptr, obj_type) do { \
    (ptr)->obj.type = (obj_type);    \
    (ptr)->obj.ref_count = 1;        \
    (ptr)->obj.next = objects;       \
    objects = (Obj*)(ptr);           \
} while(0)

ObjFunction* new_function(void) {
    ObjFunction* fn = ALLOC(ObjFunction, 1);
    if (fn == NULL) return NULL;

    INIT_OBJ(fn, OBJ_FUNCTION);

    fn->arity = 0;
    fn->upvalue_count = 0;
    fn->name = NULL;
    chunk_init(&fn->chunk);

    return fn;
}

ObjClosure* new_closure(ObjFunction* function) {
    /* Allocate upvalue pointer array */
    ObjUpvalue** upvalues = ALLOC(ObjUpvalue*, function->upvalue_count);
    for (int i = 0; i < function->upvalue_count; i++) {
        upvalues[i] = NULL;
    }

    ObjClosure* closure = ALLOC(ObjClosure, 1);
    if (closure == NULL) return NULL;

    INIT_OBJ(closure, OBJ_CLOSURE);

    closure->function = function;
    closure->upvalues = upvalues;
    closure->upvalue_count = function->upvalue_count;

    return closure;
}

ObjUpvalue* new_upvalue(Value* slot) {
    ObjUpvalue* upvalue = ALLOC(ObjUpvalue, 1);
    if (upvalue == NULL) return NULL;

    INIT_OBJ(upvalue, OBJ_UPVALUE);

    upvalue->location = slot;
    upvalue->closed = BOOL_VAL(false); /* Sentinel */
    upvalue->next = NULL;

    return upvalue;
}

ObjClass* new_class(ObjString* name) {
    ObjClass* klass = ALLOC(ObjClass, 1);
    if (klass == NULL) return NULL;

    INIT_OBJ(klass, OBJ_CLASS);

    klass->name = name;
    table_init(&klass->methods);
    klass->field_names = NULL;
    klass->field_count = 0;
    klass->superclass = NULL;

    return klass;
}

ObjInstance* new_instance(ObjClass* klass) {
    ObjInstance* instance = ALLOC(ObjInstance, 1);
    if (instance == NULL) return NULL;

    INIT_OBJ(instance, OBJ_INSTANCE);

    instance->klass = klass;
    value_table_init(&instance->fields);

    return instance;
}

ObjNative* new_native(NativeFn function, int arity, const char* name) {
    ObjNative* native = ALLOC(ObjNative, 1);
    if (native == NULL) return NULL;

    INIT_OBJ(native, OBJ_NATIVE);

    native->function = function;
    native->arity = arity;
    native->name = name;

    return native;
}

/* Allocate a tagged variant (shared by result[T] and maybe[T]). */
static ObjVariant* new_variant(ObjType type, bool flag, Value payload) {
    ObjVariant* v = ALLOC(ObjVariant, 1);
    if (v == NULL) return NULL;

    INIT_OBJ(v, type);

    v->flag = flag;
    v->payload = payload;

    return v;
}

ObjVariant* new_result_ok(Value value) {
    value_retain(value);
    return new_variant(OBJ_RESULT, true, value);
}

ObjVariant* new_result_err(ObjString* msg) {
    /* Ownership of the caller's reference to msg transfers to the variant
     * (copy_string/take_string already set ref_count = 1), so no extra retain. */
    return new_variant(OBJ_RESULT, false, OBJ_VAL(msg));
}

ObjVariant* new_maybe_something(Value value) {
    value_retain(value);
    return new_variant(OBJ_MAYBE, true, value);
}

ObjVariant* new_maybe_nothing(void) {
    /* nothing carries no payload; use a non-object sentinel so obj_release's
     * value_release(payload) is a harmless no-op. */
    return new_variant(OBJ_MAYBE, false, BOOL_VAL(false));
}

ObjArray* new_array(ElemTypeKind elem_type) {
    ObjArray* arr = ALLOC(ObjArray, 1);
    if (arr == NULL) return NULL;

    INIT_OBJ(arr, OBJ_ARRAY);

    arr->element_type = elem_type;
    ARRAY_INIT(arr->elements, Value);

    return arr;
}

ObjDict* new_dict(ElemTypeKind key_type, ElemTypeKind val_type) {
    ObjDict* dict = ALLOC(ObjDict, 1);
    if (dict == NULL) return NULL;

    INIT_OBJ(dict, OBJ_DICT);

    dict->key_type = key_type;
    dict->value_type = val_type;
    value_table_init(&dict->table);

    return dict;
}

ObjSet* new_set(ElemTypeKind elem_type) {
    ObjSet* set = ALLOC(ObjSet, 1);
    if (set == NULL) return NULL;

    INIT_OBJ(set, OBJ_SET);

    set->element_type = elem_type;
    value_table_init(&set->table);

    return set;
}

ObjTuple* new_tuple(Value* elements, int count) {
    ObjTuple* tuple = ALLOC(ObjTuple, 1);
    if (tuple == NULL) return NULL;

    INIT_OBJ(tuple, OBJ_TUPLE);

    tuple->count = count;
    tuple->elements = ALLOC(Value, count);
    for (int i = 0; i < count; i++) {
        tuple->elements[i] = elements[i];
        value_retain(elements[i]);  /* Retain heap-allocated elements */
    }

    return tuple;
}

/* Maximum element count for a single matrix (16M doubles = 128 MB). Guards
 * against rows*cols overflowing and under-allocating the backing store. */
#define MATRIX_MAX_ELEMS (16 * 1024 * 1024)
/* Byte buffers are capped at 256 MB, matching STR_MAX_LEN in str_mod.c. */
#define BYTES_MAX_LEN (256 * 1024 * 1024)

ObjMatrix* new_matrix(int rows, int cols, double fill_value) {
    /* Validate dimensions in 64-bit before allocating: rows*cols in plain int
     * can overflow and under-allocate, yielding heap out-of-bounds on access. */
    if (rows <= 0 || cols <= 0) return NULL;
    int64_t n = (int64_t)rows * (int64_t)cols;
    if (n > MATRIX_MAX_ELEMS) return NULL;

    ObjMatrix* matrix = ALLOC(ObjMatrix, 1);
    if (matrix == NULL) return NULL;

    INIT_OBJ(matrix, OBJ_MATRIX);

    matrix->rows = rows;
    matrix->cols = cols;
    matrix->data = ALLOC(double, (size_t)n);
    if (matrix->data == NULL) return NULL;
    for (int64_t i = 0; i < n; i++) {
        matrix->data[i] = fill_value;
    }

    return matrix;
}

ObjBytes* new_bytes_zero(int length) {
    if (length < 0 || length > BYTES_MAX_LEN) return NULL;

    ObjBytes* bytes = ALLOC(ObjBytes, 1);
    if (bytes == NULL) return NULL;

    INIT_OBJ(bytes, OBJ_BYTES);

    bytes->length = length;
    bytes->data = NULL;
    if (length > 0) {
        bytes->data = ALLOC(uint8_t, (size_t)length);
        if (bytes->data == NULL) {
            FREE(bytes);
            return NULL;
        }
        memset(bytes->data, 0, (size_t)length);
    }

    return bytes;
}

ObjBytes* new_bytes_from_data(uint8_t* data, int length) {
    if (data == NULL && length > 0) return NULL;
    if (length < 0 || length > BYTES_MAX_LEN) {
        free(data);
        return NULL;
    }

    ObjBytes* bytes = ALLOC(ObjBytes, 1);
    if (bytes == NULL) {
        free(data);
        return NULL;
    }

    INIT_OBJ(bytes, OBJ_BYTES);

    bytes->length = length;
    bytes->data = data;

    return bytes;
}

void intern_table_init(void) {
    table_init(&intern_table);
    objects = NULL;
}

void intern_table_free(void) {
    /* Free all tracked objects. */
    Obj* obj = objects;
    while (obj != NULL) {
        Obj* next = obj->next;
        obj_free(obj);
        obj = next;
    }
    objects = NULL;
    table_free(&intern_table);
}

/* Allocate a new ObjString struct (not the chars). */
static ObjString* allocate_string(char* chars, int length, uint32_t hash) {
    ObjString* string = ALLOC(ObjString, 1);
    if (string == NULL) return NULL;

    INIT_OBJ(string, OBJ_STRING);

    string->length = length;
    string->codepoint_count = -1;
    string->hash = hash;
    string->chars = chars;

    /* Intern: store in table (key is the chars, value is the ObjString*). */
    table_set(&intern_table, chars, length, string);

    return string;
}

ObjString* copy_string(const char* chars, int length) {
    uint32_t hash = fnv1a_hash(chars, length);

    /* Check if already interned. */
    const char* interned = table_find_string(&intern_table, chars, length, hash);
    if (interned != NULL) {
        /* Found existing string; retrieve the ObjString from the table. */
        ObjString* existing = (ObjString*)table_get(&intern_table, interned, length);
        if (existing != NULL) {
            obj_retain((Obj*)existing);
            return existing;
        }
    }

    /* Allocate new chars and copy. */
    char* heap_chars = ALLOC(char, length + 1);
    if (heap_chars == NULL) return NULL;
    /* Guard the zero-length case: memcpy(dst, NULL, 0) is undefined behaviour
     * (UBSan flags the null source), and an empty string copies nothing. */
    if (length > 0) memcpy(heap_chars, chars, (size_t)length);
    heap_chars[length] = '\0';

    return allocate_string(heap_chars, length, hash);
}

ObjString* take_string(char* chars, int length) {
    uint32_t hash = fnv1a_hash(chars, length);

    /* Check if already interned. */
    const char* interned = table_find_string(&intern_table, chars, length, hash);
    if (interned != NULL) {
        ObjString* existing = (ObjString*)table_get(&intern_table, interned, length);
        if (existing != NULL) {
            obj_retain((Obj*)existing);
            FREE(chars);  /* Free the passed-in chars since we use the existing one. */
            return existing;
        }
    }

    return allocate_string(chars, length, hash);
}

void obj_retain(Obj* obj) {
    if (obj == NULL) return;
    obj->ref_count++;
}

void obj_release(Obj* obj) {
    if (obj == NULL) return;
    obj->ref_count--;
    if (obj->ref_count <= 0) {
        /* Remove from intern table if it's a string. */
        if (obj->type == OBJ_STRING) {
            ObjString* str = (ObjString*)obj;
            table_delete(&intern_table, str->chars, str->length);
        }

        /* Release contained Values before list removal.
         * This is done here (not in obj_free) because obj_free is also
         * called during bulk intern_table_free, where cascading release
         * would corrupt the objects linked list being iterated. */
        if (obj->type == OBJ_ARRAY) {
            ObjArray* arr = (ObjArray*)obj;
            for (int i = 0; i < arr->elements.count; i++) {
                Value elem = ARRAY_GET(arr->elements, Value, i);
                value_release(elem);
            }
        }

        if (obj->type == OBJ_DICT) {
            ObjDict* dict = (ObjDict*)obj;
            for (int i = 0; i < dict->table.capacity; i++) {
                ValueEntry* entry = &dict->table.entries[i];
                if (entry->is_occupied && !entry->is_tombstone) {
                    value_release(entry->key);
                    value_release(entry->value);
                }
            }
        }

        if (obj->type == OBJ_SET) {
            ObjSet* set = (ObjSet*)obj;
            for (int i = 0; i < set->table.capacity; i++) {
                ValueEntry* entry = &set->table.entries[i];
                if (entry->is_occupied && !entry->is_tombstone) {
                    value_release(entry->key);
                }
            }
        }

        if (obj->type == OBJ_TUPLE) {
            ObjTuple* tuple = (ObjTuple*)obj;
            for (int i = 0; i < tuple->count; i++) {
                value_release(tuple->elements[i]);
            }
        }

        if (obj->type == OBJ_RESULT || obj->type == OBJ_MAYBE) {
            ObjVariant* variant = (ObjVariant*)obj;
            value_release(variant->payload);
        }

        /* Remove from objects linked list. */
        if (objects == obj) {
            objects = obj->next;
        } else {
            Obj* prev = objects;
            while (prev != NULL && prev->next != obj) {
                prev = prev->next;
            }
            if (prev != NULL) {
                prev->next = obj->next;
            }
        }

        obj_free(obj);
    }
}

/* --- UTF-8 codepoint helpers --- */

int utf8_decode(const char* s, int len, uint32_t* codepoint) {
    if (len <= 0) { *codepoint = 0; return 0; }
    uint8_t c = (uint8_t)s[0];
    if (c < 0x80) {
        *codepoint = c;
        return 1;
    } else if ((c & 0xE0) == 0xC0 && len >= 2) {
        *codepoint = ((uint32_t)(c & 0x1F) << 6) | ((uint32_t)(s[1] & 0x3F));
        return 2;
    } else if ((c & 0xF0) == 0xE0 && len >= 3) {
        *codepoint = ((uint32_t)(c & 0x0F) << 12) |
                     ((uint32_t)(s[1] & 0x3F) << 6) |
                     ((uint32_t)(s[2] & 0x3F));
        return 3;
    } else if ((c & 0xF8) == 0xF0 && len >= 4) {
        *codepoint = ((uint32_t)(c & 0x07) << 18) |
                     ((uint32_t)(s[1] & 0x3F) << 12) |
                     ((uint32_t)(s[2] & 0x3F) << 6) |
                     ((uint32_t)(s[3] & 0x3F));
        return 4;
    }
    *codepoint = 0xFFFD; /* replacement character */
    return 1;
}

int utf8_codepoint_count(const char* s, int byte_len) {
    int count = 0;
    int i = 0;
    while (i < byte_len) {
        uint32_t cp;
        i += utf8_decode(s + i, byte_len - i, &cp);
        count++;
    }
    return count;
}

int string_codepoint_count(ObjString* string) {
    if (string->codepoint_count < 0) {
        string->codepoint_count = utf8_codepoint_count(string->chars, string->length);
    }
    return string->codepoint_count;
}

int utf8_offset_of(const char* s, int byte_len, int codepoint_index) {
    int offset = 0;
    for (int i = 0; i < codepoint_index && offset < byte_len; i++) {
        uint32_t cp;
        offset += utf8_decode(s + offset, byte_len - offset, &cp);
    }
    return offset;
}

ObjString* utf8_codepoint_at(const char* s, int byte_len, int codepoint_index) {
    int offset = utf8_offset_of(s, byte_len, codepoint_index);
    if (offset >= byte_len) return copy_string("", 0);
    uint32_t cp;
    int cp_len = utf8_decode(s + offset, byte_len - offset, &cp);
    return copy_string(s + offset, cp_len);
}

void obj_free(Obj* obj) {
    switch (obj->type) {
        case OBJ_STRING: {
            ObjString* string = (ObjString*)obj;
            FREE(string->chars);
            FREE(string);
            break;
        }
        case OBJ_FUNCTION: {
            ObjFunction* fn = (ObjFunction*)obj;
            chunk_free(&fn->chunk);
            FREE(fn);
            break;
        }
        case OBJ_CLOSURE: {
            ObjClosure* closure = (ObjClosure*)obj;
            /* Free the upvalue pointer array (not the upvalues themselves --
             * they are tracked separately in the object linked list). */
            FREE(closure->upvalues);
            FREE(closure);
            break;
        }
        case OBJ_UPVALUE: {
            /* The ObjUpvalue itself is freed; the value it holds (closed)
             * is a Value (not heap-allocated beyond Obj*). */
            FREE(obj);
            break;
        }
        case OBJ_ARRAY: {
            ObjArray* arr = (ObjArray*)obj;
            /* Element release is handled in obj_release (not here) to avoid
             * cascading frees during bulk intern_table_free cleanup. */
            ARRAY_FREE(arr->elements);
            FREE(arr);
            break;
        }
        case OBJ_DICT: {
            ObjDict* dict = (ObjDict*)obj;
            /* Element release is handled in obj_release (not here). */
            value_table_free(&dict->table);
            FREE(dict);
            break;
        }
        case OBJ_SET: {
            ObjSet* set = (ObjSet*)obj;
            /* Element release is handled in obj_release (not here). */
            value_table_free(&set->table);
            FREE(set);
            break;
        }
        case OBJ_TUPLE: {
            ObjTuple* tuple = (ObjTuple*)obj;
            /* Element release is handled in obj_release (not here). */
            FREE(tuple->elements);
            FREE(tuple);
            break;
        }
        case OBJ_MATRIX: {
            ObjMatrix* matrix = (ObjMatrix*)obj;
            FREE(matrix->data);
            FREE(matrix);
            break;
        }
        case OBJ_BYTES: {
            ObjBytes* bytes = (ObjBytes*)obj;
            FREE(bytes->data);
            FREE(bytes);
            break;
        }
        case OBJ_CLASS: {
            ObjClass* klass = (ObjClass*)obj;
            if (klass->superclass != NULL) {
                obj_release((Obj*)klass->superclass);
            }
            table_free(&klass->methods);
            if (klass->field_names != NULL) {
                FREE(klass->field_names);
            }
            FREE(klass);
            break;
        }
        case OBJ_INSTANCE: {
            ObjInstance* instance = (ObjInstance*)obj;
            value_table_free(&instance->fields);
            FREE(instance);
            break;
        }
        case OBJ_NATIVE: {
            /* Name is a static string, not owned. Just free the struct. */
            FREE(obj);
            break;
        }
        case OBJ_RESULT:
        case OBJ_MAYBE: {
            /* Payload release is handled in obj_release (not here) to avoid
             * cascading frees during bulk intern_table_free cleanup. */
            FREE(obj);
            break;
        }
    }
}
