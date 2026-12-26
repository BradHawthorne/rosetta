#include "handlers.h"
#include "jsonrpc.h"
#include "analysis.h"
#include "lib65816_symbols.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    lsp_buffer_t *buf;
    bool first;
    const char *uri;
} symbols_ctx_t;

static bool symbols_callback(symbol_t *sym, void *user_data) {
    symbols_ctx_t *ctx = (symbols_ctx_t*)user_data;
    
    if (sym->type == SYM_UNDEFINED) return true;
    
    if (!ctx->first) lsp_buffer_append(ctx->buf, ",");
    ctx->first = false;
    
    lsp_buffer_append(ctx->buf, "{\"name\":\"");
    lsp_buffer_append_json_string(ctx->buf, sym->name);
    lsp_buffer_append(ctx->buf, "\",\"kind\":");
    
    /* Mapping SYM_* to LSP SymbolKind */
    /* 13=Variable, 12=Constant, 6=Function/Method */
    if (sym->type == SYM_EQUATE) lsp_buffer_append(ctx->buf, "12");
    else if (sym->type == SYM_LABEL || sym->type == SYM_ENTRY) lsp_buffer_append(ctx->buf, "6");
    else lsp_buffer_append(ctx->buf, "13");
    
    lsp_buffer_append(ctx->buf, ",\"location\":{\"uri\":\"");
    lsp_buffer_append_json_string(ctx->buf, ctx->uri ? ctx->uri : "");
    lsp_buffer_append(ctx->buf, "\",\"range\":{\"start\":{\"line\":");
    char num[32];
    snprintf(num, sizeof(num), "%d", sym->line);
    lsp_buffer_append(ctx->buf, num);
    lsp_buffer_append(ctx->buf, ",\"character\":0},\"end\":{\"line\":");
    lsp_buffer_append(ctx->buf, num);
    /* Ledger LSP-05.  The range end was the literal column 100 -- an assertion
     * that every symbol is exactly 100 characters wide, which makes a client
     * highlight 100 columns of whatever follows the name.  An assembly label
     * starts at column 0, so the end is its length. */
    lsp_buffer_append(ctx->buf, ",\"character\":");
    snprintf(num, sizeof(num), "%d", sym->name ? (int)strlen(sym->name) : 0);
    lsp_buffer_append(ctx->buf, num);
    lsp_buffer_append(ctx->buf, "}}}}");
    
    return true;
}

void handle_document_symbol(const char *params, char *id) {
    char *uri = lsp_extract_json_string_path(params, "params.textDocument.uri");
    lsp_document_t *doc = lsp_get_document(uri);
    if (!doc) {
        free(uri);
        lsp_send_response(id, "[]");
        return;
    }
    
    /* Re-analyze to get symbols */
    lsp_analysis_t *an = lsp_analyze(doc);
    if (!an) {
        free(uri);
        lsp_send_response(id, "[]");
        return;
    }
    
    lsp_buffer_t buf;
    lsp_buffer_init(&buf);
    lsp_buffer_append(&buf, "[");
    
    symbols_ctx_t ctx = { .buf = &buf, .first = true, .uri = doc->uri };
    symtab_iterate(an->symbols, symbols_callback, &ctx);
    
    lsp_buffer_append(&buf, "]");
    
    lsp_send_response(id, buf.data);
    
    lsp_buffer_free(&buf);
    lsp_analysis_free(an);
    free(uri);
}
