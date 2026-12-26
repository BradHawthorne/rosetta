#ifndef LSP_TEXT_UTILS_H
#define LSP_TEXT_UTILS_H

#include <stddef.h>

/**
 * Extract the word at a given column position in a line.
 * Recognizes assembly-style identifiers: alphanumeric, underscore, dot, and @ characters.
 *
 * @param line     The source line text
 * @param col      Column position (0-indexed)
 * @param word     Output buffer for the word
 * @param max_len  Size of the output buffer
 */
/* Ledger LSP-05: convert an LSP UTF-16 code-unit column to a byte
 * offset in `line`.  The two differ on every non-ASCII line. */
int lsp_utf16_col_to_byte(const char *line, int utf16_col);

void lsp_get_word_at_pos(const char *line, int col, char *word, size_t max_len);

#endif
