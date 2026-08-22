#ifndef PEPPER_DEBUG_H
#define PEPPER_DEBUG_H

#include "compiler/chunk.h"

/* Print a complete disassembly of a chunk to stderr.
 * Format: "== <name> ==" header followed by each instruction. */
void disassemble_chunk(Chunk* chunk, const char* name);

/* Disassemble a single instruction at the given offset.
 * Prints to stderr. Returns the offset of the next instruction. */
int disassemble_instruction(Chunk* chunk, int offset);

#endif /* PEPPER_DEBUG_H */
