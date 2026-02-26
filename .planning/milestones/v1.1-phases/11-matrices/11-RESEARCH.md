# Phase 11: Matrices - Research

**Researched:** 2026-02-26
**Domain:** 2D numeric array (matrix) type for a bytecode-compiled language
**Confidence:** HIGH

## Summary

Phase 11 adds a `matrix` type to Pepper: a heap-allocated 2D numeric array storing dense `float` values in flat row-major layout. The implementation follows established codebase patterns for new object types -- ObjMatrix joins the ObjArray/ObjDict/ObjSet/ObjTuple family with the same lifecycle (new_matrix allocation, obj_release element cleanup, obj_free memory deallocation).

The primary challenge is that matrices need **arithmetic operator overloading** (binary `+`, `-`, `*` on OBJ_MATRIX values), which no existing container type supports -- currently OP_ADD/OP_SUBTRACT/OP_MULTIPLY only handle int+int, float+float, and str+str. The VM dispatch for these opcodes needs new OBJ_MATRIX branches. Scalar broadcasting (matrix + scalar, matrix * scalar) adds further cases. Additionally, Matrix construction (`Matrix(rows, cols)`) needs a new pattern since it is neither a breed constructor nor a regular function -- it will be handled as a built-in constructor recognized by the checker and compiled to a dedicated opcode.

The matrix literal syntax `let m: matrix = [[1, 2], [3, 4]]` requires the checker to recognize nested array literals in matrix context and the compiler to emit flattened initialization. Convenience constructors `Matrix.identity(n)` and `Matrix.zeros(r, c)` use a static-method-like dispatch pattern that does not yet exist in the codebase.

**Primary recommendation:** Implement in three phases: (1) runtime object + constructor opcode + basic methods, (2) arithmetic operators + scalar broadcasting + equality, (3) literal syntax + convenience constructors + bark output.

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions
- Constructor: `Matrix(rows, cols, fill)` -- rows and cols required, fill optional (defaults to 0.0)
- Literal syntax: `let m: matrix = [[1, 2], [3, 4]]` -- type annotation drives interpretation, nested array literal inferred as matrix from context
- Integer literals auto-coerce to float in matrix context (no need to write `1.0`)
- Convenience constructors: `Matrix.identity(n)` for NxN identity, `Matrix.zeros(r, c)` for zero matrix
- `+` and `-`: element-wise addition/subtraction between matrices
- `*`: element-wise multiplication (NOT matrix multiply)
- `.dot(other)`: matrix multiplication (true matmul)
- Scalar broadcasting: `m + 2.0`, `m * 3.0` etc. apply scalar to every element
- All arithmetic returns a NEW matrix -- originals unchanged
- Dimension mismatch produces a clear runtime error (type checker only knows `matrix`, not dimensions)
- `m.get(row, col)` -- read element
- `m.set(row, col, value)` -- mutate in place
- `m.transpose()` -- returns new matrix with rows/columns swapped
- `m.rows()` -- returns integer row count
- `m.cols()` -- returns integer column count
- `m.dot(other)` -- matrix multiplication, returns new matrix
- `m.trace()` -- sum of diagonal elements (square matrices)
- `m.determinant()` -- determinant of square matrix
- `m1 == m2` -- element-wise equality (same dimensions and all elements match)
- Bark output: multi-line grid format with dimension header (`matrix(3x3):`), aligned columns with pipe delimiters

### Claude's Discretion
- Exact truncation threshold for bark output
- Column alignment algorithm for variable-width numbers
- Error message wording for dimension mismatches
- Determinant algorithm choice (cofactor expansion vs LU decomposition)
- How Matrix.identity and Matrix.zeros are dispatched (static-like methods vs separate functions)

### Deferred Ideas (OUT OF SCOPE)
None -- discussion stayed within phase scope
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|-----------------|
| MATR-01 | User can create matrices with constructor syntax specifying rows and cols | ObjMatrix struct + OP_MATRIX_NEW opcode + `Matrix(rows, cols, fill)` checker/compiler support |
| MATR-02 | User can access elements with `m.get(row, col)` and set with `m.set(row, col, value)` | invoke_matrix_method VM dispatcher with get/set/rows/cols/transpose/dot/trace/determinant |
| MATR-03 | User can perform element-wise arithmetic (`+`, `-`, `*`) and matrix multiplication | OP_ADD/OP_SUBTRACT/OP_MULTIPLY VM branches for OBJ_MATRIX + .dot() method + scalar broadcasting |
| MATR-04 | User can transpose matrices and query dimensions with `m.rows()`, `m.cols()` | Methods in invoke_matrix_method: transpose returns new ObjMatrix, rows/cols return INT_VAL |
| MATR-05 | Matrices store dense float values in flat row-major layout | ObjMatrix: int rows, int cols, double* data (single contiguous allocation) |
| MATR-06 | Matrices support `bark()` with formatted row/column output | value_print + value_to_string OBJ_MATRIX cases with aligned pipe-delimited grid format |
</phase_requirements>

