# Error Handling: Implementation Design

Pepper gains value-based error handling through two first-class built-in types — `result[T]` and `maybe[T]` — that make fallibility explicit in the static type system without adding exceptions, dynamic dispatch, or stack unwinding machinery. A postfix `snag` operator propagates `result[T]` failures up the call stack the same way `fetch` returns values, reusing the existing `OP_RETURN` mechanism at the VM level. Exhaustive `dig/bone` destructuring handles both types using four new pattern-arm kinds that slot into the existing `emit_dig` / `check_dig` code paths. A `woof` block converts any runtime panic within its scope into a `result[T]` value by hooking the existing `runtime_error()` function before it aborts, with no `setjmp`/`longjmp` and no new unwind machinery. Backward compatibility is absolute: every existing `.poodle` program and every test executable compiles and runs identically.

---

## ⚠️ Design correction: do not make these hard keywords (collision audit)

A pre-implementation audit of `examples/` and `tests/` found that several names this
design originally proposed as **hard keywords** are already used as **identifiers**,
so reserving them would break existing programs:

- **`result`** — used as an ordinary variable name in **15+ places** (`mut result: [int] = []`, `result.push(...)`, `result:` annotations). This is the critical one.
- `bad`, `some`, `none`, `something`, `woof` appear only inside **string literals and comments** (e.g. `bark("Woof!")`, `# some walls`), which the lexer never tokenizes as keywords — so they do **not** collide. `maybe`, `nothing`, `good`, `snag`, `heel` have zero uses and are free.

**Revised strategy — type names are contextual keywords (not reserved):**
`result` and `maybe` must be recognized as type constructors **only in type-annotation
position** (an identifier immediately followed by `[` while parsing a type), exactly
like the existing contextual keywords `is` / `as` / `when`. Keep them as
`TOKEN_IDENTIFIER`; do **not** add `TOKEN_RESULT_TYPE` / `TOKEN_MAYBE_TYPE` to the
lexer. In `parse_type_annotation_inner`, match `current.type == TOKEN_IDENTIFIER`
with lexeme `"result"`/`"maybe"` followed by `[`. Everywhere else `result` stays a
valid variable name. Add a regression test that `mut result: int = 1` still compiles.

The variant constructors (`good`/`bad`/`something`/`nothing` or `ok`/`err`/`some`/`none`)
should likewise avoid colliding names: prefer registering them as **built-in functions/
values** (like `bark`/`input`, which are shadowable and reserve nothing) or use the
collision-free set `good`/`bad`/`nothing` plus a non-colliding "some" constructor.
`snag` and `heel` are safe as real keywords. Reconsider `woof` as the block keyword —
while it doesn't collide (string-only usage), it is the canonical bark sound and may
read oddly; an alternative block keyword is worth weighing.

Steps 1–4 below should be read with this correction applied: the lexer step adds far
fewer hard tokens than originally written, and the contextual recognition moves into
the parser step.

---

## Design decisions

### D1. Type representation: `TYPE_RESULT` and `TYPE_MAYBE` are dedicated `PepperTypeKind` values

`result[T]` and `maybe[T]` are added to `PepperTypeKind` as `TYPE_RESULT` and `TYPE_MAYBE`, following the exact pattern of `TYPE_ARRAY` and `TYPE_SET`. The `PepperType` union gains two new branches:

```c
struct { PepperType* ok_type; }      result;  /* for TYPE_RESULT */
struct { PepperType* element_type; } maybe;   /* for TYPE_MAYBE */
```

The error payload for `result[T]` is always `str` in this version (no `result[T, E]` second parameter). This matches the future-directions sketch exactly; typed fault tags (`faults` sets, Theme 1d) are deferred. The internal `ok_type` pointer stores only the success type; the error type is implicitly `str`.

Alternatives rejected: using `TYPE_TUPLE` sugar (loses semantic distinctness, requires positional matching by index); using `TYPE_BREED` with synthetic class objects (contaminates the breed namespace, makes `bone is Good` look like a breed hierarchy check).

All sites that already handle `TYPE_ARRAY` receive parallel `TYPE_RESULT` / `TYPE_MAYBE` branches: `types_equal`, `type_name_full`, `clone_type_malloc`, `free_type_malloc`, and `type_name`.

### D2. Runtime representation: a shared `ObjVariant` struct

Both `result[T]` and `maybe[T]` use the same 40-byte C struct:

```c
typedef struct {
    Obj     obj;     /* base header: type tag + ref_count + next ptr */
    bool    flag;    /* is_ok for OBJ_RESULT; has_value for OBJ_MAYBE */
    uint8_t _pad[7];
    Value   payload; /* success value (flag=true) or error ObjString* (flag=false for result) */
} ObjVariant;
```

`OBJ_RESULT` and `OBJ_MAYBE` are two new entries in `ObjType`. Macros `IS_RESULT`, `AS_RESULT`, `IS_MAYBE`, `AS_MAYBE`, `OBJ_RESULT_OK(v)`, `OBJ_MAYBE_HAS(v)` follow the same pattern as `IS_ARRAY` / `AS_ARRAY`.

Alternatives rejected: reusing `ObjTuple` (requires a separate `Value*` heap allocation and carries no discriminant bit, costs 8 extra bytes); reusing `ObjInstance` (requires an `ObjClass*` and a full `Table` of fields, ~120 bytes overhead per value).

