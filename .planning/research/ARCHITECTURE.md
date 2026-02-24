# Architecture Research

**Domain:** Compiled programming language with custom bytecode VM (Pepper)
**Researched:** 2026-02-24
**Confidence:** HIGH

## Standard Architecture

### System Overview

Pepper follows the classic compiled-language-to-bytecode pipeline. Every mature bytecode language (Java, Python, Lua, Ruby) uses a variant of this architecture. The pipeline is strictly sequential: each stage consumes the output of the previous stage and produces a well-defined intermediate representation for the next.

```
                        PEPPER COMPILATION PIPELINE

  Source Code (.pepper)
        |
        v
  +------------------+
  |      LEXER       |   Converts source text into token stream.
  |  (Scanner)       |   Handles indentation -> INDENT/DEDENT tokens.
  +------------------+   Outputs: Token[]
        |
        v
  +------------------+
  |      PARSER      |   Builds Abstract Syntax Tree from tokens.
  |  (Recursive      |   Handles operator precedence, nesting,
  |   Descent)       |   function definitions, control flow.
  +------------------+   Outputs: AST (tree of nodes)
        |
        v
  +------------------+
  |   TYPE CHECKER   |   Walks AST, resolves names, checks types.
  |  (Semantic       |   Builds and queries Symbol Table.
  |   Analysis)      |   Annotates AST with type information.
  +------------------+   Outputs: Annotated AST + Symbol Table
        |
        v
  +------------------+
  |    BYTECODE      |   Walks annotated AST, emits bytecode
  |    COMPILER      |   instructions into Chunk structures.
  |  (Code Gen)      |   Resolves variables to stack slots.
  +------------------+   Outputs: Chunk (bytecode + constants + debug info)
        |
        v
  +------------------+
  |   PEPPER VM      |   Stack-based virtual machine.
  |  (Execution      |   Fetch-decode-execute loop over bytecode.
  |   Engine)        |   Manages call stack, memory, built-ins.
  +------------------+   Outputs: Program behavior (stdout, side effects)
```

### Component Responsibilities

| Component | Responsibility | Typical Implementation |
|-----------|----------------|------------------------|
| **Lexer** | Tokenize source code; handle indentation-based scoping by emitting INDENT/DEDENT tokens; track line/column for error reporting | Hand-written scanner with state machine; indentation stack for offside rule |
| **Parser** | Convert flat token stream into hierarchical AST; enforce grammar rules; report syntax errors with recovery | Recursive descent parser (Pratt parser for expressions); hand-written, not generated |
| **Type Checker** | Name resolution, scope analysis, type verification; build symbol table; annotate AST with resolved types | Two-pass: first collect declarations, then check usages; hierarchical symbol table with scope chain |
| **Bytecode Compiler** | Walk annotated AST and emit bytecode instructions; manage constant pool; resolve local variables to stack offsets | Single-pass AST walk; emit into Chunk data structure; nested CompilationScope for functions |
| **Virtual Machine** | Execute bytecode; manage evaluation stack, call frames, global variables; provide runtime services (I/O, memory) | Stack-based VM with switch-dispatch loop; call frame stack; value representation with tagged unions |
| **Standard Library** | Built-in functions (I/O, math, string ops); native function interface | C functions registered as callable objects in global scope |
| **Error Reporter** | Collect and display errors from all phases; provide source location, context, and suggestions | Shared error context passed through all phases; accumulates errors for batch reporting |

## Recommended Project Structure