## Standard Stack

This phase is entirely internal to the Pepper compiler/VM (C codebase). No external libraries are needed.

### Core
| Component | Location | Purpose | Why Standard |
|-----------|----------|---------|--------------|
| ObjMatrix | `src/vm/object.h` / `object.c` | Runtime matrix object | Follows ObjArray/ObjTuple pattern for heap objects |
| TYPE_MATRIX | `src/checker/checker.h` | Type checker representation | Follows TYPE_ARRAY/TYPE_DICT/TYPE_SET pattern |
| TOKEN_MATRIX_TYPE | `src/lexer/token.h` / `lexer.c` | Lexer keyword `matrix` | Follows TOKEN_DICT_TYPE/TOKEN_SET_TYPE pattern |
| OP_MATRIX_NEW | `src/compiler/opcode.h` | VM opcode for matrix construction | Follows OP_ARRAY_NEW/OP_TUPLE_NEW pattern |
| invoke_matrix_method | `src/vm/vm.c` | Method dispatch for matrix objects | Follows invoke_array_method/invoke_tuple_method pattern |

### Alternatives Considered
| Instead of | Could Use | Tradeoff |
|------------|-----------|----------|
| Flat `double*` array | DynArray of Value | DynArray adds per-element tagging overhead; flat double* is 2x more memory-efficient for dense numeric data |
| OP_MATRIX_NEW opcode | OP_CALL to native function | Opcode is simpler, avoids native function scaffolding; consistent with OP_ARRAY_NEW pattern |
| `matrix` as keyword | `matrix` as breed | Would require breed constructor with special internals; keyword is cleaner since matrix is a primitive container type |

## Architecture Patterns

### Pattern 1: New Object Type Lifecycle
**What:** Every new heap-allocated type follows the same lifecycle pattern in this codebase.
**When to use:** Adding ObjMatrix.
**Source:** Verified from ObjTuple and ObjArray implementations.

**Steps:**
1. **Define struct** in `object.h`: `ObjMatrix { Obj obj; int rows; int cols; double* data; }`
2. **Add OBJ_MATRIX** to `ObjType` enum in `object.h`
3. **Add macros**: `IS_MATRIX(value)`, `AS_MATRIX(value)` in `object.h`
4. **Add constructor** `new_matrix(int rows, int cols)` in `object.c` -- allocates struct + data, sets ref_count=1, adds to objects list
5. **Add to obj_free** in `object.c`: `case OBJ_MATRIX: FREE(matrix->data); FREE(matrix);`
6. **No obj_release cleanup needed** -- matrix data is `double*` (no ref-counted Values inside)
7. **Add to value_print** in `value.c`: `case OBJ_MATRIX:` with bark format
8. **Add to value_to_string** in `value.c`: `case OBJ_MATRIX:` for f-string interpolation
9. **Add to values_equal** in `value.c`: `case OBJ_MATRIX:` for structural equality

### Pattern 2: Type Checker Integration
**What:** Adding TYPE_MATRIX to the checker's type system.
**Source:** Verified from TYPE_TUPLE and TYPE_SET implementations.

**Steps:**
1. **Add TYPE_MATRIX** to `PepperTypeKind` enum in `checker.h`
2. **Add static const** `TYPE_MATRIX_VAL = { TYPE_MATRIX, {{0}} }` (simple type, no inner types)
3. **Add TOKEN_MATRIX_TYPE** to `token.h` enum and lexer trie (`case 'm':` branch, disambiguate from `mut`)
4. **Add to resolve_type**: `case TOKEN_MATRIX_TYPE: return TYPE_MATRIX_VAL;`
5. **Add to type_name**: `case TYPE_MATRIX: return "matrix";`
6. **Add to type_name_full**: `case TYPE_MATRIX: return "matrix";`
7. **Add to check_binary**: allow `+`, `-`, `*` with both operands TYPE_MATRIX (returns TYPE_MATRIX); allow matrix+float, float+matrix for scalar broadcasting
8. **Add to check_method_call**: `if (recv_type.kind == TYPE_MATRIX)` block with get/set/rows/cols/transpose/dot/trace/determinant

