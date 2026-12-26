#include <limits.h>
#include "jsonrpc.h"
#include "document.h"
#include "doc_manager.h"
#include "analysis.h"
#include "lsp_state.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Track last active document for fallbacks */
static lsp_document_t *g_active_doc = NULL;

lsp_document_t* lsp_get_active_document(void) {
    return g_active_doc;
}

lsp_document_t* lsp_get_document(const char *uri) {
    /* Ledger LSP-03.  A request naming an UNKNOWN uri used to fall through to
     * `g_active_doc`, so `documentSymbol` for `file:///w/empty.s` answered with
     * the previous file's symbols -- stamped with that other document's uri.
     * Every caller already handles NULL by replying `null` / `[]`, which is the
     * honest answer for a document the server has not been told about.
     *
     * The fallback survives only for a request that names NO uri at all, which
     * is the case it was written for. */
    if (uri) return lsp_dm_get(uri);
    return g_active_doc;
}

static void send_diagnostics(lsp_document_t *doc, lsp_analysis_t *an) {
    /* Construct JSON for diagnostics */
    lsp_buffer_t buf;
    lsp_buffer_init(&buf);
    
    lsp_buffer_append(&buf, "{\"uri\":\"");
    lsp_buffer_append_json_string(&buf, doc && doc->uri ? doc->uri : "");
    lsp_buffer_append(&buf, "\",\"diagnostics\":[");
    
    for (size_t i = 0; i < an->diag_count; i++) {
        if (i > 0) lsp_buffer_append(&buf, ",");
        
        lsp_diagnostic_t *d = &an->diagnostics[i];
        char num[32];
        
        lsp_buffer_append(&buf, "{\"range\":{\"start\":{\"line\":");
        snprintf(num, sizeof(num), "%d", d->line);
        lsp_buffer_append(&buf, num);
        int start_col = d->column >= 0 ? d->column : 0;
        snprintf(num, sizeof(num), "%d", start_col);
        lsp_buffer_append(&buf, ",\"character\":");
        lsp_buffer_append(&buf, num);

        size_t line_len = doc ? lsp_doc_get_line_length(doc, (size_t)d->line) : 0;
        int end_col = start_col + 1;
        if (line_len > 0 && (size_t)start_col < line_len) {
            end_col = (int)line_len;
        }
        if (end_col < start_col + 1) end_col = start_col + 1;

        lsp_buffer_append(&buf, "},\"end\":{\"line\":");
        snprintf(num, sizeof(num), "%d", d->line);
        lsp_buffer_append(&buf, num);
        lsp_buffer_append(&buf, ",\"character\":");
        snprintf(num, sizeof(num), "%d", end_col);
        lsp_buffer_append(&buf, num);
        lsp_buffer_append(&buf, "}},");
        
        lsp_buffer_append(&buf, "\"severity\":");
        snprintf(num, sizeof(num), "%d", d->severity);
        lsp_buffer_append(&buf, num);
        lsp_buffer_append(&buf, ",\"message\":\"");
        lsp_buffer_append_json_string(&buf, d->message ? d->message : "");
        lsp_buffer_append(&buf, "\"}");
    }
    
    lsp_buffer_append(&buf, "]}");
    
    lsp_send_notification("textDocument/publishDiagnostics", buf.data);
    
    lsp_buffer_free(&buf);
}

void handle_did_open(const char *params) {
    char *uri = lsp_extract_json_string_path(params, "params.textDocument.uri");
    char *content = lsp_extract_json_string_path(params, "params.textDocument.text");
    if (!content) {
        content = lsp_extract_json_string_path(params, "params.text");
    }
    int version = 1;
    (void)lsp_extract_json_int_path(params, "params.textDocument.version", &version);

    if (!uri || !content) {
        free(uri);
        free(content);
        return;
    }
    
    lsp_document_t *doc = lsp_dm_open(uri, content, version);
    if (!doc) {
        free(uri);
        free(content);
        return;
    }
    g_active_doc = doc;
    
    lsp_analysis_t *an = lsp_analyze(doc);
    if (an) {
        send_diagnostics(doc, an);
        if (doc->symbols) {
            symtab_free(doc->symbols);
        }
        doc->symbols = an->symbols;
        doc->symbols_version = doc->version;
        an->symbols = NULL;
        lsp_analysis_free(an);
    }
    
    free(uri);
    free(content);
}

