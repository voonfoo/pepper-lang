# Phase 13: Pattern Matching - Research

**Researched:** 2026-02-26
**Domain:** Language implementation — pattern matching construct (lexer, parser, checker, compiler, VM)
**Confidence:** HIGH

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions

**Syntax design:**
- New keywords: `dig` (match subject) and `bone` (case arm) -- distinct from `sniff`/`esniff` conditionals
- `dig x:` followed by indented `bone` arms -- block-only bodies (no single-line arms)
- `else:` arm is **required** -- compiler error if missing. Ensures no silent fall-through
- Statement-only -- `let y = dig x: ...` is NOT allowed (expression form deferred)

**Match semantics:**
- **Auto-break** -- only the first matching bone's body runs, no fall-through between arms
- **Duplicate literal detection** -- `bone 1:` appearing twice in the same dig is a compile error
- **Multi-value bones** -- `bone 1, 2, 3:` matches any of the listed values in one arm (comma-separated)
- **One pattern kind per dig** -- a dig block is either all value bones, all type bones, or all binding bones. Cannot mix pattern kinds in one dig

**Binding & guards:**
- **Bare name binding** -- `bone n:` where n is a non-literal identifier binds the matched value to `n`
- **Guard keyword is `when`** -- `bone n when n > 0:` adds a condition to a binding bone
- **Bound variables are immutable** -- reassigning a bound variable inside the arm body is a compile error
- **Guards only on binding bones** -- `bone 1 when ...:` is a compile error; guards require a bound variable to test

**Type matching:**
- **Syntax: `bone is Type:`** -- reuses the `is` keyword, reads naturally
- **Breed hierarchy respected** -- `bone is Animal:` matches Dog if Dog inherits from Animal. Checked top-to-bottom, first match wins
- **Type binding with `as`** -- `bone is Dog as d:` binds the matched value to `d` typed as Dog, enabling access to type-specific fields/methods
- **Unreachable type detection** -- parent type bone before child type bone is a compile error (e.g., `bone is Animal:` before `bone is Dog:` makes Dog unreachable)

### Claude's Discretion

- Bytecode instruction design for dig/bone (jump tables vs sequential comparison)
- How to detect "one pattern kind per dig" (parser vs checker)
- Internal representation of bone arms in the AST
- Wildcard `_` implementation details
- Exact error message wording

### Deferred Ideas (OUT OF SCOPE)

- Expression-form dig (let y = dig x: ...) -- future phase
- Mixed pattern kinds in one dig block -- future consideration
- Destructuring patterns (bone (a, b):) -- separate phase
- Nested/compound patterns -- separate phase

</user_constraints>

## Summary

Phase 13 adds the `dig`/`bone` pattern matching construct to Pepper. This is a statement-level control flow feature that compiles to sequential cascading jumps, following the same model as the existing `sniff`/`esniff`/`else` implementation. The phase touches all layers of the compiler pipeline: lexer (two new keyword tokens + two contextual keywords), parser (new AST node type), checker (new type validation logic with pattern kind enforcement), compiler (bytecode emission with cascading jumps), and VM (one or two new opcodes for runtime type checking).

The primary technical challenge is the type-matching arm (`bone is Type:`), which requires a new runtime opcode for type checking since the existing VM has no `instanceof` instruction. Value matching and binding patterns can be compiled using existing instructions (`OP_EQUAL`, `OP_GET_LOCAL`), but type patterns need a way to check both primitive types and breed hierarchy membership at runtime.

The secondary challenge is the checker's enforcement of the "one pattern kind per dig" constraint, duplicate literal detection, and unreachable type arm detection. These are all compile-time static checks that add complexity to the checker but keep the runtime simple.

