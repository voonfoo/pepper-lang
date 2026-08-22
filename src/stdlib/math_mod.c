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

/* Convert a double to int64, guarding NaN / infinity / out-of-range values
 * (casting those to int64_t is undefined behavior). Raises a native error and
 * returns false on failure. 2^63 = 9223372036854775808.0 is one past INT64_MAX. */
static bool checked_to_int64(double x, const char* fn, int64_t* out) {
    if (isnan(x) || x >= 9223372036854775808.0 || x < -9223372036854775808.0) {
        native_error(fn, "value is out of integer range, pup!");
        return false;
    }
    *out = (int64_t)x;
    return true;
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
    int64_t r;
    if (!checked_to_int64(floor(x), "floor", &r)) return INT_VAL(0);
    return INT_VAL(r);
}

static Value native_ceil(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double x;
    if (!to_double(args[0], &x)) {
        native_error("ceil", "expected a number, pup!");
        return INT_VAL(0);
    }
    int64_t r;
    if (!checked_to_int64(ceil(x), "ceil", &r)) return INT_VAL(0);
    return INT_VAL(r);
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

static Value native_round(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double x;
    if (!to_double(args[0], &x)) {
        native_error("round", "expected a number, pup!");
        return INT_VAL(0);
    }
    int64_t r;
    if (!checked_to_int64(round(x), "round", &r)) return INT_VAL(0);
    return INT_VAL(r);
}

static Value native_sign(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double x;
    if (!to_double(args[0], &x)) {
        native_error("sign", "expected a number, pup!");
        return INT_VAL(0);
    }
    return INT_VAL(x > 0 ? 1 : (x < 0 ? -1 : 0));
}

static Value native_exp(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double x;
    if (!to_double(args[0], &x)) {
        native_error("exp", "expected a number, pup!");
        return FLOAT_VAL(0.0);
    }
    return FLOAT_VAL(exp(x));
}

/* Natural / base-2 / base-10 logarithms. Require a positive argument. */
static Value native_log(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double x;
    if (!to_double(args[0], &x)) {
        native_error("log", "expected a number, pup!");
        return FLOAT_VAL(0.0);
    }
    if (x <= 0) {
        native_error("log", "logarithm needs a positive number, pup!");
        return FLOAT_VAL(0.0);
    }
    return FLOAT_VAL(log(x));
}

static Value native_log2(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double x;
    if (!to_double(args[0], &x)) {
        native_error("log2", "expected a number, pup!");
        return FLOAT_VAL(0.0);
    }
    if (x <= 0) {
        native_error("log2", "logarithm needs a positive number, pup!");
        return FLOAT_VAL(0.0);
    }
    return FLOAT_VAL(log2(x));
}

static Value native_log10(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double x;
    if (!to_double(args[0], &x)) {
        native_error("log10", "expected a number, pup!");
        return FLOAT_VAL(0.0);
    }
    if (x <= 0) {
        native_error("log10", "logarithm needs a positive number, pup!");
        return FLOAT_VAL(0.0);
    }
    return FLOAT_VAL(log10(x));
}

/* Inverse trig. asin/acos require |x| <= 1. */
static Value native_asin(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double x;
    if (!to_double(args[0], &x)) {
        native_error("asin", "expected a number, pup!");
        return FLOAT_VAL(0.0);
    }
    if (x < -1.0 || x > 1.0) {
        native_error("asin", "asin needs a number between -1 and 1, pup!");
        return FLOAT_VAL(0.0);
    }
    return FLOAT_VAL(asin(x));
}

static Value native_acos(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double x;
    if (!to_double(args[0], &x)) {
        native_error("acos", "expected a number, pup!");
        return FLOAT_VAL(0.0);
    }
    if (x < -1.0 || x > 1.0) {
        native_error("acos", "acos needs a number between -1 and 1, pup!");
        return FLOAT_VAL(0.0);
    }
    return FLOAT_VAL(acos(x));
}

static Value native_atan(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double x;
    if (!to_double(args[0], &x)) {
        native_error("atan", "expected a number, pup!");
        return FLOAT_VAL(0.0);
    }
    return FLOAT_VAL(atan(x));
}

static Value native_atan2(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double y, x;
    if (!to_double(args[0], &y) || !to_double(args[1], &x)) {
        native_error("atan2", "expected numbers, pup!");
        return FLOAT_VAL(0.0);
    }
    return FLOAT_VAL(atan2(y, x));
}

/* --- Math module entries --- */

/* Greatest common divisor of two ints (Euclid). Sign-independent. */
static Value native_gcd(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_INT(args[0]) || !IS_INT(args[1])) {
        native_error("gcd", "expected two ints, pup!");
        return INT_VAL(0);
    }
    int64_t a = AS_INT(args[0]); if (a < 0) a = -a;
    int64_t b = AS_INT(args[1]); if (b < 0) b = -b;
    while (b != 0) { int64_t t = b; b = a % b; a = t; }
    return INT_VAL(a);
}

