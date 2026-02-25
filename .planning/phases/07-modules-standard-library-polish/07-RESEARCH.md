# Phase 7: Modules, Standard Library & Polish - Research

**Researched:** 2026-02-25
**Domain:** Module system, native function infrastructure, standard library, REPL, error reporting
**Confidence:** HIGH

## Summary

Phase 7 transforms Pepper from a working language into a usable one. There are five major workstreams: (1) a native function infrastructure to support standard library functions, (2) a module/import system with `retrieve ... from`, (3) standard library modules (math, str, io) plus stdin input, (4) an interactive REPL with line editing, and (5) polished error messages with color and dog-themed personality.

The codebase is well-structured after 6 phases of development. The clox-pattern VM already handles closures, method dispatch (OP_INVOKE), and built-in bark() via special-cased compilation. The primary architectural challenge is introducing a general-purpose native function mechanism (ObjNative) to replace the current bark-as-special-case approach, then building the standard library on top of it. The module system requires changes at every pipeline stage (lexer, parser, checker, compiler, VM) but follows well-understood file-import patterns. The REPL wraps the existing pipeline in a read-eval-print loop. Error message polish refactors existing format_parse_error/format_type_error into a shared diagnostic module with ANSI color and dog-themed prefixes.

**Primary recommendation:** Implement native function infrastructure first (ObjNative), then build standard library and input() on it, then module system, then REPL, then error polish as the final layer since it touches all error paths.

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions
- **Math module (moderate):** Core: abs, min, max, pow, sqrt, floor, ceil. Trig: sin, cos, tan. Constants: PI, E. Random number generation. Clamping.
- **String module (essentials + parsing):** Text manipulation: trim, upper, lower, contains, starts_with, ends_with, replace, repeat. Parsing: to_int, to_float, is_numeric, pad_left, pad_right. Complements existing built-ins (split, join, length).
- **IO module (simple + handle-based):** Simple functions: read_file(path), write_file(path, content). Handle-based: open(path, mode) returns file handle, read/write/close on handle. Both APIs available.
- **Stdin input:** `input(prompt)` -- prints prompt, blocks for one line, returns string. User converts to int/float as needed. Like Python's input().
- **REPL prompt and display:** Decorated prompt: `🐕 pepper> `. Results prefixed with `=> `. Dog emoji personality.
- **Multi-line input:** Auto-detect incomplete expressions (open blocks, trailing colon). Continue with `...> ` continuation prompt. Like Python's REPL.
- **REPL niceties:** Up/down arrow history recall. Tab completion for variable names, keywords, and module names. Uses readline or similar library.
- **Invocation:** `pepper` with no arguments launches REPL. `pepper file.pe` runs the file. Like Python's invocation model.
- **Error personality:** Dog theme level: light touch. Dog puns in prefix only: "Ruh-roh!", "Bad fetch!", etc. Explanation itself is clear and technical.
- **Source snippet style:** Rust-style underlines. Show source line with colored underline/caret pointing to exact error location. Line numbers in gutter. Proven, readable format.
- **Fix suggestions:** Yes. "Did you mean `fetch`?" for typos. "Expected int, try `to_int()`" for type mismatches. Actionable and beginner-friendly.
- **Color:** Auto-detect via isatty(). Colored output when stdout is terminal. Plain text when piped/redirected.
- **Module path resolution:** `retrieve abs, max from "math"` -- bare names resolve to standard library. `retrieve greet from "./utils.pe"` -- relative paths resolve from importing file. Simple and predictable.
- **Import style:** Selective only. `retrieve abs, max from "math"` -- only named items brought into scope. No wildcard/star imports.
- **Exports:** Everything public. All top-level definitions in a .pe file are importable. No export syntax needed.
- **Circular imports:** Error with dependency chain: "A imports B imports A". Don't try to resolve them.

### Claude's Discretion
- Exact readline/linenoise library choice for REPL
- Random number generation algorithm
- Specific dog pun vocabulary for error prefixes
- Tab completion implementation strategy
- File handle API details (modes, error handling)
- Internal module caching strategy