**Primary recommendation:** Implement as sequential cascading jumps (matching the `sniff`/`esniff` compilation pattern), add a single `OP_TYPE_CHECK` opcode for runtime type testing, and handle all pattern-kind enforcement and reachability analysis in the checker.

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|-----------------|
| PMTCH-01 | User can pattern match using `dig`/`bone` with value pattern arms | Lexer tokens `TOKEN_DIG`/`TOKEN_BONE`, AST `NODE_DIG` with bone arm array, compiler cascading jump pattern (mirrors `emit_if`). Value comparison uses existing `OP_EQUAL` |
| PMTCH-02 | User can match on type with `bone is int:`, `bone is Dog:` arms | New `OP_TYPE_CHECK` opcode for runtime type testing. Checker validates type names against known types and breed table. VM walks `ObjClass.superclass` chain for breed hierarchy |
| PMTCH-03 | User can use wildcard `_` pattern to match any value | Parser detects `_` identifier in bone position; compiler emits unconditional jump to arm body (no comparison). Follows existing tuple destructure wildcard pattern |
| PMTCH-04 | User can bind matched values to variables in case arms | Compiler pushes subject value copy, calls `add_local` for bound name. Variable is immutable (`is_mutable = false`). Scoped to arm body via `begin_scope`/`end_scope` |
| PMTCH-05 | User can add guard clauses (`when`) to binding arms | Parser detects contextual `when` keyword after binding name. Compiler emits guard condition after subject duplication + binding, uses `OP_JUMP_IF_FALSE` to fall through to next arm |
| PMTCH-06 | Pattern matching compiles to sequential cascading jumps | Same emit pattern as `emit_if`: per-arm condition check, `OP_JUMP_IF_FALSE` to next arm, `OP_JUMP` to end on match. `end_jumps[]` array patches all arm exits to after the dig block |

</phase_requirements>

## Standard Stack

This phase uses no external libraries. All implementation is within the existing Pepper compiler pipeline (C codebase, CMake build system, Unity test framework).

### Core Components Modified

| Component | File(s) | Purpose | Confidence |
|-----------|---------|---------|------------|
| Lexer | `src/lexer/lexer.c`, `src/lexer/token.h`, `src/lexer/token.c` | Add `TOKEN_DIG` and `TOKEN_BONE` keywords | HIGH |
| Parser | `src/parser/parser.c`, `src/parser/ast.h`, `src/parser/ast.c` | New `NODE_DIG` AST node with bone arm representation | HIGH |
| Checker | `src/checker/checker.c` | Type validation for dig/bone patterns, pattern kind enforcement, duplicate detection, reachability | HIGH |
| Compiler | `src/compiler/compiler.c`, `src/compiler/opcode.h` | Bytecode emission for dig/bone, new `OP_TYPE_CHECK` | HIGH |
| VM | `src/vm/vm.c` | Execute `OP_TYPE_CHECK` for type pattern arms | HIGH |
| Debug | `src/debug/debug.c` | Disassemble new opcode | HIGH |

## Architecture Patterns

### Pattern 1: AST Node Design for `NODE_DIG`

**What:** A new union member in `ASTNode` representing the dig statement with its bone arms.

**Recommendation:** Model as a struct containing the subject expression, arrays of bone arms, and the mandatory else block. Each bone arm needs: pattern kind tag, pattern data (literal values / type name / binding name), optional guard expression, and body block.

```c
/* In ast.h -- new enum values */
NODE_DIG,              /* dig x: bone arms + else */

/* Bone pattern kind (stored in each arm) */
typedef enum {
    BONE_VALUE,        /* bone 1: or bone 1, 2, 3: */
    BONE_TYPE,         /* bone is Dog: or bone is Dog as d: */
    BONE_BINDING,      /* bone n: or bone n when cond: */
    BONE_WILDCARD,     /* bone _: */
} BonePatternKind;

/* In the ASTNode union */
struct {
    ASTNode* subject;              /* The expression after 'dig' */

    /* Bone arms (parallel arrays) */
    BonePatternKind* bone_kinds;   /* Pattern kind per arm */
    ASTNode*** bone_values;        /* For VALUE: array of literal nodes per arm */
    int* bone_value_counts;        /* For VALUE: count of literals per arm (multi-value) */
    Token* bone_type_names;        /* For TYPE: type name token per arm */
    Token* bone_binding_names;     /* For TYPE (as) or BINDING: bound variable name */
    ASTNode** bone_guards;         /* For BINDING: guard expression (NULL if none) */
    ASTNode** bone_bodies;         /* Block body per arm */
    int bone_count;                /* Number of bone arms (not counting else) */

    ASTNode* else_body;            /* Mandatory else block */
} dig_stmt;
```

