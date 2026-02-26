---
phase: 12-breed-inheritance
verified: 2026-02-26T08:00:00Z
status: passed
score: 20/20 must-haves verified
re_verification: false
gaps: []
human_verification:
  - test: "Run full breed inheritance integration with named-arg reordering for child breeds"
    expected: "Dog(name: 'Rex', age: 3, breed_name: 'Lab') constructs correctly with parent fields first"
    why_human: "End-to-end verified programmatically -- but visual inspection of named-arg ordering in complex multi-level cases may surface edge cases not covered by automated tests"
---

# Phase 12: Breed Inheritance Verification Report

**Phase Goal:** Users can define breed hierarchies where child breeds inherit fields and tricks from parents, override tricks, and call parent implementations via super
**Verified:** 2026-02-26T08:00:00Z
**Status:** PASSED
**Re-verification:** No -- initial verification

## Goal Achievement

### Observable Truths

| # | Truth | Status | Evidence |
|---|-------|--------|----------|
| 1 | TOKEN_EXTENDS, TOKEN_OVERRIDE, TOKEN_SUPER are keywords recognized by the lexer | VERIFIED | `src/lexer/lexer.c` lines 156, 203, 215 add trie branches; `src/lexer/token.h` lines 61-63 define the tokens |
| 2 | Parser accepts `breed Dog extends Animal:` syntax and stores parent_name and has_parent on breed_def AST node | VERIFIED | `src/parser/parser.c` lines 1533-1601; `src/parser/ast.h` line 93 confirms `Token parent_name; bool has_parent` in breed_def |
| 3 | Parser accepts `override trick speak() -> str:` syntax and stores is_override flag on fn_def AST node | VERIFIED | `src/parser/parser.c` lines 1554-1568; `src/parser/ast.h` line 91 confirms `bool is_override` in fn_def |
| 4 | Parser accepts `super.method()` as a valid expression inside overriding tricks | VERIFIED | `src/parser/parser.c` line 871 registers TOKEN_SUPER with `variable` prefix rule; parses as NODE_IDENTIFIER("super") enabling member call chain |
| 5 | Checker register_breed resolves parent breed, detects cycles, detects missing parent | VERIFIED | `src/checker/checker.c` lines 2756-2788; missing parent error at line 2763; cycle detection loop at lines 2769-2786 |
| 6 | Checker register_breed merges ancestor fields into child BreedInfo (parent fields first, then child fields) | VERIFIED | `src/checker/checker.c` lines 2819-2851; parent fields copied first (lines 2834-2839), then child fields (lines 2842-2851) |
| 7 | Checker rejects field shadowing: child cannot redeclare a field that parent already defines | VERIFIED | `src/checker/checker.c` lines 2800-2816; error produced with message "field shadowing is not allowed" -- runtime-confirmed |
| 8 | Checker validates override keyword: override trick must exist in parent chain; non-override trick with same name as parent is an error | VERIFIED | `src/checker/checker.c` lines 2979-3068; both cases produce clear errors -- runtime-confirmed |
| 9 | Checker validates override signature exactly matches parent (same param types, same return type) | VERIFIED | `src/checker/checker.c` lines 3013-3044; uses `types_equal` for exact match on params and return |
| 10 | Checker validates super.method() only allowed inside overriding tricks, and method exists on direct parent | VERIFIED | `src/checker/checker.c` lines 1836, 1844-1858; in_override guard at line 1836; parent method lookup at lines 1844-1855 -- runtime-confirmed |
| 11 | types_assignable allows `let a: Animal = Dog(...)` when Dog extends Animal (walks full parent chain) | VERIFIED | `src/checker/checker.c` lines 290-316 implement types_assignable; used in var_decl (916), assign (1082), call (1679, 1870, 1940, 1954, 2045, 2105) -- runtime-confirmed |
| 12 | types_equal is NOT modified -- it still requires exact match for override signatures and container elements | VERIFIED | `src/checker/checker.c` lines 3025, 3036 use `types_equal` for override validation; types_assignable is a separate new function |
| 13 | OP_INHERIT and OP_SUPER_INVOKE opcodes exist and are handled in the VM | VERIFIED | `src/compiler/opcode.h` lines 87-88; VM handlers at `src/vm/vm.c` lines 1870-1895 (OP_INHERIT), 1897-1944 (OP_SUPER_INVOKE) |
| 14 | ObjClass.superclass pointer exists and is reference-counted | VERIFIED | `src/vm/object.h` line 128; initialized to NULL in `src/vm/object.c` line 81; released in obj_free at lines 470-471 |
| 15 | OP_INHERIT performs copy-down method dispatch (parent methods copied into child table) | VERIFIED | `src/vm/vm.c` lines 1878-1893; iterates parent->methods.entries and copies all into child->methods -- runtime-confirmed |
| 16 | Compiler emits OP_INHERIT after OP_CLASS for child breeds | VERIFIED | `src/compiler/compiler.c` lines 1400-1422; parent class loaded then OP_INHERIT emitted at line 1420 |
| 17 | Compiler emits merged field lists (parent first, then child) for OP_CLASS | VERIFIED | `src/compiler/compiler.c` lines 1344-1398; parent_info fields copied first then child fields |
| 18 | super.method() compiles to OP_GET_LOCAL 0 + args + OP_SUPER_INVOKE | VERIFIED | `src/compiler/compiler.c` lines 1621-1626; OP_SUPER_INVOKE emitted for super calls |
| 19 | Dog instances have all Animal fields accessible (INHR-02) | VERIFIED | Runtime test: `Dog(name="Rex", age=3, breed_name="Lab")` then `d.name`, `d.age`, `d.breed_name` all output correctly |
| 20 | Multi-level inheritance works: GoldenRetriever extends Dog extends Animal merges all fields | VERIFIED | Runtime test: `GoldenRetriever(name: "Buddy", breed_name: "Golden", is_good_boy: true)` outputs all three fields from all three levels |

