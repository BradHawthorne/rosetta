/**
 * @file formatting.c
 * @brief textDocument/formatting handler
 */

#include "handlers.h"
#include "jsonrpc.h"
#include "doc_manager.h"
#include <stdlib.h>
#include <string.h>

static char* format_document_text(lsp_document_t *doc) {
    if (!doc) return NULL;

    lsp_buffer_t buf;
    lsp_buffer_init(&buf);

    for (size_t i = 0; i < doc->line_count; i++) {
        const char *line = lsp_doc_get_line(doc, i);
        if (!line) line = "";

        size_t end = strlen(line);
        while (end > 0 && (line[end - 1] == ' ' || line[end - 1] == '\t')) {
            end--;
        }

        for (size_t j = 0; j < end; j++) {
            if (line[j] == '\t') {
                lsp_buffer_append(&buf, "    ");
            } else {
                char tmp[2] = { line[j], '\0' };
                lsp_buffer_append(&buf, tmp);
            }
        }

        /* Ledger LSP-04.  This joined with LF unconditionally, and formatting
         * returns a WHOLE-DOCUMENT edit -- so formatting a CRLF file rewrote
         * every line ending in it, which is not a formatting change anyone
         * asked for and shows up as a diff on every line.  Re-emit the
         * terminator the line actually had. */
        unsigned char eol = doc->line_eol
            ? doc->line_eol[i]
            : (unsigned char)(i + 1 < doc->line_count);
        if (eol == 2) lsp_buffer_append(&buf, "\r\n");
        else if (eol == 1) lsp_buffer_append(&buf, "\n");
    }

    return buf.data;
}

void handle_formatting(const char *params, char *id) {
    char *uri = lsp_extract_json_string_path(params, "params.textDocument.uri");
    lsp_document_t *doc = lsp_get_document(uri);
    if (!doc) {
        free(uri);
        lsp_send_response(id, "[]");
        return;
    }

    char *formatted = format_document_text(doc);
    if (!formatted) {
        free(uri);
        lsp_send_response(id, "[]");
        return;
    }

    int end_line = (int)(doc->line_count ? doc->line_count - 1 : 0);
    int end_char = (int)lsp_doc_get_line_length(doc, (size_t)end_line);

    lsp_buffer_t buf;
    lsp_buffer_init(&buf);
    lsp_buffer_append(&buf, "[{\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":");
    lsp_buffer_append_int(&buf, end_line);
    lsp_buffer_append(&buf, ",\"character\":");
    lsp_buffer_append_int(&buf, end_char);
    lsp_buffer_append(&buf, "}},\"newText\":\"");
    lsp_buffer_append_json_string(&buf, formatted);
    lsp_buffer_append(&buf, "\"}]");

    lsp_send_response(id, buf.data);

    free(formatted);
    lsp_buffer_free(&buf);
    free(uri);
}