### Deferred Ideas (OUT OF SCOPE)
None -- discussion stayed within phase scope
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|-----------------|
| IO-02 | Input function reads a line from stdin and returns `str` | Native function infrastructure (ObjNative) + `input(prompt)` implementation using fgets/getline |
| IO-04 | Module system with `retrieve` for importing other Pepper files | New AST node NODE_RETRIEVE, TOKEN_FROM keyword, per-module compilation pipeline, module cache |
| IO-05 | Standard library modules: `math` (abs, min, max, pow), `str` (utilities), `io` (file read/write) | Native function tables per module, C math.h/string.h/stdio.h wrappers, module resolution by name |
| DX-01 | Elm/Rust-quality error messages with dog personality, source snippets, and line/column info | Shared diagnostic module with ANSI color, dog-themed prefixes, fix suggestions |
| DX-04 | Interactive REPL for expression evaluation and exploration | Line editing library (linenoise recommended), incomplete expression detection, expression-result display |
</phase_requirements>

## Architecture Patterns

### Recommended Project Structure

```
src/
├── common/         # (existing) arena, array, table, strings
├── lexer/          # (existing) + TOKEN_FROM keyword
├── parser/         # (existing) + NODE_RETRIEVE parsing
├── checker/        # (existing) + retrieve statement checking, native fn signatures
├── compiler/       # (existing) + retrieve compilation, native call compilation
├── vm/             # (existing) + ObjNative, native dispatch, module loading
├── stdlib/         # (NEW) native function implementations
│   ├── stdlib.h    # Module registry API
│   ├── stdlib.c    # Module registration + input() built-in
│   ├── math_mod.c  # Math module native functions
│   ├── str_mod.c   # String module native functions
│   └── io_mod.c    # IO module native functions
├── diagnostic/     # (NEW) shared error formatting
│   ├── diagnostic.h # Unified error formatting API
│   └── diagnostic.c # ANSI color, dog prefixes, source snippets
├── repl/           # (NEW) REPL loop
│   ├── repl.h      # REPL API
│   └── repl.c      # Read-eval-print loop with linenoise
├── debug/          # (existing)
└── main.c          # Modified: no-arg=REPL, file=run, retrieve=modules
```

### Pattern 1: Native Function Object (clox pattern)

**What:** Add ObjNative as a new Obj subtype. Native functions are C functions with a standard signature that the VM can call without creating a CallFrame.

**When to use:** For all standard library functions and `input()`.

**Example:**
```c
// In object.h
typedef Value (*NativeFn)(int arg_count, Value* args);

typedef struct {
    Obj obj;
    NativeFn function;
    int arity;            // Expected argument count (-1 for variadic)
    const char* name;     // Function name for error messages
} ObjNative;

// In vm.c OP_CALL handler
case OBJ_NATIVE: {
    NativeFn native = ((ObjNative*)AS_OBJ(callee))->function;
    Value result = native(arg_count, vm->stack_top - arg_count);
    vm->stack_top -= arg_count + 1;
    push(vm, result);
    break;
}
```

### Pattern 2: Module as Compilation Unit

**What:** Each imported .pe file is compiled through the full pipeline (lex, parse, check, compile) independently. The resulting ObjFunction is executed once to populate a module table, and requested names are extracted into the importer's scope.

**When to use:** For `retrieve X from "./file.pe"` file imports.

**Example flow:**
```
1. Parser encounters: retrieve greet from "./utils.pe"
2. Creates NODE_RETRIEVE { names: ["greet"], path: "./utils.pe" }
3. Checker validates names are valid identifiers
4. At compile/load time:
   a. Resolve "./utils.pe" relative to current file
   b. Check module cache -- if already loaded, reuse
   c. Read file, lex, parse, check, compile -> ObjFunction
   d. Execute module function to populate globals
   e. Extract requested names from module globals
   f. Bind them as locals/globals in importing scope
```

### Pattern 3: Standard Library Module Resolution

**What:** Standard library modules (bare names like "math") resolve to built-in native function tables rather than files on disk.

**When to use:** For `retrieve abs from "math"`.