```
pepper/
├── src/
│   ├── common.h              # Shared types, macros, config constants
│   ├── main.c                # Entry point: CLI argument parsing, mode dispatch
│   │
│   ├── lexer.h / lexer.c     # Tokenizer with indentation handling
│   ├── token.h               # Token type enum and Token struct definition
│   │
│   ├── parser.h / parser.c   # Recursive descent parser, AST construction
│   ├── ast.h / ast.c         # AST node type definitions, constructors, free
│   │
│   ├── types.h / types.c     # Type representation (int, float, str, bool, fn, breed)
│   ├── symtable.h / symtable.c  # Symbol table: scoped name -> type+slot mapping
│   ├── checker.h / checker.c # Type checker: walks AST, queries/updates symtable
│   │
│   ├── compiler.h / compiler.c  # Bytecode emitter: AST -> Chunk
│   ├── chunk.h / chunk.c     # Bytecode container: code array, constant pool, lines
│   ├── opcode.h              # Bytecode instruction enum (OP_CONST, OP_ADD, etc.)
│   │
│   ├── vm.h / vm.c           # Virtual machine: execution loop, stack, frames
│   ├── value.h / value.c     # Runtime value representation (tagged union)
│   ├── object.h / object.c   # Heap-allocated objects (strings, functions, breeds)
│   ├── memory.h / memory.c   # Allocation, reallocation, reference counting
│   │
│   ├── builtins.h / builtins.c  # Native functions: bark(), math, string ops
│   ├── debug.h / debug.c     # Bytecode disassembler, AST printer, diagnostics
│   └── error.h / error.c     # Error reporting with source context
│
├── include/                   # Public headers (if building as library)
│
├── stdlib/                    # Pepper standard library modules (.pepper files)
│   ├── math.pepper
│   ├── string.pepper
│   └── io.pepper
│
├── tests/                     # Test programs organized by feature
│   ├── lexer/
│   ├── parser/
│   ├── types/
│   ├── compiler/
│   ├── vm/
│   └── integration/           # End-to-end .pepper programs with expected output
│
├── tools/
│   ├── disasm.c               # Standalone disassembler for .pbc files
│   └── run_tests.sh           # Test runner script
│
├── Makefile                   # Cross-platform build (or CMakeLists.txt)
└── README.md
```

### Structure Rationale

- **Flat `src/` directory:** At ~20 source files, subdirectories add navigation cost without benefit. clox uses the same flat structure successfully. Subdirectories become worthwhile only past ~40 files.
- **Separate header per concern:** Each component has a clean `.h` interface. This enforces component boundaries at the C level -- you cannot accidentally use VM internals from the parser if you do not include `vm.h`.
- **`token.h` separate from `lexer.h`:** The Token struct is consumed by both the lexer and parser. Separating it prevents circular includes and makes the boundary explicit.
- **`ast.h` separate from `parser.h`:** The AST is consumed by the parser (produces), type checker (reads/annotates), and compiler (reads). It is a shared data contract.
- **`opcode.h` separate from everything:** Opcodes are referenced by the compiler (emits), VM (executes), and debugger (disassembles). Single source of truth.
- **`tests/` mirroring components:** Each pipeline stage can be tested independently before integration.

## Architectural Patterns

### Pattern 1: Pipeline Architecture (Sequential Transformation)

**What:** Each compiler stage is a pure transformation: it takes one IR (intermediate representation) and produces the next. Stages do not reach backwards or skip stages.

**When to use:** Always. This is the foundational pattern for any compiler.

**Trade-offs:**
- PRO: Each stage is independently testable and replaceable
- PRO: Clear data contracts between stages
- PRO: Errors can be caught early and reported with context from the right stage
- CON: Multiple AST walks may be slower than single-pass compilation
- CON: Intermediate allocations (AST nodes) have memory cost

**Example:**
```c
// main.c -- the pipeline in code
TokenList tokens = lex(source);
if (had_error()) return COMPILE_ERROR;

AST* ast = parse(tokens);
if (had_error()) return COMPILE_ERROR;

SymTable* symbols = check_types(ast);
if (had_error()) return COMPILE_ERROR;

Chunk* chunk = compile(ast, symbols);
if (had_error()) return COMPILE_ERROR;

InterpretResult result = vm_run(chunk);
```

**Pepper-specific note:** Because Pepper has static types (unlike Lox which is dynamic), the type checker is a mandatory separate pass. In dynamically-typed languages you can skip this and go directly from AST to bytecode. Pepper cannot.

### Pattern 2: Indentation as Tokens (Offside Rule in the Lexer)

**What:** The lexer maintains an indentation stack. When indentation increases, it emits an INDENT token. When it decreases, it emits one or more DEDENT tokens. The parser then treats INDENT/DEDENT exactly like opening/closing braces.