void handle_did_change(const char *params) {
    char *uri = lsp_extract_json_string_path(params, "params.textDocument.uri");
    char *content = lsp_extract_json_string_path(params, "params.contentChanges[0].text");
    int version = 0;
    (void)lsp_extract_json_int_path(params, "params.textDocument.version", &version);
    
    lsp_document_t *doc = lsp_get_document(uri);
    if (doc) {
        /* Ledger LSP-04: `doc->version + 1` is signed overflow (UB, and a trap
         * in the instrumented build) once a client has sent INT_MAX.  Saturate. */
        int next_version = version > 0 ? version
                         : (doc->version < INT_MAX ? doc->version + 1 : INT_MAX);
        const lsp_server_state_t *state = lsp_state_get();
        if (state && state->text_sync_kind == 2) {
            int idx = 0;
            bool applied = false;
            while (1) {
                char path[64];
                snprintf(path, sizeof(path), "params.contentChanges[%d].text", idx);
                char *change_text = lsp_extract_json_string_path(params, path);
                if (!change_text) break;

                int s_line = 0, s_char = 0, e_line = 0, e_char = 0;
                bool has_range = false;
                char range_path[64];
                snprintf(range_path, sizeof(range_path), "params.contentChanges[%d].range.start.line", idx);
                has_range = lsp_extract_json_int_path(params, range_path, &s_line);
                snprintf(range_path, sizeof(range_path), "params.contentChanges[%d].range.start.character", idx);
                has_range = has_range && lsp_extract_json_int_path(params, range_path, &s_char);
                snprintf(range_path, sizeof(range_path), "params.contentChanges[%d].range.end.line", idx);
                has_range = has_range && lsp_extract_json_int_path(params, range_path, &e_line);
                snprintf(range_path, sizeof(range_path), "params.contentChanges[%d].range.end.character", idx);
                has_range = has_range && lsp_extract_json_int_path(params, range_path, &e_char);

                if (has_range) {
                    lsp_doc_apply_change(doc, s_line, s_char, e_line, e_char, change_text, next_version);
                    applied = true;
                } else {
                    lsp_doc_update(doc, change_text, next_version);
                    applied = true;
                }

                free(change_text);
                idx++;
            }
            if (!applied && content) {
                lsp_doc_update(doc, content, next_version);
            }
        } else {
            if (content) {
                lsp_doc_update(doc, content, next_version);
            }
        }

        lsp_analysis_t *an = lsp_analyze(doc);
        if (an) {
            send_diagnostics(doc, an);
            if (doc->symbols) {
                symtab_free(doc->symbols);
            }
            doc->symbols = an->symbols;
            doc->symbols_version = doc->version;
            an->symbols = NULL;
            lsp_analysis_free(an);
        }
    }

    free(uri);
    free(content);
}

void handle_did_close(const char *params) {
    char *uri = lsp_extract_json_string_path(params, "params.textDocument.uri");
    if (uri) {
        if (g_active_doc && g_active_doc->uri && strcmp(g_active_doc->uri, uri) == 0) {
            g_active_doc = NULL;
        }
        /* Ledger LSP-05.  Closing a document left its diagnostics on screen for
         * the rest of the session: the server dropped the document but never
         * told the client, and the LSP contract puts that on the server -- the
         * client does not clear them on its own.  So a file you closed kept
         * reporting errors from a version nobody could see, and re-opening it
         * after an edit showed BOTH sets.  Publishing an empty array for the URI
         * is the protocol's own way of saying "nothing here now". */
        lsp_buffer_t buf;
        lsp_buffer_init(&buf);
        lsp_buffer_append(&buf, "{\"uri\":\"");
        lsp_buffer_append_json_string(&buf, uri);
        lsp_buffer_append(&buf, "\",\"diagnostics\":[]}");
        lsp_send_notification("textDocument/publishDiagnostics", buf.data);
        lsp_buffer_free(&buf);

        lsp_dm_close(uri);
    }
    free(uri);
}
