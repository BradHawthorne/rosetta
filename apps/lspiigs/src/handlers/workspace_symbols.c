/**
 * @file workspace_symbols.c
 * @brief workspace/symbol handler
 */

#include "handlers.h"
#include "jsonrpc.h"
#include "analysis.h"
#include "doc_manager.h"
#include "lib65816_symbols.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    lsp_buffer_t *buf;
    bool first;
    const char *uri;
    const char *query;
} ws_symbols_ctx_t;

static bool match_query(const char *name, const char *query) {
    if (!query || !*query) return true;
    if (!name) return false;

    const char *p = name;
    size_t qlen = strlen(query);
    for (; *p; p++) {
        if (tolower((unsigned char)*p) == tolower((unsigned char)query[0])) {
            size_t i = 0;
            while (i < qlen &&
                   tolower((unsigned char)p[i]) == tolower((unsigned char)query[i])) {
                i++;
            }
            if (i == qlen) return true;
        }
    }
    return false;
}

static bool symbols_callback(symbol_t *sym, void *user_data) {
    ws_symbols_ctx_t *ctx = (ws_symbols_ctx_t*)user_data;
    if (sym->type == SYM_UNDEFINED) return true;
    if (!match_query(sym->name, ctx->query)) return true;

    if (!ctx->first) lsp_buffer_append(ctx->buf, ",");
    ctx->first = false;

    lsp_buffer_append(ctx->buf, "{\"name\":\"");
    lsp_buffer_append_json_string(ctx->buf, sym->name);
    lsp_buffer_append(ctx->buf, "\",\"kind\":");

    if (sym->type == SYM_EQUATE) lsp_buffer_append(ctx->buf, "12");
    else if (sym->type == SYM_LABEL || sym->type == SYM_ENTRY) lsp_buffer_append(ctx->buf, "6");
    else lsp_buffer_append(ctx->buf, "13");

    lsp_buffer_append(ctx->buf, ",\"location\":{\"uri\":\"");
    if (sym->file) lsp_buffer_append_json_string(ctx->buf, sym->file);
    else lsp_buffer_append_json_string(ctx->buf, ctx->uri ? ctx->uri : "");
    lsp_buffer_append(ctx->buf, "\",\"range\":{\"start\":{\"line\":");
    lsp_buffer_append_int(ctx->buf, (int)sym->line);
    lsp_buffer_append(ctx->buf, ",\"character\":0},\"end\":{\"line\":");
    lsp_buffer_append_int(ctx->buf, (int)sym->line);
    /* Ledger LSP-05: the range end was the literal column 100.  See symbols.c. */
    lsp_buffer_append(ctx->buf, ",\"character\":");
    lsp_buffer_append_int(ctx->buf, sym->name ? (int)strlen(sym->name) : 0);
    lsp_buffer_append(ctx->buf, "}}}}");

    return true;
}

typedef struct {
    lsp_buffer_t *buf;
    bool first;
    const char *query;
} ws_iter_ctx_t;

static bool doc_iter_cb(lsp_document_t *doc, void *user_data) {
    ws_iter_ctx_t *ctx = (ws_iter_ctx_t*)user_data;
    if (!doc) return true;

    lsp_analysis_t *an = lsp_analyze(doc);
    if (!an) return true;

    ws_symbols_ctx_t sym_ctx = { .buf = ctx->buf, .first = ctx->first, .uri = doc->uri, .query = ctx->query };
    symtab_iterate(an->symbols, symbols_callback, &sym_ctx);
    ctx->first = sym_ctx.first;

    lsp_analysis_free(an);
    return true;
}

void handle_workspace_symbol(const char *params, char *id) {
    char *query = lsp_extract_json_string_path(params, "params.query");

    lsp_buffer_t buf;
    lsp_buffer_init(&buf);
    lsp_buffer_append(&buf, "[");

    ws_iter_ctx_t ctx = { .buf = &buf, .first = true, .query = query };
    lsp_dm_iterate(doc_iter_cb, &ctx);

    lsp_buffer_append(&buf, "]");

    lsp_send_response(id, buf.data);

    lsp_buffer_free(&buf);
    free(query);
}
