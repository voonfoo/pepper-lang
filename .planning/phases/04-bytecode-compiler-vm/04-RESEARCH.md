# Phase 4: Bytecode Compiler & VM - Research

**Researched:** 2026-02-25
**Domain:** Bytecode compilation from typed AST, stack-based VM execution, runtime value representation, CLI entry point, in C
**Confidence:** HIGH

## Summary

Phase 4 transforms the Pepper compilation pipeline from a static analysis tool into an end-to-end execution engine. It builds three major components: (1) a bytecode compiler that walks the typed AST from Phase 3 and emits opcodes into a Chunk data structure, (2) a stack-based virtual machine that executes those opcodes using a fetch-decode-execute loop with separate value and call stacks, and (3) the `pepper run` CLI entry point that wires the full pipeline together (lex -> parse -> type-check -> compile -> execute). The phase also delivers the first runtime-observable behavior: `bark()` printing to stdout.

The bytecode compiler is a single-pass AST walker: for each node, it emits the corresponding instructions. Expressions push results onto the value stack; statements consume them. Local variables map to stack slots determined at compile time (the compiler tracks locals in an array that mirrors the runtime stack layout). The constant pool stores all literal values (ints, floats, strings, booleans), and instructions reference them by index. Source line numbers are recorded per instruction for runtime error reporting.

The VM uses a tagged-union value representation where primitives (int, float, bool) live on the stack and heap-allocated objects (strings) are tracked via an intrusive linked list for memory management. Reference counting handles string deallocation. The VM maintains a fixed-size value stack and a fixed-size call frame stack (for Phase 4, only a single "script" frame is needed since user-defined function calls are Phase 5). Runtime errors (division by zero, integer overflow, stack overflow) halt execution immediately with a stack trace showing function name, file, and line number, using the same Rust-style diagnostic format established in Phases 1-3.

**Primary recommendation:** Implement the bytecode compiler in `src/compiler/` (compiler.h, compiler.c, chunk.h, chunk.c, opcode.h), the VM in `src/vm/` (vm.h, vm.c, value.h, value.c, object.h, object.c), a disassembler in `src/debug/` (debug.h, debug.c), and the CLI entry point in `src/main.c`. Use the existing Arena for compiler allocations, the existing Table for the string intern pool and global variables, and the existing DynArray/StringBuffer utilities for dynamic collections. The `.pepper` extension changes to `.poodle` throughout.

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions
- Instruction format: Claude's discretion (fixed-width vs variable-length)
- Single unified constant pool for all literal types (ints, floats, strings)
- Source location (line/column) preserved for every instruction, not just statement boundaries
- Include a basic bytecode disassembler accessible via `--disassemble` flag
- Value representation: Claude's discretion (tagged union vs NaN-boxing)
- Strings are reference-counted for deterministic memory cleanup
- String constants are interned (deduplicated) -- identical literals share the same allocation, enabling fast pointer-compare equality
- Fixed-size VM value stack (e.g., 256 or 1024 slots) -- stack overflow produces a clear error
- Division by zero is a runtime error (halt with stack trace), not a special value
- Integer overflow is a runtime error (not silent wrapping)
- VM halts on first runtime error (no attempt to continue)
- Runtime error messages use Pepper's dog personality, consistent with compile-time errors
- Full stack traces: function name + file + line number for every frame in the call chain
- Runtime errors show the source line with a caret pointing to the error location (Rust-style)
- Call stack limit: 256 frames -- clear error on stack overflow
- `--debug` flag prints memory diagnostics (allocated object count, stack depth, etc.)
- File extension changed from `.pepper` to `.poodle`
- Primary invocation: `pepper run file.poodle`
- `bark()` output goes to stdout, compile/runtime errors go to stderr
- Minimal flags in Phase 4: `--disassemble` and `--debug`
- Exit codes: Claude's discretion (standard Unix conventions)

### Claude's Discretion
- Instruction format choice (fixed-width vs variable-length opcodes)
- Value representation strategy (tagged union vs NaN-boxing)
- Exit code scheme (standard 0/1/2 or more granular)
- VM value stack size (256 vs 1024 slots)
- Exact disassembler output format

### Deferred Ideas (OUT OF SCOPE)
None -- discussion stayed within phase scope
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|-----------------|
| COMP-04 | Bytecode compiler generates Pepper bytecode from typed AST | AST-walking compiler emitting opcodes into Chunk (code + constants + lines arrays); single-pass recursive walk; local variable resolution to stack slots; constant pool for all literals |
| COMP-05 | Stack-based VM executes Pepper bytecode with separate value and call stacks | VM with fixed-size value stack (1024 slots) and separate CallFrame stack (256 frames); switch-dispatch execution loop; tagged-union Value representation |
| PRIM-01 | User can declare immutable variables with `let` and mutable variables with `mut` | Compiler tracks locals array with mutability flag; OP_GET_LOCAL/OP_SET_LOCAL instructions; immutability enforced at compile time (already done by type checker, but compiler can also validate) |
| PRIM-02 | Language supports int (64-bit signed), float (64-bit IEEE 754), bool (good/bad), and str (immutable, heap-allocated) types | Tagged-union Value with VAL_INT (int64_t), VAL_FLOAT (double), VAL_BOOL (bool), VAL_OBJ (Obj* for strings); ObjString with reference counting and interning |
| PRIM-03 | Arithmetic operators (+, -, *, /, %) work on numeric types with type checking | OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_MOD opcodes with type-specific dispatch; OP_NEGATE for unary minus; runtime checks for division by zero and integer overflow; string concatenation via OP_ADD on str operands |
| PRIM-04 | Comparison operators (==, !=, <, >, <=, >=) work with type checking | OP_EQUAL, OP_NOT_EQUAL, OP_LESS, OP_LESS_EQUAL, OP_GREATER, OP_GREATER_EQUAL opcodes; type-checked at compile time, runtime execution straightforward |
| PRIM-05 | Logical operators (and, or, not) with short-circuit evaluation | OP_NOT for logical negation; short-circuit `and`/`or` via OP_JUMP_IF_FALSE / OP_JUMP instructions (no dedicated AND/OR opcodes -- use control flow) |
| PRIM-06 | Line comments with `#` are ignored by the compiler | Already handled by lexer (Phase 1) -- comments are consumed during whitespace skipping; no compiler or VM work needed |
| IO-01 | bark() prints any type to stdout with automatic string conversion | Native function implementation; VM converts any Value to string representation and writes to stdout; registered as a native callable |
| DX-02 | Script execution mode via `pepper run file.poodle` | CLI main.c with argument parsing; reads source file, runs full pipeline (lex->parse->check->compile->execute); exit codes 0 (success), 1 (runtime error), 2 (compile error) |
| DX-03 | Stack traces on runtime errors showing function names and line numbers | CallFrame stores function name and source reference; runtime error formatter walks call stack and produces Rust-style diagnostic with source line + caret for each frame |
</phase_requirements>

