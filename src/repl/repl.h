#ifndef PEPPER_REPL_H
#define PEPPER_REPL_H

/* Launch the interactive REPL. Blocks until user exits (Ctrl+D or Ctrl+C).
 * Initializes the full Pepper pipeline internally (intern table, VM, stdlib). */
void run_repl(void);

#endif /* PEPPER_REPL_H */
