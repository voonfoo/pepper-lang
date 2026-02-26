# Phase 11: Matrices - Context

**Gathered:** 2026-02-26
**Status:** Ready for planning

<domain>
## Phase Boundary

Users can create 2D numeric arrays, perform arithmetic on them, and query their dimensions. Matrices store dense float values in flat row-major layout. This phase covers construction, element access, arithmetic operators, transpose, dimension queries, and formatted output. Breed inheritance, iteration, and slicing are out of scope.

</domain>

<decisions>
## Implementation Decisions

### Construction syntax
- Constructor: `Matrix(rows, cols, fill)` — rows and cols required, fill optional (defaults to 0.0)
- Literal syntax: `let m: matrix = [[1, 2], [3, 4]]` — type annotation drives interpretation, nested array literal inferred as matrix from context
- Integer literals auto-coerce to float in matrix context (no need to write `1.0`)
- Convenience constructors: `Matrix.identity(n)` for NxN identity, `Matrix.zeros(r, c)` for zero matrix

### Arithmetic behavior
- `+` and `-`: element-wise addition/subtraction between matrices
- `*`: element-wise multiplication (NOT matrix multiply)
- `.dot(other)`: matrix multiplication (true matmul)
- Scalar broadcasting: `m + 2.0`, `m * 3.0` etc. apply scalar to every element
- All arithmetic returns a NEW matrix — originals unchanged
- Dimension mismatch produces a clear runtime error (type checker only knows `matrix`, not dimensions)

### Method surface
- `m.get(row, col)` — read element
- `m.set(row, col, value)` — mutate in place (for building matrices after construction)
- `m.transpose()` — returns new matrix with rows/columns swapped
- `m.rows()` — returns integer row count
- `m.cols()` — returns integer column count
- `m.dot(other)` — matrix multiplication, returns new matrix
- `m.trace()` — sum of diagonal elements (square matrices)
- `m.determinant()` — determinant of square matrix
- `m1 == m2` — element-wise equality (same dimensions and all elements match)

### Bark output format
- Multi-line grid format with dimension header
- Header line: `matrix(3x3):`
- Each row on its own line with aligned columns and pipe delimiters: `| 1  2 |`
- Smart float formatting: show as integer if whole number (1.0 → 1), otherwise up to 2 decimal places
- Truncate large matrices: show first/last few rows with `...` for matrices beyond a threshold

### Claude's Discretion
- Exact truncation threshold for bark output
- Column alignment algorithm for variable-width numbers
- Error message wording for dimension mismatches
- Determinant algorithm choice (cofactor expansion vs LU decomposition)
- How Matrix.identity and Matrix.zeros are dispatched (static-like methods vs separate functions)

</decisions>

<specifics>
## Specific Ideas

No specific external references — open to standard approaches for matrix display and API conventions.

</specifics>

<deferred>
## Deferred Ideas

None — discussion stayed within phase scope

</deferred>

---

*Phase: 11-matrices*
*Context gathered: 2026-02-26*