## Standard Stack

### Core
| Component | Version | Purpose | Why Standard |
|-----------|---------|---------|--------------|
| Chunk (bytecode container) | N/A (hand-written) | Stores bytecode instructions, constant pool, and line information | Standard bytecode container pattern from clox/CPython; three parallel arrays (code, constants, lines) is the proven minimal design |
| Opcode enum | N/A (hand-written) | Defines all bytecode instructions | Enum-based opcode definitions are universal in VM implementations; single source of truth referenced by compiler, VM, and disassembler |
| AST-walking compiler | N/A (hand-written) | Walk typed AST, emit bytecode into Chunk | Standard approach for multi-pass compilers (unlike clox's single-pass, Pepper has a separate type checker); each AST node type has a corresponding emit function |
| Stack-based VM | N/A (hand-written) | Execute bytecode via fetch-decode-execute loop | Stack-based is dramatically simpler than register-based (no register allocation needed); used by CPython, JVM, CLR, Lua 4, Ruby |
| Tagged-union Value | N/A (hand-written) | Runtime value representation | Standard for C bytecode VMs; primitives (int, float, bool) on stack, heap objects via pointer; simpler than NaN-boxing, sufficient for v1 |
| ObjString (heap object) | N/A (hand-written) | Heap-allocated immutable strings with reference counting | Intrusive linked list for object tracking; reference counting for deterministic cleanup per user decision |
| Arena allocator | Existing (Phase 1) | Compiler-phase allocations | All compiler data structures share compilation lifetime; consistent with lexer/parser/checker pattern |
| Table (hash table) | Existing (Phase 1) | String interning, global variable storage | Already available in `src/common/table.h`; proven for symbol lookup |
| DynArray | Existing (Phase 1) | Dynamic bytecode and constant arrays | ARRAY_PUSH/ARRAY_GET macros; consistent with all prior phases |
| StringBuffer | Existing (Phase 1) | Building error messages and string conversions | Dynamic string building for bark() output and error formatting |
| Unity test framework | v2.6.1 (Phase 1) | Test suite for compiler, VM, and integration | Already configured with pepper_add_test CMake helper |

### Supporting
| Component | Version | Purpose | When to Use |
|-----------|---------|---------|-------------|
| format_type_error() / format_parse_error() | Existing (Phase 2/3) | Reference for Rust-style error formatting | Runtime error formatter should produce identical visual format |
| string_intern() | Existing (Phase 1) | String deduplication | Intern all string constants at compile time; runtime string creation also interns |
| CheckResult | Existing (Phase 3) | Input validation before compilation | Compiler only runs if check() reports no errors |
| ParseResult | Existing (Phase 2) | Input to type checker and compiler | Pipeline: parse() -> check() -> compile() -> vm_run() |

### Alternatives Considered
| Instead of | Could Use | Tradeoff |
|------------|-----------|----------|
| Tagged union | NaN-boxing | NaN-boxing packs all values into 8 bytes (double-width) using NaN payload bits for type tags and small values. More space-efficient and cache-friendly, but significantly harder to implement correctly (IEEE 754 bit manipulation, platform-specific endianness concerns). Tagged union is clearer, debuggable, and sufficient for v1. |
| Variable-length opcodes | Fixed-width (32-bit) opcodes | Fixed-width simplifies decoding but wastes space for simple instructions (OP_POP, OP_RETURN need only 1 byte). Variable-length (1-byte opcode + 1-2 byte operands as needed) is more compact and what clox/CPython/JVM all use. |
| Parallel lines array | Run-length encoded lines | RLE saves memory (consecutive instructions on the same line stored once), but parallel array is simpler to index and debug. Given user decision to store line/column per instruction, a parallel array or struct-per-instruction is appropriate. |
| Reference counting | Mark-and-sweep GC | Mark-and-sweep handles cycles but is significantly more complex. Per user decision, reference counting is the v1 strategy. Cycles are not a concern in Phase 4 (no closures or circular data). |

## Architecture Patterns

### Recommended Project Structure
```
src/
├── common/           # Existing infrastructure (arena, array, table, strings, memory)
├── lexer/            # Existing lexer (token.h, token.c, lexer.h, lexer.c)
├── parser/           # Existing parser (ast.h, ast.c, parser.h, parser.c)
├── checker/          # Existing type checker (checker.h, checker.c)
├── compiler/         # NEW: Bytecode compiler
│   ├── opcode.h      # Opcode enum (OP_CONSTANT, OP_ADD, etc.)
│   ├── chunk.h       # Chunk struct (code + constants + lines)
│   ├── chunk.c       # Chunk operations (init, write, add_constant, free)
│   └── compiler.h/c  # AST-walking compiler: typed AST -> Chunk
├── vm/               # NEW: Virtual machine
│   ├── value.h       # Value tagged union + macros (IS_INT, AS_INT, INT_VAL, etc.)
│   ├── value.c       # Value operations (print, equality, to_string)
│   ├── object.h      # Heap object system (Obj base, ObjString)
│   ├── object.c      # Object allocation, string interning, reference counting
│   ├── vm.h          # VM struct, InterpretResult, public API
│   └── vm.c          # Execution loop, stack operations, native functions
├── debug/            # NEW: Debug utilities
│   ├── debug.h       # Disassembler API
│   └── debug.c       # disassemble_chunk, disassemble_instruction
└── main.c            # NEW: CLI entry point (pepper run file.poodle)
```

### Pattern 1: Opcode Definition
**What:** A single enum defining all bytecode instructions, referenced by the compiler (emits), VM (executes), and disassembler (displays).
**When to use:** Every bytecode operation.
**Example:**
```c
// opcode.h
typedef enum {
    // Constants and literals
    OP_CONSTANT,        // Push constant from pool: [opcode][index]
    OP_CONSTANT_LONG,   // 16-bit constant index: [opcode][hi][lo]
    OP_TRUE,            // Push 'good' (true)
    OP_FALSE,           // Push 'bad' (false)

    // Arithmetic
    OP_ADD,             // a + b (int+int, float+float, str+str)
    OP_SUBTRACT,        // a - b
    OP_MULTIPLY,        // a * b
    OP_DIVIDE,          // a / b (runtime error on /0)
    OP_MODULO,          // a % b (runtime error on %0)
    OP_NEGATE,          // -a (unary minus)

    // Comparison
    OP_EQUAL,           // a == b
    OP_NOT_EQUAL,       // a != b
    OP_LESS,            // a < b
    OP_LESS_EQUAL,      // a <= b
    OP_GREATER,         // a > b
    OP_GREATER_EQUAL,   // a >= b

    // Logical
    OP_NOT,             // not a

    // Variables
    OP_GET_LOCAL,       // Push local variable: [opcode][slot]
    OP_SET_LOCAL,       // Store to local variable: [opcode][slot]
    OP_GET_GLOBAL,      // Push global variable: [opcode][name_index]
    OP_SET_GLOBAL,      // Store to global variable: [opcode][name_index]
    OP_DEFINE_GLOBAL,   // Define a new global: [opcode][name_index]

    // Control flow
    OP_JUMP,            // Unconditional jump: [opcode][hi][lo]
    OP_JUMP_IF_FALSE,   // Conditional jump: [opcode][hi][lo]
    OP_LOOP,            // Jump backward (for loops): [opcode][hi][lo]

    // Stack manipulation
    OP_POP,             // Discard top of stack

    // Functions and calls
    OP_CALL,            // Call function: [opcode][arg_count]
    OP_RETURN,          // Return from function

    // Built-in operations
    OP_BARK,            // Print top of stack to stdout
} OpCode;
```

**Discretion decision (variable-length):** Use variable-length opcodes. Most instructions are 1 byte (OP_ADD, OP_POP, OP_RETURN). Instructions with operands use 1-byte opcode + 1-byte operand (OP_CONSTANT, OP_GET_LOCAL) or 1-byte opcode + 2-byte operand for jumps (OP_JUMP) and long constants (OP_CONSTANT_LONG). This matches clox, CPython, and JVM conventions. Fixed-width would waste 3 bytes per OP_ADD/OP_POP for no benefit.

### Pattern 2: Chunk (Bytecode Container)
**What:** Stores the bytecode instructions, constant pool, and per-instruction source location information.
**When to use:** Output of the compiler, input to the VM.
**Example:**
```c
// chunk.h
typedef struct {
    uint8_t* code;      // Bytecode instructions
    int* lines;         // Source line per instruction byte
    int* columns;       // Source column per instruction byte
    int count;          // Number of bytecode bytes
    int capacity;       // Allocated capacity
    DynArray constants; // Constant pool (DynArray of Value)
} Chunk;

void chunk_init(Chunk* chunk);
void chunk_write(Chunk* chunk, uint8_t byte, int line, int column);
int chunk_add_constant(Chunk* chunk, Value value);
void chunk_free(Chunk* chunk);
```

### Pattern 3: Tagged-Union Value Representation
**What:** Runtime values represented as a type tag + union. Primitives are stack-inline; heap objects use a pointer.
**When to use:** Every value the VM manipulates.
**Example:**
```c
// value.h
typedef enum {
    VAL_BOOL,
    VAL_INT,
    VAL_FLOAT,
    VAL_OBJ,       // Heap-allocated object (string, function, etc.)
} ValueType;

typedef struct {
    ValueType type;
    union {
        bool boolean;
        int64_t integer;
        double floating;
        Obj* obj;
    } as;
} Value;

// Constructor macros
#define BOOL_VAL(value)   ((Value){VAL_BOOL,  {.boolean = (value)}})
#define INT_VAL(value)    ((Value){VAL_INT,   {.integer = (value)}})
#define FLOAT_VAL(value)  ((Value){VAL_FLOAT, {.floating = (value)}})
#define OBJ_VAL(object)   ((Value){VAL_OBJ,   {.obj = (Obj*)(object)}})

// Type check macros
#define IS_BOOL(value)    ((value).type == VAL_BOOL)
#define IS_INT(value)     ((value).type == VAL_INT)
#define IS_FLOAT(value)   ((value).type == VAL_FLOAT)
#define IS_OBJ(value)     ((value).type == VAL_OBJ)

// Accessor macros
#define AS_BOOL(value)    ((value).as.boolean)
#define AS_INT(value)     ((value).as.integer)
#define AS_FLOAT(value)   ((value).as.floating)
#define AS_OBJ(value)     ((value).as.obj)
```

**Discretion decision (tagged union):** Use tagged union over NaN-boxing. Tagged union is debugger-friendly (type field visible in GDB/LLDB), straightforward to implement, and correct by construction. NaN-boxing saves ~8 bytes per value but requires careful IEEE 754 bit manipulation that is hard to debug and platform-sensitive. The performance difference is negligible for v1.

### Pattern 4: Heap Object System
**What:** Base Obj struct with type tag and intrusive linked list for tracking. ObjString extends it.
**When to use:** Strings and any heap-allocated runtime values.
**Example:**
```c
// object.h
typedef enum {
    OBJ_STRING,
    // Future: OBJ_FUNCTION, OBJ_ARRAY, OBJ_BREED_INSTANCE
} ObjType;

typedef struct Obj {
    ObjType type;
    int ref_count;          // Reference counting for memory management
    struct Obj* next;       // Intrusive linked list for tracking all objects
} Obj;

typedef struct {
    Obj obj;                // Base "class" (must be first field for C struct casting)
    int length;             // String length in bytes
    uint32_t hash;          // Cached hash value
    char* chars;            // Null-terminated character data (owned)
} ObjString;

// Type checking macros
#define OBJ_TYPE(value)       (AS_OBJ(value)->type)
#define IS_STRING(value)      (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_STRING)
#define AS_STRING(value)      ((ObjString*)AS_OBJ(value))
#define AS_CSTRING(value)     (((ObjString*)AS_OBJ(value))->chars)

// Create/intern a string
ObjString* copy_string(const char* chars, int length);
ObjString* take_string(char* chars, int length);
```

### Pattern 5: VM Structure and Execution Loop
**What:** The VM maintains a value stack, call frame stack, global variable table, and object tracking list. The execution loop is a switch-dispatch over opcodes.
**When to use:** All runtime execution.
**Example:**
```c
// vm.h
#define STACK_MAX 1024
#define FRAMES_MAX 256

typedef struct {
    Chunk* chunk;           // The chunk being executed in this frame
    uint8_t* ip;            // Instruction pointer within the chunk
    Value* slots;           // Pointer into value stack where this frame's locals start
    const char* fn_name;    // Function name (for stack traces)
    const char* source;     // Source text (for error display)
    const char* file_path;  // File path (for error display)
} CallFrame;

typedef struct {
    CallFrame frames[FRAMES_MAX];
    int frame_count;
    Value stack[STACK_MAX];
    Value* stack_top;
    Table globals;          // Global variable storage
    Table strings;          // String intern table
    Obj* objects;           // Head of heap object linked list
    int object_count;       // Number of live objects (for --debug)
    const char* source;     // Source text (for error formatting)
    const char* file_path;  // File path (for error reporting)
} VM;

typedef enum {
    INTERPRET_OK,
    INTERPRET_COMPILE_ERROR,
    INTERPRET_RUNTIME_ERROR,
} InterpretResult;

void vm_init(VM* vm);
void vm_free(VM* vm);
InterpretResult vm_interpret(VM* vm, const char* source, const char* file_path);
```

### Pattern 6: Compiler Structure (AST Walker)
**What:** The compiler walks the typed AST and emits bytecode into a Chunk. It tracks local variables in a flat array that mirrors the runtime stack layout.
**When to use:** Compiling any Pepper source to bytecode.
**Example:**
```c
// compiler.h
typedef struct {
    Token name;             // Variable name token
    int depth;              // Scope depth where declared
    bool is_mutable;        // let vs mut
} Local;

typedef struct {
    Local locals[UINT8_MAX + 1];  // Max 256 locals per scope
    int local_count;              // Current number of locals
    int scope_depth;              // Current nesting depth (0 = global)
    Chunk* chunk;                 // Current chunk being compiled into
    const char* source;           // Source text for error reporting
} Compiler;

// Public API
typedef struct {
    bool had_error;
    Chunk chunk;            // The compiled bytecode
} CompileResult;

CompileResult compile(ASTNode* program, const char* source);
```

### Pattern 7: Short-Circuit Logical Operators
**What:** `and` and `or` use jump instructions instead of dedicated opcodes, achieving short-circuit evaluation.
**When to use:** Compiling logical expressions.
**Example:**
```c
// Compiling "a and b":
// 1. Compile 'a' (result on stack)
// 2. OP_JUMP_IF_FALSE -> end  (if a is false, skip b, result is already false)
// 3. OP_POP                   (discard 'a' since it was true)
// 4. Compile 'b'              (result on stack)
// 5. end:                     (stack has the short-circuit result)

// Compiling "a or b":
// 1. Compile 'a' (result on stack)
// 2. OP_JUMP_IF_FALSE -> else (if a is false, need to evaluate b)
// 3. OP_JUMP -> end           (if a is true, skip b, result is already true)
// 4. else: OP_POP             (discard 'a' since it was false)
// 5. Compile 'b'              (result on stack)
// 6. end:                     (stack has the short-circuit result)
```

### Pattern 8: Native Function Registration (bark)
**What:** bark() is implemented as a native C function, called through the VM's function call mechanism.
**When to use:** Built-in functions that bypass bytecode compilation.
**Example:**
```c
// Option A: Dedicated OP_BARK opcode (simpler for Phase 4)
// The compiler emits OP_BARK when it encounters a bark() call.
// VM handler: pop value, convert to string, print to stdout, push nothing.
// This is simpler for Phase 4 since user-defined function calls are Phase 5.

// Option B: Native function table (more extensible)
// typedef Value (*NativeFn)(int arg_count, Value* args);
// vm_define_native(vm, "bark", bark_native);
// bark_native prints arg to stdout, returns nil/void.
// This is more work but prepares for Phase 5 native functions.

// Recommendation: Use dedicated OP_BARK for Phase 4 simplicity.
// Refactor to native function table in Phase 5 when function calls are added.
```

### Anti-Patterns to Avoid
- **Conflating value stack and call stack:** Use two separate stacks. The value stack holds operands; the call frame stack holds return addresses and frame metadata. Mixing them causes corruption and prevents proper stack unwinding on errors.
- **Forgetting to pop temporaries after expression statements:** An expression like `bark(1 + 2)` pushes 1, pushes 2, adds (leaving 3), then bark prints and pops. If bark is a statement (not assigned), the result of the expression statement must be popped. Otherwise the stack grows with every expression statement.
- **Emitting bytecode before type checking passes:** The compiler must ONLY run after the type checker reports zero errors. Compiling a type-errored AST produces undefined behavior in the bytecode.
- **Using global mutable state for VM:** Pass a VM struct pointer to all functions. Global state prevents testing and future multi-instance support.
- **Skipping bounds checks on stack operations:** Every push must check for stack overflow. Every pop must check for underflow. In C, out-of-bounds access is silent undefined behavior.

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| Hash table for globals/interning | Custom hash map | Existing Table from `src/common/table.h` | Already tested, handles collisions, tombstone deletion, string key lookup, FNV-1a hash |
| Dynamic bytecode array | Custom growable buffer | Existing DynArray pattern or dedicated chunk_write() using GROW_CAPACITY macro | Consistent growth strategy, tested |
| String building for error messages | Manual malloc+strcat chains | Existing StringBuffer from `src/common/strings.h` | Safe incremental appending, automatic growth |
| String interning | Custom intern pool | Existing string_intern() + Table with table_find_string() | Already implemented with hash-based dedup |
| Arena allocation for compiler data | Manual malloc/free per struct | Existing Arena from `src/common/arena.h` | Bulk allocation, single free at phase end |
| Argument parsing | getopt or manual switch | Simple hand-written argc/argv parsing | Only 3-4 flags needed; no library justified |
| Source line display in errors | Custom line extraction | Existing pattern from format_type_error() / format_parse_error() | Walk source to Nth line, find line end, display with caret |

**Key insight:** Phases 1-3 built substantial infrastructure. The bytecode compiler and VM should reuse Table (globals, interning), DynArray (constant pool, bytecode growth), Arena (compiler allocations), StringBuffer (error messages, value-to-string conversion), string_intern() (string deduplication), and the Rust-style error format (format_type_error pattern). New code focuses purely on opcode definitions, AST-to-bytecode compilation logic, and VM execution.

## Common Pitfalls

### Pitfall 1: Stack Imbalance from Expression Statements
**What goes wrong:** Expression statements (like `bark("hello")` or `1 + 2` at statement level) leave values on the stack. Over many statements, the stack fills up and overflows.
**Why it happens:** The compiler emits code for the expression but does not emit OP_POP afterward for statement-level expressions. The type checker already validated the program, so the compiler may not track stack effects.
**How to avoid:** After compiling any NODE_EXPRESSION_STMT, emit OP_POP to discard the result. For bark() specifically, if using a dedicated OP_BARK opcode that does not push a return value, no OP_POP is needed after it. But for general expression statements, OP_POP is mandatory.
**Warning signs:** Stack overflow after running many statements; VM crashes on long programs; stack depth grows monotonically during execution.

### Pitfall 2: Incorrect Jump Offset Patching
**What goes wrong:** Jump instructions (OP_JUMP, OP_JUMP_IF_FALSE) require a 16-bit offset that is not known when the jump is emitted. The offset must be patched later when the target is known. Off-by-one errors in the patch calculation cause jumps to land on wrong instructions.
**Why it happens:** Jump offsets are relative to the instruction AFTER the jump, not to the jump instruction itself. If the patch calculation uses the wrong reference point, every conditional and short-circuit operator is broken.
**How to avoid:** Use an emit-then-patch pattern. When emitting a jump, write placeholder bytes and record the offset. When the target is known, calculate: `offset = current_position - placeholder_position - 2` (the -2 accounts for the two operand bytes themselves). Test with nested conditionals and short-circuit operators.
**Warning signs:** Programs hang (infinite loops from bad jumps); wrong branch taken in if/else; short-circuit operators evaluate both sides.

### Pitfall 3: Integer Overflow Detection in C is Undefined Behavior
**What goes wrong:** Checking `a + b > INT64_MAX` to detect overflow does not work because signed integer overflow in C is undefined behavior. The compiler may optimize away the check entirely.
**Why it happens:** C specification says signed integer overflow is UB. GCC and Clang with optimizations enabled can (and do) remove overflow checks that rely on wrap-around behavior.
**How to avoid:** Use pre-condition checks that detect overflow BEFORE it happens:
```c
// Safe addition overflow check (no UB)
if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b)) {
    runtime_error("integer overflow");
}
```
Or use compiler intrinsics: `__builtin_add_overflow(a, b, &result)` on GCC/Clang, or `_addcarry_u64` on MSVC.
**Warning signs:** Overflow "works" in debug mode but is optimized away in release; UBSan triggers on overflow tests; different behavior on MSVC vs GCC.

### Pitfall 4: String Memory Management Confusion
**What goes wrong:** String ownership becomes unclear -- who frees a concatenated string? Who owns a string constant loaded from the pool? Double-free or use-after-free crashes on string operations.
**Why it happens:** Strings have three creation paths: (1) constants from source code (owned by constant pool), (2) runtime concatenation (newly allocated), (3) interned deduplication (shared). Without clear ownership rules, cleanup is tangled.
**How to avoid:** Every ObjString is reference-counted. The constant pool holds a reference. The value stack holds a reference when a string is pushed. OP_POP decrements. String interning means pointer equality for comparison but does not eliminate reference counting (the intern table holds one reference, users hold others). When ref_count reaches zero, free the string and remove from intern table.
**Warning signs:** ASan reports use-after-free on string operations; memory leaks growing with program size; crashes on string-heavy programs.

### Pitfall 5: Forgetting Source Location Propagation
**What goes wrong:** Runtime errors report "line 0, column 0" because the compiler did not copy AST node source locations into the bytecode's line/column arrays.
**Why it happens:** It is easy to focus on correct bytecode emission and forget to pass line/column to chunk_write() for every byte emitted.
**How to avoid:** Every call to chunk_write() must include the line and column from the current AST node being compiled. Store the "current node" or its location in the compiler state. The Chunk stores line and column per byte, so even operand bytes carry source location (matching the user decision for per-instruction, not per-statement, source location).
**Warning signs:** All runtime errors say "line 0"; errors point to wrong lines; errors point to the start of the program instead of the error location.

### Pitfall 6: Cross-Platform File Reading Issues
**What goes wrong:** The CLI reads source files with `fopen()` + `fread()`. On Windows, opening in text mode translates `\r\n` to `\n`, which changes byte counts. On Linux/macOS, no translation occurs. This causes different line-count calculations across platforms.
**Why it happens:** Default `fopen()` mode on Windows is text mode. The lexer expects consistent source text.
**How to avoid:** Always open source files in binary mode (`"rb"`). The lexer already handles `\r\n` during scanning (Phase 1). Binary mode ensures byte counts match across platforms.
**Warning signs:** Tests pass on Linux but fail on Windows; line numbers off by one on Windows; source snippet display shows wrong content.

## Code Examples

### Compiling a Literal Expression
```c
// Source: let x: int = 42
// AST: NODE_LET_DECL { name="x", initializer=NODE_LITERAL(42) }

static void emit_node(Compiler* c, ASTNode* node) {
    switch (node->type) {
        case NODE_LITERAL:
            emit_literal(c, node);
            break;
        case NODE_LET_DECL:
        case NODE_MUT_DECL:
            emit_var_decl(c, node);
            break;
        // ... other node types
    }
}

static void emit_literal(Compiler* c, ASTNode* node) {
    Token val = node->literal.value;
    switch (val.type) {
        case TOKEN_INT_LITERAL: {
            int64_t n = strtoll(val.start, NULL, 10);
            emit_constant(c, INT_VAL(n), node->line, node->column);
            break;
        }
        case TOKEN_FLOAT_LITERAL: {
            double d = strtod(val.start, NULL);
            emit_constant(c, FLOAT_VAL(d), node->line, node->column);
            break;
        }
        case TOKEN_STRING: {
            // Skip opening and closing quotes
            ObjString* s = copy_string(val.start + 1, val.length - 2);
            emit_constant(c, OBJ_VAL(s), node->line, node->column);
            break;
        }
        case TOKEN_GOOD:
            emit_byte(c, OP_TRUE, node->line, node->column);
            break;
        case TOKEN_BAD:
            emit_byte(c, OP_FALSE, node->line, node->column);
            break;
    }
}

static void emit_constant(Compiler* c, Value value, int line, int col) {
    int index = chunk_add_constant(c->chunk, value);
    if (index <= UINT8_MAX) {
        emit_byte(c, OP_CONSTANT, line, col);
        emit_byte(c, (uint8_t)index, line, col);
    } else {
        emit_byte(c, OP_CONSTANT_LONG, line, col);
        emit_byte(c, (uint8_t)((index >> 8) & 0xFF), line, col);
        emit_byte(c, (uint8_t)(index & 0xFF), line, col);
    }
}
```

### VM Execution Loop Core
```c
static InterpretResult run(VM* vm) {
    CallFrame* frame = &vm->frames[vm->frame_count - 1];

#define READ_BYTE() (*frame->ip++)
#define READ_SHORT() \
    (frame->ip += 2, \
     (uint16_t)((frame->ip[-2] << 8) | frame->ip[-1]))
#define READ_CONSTANT() \
    (frame->chunk->constants.data[READ_BYTE()])
#define BINARY_OP_INT(op) \
    do { \
        if (!IS_INT(peek(vm, 0)) || !IS_INT(peek(vm, 1))) { \
            runtime_error(vm, "Operands must be integers."); \
            return INTERPRET_RUNTIME_ERROR; \
        } \
        int64_t b = AS_INT(pop(vm)); \
        int64_t a = AS_INT(pop(vm)); \
        push(vm, INT_VAL(a op b)); \
    } while (false)

    for (;;) {
        uint8_t instruction = READ_BYTE();
        switch (instruction) {
            case OP_CONSTANT: {
                Value constant = READ_CONSTANT();
                push(vm, constant);
                break;
            }
            case OP_ADD: {
                // Type-specific: int+int, float+float, str+str
                Value b = peek(vm, 0);
                Value a = peek(vm, 1);
                if (IS_INT(a) && IS_INT(b)) {
                    int64_t bv = AS_INT(pop(vm));
                    int64_t av = AS_INT(pop(vm));
                    // Check overflow before computing
                    if (check_add_overflow(av, bv)) {
                        runtime_error(vm, "Ruh-roh! Integer overflow");
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    push(vm, INT_VAL(av + bv));
                } else if (IS_FLOAT(a) && IS_FLOAT(b)) {
                    double bv = AS_FLOAT(pop(vm));
                    double av = AS_FLOAT(pop(vm));
                    push(vm, FLOAT_VAL(av + bv));
                } else if (IS_STRING(a) && IS_STRING(b)) {
                    concatenate_strings(vm);
                } else {
                    runtime_error(vm, "Ruh-roh! Can't add those types together");
                    return INTERPRET_RUNTIME_ERROR;
                }
                break;
            }
            case OP_POP:
                pop(vm);
                break;
            case OP_GET_LOCAL: {
                uint8_t slot = READ_BYTE();
                push(vm, frame->slots[slot]);
                break;
            }
            case OP_SET_LOCAL: {
                uint8_t slot = READ_BYTE();
                frame->slots[slot] = peek(vm, 0);
                break;
            }
            case OP_BARK: {
                Value val = pop(vm);
                print_value(val, stdout);
                fprintf(stdout, "\n");
                break;
            }
            case OP_RETURN: {
                return INTERPRET_OK;
            }
            // ... more cases
        }
    }
}
```

### Disassembler Output Format
```c
// Recommended format (matching user --disassemble flag):
// == <chunk name> ==
// offset  line  instruction         operands
// 0000    1     OP_CONSTANT         0 '42'
// 0002    |     OP_CONSTANT         1 '3.14'
// 0004    |     OP_ADD
// 0005    2     OP_BARK
// 0006    |     OP_RETURN

void disassemble_chunk(Chunk* chunk, const char* name) {
    fprintf(stderr, "== %s ==\n", name);
    for (int offset = 0; offset < chunk->count; ) {
        offset = disassemble_instruction(chunk, offset);
    }
}

int disassemble_instruction(Chunk* chunk, int offset) {
    fprintf(stderr, "%04d ", offset);

    // Show line number or | for same line
    if (offset > 0 && chunk->lines[offset] == chunk->lines[offset - 1]) {
        fprintf(stderr, "   | ");
    } else {
        fprintf(stderr, "%4d ", chunk->lines[offset]);
    }

    uint8_t instruction = chunk->code[offset];
    switch (instruction) {
        case OP_CONSTANT:
            return constant_instruction("OP_CONSTANT", chunk, offset);
        case OP_ADD:
            return simple_instruction("OP_ADD", offset);
        // ...
    }
}
```

### CLI Entry Point
```c
// main.c
int main(int argc, char* argv[]) {
    if (argc < 3 || strcmp(argv[1], "run") != 0) {
        fprintf(stderr, "Usage: pepper run <file.poodle> [--disassemble] [--debug]\n");
        return 2;
    }

    const char* file_path = argv[2];
    bool disassemble = false;
    bool debug_mode = false;
    for (int i = 3; i < argc; i++) {
        if (strcmp(argv[i], "--disassemble") == 0) disassemble = true;
        if (strcmp(argv[i], "--debug") == 0) debug_mode = true;
    }

    // Read source file (binary mode for cross-platform consistency)
    char* source = read_file(file_path);
    if (source == NULL) {
        fprintf(stderr, "Ruh-roh! Could not read file '%s'\n", file_path);
        return 2;
    }

    // Full pipeline: lex -> parse -> check -> compile -> execute
    Arena arena = arena_create(1024 * 1024);  // 1 MB
    ParseResult pr = parse(source, &arena);
    if (pr.had_error) {
        // Print parse errors to stderr
        for (int i = 0; i < pr.error_count; i++) {
            char buf[1024];
            format_parse_error(&pr.errors[i], source, buf, sizeof(buf));
            fprintf(stderr, "%s\n", buf);
        }
        arena_destroy(&arena);
        free(source);
        return 2;
    }

    CheckResult cr = check(pr.program, source, &arena);
    if (cr.had_error) {
        // Print type errors to stderr
        for (int i = 0; i < cr.error_count; i++) {
            char buf[1024];
            format_type_error(&cr.errors[i], source, buf, sizeof(buf));
            fprintf(stderr, "%s\n", buf);
        }
        arena_destroy(&arena);
        free(source);
        return 2;
    }

    CompileResult comp = compile(pr.program, source);
    arena_destroy(&arena);  // AST no longer needed after compilation

    if (comp.had_error) {
        chunk_free(&comp.chunk);
        free(source);
        return 2;
    }

    if (disassemble) {
        disassemble_chunk(&comp.chunk, file_path);
    }

    VM vm;
    vm_init(&vm);
    InterpretResult result = vm_interpret(&vm, &comp.chunk, source, file_path);

    if (debug_mode) {
        fprintf(stderr, "[debug] Objects allocated: %d\n", vm.object_count);
        fprintf(stderr, "[debug] Stack depth at exit: %d\n",
                (int)(vm.stack_top - vm.stack));
    }

    vm_free(&vm);
    chunk_free(&comp.chunk);
    free(source);

    switch (result) {
        case INTERPRET_OK:            return 0;
        case INTERPRET_RUNTIME_ERROR: return 1;
        case INTERPRET_COMPILE_ERROR: return 2;
    }
    return 0;
}
```

**Discretion decision (exit codes):** Use standard Unix conventions: 0 = success, 1 = runtime error (program fault), 2 = compile error (user's source code is invalid). This matches Python, Ruby, and most Unix tools.

**Discretion decision (stack size):** Use 1024 slots for the value stack. 256 is too small for practical programs with nested expressions and function calls. 1024 is 8KB of Value structs (8 bytes each on 64-bit), negligible memory cost.

## State of the Art

| Old Approach | Current Approach | When Changed | Impact |
|--------------|------------------|--------------|--------|
| Single-pass compilation (clox) | Multi-pass with AST (Pepper) | Pepper's static typing requires this | Type checker must see full AST before compilation; compiler walks typed AST rather than parsing directly to bytecode |
| NaN-boxing by default | Tagged union first, NaN-boxing as optimization | Modern VM designs start simple | Debuggability matters more than micro-optimization in v1; NaN-boxing can be adopted later with Value as an opaque typedef |
| printf-based debugging | Structured disassembler with --disassemble flag | Standard practice in mature VMs | Disassembler output is machine-parseable and human-readable; essential for development and debugging |
| Tracing GC from day one | Reference counting for v1 | Complexity management | Reference counting is deterministic and sufficient when no reference cycles exist (Phase 4 has no closures or circular data) |

**Deprecated/outdated:**
- Single-pass compilation: Only appropriate for dynamically-typed languages without static analysis. Pepper's pipeline (with type checker) makes multi-pass mandatory.

## Open Questions

1. **Global variables vs. all-local for Phase 4 scope**
   - What we know: Phase 4 programs are top-level statements only (no user-defined functions until Phase 5). Top-level variables could be compiled as either globals (name-based lookup via Table) or locals (slot-based lookup via stack index).
   - What's unclear: Whether to implement a global variable mechanism now or compile all top-level code as a single "script function" where top-level variables are locals.
   - Recommendation: Compile top-level code as a single implicit "script function" with all top-level variables as locals (stack slots). This avoids implementing globals entirely for Phase 4 and is consistent with how clox treats script-level code. Globals can be added in Phase 5 when functions need to access module-level declarations.

2. **OP_BARK vs. native function table**
   - What we know: bark() is the only built-in function in Phase 4. Phase 5+ will add more built-ins.
   - What's unclear: Whether to use a dedicated OP_BARK opcode (simpler) or a general native function calling mechanism (more extensible).
   - Recommendation: Use OP_BARK for Phase 4. It avoids implementing the full function call mechanism (CallFrame manipulation, native function table) before it is needed. In Phase 5, when function calls are added, bark() can be migrated to the native function table. The cost of this refactor is low (change one opcode to OP_CALL + native dispatch).

3. **String reference counting granularity**
   - What we know: User decided on reference counting. Strings are interned.
   - What's unclear: When exactly to increment/decrement. Does pushing a string constant increment? Does OP_POP of a string decrement?
   - Recommendation: Keep it simple for Phase 4. String constants in the constant pool have ref_count = 1 (owned by the pool). Pushing a string from the constant pool does NOT increment (the constant pool keeps it alive for the program's lifetime). String concatenation creates a new string with ref_count = 1. When OP_POP discards a string, decrement. When ref_count reaches 0, free it. This means constant strings are never freed during execution (only at chunk_free time), which is correct for Phase 4.

4. **Scope depth tracking in compiler**
   - What we know: Phase 4 has only top-level scope. Phase 5 adds functions with nested scopes.
   - What's unclear: Whether to implement scope depth tracking now or defer.
   - Recommendation: Implement scope depth from the start. It is trivial (an int counter + beginScope/endScope functions) and prevents a refactor in Phase 5. When a scope ends, emit OP_POP for each local declared in that scope.

## Sources

### Primary (HIGH confidence)
- Existing codebase: `src/checker/checker.h`, `src/checker/checker.c` (CheckResult API, type system, error formatting pattern) -- directly inspected
- Existing codebase: `src/parser/ast.h` (all AST node types the compiler must handle) -- directly inspected
- Existing codebase: `src/common/table.h` (hash table for globals, string interning) -- directly inspected
- Existing codebase: `src/common/strings.h` (StringBuffer, string_intern) -- directly inspected
- Existing codebase: `src/common/arena.h` (arena allocator for compiler data) -- directly inspected
- Existing codebase: `src/common/array.h` (DynArray for bytecode/constant growth) -- directly inspected
- Existing codebase: `CMakeLists.txt`, `tests/CMakeLists.txt` (build system, test registration pattern) -- directly inspected
- [Crafting Interpreters - A Virtual Machine](https://craftinginterpreters.com/a-virtual-machine.html) -- VM struct, execution loop, stack operations, InterpretResult
- [Crafting Interpreters - Chunks of Bytecode](https://craftinginterpreters.com/chunks-of-bytecode.html) -- Chunk struct, opcode enum, constant pool, line information, disassembler
- [Crafting Interpreters - Compiling Expressions](https://craftinginterpreters.com/compiling-expressions.html) -- Expression-to-bytecode compilation patterns
- [Crafting Interpreters - Local Variables](https://craftinginterpreters.com/local-variables.html) -- Local variable tracking, scope depth, stack slot assignment
- [Crafting Interpreters - Calls and Functions](https://craftinginterpreters.com/calls-and-functions.html) -- CallFrame struct, separate call stack, native function interface
- [Crafting Interpreters - Strings](https://craftinginterpreters.com/strings.html) -- ObjString, heap object system, string interning

### Secondary (MEDIUM confidence)
- Prior project research: `.planning/research/ARCHITECTURE.md` -- Pipeline architecture, data flow, component responsibilities
- Prior project research: `.planning/research/PITFALLS.md` -- Stack overflow checking, separate stacks, memory ownership
- Prior project research: `.planning/research/STACK.md` -- C17 + CMake + Ninja + Unity, zero external dependencies

### Tertiary (LOW confidence)
- None -- all findings verified against existing codebase or authoritative Crafting Interpreters reference

## Metadata

**Confidence breakdown:**
- Standard stack: HIGH - All infrastructure exists from Phases 1-3; bytecode VM is the most well-documented domain in compiler construction (Crafting Interpreters covers it exhaustively in C)
- Architecture: HIGH - AST-walking compiler and stack-based VM with tagged unions follow the exact patterns from Crafting Interpreters, adapted for Pepper's multi-pass pipeline (separate type checker). Every pattern verified against existing codebase conventions (Arena for allocation, Table for hash maps, DynArray for dynamic arrays, Rust-style error formatting)
- Pitfalls: HIGH - Identified from Crafting Interpreters VM chapters, prior project pitfalls research, and C-specific concerns (integer overflow UB, cross-platform file reading, reference counting ownership). All critical pitfalls have concrete prevention strategies

**Research date:** 2026-02-25
**Valid until:** 2026-03-25 (stable domain -- bytecode VM techniques are well-established and do not change)