Reference counting: `new_result_ok(Value v)` calls `value_retain(v)`. `new_result_err(ObjString* msg)` does not call `obj_retain` because `copy_string` already sets `ref_count = 1`. `new_maybe_something(Value v)` calls `value_retain(v)`. `new_maybe_nothing()` returns a VM singleton (see D3 below). `obj_release` on an `ObjVariant` calls `value_release(variant->payload)` unconditionally on both the flag=true and flag=false paths, matching how `ObjTuple` releases each element.

### D3. The `nothing` singleton

`maybe[T] = nothing` is a stateless value; allocating a new `ObjVariant` on every use is wasteful. The `VM` struct gains one field:

```c
ObjVariant* cached_nothing;
```

`vm_init` creates this once (`new_maybe_nothing()`), then calls `obj_retain` to permanently hold one reference. `vm_free` calls `obj_release` to balance. The compiler emits `OP_MAYBE_NEW[1]` for `nothing`; the VM handler pushes `vm->cached_nothing` and calls `obj_retain` so the stack holds a valid reference.

### D4. New keywords: `result`, `maybe`, `snag`, `good`, `bad`, `something`, `nothing`, `woof`, `heel`

All nine become full reserved keywords, added to the lexer trie in `identifier_type()`. The keyword-collision risk is real but acceptable: a scan of all `.poodle` files in `examples/` and `tests/` finds zero uses of any of these nine words as variable or function names (only one instance: `bark("Woof woof!")` in `demo.poodle`, which is a string literal and unaffected). Any program that coincidentally used `good`, `bad`, or `nothing` as identifiers would receive a clear lexer error rather than silent miscompilation.

Trie additions (all use the existing `check_keyword` function with exact-length matching):
- `'r'`: extend `'r'+'e'` branch — `word_len==8` → `retrieve`; `word_len==6` → `result`. No conflict.
- `'m'`: extend `'m'+'a'` branch — `word_len==6` → `matrix`; `word_len==5` → `maybe`. Disambiguate at char[2]: `'t'` → matrix, `'y'` → maybe.
- `'s'`: extend `'s'+'n'` branch — `word_len==5` → `sniff`; `word_len==4` → `snag`. Disambiguate at char[2]: `'i'` → sniff, `'a'` → snag. Also: `'s'+'o'` → new branch → `something` (length 9).
- `'g'`: new case → `good` (length 4).
- `'b'`: extend `'b'+'a'` branch — `bark` is length 4 and starts `ba`; `bad` is length 3 and starts `ba`. Disambiguate at `word_len`: `3` → `bad`, `4` → `bark`. Exact-length check in `check_keyword` ensures safety.
- `'n'`: currently `check_keyword(s, 1, 2, "ot", TOKEN_NOT)` which matches only `word_len==3`. Add: `word_len==7` → `nothing`.
- `'w'`: new case → `woof` (length 4).
- `'h'`: new case → `heel` (length 4).

The `or else` operator is NOT a new keyword. The parser recognizes the two-token sequence `TOKEN_OR` followed immediately by `TOKEN_ELSE` within the `TOKEN_OR` infix rule. When the lookahead token after `or` is `else`, the parser consumes it and emits `NODE_OR_ELSE`. Otherwise, standard logical-or proceeds. This requires zero lexer changes and no new reserved word.

### D5. `good`, `bad`, `something`, `nothing` are compiler-recognized built-in constructors, not user-callable first-class functions

`good(v)`, `bad(msg)`, and `something(v)` are parsed as `NODE_CALL` nodes with a callee `NODE_IDENTIFIER` whose token type is `TOKEN_GOOD`, `TOKEN_BAD`, or `TOKEN_SOMETHING`. The compiler's `emit_call` recognizes these token types and emits `OP_RESULT_NEW[0]` / `OP_RESULT_NEW[1]` / `OP_MAYBE_NEW[0]` instead of a general `OP_CALL`. `nothing` is a `NODE_LITERAL` with token type `TOKEN_NOTHING`; it compiles to `OP_MAYBE_NEW[1]`. Because these are recognized at the call-site in the compiler (not as entries in the function symbol table), they are not first-class values — `let f = good` is a type error ("good is a built-in constructor, not a variable, pup!").

The checker handles `good(v)`, `bad(msg)`, and `something(v)` as special cases in `check_call` when the callee is `TOKEN_GOOD`, `TOKEN_BAD`, or `TOKEN_SOMETHING`. Type inference from the surrounding declaration hint is used: in `let r: result[int] = good(42)`, the hint `result[int]` confirms `T=int`; the checker verifies `v` is assignable to `int`. Without a hint, the checker infers `T` from `v`'s type (explicit or derivable). `nothing` requires a `maybe[T]` context; `nothing` without a hint is a type error ("nothing requires a surrounding maybe[T] context, pup!").

### D6. `snag` is a postfix keyword operator at `PREC_CALL` precedence

`snag` is parsed by a new infix rule in the Pratt table at `PREC_CALL` (same level as `.` and `()`):

```c
[TOKEN_SNAG] = { NULL, snag_postfix, PREC_CALL }
```