**When to use:** Any language with significant whitespace (Python, Haskell, F#, Pepper).

**Trade-offs:**
- PRO: Parser stays context-free -- it sees INDENT/DEDENT as block delimiters
- PRO: Clean separation of concerns -- only the lexer knows about whitespace
- CON: Lexer becomes stateful (must track indentation stack)
- CON: Mixed tabs/spaces create ambiguity -- must pick one and enforce it

**Example:**
```c
// In the lexer -- maintaining indentation state
typedef struct {
    int indent_stack[MAX_INDENT_DEPTH];
    int indent_top;
    // ... other lexer state
} Lexer;

// At the start of each line:
// 1. Count leading spaces
// 2. Compare to indent_stack[indent_top]
// 3. If greater: push new level, emit TOKEN_INDENT
// 4. If equal: emit nothing (same block)
// 5. If less: pop levels until match, emit TOKEN_DEDENT for each pop
// 6. If no match found: indentation error
```

**Pepper-specific note:** Pepper should enforce spaces-only (no tabs) to avoid the Python mixed-indentation nightmare. Use 4 spaces as the canonical indent width.

### Pattern 3: Stack-Based Bytecode VM

**What:** The VM uses an evaluation stack (LIFO) for all value operations. Instructions push/pop values. No register allocation needed.

**When to use:** Use stack-based for a first implementation. It is dramatically simpler to compile to than register-based.

**Trade-offs:**
- PRO: Compiler is much simpler -- no register allocation pass needed
- PRO: Compact bytecode (no register operands in most instructions)
- PRO: Natural fit for expression evaluation and function calls
- CON: More instructions executed per operation (push/pop overhead)
- CON: ~47% more instructions than register-based (per 2025 research by Simek)
- CON: Harder to optimize later with JIT

**Recommendation for Pepper:** Use stack-based. The compilation simplicity advantage is overwhelming for a v1. Register-based is a future optimization if performance becomes critical. CPython, JVM, Lua 4, Ruby, and CLR all use stack-based VMs.

**Example:**
```c
// Evaluating: 3 + 5 * 2
//
// Bytecode:
//   OP_CONSTANT 0    (value: 3)    -- push 3
//   OP_CONSTANT 1    (value: 5)    -- push 5
//   OP_CONSTANT 2    (value: 2)    -- push 2
//   OP_MULTIPLY                    -- pop 2 and 5, push 10
//   OP_ADD                         -- pop 10 and 3, push 13

// VM execution loop core
for (;;) {
    uint8_t instruction = READ_BYTE();
    switch (instruction) {
        case OP_CONSTANT: {
            Value constant = READ_CONSTANT();
            push(constant);
            break;
        }
        case OP_ADD: {
            Value b = pop();
            Value a = pop();
            push(add_values(a, b));  // type-aware addition
            break;
        }
        // ...
    }
}
```

### Pattern 4: Tagged Union Value Representation

**What:** Runtime values are represented as a C struct containing a type tag and a union of possible payloads. This avoids heap allocation for primitives.

**When to use:** Always in a C-based VM with multiple value types.

**Trade-offs:**
- PRO: Primitives (int, float, bool) stay on the stack -- no heap allocation
- PRO: Type checking at runtime is a simple tag comparison
- CON: Every value is sizeof(tag) + sizeof(largest_union_member), even bools
- CON: NaN-boxing is more space-efficient but harder to implement

**Example:**
```c
typedef enum {
    VAL_BOOL,
    VAL_INT,
    VAL_FLOAT,
    VAL_NIL,
    VAL_OBJ,    // pointer to heap-allocated object (string, function, breed)
} ValueType;

typedef struct {
    ValueType type;
    union {
        bool boolean;
        int64_t integer;
        double floating;
        Obj* obj;       // heap objects use a separate object system
    } as;
} Value;

// Usage:
#define IS_INT(value)    ((value).type == VAL_INT)
#define AS_INT(value)    ((value).as.integer)
#define INT_VAL(val)     ((Value){VAL_INT, {.integer = val}})
```

**Pepper-specific note:** Because Pepper is statically typed, the type checker has already verified types at compile time. The runtime tags serve as safety nets and for polymorphic operations (printing values of any type). You may later explore removing runtime tags for statically-proven code paths as an optimization.

### Pattern 5: Hierarchical Symbol Table with Scope Chain

**What:** Each lexical scope (function body, loop body, block) gets its own symbol table that points to its enclosing scope. Name lookup walks up the chain.

**When to use:** Any language with nested scopes and static typing.

**Trade-offs:**
- PRO: Natural representation of lexical scoping
- PRO: Closures and free variables fall out naturally from the chain walk
- CON: Hash table per scope has overhead for small scopes
- CON: Chain walking is O(depth) per lookup

**Example:**
```c
typedef struct SymTable {
    struct SymTable* enclosing;  // parent scope (NULL for global)
    HashTable entries;           // name -> Symbol mapping
    int local_count;             // number of locals in this scope
} SymTable;

typedef struct {
    const char* name;
    Type* type;                  // resolved type
    int slot;                    // stack slot (for locals) or global index
    bool is_mutable;             // let vs mut
    bool is_initialized;
} Symbol;

// Lookup walks the scope chain
Symbol* resolve(SymTable* scope, const char* name) {
    while (scope != NULL) {
        Symbol* sym = hash_table_get(&scope->entries, name);
        if (sym != NULL) return sym;
        scope = scope->enclosing;
    }
    return NULL;  // undeclared
}
```

## Data Flow

### Compilation Data Flow

```
Source Text (const char*)
    |
    | lex()
    v
Token Stream (Token[])
    |  Each token: { type, lexeme, line, column }
    |  Special tokens: TOKEN_INDENT, TOKEN_DEDENT, TOKEN_NEWLINE, TOKEN_EOF
    |
    | parse()
    v
Abstract Syntax Tree (AST*)
    |  Tree of nodes: FnDecl, BinaryExpr, IfStmt, LoopStmt, etc.
    |  Each node stores source location for error reporting
    |  Types NOT yet resolved (only syntactic structure)
    |
    | check_types()
    v
Annotated AST + Symbol Table
    |  AST nodes now carry resolved type information
    |  Symbol table maps every name to its type, scope depth, and stack slot
    |  Type errors have been caught and reported
    |
    | compile()
    v
Chunk (bytecode container)
    |  code[]: uint8_t array of opcodes and operands
    |  constants[]: Value array (literals, function objects)
    |  lines[]: int array (source line per instruction, for errors)
    |
    | vm_run()
    v
Execution (side effects, return value)
    VM state: evaluation stack, call frames, global table
    Output via bark() -> stdout
```

### Runtime Execution Data Flow

```
Chunk.code[]  ----ip---->  Current Instruction
                                |
                 +--------------+--------------+
                 |              |              |
           OP_CONSTANT     OP_ADD/etc      OP_CALL
                 |              |              |
                 v              v              v
           constants[]    stack[top-1]    Push new CallFrame
           lookup by     + stack[top]    {function, ip, slots}
           operand idx        |              |
                 |           pop 2           Save caller ip
                 v          push result      Set ip to callee
           push value          |             code start
            on stack           v              |
                 |         stack[top]         v
                 v              |         Resume in callee
           stack[top]          ...        function bytecode
```

### Key Data Flows

1. **Source-to-tokens:** The lexer reads characters one at a time. It maintains an indentation stack (int array) to emit INDENT/DEDENT. Tokens are produced on demand (the parser calls `next_token()` -- no intermediate array needed).

2. **Tokens-to-AST:** The parser calls the lexer for tokens and builds heap-allocated AST nodes. Each parse function (e.g., `parse_if_stmt`) corresponds to a grammar rule. The AST is the first persistent data structure in the pipeline.

3. **AST-to-annotated-AST:** The type checker walks the AST twice. Pass 1 collects all declarations (function signatures, variable types) into the symbol table. Pass 2 checks usages against declarations, verifying type compatibility and annotating each expression node with its resolved type.

4. **Annotated-AST-to-bytecode:** The compiler walks the annotated AST and emits instructions into a Chunk. Local variables map to stack slots (resolved during type checking). Constants go into the constant pool. Nested functions create nested Chunks.

5. **Bytecode-to-execution:** The VM reads one byte at a time from `chunk->code[ip]`, decodes the opcode, and dispatches to the handler. The evaluation stack shuttles values between instructions. Call frames manage function invocation state.

## Scaling Considerations

These are not "user scale" considerations (Pepper is a programming language, not a service) but rather "program complexity scale" -- how the architecture handles increasingly complex Pepper programs.

| Scale | Architecture Adjustments |
|-------|--------------------------|
| Toy programs (<100 lines) | Everything works. Single-pass compilation is fine. Linear symbol table lookup is fine. |
| Small programs (100-1000 lines) | Hash table symbol table becomes important. Constant pool may exceed 256 entries -- need OP_CONSTANT_LONG (16-bit operand). |
| Medium programs (1K-10K lines) | Module/import system needed (`retrieve`). Separate compilation per module. Bytecode serialization to disk (.pbc files). |
| Large programs (10K+ lines) | Compilation speed matters. Consider incremental compilation. Stack overflow risk in deep recursion -- may need stack growth. |

### Scaling Priorities

1. **First bottleneck: Constant pool overflow.** A single-byte operand for OP_CONSTANT limits you to 256 constants per chunk. Plan for a two-byte variant (OP_CONSTANT_LONG) from the start.
2. **Second bottleneck: Deep recursion.** Fixed-size call frame stack will overflow. Start with 256 frames, but plan the error handling for stack overflow early.
3. **Third bottleneck: String interning.** Without string interning, every string comparison is O(n). Intern strings at creation time so equality checks become pointer comparisons.

## Anti-Patterns

### Anti-Pattern 1: Skipping the AST (Single-Pass Compilation from Tokens)

**What people do:** Compile directly from the parser to bytecode in a single pass, as clox does (Crafting Interpreters Part III).

**Why it is wrong for Pepper:** clox is dynamically typed -- it has no type checking pass, so single-pass works. Pepper is statically typed. You MUST have the full AST available before type checking, because type checking requires forward references (a function declared later can be called earlier) and multi-pass analysis. Building an AST is not optional for Pepper.

**Do this instead:** Build a full AST in the parser. Walk it in the type checker. Walk it again in the compiler. The extra AST walk is negligible cost compared to the architectural clarity gained.

### Anti-Pattern 2: Mixing Indentation Logic into the Parser

**What people do:** Try to handle indentation-based scoping in the parser by counting whitespace during parsing.

**Why it is wrong:** It makes the parser context-sensitive, which breaks recursive descent. The parser's grammar becomes entangled with whitespace rules, making it nearly impossible to maintain or extend.

**Do this instead:** Handle ALL indentation logic in the lexer. Emit INDENT and DEDENT tokens. The parser treats them exactly like `{` and `}` in a brace-delimited language. This is exactly how CPython does it, and it is the established correct approach (Landin's offside rule).

### Anti-Pattern 3: Runtime Type Checking Without Compile-Time Types

**What people do:** Declare the language "statically typed" but only check types at runtime via value tags, because it is easier to implement.

**Why it is wrong:** You lose all the benefits of static typing: no compile-time error catching, no type-based optimizations, no IDE-ready type information. Users get the syntax burden of type annotations with none of the benefits.

**Do this instead:** Implement a real type checker pass that runs before bytecode compilation. The runtime tags then serve as debug assertions, not as the type system.

### Anti-Pattern 4: Monolithic Source File

**What people do:** Put the entire compiler in one or two .c files because "it is a small project."

**Why it is wrong:** Compilation stages have fundamentally different concerns. A lexer bug and a VM bug require different mental models to debug. Monolithic files make testing individual stages impossible and code navigation painful.

**Do this instead:** One .h/.c pair per major component. The overhead of a few extra files is trivially small. The clarity gained is enormous.

### Anti-Pattern 5: Neglecting Error Recovery

**What people do:** Stop compilation at the first error.

**Why it is wrong:** Users write code with multiple errors. If the compiler stops at the first one, the edit-compile-fix cycle becomes agonizingly slow.

**Do this instead:** Implement panic mode recovery in the parser (synchronize at statement boundaries). In the type checker, continue checking after type errors using an "error type" sentinel. Report all errors at the end. This does not need to be perfect in v1, but the architecture should support it.

## Integration Points

### Internal Boundaries

| Boundary | Communication | Notes |
|----------|---------------|-------|
| Lexer -> Parser | `next_token()` pull interface | Parser calls lexer on demand. No intermediate token array. Keeps memory low. |
| Parser -> Type Checker | `AST*` tree passed by pointer | Type checker receives ownership of AST. Annotates in-place. |
| Type Checker -> Compiler | `AST*` + `SymTable*` | Compiler reads type annotations and symbol slot assignments from the annotated AST. |
| Compiler -> VM | `Chunk*` passed by pointer | VM does not own the chunk -- it reads from it. Chunk may outlive the VM run (for REPL). |
| All stages -> Error Reporter | Shared `ErrorContext*` | Every stage writes errors to the same reporter. Reporter owns the error list and handles display. |
| VM -> Built-ins | Function pointer table | Native functions are registered as `NativeFn` objects. VM calls them through a unified interface. |

### Build Order Dependencies (What to Build First)

This is the critical information for roadmap phasing. Each component depends on the ones above it:

```
Layer 0 (Foundation):
    common.h, value.h/c, memory.h/c, error.h/c
    -- Shared types and utilities used by everything

Layer 1 (Front-End Input):
    token.h, lexer.h/c
    -- Can be built and tested independently with unit tests
    -- Test: source string in, token stream out

Layer 2 (Front-End Structure):
    ast.h/c, parser.h/c
    -- Depends on: Layer 0, Layer 1
    -- Test: source string in, AST out (print AST for verification)

Layer 3 (Semantic Analysis):
    types.h/c, symtable.h/c, checker.h/c
    -- Depends on: Layer 0, Layer 2 (needs AST)
    -- Test: AST in, annotated AST + errors out

Layer 4 (Code Generation):
    opcode.h, chunk.h/c, compiler.h/c
    -- Depends on: Layer 0, Layer 2, Layer 3
    -- Test: annotated AST in, bytecode out (disassemble for verification)

Layer 5 (Execution):
    object.h/c, vm.h/c, builtins.h/c
    -- Depends on: Layer 0, Layer 4 (needs Chunk)
    -- Test: bytecode in, output verification

Layer 6 (Integration):
    main.c, debug.h/c
    -- Ties everything together
    -- Test: end-to-end .pepper programs
```

**Critical path:** Layers 0-1-2-4-5 form the minimum path to "hello world" (you can skip the type checker initially by not enforcing types, just to prove the pipeline works). Layer 3 (type checker) can be slotted in between layers 2 and 4 once the basic pipeline runs.

### Suggested Build Order for Milestones

1. **Foundation + Lexer** -- Get tokens flowing, including INDENT/DEDENT
2. **Parser + AST** -- Get tree structure from tokens
3. **Minimal Compiler + VM** -- Skip type checking, compile directly from AST to bytecode, execute `bark("Hello, world!")`
4. **Type Checker** -- Insert between parser and compiler
5. **Full Language Features** -- Variables, functions, control flow, breeds
6. **Standard Library + Polish** -- Built-ins, error messages, REPL

## Sources

- [Crafting Interpreters - A Virtual Machine](https://craftinginterpreters.com/a-virtual-machine.html) -- Authoritative reference for stack-based bytecode VM architecture in C (HIGH confidence)
- [Crafting Interpreters - Chunks of Bytecode](https://craftinginterpreters.com/chunks-of-bytecode.html) -- Bytecode chunk format, constant pool design (HIGH confidence)
- [Crafting Interpreters - A Map of the Territory](https://craftinginterpreters.com/a-map-of-the-territory.html) -- Complete compilation pipeline stages overview (HIGH confidence)
- [CPython Compiler Architecture](https://tenthousandmeters.com/blog/python-behind-the-scenes-2-how-the-cpython-compiler-works/) -- Multi-pass compilation with symbol table, CFG, particularly relevant for indentation-based language (HIGH confidence)
- [Register-Based vs Stack-Based VMs (Simek 2025)](https://onlinelibrary.wiley.com/doi/full/10.1002/spe.70014) -- 2025 research confirming stack-based is simpler to compile to despite ~47% more instructions (MEDIUM confidence)
- [Off-side Rule - Wikipedia](https://en.wikipedia.org/wiki/Off-side_rule) -- Canonical description of indentation-as-block-delimiter technique (HIGH confidence)
- [Principled Parsing for Indentation-Sensitive Languages](https://michaeldadams.org/papers/layout_parsing/LayoutParsing.pdf) -- Academic treatment of offside rule implementation (MEDIUM confidence)
- [MonkeyC Bytecode VM](https://vivekn.dev/blog/bytecode-vm-scratch/) -- Practical reference for compiler+VM architecture in a small language (MEDIUM confidence)
- [Crafting Interpreters - Garbage Collection](https://craftinginterpreters.com/garbage-collection.html) -- Mark-sweep GC for bytecode VMs (HIGH confidence, though Pepper v1 uses reference counting)
- [Symbol Table in Compiler Design](https://www.geeksforgeeks.org/compiler-design/symbol-table-compiler/) -- Symbol table implementation patterns (MEDIUM confidence)
- [Writing Good Compiler Error Messages](https://calebmer.com/2019/07/01/writing-good-compiler-error-messages.html) -- Error reporting best practices (MEDIUM confidence)

---
*Architecture research for: Pepper programming language (compiled, bytecode VM, C bootstrap)*
*Researched: 2026-02-24*
