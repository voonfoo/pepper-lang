#ifndef PEPPER_OPCODE_H
#define PEPPER_OPCODE_H

/* Bytecode instruction set for the Pepper VM.
 *
 * Variable-length encoding:
 *   - Most opcodes: 1 byte (opcode only)
 *   - OP_CONSTANT, OP_GET_LOCAL, OP_SET_LOCAL, OP_CALL: 2 bytes (opcode + index/slot)
 *   - OP_CONSTANT_LONG: 3 bytes (opcode + hi + lo for 16-bit index)
 *   - OP_JUMP, OP_JUMP_IF_FALSE, OP_LOOP: 3 bytes (opcode + hi + lo for 16-bit offset)
 */
typedef enum {
    /* Constants and literals */
    OP_CONSTANT,        /* Push constant from pool: [opcode][index] */
    OP_CONSTANT_LONG,   /* 16-bit constant index: [opcode][hi][lo] */
    OP_TRUE,            /* Push true */
    OP_FALSE,           /* Push false */

    /* Arithmetic */
    OP_ADD,             /* a + b (int+int, float+float, str+str) */
    OP_SUBTRACT,        /* a - b */
    OP_MULTIPLY,        /* a * b */
    OP_DIVIDE,          /* a / b (runtime error on /0) */
    OP_MODULO,          /* a % b (runtime error on %0) */
    OP_POW,             /* a ** b (int**int -> int, exp < 0 is an error; float otherwise) */
    OP_NEGATE,          /* -a (unary minus) */

    /* Bitwise (int only) */
    OP_BIT_AND,         /* a & b */
    OP_BIT_OR,          /* a | b */
    OP_BIT_XOR,         /* a ^ b */
    OP_BIT_NOT,         /* ~a (unary) */
    OP_SHL,             /* a << b */
    OP_SHR,             /* a >> b */

    /* Comparison */
    OP_EQUAL,           /* a == b */
    OP_NOT_EQUAL,       /* a != b */
    OP_LESS,            /* a < b */
    OP_LESS_EQUAL,      /* a <= b */
    OP_GREATER,         /* a > b */
    OP_GREATER_EQUAL,   /* a >= b */

    /* Logical */
    OP_NOT,             /* not a */

    /* Variables */
    OP_GET_LOCAL,       /* Push local variable: [opcode][slot] */
    OP_SET_LOCAL,       /* Store to local variable: [opcode][slot] */
    OP_GET_GLOBAL,      /* Push global by name: [opcode][name_constant] */
    OP_DEFINE_GLOBAL,   /* Define new global: [opcode][name_constant][is_mutable] */
    OP_SET_GLOBAL,      /* Assign to existing global: [opcode][name_constant] */

    /* Control flow */
    OP_JUMP,            /* Unconditional jump: [opcode][hi][lo] */
    OP_JUMP_IF_FALSE,   /* Conditional jump: [opcode][hi][lo] */
    OP_LOOP,            /* Jump backward (for loops): [opcode][hi][lo] */

    /* Stack manipulation */
    OP_POP,             /* Discard top of stack */

    /* Functions and calls */
    OP_CALL,            /* Call function: [opcode][arg_count] */
    OP_RETURN,          /* Return from function */

    /* Built-in operations */
    OP_BARK,            /* Print top of stack to stdout */
    OP_ASSERT,          /* Assert top of stack is true: [opcode][arg_count=1] */

    /* String conversion */
    OP_TO_STRING,       /* Convert top of stack to string representation */

    /* Method calls */
    OP_INVOKE,          /* Combined property lookup + call: [opcode][name_constant][arg_count] */
    OP_INVOKE_LONG,     /* 16-bit constant index invoke: [opcode][hi][lo][arg_count] */

    /* Indexing */
    OP_INDEX_GET,       /* Pop index, pop object, push element */
    OP_INDEX_SET,       /* Pop value, pop index, peek array, set element, push value */

    /* Arrays */
    OP_ARRAY_NEW,       /* Create array: [opcode][count][element type hint] */
    OP_DICT_NEW,        /* Create dict from stack: [opcode][count] -- pop count*2 values (k,v pairs), push ObjDict */
    OP_SET_NEW,         /* Create set from stack: [opcode][count] -- pop count values, push ObjSet */
    OP_TUPLE_NEW,       /* Create tuple from stack: [opcode][count] -- pop count values, push ObjTuple */
    OP_MATRIX_NEW,      /* Create matrix: [opcode][arg_count] -- pop 2 or 3 args (rows, cols [, fill]), push ObjMatrix */

    /* Closures */
    OP_CLOSURE,         /* Create closure: [opcode][constant_idx] + N * [is_local][index] */
    OP_CLOSURE_LONG,    /* Create closure: [opcode][hi][lo] + N * [is_local][index] */
    OP_GET_UPVALUE,     /* Get captured variable: [opcode][slot] */
    OP_SET_UPVALUE,     /* Set captured variable: [opcode][slot] */
    OP_CLOSE_UPVALUE,   /* Close topmost upvalue (heap-copy stack value), then pop */

    /* Breeds (classes) */
    OP_CLASS,           /* Create breed class: [opcode][name_constant] */
    OP_GET_PROPERTY,    /* Get instance field: [opcode][name_constant] */
    OP_SET_PROPERTY,    /* Set instance field: [opcode][name_constant] */
    OP_METHOD,          /* Bind method to class: [opcode][name_constant] */
    OP_METHOD_LONG,     /* Bind method to class: [opcode][hi][lo] */
    OP_INHERIT,         /* Copy parent methods into child class: [opcode] -- stack: [child_class, parent_class(top)] */
    OP_SUPER_INVOKE,    /* Invoke lexical parent method: [opcode][name_constant][parent_constant][arg_count] */

    /* Pattern matching */
    OP_TYPE_CHECK,      /* Runtime type check: [opcode][type_name_constant] -- pop value, push bool */

    /* Module imports */
    OP_IMPORT,          /* Import from module: [opcode][path_constant][name_count][name1_constant]...[nameN_constant] */

    /* Specialized loop opcodes */
    OP_FOR_INT_INIT,    /* Range loop init: [opcode][var_slot][end_slot][hi][lo] -- skip body if var >= end */
    OP_FOR_INT_STEP,    /* Range loop step: [opcode][var_slot][hi][lo] -- increment var, jump back */
    OP_FOR_RANGE_INIT,  /* Generic range init: [op][var][end][step][hi][lo] -- skip when var >= end (step >= 0) or var <= end (step < 0); step == 0 is a runtime error */
    OP_FOR_RANGE_STEP,  /* Generic range step: [op][var][step][hi][lo] -- var += step (overflow-checked), jump back */

    /* Specialized fast-path opcodes */
    OP_LENGTH,          /* Pop receiver, push length as int. Works for array/string/dict/set/tuple. */
    OP_ARRAY_PUSH,      /* Stack: [array, value] -> [array]. Append value, leave array. */

    /* result[T] / maybe[T] error handling */
    OP_RESULT_NEW,      /* Build result: [opcode][tag] -- tag 0=ok (pop payload), 1=err (pop str). */
    OP_MAYBE_NEW,       /* Build maybe: [opcode][tag] -- tag 0=something (pop payload), 1=nothing. */
    OP_SNAG,            /* Pop result; if ok, push payload; if err, return it to caller (like OP_RETURN). */
    OP_OR_ELSE,         /* [opcode][hi][lo] -- maybe or-else default. If something: unwrap + jump over default; else drop, fall through. */
    OP_RESULT_CHECK,    /* [opcode][tag] -- pop result, push bool (tag 0: is ok; tag 1: is err). */
    OP_MAYBE_CHECK,     /* [opcode][tag] -- pop maybe, push bool (tag 0: is something; tag 1: is nothing). */
    OP_UNWRAP_VARIANT,  /* Pop variant, push its payload. */

    /* Byte buffers (self-hosting support) */
    OP_BYTES_NEW,       /* [opcode][mode] -- mode 0: pop int count, push zeroed bytes.
                         * mode 1: pop [int] array, push bytes copy (values 0..255). */
    OP_GET_GLOBAL_LONG,   /* 16-bit name index: [opcode][hi][lo] (appended: ordinals stable) */
    OP_SET_GLOBAL_LONG,   /* 16-bit name index: [opcode][hi][lo] */
    OP_DEFINE_GLOBAL_LONG,/* [opcode][hi][lo][is_mutable] */
} OpCode;

#endif /* PEPPER_OPCODE_H */