**Example:**
```c
// In stdlib.h
typedef struct {
    const char* name;
    NativeFn function;
    int arity;
} NativeEntry;

typedef struct {
    const char* module_name;
    NativeEntry* entries;
    int entry_count;
} NativeModule;

// Lookup: is it a stdlib module or a file path?
bool is_stdlib_module(const char* name) {
    return strcmp(name, "math") == 0 ||
           strcmp(name, "str") == 0 ||
           strcmp(name, "io") == 0;
}
```

### Pattern 4: Shared Diagnostic Formatter

**What:** Extract the duplicated error formatting code from parser.c and checker.c into a shared diagnostic module. Add ANSI color support and dog-themed prefixes.

**When to use:** All error reporting (parse errors, type errors, runtime errors).

**Example:**
```c
// diagnostic.h
typedef enum {
    DIAG_ERROR,
    DIAG_WARNING,
    DIAG_NOTE,
} DiagLevel;

typedef struct {
    DiagLevel level;
    const char* message;
    const char* suggestion;  // NULL if none (e.g., "Did you mean `fetch`?")
    int line;
    int column;
    int length;              // Length of underline (1 = caret only)
} Diagnostic;

// Format a diagnostic into a buffer with optional ANSI colors
int format_diagnostic(const Diagnostic* diag, const char* source,
                      const char* file_path, char* buf, int buf_size,
                      bool use_color);

// Auto-detect: is stderr a terminal?
bool diagnostic_supports_color(void);
```

### Pattern 5: REPL Loop Architecture

**What:** The REPL wraps the existing compilation pipeline in a loop. Each input line/block is compiled and executed in a persistent VM context. Expression results are printed with `=> ` prefix.

**When to use:** `pepper` with no arguments.

**Example:**
```c
void run_repl(void) {
    VM vm;
    vm_init(&vm);
    // Register stdlib as globals
    register_stdlib_globals(&vm);

    char* line;
    while ((line = linenoise("🐕 pepper> ")) != NULL) {
        if (is_incomplete(line)) {
            // Accumulate multi-line input with "...> " continuation
            line = read_continuation(line);
        }
        linenoiseHistoryAdd(line);
        // Compile and execute in the persistent VM
        repl_execute(&vm, line);
        free(line);
    }
    vm_free(&vm);
}
```

### Anti-Patterns to Avoid
- **Global mutable state for modules:** Do NOT use static/global module cache. Store module cache in the VM struct so multiple VMs (tests) are independent.
- **Compiling stdlib to bytecode:** Standard library functions should be ObjNative (C functions), NOT compiled Pepper code. Avoids bootstrap complexity.
- **Separate error formatter per pipeline stage:** Do NOT keep three separate format_*_error functions. Extract shared diagnostic module.
- **Blocking REPL without line editing:** Do NOT use raw fgets() for the REPL. Use a line editing library for history and completion.

## Standard Stack

### Core
| Library | Version | Purpose | Why Standard |
|---------|---------|---------|--------------|
| linenoise | Latest (antirez/linenoise) | REPL line editing, history, tab completion | BSD licensed, ~1100 LOC pure C, actively maintained, used by Redis/MongoDB, supports UTF-8, tab completion callbacks, history |
| C math.h | C17 standard | Math module implementation (sin, cos, sqrt, pow, etc.) | Already available, no external dependency |
| C stdio.h | C17 standard | IO module implementation (fopen, fread, fwrite, etc.) | Already available, no external dependency |

### Supporting
| Library | Version | Purpose | When to Use |
|---------|---------|---------|-------------|
| Crossline | Latest | Alternative REPL line editor | If linenoise Windows support proves inadequate -- Crossline is MIT, ~1200 LOC, explicitly supports Windows/Linux/macOS, but lacks UTF-8 |

### Alternatives Considered
| Instead of | Could Use | Tradeoff |
|------------|-----------|----------|
| linenoise | GNU Readline | GPL license (viral), much larger (~30k LOC), requires -lreadline linking |
| linenoise | linenoise-ng | Archived since 2020, requires C++ compiler, not actively maintained |
| linenoise | Crossline | MIT, cross-platform, but no UTF-8 support -- dog emoji prompt would not render |
| Custom module cache | No cache (recompile each import) | Simpler but slow; circular detection still needed regardless |

