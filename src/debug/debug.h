#ifndef PEPPER_DEBUG_H
#define PEPPER_DEBUG_H

#include <stdio.h>
#include "compiler/chunk.h"
#include "parser/ast.h"

/* Print a complete disassembly of a chunk to stderr.
 * Format: "== <name> ==" header followed by each instruction. */
void disassemble_chunk(Chunk* chunk, const char* name);

/* Route subsequent disassembly output to a stream (default stderr). */
void disassemble_set_output(FILE* stream);

/* Disassemble a single instruction at the given offset.
 * Prints to stderr. Returns the offset of the next instruction. */
int disassemble_instruction(Chunk* chunk, int offset);

/* Print a token stream to stdout, one token per line (parity harness format):
 *   KIND\tline:column\tescaped-lexeme
 * Ends with an EOF line. Returns the number of TOKEN_ERROR tokens seen
 * (0 for clean input). Deterministic: identical input -> byte-identical dump. */
int dump_tokens(const char* source);

/* Print one line per AST node in preorder:
 *   <indent><KindName> <TypeFullName>
 * with two spaces of indent per depth level. Types come from the checker's
 * type trace (checker_type_trace_enable before check()). Deterministic:
 * identical input -> byte-identical dump. */
void dump_types_ast(const ASTNode* program);

#endif /* PEPPER_DEBUG_H */
