# Project Retrospective

*A living document updated after each milestone. Lessons feed forward into future planning.*

## Milestone: v1.0 — MVP

**Shipped:** 2026-02-26
**Phases:** 7 | **Plans:** 23

### What Was Built
- Full compilation pipeline: lexer, parser, type checker, bytecode compiler, stack-based VM
- Core language: variables, functions with closures, conditionals, loops, typed arrays, strings, breeds
- Module system, standard library (math, str, io), interactive REPL
- Cross-platform build (Windows, Linux, macOS)

### What Worked
- Wave-based parallel execution kept phases moving fast
- ASan/UBSan from day one caught memory issues early
- Poison-type error recovery prevented cascading type errors

### What Was Inefficient
- Some phases had plan checkboxes not ticked in ROADMAP.md (cosmetic but confusing)
- REPL type checker was skipped entirely rather than partially implemented

### Patterns Established
- Two-commit-per-plan pattern (infrastructure + integration)
- Research-before-planning for each phase
- Verification step after each phase

### Key Lessons
1. Starting with a clear AST design makes every subsequent phase cleaner
2. Tagged union Values (over NaN-boxing) made debugging significantly easier
3. Vendoring dependencies (linenoise) eliminates build complexity

---

## Milestone: v1.1 — Language Completeness

**Shipped:** 2026-02-26
**Phases:** 6 | **Plans:** 16

### What Was Built
- Value hashing infrastructure (SplitMix64/FNV-1a), ValueTable, retain/release lifecycle
- Default parameters with call-site filling
- Full dict[K,V] and set[T] with literal syntax, methods, structural equality, for-each iteration
- Immutable tuples with destructuring and hashability for dict keys
- 2D matrices with arithmetic, transpose, dot product, determinant, literal syntax, constructors
- Single breed inheritance with copy-down dispatch, field merging, trick overriding, super calls
- Pattern matching (dig/bone) with value, type, wildcard, binding, and guard patterns

### What Worked
- Infrastructure-first approach (Phase 8) paid off — ValueTable reused across dict, set, and future types
- Copy-down inheritance (clox pattern) was simple to implement and zero-overhead at runtime
- Contextual keywords (is, as, when as TOKEN_IDENTIFIER) avoided polluting the keyword namespace
- Consistent two-commit pattern made every plan predictable
- 7min average plan execution — extremely efficient

### What Was Inefficient
- Roadmap phase details included TBD plan placeholders that were never updated (phases 9-11, 13)
- Progress table had column alignment issues in phases 10-13 (milestone column missing)
- No milestone audit was run before completion

### Patterns Established
- OP_INVOKE switch-on-type dispatch for multi-type method resolution
- obj_release for element cleanup, obj_free for container memory (consistent across all collection types)
- Mode byte encoding for opcodes that have multiple creation paths (OP_MATRIX_NEW modes 2-6)
- Cascading jump compilation model reused from sniff/esniff to dig/bone

### Key Lessons
1. Infrastructure phases that build shared primitives (hashing, tables) should always come first — they unblock everything downstream
2. Call-site default filling keeps the VM calling convention dead simple; resist the urge to add VM-side complexity
3. Flat numeric arrays (double*) for matrices avoid ref-counting overhead — not everything needs to be a Value
4. Contextual keywords are better than reserved keywords when a feature only uses them in specific syntactic positions
5. Copy-down inheritance trades memory for simplicity — the right tradeoff for a language this size

---

## Cross-Milestone Trends

### Process Evolution

| Milestone | Phases | Plans | Avg Plan Duration | Key Change |
|-----------|--------|-------|-------------------|------------|
| v1.0 | 7 | 23 | 11min | Established pipeline, wave execution |
| v1.1 | 6 | 16 | 7min | Infrastructure-first, faster iterations |

### Cumulative Stats

| Milestone | LOC (C) | Commits | Total Duration |
|-----------|---------|---------|----------------|
| v1.0 | 21,028 | 93 | ~252min |
| v1.1 | 28,771 | 59 | ~117min |

### Top Lessons (Verified Across Milestones)

1. Infrastructure-first phases unblock downstream work and reduce rework
2. Two-commit-per-plan pattern (infra + integration) keeps changes reviewable and atomic
3. ASan/UBSan from day one is non-negotiable for C — catches issues before they compound
4. Consistent patterns across types (obj_release/obj_free, elements(), bark/f-string) reduce cognitive load
