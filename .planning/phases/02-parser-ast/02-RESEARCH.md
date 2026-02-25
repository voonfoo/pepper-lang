# Phase 2: Parser & AST - Research

**Researched:** 2026-02-25
**Domain:** Recursive descent parser with Pratt expression parsing, AST construction in C
**Confidence:** HIGH

## Summary

Phase 2 builds a recursive descent parser that consumes the Phase 1 lexer's token stream and produces a complete AST for all Pepper syntax constructs. The parser combines two proven techniques: traditional recursive descent for statements (declarations, control flow, blocks) and Pratt parsing (top-down operator precedence) for expressions. Both techniques are well-understood, have direct C implementation precedent in "Crafting Interpreters", and map cleanly onto Pepper's grammar.

The AST uses a tagged union design: a single `ASTNode` struct with a `NodeType` enum and a union of per-kind data structs. Child lists (parameters, block statements, arguments) are arena-allocated arrays using the existing arena allocator from Phase 1. The parser tracks `current` and `previous` tokens, advancing through the lexer's stream. INDENT/DEDENT tokens from the lexer naturally map to block start/end delimiters -- the parser treats them exactly like `{`/`}` would work in a C-like language.

**Primary recommendation:** Implement a Crafting Interpreters-style parser with `current`/`previous` token pair, `advance`/`consume`/`match`/`check` helpers, recursive descent for statements, and a Pratt parser with a `ParseRule` table for expressions. Arena-allocate all AST nodes. Use panic-mode error recovery synchronizing at NEWLINE/DEDENT/statement-starting keywords.

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions
- **AST node design:** Tagged union: single ASTNode struct with a NodeType enum tag and a union of per-kind data
- **Source location:** Full source location (line, column, span) on every AST node
- **Child storage:** Arena-allocated arrays for child nodes (parameters, block statements, argument lists) -- fits existing arena allocator pattern
- **Type annotations:** Parsed into dedicated AST nodes (TypeAnnotation with name and source location) -- parser validates syntax, type checker validates semantics
- **Error recovery:** Panic-mode synchronization: on error, skip tokens until a sync point (NEWLINE at top indent level, DEDENT, or statement-starting keyword like fn/let/sniff)
- **Error cap:** Cap at ~10 errors before giving up -- print "too many errors" message
- **Error format:** Rust-style diagnostic format matching the lexer's existing error output (source line + caret indicator)
- **Error personality:** Technical error messages for now -- dog-themed personality deferred to Phase 7 DX polish
- **Syntax coverage:** Full AST nodes for ALL Pepper constructs: variables, expressions, functions, control flow, breed, closures -- no stubs or placeholders
- **bark():** Parsed as a regular function call expression (TOKEN_BARK is a keyword but syntactically it's just a call)
- **Block scoping:** Trust the lexer's INDENT/DEDENT tokens for block scoping -- no redundant indentation validation in parser
- **F-strings:** F-string interpolations fully parsed as embedded expressions in the AST now (not deferred to Phase 6)
- **Expression parsing:** Pratt parsing (top-down operator precedence) for expression parsing
- **Range operator:** `..` parsed as a binary expression at any position (low precedence)
- **Postfix chaining:** Left-to-right postfix chaining for calls `()`, indexing `[]`, and member access `.`
- **Precedence order:** Python-like (highest to lowest): unary (not, -) > multiplicative (*, /, %) > additive (+, -) > range (..) > comparison (<, >, <=, >=) > equality (==, !=) > and > or

### Claude's Discretion
- Specific NodeType enum values and union member naming
- Internal parser helper function organization
- Synchronization point selection details within panic-mode recovery
- AST pretty-printer/debug output format

### Deferred Ideas (OUT OF SCOPE)
None -- discussion stayed within phase scope
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|-----------------|
| COMP-02 | Parser produces AST from indentation-based syntax with INDENT/DEDENT tokens | Recursive descent + Pratt parser consuming lexer token stream; INDENT/DEDENT treated as block delimiters; tagged union AST with arena allocation; panic-mode error recovery with ~10 error cap |
</phase_requirements>

## Standard Stack

### Core
| Component | Version | Purpose | Why Standard |
|-----------|---------|---------|--------------|
| Recursive descent parser | N/A (hand-written) | Statement and declaration parsing | Standard technique for LL(1) grammars; each grammar rule maps to one C function |
| Pratt parser (TDOP) | N/A (hand-written) | Expression parsing with precedence | Crafting Interpreters pattern; single table drives all expression parsing; handles unary/binary/postfix elegantly |
| Arena allocator | Existing (Phase 1) | AST node allocation | All AST nodes share compilation lifetime; arena_new macro for typed allocation already available |
| DynArray | Existing (Phase 1) | Child node lists, error collection | ARRAY_PUSH/ARRAY_GET macros for type-safe dynamic arrays already available |
| Unity test framework | v2.6.1 (Phase 1) | Parser test suite | Already configured with pepper_add_test CMake helper |

### Supporting
| Component | Version | Purpose | When to Use |
|-----------|---------|---------|-------------|
| StringBuffer | Existing (Phase 1) | Building error message strings | When formatting parser error diagnostics |
| token_type_name() | Existing (Phase 1) | Human-readable token names in error messages | "expected expression, got 'sniff'" style errors |
| format_lex_error() | Existing (Phase 1) | Reference implementation for Rust-style diagnostics | Parser error formatter should match this style |

### Alternatives Considered
| Instead of | Could Use | Tradeoff |
|------------|-----------|----------|
| Hand-written parser | Parser generator (yacc/bison) | Hand-written gives full control over error messages, recovery, and AST shape -- critical for a language with dog-themed errors |
| Tagged union AST | Class hierarchy / void* tree | Tagged union is idiomatic C, enables exhaustive switch-case pattern matching, zero runtime dispatch overhead |
| Arena allocation | malloc per node | Arena gives batch deallocation, better cache locality, simpler lifetime management -- all nodes freed together after compilation |
| Pratt parser for expressions | Pure recursive descent | Pratt avoids one-function-per-precedence-level bloat (Pepper has 8 precedence levels); adding operators requires only a table entry, not a new function |

## Architecture Patterns

### Recommended Project Structure
```
src/
├── common/           # Existing infrastructure (arena, array, table, strings, memory)
├── lexer/            # Existing lexer (token.h, token.c, lexer.h, lexer.c)
└── parser/           # NEW: Parser and AST
    ├── ast.h         # NodeType enum, ASTNode tagged union, TypeAnnotation, all node data structs
    ├── ast.c         # AST utility functions (creation helpers, debug printer)
    ├── parser.h      # Parser struct, public API (parse function)
    └── parser.c      # Recursive descent + Pratt parser implementation
```

### Pattern 1: Parser Struct with Token Pair
**What:** The parser maintains `current` (lookahead) and `previous` (just consumed) tokens, plus a pointer to the lexer, arena, and error state.
**When to use:** Always -- this is the core parser state.
**Example:**
```c
// Source: Crafting Interpreters pattern adapted for Pepper
typedef struct {
    Lexer* lexer;
    Token current;
    Token previous;
    Arena* arena;          // All AST nodes allocated here
    DynArray errors;       // DynArray of ParseError
    int error_count;
    bool had_error;
    bool panic_mode;       // In panic-mode recovery?
} Parser;
```

### Pattern 2: advance / consume / match / check Helpers
**What:** Four helper functions that abstract token stream navigation.
**When to use:** Every parsing function uses these.
**Example:**
```c
// Source: Crafting Interpreters chapter 17 adapted
static void advance(Parser* p) {
    p->previous = p->current;
    // Skip error tokens, reporting each one
    for (;;) {
        p->current = next_token(p->lexer);
        if (p->current.type != TOKEN_ERROR) break;
        error_at_current(p, p->current.start);
    }
}

static void consume(Parser* p, TokenType type, const char* message) {
    if (p->current.type == type) {
        advance(p);
        return;
    }
    error_at_current(p, message);
}

static bool check(Parser* p, TokenType type) {
    return p->current.type == type;
}

static bool match(Parser* p, TokenType type) {
    if (!check(p, type)) return false;
    advance(p);
    return true;
}
```

### Pattern 3: Pratt Parse Rule Table
**What:** A static array indexed by TokenType mapping each token to its prefix handler, infix handler, and precedence level.
**When to use:** All expression parsing.
**Example:**
```c
// Source: Crafting Interpreters "compiling expressions" chapter adapted for Pepper
typedef ASTNode* (*PrefixFn)(Parser* p);
typedef ASTNode* (*InfixFn)(Parser* p, ASTNode* left);

typedef struct {
    PrefixFn prefix;
    InfixFn  infix;
    Precedence precedence;
} ParseRule;

typedef enum {
    PREC_NONE,
    PREC_OR,          // or
    PREC_AND,         // and
    PREC_EQUALITY,    // == !=
    PREC_COMPARISON,  // < > <= >=
    PREC_RANGE,       // ..
    PREC_TERM,        // + -
    PREC_FACTOR,      // * / %
    PREC_UNARY,       // not -
    PREC_CALL,        // () [] .
    PREC_PRIMARY
} Precedence;

// Table indexed by TokenType
static ParseRule rules[TOKEN_COUNT] = {
    [TOKEN_INT_LITERAL]  = { literal,   NULL,    PREC_NONE },
    [TOKEN_FLOAT_LITERAL]= { literal,   NULL,    PREC_NONE },
    [TOKEN_STRING]       = { literal,   NULL,    PREC_NONE },
    [TOKEN_IDENTIFIER]   = { variable,  NULL,    PREC_NONE },
    [TOKEN_PLUS]         = { NULL,      binary,  PREC_TERM },
    [TOKEN_MINUS]        = { unary,     binary,  PREC_TERM },
    [TOKEN_STAR]         = { NULL,      binary,  PREC_FACTOR },
    [TOKEN_SLASH]        = { NULL,      binary,  PREC_FACTOR },
    [TOKEN_PERCENT]      = { NULL,      binary,  PREC_FACTOR },
    [TOKEN_DOT_DOT]      = { NULL,      binary,  PREC_RANGE },
    [TOKEN_EQUAL_EQUAL]  = { NULL,      binary,  PREC_EQUALITY },
    [TOKEN_BANG_EQUAL]   = { NULL,      binary,  PREC_EQUALITY },
    [TOKEN_LESS]         = { NULL,      binary,  PREC_COMPARISON },
    [TOKEN_GREATER]      = { NULL,      binary,  PREC_COMPARISON },
    [TOKEN_LESS_EQUAL]   = { NULL,      binary,  PREC_COMPARISON },
    [TOKEN_GREATER_EQUAL]= { NULL,      binary,  PREC_COMPARISON },
    [TOKEN_AND]          = { NULL,      binary,  PREC_AND },
    [TOKEN_OR]           = { NULL,      binary,  PREC_OR },
    [TOKEN_NOT]          = { unary,     NULL,    PREC_NONE },
    [TOKEN_LEFT_PAREN]   = { grouping,  call,    PREC_CALL },
    [TOKEN_LEFT_BRACKET] = { array_lit, index_expr, PREC_CALL },
    [TOKEN_DOT]          = { NULL,      member,  PREC_CALL },
    [TOKEN_GOOD]         = { literal,   NULL,    PREC_NONE },
    [TOKEN_BAD]          = { literal,   NULL,    PREC_NONE },
    [TOKEN_FSTRING]      = { fstring,   NULL,    PREC_NONE },
    // ... remaining entries default to { NULL, NULL, PREC_NONE }
};
```

### Pattern 4: Tagged Union AST Node
**What:** Single struct with enum tag + union of per-kind data, arena-allocated.
**When to use:** All AST nodes use this representation.
**Example:**
```c
typedef enum {
    // Expressions
    NODE_LITERAL,          // int, float, string, bool literals
    NODE_IDENTIFIER,       // variable reference
    NODE_UNARY,            // -expr, not expr
    NODE_BINARY,           // expr op expr
    NODE_CALL,             // expr(args...)
    NODE_INDEX,            // expr[index]
    NODE_MEMBER,           // expr.field
    NODE_GROUPING,         // (expr)
    NODE_RANGE,            // expr..expr
    NODE_FSTRING,          // f"text {expr} text"
    NODE_ARRAY_LITERAL,    // [expr, expr, ...]

    // Statements
    NODE_EXPRESSION_STMT,  // expr at statement level
    NODE_LET_DECL,         // let x: type = expr
    NODE_MUT_DECL,         // mut x: type = expr
    NODE_ASSIGN,           // x = expr
    NODE_BLOCK,            // INDENT stmts DEDENT

    // Control flow
    NODE_IF,               // sniff/esniff/else
    NODE_LOOP_RANGE,       // loop i in expr..expr:
    NODE_LOOP_WHILE,       // loop while cond:
    NODE_BREAK,            // sit
    NODE_CONTINUE,         // stay
    NODE_RETURN,           // fetch expr

    // Definitions
    NODE_FN_DEF,           // fn name(params): return_type: body
    NODE_BREED_DEF,        // breed Name: body
    NODE_PARAM,            // name: type (in function params)

    // Types
    NODE_TYPE_ANNOTATION,  // type name with source location

    // Top-level
    NODE_PROGRAM,          // root: list of top-level statements
} NodeType;

typedef struct ASTNode ASTNode;

struct ASTNode {
    NodeType type;
    int line;
    int column;
    union {
        struct { Token value; } literal;
        struct { Token name; } identifier;
        struct { TokenType op; ASTNode* operand; } unary;
        struct { TokenType op; ASTNode* left; ASTNode* right; } binary;
        struct { ASTNode* callee; ASTNode** args; int arg_count; } call;
        struct { ASTNode* object; ASTNode* index; } index_expr;
        struct { ASTNode* object; Token name; } member;
        struct { ASTNode* expr; } grouping;
        struct { ASTNode* left; ASTNode* right; } range;
        struct {
            Token name; ASTNode* type_ann;
            ASTNode* initializer; bool is_mutable;
        } var_decl;
        struct { ASTNode* target; ASTNode* value; } assign;
        struct { ASTNode** stmts; int stmt_count; } block;
        struct {
            ASTNode* condition; ASTNode* then_block;
            ASTNode** esniff_conditions; ASTNode** esniff_blocks;
            int esniff_count; ASTNode* else_block;
        } if_stmt;
        struct { Token var; ASTNode* start; ASTNode* end; ASTNode* body; } loop_range;
        struct { ASTNode* condition; ASTNode* body; } loop_while;
        struct { ASTNode* value; } return_stmt;
        struct {
            Token name; ASTNode** params; int param_count;
            ASTNode* return_type; ASTNode* body;
        } fn_def;
        struct { Token name; ASTNode** members; int member_count; } breed_def;
        struct { Token name; ASTNode* type_ann; } param;
        struct { Token name; } type_ann;
        struct { ASTNode** stmts; int stmt_count; } program;
        struct { ASTNode* expr; } expr_stmt;
        struct { ASTNode** parts; int part_count; } fstring;
    };
};
```

### Pattern 5: Panic-Mode Error Recovery
**What:** On parse error, set `panic_mode` flag and skip tokens until reaching a synchronization point.
**When to use:** After any parse error.
**Example:**
```c
static void synchronize(Parser* p) {
    p->panic_mode = false;

    while (p->current.type != TOKEN_EOF) {
        // Synchronize at statement boundaries
        if (p->previous.type == TOKEN_NEWLINE) return;
        if (p->previous.type == TOKEN_DEDENT) return;

        // Statement-starting keywords are sync points
        switch (p->current.type) {
            case TOKEN_FN:
            case TOKEN_LET:
            case TOKEN_MUT:
            case TOKEN_SNIFF:
            case TOKEN_LOOP:
            case TOKEN_FETCH:
            case TOKEN_BARK:
            case TOKEN_BREED:
            case TOKEN_SIT:
            case TOKEN_STAY:
                return;
            default:
                advance(p);
        }
    }
}
```

### Pattern 6: Block Parsing with INDENT/DEDENT
**What:** A block is delimited by INDENT (start) and DEDENT (end) tokens from the lexer. Statements within a block are separated by NEWLINE tokens.
**When to use:** Function bodies, if/else branches, loop bodies, breed bodies.
**Example:**
```c
// Parse a block: consume INDENT, parse statements, consume DEDENT
static ASTNode* parse_block(Parser* p) {
    consume(p, TOKEN_INDENT, "expected indented block");

    DynArray stmts;
    ARRAY_INIT(stmts, ASTNode*);

    while (!check(p, TOKEN_DEDENT) && !check(p, TOKEN_EOF)) {
        ASTNode* stmt = parse_declaration(p);
        if (stmt != NULL) {
            ARRAY_PUSH(stmts, ASTNode*, stmt);
        }
        if (p->panic_mode) synchronize(p);
    }

    consume(p, TOKEN_DEDENT, "expected end of indented block");

    // Copy to arena
    int count = stmts.count;
    ASTNode** arena_stmts = arena_new(p->arena, ASTNode*, count);
    for (int i = 0; i < count; i++) {
        arena_stmts[i] = ARRAY_GET(stmts, ASTNode*, i);
    }
    ARRAY_FREE(stmts);

    ASTNode* node = arena_new(p->arena, ASTNode, 1);
    node->type = NODE_BLOCK;
    node->line = p->previous.line;
    node->column = p->previous.column;
    node->block.stmts = arena_stmts;
    node->block.stmt_count = count;
    return node;
}
```

### Anti-Patterns to Avoid
- **Parsing indentation manually in the parser:** The lexer already emits INDENT/DEDENT -- the parser MUST NOT count spaces or track indentation levels. Trust the token stream.
- **Separate function per precedence level:** With 8 precedence levels, this creates 8 nearly-identical functions. Pratt parsing collapses this into one `parse_expression(Precedence min_prec)` function.
- **Heap-allocating each node individually:** Use the arena allocator. Individual malloc/free per node creates memory management complexity and fragmentation.
- **Returning error codes from parse functions:** Return NULL for failed parses and check `parser->had_error` at the end. The error is already recorded.
- **Storing raw source pointers without length in AST:** Tokens already have `start` + `length`. Store the Token itself when you need the lexeme.

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| Dynamic arrays for child lists | Custom linked list or fixed arrays | Existing DynArray + arena copy | DynArray handles growth; arena copy gives cache-friendly final form |
| Memory management for AST | Manual malloc/free per node | Existing Arena allocator | All nodes share compilation lifetime; one arena_destroy frees everything |
| Token name formatting | snprintf per token type | Existing token_type_name() | O(1) lookup table already built in Phase 1 |
| Error diagnostic formatting | Custom printf-based formatter | Pattern from existing format_lex_error() | Consistent Rust-style error format across lexer and parser |
| String building for errors | strcat chains | Existing StringBuffer | Dynamic growth, no buffer overflow risk |

**Key insight:** Phase 1 built substantial infrastructure (arena, DynArray, StringBuffer, token utilities). The parser should reuse all of these rather than creating parallel systems.

## Common Pitfalls

### Pitfall 1: NEWLINE Consumption Between Statements
**What goes wrong:** Forgetting that NEWLINE tokens separate statements within a block. The parser gets confused about where one statement ends and the next begins.
**Why it happens:** In C-like parsers, semicolons are explicit terminators. In Pepper, NEWLINE serves this role but is implicit in the source.
**How to avoid:** After parsing each statement in a block, consume any NEWLINE tokens. Before checking for DEDENT (end of block), skip NEWLINE tokens.
**Warning signs:** Parser errors on the second statement of any block; "expected expression" after valid statements.

### Pitfall 2: Pratt Parser Right-Associativity Off-By-One
**What goes wrong:** Binary operators parse as right-associative instead of left-associative (or vice versa).
**Why it happens:** The Pratt parser's associativity is controlled by whether the infix handler calls `parse_expression` with the same precedence (right-associative) or one level higher (left-associative).
**How to avoid:** For left-associative operators (all arithmetic, comparison, and logical operators in Pepper), the infix handler must call `parse_expression(current_precedence + 1)`. The `+1` is what makes it left-associative.
**Warning signs:** `1 - 2 - 3` parsing as `1 - (2 - 3)` instead of `(1 - 2) - 3`.

### Pitfall 3: Error Recovery Entering Infinite Loop
**What goes wrong:** The synchronize function skips tokens but never actually finds a sync point, or finds one but the parser immediately errors again on the same token.
**Why it happens:** Synchronize does not consume the sync token, so the next parse attempt starts at the sync token itself and re-enters error recovery.
**How to avoid:** After synchronize returns, the parser should be positioned at a token that can validly START a new statement. The outer loop should check `p->panic_mode` and call synchronize before each statement parse attempt.
**Warning signs:** Parser hangs; error count immediately hits the ~10 cap on small inputs; same error reported multiple times.

### Pitfall 4: Colon Ambiguity in Pepper Syntax
**What goes wrong:** The `:` token appears in multiple contexts: type annotations (`x: int`), block-starting constructs (`sniff cond:`), and function definitions (`fn foo(x: int): int:`). Parsing the wrong meaning.
**Why it happens:** The parser does not have enough context to know which `:` it is encountering.
**How to avoid:** Context-sensitive parsing: when parsing `let`/`mut` declarations, expect `:` followed by a type name; when parsing `sniff`/`loop`/`fn`, expect `:` followed by NEWLINE+INDENT (block start); when parsing `fn` signatures, the `:` after `)` introduces return type, and the `:` at end of line starts the body.
**Warning signs:** Type annotations consumed as block-starts; function return types not parsed.

### Pitfall 5: F-String Interpolation Parsing
**What goes wrong:** The lexer emits a single TOKEN_FSTRING for the entire `f"..."` string. The parser needs to break it apart to find `{expr}` interpolations, but the lexer has already consumed the full token.
**Why it happens:** The lexer treats f-strings as atomic tokens (like regular strings). The parser must re-scan the token content to find interpolation boundaries.
**How to avoid:** In the parser's `fstring` prefix handler, iterate through the token content character by character. When `{` is found, extract the expression text between `{` and `}`, create a temporary lexer to tokenize and parse it as an expression. Build an FString AST node with alternating string literal and expression parts.
**Warning signs:** F-strings with `{expr}` not evaluating expressions; nested braces or escaped braces causing parse failures.

### Pitfall 6: Arena Pointer Lists Must Be Finalized
**What goes wrong:** DynArray is used to collect child nodes during parsing, but the DynArray's data pointer is stored directly in the AST node. When DynArray reallocates, the pointer becomes dangling.
**Why it happens:** DynArray uses realloc internally; the data pointer changes on growth.
**How to avoid:** After collecting items in a DynArray, always copy the final array into the arena using `arena_new`, then `ARRAY_FREE` the DynArray. Never store DynArray.data directly in an AST node.
**Warning signs:** Intermittent crashes when traversing AST; works for small programs, crashes on larger ones.

## Code Examples

Verified patterns from Crafting Interpreters adapted for Pepper's C codebase:

### AST Node Creation Helper
```c
// Allocate and initialize a new AST node from the arena
static ASTNode* make_node(Parser* p, NodeType type) {
    ASTNode* node = arena_new(p->arena, ASTNode, 1);
    node->type = type;
    node->line = p->previous.line;
    node->column = p->previous.column;
    return node;
}
```

### Pratt Expression Parser Core
```c
// Source: Crafting Interpreters parsePrecedence adapted for AST-producing parser
static ASTNode* parse_expression(Parser* p, Precedence min_prec) {
    advance(p);
    PrefixFn prefix_rule = get_rule(p->previous.type)->prefix;
    if (prefix_rule == NULL) {
        error_at(p, &p->previous, "expected expression");
        return NULL;
    }

    ASTNode* left = prefix_rule(p);

    while (min_prec <= get_rule(p->current.type)->precedence) {
        advance(p);
        InfixFn infix_rule = get_rule(p->previous.type)->infix;
        left = infix_rule(p, left);
    }

    return left;
}

// Convenience: parse an expression with lowest precedence
static ASTNode* expression(Parser* p) {
    return parse_expression(p, PREC_OR);
}
```

### Binary Expression Infix Handler
```c
static ASTNode* binary(Parser* p, ASTNode* left) {
    TokenType op = p->previous.type;
    ParseRule* rule = get_rule(op);
    // +1 for left-associativity
    ASTNode* right = parse_expression(p, (Precedence)(rule->precedence + 1));

    ASTNode* node = make_node(p, NODE_BINARY);
    node->binary.op = op;
    node->binary.left = left;
    node->binary.right = right;
    return node;
}
```

### Variable Declaration Parsing
```c
static ASTNode* parse_let_or_mut(Parser* p, bool is_mutable) {
    // 'let' or 'mut' already consumed
    consume(p, TOKEN_IDENTIFIER, "expected variable name");
    Token name = p->previous;

    // Optional type annotation
    ASTNode* type_ann = NULL;
    if (match(p, TOKEN_COLON)) {
        type_ann = parse_type_annotation(p);
    }

    // Initializer
    ASTNode* init = NULL;
    if (match(p, TOKEN_EQUAL)) {
        init = expression(p);
    }

    consume_newline(p); // expect NEWLINE at end of statement

    ASTNode* node = make_node(p, NODE_LET_DECL + (is_mutable ? 1 : 0));
    node->var_decl.name = name;
    node->var_decl.type_ann = type_ann;
    node->var_decl.initializer = init;
    node->var_decl.is_mutable = is_mutable;
    return node;
}
```

### sniff/esniff/else Parsing
```c
static ASTNode* parse_if(Parser* p) {
    // TOKEN_SNIFF already consumed
    ASTNode* condition = expression(p);
    consume(p, TOKEN_COLON, "expected ':' after sniff condition");
    consume_newline(p);
    ASTNode* then_block = parse_block(p);

    // Collect esniff chains
    DynArray esniff_conds, esniff_blocks;
    ARRAY_INIT(esniff_conds, ASTNode*);
    ARRAY_INIT(esniff_blocks, ASTNode*);

    while (match(p, TOKEN_ESNIFF)) {
        ASTNode* econd = expression(p);
        consume(p, TOKEN_COLON, "expected ':' after esniff condition");
        consume_newline(p);
        ASTNode* eblock = parse_block(p);
        ARRAY_PUSH(esniff_conds, ASTNode*, econd);
        ARRAY_PUSH(esniff_blocks, ASTNode*, eblock);
    }

    ASTNode* else_block = NULL;
    if (match(p, TOKEN_ELSE)) {
        consume(p, TOKEN_COLON, "expected ':' after else");
        consume_newline(p);
        else_block = parse_block(p);
    }

    // Finalize into arena
    ASTNode* node = make_node(p, NODE_IF);
    node->if_stmt.condition = condition;
    node->if_stmt.then_block = then_block;
    node->if_stmt.esniff_count = esniff_conds.count;
    // Copy arrays to arena...
    node->if_stmt.else_block = else_block;

    ARRAY_FREE(esniff_conds);
    ARRAY_FREE(esniff_blocks);
    return node;
}
```

### Function Definition Parsing
```c
static ASTNode* parse_fn(Parser* p) {
    // TOKEN_FN already consumed
    consume(p, TOKEN_IDENTIFIER, "expected function name");
    Token name = p->previous;

    consume(p, TOKEN_LEFT_PAREN, "expected '(' after function name");

    // Parse parameter list
    DynArray params;
    ARRAY_INIT(params, ASTNode*);

    if (!check(p, TOKEN_RIGHT_PAREN)) {
        do {
            consume(p, TOKEN_IDENTIFIER, "expected parameter name");
            Token pname = p->previous;
            consume(p, TOKEN_COLON, "expected ':' after parameter name");
            ASTNode* ptype = parse_type_annotation(p);

            ASTNode* param = make_node(p, NODE_PARAM);
            param->param.name = pname;
            param->param.type_ann = ptype;
            ARRAY_PUSH(params, ASTNode*, param);
        } while (match(p, TOKEN_COMMA));
    }

    consume(p, TOKEN_RIGHT_PAREN, "expected ')' after parameters");

    // Optional return type
    ASTNode* ret_type = NULL;
    if (match(p, TOKEN_COLON) && !check(p, TOKEN_NEWLINE) && !check(p, TOKEN_INDENT)) {
        // This colon is for return type, not block start
        ret_type = parse_type_annotation(p);
    }

    // The block-starting colon may already be consumed (if no return type)
    // or needs to be consumed (if return type was parsed)
    if (!match(p, TOKEN_COLON)) {
        // If we already consumed the colon for return type,
        // the block colon should be next
    }
    consume_newline(p);
    ASTNode* body = parse_block(p);

    // Finalize
    ASTNode* node = make_node(p, NODE_FN_DEF);
    node->fn_def.name = name;
    node->fn_def.param_count = params.count;
    node->fn_def.params = arena_new(p->arena, ASTNode*, params.count);
    for (int i = 0; i < params.count; i++) {
        node->fn_def.params[i] = ARRAY_GET(params, ASTNode*, i);
    }
    node->fn_def.return_type = ret_type;
    node->fn_def.body = body;
    ARRAY_FREE(params);
    return node;
}
```

### Error Reporting (Rust-style)
```c
typedef struct {
    const char* message;
    int line;
    int column;
} ParseError;

static void error_at(Parser* p, Token* token, const char* message) {
    if (p->panic_mode) return; // Suppress cascading errors
    p->panic_mode = true;
    p->had_error = true;
    p->error_count++;

    if (p->error_count > 10) {
        // Store "too many errors" and stop
        return;
    }

    ParseError err;
    err.message = message;
    err.line = token->line;
    err.column = token->column;
    ARRAY_PUSH(p->errors, ParseError, err);
}

static void error_at_current(Parser* p, const char* message) {
    error_at(p, &p->current, message);
}
```

## State of the Art

| Old Approach | Current Approach | When Changed | Impact |
|--------------|------------------|--------------|--------|
| Visitor pattern for AST (OOP) | Tagged union + switch-case (C) | Always standard in C | Simpler code, no vtable overhead, exhaustive matching with compiler warnings |
| yacc/bison for parser generation | Hand-written recursive descent + Pratt | Trend since ~2015 (Rust, Go, Swift compilers) | Better error messages, full control over recovery, easier to debug |
| Separate lexer + parser passes (lex all, then parse) | Single-pass (parser calls lexer on demand) | Standard practice | Lower memory for token storage; parser pulls tokens as needed via next_token |
| One function per precedence level | Pratt/precedence climbing table | Popularized by Crafting Interpreters (2021) | Dramatically less code; adding operators is a table entry, not a function |

**Deprecated/outdated:**
- lex.l/yacc.y approach: Still works but produces poor error messages and is hard to customize. Hand-written parsers are the standard for production languages.

## Open Questions

1. **F-string internal re-lexing approach**
   - What we know: The lexer emits TOKEN_FSTRING as a single token. The parser must extract `{expr}` interpolations by re-scanning the token content.
   - What's unclear: Whether to create a sub-Lexer initialized with the expression text between `{` and `}`, or to use a simpler character-by-character scan. Nested braces (`{dict[key]}`) and escaped braces (`{{`) need handling.
   - Recommendation: Use a sub-Lexer approach -- create a temporary Lexer for the expression content, parse it with the normal expression parser, then continue scanning the string. Handle `{{` as literal `{` during the pre-scan phase. This reuses existing infrastructure and handles arbitrary expression complexity.

2. **Function definition colon disambiguation**
   - What we know: `fn foo(x: int): int:` has three colons with different meanings (param type, return type, block start).
   - What's unclear: The exact parsing strategy to distinguish the return type colon from the block-starting colon.
   - Recommendation: After `)`, if the next token is `:`, peek at what follows. If a type keyword (`int`, `float`, `str`, `bool`, or an identifier) follows, parse as return type annotation. The final `:` before NEWLINE is always the block-starting colon. Alternatively: parse `fn name(params)` then require exactly one `:` for block start, and use `->` or similar syntax for return types. However, the CONTEXT.md implies the current syntax uses `:` so parse contextually.

3. **AST debug printer format**
   - What we know: This is in Claude's discretion.
   - What's unclear: Whether to use S-expression style `(binary + (literal 1) (literal 2))`, indented tree format, or JSON.
   - Recommendation: Use S-expression format for compactness and readability during development. It is easy to implement (recursive function), easy to read in test output, and aligns with compiler tooling conventions.

## Sources

### Primary (HIGH confidence)
- [Crafting Interpreters - Compiling Expressions](https://craftinginterpreters.com/compiling-expressions.html) - Pratt parser implementation in C (ParseRule table, precedence enum, parsePrecedence function)
- [Crafting Interpreters - Parsing Expressions](https://craftinginterpreters.com/parsing-expressions.html) - Recursive descent patterns, error recovery, advance/consume/match/check
- [Crafting Interpreters - Representing Code](https://craftinginterpreters.com/representing-code.html) - AST node design, visitor pattern, token storage in AST
- Existing codebase: `src/lexer/`, `src/common/` - Phase 1 infrastructure (arena, DynArray, Token, Lexer)

### Secondary (MEDIUM confidence)
- [matklad - Simple but Powerful Pratt Parsing](https://matklad.github.io/2020/04/13/simple-but-powerful-pratt-parsing.html) - Binding power insight, right-associativity pattern, error handling approach
- [Bob Nystrom - Pratt Parsers: Expression Parsing Made Easy](https://journal.stuffwithstuff.com/2011/03/19/pratt-parsers-expression-parsing-made-easy/) - Original tutorial on Pratt parsing
- [Arena-Based Allocation in Compilers](https://medium.com/@inferara/arena-based-allocation-in-compilers-b96cce4dc9ac) - Arena allocation patterns for AST nodes
- [PEP 701 - Syntactic formalization of f-strings](https://peps.python.org/pep-0701/) - F-string parsing strategy and lexer/parser boundary

### Tertiary (LOW confidence)
- [Tagged Unions in C](https://blog.ryanmartin.me/tagged-unions) - General tagged union patterns (well-known, but included for completeness)

## Metadata

**Confidence breakdown:**
- Standard stack: HIGH - All infrastructure exists from Phase 1; Crafting Interpreters patterns are thoroughly documented
- Architecture: HIGH - Tagged union AST + recursive descent + Pratt parsing is a proven combination used by real compilers (Rust, Swift, Go all use hand-written parsers)
- Pitfalls: HIGH - Identified from direct Crafting Interpreters experience and codebase analysis of lexer token stream characteristics

**Research date:** 2026-02-25
**Valid until:** 2026-03-25 (stable domain -- parser construction techniques evolve slowly)