### Pattern 3: Constructor as Opcode
**What:** Matrix construction uses a dedicated opcode, similar to OP_ARRAY_NEW.
**Source:** Verified from OP_TUPLE_NEW and OP_ARRAY_NEW patterns.

The checker recognizes `Matrix(rows, cols)` or `Matrix(rows, cols, fill)` as a built-in constructor call (not a breed, not a user function). The compiler emits the argument expressions followed by `OP_MATRIX_NEW` with an operand byte indicating arg count (2 or 3). The VM pops args and calls `new_matrix()`.

### Pattern 4: Operator Overloading in VM
**What:** Extending OP_ADD/OP_SUBTRACT/OP_MULTIPLY to handle matrix operands.
**Source:** Verified from existing OP_ADD implementation (int+int, float+float, str+str).

```c
case OP_ADD: {
    Value b = pop(vm);
    Value a = pop(vm);
    // ... existing int/float/str cases ...
    // NEW: matrix + matrix (element-wise)
    if (IS_MATRIX(a) && IS_MATRIX(b)) {
        ObjMatrix* ma = AS_MATRIX(a);
        ObjMatrix* mb = AS_MATRIX(b);
        if (ma->rows != mb->rows || ma->cols != mb->cols) {
            runtime_error(vm, "dimension mismatch...");
            return INTERPRET_RUNTIME_ERROR;
        }
        ObjMatrix* result = new_matrix(ma->rows, ma->cols);
        for (int i = 0; i < ma->rows * ma->cols; i++) {
            result->data[i] = ma->data[i] + mb->data[i];
        }
        push(vm, OBJ_VAL(result));
    }
    // NEW: matrix + float (scalar broadcast)
    else if (IS_MATRIX(a) && IS_FLOAT(b)) { ... }
    else if (IS_FLOAT(a) && IS_MATRIX(b)) { ... }
    // NEW: matrix + int (auto-coerce int to float for scalar broadcast)
    else if (IS_MATRIX(a) && IS_INT(b)) { ... }
    else if (IS_INT(a) && IS_MATRIX(b)) { ... }
}
```

### Pattern 5: Matrix Literal Syntax
**What:** `let m: matrix = [[1, 2], [3, 4]]` -- nested array literal interpreted as matrix when type annotation is `matrix`.
**Source:** Follows the existing pattern where type annotations drive interpretation (e.g., empty `{}` becomes dict when annotated `dict[K,V]`).

The checker, when it sees an array literal with expected type TYPE_MATRIX, validates:
- All elements are array literals (rows)
- All rows have the same length (column count)
- All innermost elements are int or float (int auto-coerced)

The compiler, when emitting an array literal in matrix context, flattens the nested elements and emits `OP_MATRIX_NEW` with rows and cols encoded.

### Pattern 6: Static-Method-Like Constructors
**What:** `Matrix.identity(n)` and `Matrix.zeros(r, c)` need a dispatch mechanism for "static methods" on a type name rather than an instance.
**Source:** No existing pattern -- this is new to the codebase.

**Recommended approach:** Treat `Matrix` as a special identifier in the checker. When the checker sees `NODE_MEMBER` with receiver being the identifier `Matrix`, and the member being `identity` or `zeros`, it validates the call and returns TYPE_MATRIX. The compiler emits arguments followed by a dedicated opcode variant (e.g., `OP_MATRIX_NEW` with a flag byte distinguishing regular/identity/zeros). This avoids needing a real "Matrix object" on the stack.

**Alternative:** Register `Matrix_identity` and `Matrix_zeros` as global native functions. Simpler but loses the `Matrix.method()` syntax.

