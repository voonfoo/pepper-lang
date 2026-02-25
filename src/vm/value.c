#include "vm/value.h"
#include "vm/object.h"
#include "common/strings.h"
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
        case VAL_OBJ:    return AS_OBJ(a) == AS_OBJ(b); /* Pointer equality (interned strings) */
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
