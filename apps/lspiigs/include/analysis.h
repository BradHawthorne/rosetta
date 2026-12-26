#ifndef LSP_ANALYSIS_H
#define LSP_ANALYSIS_H

#include "document.h"
#include "lib65816_symbols.h"

typedef struct {
    int line;
    int column;
    char *message;
    int severity; /* 1=Error, 2=Warning */
} lsp_diagnostic_t;

typedef struct {
    lsp_diagnostic_t *diagnostics;
    size_t diag_count;
    size_t diag_capacity;
    
    symbol_table_t *symbols;
} lsp_analysis_t;

lsp_analysis_t* lsp_analyze(lsp_document_t *doc);
void lsp_analysis_free(lsp_analysis_t *analysis);

#endif
