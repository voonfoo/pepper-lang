# Phase 17: Error Recovery and Script Parity - Research

**Researched:** 2026-03-02
**Domain:** REPL runtime state rollback, script-mode feature parity testing
**Confidence:** HIGH — all findings from direct source code inspection of the Pepper codebase

## Summary

Phase 17 has two parallel concerns: (1) VM state rollback on runtime errors so that a failed input leaves `vm->globals` unchanged, and (2) a comprehensive parity test suite proving every language feature works in the REPL identically to script mode.

The VM state rollback work is the only new implementation required. The `runtime_error()` function already uses `format_diagnostic()` with source line + caret display — it is already at script-mode quality. Both parse errors and type errors in the REPL already have source context (verified in Phase 16). The single remaining gap is the atomic VM globals rollback: `OP_DEFINE_GLOBAL` writes directly to `vm->globals` during execution, so a runtime error partway through an input leaves the table in a partially-written state.

The snapshot-and-restore strategy mirrors the already-working atomic patterns in the compiler (`commit_pending_globals` / `discard_pending_globals`) and type checker (`harvest_new_definitions` called on success only). The snapshot is a shallow copy of the `Table` backing array plus deep copies of the `GlobalEntry*` values (one `malloc` per pre-existing entry). On `INTERPRET_OK`, the snapshot is discarded; on `INTERPRET_RUNTIME_ERROR`, the snapshot is restored by overwriting `vm->globals` and freeing the orphaned entries from the failed execution.

**Primary recommendation:** Implement VM globals snapshot-and-restore in `repl_execute()` surrounding `vm_interpret()`, then build the parity test suite using the existing `ReplSession` infrastructure.

---

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions

**VM State Rollback:**
- Snapshot-and-restore approach: copy the globals table before each `vm_interpret()`, restore on `INTERPRET_RUNTIME_ERROR`, discard snapshot on `INTERPRET_OK`
- Globals table only — the stack and call frames reset naturally between REPL inputs; compiler and checker already have atomic semantics
- Full rollback including mutations to existing globals (e.g., `mut x` reassigned during a failed input gets restored to its previous value)
- Orphaned objects (allocated during failed input but no longer referenced) are NOT tracked — cleaned up at VM shutdown. Acceptable memory leak per failed input
- No deferred-commit or two-pass approach — snapshot is simpler and matches existing atomic patterns in compiler/checker

**Script Parity Testing:**
- Comprehensive test suite covering every language feature in the REPL: closures, arrays, dicts, sets, tuples, matrices, breed (fields, tricks, inheritance), pattern matching (dig/bone), modules (retrieve), default parameters, for loops (range + while), nested control flow, string methods, type coercion
- Both single-input tests (feature works within one REPL input) and cross-input tests (define in one input, use in next)
- Each feature gets a good-bad-good error recovery sequence verifying state survives errors
- Rely on existing ctest suite for script-mode regression — no new script-mode tests needed

**Error Message Quality:**
- Identical format to script mode — same source line display, caret positioning, dog-themed wording
- Only difference: filename shows `<repl>` instead of `.poodle` path (already the case)
- All three error types must show source line + caret: parse errors (already working), type errors (already working), runtime errors (needs audit — `runtime_error()` may not show source context)
- No ANSI color for now — plain text only
- Runtime errors inside function calls must show stack trace (match script-mode behavior)

