---
status: resolved
trigger: "SEGV crash in REPL linenoiseHistoryAdd on second input line - history pointer corruption"
created: 2026-02-26T00:00:00Z
updated: 2026-02-26T00:00:00Z
---

## Current Focus

hypothesis: CONFIRMED -- strdup implicit declaration under -std=c17 truncates 64-bit pointers
test: Add _DEFAULT_SOURCE to linenoise compilation
expecting: No more SEGV, strdup returns valid pointer
next_action: Verified and archived

## Symptoms

expected: REPL processes multiple piped input lines without crashing
actual: SEGV on second linenoiseHistoryAdd call - history[0] is corrupted to 0x50
errors: SEGV in strcmp(history[history_len-1], line) at linenoise.c:1676
reproduction: printf 'bark("line1")\nbark("line2")\n' | ./build/pepper
started: Since project configured with CMAKE_C_EXTENSIONS=OFF (-std=c17)

## Eliminated

- hypothesis: Heap buffer overflow in repl_execute (parse/compile/vm_interpret) corrupts history
  evidence: Instrumentation showed history[0]=0x50 immediately AFTER linenoiseHistoryAdd returns, before repl_execute even runs. Corruption happens inside linenoiseHistoryAdd itself.
  timestamp: 2026-02-26

- hypothesis: strdup returns valid pointer but something overwrites history[0] afterwards
  evidence: fprintf inside linenoiseHistoryAdd showed strdup returned 0x50 directly. The truncation happens at strdup call, not afterward.
  timestamp: 2026-02-26

## Evidence

- timestamp: 2026-02-26
  checked: ASAN output for crash reproduction
  found: SEGV at address 0x50 in strcmp, called from linenoiseHistoryAdd
  implication: history[0] contains 0x50 (near-NULL), a truncated pointer

- timestamp: 2026-02-26
  checked: Added instrumentation in repl.c (before/after each phase of repl_execute)
  found: history[0] is already 0x50 immediately after first linenoiseHistoryAdd returns
  implication: Corruption happens inside linenoiseHistoryAdd, not in repl_execute

- timestamp: 2026-02-26
  checked: Added instrumentation inside linenoiseHistoryAdd (printf of strdup return value)
  found: strdup returned 0x50 (a truncated pointer), not a valid heap address
  implication: strdup is not working correctly -- returning int-sized value, not pointer

- timestamp: 2026-02-26
  checked: Compiler flags for linenoise.c (forced recompile with --verbose)
  found: Compiled with -std=c17 without _POSIX_C_SOURCE/_DEFAULT_SOURCE. Compiler emits:
         "warning: implicit declaration of function 'strdup'" and
         "warning: assignment to 'char *' from 'int' makes pointer from integer without a cast"
  implication: strdup is not declared under strict C17, compiler assumes int return type,
               64-bit pointer is truncated to 32 bits producing garbage like 0x50

- timestamp: 2026-02-26
  checked: CMakeLists.txt configuration
  found: CMAKE_C_EXTENSIONS=OFF and CMAKE_C_STANDARD=17. linenoise_lib target has no
         PEPPER_WARNINGS (so -Werror doesn't catch it) and no POSIX feature macros
  implication: Root cause is build configuration: strict C17 + no POSIX feature macros + no -Werror on linenoise

## Resolution

root_cause: linenoise.c is compiled with -std=c17 (CMAKE_C_EXTENSIONS OFF) but no POSIX
feature test macros. This means POSIX functions like strdup, strcasecmp, fchmod, and fileno
are not declared by their respective headers. The compiler treats undeclared strdup as
returning int, which truncates the 64-bit heap pointer to 32 bits. The truncated value
(e.g., 0x50) is stored as history[0], and any subsequent strcmp on it causes a SEGV.

fix: Added `target_compile_definitions(linenoise_lib PRIVATE _DEFAULT_SOURCE)` to
src/CMakeLists.txt. This defines _DEFAULT_SOURCE when compiling linenoise.c, which
enables POSIX function declarations in standard headers under strict C17 mode.

verification:
- printf 'bark("line1")\nbark("line2")\n' | ./build/pepper => prints "line1\nline2" with no crash
- printf 'bark("hello")\nbark("world")\nbark("third line")\n' | ./build/pepper => 3 lines OK
- printf '1 + 2\n3 + 4\nbark("done")\n' | ./build/pepper => expressions and bark OK
- echo 'bark("single line")' | ./build/pepper => single line still works
- All 17 tests pass (ctest --test-dir build)
- Zero compiler warnings for linenoise.c (verified with --verbose build)

files_changed:
- src/CMakeLists.txt
