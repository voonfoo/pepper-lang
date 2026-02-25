# Domain Pitfalls

**Domain:** Adding compound data structures, pattern matching, default parameters, and breed inheritance to an existing C bytecode compiler and VM
**Project:** Pepper v1.1 -- Language Completeness milestone
**Researched:** 2026-02-26
**Confidence:** HIGH (Pepper codebase fully inspected; pitfalls verified against Crafting Interpreters, Maranget's pattern matching research, CPython GC design docs, and interpreter implementation guides)

**Context:** Pepper v1.0 ships with a working pipeline (lexer -> parser -> type checker -> compiler -> VM) in ~21k lines of C. The existing architecture uses: tagged union Values (`VAL_BOOL`, `VAL_INT`, `VAL_FLOAT`, `VAL_OBJ`), reference counting for heap objects via `Obj` base struct, FNV-1a hashed `Table` with string keys and `void*` values, `ObjClass`/`ObjInstance` with `Table`-based method and field storage, and an AST-walking bytecode compiler with no IR. All pitfalls below are specific to adding v1.1 features to THIS existing architecture.

---

## Critical Pitfalls

Mistakes that cause rewrites, memory corruption, or architectural dead ends when adding these features.

---

### Pitfall 1: Reusing the Existing Table for Dictionary Without Generalizing Key Types

**What goes wrong:**
Pepper's `Table` (in `src/common/table.h`) only supports `const char*` keys. Attempting to build user-facing dictionaries on top of this table means dictionaries can only have string keys, or the developer must hack around the limitation by serializing non-string keys to strings (e.g., converting `int` keys to their string representation before hashing). This serialization approach is fragile, slow, and breaks equality semantics: `{1: "a"}` would require converting `1` to `"1"` internally, and two integers that are equal might produce different serializations.

**Why it happens:**
The existing Table was designed for internal interpreter use (globals, methods, fields, interning) where keys are always `ObjString*` or `const char*`. Developers reuse it because "it already works" rather than designing a proper Value-keyed hash table. This is the single most common mistake in clox-derived language implementations when adding dictionaries.

**Consequences:**
- Dictionaries limited to string keys only (unacceptable for a general-purpose language)
- Or: serialization-based hacks that break `values_equal()` semantics and cost O(n) per lookup on key conversion
- Or: a complete rewrite of the Table mid-project when the limitation becomes clear

**Prevention:**
Build a new `ValueTable` (or `DictTable`) that stores `Value` keys and `Value` values directly. This requires:
1. A `value_hash(Value v)` function that produces `uint32_t` for all hashable Value types (int, float, bool, string). Leverage `ObjString.hash` for strings; for ints, use a mixing function on the 64-bit integer; for bools, use 0/1; for floats, hash the bit pattern (with special handling for -0.0 == +0.0 and NaN).
2. Entries that store `Value key` and `Value value` instead of `const char* key` and `void* value`.
3. A clear definition of which types are hashable. Mutable containers (arrays, dicts, sets, instances) should NOT be hashable -- this matches Python's semantics and avoids the "mutate a key after insertion" pitfall.
4. Keep the existing `Table` for internal use (it is optimized for interned strings). The new `ValueTable` is for user-facing dictionaries and sets only.

**Detection:**
- If you find yourself calling `value_to_string()` before inserting into a Table, you have this pitfall
- If dictionary key lookup performance degrades with non-string keys, you have this pitfall

**Phase to address:**
Dictionaries phase. Design and implement `ValueTable` BEFORE starting dictionary opcodes.

---

### Pitfall 2: Reference Counting Cycles in Nested Containers

**What goes wrong:**
Pepper uses reference counting (`obj_retain`/`obj_release` in `src/vm/object.c`) with no cycle detection. Dictionaries, sets, and arrays that contain other dictionaries, sets, or arrays create potential reference cycles. Even with Pepper's static typing (which prevents the `a = {}; a["self"] = a` pattern in many cases), cycles can still form through breed instances: an instance field holds a dictionary that holds a reference to the instance.

**Why it happens:**
v1.0's ref counting works because the object graph was simple: strings are immutable/interned, arrays hold only primitives or strings, instances hold primitives via the `Table`. Once dictionaries and sets can hold `Value` objects that are themselves containers, the object graph can form cycles. The `obj_release` function walks the linked list to remove objects, but never detects cycles -- objects in a cycle have ref_count > 0 forever.

**Consequences:**
- Memory leaks proportional to the number of cross-referencing containers created during program execution
- For long-running Pepper programs, memory usage grows without bound
- No way to detect the leak from within Pepper (no gc module, no weak references)

**Prevention:**
Accept this limitation for v1.1 and document it explicitly. The PROJECT.md already says "Tracing garbage collector -- ref counting sufficient; manual free where needed" in Out of Scope. Specific mitigations:
1. **Document the limitation**: "Circular references between containers will leak memory. Avoid storing containers that reference each other."
2. **Design container obj_free correctly**: When freeing an `ObjDict`, iterate its entries and `obj_release` each Value that is an Obj. Same for `ObjSet` and `ObjTuple`. This ensures non-cyclic container trees are freed correctly.
3. **Test non-cyclic nesting explicitly**: `{1: [1, 2, 3]}` must free the inner array when the dict is freed.
4. **Make tuples immutable at the VM level**: Since tuples cannot be mutated after creation, a tuple containing only immutable types (int, float, bool, str, other tuples) can never participate in a cycle. Enforce this in the compiler.
5. **Reserve space for future cycle detection**: Add a `gc_flags` field to the `Obj` base struct now (even if unused) so a future cycle collector can mark/sweep without changing every Obj subtype.

**Detection:**
- ASan reports "still reachable" memory at exit when programs create cross-referencing containers
- Run test programs that create nested containers and verify memory is fully freed

**Phase to address:**
Must be addressed when implementing the FIRST container type (dictionaries). The `obj_free` cascade logic must be correct from day one.

---

### Pitfall 3: Forgetting to Retain/Release Values Inside Container Operations

**What goes wrong:**
Every container operation that stores, replaces, or removes a Value must properly adjust reference counts. Inserting a string into a dictionary must `obj_retain` it. Overwriting a key's value must `obj_release` the old value and `obj_retain` the new one. Removing an entry must `obj_release` both the key and the value. Missing any single retain/release causes either use-after-free (crash) or memory leaks.

**Why it happens:**
The current `Table` stores `void*` values and does NOT manage reference counts -- it is the caller's responsibility. This is fine for internal tables where the VM manages lifetimes explicitly (e.g., method closures are kept alive by the class object). But user-facing containers receive arbitrary Values from Pepper programs, and the container must own references to everything it stores. The existing `ObjArray` has the same problem -- `ARRAY_PUSH` stores a `Value` but does not retain it.

**Consequences:**
- Use-after-free: A string stored in a dict gets freed because its external ref count drops to 0, but the dict still holds a dangling pointer
- Double-free: Container frees a value that was already freed by another path
- Leaks: Container never releases values it holds, so they persist forever

**Prevention:**
1. Establish a clear ownership rule: **Containers own their contents.** Inserting a Value into a container calls `obj_retain` on it (if it is an Obj). Removing a Value calls `obj_release`.
2. For `ObjDict`: retain key and value on insert; release old value on overwrite; release key and value on delete; release all keys and values in `obj_free`.
3. For `ObjSet`: retain element on insert; release element on delete; release all elements in `obj_free`.
4. For `ObjTuple`: retain all elements at creation; release all elements in `obj_free`. No mutation means no insert/delete/overwrite paths.
5. For `ObjArray` (existing): audit the current code -- it likely does NOT retain elements. If arrays can hold strings or instances, this is already a latent bug. Fix it as part of v1.1.
6. For `ObjMatrix`: elements are `float` (primitive) -- no retain/release needed. This makes matrices the easiest container to implement correctly.

**Detection:**
- Run test suite under ASan with programs that insert, overwrite, and delete container entries containing strings and instances
- Add a debug mode that prints retain/release operations to stderr

**Phase to address:**
Must be designed before implementing ANY container. Write a `value_retain(Value v)` / `value_release(Value v)` helper that checks `IS_OBJ(v)` and calls `obj_retain`/`obj_release`, and use it consistently in all container operations.

---

### Pitfall 4: Type System Complexity Explosion With Compound Types

**What goes wrong:**
The current `PepperType` union in `src/checker/checker.h` has cases for `TYPE_ARRAY` (with one `element_type`) and `TYPE_BREED` (with a name). Adding dict, set, tuple, and matrix requires new type kinds with varying numbers of inner types: `{str: int}` has two type parameters, `(int, str, bool)` has N type parameters, `[[float]]` is a specialized type. The `types_equal` function, `type_name_full` display function, and every place that switches on `PepperTypeKind` must be updated -- and the combinatorial explosion of compound types (`{str: [int]}`, `({str: int}, bool)`, `[{str: (int, float)}]`) makes testing exponentially harder.

**Why it happens:**
The type system was designed for simple types (int, float, bool, str) plus one compound type (arrays). Each new compound type adds a branch to every type-handling function, and compound types containing other compound types create recursive complexity. The `PepperType` union already uses named inner structs (`array`, `breed`, `function`) -- adding `dict`, `set`, `tuple`, and `matrix` fields bloats this union and increases the risk of accessing the wrong union member.

**Consequences:**
- Crashes when `types_equal` recurses into a dict's value type that is itself a tuple containing arrays
- Incorrect type error messages: `type_name_full` uses a 256-byte static buffer that overflows for deeply nested compound types
- Combinatorial explosion of test cases needed to verify type checking
- Memory leaks in arena-allocated compound types if `clone_type` does not handle new variants

**Prevention:**
1. **Add type kinds incrementally**: `TYPE_DICT` (key_type + value_type), `TYPE_SET` (element_type), `TYPE_TUPLE` (element_types array + count), `TYPE_MATRIX` (no inner type -- always float).
2. **Fix `type_name_full` first**: Replace the 256-byte static buffer with a `StringBuffer` that grows dynamically. This prevents buffer overflow for nested types like `{str: [(int, float)]}`.
3. **Make `types_equal` recursive correctly**: It already recurses for arrays. Extend the same pattern for dict (compare key_type AND value_type), set (compare element_type), tuple (compare each element type AND count).
4. **Test compound-in-compound types explicitly**: `[{str: int}]` (array of dicts), `{str: (int, bool)}` (dict with tuple values), `({str: int}, [float])` (tuple containing dict and array).
5. **Add `clone_type` support for each new kind**: The arena-based type cloning must deep-copy inner types. Missing this causes use-after-free when the arena is freed.

**Detection:**
- Compile programs with nested compound types and verify no crashes in the checker
- Run `type_name_full` on every possible type combination and verify no buffer overflow (ASan will catch this)

**Phase to address:**
Must be designed BEFORE implementing any new collection. Extend `PepperTypeKind` and update `types_equal`, `type_name_full`, and `clone_type` as the first step of each container feature.

---

### Pitfall 5: Copy-Down Inheritance Without Considering Future Implications

**What goes wrong:**
Crafting Interpreters' clox uses "copy-down inheritance" -- when a subclass is declared, all parent methods are copied into the subclass's method table. Pepper's `ObjClass` already has a `Table methods` field perfect for this approach. The pitfall is implementing copy-down without understanding its constraints: it assumes classes are CLOSED after declaration (no runtime monkey-patching), and it requires careful ordering (copy parent methods BEFORE declaring subclass methods, so overrides naturally overwrite).

**Why it happens:**
Copy-down is the simplest inheritance strategy and works perfectly for single inheritance with closed classes. Developers implement it and then later want to add features that break the assumption: runtime method addition, mixins, or interfaces. Since Pepper explicitly excludes multiple inheritance, copy-down is actually the RIGHT choice -- the pitfall is implementing it INCORRECTLY, not choosing it.

**Consequences of incorrect implementation:**
- If subclass methods are compiled before `OP_INHERIT` copies parent methods, overrides get overwritten by parent methods
- If `OP_INHERIT` does not deeply copy closures (retain them), parent class deallocation frees methods still referenced by the subclass
- If self-inheritance (`breed Dog inherits Dog`) is not detected, it wastes time copying methods to the same table

**Prevention:**
1. Emit `OP_INHERIT` BEFORE emitting `OP_METHOD` for any subclass methods. The bytecode sequence must be: create subclass -> push superclass -> OP_INHERIT (copies methods) -> compile and bind subclass methods (overwriting inherited ones as needed).
2. `OP_INHERIT` must iterate the superclass's method table and `table_set` each method into the subclass's table, AND `obj_retain` each closure being copied. The subclass now co-owns those closures.
3. Add a compile-time check: if the superclass name equals the subclass name, emit an error.
4. Store a `superclass` pointer in `ObjClass` for use by `super` dispatch (even though methods are copied down, `super` calls need to know which class to start looking from).

**Detection:**
- Test: override a parent method, call it on a subclass instance, verify subclass version runs
- Test: call an inherited (non-overridden) method on a subclass instance
- Test: free a parent class reference, verify subclass still works (retained methods)

**Phase to address:**
Breed inheritance phase. This must be the LAST v1.1 feature implemented because it depends on the existing breed system being stable.

---

### Pitfall 6: Virtual Dispatch Performance Regression From Name-Based Lookup

**What goes wrong:**
Pepper's existing method invocation (`OP_INVOKE` in `src/vm/vm.c`) does a `table_get` by method name string on every call. This is already O(1) amortized due to hashing, but the constant factor is significant: hash the method name, probe the table, compare strings. For hot loops calling methods on instances, this string-based dispatch becomes a bottleneck. Adding inheritance makes this worse because the table is larger (inherited methods are copied in).

**Why it happens:**
The current design stores methods in a `Table` (string-keyed hash map). This is the clox pattern and is simple and correct. But Crafting Interpreters explicitly notes that `OP_INVOKE` provides a 7.6x speedup over the naive approach, and even with `OP_INVOKE`, every dispatch still hashes and probes. Languages like Java use integer-indexed vtables for O(1) dispatch with a single array access -- no hashing.

**Consequences:**
- Method calls are ~10-50x slower than regular function calls due to hash table lookup overhead
- Programs with tight inner loops calling instance methods (e.g., matrix operations using a Matrix breed) hit this hard
- Performance degrades as more methods are added to a class (larger table, more probing)

**Prevention:**
For v1.1, keep the name-based dispatch but design for a future vtable optimization:
1. **Accept current performance for v1.1**: The name-based lookup is correct and simple. Do not attempt vtables in v1.1 -- the complexity is not justified until profiling shows method dispatch is a bottleneck.
2. **Prepare for future vtable**: Assign each method a `method_index` at compile time (0, 1, 2, ...). Store this in the bytecode alongside the name constant. The VM can use the index for a direct array lookup if/when vtables are added, falling back to name lookup as a safety check.
3. **Cache the lookup**: Consider an inline cache (monomorphic -- most call sites always see the same class). Store the last-seen class pointer and method pointer at the call site. If the class matches, skip the lookup. This is a simpler optimization than full vtables.
4. **Do NOT use string name comparison for `values_equal` on instances**: The current `values_equal` uses pointer equality for objects. Keep this -- do not add structural equality for instances, which would require recursively comparing all fields.

**Detection:**
- Profile a method-heavy benchmark (e.g., 1M calls to `instance.method()`)
- Compare to 1M direct function calls to see the overhead ratio

**Phase to address:**
Breed inheritance phase (awareness only). Full vtable optimization is out of scope for v1.1 per PROJECT.md.

---

### Pitfall 7: Pattern Matching Code Size Explosion

**What goes wrong:**
Compiling pattern matching to bytecode can cause exponential code size blowup if the compiler generates pure decision trees. For each branch in a nested pattern match, the failure case may duplicate code for subsequent patterns. Maranget's research (2008) documents cases where naive decision tree compilation produces exponentially large bytecode.

**Why it happens:**
Pattern matching in Pepper extends `sniff` (if) for value and type matching. A naive implementation tests each pattern sequentially: try pattern 1, if it fails try pattern 2, etc. This is correct but slow for large match statements. The "better" approach (decision trees) tests each discriminant once but can duplicate right-hand-side code for shared failure paths.

**Consequences:**
- Bytecode size grows exponentially with pattern nesting depth
- Compilation time becomes unacceptable for complex match statements
- The constant pool (`Chunk.constants`) may overflow its index limit (uint8/uint16)

**Prevention:**
For v1.1, use simple sequential testing -- NOT decision trees:
1. **Sequential approach**: Compile each pattern arm as a `JUMP_IF_FALSE` chain. Test pattern 1 -> jump to pattern 2 on failure -> test pattern 2 -> jump to pattern 3 on failure -> ... -> else branch. This is the same compilation strategy as `sniff`/`esniff` chains, just with match-specific tests.
2. **Emit dedicated opcodes**: `OP_MATCH_INT` (compare top of stack to constant), `OP_MATCH_TYPE` (check Value type tag), `OP_MATCH_BIND` (bind matched value to a local). These keep the bytecode compact.
3. **Limit nesting**: For v1.1, support flat patterns only (matching on a single value, not destructuring nested containers). This avoids the exponential blowup entirely.
4. **Defer destructuring**: Destructuring patterns like `(x, y, z) = tuple` and `{key: value} = dict` are v2 features. They require the decision tree approach.

**Detection:**
- If bytecode size more than doubles with additional pattern arms, you have duplication
- Disassemble pattern match output and verify no duplicated right-hand-side code

**Phase to address:**
Pattern matching phase. Start with sequential testing; upgrade to decision trees only if performance profiling demands it (unlikely for v1.1 use cases).

---

## Moderate Pitfalls

Issues that cause significant bugs or rework but are recoverable.

---

### Pitfall 8: Default Parameter Evaluation Timing (Define-Time vs Call-Time)

**What goes wrong:**
Python's most famous gotcha: mutable default arguments are evaluated once at function definition time, not on each call. If Pepper follows Python's semantics, `fn foo(x: [int] = []):` creates ONE array at define time, shared across all calls -- mutations persist. If Pepper follows Ruby/Kotlin semantics (call-time evaluation), each call gets a fresh default -- but this requires storing the default expression's bytecode and re-executing it on each call.

**Prevention:**
Choose call-time evaluation. Since Pepper is statically typed and the v1.1 defaults are likely limited to literals and simple expressions, this is straightforward:
1. Store default values as constants in the function's constant pool (for literal defaults: `fn foo(x: int = 42):`)
2. At call time, if an argument is not provided, push the default constant onto the stack before setting up the call frame
3. For v1.1, restrict defaults to compile-time constants (literals, `good`/`bad`, string literals). This avoids the need to re-execute arbitrary expressions.
4. In the compiler, track which parameters have defaults and emit `OP_CONSTANT` + `OP_SET_LOCAL` at the start of the function body for each missing argument.
5. Enforce that defaulted parameters come after non-defaulted ones (standard convention, simplifies the calling convention).

**Detection:**
- Test: call `fn foo(x: [int] = [1, 2]):` twice without arguments, verify both calls see `[1, 2]` (not `[1, 2, ...]` from mutation)
- Test: call `fn foo(x: int = 0, y: int):` and verify compile error (default before non-default)

**Phase to address:**
Default parameters phase. This should be implemented BEFORE collections so that collection defaults can be tested.

---

### Pitfall 9: Matrix Memory Layout Mismatch With Operations

**What goes wrong:**
Choosing row-major storage but implementing column-major algorithms (or vice versa) causes cache-unfriendly access patterns that make matrix operations 10-100x slower than expected. This is invisible in correctness tests but devastating for performance.

**Prevention:**
1. Use row-major layout (C convention): element `[i][j]` is at offset `i * cols + j`. This matches C's native array layout and is cache-friendly for row-wise iteration.
2. Implement `ObjMatrix` as a flat `float*` (or `double*`) array with `rows` and `cols` fields. Do NOT use an array of arrays (`float**`) -- the extra indirection kills cache performance and complicates memory management.
3. All matrix operations (add, multiply, transpose) must iterate in row-major order. For matrix multiplication `C = A * B`, iterate over A's rows and B's columns -- the B access is inherently column-wise and cache-unfriendly. For v1.1, accept this; optimized BLAS-style tiling is out of scope.
4. Bounds-check every index access: `OP_MATRIX_GET` must verify `0 <= i < rows` and `0 <= j < cols`. Matrix out-of-bounds is a runtime error, not undefined behavior.
5. Use `double` (matching Pepper's `float` type which is 64-bit IEEE 754), not `float`. Mixing 32-bit and 64-bit floats causes precision loss and conversion overhead.

**Detection:**
- Test: create a 100x100 matrix, read elements in row order vs column order, verify same results (correctness)
- Benchmark: matrix multiply 100x100, compare to expected O(n^3) timing
- Test: out-of-bounds access produces a runtime error, not a segfault

**Phase to address:**
Matrix phase. This is the most self-contained feature with the fewest integration points.

---

### Pitfall 10: `values_equal` Not Updated for New Container Types

**What goes wrong:**
The current `values_equal` in `src/vm/value.c` uses pointer equality for objects (`AS_OBJ(a) == AS_OBJ(b)`). This works for interned strings (same content = same pointer). But for dictionaries, sets, and tuples, pointer equality is wrong: two tuples with the same contents should be equal, two dictionaries with the same key-value pairs should be equal. Forgetting to add structural equality for new types means `==` gives wrong results.

**Prevention:**
1. Define equality semantics for each new type:
   - **Dict**: structural equality (same keys with same values)
   - **Set**: structural equality (same elements)
   - **Tuple**: structural equality (same elements in same order)
   - **Matrix**: structural equality (same dimensions and elements, with float epsilon comparison)
   - **Instances**: keep pointer equality (identity) -- structural equality for instances is a separate design decision
2. Add an `obj_equals(Obj* a, Obj* b)` function that dispatches on `ObjType` for structural comparison
3. Update `values_equal` to call `obj_equals` when both values are `VAL_OBJ` and not the same pointer
4. For dict/set equality: iterate all entries of one and look up each in the other. O(n) but correct.
5. For hashing: immutable types (tuples, strings, ints, floats, bools) can be hashed. Mutable types (dicts, sets, arrays, matrices, instances) cannot be dict/set keys.

**Detection:**
- Test: `(1, 2, 3) == (1, 2, 3)` must be `good` (true)
- Test: `{1: "a"} == {1: "a"}` must be `good` (true)
- Test: two different instances of the same breed with same field values must still be `bad` (false) -- identity, not structural

**Phase to address:**
Must be addressed alongside EACH container implementation. Update `values_equal` immediately when adding each new Obj type.

---

### Pitfall 11: `value_print` and `value_to_string` Not Updated for New Types

**What goes wrong:**
The `value_print` and `value_to_string` functions in `src/vm/value.c` switch on `OBJ_TYPE`. Adding `OBJ_DICT`, `OBJ_SET`, `OBJ_TUPLE`, `OBJ_MATRIX` without adding cases here means `bark(my_dict)` prints nothing or crashes. This is trivially fixable but easy to forget because the code compiles fine (the `switch` has no `default` that warns).

**Prevention:**
1. Add a `default:` case to all `switch (obj->type)` statements that calls `fprintf(stderr, "Unknown object type %d\n", obj->type)` and aborts. This turns silent bugs into loud failures.
2. When adding any new `ObjType` enum value, grep for ALL switch statements on `ObjType` and update them. There are at least 3: `value_print`, `value_to_string`, `obj_free`.
3. Use a compiler warning flag (`-Wswitch-enum` for GCC/Clang) to get compile-time warnings for unhandled enum cases.

**Detection:**
- Compile with `-Wswitch-enum` and fix all warnings after adding new ObjType values
- Test: `bark` every new container type and verify output

**Phase to address:**
Must be addressed alongside EACH container implementation. Treat "can be printed" as a definition-of-done requirement for every new Obj type.

---

### Pitfall 12: Tuple Immutability Enforcement at Wrong Layer

**What goes wrong:**
Tuples must be immutable. If immutability is only enforced in the type checker but the VM allows `OP_INDEX_SET` on tuples, a malformed program (or REPL that skips the checker) can mutate a tuple. Conversely, if immutability is only enforced in the VM, the type checker cannot give helpful error messages.

**Prevention:**
1. Enforce at BOTH layers:
   - **Type checker**: reject `my_tuple[0] = 5` at compile time with error "tuples are immutable"
   - **VM**: `OP_INDEX_SET` checks if the target is an `ObjTuple` and produces a runtime error if so
2. Do NOT add an `OP_TUPLE_SET` opcode. Tuples have `OP_TUPLE_NEW` and `OP_INDEX_GET` only.
3. For construction: tuples are created via `OP_TUPLE_NEW` which pops N values from the stack and creates an immutable `ObjTuple`. The tuple's element array is `Value*` allocated once and never resized.
4. Consider making `ObjTuple` elements a flexible array member (`Value elements[]`) at the end of the struct for cache locality. This is a C99 feature (`struct { Obj obj; int count; Value elements[]; }`) that allocates the tuple and its elements in a single `malloc`.

**Detection:**
- Test: `my_tuple[0] = 5` produces a compile error
- Test: even in the REPL (which skips the checker), `OP_INDEX_SET` on a tuple produces a runtime error

**Phase to address:**
Tuple phase. Must implement both layers simultaneously.

---

### Pitfall 13: `OP_INVOKE` Dispatch Chain Becomes Unwieldy

**What goes wrong:**
The current `OP_INVOKE` handler in `src/vm/vm.c` (line 826) already has a three-way dispatch: check for string -> check for array -> check for instance -> error. Adding dictionaries, sets, tuples, and matrices means this grows to 7+ type checks in sequence. Each new container with methods adds another `if (IS_DICT(receiver))` branch.

**Prevention:**
1. Refactor `OP_INVOKE` to use a dispatch table or a single switch on `OBJ_TYPE(receiver)`:
   ```c
   switch (AS_OBJ(receiver)->type) {
       case OBJ_STRING:   return invoke_string_method(vm, method_name, arg_count);
       case OBJ_ARRAY:    return invoke_array_method(vm, method_name, arg_count);
       case OBJ_DICT:     return invoke_dict_method(vm, method_name, arg_count);
       case OBJ_SET:      return invoke_set_method(vm, method_name, arg_count);
       case OBJ_INSTANCE: /* method table lookup */
       default: runtime_error(vm, "Type has no methods");
   }
   ```
2. This is cleaner than a chain of `if/else if` and scales to any number of types.
3. For container methods (dict.keys(), set.add(), etc.), implement them as `invoke_X_method` functions following the same pattern as `invoke_string_method` and `invoke_array_method`.
4. Tuples and matrices may have no methods (only indexing), which simplifies things.

**Detection:**
- If `OP_INVOKE` handler exceeds 100 lines, refactor
- If adding a new type requires reading through 50+ lines of dispatch code, refactor

**Phase to address:**
Refactor as part of the FIRST new container implementation (dictionaries).

---

## Minor Pitfalls

Issues that waste time but are easily fixed.

---

### Pitfall 14: Constant Pool Index Overflow With New Opcodes

**What goes wrong:**
Many opcodes use a single `uint8_t` for constant pool indices (max 255). Pattern matching, dictionaries, and breed definitions can push many constants (pattern values, key constants, method names, field names). A single function with a large match statement or many dictionary literals can exceed 255 constants.

**Prevention:**
The `OP_CONSTANT_LONG` opcode already exists for 16-bit indices. Ensure that ALL new opcodes that reference the constant pool also have long variants, or use 16-bit indices by default for new opcodes. Specifically:
- `OP_DICT_NEW`, `OP_SET_NEW`, `OP_TUPLE_NEW` should take a count operand, not constant indices for each element (elements come from the stack)
- `OP_MATCH_*` opcodes should use the stack-based approach: push the match value, emit pattern check opcodes

**Phase to address:**
Any phase that adds new opcodes. Check constant pool usage in tests with large programs.

---

### Pitfall 15: Hash Function Quality for Integer and Float Keys

**What goes wrong:**
Using `fnv1a_hash` (designed for byte strings) directly on the bytes of an `int64_t` or `double` produces poor distribution. Integer keys 0, 1, 2, 3, ... hash to similar values because most of their bytes are zero. This causes clustering in the hash table and degrades dict/set performance to O(n).

**Prevention:**
1. For `int64_t`: use a proper integer hash function like splitmix64 or a multiply-shift hash. Example: `hash = (uint32_t)((value * 2654435769ULL) >> 32)` (Knuth's multiplicative hash).
2. For `double`: normalize -0.0 to +0.0, handle NaN (all NaNs should hash the same or be rejected as keys), then hash the bit pattern.
3. For `bool`: use `0` for false, `1` for true.
4. For `ObjString*`: use the already-cached `string->hash`.
5. Test hash distribution with sequential integer keys 0-10000 and verify roughly uniform bucket distribution.

**Phase to address:**
Dictionary/set phase, when implementing `value_hash()`.

---

### Pitfall 16: Set Operations Missing or Inconsistent

**What goes wrong:**
Implementing a set without union, intersection, and difference operations makes it a "dictionary without values" that provides no value over using a dictionary. Users expect set algebra operations.

**Prevention:**
1. Implement `ObjSet` as a thin wrapper around the `ValueTable` (dict with dummy values), but expose set-specific methods: `add(elem)`, `remove(elem)`, `contains(elem)`, `union(other)`, `intersection(other)`, `difference(other)`.
2. For `union`/`intersection`/`difference`: these return NEW sets. Do not mutate in place (follow Pepper's general preference for clarity over mutation).
3. Type check: `set.union(other)` requires `other` to be the same set type. `{int}.union({str})` is a type error.

**Phase to address:**
Set phase, alongside dictionary implementation.

---

### Pitfall 17: `super` Keyword Access Requires Upvalue Trick

**What goes wrong:**
In clox, `super` is implemented by storing the superclass reference in a synthetic local variable that is captured as an upvalue by method closures. Missing this trick means `super.method()` cannot resolve which class to start looking from, or (worse) it looks at the instance's runtime class instead of the statically known superclass of the enclosing method.

**Prevention:**
1. When compiling a subclass with a superclass, open a new scope and declare a synthetic local named `"super"` holding the superclass object.
2. Compile all methods within this scope so they can capture `"super"` as an upvalue.
3. `super.method()` compiles to: get the `super` upvalue (the superclass), look up the method in the superclass's method table, and call it with the current instance as the receiver.
4. Since Pepper uses copy-down inheritance, `super.method()` needs the ORIGINAL superclass reference, not the subclass's method table (which contains the overridden version). The synthetic local ensures the correct class is referenced.

**Detection:**
- Test: subclass overrides method, calls `super.method()`, verify parent version runs
- Test: `super` used outside a subclass produces a compile error

**Phase to address:**
Breed inheritance phase, after basic inheritance works.

---

## Phase-Specific Warnings

| Phase Topic | Likely Pitfall | Mitigation |
|-------------|---------------|------------|
| Default Parameters | Choosing define-time evaluation for mutable defaults (Python bug) | Use call-time evaluation; restrict to compile-time constant defaults for v1.1 |
| Dictionaries | Reusing existing `Table` which only supports string keys | Build new `ValueTable` with `Value` keys; keep old `Table` for internals |
| Dictionaries | Missing retain/release on stored keys and values | Implement `value_retain`/`value_release` helpers; use in all insert/delete/overwrite paths |
| Sets | Implementing as standalone hash table instead of reusing `ValueTable` | Build sets on top of `ValueTable` (keys only, dummy values) |
| Tuples | Enforcing immutability only at type checker level | Enforce at BOTH type checker (compile error) and VM (runtime error on `OP_INDEX_SET`) |
| Tuples | Making tuples mutable "for now" with plan to lock down later | Immutability from day one; it is much harder to remove mutation than to never add it |
| Matrices | Using `float**` (array of row pointers) instead of flat array | Use flat `double*` with `i * cols + j` indexing for cache locality |
| Matrices | Using 32-bit float when Pepper's `float` type is 64-bit double | Use `double` consistently to match `VAL_FLOAT` |
| Pattern Matching | Decision tree compilation causing code size explosion | Use sequential testing (like sniff/esniff chains) for v1.1 |
| Pattern Matching | Not handling exhaustiveness checking | For v1.1, require an `else` branch (default case); exhaustiveness checking is a v2 feature |
| Breed Inheritance | Emitting `OP_METHOD` before `OP_INHERIT` (overrides get clobbered) | Emit `OP_INHERIT` first, then `OP_METHOD` for subclass methods |
| Breed Inheritance | Not retaining closures when copying methods from parent to child | `obj_retain` each closure during `OP_INHERIT` method copy |
| Type System | `type_name_full` buffer overflow with nested compound types | Replace static `char buf[256]` with dynamically sized `StringBuffer` |
| Type System | `clone_type` not handling new TYPE_DICT/TYPE_SET/TYPE_TUPLE variants | Update `clone_type` immediately when adding each new `PepperTypeKind` |
| All Containers | `value_print`/`value_to_string`/`obj_free` missing cases for new ObjType | Compile with `-Wswitch-enum`; grep for all `switch (obj->type)` when adding a new type |
| All Containers | Ref counting cycles between containers holding references to each other | Document limitation; ensure non-cyclic nesting frees correctly; add `gc_flags` to Obj for future cycle detection |

---

## Integration Pitfalls Specific to Pepper's Architecture

These pitfalls arise from the specific way Pepper's existing code is structured.

### Global Object List Becomes a Performance Problem

The `static Obj* objects` linked list in `src/vm/object.c` is walked linearly by `obj_release` to remove freed objects. With many small container objects (dict entries, set entries, tuple elements), this list grows long and `obj_release` becomes O(n) per free. For a program creating 10,000 dictionary entries, freeing any single entry walks up to 10,000 nodes.

**Mitigation:** Change `obj_release` to use a doubly-linked list (add `Obj* prev` to the `Obj` struct) so removal is O(1). This is a small structural change that should be done BEFORE adding containers.

### Existing `ObjArray` Has No Retain/Release on Elements

The current `ObjArray` in `src/vm/object.c` stores `Value` elements in a `DynArray` but does NOT call `obj_retain` on insertion or `obj_release` on removal/free. This means arrays of strings or instances have dangling pointer risk today. Adding new container types that CAN be stored in arrays (e.g., `[[int]]` -- array of arrays) makes this bug worse.

**Mitigation:** Fix `ObjArray` element retain/release as part of the v1.1 container work. In `obj_free` for `OBJ_ARRAY`, iterate elements and `value_release` each one. In `OP_ARRAY_NEW`, `obj_retain` each element pushed. In array `.push()` method, retain the new element.

### Breed Field Registry is a Global Linked List

The `breed_registry` in `src/compiler/compiler.c` (line 82) is a global linked list that leaks memory (never freed). Adding inheritance means the compiler needs to look up parent breed fields during subclass compilation, which requires walking this list. With many breeds, this is O(n) per lookup.

**Mitigation:** Replace `breed_registry` with a `Table` keyed by breed name. This gives O(1) lookup and is consistent with the checker's `BreedInfo` table. Free it at compiler cleanup.

### REPL Skips Type Checker

The PROJECT.md notes "REPL skips type checker (no cross-input state tracking for globals)." This means all new type-level guarantees (tuple immutability, dict key type restrictions, pattern exhaustiveness) are NOT enforced in the REPL. Users will encounter confusing runtime errors instead of helpful compile-time errors.

**Mitigation:** Ensure all new VM opcodes have runtime type checks as a safety net, even when the type checker would normally catch the error. The REPL user should see "runtime error: tuples are immutable" not a segfault.

---

## Sources

- [Crafting Interpreters - Hash Tables](https://craftinginterpreters.com/hash-tables.html) -- HIGH confidence, reference implementation for interpreter hash tables
- [Crafting Interpreters - Superclasses](https://craftinginterpreters.com/superclasses.html) -- HIGH confidence, copy-down inheritance and super dispatch in bytecode VM
- [Crafting Interpreters - Methods and Initializers](https://craftinginterpreters.com/methods-and-initializers.html) -- HIGH confidence, OP_INVOKE optimization and field shadowing
- [Dicts - Writing Interpreters in Rust](https://rust-hosted-langs.github.io/book/chapter-interp-dicts.html) -- HIGH confidence, dictionary implementation in bytecode interpreters
- [Compiling Pattern Matching to Good Decision Trees (Maranget, 2008)](https://www.cs.tufts.edu/~nr/cs257/archive/luc-maranget/jun08.pdf) -- HIGH confidence, academic paper on pattern matching compilation and code size blowup
- [How to compile pattern matching (Jacobs, 2021)](https://julesjacobs.com/notes/patternmatching/patternmatching.pdf) -- MEDIUM confidence, practical pattern matching compilation guide
- [CPython Garbage Collector Design](https://devguide.python.org/garbage_collector/) -- HIGH confidence, reference counting + cycle detection for containers
- [Python Mutable Default Arguments Gotcha](https://docs.python-guide.org/writing/gotchas/) -- HIGH confidence, define-time vs call-time default evaluation
- [PEP 671 - Late-bound function argument defaults](https://peps.python.org/pep-0671/) -- MEDIUM confidence, call-time default evaluation design
- [Row-Major vs Column-Major Performance (Modular)](https://www.modular.com/blog/row-major-vs-column-major-matrices-a-performance-analysis-in-mojo-and-numpy) -- MEDIUM confidence, matrix memory layout performance analysis
- [Memory Layout of Multi-dimensional Arrays (Bendersky)](https://eli.thegreenplace.net/2015/memory-layout-of-multi-dimensional-arrays) -- HIGH confidence, comprehensive matrix layout explanation
- [Virtual Method Table - Wikipedia](https://en.wikipedia.org/wiki/Virtual_method_table) -- MEDIUM confidence, vtable mechanics and performance overhead
- Pepper source code inspection: `src/vm/value.h`, `src/vm/object.h`, `src/vm/object.c`, `src/vm/vm.h`, `src/vm/vm.c`, `src/common/table.h`, `src/common/table.c`, `src/checker/checker.h`, `src/checker/checker.c`, `src/compiler/compiler.h`, `src/compiler/compiler.c`, `src/compiler/opcode.h` -- HIGH confidence, direct codebase analysis

---
*Pitfalls research for: Pepper v1.1 Language Completeness features*
*Researched: 2026-02-26*