### Anti-Patterns to Avoid
- **Storing Values instead of doubles:** The matrix data should be `double*`, not `Value*`. Matrices are numerics-only; using tagged Values would double memory usage and add branching to every arithmetic operation.
- **Using DynArray for matrix data:** DynArray has dynamic resizing which matrices don't need. Use a flat `malloc(rows * cols * sizeof(double))` allocation.
- **Dimension-aware type checker:** The checker knows `TYPE_MATRIX` but NOT dimensions. Dimension checking happens at runtime only. Attempting compile-time dimension tracking would require dependent types -- far too complex.
- **Modifying matrix size after creation:** Matrices are fixed-size. No resize/reshape operations. The `rows` and `cols` fields are set at construction and never change.

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| Row-major indexing | Custom index math everywhere | `data[row * cols + col]` macro/inline | Consistent indexing formula used once, avoids off-by-one bugs |
| Determinant computation | Naive recursive cofactor expansion for large matrices | Cofactor expansion for small matrices (n <= 4), LU decomposition for larger | Cofactor is O(n!) -- fine for 2x2, 3x3, 4x4 but catastrophic for larger |
| Float formatting for bark | Manual string formatting | `snprintf` with careful format string (`"%.gf"` patterns) | Standard library handles edge cases (NaN, Inf, precision) |

**Key insight:** Matrix arithmetic is mathematically well-defined with no edge cases beyond dimension validation. The real complexity is in the integration plumbing (lexer, parser, checker, compiler, VM, debug) not the math.

## Common Pitfalls

### Pitfall 1: Ref-Counting for Matrix Data
**What goes wrong:** Adding matrix element release to obj_release like other containers.
**Why it happens:** Following the ObjArray pattern of releasing contained Values.
**How to avoid:** Matrix data is `double*`, not `Value*`. There are NO heap-allocated Values inside a matrix. The obj_release function needs NO special handling for OBJ_MATRIX -- just let it fall through to obj_free which frees `data` and the struct. Only add to the linked-list removal code path.
**Warning signs:** Adding `value_release` calls inside matrix cleanup code.

### Pitfall 2: Integer Auto-Coercion in Matrix Context
**What goes wrong:** Type checker rejects `Matrix(3, 3, 1)` because `1` is TYPE_INT not TYPE_FLOAT.
**Why it happens:** The checker normally requires matching types. Matrix construction and literal syntax need special coercion rules.
**How to avoid:** In the checker's Matrix constructor handling and matrix literal checking, accept TYPE_INT where TYPE_FLOAT is expected and note the coercion. In the VM, convert INT_VAL to double when populating matrix data.
**Warning signs:** Tests like `let m: matrix = [[1, 2], [3, 4]]` failing with type errors.

### Pitfall 3: Scalar Broadcasting Operand Order
**What goes wrong:** Only handling `matrix + scalar` but not `scalar + matrix`.
**Why it happens:** Adding the matrix case only after the "both operands are matrix" check.
**How to avoid:** Explicitly handle all four cases in each arithmetic opcode: matrix+matrix, matrix+float, float+matrix, matrix+int, int+matrix.
**Warning signs:** `2.0 * m` works but `m * 2.0` doesn't (or vice versa).

### Pitfall 4: Matrix Literal Row Length Validation
**What goes wrong:** `let m: matrix = [[1, 2], [3]]` silently creates a malformed matrix.
**Why it happens:** Not validating that all inner arrays have the same length.
**How to avoid:** The checker must validate all rows in a matrix literal have identical element count. Runtime error if nested array literal rows differ in length.
**Warning signs:** Segfault when accessing `m.get(1, 1)` on a ragged matrix.

### Pitfall 5: Determinant Performance
**What goes wrong:** Naive cofactor expansion runs in O(n!) time, making `m.determinant()` on a 10x10 matrix take minutes.
**Why it happens:** Using the simplest recursive algorithm without thinking about size.
**How to avoid:** Use cofactor expansion for n <= 4 (fast, simple, no allocation). For n > 4, implement LU decomposition (O(n^3)). Or simply cap determinant at n <= 10 and error for larger.
**Warning signs:** Determinant tests passing for 2x2 and 3x3 but hanging for larger matrices.

### Pitfall 6: Bark Output Column Alignment
**What goes wrong:** Numbers with different widths produce misaligned columns.
**Why it happens:** Not pre-computing column widths before formatting.
**How to avoid:** Two-pass formatting: first pass determines max width per column, second pass formats with padding. Smart float display: whole numbers show as integers (1.0 -> "1"), others show up to 2 decimal places.
**Warning signs:** Bark output looks messy with mixed integer and float values.