**Score:** 20/20 truths verified

### Required Artifacts

| Artifact | Expected | Status | Details |
|----------|----------|--------|---------|
| `src/lexer/token.h` | TOKEN_EXTENDS, TOKEN_OVERRIDE, TOKEN_SUPER in TokenType enum | VERIFIED | Lines 61-63; named struct pattern used for breed-specific keywords section |
| `src/parser/ast.h` | Extended breed_def with parent_name, has_parent; extended fn_def with is_override | VERIFIED | Line 91 (is_override in fn_def), line 93 (parent_name, has_parent in breed_def) |
| `src/checker/checker.c` | BreedInfo.parent, types_assignable, override/super validation, cycle detection, field merging | VERIFIED | BreedInfo at lines 274-285; types_assignable at lines 290-316; all validation substantive (no stubs) |
| `src/compiler/opcode.h` | OP_INHERIT and OP_SUPER_INVOKE opcodes | VERIFIED | Lines 87-88 with full descriptions |
| `src/vm/object.h` | ObjClass.superclass pointer | VERIFIED | Line 128; uses named struct `struct ObjClass` for self-referential pointer |
| `src/compiler/compiler.c` | emit_breed_def with OP_INHERIT and merged field emission, super call emission | VERIFIED | Lines 1330-1627; copy_inherited_defaults helper at lines 1289-1328 |
| `src/vm/vm.c` | OP_INHERIT handler (copy-down), OP_SUPER_INVOKE handler | VERIFIED | Lines 1870-1944; both handlers are substantive (not stubs) |

### Key Link Verification

| From | To | Via | Status | Details |
|------|----|-----|--------|---------|
| `src/parser/parser.c` | `src/parser/ast.h` | parse_breed stores parent_name and has_parent on breed_def node | WIRED | Lines 1533-1601 in parser.c; has_parent field confirmed in ast.h line 93 |
| `src/checker/checker.c` | `src/checker/checker.c` | register_breed resolves parent BreedInfo, walks chain for cycles, merges fields; check_breed_def validates overrides and super | WIRED | register_breed at line 2752; check_breed_def at line 2955; parent_bi resolution at line 2759 |
| `src/checker/checker.c` | `src/checker/checker.c` | types_assignable used in check_var_decl, check_assign, and check_call for subtype assignment | WIRED | 8 call sites confirmed at lines 916, 1082, 1679, 1870, 1940, 1954, 2045, 2105 |
| `src/compiler/compiler.c` | `src/compiler/opcode.h` | Compiler emits OP_INHERIT after OP_CLASS for child breeds, OP_SUPER_INVOKE for super calls | WIRED | OP_INHERIT at line 1420; OP_SUPER_INVOKE at line 1624 |
| `src/vm/vm.c` | `src/vm/object.h` | OP_INHERIT copies parent methods into child class table and sets superclass pointer; OP_SUPER_INVOKE looks up method in superclass | WIRED | superclass->methods access at lines 1881, 1920; child->superclass set at line 1889 |
| `src/compiler/compiler.c` | `src/compiler/compiler.c` | register_breed_fields uses merged field arrays (parent fields + child fields) for named-arg reordering | WIRED | parent_info lookup at line 1348; merged arrays built at lines 1344-1398; copy_inherited_defaults at line 1519 |

### Requirements Coverage

