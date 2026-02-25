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
    fn->name = NULL;
    chunk_init(&fn->chunk);

    return fn;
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
    }
}