**Confidence:** HIGH -- follows established patterns (cf. `if_stmt` with parallel arrays for esniff conditions/blocks).

**Alternative considered:** A linked list of bone arm nodes. Rejected because the parallel-array pattern is already established (esniff arms use `esniff_conditions[]` / `esniff_blocks[]`) and is more cache-friendly.

### Pattern 2: Cascading Jump Compilation (Following `emit_if`)

**What:** Compile dig/bone to the same cascading jump pattern as sniff/esniff/else.

**For value bones (`bone 1:`):**
```
; subject already evaluated, stored in local
DIG subject:
  BONE 1:        ->  GET_LOCAL(subject_slot), CONSTANT(1), EQUAL, JUMP_IF_FALSE(next_arm)
                     POP  ; pop comparison result
                     ... arm body ...
                     JUMP(end)
  BONE 2, 3:     ->  ; next_arm:
                     POP  ; pop false from previous
                     GET_LOCAL(subject_slot), CONSTANT(2), EQUAL, JUMP_IF_FALSE(try_3)
                     POP
                     JUMP(arm_body)
                     ; try_3:
                     POP
                     GET_LOCAL(subject_slot), CONSTANT(3), EQUAL, JUMP_IF_FALSE(next_arm)
                     POP
                     ; arm_body:
                     ... arm body ...
                     JUMP(end)
  ELSE:           ->  POP  ; pop false from last arm
                     ... else body ...
  ; end:
```

**For type bones (`bone is Dog:`):**
```
DIG pet:
  BONE is Dog:   ->  GET_LOCAL(subject_slot), CONSTANT("Dog"), OP_TYPE_CHECK, JUMP_IF_FALSE(next_arm)
                     POP
                     ... arm body ...
                     JUMP(end)
```

**For binding bones (`bone n when n > 0:`):**
```
DIG x:
  BONE n WHEN:   ->  begin_scope
                     GET_LOCAL(subject_slot)  ; push copy of subject
                     add_local("n")           ; bind it as 'n'
                     ... compile guard condition: n > 0 ...
                     JUMP_IF_FALSE(cleanup)
                     POP  ; pop guard result
                     ... arm body ...
                     end_scope
                     JUMP(end)
                     ; cleanup:
                     POP  ; pop guard false
                     end_scope
                     ; fall through to next arm
```

**Confidence:** HIGH -- directly mirrors `emit_if` at lines 673-730 of compiler.c.

### Pattern 3: Runtime Type Checking with `OP_TYPE_CHECK`

**What:** A new opcode that checks whether a value matches a given type at runtime.

**Stack protocol:** `[value, type_name_constant]` -> `[bool_result]`

The opcode needs to handle:
1. **Primitive types:** `int`, `float`, `str`, `bool` -- check `Value.type` field
2. **Container types:** `[T]` (array), `dict`, `set`, `tuple`, `matrix` -- check `OBJ_TYPE`
3. **Breed types:** Check if instance's class matches or has the target class in its superclass chain

**Recommendation:** Use a single `OP_TYPE_CHECK` with a string constant operand (the type name). The VM resolves the type at runtime:

```c
CASE(OP_TYPE_CHECK): {
    uint8_t name_idx = READ_BYTE();
    Value name_val = ARRAY_GET(frame->chunk->constants, Value, name_idx);
    ObjString* type_name = AS_STRING(name_val);
    Value subject = POP();

    bool matches = false;

    // Check primitive types
    if (strcmp(type_name->chars, "int") == 0) {
        matches = IS_INT(subject);
    } else if (strcmp(type_name->chars, "float") == 0) {
        matches = IS_FLOAT(subject);
    } else if (strcmp(type_name->chars, "str") == 0) {
        matches = IS_STRING(subject);
    } else if (strcmp(type_name->chars, "bool") == 0) {
        matches = IS_BOOL(subject);
    }
    // ... container types ...
    else if (IS_INSTANCE(subject)) {
        // Breed hierarchy walk
        ObjInstance* inst = AS_INSTANCE(subject);
        ObjClass* klass = inst->klass;
        while (klass != NULL) {
            if (strcmp(klass->name->chars, type_name->chars) == 0) {
                matches = true;
                break;
            }
            klass = klass->superclass;
        }
    }

    PUSH(BOOL_VAL(matches));
    DISPATCH();
}
```