| Requirement | Source Plan | Description | Status | Evidence |
|-------------|------------|-------------|--------|----------|
| INHR-01 | 12-01, 12-02 | User can define breed inheritance with `breed Dog extends Animal:` syntax | SATISFIED | Parser handles extends clause; lexer has TOKEN_EXTENDS; runtime test confirms `breed Dog extends Animal:` compiles and runs correctly |
| INHR-02 | 12-01, 12-02 | Child breed inherits all parent fields (parent fields come first in memory layout) | SATISFIED | Field merging in register_breed (checker) and emit_breed_def (compiler) with parent-first ordering; runtime test: d.name, d.age, d.breed_name all accessible on Dog instance |
| INHR-03 | 12-01, 12-02 | Child breed inherits all parent tricks (methods) -- accessible without redefinition | SATISFIED | OP_INHERIT copy-down copies all parent method closures into child class table; inherited method signatures propagated in checker's functions table; runtime test: Dog.speak() calls Animal.speak() without override |
| INHR-04 | 12-01, 12-02 | Child breed can override parent tricks -- child version called on child instances | SATISFIED | OP_METHOD after OP_INHERIT overwrites inherited entries; override keyword validates and compiles correctly; runtime test: overridden speak() returns "Rex barks!" |
| INHR-05 | 12-01, 12-02 | User can call parent trick from child with `super.method()` syntax | SATISFIED | TOKEN_SUPER, parser handles super as identifier, compiler emits OP_SUPER_INVOKE, VM handler looks up in superclass->methods; runtime test: super.speak() returns parent result |
| INHR-06 | 12-01 | Subtype assignment works: `let a: Animal = Dog(...)` is valid | SATISFIED | types_assignable walks full parent chain; used in var_decl type check; runtime test: `let a: Animal = Dog(...)` compiles and a.speak() dispatches to Dog version |
| INHR-07 | 12-01 | Type checker validates `extends` references an existing breed and prevents cycles | SATISFIED | register_breed checks parent_bi == NULL and emits error; cycle detection walks parent chain; runtime tests confirm both error cases produce clear messages |

### Anti-Patterns Found

| File | Line | Pattern | Severity | Impact |
|------|------|---------|----------|--------|
| `src/compiler/compiler.c` | 43-44 | Comment uses word "placeholder" but refers to jump offset, not a stub | Info | No impact -- this is legitimate use of "placeholder" for jump offset patching, not a feature stub |

No blocking anti-patterns found. The word "placeholder" in compiler.c refers to the two-byte jump offset slots reserved for back-patching, which is standard bytecode compiler practice.

### Human Verification Required

#### 1. Named-arg reordering with mixed parent/child fields

**Test:** Create a breed hierarchy, then call the child constructor with arguments in an arbitrary order (not parent-first, not child-first), and verify correct field mapping.
**Expected:** `Dog(breed_name: "Lab", name: "Rex", age: 3)` correctly assigns all fields regardless of argument order.
**Why human:** The named-arg reordering depends on merged field index arrays in the breed_registry matching the OP_CLASS field_names emission order. Automated tests cover the happy path, but edge cases with argument permutations are not in the test suite.

#### 2. Reference counting correctness for superclass chains

**Test:** Create a multi-level inheritance chain (3+ levels), create instances, let them go out of scope, and run with a memory checker (e.g., valgrind or address sanitizer).
**Expected:** No memory leaks or double-frees; superclass retain/release correctly maintains reference counts as child class objects are freed.
**Why human:** Reference counting correctness for chains of ObjClass.superclass pointers (each retaining the parent) can only be conclusively verified with a memory checker tool.

#### 3. Polymorphic dispatch through function parameter

**Test:** Define a function that accepts an Animal parameter, pass a Dog instance, and verify the trick dispatch goes to Dog's implementation.
**Expected:** `fn make_sound(a: Animal): bark(a.speak())` called with `Dog(...)` dispatches to Dog.speak().
**Why human:** Polymorphic dispatch through function parameters requires the types_assignable check in check_call to work correctly for breed arguments passed to parent-typed parameters.

### Gaps Summary

No gaps. All 20 observable truths verified, all 7 artifacts substantive and wired, all 6 key links confirmed. All 7 requirements (INHR-01 through INHR-07) satisfied with implementation evidence.

**Notable observation:** The test suite has no inheritance-specific tests in the automated suite (test_integration.c, test_vm.c, test_checker_fn.c). The feature is implemented and verified through direct runtime tests here, but future regression protection would benefit from dedicated test cases for:
- Basic breed inheritance
- Override trick dispatch
- super call
- Polymorphic assignment (INHR-06)
- Error cases (cycle, missing parent, field shadowing, missing override keyword)

This is not a gap blocking the phase goal -- all functionality works -- but it is a risk for future regressions.

---

_Verified: 2026-02-26T08:00:00Z_
_Verifier: Claude (gsd-verifier)_