**Installation:** No package manager needed. Linenoise is vendored directly (copy linenoise.c + linenoise.h into src/repl/ or a vendor/ directory).

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| Terminal line editing | Custom terminal input with raw mode | linenoise library | History, key bindings, completion callbacks, UTF-8 -- hundreds of terminal edge cases |
| Math functions (sin, cos, sqrt, pow) | Custom implementations | C standard library math.h | IEEE 754 compliance, hardware-accelerated, decades of edge-case handling |
| Random number generation | Custom PRNG | C standard library rand()/srand() or platform-specific | Sufficient for v1; production randomness is hard to get right |
| ANSI escape codes | Inline escape strings everywhere | Shared diagnostic module with color on/off switch | One place to disable colors, consistent formatting, testable |
| File path resolution | String manipulation | Platform path APIs or careful dirname + strcat | Cross-platform path separators, relative path edge cases |

**Key insight:** The standard library functions themselves are thin wrappers around C standard library calls. The real complexity is in the infrastructure (ObjNative, module resolution, error reporting) not the individual functions.

## Common Pitfalls

### Pitfall 1: Circular Import Detection
**What goes wrong:** Module A imports B, B imports A. Without detection, this causes infinite recursion or stack overflow at compile time.
**Why it happens:** File-based module systems naturally allow cycles.
**How to avoid:** Maintain an "in-progress" set of file paths during module loading. Before starting to load a module, check if its resolved path is already in the set. If so, emit a clear error showing the dependency chain.
**Warning signs:** Stack overflow during compilation, infinite loops in module loading.

### Pitfall 2: Module Path Resolution Across Platforms
**What goes wrong:** Relative paths like `"./utils.pe"` resolve differently on Windows (backslash separators) vs Unix (forward slash).
**Why it happens:** The importing file's directory must be extracted to resolve relative paths, and path separator conventions differ.
**How to avoid:** Normalize all paths to forward slashes internally. Use the importing file's resolved absolute path as the base for relative resolution. Store resolved absolute paths in the module cache as keys.
**Warning signs:** Tests pass on one OS but fail on another.

### Pitfall 3: REPL State Persistence
**What goes wrong:** Variables defined in one REPL input are not available in the next, or the VM is re-created each iteration.
**Why it happens:** Each REPL line goes through a fresh compilation pipeline, which does not share state with prior lines.
**How to avoid:** Keep one persistent VM instance across REPL iterations. Compile each line as a new function but execute it in the same VM with the same globals table. The globals table persists variables across inputs.
**Warning signs:** "Undefined variable" errors for previously defined variables in REPL.