**Optimization note:** For breed type names, interned string pointer comparison (`klass->name == type_name`) would be faster than `strcmp`. Since Pepper interns all strings, this should work. The checker has already validated the type name exists, so no error path needed.

**Confidence:** HIGH -- follows the existing runtime dispatch patterns in vm.c (see OP_INVOKE, OP_SUPER_INVOKE which do method table lookups via string names).

### Pattern 4: Subject Expression Handling

**What:** The dig subject expression should be evaluated once and stored in a hidden local variable.

**Rationale:** The subject value needs to be compared against each arm. Evaluating it once and storing it prevents side effects from re-execution and avoids repeated computation.

**Implementation:** Same pattern as tuple destructure's hidden `$tup` local (compiler.c line ~1720):
```c
// Compile subject expression
emit_node(c, node->dig_stmt.subject);
// Store in hidden local (name starting with $ prevents user collision)
Token dig_tmp = { .type = TOKEN_IDENTIFIER, .start = "$dig", .length = 4, .line = line, .column = col };
add_local(c, dig_tmp, false);  // immutable hidden local
int subject_slot = c->local_count - 1;
```

**Confidence:** HIGH -- proven pattern from `emit_tuple_destructure`.

### Anti-Patterns to Avoid

- **Re-evaluating the subject per arm:** Would cause side effects and inefficiency. Always store in hidden local.
- **Using `OP_EQUAL` for type checks:** `OP_EQUAL` compares values, not types. Need `OP_TYPE_CHECK` for type arms.
- **Leaving comparison results on stack between arms:** Each arm must clean up its stack (pop comparison booleans) whether it matches or falls through. The existing `emit_if` pattern handles this with `OP_POP` after both true and false paths of `OP_JUMP_IF_FALSE`.
- **Allowing `when` on non-binding arms:** The user decision locks this as a compile error. Don't implement it even though it's technically possible.

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| Jump patching | Custom jump management | Existing `emit_jump`/`patch_jump` helpers | Already battle-tested in sniff/loop compilation |
| Scope management | Custom variable tracking | Existing `begin_scope`/`end_scope`/`add_local` | Handles OP_POP/OP_CLOSE_UPVALUE cleanup correctly |
| String interning for type names | Raw strcmp everywhere | Use interned `ObjString*` pointer equality | Pepper already interns all strings -- pointer equality is O(1) |
| Breed hierarchy check | Separate hierarchy data structure | Walk `ObjClass.superclass` linked list | Already exists and is used by OP_SUPER_INVOKE |

**Key insight:** The dig/bone construct is structurally very similar to sniff/esniff/else. The compilation strategy is nearly identical -- cascading conditional jumps with end-of-chain patches. The main novelty is the `OP_TYPE_CHECK` opcode and the pattern-kind validation in the checker.

## Common Pitfalls

### Pitfall 1: Stack Imbalance Between Arms
**What goes wrong:** Each bone arm leaves different numbers of values on the stack depending on whether it matched, causing stack corruption.
**Why it happens:** Multi-value bones (`bone 1, 2, 3:`) generate multiple comparison sequences. If the first literal matches, the remaining comparisons must be skipped. If none match, all comparison results must be popped.
**How to avoid:** For multi-value bones, use OR-chain logic: check literal 1, if true jump to arm body, if false check literal 2, etc. After each comparison, pop the boolean. On entering the arm body, the stack must be in the same state regardless of which literal matched.
**Warning signs:** Test multi-value bones with 2+ values and verify the stack depth is consistent.

