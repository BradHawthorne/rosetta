#include "jsonrpc.h"
#include "lsp_state.h"
#include "lsp_workspace.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char* handle_initialize(const char *params) {
    /* Ledger LSP-05.  `LSPIIGS_SYNC` is documented as being able to FORCE the
     * sync mode, and it was read first and then overwritten by whatever the
     * client asked for -- so the override could never override anything, which
     * is the one thing an override is for.  It exists to reproduce a client's
     * behaviour when debugging incremental-sync defects; a client that always
     * requests incremental made that impossible.  The env var now wins, and an
     * unrecognised value says so instead of being silently ignored. */
    int sync_kind = 2;
    int forced = 0;
    const char *env = getenv("LSPIIGS_SYNC");
    if (env && env[0]) {
        if (strcmp(env, "full") == 0)             { sync_kind = 1; forced = 1; }
        else if (strcmp(env, "incremental") == 0) { sync_kind = 2; forced = 1; }
        else {
            fprintf(stderr, "lspiigs: LSPIIGS_SYNC='%s' is not 'full' or "
                            "'incremental'; ignoring it and using the client's "
                            "requested sync mode\n", env);
        }
    }
    int client_kind = 0;
    if (params && !forced) {
        if (lsp_extract_json_int_path(params, "params.capabilities.textDocument.synchronization.change", &client_kind) ||
            lsp_extract_json_int_path(params, "params.capabilities.textDocument.syncKind", &client_kind)) {
            if (client_kind == 1 || client_kind == 2) sync_kind = client_kind;
        }
    }

    lsp_state_set_text_sync_kind(sync_kind);
    lsp_workspace_set_from_initialize(params);

    lsp_buffer_t buf;
    lsp_buffer_init(&buf);

    lsp_buffer_append(&buf, "{");
    lsp_buffer_append(&buf, "\"capabilities\":{");
    lsp_buffer_append(&buf, "\"textDocumentSync\":{");
    lsp_buffer_append(&buf, "\"openClose\":true,");
    lsp_buffer_append(&buf, "\"change\":");
    lsp_buffer_append_int(&buf, sync_kind);
    lsp_buffer_append(&buf, ",\"save\":{\"includeText\":false}");
    lsp_buffer_append(&buf, "},");
    lsp_buffer_append(&buf, "\"completionProvider\":{");
    lsp_buffer_append(&buf, "\"resolveProvider\":true,");
    lsp_buffer_append(&buf, "\"triggerCharacters\":[\".\"]");
    lsp_buffer_append(&buf, "},");
    lsp_buffer_append(&buf, "\"hoverProvider\":true,");
    lsp_buffer_append(&buf, "\"definitionProvider\":true,");
    lsp_buffer_append(&buf, "\"documentSymbolProvider\":true,");
    lsp_buffer_append(&buf, "\"workspaceSymbolProvider\":true,");
    lsp_buffer_append(&buf, "\"documentFormattingProvider\":true,");
    lsp_buffer_append(&buf, "\"semanticTokensProvider\":{");
    lsp_buffer_append(&buf, "\"legend\":{");
    lsp_buffer_append(&buf, "\"tokenTypes\":[\"keyword\",\"macro\",\"comment\",\"number\",\"string\",\"variable\",\"function\"],");
    lsp_buffer_append(&buf, "\"tokenModifiers\":[]");
    lsp_buffer_append(&buf, "},");
    lsp_buffer_append(&buf, "\"full\":true,");
    lsp_buffer_append(&buf, "\"range\":true");
    lsp_buffer_append(&buf, "},");
    lsp_buffer_append(&buf, "\"workspace\":{");
    lsp_buffer_append(&buf, "\"workspaceFolders\":{");
    lsp_buffer_append(&buf, "\"supported\":true,");
    lsp_buffer_append(&buf, "\"changeNotifications\":true");
    lsp_buffer_append(&buf, "}");
    lsp_buffer_append(&buf, "}");
    lsp_buffer_append(&buf, "},");
    lsp_buffer_append(&buf, "\"serverInfo\":{");
    lsp_buffer_append(&buf, "\"name\":\"lspiigs\",");
    lsp_buffer_append(&buf, "\"version\":\"0.2.0\"");
    lsp_buffer_append(&buf, "}");
    lsp_buffer_append(&buf, "}");

    return buf.data;
}
