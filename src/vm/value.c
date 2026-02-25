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
    }
}

void value_print(Value value, FILE* stream) {
    switch (value.type) {
        case VAL_BOOL:
            fprintf(stream, "%s", AS_BOOL(value) ? "good" : "bad");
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
                string_buffer_append(buf, "good", 4);
            } else {
                string_buffer_append(buf, "bad", 3);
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
            }
            break;
    }
}