### Pitfall 2: Binding Scope Leakage
**What goes wrong:** A bound variable (`bone n:`) is accessible after the arm body ends, or leaks into the else block.
**Why it happens:** Forgetting to wrap each arm body in its own scope with `begin_scope`/`end_scope`.
**How to avoid:** Every arm with a binding must open a scope before the binding and close it after the arm body (including the jump to end). Use the same scope pattern as range loop variables.
**Warning signs:** Test that a bound variable `n` from one arm is not accessible in a later arm or in the else block.

### Pitfall 3: Forgetting OP_POP After Comparison
**What goes wrong:** Comparison result (`true`/`false` from `OP_EQUAL`) stays on the stack after the `OP_JUMP_IF_FALSE` check.
**Why it happens:** `OP_JUMP_IF_FALSE` peeks but does NOT pop (this is Pepper's existing behavior per the `emit_if` code which explicitly emits `OP_POP` after both true and false paths).
**How to avoid:** Emit `OP_POP` on both the true path (before arm body) and the false path (after `patch_jump` to the false target). This matches `emit_if` exactly.
**Warning signs:** Stack underflow/overflow errors at runtime.

### Pitfall 4: `when` Guard Cleanup on Fall-Through
**What goes wrong:** When a guard condition fails, the bound variable remains on the stack and the scope isn't properly closed before falling through to the next arm.
**Why it happens:** The guard check creates a binding, then evaluates the guard. If the guard fails, we jump past the arm body, but we still need to clean up the binding local.
**How to avoid:** On guard failure: pop the guard result boolean, then `end_scope` (which pops the bound local), then fall through to the next arm comparison. The scope close must happen on BOTH the true path (at end of arm body) and the false path (on guard failure).
**Warning signs:** Test binding bones with guards where the guard fails and verify the next arm executes correctly.

### Pitfall 5: Type Arm Ordering -- Unreachable Detection
**What goes wrong:** `bone is Animal:` before `bone is Dog:` makes the Dog arm unreachable (since all Dogs are Animals).
**Why it happens:** The user decision requires compile-time detection of this.
**How to avoid:** In the checker, when processing type bones top-to-bottom, maintain a list of already-seen types. For each new type bone, check if any earlier type is an ancestor of this type (walk the checker's `BreedInfo.parent` chain). If so, emit a compile error.
**Warning signs:** Missing the reverse check -- parent before child is an error, but child before parent is fine.

### Pitfall 6: Contextual Keyword Collision
**What goes wrong:** `dig`, `bone`, `when`, `is`, `as` are parsed as keywords in wrong contexts, breaking existing code that uses them as variable names.
**Why it happens:** Adding them as full keyword tokens changes their meaning everywhere.
**How to avoid:** `dig` and `bone` must be full keywords (they start statements). `is`, `as`, and `when` should remain contextual -- parsed as identifiers in the lexer, recognized by the parser only in bone context via `check_identifier()`. This matches the existing pattern for `while` in `loop while:`.
**Warning signs:** Existing code using `is` or `as` or `when` as variable names should still work.

## Code Examples

### Lexer: Adding TOKEN_DIG and TOKEN_BONE

In `token.h` (add between breed keywords and conventional keywords):
```c
TOKEN_DIG,              /* dig (pattern match subject) */
TOKEN_BONE,             /* bone (pattern match arm) */
```

In `lexer.c` `identifier_type()` trie, under case `'b'`:
```c
case 'o': return check_keyword(s, 1, 3, "one", TOKEN_BONE);
```
And under case `'d'`:
```c
case 'd':
    if (word_len > 1) {
        switch (s->start[1]) {
            case 'i':
                if (word_len > 2) {
                    switch (s->start[2]) {
                        case 'c': return check_keyword(s, 1, 3, "ict", TOKEN_DICT_TYPE);
                        case 'g': return check_keyword(s, 1, 2, "ig", TOKEN_DIG);
                    }
                }
                break;
            // Note: 'dict' currently under 'd' needs restructuring
        }
    }
    break;
```

Note: The current `'d'` branch is `return check_keyword(s, 1, 3, "ict", TOKEN_DICT_TYPE)` which only handles `dict`. Adding `dig` requires expanding the `'d'` case with a nested switch on `s->start[1]`.

In `token.c` `token_names[]`:
```c
[TOKEN_DIG]             = "dig",
[TOKEN_BONE]            = "bone",
```

In `token_is_keyword()`: Update range or list check if needed.

### Parser: Parsing dig/bone

```c
static ASTNode* parse_dig(Parser* p) {
    /* TOKEN_DIG already consumed */
    ASTNode* subject = expression(p);
    consume(p, TOKEN_COLON, "expected ':' after dig subject");
    consume_newline(p);
    consume(p, TOKEN_INDENT, "expected indented block after dig");

    /* Collect bone arms */
    DynArray bone_kinds, bone_bodies, ...;
    // ... init arrays ...

    while (match(p, TOKEN_BONE)) {
        // Determine pattern kind:
        if (check_identifier(p, "is")) {
            // Type pattern: bone is Type: or bone is Type as name:
            advance(p); // consume "is"
            Token type_name = p->current;
            advance(p); // consume type name
            Token binding = {0};
            if (check_identifier(p, "as")) {
                advance(p); // consume "as"
                binding = p->current;
                advance(p); // consume binding name
            }
            consume(p, TOKEN_COLON, "expected ':'");
            // ...
        } else if (check(p, TOKEN_IDENTIFIER) && p->current.length == 1
                   && p->current.start[0] == '_') {
            // Wildcard: bone _:
            advance(p);
            consume(p, TOKEN_COLON, "expected ':'");
            // ...
        } else if (is_literal_token(p->current.type)) {
            // Value pattern: bone 1: or bone 1, 2, 3:
            // Parse comma-separated literals
            // ...
        } else if (check(p, TOKEN_IDENTIFIER)) {
            // Binding pattern: bone n: or bone n when cond:
            Token binding = p->current;
            advance(p);
            ASTNode* guard = NULL;
            if (check_identifier(p, "when")) {
                advance(p); // consume "when"
                guard = expression(p);
            }
            consume(p, TOKEN_COLON, "expected ':'");
            // ...
        }

        consume_newline(p);
        ASTNode* body = parse_block(p);
        // ... push to arrays ...
    }

    /* Mandatory else */
    consume(p, TOKEN_ELSE, "dig requires an 'else:' arm");
    consume(p, TOKEN_COLON, "expected ':'");
    consume_newline(p);
    ASTNode* else_body = parse_block(p);

    consume(p, TOKEN_DEDENT, "expected dedent after dig block");

    // Build NODE_DIG...
}
```

### Compiler: emit_dig Pattern

```c
static void emit_dig(Compiler* c, ASTNode* node) {
    int line = node->line, col = node->column;

    begin_scope(c);

    /* Evaluate subject and store in hidden local */
    emit_node(c, node->dig_stmt.subject);
    Token dig_tmp = { TOKEN_IDENTIFIER, "$dig", 4, line, col };
    add_local(c, dig_tmp, false);
    int subject_slot = c->local_count - 1;

    int end_jumps[256];
    int end_jump_count = 0;

    for (int i = 0; i < node->dig_stmt.bone_count; i++) {
        switch (node->dig_stmt.bone_kinds[i]) {
            case BONE_VALUE: {
                /* Multi-value OR chain */
                int arm_body_jumps[64];
                int arm_body_count = 0;
                int count = node->dig_stmt.bone_value_counts[i];

                for (int v = 0; v < count; v++) {
                    emit_bytes(c, OP_GET_LOCAL, (uint8_t)subject_slot, line, col);
                    emit_node(c, node->dig_stmt.bone_values[i][v]);
                    emit_byte(c, OP_EQUAL, line, col);

                    if (v < count - 1) {
                        /* If true, jump to arm body */
                        int true_jump = emit_jump(c, OP_JUMP_IF_FALSE, line, col);
                        emit_byte(c, OP_POP, line, col);  /* pop true */
                        arm_body_jumps[arm_body_count++] = emit_jump(c, OP_JUMP, line, col);
                        patch_jump(c, true_jump);
                        emit_byte(c, OP_POP, line, col);  /* pop false */
                    } else {
                        /* Last value: jump if false to next arm */
                        int false_jump = emit_jump(c, OP_JUMP_IF_FALSE, line, col);
                        emit_byte(c, OP_POP, line, col);

                        /* Patch early-match jumps to here */
                        for (int j = 0; j < arm_body_count; j++) {
                            patch_jump(c, arm_body_jumps[j]);
                        }

                        /* Arm body */
                        emit_block(c, node->dig_stmt.bone_bodies[i]);
                        end_jumps[end_jump_count++] = emit_jump(c, OP_JUMP, line, col);

                        patch_jump(c, false_jump);
                        emit_byte(c, OP_POP, line, col);
                    }
                }
                break;
            }
            case BONE_TYPE: {
                emit_bytes(c, OP_GET_LOCAL, (uint8_t)subject_slot, line, col);
                /* Emit type name constant + OP_TYPE_CHECK */
                Token tn = node->dig_stmt.bone_type_names[i];
                ObjString* ts = copy_string(tn.start, tn.length);
                int idx = chunk_add_constant(current_chunk(c), OBJ_VAL(ts));
                emit_bytes(c, OP_TYPE_CHECK, (uint8_t)idx, line, col);

                int false_jump = emit_jump(c, OP_JUMP_IF_FALSE, line, col);
                emit_byte(c, OP_POP, line, col);  /* pop true */

                /* Optional binding with 'as' */
                if (node->dig_stmt.bone_binding_names[i].length > 0) {
                    begin_scope(c);
                    emit_bytes(c, OP_GET_LOCAL, (uint8_t)subject_slot, line, col);
                    add_local(c, node->dig_stmt.bone_binding_names[i], false);
                    emit_block(c, node->dig_stmt.bone_bodies[i]);
                    end_scope(c, line, col);
                } else {
                    emit_block(c, node->dig_stmt.bone_bodies[i]);
                }

                end_jumps[end_jump_count++] = emit_jump(c, OP_JUMP, line, col);
                patch_jump(c, false_jump);
                emit_byte(c, OP_POP, line, col);  /* pop false */
                break;
            }
            case BONE_BINDING: {
                begin_scope(c);
                emit_bytes(c, OP_GET_LOCAL, (uint8_t)subject_slot, line, col);
                add_local(c, node->dig_stmt.bone_binding_names[i], false);

                if (node->dig_stmt.bone_guards[i] != NULL) {
                    emit_node(c, node->dig_stmt.bone_guards[i]);
                    int guard_fail = emit_jump(c, OP_JUMP_IF_FALSE, line, col);
                    emit_byte(c, OP_POP, line, col);
                    emit_block(c, node->dig_stmt.bone_bodies[i]);
                    end_scope(c, line, col);
                    end_jumps[end_jump_count++] = emit_jump(c, OP_JUMP, line, col);
                    patch_jump(c, guard_fail);
                    emit_byte(c, OP_POP, line, col);
                    /* Need to close scope on guard-failure path too */
                    /* But end_scope already happened on true path...
                       Solution: use separate scope management per path */
                } else {
                    emit_block(c, node->dig_stmt.bone_bodies[i]);
                    end_scope(c, line, col);
                    end_jumps[end_jump_count++] = emit_jump(c, OP_JUMP, line, col);
                }
                break;
            }
            case BONE_WILDCARD: {
                /* Wildcard always matches -- emit body directly */
                emit_block(c, node->dig_stmt.bone_bodies[i]);
                end_jumps[end_jump_count++] = emit_jump(c, OP_JUMP, line, col);
                break;
            }
        }
    }

    /* Else body (always reached if no arm matched) */
    emit_block(c, node->dig_stmt.else_body);

    /* Patch all end jumps */
    for (int i = 0; i < end_jump_count; i++) {
        patch_jump(c, end_jumps[i]);
    }

    end_scope(c, line, col);  /* pops hidden $dig local */
}
```

**Important note on binding + guard scope:** The guard failure path needs manual stack cleanup equivalent to `end_scope`. Since `end_scope` decrements `scope_depth` and pops locals, and we need to do this on two paths (guard success at end of body, guard failure at jump target), the cleanest approach is to emit explicit `OP_POP` for the binding local on the failure path rather than calling `end_scope` twice. Alternatively, track the local count before the binding and emit the right number of pops on the failure path.

## State of the Art

| Old Approach | Current Approach | When Changed | Impact |
|--------------|------------------|--------------|--------|
| `sniff`/`esniff` for all conditional logic | `dig`/`bone` for pattern matching | Phase 13 | Cleaner syntax for multi-way value/type dispatch |
| No runtime type checking | `OP_TYPE_CHECK` opcode | Phase 13 | Enables type-based dispatch at runtime |
| No `is`/`as`/`when` contextual keywords | Contextual keyword parsing in bone arms | Phase 13 | Precedent for future contextual keyword additions |

## Open Questions

1. **Binding + Guard scope cleanup strategy**
   - What we know: Guard failure must clean up the bound variable before falling through to the next arm.
   - What's unclear: Whether to use `end_scope` on both paths (requires careful scope_depth tracking) or emit manual OP_POP on the failure path (simpler but duplicates cleanup logic).
   - Recommendation: Use explicit OP_POP count on the failure path. Record `c->local_count` before adding the binding, then emit `local_count_after - local_count_before` OP_POP instructions on failure. This avoids calling `end_scope` twice. The true path uses normal `end_scope`.

2. **OP_TYPE_CHECK: string operand vs type tag operand**
   - What we know: The checker already validates that type names in `bone is X:` are valid. At runtime, we need to compare.
   - What's unclear: Whether to pass a string constant (flexible, works for breeds) or a numeric type tag (faster for primitives).
   - Recommendation: Use a string constant operand. Simplicity wins -- single opcode, single operand format. The string is already interned so breed comparison uses pointer equality. Primitive type checks are a short chain of `strcmp` that gets predicted well by the CPU.

3. **Pattern kind detection: parser vs checker**
   - What we know: The user decided "one pattern kind per dig" but left detection strategy to Claude's discretion.
   - What's unclear: Whether to enforce in parser (reject mixed patterns during parsing) or checker (allow parsing, reject during type checking).
   - Recommendation: Enforce in the **checker**, not the parser. The parser should parse any syntactically valid bone arm. The checker then walks the arm list and verifies all arms share the same pattern kind. This follows the principle that the parser handles syntax and the checker handles semantics. It also produces better error messages since the checker has full type context.

4. **Wildcard `_` vs binding name `_`**
   - What we know: In tuple destructuring, `_` is treated as a wildcard (no binding created). In bone context, `bone _:` should be a wildcard that matches anything.
   - What's unclear: Whether `bone _:` should be classified as BONE_WILDCARD (special-cased) or BONE_BINDING (with underscore as a no-bind indicator).
   - Recommendation: BONE_WILDCARD as a distinct kind. This is cleaner for the checker (wildcards don't produce bindings, don't accept guards) and for the compiler (no comparison needed, unconditional jump to body).

## Sources

### Primary (HIGH confidence)
- **Pepper source code** -- lexer.c, parser.c, checker.c, compiler.c, vm.c, ast.h, token.h, opcode.h, object.h, value.h -- direct codebase investigation
- **Existing `emit_if` implementation** (compiler.c lines 673-730) -- cascading jump pattern used as template
- **Existing `emit_tuple_destructure`** (compiler.c line ~1720) -- hidden local variable pattern for subject storage
- **Existing `check_identifier` pattern** (parser.c line 1182) -- contextual keyword recognition for `while` in loops, reusable for `is`/`as`/`when`

### Secondary (MEDIUM confidence)
- **ObjClass.superclass chain** (object.h line 128, vm.c line 1915-1930) -- breed hierarchy walk for type matching

### Tertiary (LOW confidence)
- None -- all findings verified against codebase.

## Metadata

**Confidence breakdown:**
- Standard stack: HIGH -- all components are existing C source files in the codebase
- Architecture: HIGH -- compilation pattern directly mirrors existing `emit_if`, `emit_tuple_destructure`
- Pitfalls: HIGH -- identified from concrete code paths (stack management, scope cleanup, multi-value arms)

**Research date:** 2026-02-26
**Valid until:** No expiration -- internal codebase research, not external library versions
