#include "stdlib/stdlib.h"
#include "vm/object.h"
#include <math.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#include <stdio.h>

/* --- Helper: extract a numeric value as double --- */
static bool to_double(Value v, double* out) {
    if (IS_INT(v)) { *out = (double)AS_INT(v); return true; }
    if (IS_FLOAT(v)) { *out = AS_FLOAT(v); return true; }
    return false;
}

/* Print a runtime error from a native function.
 * This prints to stderr. The native fn should return a default value after.
 * The checker prevents most type errors at compile time, so these are last-resort
 * guards for dynamic edge cases. */
static void native_error(const char* func_name, const char* msg) {
    fprintf(stderr, "runtime error: Ruh-roh! %s() says: %s\n", func_name, msg);
}

/* --- Math module native functions --- */

static Value native_abs(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (IS_INT(args[0])) {
        int64_t v = AS_INT(args[0]);
        return INT_VAL(v < 0 ? -v : v);
    }
    if (IS_FLOAT(args[0])) {
        return FLOAT_VAL(fabs(AS_FLOAT(args[0])));
    }
    native_error("abs", "expected a number, pup!");
    return INT_VAL(0);
}

static Value native_min(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double a, b;
    if (!to_double(args[0], &a) || !to_double(args[1], &b)) {
        native_error("min", "expected numbers, pup!");
        return INT_VAL(0);
    }
    /* If both are int, return int */
    if (IS_INT(args[0]) && IS_INT(args[1])) {
        return AS_INT(args[0]) <= AS_INT(args[1]) ? args[0] : args[1];
    }
    return FLOAT_VAL(a < b ? a : b);
}

static Value native_max(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double a, b;
    if (!to_double(args[0], &a) || !to_double(args[1], &b)) {
        native_error("max", "expected numbers, pup!");
        return INT_VAL(0);
    }
    /* If both are int, return int */
    if (IS_INT(args[0]) && IS_INT(args[1])) {
        return AS_INT(args[0]) >= AS_INT(args[1]) ? args[0] : args[1];
    }
    return FLOAT_VAL(a > b ? a : b);
}

static Value native_pow_fn(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double base, exp_val;
    if (!to_double(args[0], &base) || !to_double(args[1], &exp_val)) {
        native_error("pow", "expected numbers, pup!");
        return FLOAT_VAL(0.0);
    }
    return FLOAT_VAL(pow(base, exp_val));
}

static Value native_sqrt(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double x;
    if (!to_double(args[0], &x)) {
        native_error("sqrt", "expected a number, pup!");
        return FLOAT_VAL(0.0);
    }
    if (x < 0) {
        native_error("sqrt", "cannot take square root of a negative number, pup!");
        return FLOAT_VAL(0.0);
    }
    return FLOAT_VAL(sqrt(x));
}

static Value native_floor(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double x;
    if (!to_double(args[0], &x)) {
        native_error("floor", "expected a number, pup!");
        return INT_VAL(0);
    }
    return INT_VAL((int64_t)floor(x));
}

static Value native_ceil(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double x;
    if (!to_double(args[0], &x)) {
        native_error("ceil", "expected a number, pup!");
        return INT_VAL(0);
    }
    return INT_VAL((int64_t)ceil(x));
}

static Value native_sin(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double x;
    if (!to_double(args[0], &x)) {
        native_error("sin", "expected a number, pup!");
        return FLOAT_VAL(0.0);
    }
    return FLOAT_VAL(sin(x));
}

static Value native_cos(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double x;
    if (!to_double(args[0], &x)) {
        native_error("cos", "expected a number, pup!");
        return FLOAT_VAL(0.0);
    }
    return FLOAT_VAL(cos(x));
}

static Value native_tan(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double x;
    if (!to_double(args[0], &x)) {
        native_error("tan", "expected a number, pup!");
        return FLOAT_VAL(0.0);
    }
    return FLOAT_VAL(tan(x));
}

static Value native_clamp(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double val, lo, hi;
    if (!to_double(args[0], &val) || !to_double(args[1], &lo) || !to_double(args[2], &hi)) {
        native_error("clamp", "expected numbers, pup!");
        return INT_VAL(0);
    }
    double result = val < lo ? lo : (val > hi ? hi : val);
    /* If all are int, return int */
    if (IS_INT(args[0]) && IS_INT(args[1]) && IS_INT(args[2])) {
        return INT_VAL((int64_t)result);
    }
    return FLOAT_VAL(result);
}

static Value native_random(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count; (void)args;
    static bool seeded = false;
    if (!seeded) {
        srand((unsigned int)time(NULL));
        seeded = true;
    }
    return FLOAT_VAL((double)rand() / ((double)RAND_MAX + 1.0));
}

/* --- Math module entries --- */

static NativeEntry math_entries[] = {
    { "abs",    native_abs,    1, false, {0} },
    { "min",    native_min,    2, false, {0} },
    { "max",    native_max,    2, false, {0} },
    { "pow",    native_pow_fn, 2, false, {0} },
    { "sqrt",   native_sqrt,   1, false, {0} },
    { "floor",  native_floor,  1, false, {0} },
    { "ceil",   native_ceil,   1, false, {0} },
    { "sin",    native_sin,    1, false, {0} },
    { "cos",    native_cos,    1, false, {0} },
    { "tan",    native_tan,    1, false, {0} },
    { "clamp",  native_clamp,  3, false, {0} },
    { "random", native_random, 0, false, {0} },
    /* Constants: is_constant=true, function=NULL */
    { "PI", NULL, 0, true, { .type = VAL_FLOAT, .as = { .floating = 3.14159265358979323846 } } },
    { "E",  NULL, 0, true, { .type = VAL_FLOAT, .as = { .floating = 2.71828182845904523536 } } },
};

void register_math_module(void) {
    NativeModule mod;
    mod.module_name = "math";
    mod.entries = math_entries;
    mod.entry_count = (int)(sizeof(math_entries) / sizeof(math_entries[0]));
    stdlib_register_module(mod);
}