/* Least common multiple of two ints. Returns 0 if either is 0; guards overflow. */
static Value native_lcm(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_INT(args[0]) || !IS_INT(args[1])) {
        native_error("lcm", "expected two ints, pup!");
        return INT_VAL(0);
    }
    int64_t a = AS_INT(args[0]); if (a < 0) a = -a;
    int64_t b = AS_INT(args[1]); if (b < 0) b = -b;
    if (a == 0 || b == 0) return INT_VAL(0);
    int64_t x = a, y = b;
    while (y != 0) { int64_t t = y; y = x % y; x = t; }  /* x = gcd(a, b) */
    int64_t q = a / x;
    if (q > INT64_MAX / b) {
        native_error("lcm", "that least common multiple is too big for this pup!");
        return INT_VAL(0);
    }
    return INT_VAL(q * b);
}

/* n! for n >= 0, with overflow protection. */
static Value native_factorial(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    if (!IS_INT(args[0])) {
        native_error("factorial", "expected an int, pup!");
        return INT_VAL(0);
    }
    int64_t n = AS_INT(args[0]);
    if (n < 0) {
        native_error("factorial", "factorial isn't defined for negative numbers, pup!");
        return INT_VAL(0);
    }
    int64_t result = 1;
    for (int64_t i = 2; i <= n; i++) {
        if (result > INT64_MAX / i) {
            native_error("factorial", "that factorial is too big for this pup!");
            return INT_VAL(0);
        }
        result *= i;
    }
    return INT_VAL(result);
}

/* Euclidean distance sqrt(x*x + y*y), computed without intermediate overflow. */
static Value native_hypot(VM* vm, int arg_count, Value* args) {
    (void)vm; (void)arg_count;
    double x, y;
    if (!to_double(args[0], &x) || !to_double(args[1], &y)) {
        native_error("hypot", "expected numbers, pup!");
        return FLOAT_VAL(0.0);
    }
    return FLOAT_VAL(hypot(x, y));
}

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
    { "round",  native_round,  1, false, {0} },
    { "sign",   native_sign,   1, false, {0} },
    { "exp",    native_exp,    1, false, {0} },
    { "log",    native_log,    1, false, {0} },
    { "log2",   native_log2,   1, false, {0} },
    { "log10",  native_log10,  1, false, {0} },
    { "asin",   native_asin,   1, false, {0} },
    { "acos",   native_acos,   1, false, {0} },
    { "atan",   native_atan,   1, false, {0} },
    { "atan2",  native_atan2,  2, false, {0} },
    { "gcd",       native_gcd,       2, false, {0} },
    { "lcm",       native_lcm,       2, false, {0} },
    { "factorial", native_factorial, 1, false, {0} },
    { "hypot",     native_hypot,     2, false, {0} },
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
