# macOS Memory-Safety Validation

The original analysis noted that dynamic sanitizer coverage was "unavailable" on the dev host because AppleClang 17's AddressSanitizer runtime deadlocks at startup on macOS 15. For a macOS-targeted language that is not an acceptable gap. This documents the working alternative and a finding it enabled.

## The approach: Guard Malloc (+ leaks)

Apple ships **Guard Malloc** (`/usr/lib/libgmalloc.dylib`), a debugging allocator that places every allocation on its own page and makes freed pages inaccessible, so **use-after-free, double-free, and buffer overruns fault immediately** — the same class of bug ASan catches, without ASan. It needs no special build: it is injected at run time via `DYLD_INSERT_LIBRARIES`.

- **Verified effective:** a deliberate use-after-free in a small C program faults under Guard Malloc (SIGSEGV / exit 139), confirming it is not a no-op.
- **Reproducible checker:** [`scripts/memcheck-macos.sh`](../../scripts/memcheck-macos.sh) runs every test binary and example program under Guard Malloc (with `MallocScribble` + `MallocGuardEdges`) and fails on any memory error.
- **In CI:** a `memcheck-macos` job runs the script on every push/PR.
- **Leak detection:** Apple's `leaks` tool complements it (`leaks --atExit -- build-debug-nosan/pepper file.poodle`).

```bash
cmake --preset debug-nosan && cmake --build --preset debug-nosan
scripts/memcheck-macos.sh build-debug-nosan
```

Full ASan/UBSan is still available on Linux (the CI Linux jobs) or via a non-Apple LLVM (`brew install llvm`).

**Baseline result:** the entire test suite (275 Unity tests across 18 executables) and all 28 example programs run **clean** under Guard Malloc — no use-after-free, double-free, or overrun detected.

## Finding: the array refcount asymmetry (P15) is not reachable as a use-after-free

The bug report's P15 flagged that arrays `value_release` their elements on free (`object.c` `obj_release`) but never `value_retain` them on insert (`OP_ARRAY_NEW`, `OP_ARRAY_PUSH`, index-set all confirmed to skip retain), predicting an over-release / use-after-free of aliased elements.

Using Guard Malloc, this was probed with seven adversarial scenarios designed to free an array mid-execution while one of its elements is aliased elsewhere: global-array reassignment, a local array freed on function return, index-set overwrites, an array held in a dict whose entry is overwritten, a string shared between an array and a dict, and array-of-arrays freed via dict overwrite (which avoids string interning). **None produced a fault; every program returned correct results.**

**Why it is safe in practice.** Objects are created with `ref_count = 1` (`INIT_OBJ`), and that creation reference is owned by the VM's global object list until teardown. Containers retain (+1) on insert and release (−1) on overwrite/removal, so an array's count oscillates between 1 and N during execution but **never reaches 0**. `obj_release`'s element-release therefore only runs during the teardown bulk sweep (`intern_table_free`), where it is intentionally balanced. Premature free does not happen during execution, so the insert/free asymmetry cannot manifest as a use-after-free. For string elements there is a second layer of protection: interned strings carry the intern table's own reference.

**Recommendation: do not "fix" the asymmetry speculatively.** Adding `value_retain` on array insert without removing the create-at-1 / free-at-teardown model would unbalance reference counts and is more likely to introduce double-frees or leaks than to fix a real defect. The report itself rated P15 low-confidence on reachability and warned that refcount changes are subtle. The asymmetry should only be revisited as part of a deliberate, fully-validated overhaul of the VM's reference-counting discipline.

**The real cost of the incomplete refcounting is retention, not corruption.** Because the creation reference is only released at teardown, transient objects (e.g. temporaries in a long loop) stay live until the program exits. That is acceptable for batch execution but is the genuine concern for long-running REPL sessions — the known-debt item to address if/when reference counting is made complete (release on scope exit and reassignment), at which point this Guard Malloc harness is exactly the tool to validate it against regressions.