The `snag_postfix` function advances past `TOKEN_SNAG` and emits `NODE_SNAG_EXPR { ASTNode* operand = LHS }`. No RHS is consumed. This gives correct parse order: `io.read_file(path) snag` binds the entire call chain as the operand.

The checker validates `NODE_SNAG_EXPR` in `check_node`:
1. Check the operand; if its type is not `TYPE_RESULT`, emit "snag can only be applied to result[T], got %s, pup!".
2. Verify `c->current_fn_return.kind == TYPE_RESULT`; if not, emit "snag used outside a result[T]-returning function, pup!".
3. Return the `ok_type` `T` as the expression's type.

The compiler emits a two-case instruction: `OP_SNAG`. The VM handler pops TOS; if `is_ok=true`, pushes the payload (unwrap path, normal dispatch continues); if `is_ok=false`, re-pushes the `ObjVariant` and executes the same code path as `OP_RETURN` (pop frame, close upvalues, restore caller frame). This reuses the existing `OP_RETURN` machinery completely — there is no new unwinding mechanism.

### D7. `dig/bone` for `result[T]` and `maybe[T]` uses four new `BonePatternKind` values

`BonePatternKind` gains:
- `BONE_RESULT_GOOD` — `bone good(binding):` arm; binding is typed `T`
- `BONE_RESULT_BAD`  — `bone bad(binding):` arm; binding is typed `str`
- `BONE_MAYBE_SOMETHING` — `bone something(binding):` arm; binding is typed `T`
- `BONE_MAYBE_NOTHING`   — `bone nothing:` arm; no binding

The parser recognizes these in `parse_dig`: after consuming `TOKEN_BONE`, if the next token is `TOKEN_GOOD`, `TOKEN_BAD`, `TOKEN_SOMETHING`, or `TOKEN_NOTHING`, it sets the appropriate `BonePatternKind` and optionally parses a parenthesized binding name.

The checker's `check_dig` gets a new top-level branch: when `subject_type.kind == TYPE_RESULT`, it verifies both a `BONE_RESULT_GOOD` arm and a `BONE_RESULT_BAD` arm are present (error if either is missing: "dig on result[T] requires both bone good(binding) and bone bad(binding) arms, pup!"). When `subject_type.kind == TYPE_MAYBE`, it verifies `BONE_MAYBE_SOMETHING` and `BONE_MAYBE_NOTHING`. The existing "dominant kind" enforcement (lines 2476–2500 in checker.c) is modified to exclude `BONE_RESULT_*` and `BONE_MAYBE_*` from the standard mixed-arm check — they constitute their own dominant-kind group.

The mandatory `else` arm is preserved for now. This keeps the current parser invariant intact and prevents breakage of all existing tests. Making `else` optional for fully-covered `result`/`maybe` digs is deferred to the "exhaustive dig" roadmap item.

The compiler's `emit_dig` gains two new cases. The bytecode pattern for `BONE_RESULT_GOOD` is:

```
OP_GET_LOCAL(subject_slot)    ; push subject
OP_RESULT_CHECK[0]            ; check OBJ_RESULT with is_ok=true; pop, push bool
OP_JUMP_IF_FALSE(next_arm)
OP_POP                        ; pop true
OP_GET_LOCAL(subject_slot)    ; push subject again
OP_UNWRAP_VARIANT             ; pop ObjVariant, push payload
[add_local binding]           ; bind 'n' as immutable T
... body ...
OP_JUMP(end)
```

`OP_RESULT_CHECK` and `OP_UNWRAP_VARIANT` are new 2-byte opcodes (opcode + variant-tag byte). `OP_RESULT_CHECK[0]` checks `OBJ_RESULT` with `is_ok=true`; `OP_RESULT_CHECK[1]` checks `is_ok=false` for `BONE_RESULT_BAD`. `OP_MAYBE_CHECK[0/1]` handles `maybe`.

### D8. `woof` blocks: panic containment via a WoofFrame stack

`woof` is a primary expression. The VM struct gains:

```c
#define WOOF_MAX_STATIC 32
typedef struct {
    Value*  saved_stack_top;
    int     saved_frame_count;
    uint8_t* jump_target;      /* IP to resume at after the woof block */
} WoofFrame;

WoofFrame  woof_stack[WOOF_MAX_STATIC];
int        woof_count;
```

`WOOF_MAX_STATIC = 32` is sufficient for non-recursive use. A future improvement can make it heap-allocated like `CallFrame* frames`. For now, if `woof_count == WOOF_MAX_STATIC`, entering another woof block is a runtime error.

`OP_WOOF_ENTER` pushes a `WoofFrame` (saves `stack_top`, `frame_count`, and a patchable `jump_target`). `OP_WOOF_EXIT` pops it. The success path: the woof body's last expression value is on the stack; the compiler wraps it in `OP_RESULT_NEW[0]` (good), then emits `OP_WOOF_EXIT`. Then the heel block (if any) runs. Then `OP_JUMP` to after the block.