### Pitfall 4: Expression vs Statement Detection in REPL
**What goes wrong:** Typing `3 + 4` in the REPL prints nothing because it compiles as an expression statement (result is POP'd).
**Why it happens:** The standard compilation path treats expression statements as side-effect-only and discards the result.
**How to avoid:** In REPL mode, detect when the input is a single expression (not a statement like let/mut/fn). If so, compile it to print the result with `=> ` prefix instead of POP'ing it. Alternatively, if the top-level statement is an expression statement, replace OP_POP with OP_BARK (or a new OP_REPL_PRINT).
**Warning signs:** Expressions in REPL produce no output.

### Pitfall 5: Native Function Error Reporting
**What goes wrong:** Native functions (C code) crash or return error values without meaningful error messages because they lack the VM's error context (source line, file path).
**Why it happens:** NativeFn takes only (arg_count, args) -- no VM pointer for calling runtime_error().
**How to avoid:** Either (a) pass a VM pointer to native functions so they can call runtime_error(), or (b) have native functions return a sentinel error value (e.g., a special ERROR Value) and let the VM dispatch handle the error message. Option (a) is simpler and what most clox-derived VMs do.
**Warning signs:** Segfaults or unhelpful error messages from stdlib calls.

### Pitfall 6: bark() Special-Case vs Native Function
**What goes wrong:** bark() is currently compiled as OP_BARK with special-case detection in the compiler. Adding input() and stdlib functions the same way creates an explosion of special cases.
**Why it happens:** Phase 4 needed only bark(), so special-casing was sufficient.
**How to avoid:** Introduce ObjNative, then convert bark() to use it (or keep bark() as a special opcode for performance since it is the most common built-in). Register input() and all stdlib functions as ObjNative in the VM globals. The checker also needs updating to recognize native function signatures.
**Warning signs:** Each new built-in requires changes in 3+ files.

### Pitfall 7: isatty() Portability
**What goes wrong:** `isatty()` and `fileno()` are POSIX functions. MSVC names them `_isatty()` and `_fileno()` and they live in `<io.h>` instead of `<unistd.h>`.
**Why it happens:** MSVC does not fully implement POSIX.
**How to avoid:** Use preprocessor conditionals:
```c
#ifdef _WIN32
#include <io.h>
#define isatty _isatty
#define fileno _fileno
#else
#include <unistd.h>
#endif
```
**Warning signs:** Compile errors on Windows CI.

### Pitfall 8: Multi-line REPL Input Detection
**What goes wrong:** User types `fn add(a: int, b: int): int:` and presses Enter. The REPL tries to compile an incomplete function definition and errors.
**Why it happens:** The lexer/parser sees a complete line but the expression/statement is syntactically incomplete.
**How to avoid:** After lexing the input, check for: (a) unclosed brackets/parens/braces, (b) trailing colon (block start), (c) INDENT without matching DEDENT. If incomplete, show the continuation prompt `...> ` and accumulate more input.
**Warning signs:** Parse errors for code that would work in a file.

## Code Examples

### Native Function Registration

```c
// stdlib.h
typedef Value (*NativeFn)(VM* vm, int arg_count, Value* args);

typedef struct {
    Obj obj;
    NativeFn function;
    int arity;
    const char* name;
} ObjNative;

// Create and register a native function
ObjNative* new_native(NativeFn function, int arity, const char* name);

// stdlib.c - register input() and other globals
void register_builtin_natives(VM* vm) {
    // input(prompt) -> str
    define_native(vm, "input", native_input, 1);
}

// Native input implementation
static Value native_input(VM* vm, int arg_count, Value* args) {
    (void)arg_count;
    // Print prompt
    ObjString* prompt = AS_STRING(args[0]);
    printf("%s", prompt->chars);
    fflush(stdout);

    // Read line
    char buffer[4096];
    if (fgets(buffer, sizeof(buffer), stdin) == NULL) {
        return OBJ_VAL(copy_string("", 0));
    }
    // Strip trailing newline
    int len = (int)strlen(buffer);
    if (len > 0 && buffer[len - 1] == '\n') len--;
    if (len > 0 && buffer[len - 1] == '\r') len--;

    return OBJ_VAL(copy_string(buffer, len));
}
```

### Module Loading

```c
// In vm.h - module cache in VM struct
typedef struct {
    Table loaded_modules;    // resolved_path -> Module*
    DynArray loading_stack;  // Stack of paths being loaded (circular detection)
} ModuleCache;

// In VM struct
ModuleCache modules;

// module_load.c
InterpretResult load_module(VM* vm, const char* importer_path,
                            const char* module_path,
                            const char** names, int name_count) {
    // 1. Resolve path relative to importer
    char resolved[PATH_MAX];
    resolve_module_path(importer_path, module_path, resolved);

    // 2. Check if stdlib module
    if (is_stdlib_module(module_path)) {
        return load_stdlib_module(vm, module_path, names, name_count);
    }

    // 3. Check cache
    void* cached = table_get(&vm->modules.loaded_modules,
                             resolved, strlen(resolved));
    if (cached != NULL) {
        return extract_names(vm, (Module*)cached, names, name_count);
    }

    // 4. Check circular import
    for (int i = 0; i < vm->modules.loading_stack.count; i++) {
        // Compare with in-progress paths
        // If match: error "Circular import detected: A -> B -> A"
    }

    // 5. Read, parse, check, compile, execute
    char* source = read_file(resolved);
    // ... full pipeline ...
    // 6. Cache and extract names
}
```

### ANSI Color Diagnostic Output

```c
// diagnostic.c
#ifdef _WIN32
#include <io.h>
#define isatty _isatty
#define fileno _fileno
#else
#include <unistd.h>
#endif

static bool use_color = false;

void diagnostic_init(void) {
    // Check if stderr is a terminal
    use_color = isatty(fileno(stderr)) != 0;

    // Respect NO_COLOR convention
    if (getenv("NO_COLOR") != NULL) {
        use_color = false;
    }
}

// ANSI escape codes
#define RED     "\033[31m"
#define CYAN    "\033[36m"
#define YELLOW  "\033[33m"
#define BOLD    "\033[1m"
#define RESET   "\033[0m"

// Dog-themed error prefixes (rotate for variety)
static const char* error_prefixes[] = {
    "Ruh-roh!",
    "Bad fetch!",
    "No biscuit!",
    "Pawse right there!",
    "Yelp!",
};
#define NUM_PREFIXES 5

// Format: colored, Rust-style with dog prefix
// error: Ruh-roh! Expected int but got str
//  --> examples/demo.poodle:7:5
//   |
// 7 | let x = "hello" + 3
//   |         ^^^^^^^
//   = help: Try using to_int() to convert the string
```

### REPL Expression Result Display

```c
// repl.c
static void repl_execute(VM* vm, const char* input) {
    Arena arena = arena_create(64 * 1024);
    ParseResult pr = parse(input, &arena);
    if (pr.had_error) { /* show errors */ arena_destroy(&arena); return; }

    CheckResult cr = check(pr.program, input, &arena);
    if (cr.had_error) { /* show errors */ arena_destroy(&arena); return; }

    // Detect if input is a single expression (for REPL display)
    bool is_expr = (pr.program->program.stmt_count == 1 &&
                    pr.program->program.stmts[0]->type == NODE_EXPRESSION_STMT);

    CompileResult comp = compile_repl(pr.program, input, is_expr);
    arena_destroy(&arena);
    if (comp.had_error) return;

    InterpretResult result = vm_interpret(vm, comp.function, input, "<repl>");

    // If expression, the result is on the stack -- print it
    if (is_expr && result == INTERPRET_OK) {
        printf("=> ");
        value_print(peek(vm, 0), stdout);
        printf("\n");
    }
}
```

### Retrieve Statement Parsing

```c
// parser.c
// Syntax: retrieve name1, name2 from "module_path"
static ASTNode* parse_retrieve(Parser* p) {
    int line = p->previous.line;
    int col = p->previous.column;

    // Parse name list
    DynArray names; // collect Token names
    array_init(&names, sizeof(Token));
    do {
        consume(p, TOKEN_IDENTIFIER, "Expected import name");
        Token name = p->previous;
        ARRAY_PUSH(names, Token, name);
    } while (match(p, TOKEN_COMMA));

    // Expect 'from' keyword
    consume(p, TOKEN_FROM, "Expected 'from' after import names");

    // Expect string literal for module path
    consume(p, TOKEN_STRING, "Expected module path string");
    Token path = p->previous;

    // Create NODE_RETRIEVE
    ASTNode* node = make_node(p, NODE_RETRIEVE, line, col);
    // ... populate with names and path
    return node;
}
```

## State of the Art

| Old Approach | Current Approach | When Changed | Impact |
|--------------|------------------|--------------|--------|
| bark() as special-cased opcode | ObjNative for all built-ins (clox pattern) | Phase 7 | Extensible native function system |
| Separate format_parse_error/format_type_error | Shared diagnostic module | Phase 7 | Consistent error formatting, DRY |
| `pepper run <file>` only | `pepper` (REPL) or `pepper <file>` | Phase 7 | Direct file execution without `run` subcommand |
| No module system | `retrieve X from "Y"` imports | Phase 7 | Code reuse across files |

**Deprecated/outdated:**
- linenoise-ng: Archived since October 2020, requires C++11 -- use original linenoise instead
- GNU Readline: GPL license incompatible with MIT/BSD projects without careful isolation

## Open Questions

1. **linenoise Windows support**
   - What we know: Original linenoise uses POSIX termios.h and unistd.h. Windows 10+ has VT100 support but linenoise may not compile cleanly on MSVC.
   - What's unclear: Whether recent linenoise commits have added Windows support, or if a fork/shim is needed.
   - Recommendation: Try compiling linenoise on Windows CI first. If it fails, use Crossline as fallback (sacrificing UTF-8 emoji prompt) or add a thin platform abstraction. The REPL is the last feature to implement, so this can be resolved late.

2. **REPL variable persistence across inputs**
   - What we know: Each REPL input needs to go through parse->check->compile. The VM globals table persists. But the checker maintains its own symbol table.
   - What's unclear: Whether the checker can be made incremental (accumulating symbols across inputs) or if a simpler approach (re-check all previous definitions) is feasible.
   - Recommendation: Keep the checker stateless per input but maintain a REPL-specific "known globals" registry that the checker consults. Store global variable types from previous REPL inputs.

3. **Module execution timing**
   - What we know: File modules need to be compiled and executed to populate their globals. Standard library modules are pre-registered native functions.
   - What's unclear: Whether module code should execute at compile time (during the compiler pass) or at runtime (via a new opcode like OP_IMPORT).
   - Recommendation: Execute at runtime via OP_IMPORT opcode. This keeps the compiler pure (no side effects) and matches how most bytecode VMs handle imports. The OP_IMPORT opcode triggers module loading in the VM, which handles caching and circular detection.

4. **File extension: .poodle vs .pe**
   - What we know: Current code uses .poodle extension. CONTEXT.md mentions `"./utils.pe"` for imports.
   - What's unclear: Whether the extension is being changed to .pe for Phase 7.
   - Recommendation: The CONTEXT.md uses `.pe` in examples. Keep `.poodle` as primary, accept both `.poodle` and `.pe` extensions. Or ask user for clarification.

## Sources

### Primary (HIGH confidence)
- Codebase analysis: src/vm/vm.c, src/compiler/compiler.c, src/checker/checker.c, src/vm/object.h, src/main.c -- direct inspection of current architecture
- [Crafting Interpreters - Calls and Functions](https://craftinginterpreters.com/calls-and-functions.html) -- ObjNative pattern, native function dispatch
- C17 standard library: math.h, stdio.h, string.h -- standard library function implementations

### Secondary (MEDIUM confidence)
- [antirez/linenoise](https://github.com/antirez/linenoise) -- BSD, ~1100 LOC, history, tab completion, UTF-8
- [jcwangxp/Crossline](https://github.com/jcwangxp/Crossline) -- MIT, ~1200 LOC, cross-platform (explicit Windows), no UTF-8
- [linenoise-ng](https://github.com/arangodb/linenoise-ng) -- Archived Oct 2020, requires C++, NOT recommended
- [ANSI color detection](https://linuxvox.com/blog/using-c-c-how-do-you-print-to-stdout-in-color-but-only-if-the-terminal-supports-it/) -- isatty() + NO_COLOR convention
- [Microsoft _isatty documentation](https://learn.microsoft.com/en-us/cpp/c-runtime-library/reference/isatty?view=msvc-170) -- Windows portability for terminal detection

### Tertiary (LOW confidence)
- linenoise Windows compatibility: unclear from docs alone whether it compiles cleanly on MSVC without modifications -- needs validation

## Metadata

**Confidence breakdown:**
- Native function infrastructure: HIGH -- well-documented clox pattern, codebase already follows this architecture
- Module system: HIGH -- straightforward file-import pattern, all pipeline stages understood from codebase analysis
- Standard library: HIGH -- thin wrappers around C stdlib, architecture pattern is clear
- REPL: MEDIUM -- line editing library choice uncertain for Windows, state persistence needs design work
- Error polish: HIGH -- existing error formatters understood, ANSI color detection well-documented

**Research date:** 2026-02-25
**Valid until:** 2026-03-25 (30 days -- stable domain, no fast-moving dependencies)
