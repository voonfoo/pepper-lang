#include "vm/object.h"
#include "compiler/chunk.h"
#include "common/memory.h"
#include <string.h>
#include <stdio.h>

/* Global intern table for string deduplication. */
static Table intern_table;

/* Global linked list of all heap objects (for tracking). */
static Obj* objects = NULL;

ObjFunction* new_function(void) {
    ObjFunction* fn = ALLOC(ObjFunction, 1);
    if (fn == NULL) return NULL;

    fn->obj.type = OBJ_FUNCTION;
    fn->obj.ref_count = 1;
    fn->obj.next = objects;
    objects = (Obj*)fn;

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

    closure->obj.type = OBJ_CLOSURE;
    closure->obj.ref_count = 1;
    closure->obj.next = objects;
    objects = (Obj*)closure;

    closure->function = function;
    closure->upvalues = upvalues;
    closure->upvalue_count = function->upvalue_count;

    return closure;
}

ObjUpvalue* new_upvalue(Value* slot) {
    ObjUpvalue* upvalue = ALLOC(ObjUpvalue, 1);
    if (upvalue == NULL) return NULL;

    upvalue->obj.type = OBJ_UPVALUE;
    upvalue->obj.ref_count = 1;
    upvalue->obj.next = objects;
    objects = (Obj*)upvalue;

    upvalue->location = slot;
    upvalue->closed = BOOL_VAL(false); /* Sentinel */
    upvalue->next = NULL;

    return upvalue;
}

ObjClass* new_class(ObjString* name) {
    ObjClass* klass = ALLOC(ObjClass, 1);
    if (klass == NULL) return NULL;

    klass->obj.type = OBJ_CLASS;
    klass->obj.ref_count = 1;
    klass->obj.next = objects;
    objects = (Obj*)klass;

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

    instance->obj.type = OBJ_INSTANCE;
    instance->obj.ref_count = 1;
    instance->obj.next = objects;
    objects = (Obj*)instance;

    instance->klass = klass;
    table_init(&instance->fields);

    return instance;
}

ObjNative* new_native(NativeFn function, int arity, const char* name) {
    ObjNative* native = ALLOC(ObjNative, 1);
    if (native == NULL) return NULL;

    native->obj.type = OBJ_NATIVE;
    native->obj.ref_count = 1;
    native->obj.next = objects;
    objects = (Obj*)native;

    native->function = function;
    native->arity = arity;
    native->name = name;

    return native;
}

ObjArray* new_array(ElemTypeKind elem_type) {
    ObjArray* arr = ALLOC(ObjArray, 1);
    if (arr == NULL) return NULL;

    arr->obj.type = OBJ_ARRAY;
    arr->obj.ref_count = 1;
    arr->obj.next = objects;
    objects = (Obj*)arr;

    arr->element_type = elem_type;
    ARRAY_INIT(arr->elements, Value);

    return arr;
}

ObjDict* new_dict(ElemTypeKind key_type, ElemTypeKind val_type) {
    ObjDict* dict = ALLOC(ObjDict, 1);
    if (dict == NULL) return NULL;

    dict->obj.type = OBJ_DICT;
    dict->obj.ref_count = 1;
    dict->obj.next = objects;
    objects = (Obj*)dict;

    dict->key_type = key_type;
    dict->value_type = val_type;
    value_table_init(&dict->table);

    return dict;
}

ObjSet* new_set(ElemTypeKind elem_type) {
    ObjSet* set = ALLOC(ObjSet, 1);
    if (set == NULL) return NULL;

    set->obj.type = OBJ_SET;
    set->obj.ref_count = 1;
    set->obj.next = objects;
    objects = (Obj*)set;

    set->element_type = elem_type;
    value_table_init(&set->table);

    return set;
}

ObjTuple* new_tuple(Value* elements, int count) {
    ObjTuple* tuple = ALLOC(ObjTuple, 1);
    if (tuple == NULL) return NULL;

    tuple->obj.type = OBJ_TUPLE;
    tuple->obj.ref_count = 1;
    tuple->obj.next = objects;
    objects = (Obj*)tuple;

    tuple->count = count;
    tuple->elements = ALLOC(Value, count);
    for (int i = 0; i < count; i++) {
        tuple->elements[i] = elements[i];
        value_retain(elements[i]);  /* Retain heap-allocated elements */
    }

    return tuple;
}

ObjMatrix* new_matrix(int rows, int cols, double fill_value) {
    ObjMatrix* matrix = ALLOC(ObjMatrix, 1);
    if (matrix == NULL) return NULL;

    matrix->obj.type = OBJ_MATRIX;
    matrix->obj.ref_count = 1;
    matrix->obj.next = objects;
    objects = (Obj*)matrix;

    matrix->rows = rows;
    matrix->cols = cols;
    matrix->data = ALLOC(double, rows * cols);
    for (int i = 0; i < rows * cols; i++) {
        matrix->data[i] = fill_value;
    }

    return matrix;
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

    string->obj.type = OBJ_STRING;
    string->obj.ref_count = 1;
    string->obj.next = objects;
    objects = (Obj*)string;

    string->length = length;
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
    memcpy(heap_chars, chars, (size_t)length);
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
            /* Free heap-allocated Value* stored in each field entry */
            for (int i = 0; i < instance->fields.capacity; i++) {
                Entry* entry = &instance->fields.entries[i];
                if (entry->is_occupied && entry->value != NULL) {
                    FREE(entry->value);
                }
            }
            table_free(&instance->fields);
            FREE(instance);
            break;
        }
        case OBJ_NATIVE: {
            /* Name is a static string, not owned. Just free the struct. */
            FREE(obj);
            break;
        }
    }
}