**Recovery UX:**
- Silent recovery: show the error message, return to the normal dog emoji prompt. No "(state unchanged)" confirmation
- Same prompt always — no visual indicator of previous error
- `bark()` output from partially-executed failed input stays visible (already printed to stdout, can't un-print)
- Stack traces shown for errors inside function calls, matching script mode

### Claude's Discretion

- Exact snapshot/restore implementation (shallow copy vs deep copy of globals table entries)
- How to handle the snapshot for very large globals tables (optimization if needed)
- Test organization and naming conventions for parity tests
- Whether runtime_error() needs refactoring or just a wrapper to add source context

### Deferred Ideas (OUT OF SCOPE)

None — discussion stayed within phase scope
</user_constraints>

---

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|-----------------|
| PARITY-01 | All language features work identically in REPL and script mode | Parity test suite; `ReplSession` infrastructure already in `test_integration.c` handles the full pipeline for every feature |
| PARITY-03 | Error messages in REPL match script mode quality and formatting | `runtime_error()` already uses `format_diagnostic()` with source+caret; parse and type errors already working; only runtime error audit needed |
</phase_requirements>

---

## Standard Stack

This phase uses only Pepper's own C infrastructure — no external libraries.

### Core
| Component | Location | Purpose |
|-----------|----------|---------|
| `Table` | `src/common/table.h` / `table.c` | VM globals backing store — what we snapshot |
| `GlobalEntry` | `src/vm/vm.h` | Heap-allocated value wrapper in `vm->globals` — what we copy |
| `vm_interpret()` | `src/vm/vm.c:2935` | Entry point surrounding which we add snapshot/restore |
| `repl_execute()` | `src/repl/repl.c:246` | Call site where snapshot logic lives |
| `format_diagnostic()` | `src/diagnostic/diagnostic.c:151` | Already used by `runtime_error()` for source+caret display |
| `ReplSession` | `tests/test_integration.c:116` | Test helper — VM + CompilerGlobals + CheckerState lifecycle |

### Supporting
| Component | Location | Purpose |
|-----------|----------|---------|
| `commit_pending_globals` / `discard_pending_globals` | `src/compiler/compiler.c:174,197` | Pattern to mirror in VM snapshot |
| `harvest_new_definitions` | `src/checker/checker.c:4232` | Pattern to mirror — called on success only |
| `repl_input` / `repl_input_silent` | `tests/test_integration.c:144,178` | Existing test helpers to build parity tests upon |

---

## Architecture Patterns

### Pattern 1: VM Globals Snapshot-and-Restore

**What:** Before calling `vm_interpret()` in `repl_execute()`, snapshot the current state of `vm->globals`. On `INTERPRET_OK`, free the snapshot. On `INTERPRET_RUNTIME_ERROR`, restore the snapshot.

**Structural insight about `Table` and `GlobalEntry`:**
- `vm->globals` is a `Table` (open-addressing hash table backed by `Entry* entries`, int `count`, int `capacity`)
- Each `Entry.value` is a `GlobalEntry*` (heap-allocated via `malloc` in `OP_DEFINE_GLOBAL`)
- A snapshot must save: the `Entry[]` array contents AND a copy of each `GlobalEntry` value pointed to by each entry
- On restore: overwrite `vm->globals.entries[i].value` with the saved `GlobalEntry*` copies, remove any new entries added during the failed input, restore count/capacity

**Recommended snapshot structure:**
```c
typedef struct {
    Entry*       entries;        /* malloc'd copy of the entries array */
    int          capacity;       /* snapshot capacity */
    int          count;          /* snapshot count */
    GlobalEntry** saved_values;  /* malloc'd parallel array: copy of each GlobalEntry */
    int          saved_count;    /* number of entries saved */
} GlobalsSnapshot;
```

**Alternative (simpler): key-value list snapshot**

Since natives are pre-registered and immutable, and the typical REPL session has O(10s) of user-defined globals, a simpler approach is to save only the user-defined entries as a list:

```c
typedef struct {
    const char*  key;          /* pointer to interned string (stable, no copy needed) */
    int          key_len;
    GlobalEntry  entry_copy;   /* shallow Value copy + is_mutable flag */
    bool         existed;      /* true = update existing, false = new entry to remove */
} SnapshotEntry;
```

Walk `vm->globals` entries before `vm_interpret()`, save all non-native entries. On rollback: for each snapshot entry that `existed=true`, restore its `GlobalEntry` value; for each new entry added during the failed run (not in snapshot), call `table_delete()`.

**Why this is simpler:** No need to copy the full hash table structure. We only need to undo writes. Identifying "new entries" can be done by comparing against the snapshot's key set.

**Recommended approach (matches CONTEXT.md "shallow copy vs deep copy" discretion):**

Full table snapshot is safest and avoids edge cases with tombstones and hash table resizing. Allocate a copy of `entries[]` and a copy of each `GlobalEntry` pointed to. On restore, swap the entries array back and free the orphaned GlobalEntry* objects created during the failed run.

```c
/* In repl_execute(), before vm_interpret() */
GlobalsSnapshot snap = globals_snapshot_create(&vm->globals);
InterpretResult result = vm_interpret(vm, comp.function, input, "<repl>");
if (result == INTERPRET_OK) {
    globals_snapshot_discard(&snap);
} else {
    globals_snapshot_restore(&vm->globals, &snap);
}
```

**Key implementation note — OP_DEFINE_GLOBAL behavior:**
```c
/* From vm.c:1466 — OP_DEFINE_GLOBAL */
GlobalEntry* existing = (GlobalEntry*)table_get(&vm->globals, name->chars, name->length);
if (existing != NULL) {
    existing->value = val;       /* mutates in-place — snapshot must save original value */
    existing->is_mutable = ...;
    DISPATCH();
}
/* New entry: */
GlobalEntry* entry = (GlobalEntry*)malloc(sizeof(GlobalEntry));
table_set(&vm->globals, name->chars, name->length, entry);
```

Two rollback scenarios:
1. **New global defined then runtime error**: `table_set` added a new `Entry` and new `GlobalEntry*`. Restore = `table_delete` + `free(GlobalEntry*)`.
2. **Existing global mutated (`OP_SET_GLOBAL`) then runtime error**: `entry->value` was overwritten in-place. Restore = put back the original `Value`.

The full table copy approach handles both uniformly: compare post-run entries against snapshot to identify new keys, restore `GlobalEntry` values for pre-existing keys from saved copies.

### Pattern 2: Runtime Error Quality Audit

**Verified finding (HIGH confidence):** `runtime_error()` in `src/vm/vm.c:78-118` already calls `format_diagnostic()` which produces source line + caret output. The source text comes from `frame->source` which is set from the input passed to `vm_interpret()`.

**Confirmed:** REPL runtime errors DO show source context. The `<repl>` filename is already passed via `repl_execute()` → `vm_interpret(vm, ..., input, "<repl>")` → `frame->file_path = file_path`.

**Verified:** Stack traces are already emitted by `runtime_error()` (lines 110-117 in vm.c):
```c
for (int i = vm->frame_count - 1; i >= 0; i--) {
    CallFrame* f = &vm->frames[i];
    ...
    fprintf(stderr, "  at %s (%s:%d)\n", name, path, ln);
}
```

**Remaining audit item:** When a function defined in a *previous* REPL input is called in the *current* input and throws a runtime error, `new_frame->source = frame->source` (vm.c:1620) means the function frame gets the *current* input's source string, but the function's chunk was compiled with the *previous* input's line numbers. This could produce misaligned source display. This is a known limitation to document and accept — it only affects cross-input function errors, not single-input errors. The CONTEXT.md decision "only difference: filename shows `<repl>`" implicitly accepts this.

### Pattern 3: Parity Test Organization

**Existing infrastructure:** `ReplSession` in `test_integration.c:116` already composes VM + CompilerGlobals + CheckerState for multi-input testing. The `repl_input()` and `repl_input_silent()` helpers run the full pipeline.

**Test categories from CONTEXT.md decisions:**

| Category | Test Type | Pattern |
|----------|-----------|---------|
| Closures | Single-input + cross-input | Define closure fn in one input, call in next |
| Arrays | Single-input + cross-input + mutation error rollback | Push/pop/index in REPL |
| Dicts | Single-input + cross-input | Dict creation, field access |
| Sets | Single-input + cross-input | Set creation, add/contains |
| Tuples | Single-input | Tuple creation and index |
| Matrices | Single-input | Matrix creation and operations |
| Breed (fields+tricks) | Cross-input | Define breed in one input, instantiate in next |
| Breed (inheritance) | Cross-input | Define parent then child |
| Pattern matching (dig/bone) | Single-input | Value/type/wildcard/binding/guard patterns |
| Modules (retrieve) | Cross-input | Retrieve in one input, use in next |
| Default parameters | Cross-input | Define fn with defaults in one input, call in next |
| For loops (range + while) | Single-input | Loop constructs within one REPL input |
| Nested control flow | Single-input | sniff inside loop inside fn |
| String methods | Single-input + cross-input | .length(), .split(), etc. |
| Good-bad-good recovery | Per feature | Define, trigger runtime error, verify state intact |

**Test naming convention (recommendation):**
```
test_repl_parity_{feature}_{scope}
test_repl_recovery_{feature}_runtime_error
```
Examples:
- `test_repl_parity_closure_cross_input`
- `test_repl_parity_array_single_input`
- `test_repl_parity_breed_inheritance_cross_input`
- `test_repl_recovery_array_runtime_error` (index OOB error, state preserved)

### Anti-Patterns to Avoid

- **Freeing GlobalEntry* objects that are still referenced**: After rollback, the failed execution's newly-created `GlobalEntry*` objects must be freed, but pre-existing ones (whose copies we restored) must NOT be freed — they are still live in the table.
- **Snapshot during compilation, not execution**: The snapshot must be taken immediately before `vm_interpret()` (after `compile_repl_persistent()` succeeds), because compilation already has its own atomic semantics via `commit_pending_globals`.
- **Rolling back the checker state on VM runtime error**: The checker's `harvest_new_definitions` runs on successful compilation, before `vm_interpret()`. If a runtime error occurs, the checker state has already been updated. The checker state needs rollback too — but CONTEXT.md says "compiler and checker already have atomic semantics". IMPORTANT NUANCE: this is NOT true for runtime errors — the checker commits on compile success, which happens before VM execution. This must be investigated.

---

## Don't Hand-Roll

| Problem | Don't Build | Use Instead |
|---------|-------------|-------------|
| Table deep copy | Custom serialization | Copy `Entry[]` array directly (memcpy) + malloc+copy each `GlobalEntry*` |
| Runtime error source display | Custom formatter | `format_diagnostic()` already works correctly |
| REPL test infrastructure | New test harness | `ReplSession` + `repl_input()` / `repl_input_silent()` |

---

## Common Pitfalls

### Pitfall 1: Checker State Not Rolled Back on VM Runtime Error

**What goes wrong:** The checker's `harvest_new_definitions` is called after `check_repl()` succeeds and after `compile_repl_persistent()` succeeds — but *before* `vm_interpret()`. If `vm_interpret()` returns `INTERPRET_RUNTIME_ERROR`, the checker state has already added the new symbols. On the next input, the checker believes those symbols exist but the VM's globals table was restored to not have them.

**Why it happens:** The user decision says "compiler and checker already have atomic semantics" but this refers to the compile-time error path. Runtime errors are a different path where both compiler and checker have already committed.

**How to avoid:** Phase 17 must also snapshot and restore the `CheckerState` before `check_repl()` (or provide `checker_state_rollback()` mirroring the VM rollback). Alternatively: snapshot checker state before `check_repl()` and restore it alongside the VM globals on runtime error. The checker state consists of `state->symbols` Table and `state->functions` Table and `state->breeds` Table — all malloc'd with `checker_strdup`. Full rollback requires saving the entry counts and re-deleting newly added entries.

**Warning signs:** After a runtime error, subsequent valid inputs fail with "undefined variable" for names that were defined in the failed input but not yet usable — because the checker says they exist (and type-checks their use) but the VM doesn't have them.

**Simplest approach:** Snapshot `CheckerState` (count of symbols/functions/breeds) before `check_repl()` and roll back by deleting entries added beyond the snapshot count. Or: take the snapshot of CheckerState before the full pipeline (parse + check + compile + run) and restore all three states on VM runtime error.

### Pitfall 2: Table Resize During Snapshot Invalidates Entry Pointers

**What goes wrong:** `vm->globals` may resize (via `adjust_capacity`) during `vm_interpret()` if many new globals are defined. If we saved a pointer to the original `entries[]` array, it becomes dangling after resize.

**How to avoid:** Copy the entries array by value (memcpy into a fresh allocation at snapshot time). On restore, copy the original entries back or swap the table's `entries` pointer with the saved copy.

**Recommended:** Save `{entries_copy, capacity, count}` at snapshot. On restore: free the current `entries` (but first free new `GlobalEntry*` objects), then assign `vm->globals.entries = entries_copy; vm->globals.capacity = snap.capacity; vm->globals.count = snap.count;`.

### Pitfall 3: Freeing GlobalEntry* Values Twice

**What goes wrong:** If a pre-existing global entry's `GlobalEntry*` was overwritten by OP_DEFINE_GLOBAL (the "allow redefinition" path at vm.c:1474-1479), the snapshot saved the old `GlobalEntry*`. On rollback, if we simply free the current table's `GlobalEntry*` objects and restore the old ones, we might double-free if the old `GlobalEntry*` is the same pointer (which it is for the overwrite-in-place case).

**How to avoid:** For the overwrite-in-place case (`existing != NULL`), OP_DEFINE_GLOBAL mutates the existing `GlobalEntry*` directly (updates `.value` and `.is_mutable`) — it does NOT allocate a new `GlobalEntry*`. Therefore:
- Snapshot must copy the `GlobalEntry` struct **by value** (not just the pointer), into a fresh allocation.
- On restore: write the saved struct value back to the existing `GlobalEntry*` location.
- No free needed for pre-existing entries — the pointer is unchanged.

For new entries (not in snapshot): these have a new `GlobalEntry*` that must be freed AND the table entry must be deleted.

### Pitfall 4: Cross-Input Source Line Display Mismatch

**What goes wrong:** When a function defined in input N is called in input N+1 and triggers a runtime error, `new_frame->source = frame->source` (vm.c:1620) assigns the *current* input's source to the function's call frame. But the function's chunk was compiled with line numbers from input N's source. `format_diagnostic()` will display the wrong source line.

**How to avoid:** This is a known limitation accepted by the user decisions. Document it. The error message will show the file/line/column correctly (pointing to the function definition's line), but the source display may show the wrong line. This is acceptable per CONTEXT.md.

### Pitfall 5: OP_SET_GLOBAL Mutations Not Caught by Entry-Count Snapshot

**What goes wrong:** `OP_SET_GLOBAL` (vm.c:1488) mutates an existing `GlobalEntry.value` in-place without adding a new table entry. An entry-count-based snapshot (saving only the count) would miss this.

**How to avoid:** The snapshot must copy each `GlobalEntry` struct by value, not just the table count. The full entry-copy approach handles this correctly.

---

## Code Examples

### Snapshot/Restore Pattern (recommended implementation)

```c
/* Snapshot state for vm->globals before vm_interpret() */
typedef struct {
    /* Saved table layout */
    Entry*  saved_entries;    /* malloc'd copy of vm->globals.entries array */
    int     saved_capacity;
    int     saved_count;
    /* Saved GlobalEntry values (parallel to saved_entries — NULL for empty slots) */
    GlobalEntry** saved_global_copies; /* malloc'd array[saved_capacity] */
} GlobalsSnapshot;

/* Take snapshot. Call immediately before vm_interpret() in repl_execute(). */
static GlobalsSnapshot globals_snapshot_take(Table* globals) {
    GlobalsSnapshot snap;
    snap.saved_capacity = globals->capacity;
    snap.saved_count    = globals->count;

    if (globals->capacity == 0) {
        snap.saved_entries        = NULL;
        snap.saved_global_copies  = NULL;
        return snap;
    }

    /* Copy the entries array */
    snap.saved_entries = malloc(sizeof(Entry) * (size_t)globals->capacity);
    memcpy(snap.saved_entries, globals->entries,
           sizeof(Entry) * (size_t)globals->capacity);

    /* Deep-copy each GlobalEntry value */
    snap.saved_global_copies = calloc((size_t)globals->capacity,
                                       sizeof(GlobalEntry*));
    for (int i = 0; i < globals->capacity; i++) {
        Entry* e = &globals->entries[i];
        if (e->is_occupied && !e->is_tombstone && e->value != NULL) {
            GlobalEntry* ge = (GlobalEntry*)e->value;
            GlobalEntry* copy = malloc(sizeof(GlobalEntry));
            *copy = *ge;  /* shallow copy of Value + is_mutable */
            snap.saved_global_copies[i] = copy;
        }
    }
    return snap;
}

/* Restore snapshot on runtime error. */
static void globals_snapshot_restore(Table* globals, GlobalsSnapshot* snap) {
    /* Free any GlobalEntry* objects that were NEW (not in snapshot).
     * These are in current table but not in snap. */
    for (int i = 0; i < globals->capacity; i++) {
        Entry* e = &globals->entries[i];
        if (!e->is_occupied || e->is_tombstone || e->value == NULL) continue;
        /* Check if this slot was occupied in the snapshot */
        bool was_in_snap = (i < snap->saved_capacity) &&
                           snap->saved_entries[i].is_occupied &&
                           !snap->saved_entries[i].is_tombstone;
        if (!was_in_snap) {
            free(e->value);  /* free the newly-created GlobalEntry* */
        }
    }

    /* Restore the entries array */
    free(globals->entries);
    globals->entries  = snap->saved_entries;
    globals->capacity = snap->saved_capacity;
    globals->count    = snap->saved_count;
    snap->saved_entries = NULL;

    /* Restore GlobalEntry values for pre-existing entries */
    for (int i = 0; i < globals->capacity; i++) {
        Entry* e = &globals->entries[i];
        if (e->is_occupied && !e->is_tombstone &&
            snap->saved_global_copies[i] != NULL) {
            /* Write saved value back to the live GlobalEntry* */
            GlobalEntry* live = (GlobalEntry*)e->value;
            *live = *snap->saved_global_copies[i];
            free(snap->saved_global_copies[i]);
            snap->saved_global_copies[i] = NULL;
        }
    }

    free(snap->saved_global_copies);
    snap->saved_global_copies = NULL;
}

/* Discard snapshot on success. */
static void globals_snapshot_discard(GlobalsSnapshot* snap) {
    for (int i = 0; i < snap->saved_capacity; i++) {
        if (snap->saved_global_copies && snap->saved_global_copies[i]) {
            free(snap->saved_global_copies[i]);
        }
    }
    free(snap->saved_global_copies);
    free(snap->saved_entries);
    snap->saved_entries = NULL;
    snap->saved_global_copies = NULL;
}
```

**Integration in `repl_execute()` (src/repl/repl.c:291):**
```c
/* Execute -- with globals snapshot for runtime error recovery */
GlobalsSnapshot snap = globals_snapshot_take(&vm->globals);
InterpretResult result = vm_interpret(vm, comp.function, input, "<repl>");
if (result == INTERPRET_OK) {
    globals_snapshot_discard(&snap);
} else {
    globals_snapshot_restore(&vm->globals, &snap);
    /* Also restore checker_state (see Pitfall 1) */
}
```

### CheckerState Rollback Approach

The `CheckerState` has three tables: `state->symbols`, `state->functions`, `state->breeds`. The simplest rollback approach:

```c
/* Before check_repl() in repl_execute(): */
int symbols_count_before  = checker_state->symbols.count;
int functions_count_before = checker_state->functions.count;
int breeds_count_before    = checker_state->breeds.count;

/* ... parse + check + compile + vm_interpret ... */

/* On INTERPRET_RUNTIME_ERROR: */
checker_state_rollback(checker_state,
                       symbols_count_before,
                       functions_count_before,
                       breeds_count_before);
```

However, rolling back a hash table by count is non-trivial (can't just truncate entries — they're scattered). The safer approach: snapshot checker state the same way as VM globals (save a copy of each table's entries before `check_repl()`).

**Alternative (simpler):** Move the checker's `harvest_new_definitions` call to run only after `vm_interpret()` succeeds. This avoids any rollback — if the VM fails, nothing was committed to checker state. This would require restructuring `check_repl()` to not call `harvest_new_definitions` internally, but instead return the set of new definitions to the caller, who commits them after VM success.

**Recommended:** The "move harvest after vm_interpret" approach is architecturally cleaner and matches the spirit of atomic semantics. However, it requires modifying the checker's API. The simpler full-snapshot approach has higher implementation certainty.

### Example Parity Test (good-bad-good pattern)

```c
/* PARITY-01: Array runtime error does not corrupt state */
void test_repl_recovery_array_runtime_error(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Good: define array */
    InterpretResult r1 = repl_input_silent(&s, "let arr: array[int] = [1, 2, 3]\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Bad: out-of-bounds index (runtime error) */
    InterpretResult r2 = repl_input_silent(&s, "bark(arr[99])\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_RUNTIME_ERROR, r2);

    /* Good: arr should still be [1, 2, 3] */
    InterpretResult r3 = repl_input(&s, "bark(arr[0])\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r3);
    TEST_ASSERT_EQUAL_STRING("1\n", captured_output);

    repl_session_free(&s);
}

/* PARITY-01: Closure works identically in REPL as in script */
void test_repl_parity_closure_cross_input(void) {
    ReplSession s;
    repl_session_init(&s);

    /* Define closure factory in one input */
    InterpretResult r1 = repl_input_silent(&s,
        "fn make_adder(n: int):\n"
        "    fn adder(x: int): int:\n"
        "        fetch x + n\n"
        "    fetch adder\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r1);

    /* Use closure in next input */
    InterpretResult r2 = repl_input_silent(&s, "let add5 = make_adder(5)\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r2);

    InterpretResult r3 = repl_input(&s, "bark(add5(3))\n");
    TEST_ASSERT_EQUAL_INT(INTERPRET_OK, r3);
    TEST_ASSERT_EQUAL_STRING("8\n", captured_output);

    repl_session_free(&s);
}
```

---

## Critical Finding: Checker State + VM State Must Both Be Rolled Back

**Confidence: HIGH** (derived from direct code analysis)

`repl_execute()` calls the pipeline in this order:
1. `parse()` — no persistent state change
2. `check_repl()` — calls `harvest_new_definitions` on success → modifies `checker_state` (COMMITTED)
3. `compile_repl_persistent()` — calls `commit_pending_globals` on success → modifies `CompilerGlobals` (COMMITTED)
4. `vm_interpret()` — modifies `vm->globals` directly → NO rollback currently

If step 4 fails with `INTERPRET_RUNTIME_ERROR`, steps 2 and 3 have already committed. The checker state and compiler globals believe the new definitions exist, but the VM doesn't have them. This causes the following failure mode on the *next* input:

- Input N: `let x: int = 5; bark(1/0)` — runtime error
  - Checker commits `x: int` to persistent symbols
  - Compiler commits `x` to CompilerGlobals
  - VM writes `x` to vm->globals then hits runtime error
  - (Without Phase 17): vm->globals still has `x` partially (may or may not have written it before the error)
- Input N+1: `bark(x)` — checker says `x` exists (type-checks OK), compiler knows `x` is global → emits OP_GET_GLOBAL → VM finds `x` → works if `x` was written before the error

The checker state consistency is the subtler problem. If `let x: int = 5` executed successfully (OP_DEFINE_GLOBAL ran) but a later statement in the same input caused a runtime error, `x` IS in `vm->globals`. The checker and compiler believing `x` exists is CORRECT. The problem is only when OP_DEFINE_GLOBAL for `x` had NOT yet run when the error occurred (error before the define).

**Conclusion:** The most critical rollback is the VM globals. Checker and compiler state rollback matters for a specific edge case: runtime errors that occur BEFORE some of the OP_DEFINE_GLOBAL instructions in the input. Since the checker/compiler commit ALL definitions for the input (before VM runs), but the VM may only have written SOME of them before the error, there's a mismatch. The snapshot-and-restore of vm->globals handles this correctly.

For the checker/compiler mismatch: since checker/compiler committed ALL definitions and the VM snapshot restores vm->globals to its pre-input state (removing all), subsequent inputs that try to USE any of those names will fail at VM level ("undefined variable") even though checker says they exist. This is a real bug.

**Recommended resolution:** Also snapshot and restore CheckerState and CompilerGlobals on runtime error. The implementation for CompilerGlobals is simpler (it's a flat array, not a hash table). For CheckerState, a count-based rollback (tracking added keys) is feasible.

---

## Validation Architecture

### Test Framework
| Property | Value |
|----------|-------|
| Framework | Unity (fetched via FetchContent) |
| Config file | `tests/CMakeLists.txt` |
| Quick run command | `ctest --test-dir build -R test_integration --output-on-failure` |
| Full suite command | `ctest --test-dir build --output-on-failure -C Debug` |

### Phase Requirements → Test Map
| Req ID | Behavior | Test Type | Automated Command | File Exists? |
|--------|----------|-----------|-------------------|--------------|
| PARITY-01 | All language features in REPL | integration | `ctest --test-dir build -R test_integration` | ✅ `tests/test_integration.c` (extend) |
| PARITY-03 | Error message quality in REPL | integration (stderr capture) | `ctest --test-dir build -R test_integration` | ✅ `tests/test_integration.c` (extend) |

### Sampling Rate
- **Per task commit:** `ctest --test-dir build -R test_integration --output-on-failure`
- **Per wave merge:** `ctest --test-dir build --output-on-failure -C Debug`
- **Phase gate:** Full suite green before `/gsd:verify-work`

### Wave 0 Gaps
None — existing test infrastructure covers all phase requirements. All new tests go into `tests/test_integration.c` as additional test functions using the existing `ReplSession` pattern.

---

## Open Questions

1. **Should checker + compiler globals also be rolled back on runtime error?**
   - What we know: Checker and compiler both commit before VM runs. A runtime error leaves checker/compiler ahead of VM state.
   - What's unclear: Whether this causes actual test failures in the parity suite, or whether the good-bad-good pattern only exposes the VM gap.
   - Recommendation: Implement VM rollback first. If good-bad-good tests pass (which they likely will for simple cases), the checker/compiler mismatch only matters when the failed input has mid-input definitions (define x, then error on a later line). Add a specific test for this case to validate.

2. **Where to put the snapshot functions?**
   - Options: (a) Static helpers in `repl.c`, (b) New functions in `vm.c` / `vm.h`, (c) New file `src/repl/repl_snapshot.c`
   - Recommendation: Static helpers in `repl.c` since snapshot logic is REPL-specific and not needed by the main VM. This keeps `vm.h` clean.

3. **Parity test count: how many is comprehensive?**
   - What we know: CONTEXT.md lists ~15 feature categories, each needing single-input + cross-input + good-bad-good = 3 tests = ~45 tests minimum.
   - Recommendation: Aim for ~30-50 tests covering all CONTEXT.md categories. Prioritize good-bad-good (recovery) tests as they directly prove PARITY-01 and require the rollback mechanism.

---

## Sources

### Primary (HIGH confidence)
- Direct source inspection: `src/repl/repl.c` — `repl_execute()` implementation
- Direct source inspection: `src/vm/vm.c:2935` — `vm_interpret()` entry point
- Direct source inspection: `src/vm/vm.c:1466` — `OP_DEFINE_GLOBAL` implementation
- Direct source inspection: `src/vm/vm.c:78-118` — `runtime_error()` already uses `format_diagnostic()`
- Direct source inspection: `src/common/table.c` — Table structure and entry layout
- Direct source inspection: `src/vm/vm.h` — `GlobalEntry` struct definition
- Direct source inspection: `src/compiler/compiler.c:174-203` — `commit_pending_globals` / `discard_pending_globals` pattern
- Direct source inspection: `src/checker/checker.c:4232` — `harvest_new_definitions` — committed before VM runs
- Direct source inspection: `tests/test_integration.c:113-213` — `ReplSession` infrastructure and existing recovery tests

### Secondary (MEDIUM confidence)
- None needed — all findings are from direct codebase inspection

---

## Metadata

**Confidence breakdown:**
- VM snapshot/restore design: HIGH — direct code inspection of all relevant structures and functions
- Checker state rollback requirement: HIGH — derived from pipeline ordering in `repl_execute()`
- Runtime error message quality: HIGH — `runtime_error()` already calls `format_diagnostic()` with source
- Parity test scope: HIGH — directly from CONTEXT.md locked decisions
- Test infrastructure: HIGH — `ReplSession` already exists and is used by 20+ tests

**Research date:** 2026-03-02
**Valid until:** N/A — based entirely on internal codebase, stays valid until code changes
