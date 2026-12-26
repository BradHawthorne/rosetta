#ifndef LSP_DOCUMENT_H
#define LSP_DOCUMENT_H

#include <stddef.h>
#include <stdbool.h>
#include "lib65816_symbols.h"

typedef struct {
    char *uri;
    char *content;
    int version;
    
    /* Line index.
     *
     * Ledger LSP-04.  `line_eol[i]` is the LENGTH of the terminator that
     * followed line i in the source: 0 for the last line, 1 for LF, 2 for
     * CRLF.  Without it the model was LF-only in two places at once --
     * `lsp_doc_to_string` rejoined with `
`, so any edit rewrote a CRLF
     * document to LF, and `lsp_doc_position_offset` added `strlen(line) + 1`,
     * so a CRLF document drifted ONE BYTE PER PRECEDING LINE from the client's
     * view.  On line 200 of a CRLF file an edit landed 200 bytes early. */
    char **lines;
    unsigned char *line_eol;
    size_t line_count;
    size_t line_capacity;

    /* Cached symbols for definition lookups */
    symbol_table_t *symbols;
    int symbols_version;
} lsp_document_t;

lsp_document_t* lsp_doc_create(const char *uri, const char *content, int version);
void lsp_doc_free(lsp_document_t *doc);
void lsp_doc_update(lsp_document_t *doc, const char *content, int version);
bool lsp_doc_apply_change(lsp_document_t *doc,
                          int start_line, int start_char,
                          int end_line, int end_char,
                          const char *text, int version);

/* Get line by index (0-based) */
const char* lsp_doc_get_line(lsp_document_t *doc, size_t index);
size_t lsp_doc_get_line_length(lsp_document_t *doc, size_t index);
char* lsp_doc_to_string(lsp_document_t *doc);

#endif