### Pitfall 7: Token Ambiguity with 'mut'
**What goes wrong:** Adding `matrix` keyword conflicts with existing `m` -> `mut` trie branch.
**Why it happens:** The lexer trie starts with `case 'm': return check_keyword(s, 1, 2, "ut", TOKEN_MUT);` which short-circuits all other 'm' words.
**How to avoid:** Restructure the `case 'm':` branch to switch on `s->start[1]`: `'u'` -> check_keyword for "mut", `'a'` -> check_keyword for "matrix". This follows the pattern used for `case 's':` which already handles `set`, `sit`, `sniff`, `stay`, `str`.
**Warning signs:** `matrix` being lexed as TOKEN_IDENTIFIER instead of TOKEN_MATRIX_TYPE.

## Code Examples

### ObjMatrix Struct Definition
```c
// In object.h
typedef struct {
    Obj obj;            /* Base object (must be first field) */
    int rows;           /* Number of rows */
    int cols;           /* Number of columns */
    double* data;       /* Flat row-major data: data[row * cols + col] */
} ObjMatrix;

#define IS_MATRIX(value)  (IS_OBJ(value) && OBJ_TYPE(value) == OBJ_MATRIX)
#define AS_MATRIX(value)  ((ObjMatrix*)AS_OBJ(value))

/* Allocate a new ObjMatrix with given dimensions, filled with fill_value. */
ObjMatrix* new_matrix(int rows, int cols, double fill_value);
```

### Matrix Constructor Allocation
```c
// In object.c
ObjMatrix* new_matrix(int rows, int cols, double fill_value) {
    ObjMatrix* matrix = ALLOC(ObjMatrix, 1);
    if (matrix == NULL) return NULL;

    matrix->obj.type = OBJ_MATRIX;
    matrix->obj.ref_count = 1;
    matrix->obj.next = objects;
    objects = (Obj*)matrix;

    matrix->rows = rows;
    matrix->cols = cols;
    matrix->data = ALLOC(double, rows * cols);
    for (int i = 0; i < rows * cols; i++) {
        matrix->data[i] = fill_value;
    }

    return matrix;
}
```

### VM Method Dispatch Pattern
```c
// In vm.c
static InterpretResult invoke_matrix_method(VM* vm, ObjString* method_name, uint8_t arg_count) {
    Value receiver = peek(vm, arg_count);
    ObjMatrix* matrix = AS_MATRIX(receiver);

    /* rows() -> int */
    if (method_name->length == 4 && memcmp(method_name->chars, "rows", 4) == 0) {
        if (arg_count != 0) {
            runtime_error(vm, "rows() takes no arguments, pup!");
            return INTERPRET_RUNTIME_ERROR;
        }
        pop(vm);
        push(vm, INT_VAL(matrix->rows));
        return INTERPRET_OK;
    }

    /* get(row, col) -> float */
    if (method_name->length == 3 && memcmp(method_name->chars, "get", 3) == 0) {
        if (arg_count != 2) {
            runtime_error(vm, "get() takes exactly 2 arguments (row, col), pup!");
            return INTERPRET_RUNTIME_ERROR;
        }
        Value col_val = peek(vm, 0);
        Value row_val = peek(vm, 1);
        // ... bounds check, index, push FLOAT_VAL ...
    }
    // ... other methods ...
}
```

### Checker Binary Operator Extension
```c
// In checker.c check_binary(), within TOKEN_PLUS/TOKEN_MINUS/TOKEN_STAR cases:
/* Matrix element-wise arithmetic */
if (left_type.kind == TYPE_MATRIX && right_type.kind == TYPE_MATRIX)
    return TYPE_MATRIX_VAL;
/* Matrix scalar broadcasting */
if (left_type.kind == TYPE_MATRIX &&
    (right_type.kind == TYPE_FLOAT || right_type.kind == TYPE_INT))
    return TYPE_MATRIX_VAL;
if ((left_type.kind == TYPE_FLOAT || left_type.kind == TYPE_INT) &&
    right_type.kind == TYPE_MATRIX)
    return TYPE_MATRIX_VAL;
```

### Bark Output Format
```
matrix(3x3):
| 1     2     3  |
| 4     5     6  |
| 7     8     9  |
```

Smart float formatting: whole numbers display without decimal (1.0 -> "1"), others up to 2 decimal places (3.14159 -> "3.14"). Two-pass: compute max column width, then format with right-alignment.

