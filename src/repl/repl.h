#ifndef PEPPER_REPL_H
#define PEPPER_REPL_H

/* Launch the interactive REPL. Blocks until user exits (Ctrl+D or Ctrl+C).
 * Initializes the full Pepper pipeline internally (intern table, VM, stdlib). */
void run_repl(void);

/* Web REPL API -- compiled only into the Emscripten/WASM build served by the
 * docs site; absent from native builds. The host page owns line editing and
 * drives the same persistent pipeline as run_repl(), one complete input at a
 * time. See src/repl/repl.c for the full contract. */
#ifdef __EMSCRIPTEN__
int web_repl_init(void);
void web_repl_eval(const char* input);
int web_repl_input_incomplete(const char* input);
const char* web_repl_completions(const char* buf);
void web_repl_shutdown(void);
#endif

#endif /* PEPPER_REPL_H */