The panic path modifies `runtime_error()`: before printing and aborting, check `vm->woof_count > 0`. If yes:
1. Pop the top `WoofFrame`.
2. Loop from `vm->frame_count - 1` down to `saved_frame_count`, calling `close_upvalues(vm, vm->frames[i].slots)` for each to prevent dangling upvalues.
3. Restore `vm->frame_count = saved_frame_count`.
4. Restore `vm->stack_top = saved_stack_top`.
5. Construct `new_result_err(copy_string(msg, strlen(msg)))`, push it.
6. Set `frame->ip = jump_target`.
7. Return from `runtime_error` without printing (the caller's VM loop continues).

This is not exception unwinding in the traditional sense — it is a controlled non-local jump that restores explicit saved state, costing about 12 lines of C.

`heel` compiles as a deferred block. The compiler tracks a `heel_body` pointer on the current `WoofContext`. After the woof body bytecode and before `OP_WOOF_EXIT`, the heel block's bytecode is emitted. The panic path skips the heel code entirely (it jumps over it via `jump_target`). This is a deliberate trade-off: `heel` is a best-effort cleanup on the normal exit path, not a guaranteed destructor on panic. Guaranteed cleanup on panic requires something like resource-owning breed instances — that is a separate, later feature.

The checker types a `woof` block as `result[T]` where `T` is the type of the body's last expression. A `woof` block with no last expression is a type error.

### D9. `StdlibTypeSig` extension for parameterized return types

The current `StdlibTypeSig.return_type` field is `PepperTypeKind` (a flat enum), which cannot represent `result[int]`. Two new fields are added:

```c
typedef struct {
    const char*    name;
    int            param_count;
    PepperTypeKind param_types[4];
    PepperTypeKind return_type;
    PepperTypeKind return_inner_type; /* non-zero for result[T] / maybe[T] */
    bool           is_constant;
} StdlibTypeSig;
```

All existing entries have `return_inner_type = 0` (zero-initialized, backward-compatible). New entries such as `str.try_int` have `return_type = TYPE_RESULT, return_inner_type = TYPE_INT`. The `check_retrieve` function reads both fields when constructing the checker's `PepperType` for the imported name.

### D10. Stdlib migration strategy: new names alongside old

No existing function signature changes. Every fallible stdlib function gets a companion that returns `result[T]` or `maybe[T]`, named with `try_` prefix for parse/conversion functions and `_result` suffix for IO functions. The originals remain:

- `str.to_int(s)` → returns `int` (unchanged); `str.try_int(s)` → returns `result[int]`
- `str.to_float(s)` → unchanged; `str.try_float(s)` → returns `result[float]`
- `io.read_file(path)` → unchanged; `io.read_file_result(path)` → returns `result[str]`
- `io.write_file(path, content)` → unchanged; `io.write_file_result(path, content)` → returns `result[bool]`
- `dict.get(key, default)` → unchanged (2-arg, returns `V`); `dict.find(key)` → returns `maybe[V]`

Array safe access is a new function, not a replacement: `arr.get(arr, i)` in a new `arr` module returns `maybe[T]`. `MAX_STDLIB_MODULES` in `stdlib.c` is bumped from 8 to 12 to accommodate the `arr` module and future additions.

---

## Surface syntax

### Type annotations

```poodle
let r: result[int]   = ...   # success is int, failure is str
let m: maybe[float]  = ...   # presence is float, absence is nothing
```

### Constructing values

```poodle
let ok_val:  result[int] = good(42)
let err_val: result[int] = bad("number expected")
let some_val: maybe[str] = something("hello")
let none_val: maybe[str] = nothing          # context required; no parens
```

### `snag` propagation

```poodle
fn read_temp(path: str): result[float]
    let raw: str  = io.read_file_result(path) snag   # propagate on error
    let trimmed: str = str.trim(raw)
    fetch str.try_float(trimmed) snag                # propagate on parse error
```

`snag` applied to a non-`result[T]` expression is a compile-time type error. `snag` used inside a function whose return type is not `result[_]` is a compile-time type error.

### `dig/bone` exhaustive destructuring

```poodle
let age_result: result[int] = read_temp("age.txt")
dig age_result:
    bone good(n):
        bark(f"Temperature is {n}")
    bone bad(msg):
        bark(f"Ruh-roh: {msg}")
    else:
        # unreachable, but mandatory under current dig rules
        pass

let score: maybe[int] = scores.find("carol")
dig score:
    bone something(s):
        bark(f"Carol scored {s}")
    bone nothing:
        bark("Carol has no score")
    else:
        pass
```

Both `bone good(n)` and `bone bad(msg)` are required when the subject is `result[T]`. Both `bone something(s)` and `bone nothing` are required when the subject is `maybe[T]`. Missing either is a type error.

### `or else` quick unwrap

```poodle
let score: int = scores.find("carol") or else 0
```

LHS must be `maybe[T]`; RHS must be `T`; result type is `T`. The parser emits `NODE_OR_ELSE` when the `TOKEN_OR` infix rule detects `TOKEN_ELSE` as the immediate next token.

### `woof` scoped panic containment

```poodle
let parse_result: result[int] = woof:
    let s = io.read_file("data.txt")
    str.try_int(str.trim(s)) snag      # panics (e.g. div/0) become bad(msg)

dig parse_result:
    bone good(n):  bark(f"Parsed: {n}")
    bone bad(e):   bark(f"Error: {e}")
    else:          pass

# woof with heel cleanup (best-effort on success path)
let data: result[str] = woof:
    let handle = io.open("log.txt", "r")
    heel:
        io.close(handle)
    io.read(handle)
```

`woof` is usable anywhere an expression is expected. Its type is `result[T]` where `T` is the last expression's type. `heel` is a statement inside the woof body; it introduces a deferred block that runs on the normal-exit path before `OP_WOOF_EXIT`.

### Safe stdlib variants

```poodle
retrieve try_int, try_float from "str"
retrieve read_file_result from "io"
retrieve get as arr_get from "arr"

let age: result[int]    = try_int("25")
let temp: result[float] = try_float("98.6")
let content: result[str] = read_file_result("data.txt")
let val: maybe[int]     = arr_get(nums, 5)
```

---

## Implementation plan

Each step compiles, links, and passes all existing tests before the next step begins.

### Step 1: Lexer — nine new token types

**Files:** `src/lexer/token.h`, `src/lexer/lexer.c`, `src/lexer/token.c`

Add nine entries to the `TokenType` enum between the type-keyword group and the indentation tokens: `TOKEN_RESULT_TYPE`, `TOKEN_MAYBE_TYPE`, `TOKEN_SNAG`, `TOKEN_WOOF`, `TOKEN_HEEL`, `TOKEN_GOOD`, `TOKEN_BAD`, `TOKEN_SOMETHING`, `TOKEN_NOTHING`.

Extend `identifier_type()` in `lexer.c` with trie entries per D4. Extend `token_type_name()` in `token.c` with name strings for the new tokens. Extend `token_is_keyword()` to return `true` for all nine.

**Done when:** `make && make test` passes all 18 test executables. The new tokens lex correctly (new dedicated lexer test cases asserting the nine words produce their respective token types and do not produce `TOKEN_IDENTIFIER`).

### Step 2: AST — new node types, pattern kinds, and type-annotation field

**Files:** `src/parser/ast.h`, `src/parser/ast.c`

Add to `NodeType`: `NODE_SNAG_EXPR`, `NODE_WOOF_BLOCK`, `NODE_HEEL_STMT`, `NODE_OR_ELSE`, `NODE_CONSTRUCTOR_EXPR`.

Add to `BonePatternKind`: `BONE_RESULT_GOOD`, `BONE_RESULT_BAD`, `BONE_MAYBE_SOMETHING`, `BONE_MAYBE_NOTHING`.

Add union fields for the new nodes:
```c
struct { ASTNode* operand; }                                     snag_expr;
struct { ASTNode* body; ASTNode* heel_body; /* nullable */ }     woof_block;
struct { ASTNode* body; }                                        heel_stmt;
struct { ASTNode* maybe_expr; ASTNode* default_expr; }          or_else;
struct { TokenType variant_token; ASTNode* payload; /* nullable */ } constructor_expr;
```

Extend `ast_print()` for the new node types (S-expression debug printing).

**Done when:** all tests still pass; AST struct compiles without warnings; no behavioral change yet.

### Step 3: Parser — parse new constructs into AST

**Files:** `src/parser/parser.c`

1. **Type annotations:** In `parse_type_annotation_inner()`, add cases for `TOKEN_RESULT_TYPE` and `TOKEN_MAYBE_TYPE` that consume `[`, parse inner type, consume `]`, emit `NODE_TYPE_ANNOTATION` with `inner_type` set. Error if `[` is missing: "result type requires inner type: result[T], pup!".

2. **Constructor expressions:** Add prefix rules for `TOKEN_GOOD`, `TOKEN_BAD`, `TOKEN_SOMETHING` that parse `(arg)` and emit `NODE_CONSTRUCTOR_EXPR`. Add a prefix rule for `TOKEN_NOTHING` that emits `NODE_CONSTRUCTOR_EXPR { variant_token=TOKEN_NOTHING, payload=NULL }`.

3. **`snag` postfix:** Add `[TOKEN_SNAG] = { NULL, snag_postfix, PREC_CALL }` to the Pratt table. `snag_postfix` emits `NODE_SNAG_EXPR`.

4. **`or else` operator:** In the infix handler for `TOKEN_OR`, after the precedence gate passes, check `p->current.type == TOKEN_ELSE`. If yes, consume `TOKEN_ELSE`, parse RHS at `PREC_OR + 1`, emit `NODE_OR_ELSE`. Otherwise proceed with existing logical-or binary node.

5. **`woof` block:** Add a prefix rule for `TOKEN_WOOF`. Parse `:`, `TOKEN_NEWLINE`, `TOKEN_INDENT`, then the statement list. While scanning statements, if a statement begins with `TOKEN_HEEL`, consume it, parse its indented body, store as `heel_body` on `NODE_WOOF_BLOCK`. `TOKEN_HEEL` elsewhere in a block is a parser error: "heel can only appear inside a woof block, pup!". This is enforced by the checker, not the parser (parser emits `NODE_HEEL_STMT` unconditionally; checker validates placement in `check_woof_block`).

6. **`dig/bone` variant arms:** In `parse_dig()`, inside the bone-arm dispatch, add: if `TOKEN_GOOD` → `BONE_RESULT_GOOD` with binding; if `TOKEN_BAD` → `BONE_RESULT_BAD` with binding; if `TOKEN_SOMETHING` → `BONE_MAYBE_SOMETHING` with binding; if `TOKEN_NOTHING` → `BONE_MAYBE_NOTHING` with no binding (no parentheses consumed).

**Done when:** All tests pass. New parser tests asserting that `good(42)`, `bad("msg")`, `nothing`, `snag`, `or else`, `woof:...`, `dig x: bone good(n):...` all parse into the correct AST node shapes without parse errors.

### Step 4: Type checker — new kinds, rules, and stdlib sigs

**Files:** `src/checker/checker.h`, `src/checker/checker.c`

1. **Type kind additions:** Add `TYPE_RESULT` and `TYPE_MAYBE` to `PepperTypeKind`. Add union branches. Add static helpers `make_result_type(ok_type)` and `make_maybe_type(elem_type)` that arena-alloc the inner pointer.

2. **`type_name_full`, `type_name`, `types_equal`:** Add branches for `TYPE_RESULT` ("result[int]") and `TYPE_MAYBE` ("maybe[int]"). `types_equal` for `TYPE_RESULT`: kinds must match and `ok_type` must be structurally equal. `TYPE_RESULT` is invariant (no covariance).

3. **`clone_type_malloc` / `free_type_malloc`:** Add `TYPE_RESULT` and `TYPE_MAYBE` cases that malloc/free the `ok_type` / `element_type` pointer. Critical for REPL correctness.

4. **Constructor calls:** In `check_call`, detect `callee->type == NODE_IDENTIFIER && callee->identifier.name.type == TOKEN_GOOD` (and similarly for `TOKEN_BAD`, `TOKEN_SOMETHING`). Apply context-driven type inference (hint). Emit appropriate type or error.

5. **`check_snag`:** Validate operand is `TYPE_RESULT`. Validate enclosing function return is `TYPE_RESULT`. Return `ok_type`.

6. **`check_or_else`:** Validate LHS is `TYPE_MAYBE`. Validate RHS is `LHS.element_type`. Return `element_type`.

7. **`check_dig` extensions:** When subject is `TYPE_RESULT`, require `BONE_RESULT_GOOD` + `BONE_RESULT_BAD`; bind `n` as `ok_type`, bind `msg` as `str`. When subject is `TYPE_MAYBE`, require `BONE_MAYBE_SOMETHING` + `BONE_MAYBE_NOTHING`; bind `v` as `element_type`. Extend the dominant-kind enforcement to exclude these four new kinds from the standard mixed-arm check.

8. **`check_woof_block`:** Type the body's last expression as `T`; return `result[T]`. Validate `NODE_HEEL_STMT` only appears inside a `NODE_WOOF_BLOCK`.

9. **`StdlibTypeSig` and checker registration:** Add `return_inner_type` field to `StdlibTypeSig`. Add entries for `try_int`, `try_float`, `read_file_result`, `write_file_result`, `dict.find`, `arr.get`. Extend `check_retrieve` to construct `TYPE_RESULT` / `TYPE_MAYBE` with inner type when `return_inner_type` is non-zero.

10. **`resolve_type`:** Handle `TOKEN_RESULT_TYPE` and `TOKEN_MAYBE_TYPE` in the type-annotation resolution path, constructing `TYPE_RESULT` / `TYPE_MAYBE` with inner type from `inner_type` child node.

**Done when:** All tests pass. Checker tests asserting: `good(42)` in `result[int]` context types as `result[int]`; `snag` outside a `result`-returning function is a type error; `dig r: bone good(n): ... bone bad(m): ...` type-checks and binds `n` as `int`, `m` as `str`; `carol or else 0` where `carol: maybe[int]` types as `int`.

### Step 5: VM object layer — `ObjVariant`

**Files:** `src/vm/object.h`, `src/vm/object.c`, `src/vm/value.c`

1. Add `OBJ_RESULT`, `OBJ_MAYBE` to `ObjType`. Add `ObjVariant` struct. Add macros and prototypes.

2. Implement `new_result_ok(Value v)`, `new_result_err(ObjString* msg)`, `new_maybe_something(Value v)`, `new_maybe_nothing()`. Each allocates an `ObjVariant`, sets `obj.type`, `obj.ref_count = 1`, inserts into `vm->objects` list.

3. In `obj_release` and `obj_free`: add `OBJ_RESULT` / `OBJ_MAYBE` cases that call `value_release(variant->payload)` and `FREE(ObjVariant, variant)`.

4. In `value_to_string` (`value.c`): add cases to print `good(42)`, `bad("msg")`, `something("hello")`, `nothing`.

5. In `values_equal` (`value.c`): add structural comparison for `OBJ_RESULT` / `OBJ_MAYBE` (same flag, equal payloads).

**Done when:** All tests pass. VM value tests asserting creation, ref-counting, and string representation of `ObjVariant`.

### Step 6: New opcodes and VM struct additions

**Files:** `src/compiler/opcode.h`, `src/vm/vm.h`, `src/vm/vm.c`

1. Add to `OpCode` (after `OP_ARRAY_PUSH`): `OP_RESULT_NEW`, `OP_MAYBE_NEW`, `OP_SNAG`, `OP_OR_ELSE`, `OP_RESULT_CHECK`, `OP_MAYBE_CHECK`, `OP_UNWRAP_VARIANT`, `OP_WOOF_ENTER`, `OP_WOOF_EXIT`.

2. Add to `VM` struct: `WoofFrame woof_stack[WOOF_MAX_STATIC]`, `int woof_count`, `ObjVariant* cached_nothing`, `ObjString* str_find`.

3. In `vm_init`: initialize `woof_count = 0`, create `cached_nothing`, call `obj_retain(cached_nothing)`, intern `str_find`.

4. In `vm_free`: call `obj_release((Obj*)cached_nothing)`.

5. Add entries to `dispatch_table` and implement each handler:
   - `OP_RESULT_NEW[variant]`: pops payload (or uses cached_nothing for variant=1 maybe), calls `new_result_ok/err` or `new_maybe_something/nothing`, pushes.
   - `OP_MAYBE_NEW[variant]`: same as above for maybe path.
   - `OP_SNAG`: if `is_ok`, push payload; else re-push and execute `OP_RETURN` path.
   - `OP_OR_ELSE[hi][lo]`: if `has_value`, pop maybe, push payload, skip over else-expr via jump; else pop maybe, fall through.
   - `OP_RESULT_CHECK[tag]` / `OP_MAYBE_CHECK[tag]`: checks ObjType + flag, pushes bool.
   - `OP_UNWRAP_VARIANT`: pops ObjVariant, pushes payload (retaining it).
   - `OP_WOOF_ENTER`: push `WoofFrame`; the `jump_target` is patch-filled by the compiler.
   - `OP_WOOF_EXIT`: pop `WoofFrame`.

6. Modify `runtime_error()` per D8: check `woof_count > 0`, execute the woof-panic recovery before printing.

7. Add `OP_RESULT_CHECK`, `OP_MAYBE_CHECK`, `OP_UNWRAP_VARIANT`, `OP_WOOF_ENTER`, `OP_WOOF_EXIT` to `debug.c` disassembler.

**Done when:** All tests pass. VM integration test asserting that `good(42)` pushes an `OBJ_RESULT` with `is_ok=true, payload=INT_VAL(42)` and that `OP_SNAG` on a `bad("err")` value causes the enclosing function to return `bad("err")` to its caller.

### Step 7: Compiler — code generation for new nodes

**Files:** `src/compiler/compiler.c`

1. `emit_node` switch: add cases for `NODE_CONSTRUCTOR_EXPR` (emit `OP_RESULT_NEW` or `OP_MAYBE_NEW`), `NODE_SNAG_EXPR` (emit operand then `OP_SNAG`), `NODE_OR_ELSE` (emit LHS, `OP_OR_ELSE` with jump, RHS), `NODE_WOOF_BLOCK` (emit `OP_WOOF_ENTER`, body, optional heel, `OP_WOOF_EXIT`), `NODE_HEEL_STMT` (emit heel body inline — compiler tracks whether inside woof).

2. `emit_dig`: add `BONE_RESULT_GOOD` / `BONE_RESULT_BAD` / `BONE_MAYBE_SOMETHING` / `BONE_MAYBE_NOTHING` cases per the bytecode pattern in D7.

3. `emit_call`: detect `TOKEN_GOOD`, `TOKEN_BAD`, `TOKEN_SOMETHING` in the callee and emit constructor opcodes instead of `OP_CALL`.

4. Woof jump patching: emit `OP_WOOF_ENTER`, record the placeholder for `jump_target` (a 3-byte forward jump using the existing `emit_jump` / `patch_jump` pattern). After the entire woof block (body + heel + `OP_WOOF_EXIT`), patch the jump.

**Done when:** All tests pass. Integration tests for: `good(42)` compiles and executes to `OBJ_RESULT is_ok=true`; `bad("oops")` compiles; `try_int("abc") snag` inside a `result[int]`-returning function propagates to caller; `woof: 1/0` produces `bad("Division by zero")` rather than aborting; `dig r: bone good(n): ... bone bad(m): ...` dispatches correctly at runtime.

### Step 8: Stdlib — new safe-variant native functions

**Files:** `src/stdlib/str_mod.c`, `src/stdlib/io_mod.c`, `src/stdlib/stdlib.c`, `src/stdlib/stdlib.h`

New native functions (each calls `new_result_ok` / `new_result_err` / `new_maybe_something` / `new_maybe_nothing` and returns the result as a `Value` via `OBJ_VAL(variant)`):

- `native_try_int(vm, argc, args)` — parses str to int; returns `result[int]`
- `native_try_float(vm, argc, args)` — parses str to float; returns `result[float]`
- `native_read_file_result(vm, argc, args)` — reads file; returns `result[str]`
- `native_write_file_result(vm, argc, args)` — writes file; returns `result[bool]`

New `arr` module (`src/stdlib/arr_mod.c`):
- `native_arr_get(vm, argc, args)` — bounds-checked array access; returns `maybe[T]`

New `dict.find` method in `invoke_dict_method` in `vm.c`:
- Checks for interned `str_find` in method dispatch; returns `maybe[V]`.

Bump `MAX_STDLIB_MODULES` to 12. Register `arr` module.

**Done when:** All tests pass. Integration tests for all new functions using both `dig/bone` and `snag` propagation.

### Step 9: Tests and documentation

**Files:** `tests/test_integration.c`, `tests/test_checker_expr.c`, `tests/test_vm.c`, and new `.poodle` integration test files

Write test cases covering:
- `result[T]` and `maybe[T]` type checking (correct cases and all error paths)
- `snag` propagation through multiple call levels
- `dig/bone` exhaustive match on `result` and `maybe`
- `or else` with `maybe[T]`
- `woof` containing division by zero, array out of bounds, and native errors
- `heel` cleanup executing on the normal path
- REPL persistence of `result[T]` / `maybe[T]` typed symbols across multiple inputs
- All new stdlib functions

Verify zero regressions: `make test` reports all 18 pre-existing test executables passing.

---

## Risks, compatibility, and open questions

### Backward compatibility

No existing program breaks. The nine new keywords are words that do not appear as identifiers in any `.poodle` file in the repository. All new opcodes are appended after `OP_ARRAY_PUSH` with no renumbering of existing opcodes — the dispatch table index assignments are unchanged. The `StdlibTypeSig` struct extension adds a zero-initialized field that all existing entries leave as zero. The mandatory `else` arm on `dig` is preserved. No existing function signature in `str`, `io`, or `math` changes.

### Runtime risk: `woof` and `close_upvalues`

The most dangerous change is the `woof`-panic recovery path in `runtime_error()`. Missing a `close_upvalues` call for any popped frame would leave open upvalues pointing to freed stack slots — a memory safety bug. Mitigation: the loop from `frame_count - 1` down to `saved_frame_count` must call `close_upvalues(vm, vm->frames[i].slots)` in descending order. This mirrors the logic already in `OP_RETURN` and must be carefully reviewed with AddressSanitizer enabled.

### `OP_SNAG` ref-count correctness

On the ok path: `value_retain(payload)` before releasing the `ObjVariant`. On the err path: the `ObjVariant` moves from its current stack slot to the caller's return position; its `ref_count` is unchanged. The pattern mirrors `OP_INDEX_GET` on arrays.

### `nothing` singleton lifetime

`vm->cached_nothing` must never have its `ref_count` drop to zero during execution. `vm_init` calls `obj_retain` once; every use via `OP_MAYBE_NEW[1]` calls `obj_retain` again; every release of a `maybe[T] = nothing` variable calls `obj_release`. The net invariant holds as long as `vm_free` releases the singleton exactly once. This is straightforward but must be tested explicitly.

### `or else` parse ambiguity

The `TOKEN_OR` infix rule peeks at the next token and consumes `TOKEN_ELSE` only if it matches exactly (by type). The `check_identifier` function in the parser does an exact-length comparison, so `else_handler` (a longer identifier) cannot accidentally match. The real risk is `a or else` with an else-clause of a conditional expression — but `else` as a standalone expression head has no valid parse in Pepper, so the checker will catch any structural problem.

### `StdlibTypeSig` inner type is flat (one level)

The `return_inner_type` field supports `result[int]` and `maybe[str]` but not `result[result[int]]` or `maybe[[int]]`. In practice, no stdlib function returns a doubly-nested parameterized type, so this is sufficient. The limitation is documented.

### Mandatory `else` arm in `dig` on `result`/`maybe`

The `else` arm is unreachable when both `good`/`bad` (or `something`/`nothing`) arms are present. The checker can optionally emit a warning. Making `else` fully optional requires exhaustiveness checking in the parser, which depends on type information; this is deferred to the "exhaustive dig without mandatory else" roadmap item. Until then, users should write `else: pass` as a no-op arm.

### `woof` nesting depth

`WOOF_MAX_STATIC = 32` is a compile-time constant. Recursive functions that contain `woof` blocks can exhaust this in deeply recursive calls. A future improvement allocates `woof_stack` on the heap like `CallFrame* frames`. For now, exceeding the limit is a runtime error rather than silent corruption.

### Effort estimate

Steps 1–4 (lexer, AST, parser, checker) are **large** individually — each touches many switch statements and requires careful extension of the dominant-kind enforcement, type equality, and clone/free paths. Steps 5–7 (VM, opcodes, compiler) are **large** combined, with the `woof` panic recovery being the highest-risk section. Steps 8–9 (stdlib, tests) are **medium**. Total estimate: 6–10 weeks of focused engineering for a single developer who knows the codebase. The sequencing ensures the build stays green at every step.

### Deferred: `result[T, E]` typed fault sets

Theme 1d (typed fault tags via `faults` sets) is explicitly out of scope here. The `StdlibTypeSig` design deliberately uses a single `return_inner_type` field rather than a pointer to a full `PepperType` to keep the change minimal. When typed faults land, the sig table will need to store a heap-allocated `PepperType*` for the return type, and `result[T]` will become the special case of `result[T, str]`.

### Deferred: woof `heel` on panic path

`heel` currently runs only on the normal-exit path. Guaranteed cleanup on panic (like Go's `defer` or Zig's `errdefer`) would require emitting the heel bytecode into the `WoofFrame` as a function pointer and calling it from `runtime_error`. This adds significant complexity and is deferred.

### Open: `nothing` in argument position without annotation

`fetch nothing` inside a `maybe[T]`-returning function works because the return type provides the hint. `f(nothing)` where `f` expects `maybe[int]` also works if the checker propagates the expected type from the function signature. `let m = nothing` without annotation is an error: "nothing requires a surrounding maybe[T] context, pup!". The rule is: `nothing` is valid anywhere the expected type (from a let annotation, function parameter, or fetch return type) is `maybe[_]`.