Truncation recommendation: matrices larger than 8x8 show first 3 and last 3 rows/cols with `...` separator. Threshold of 8 is reasonable -- fits in terminal width.

### Determinant Algorithm
For determinant, use **cofactor expansion** (Laplace expansion):
- **2x2:** `ad - bc` (direct formula)
- **3x3:** Sarrus' rule or cofactor expansion along first row
- **4x4 and above:** Recursive cofactor expansion

Cofactor expansion is O(n!) but perfectly acceptable for matrices up to ~10x10 (the practical limit for a teaching language). For v1.1, cap determinant at matrices up to 10x10 and return a runtime error for larger. LU decomposition can be added in v2 if needed.

```c
static double matrix_determinant(double* data, int n, int stride) {
    if (n == 1) return data[0];
    if (n == 2) return data[0] * data[stride + 1] - data[1] * data[stride];

    double det = 0.0;
    double* minor = ALLOC(double, (n-1) * (n-1));
    for (int col = 0; col < n; col++) {
        // Build minor matrix excluding row 0 and column col
        // ... fill minor ...
        double cofactor = ((col % 2 == 0) ? 1.0 : -1.0) * data[col];
        det += cofactor * matrix_determinant(minor, n-1, n-1);
    }
    FREE(minor);
    return det;
}
```

## Open Questions

1. **Matrix.identity / Matrix.zeros dispatch**
   - What we know: These need to look like static method calls on the `Matrix` type name
   - What's unclear: Whether to use a new dispatch mechanism or register as global functions
   - Recommendation: Treat `Matrix` as a special identifier in the checker. When `Matrix.identity(n)` or `Matrix.zeros(r, c)` is seen, the checker validates and returns TYPE_MATRIX. The compiler emits args + OP_MATRIX_NEW with a flag byte (0=regular, 1=identity, 2=zeros). This avoids needing a first-class "Matrix object" and keeps it simple. Alternative: register `Matrix_identity(n)` and `Matrix_zeros(r, c)` as global native functions -- simpler to implement but loses the dot-call syntax.

2. **Matrix literal compilation strategy**
   - What we know: `let m: matrix = [[1, 2], [3, 4]]` should create a matrix
   - What's unclear: How to thread the type context from the checker to the compiler so the compiler knows to emit OP_MATRIX_NEW instead of nested OP_ARRAY_NEW
   - Recommendation: The compiler can check if a variable declaration has a `matrix` type annotation. When emitting an array literal whose parent var_decl has matrix type, flatten the nested elements, emit them as constants, then emit `OP_MATRIX_NEW` with rows and cols operands. This requires the compiler to inspect the type annotation node. Alternatively, always emit nested OP_ARRAY_NEW and have OP_MATRIX_NEW accept a nested array on the stack -- but this is wasteful.

3. **Value release lifecycle for matrices**
   - What we know: ObjMatrix data is `double*`, not `Value*`
   - What's unclear: Whether any integration points assume all OBJ_* types contain Values
   - Recommendation: Audit all `switch (obj->type)` cases in obj_release. Matrix needs NO contained-value release in obj_release (unlike arrays/dicts/sets/tuples). Just ensure the linked-list removal happens correctly. In obj_free, free `data` then free the struct.

## Sources

### Primary (HIGH confidence)
- Direct codebase analysis of `src/vm/object.h`, `src/vm/object.c`, `src/vm/value.c`, `src/vm/vm.c`, `src/checker/checker.h`, `src/checker/checker.c`, `src/compiler/compiler.c`, `src/compiler/opcode.h`, `src/lexer/token.h`, `src/lexer/lexer.c`, `src/parser/parser.c`, `src/parser/ast.h`, `src/debug/debug.c`
- All patterns verified from existing implementations (ObjArray, ObjDict, ObjSet, ObjTuple)

### Secondary (MEDIUM confidence)
- Matrix arithmetic algorithms are standard linear algebra (well-established mathematical domain)
- Cofactor expansion performance characteristics are well-known computer science

## Metadata

**Confidence breakdown:**
- Standard stack: HIGH -- purely internal codebase extension, all patterns verified from existing code
- Architecture: HIGH -- follows established ObjType lifecycle and VM dispatch patterns exactly
- Pitfalls: HIGH -- identified from direct code analysis, not speculation

**Research date:** 2026-02-26
**Valid until:** Indefinite (internal codebase patterns, no external dependencies)
