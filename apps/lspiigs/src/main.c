#include "rosetta_version.h"
#include "rosetta_build_commit.h"   /* ROS-3: --version names the commit */
#include "jsonrpc.h"
#include "handlers.h"
#include "doc_manager.h"
#include "lsp_state.h"
#include "lsp_workspace.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char *argv[]) {
    /* Ledger DOC-03: `lspiigs --version` IGNORED the flag and started the
     * language server, so a caller probing for a version hung waiting on a
     * JSON-RPC stream that never came. */
    for (int vi = 1; vi < argc; vi++) {
        if (strcmp(argv[vi], "--version") == 0) {
            printf("lspiigs %s (Project Rosetta Toolchain)\n",
                   LSPIIGS_VERSION_STRING);
            printf("commit %s\n", ROSETTA_GIT_COMMIT);
            return 0;
        }
        if (strcmp(argv[vi], "--help") == 0 || strcmp(argv[vi], "-h") == 0) {
            printf("lspiigs %s -- Rosetta language server (stdio JSON-RPC)\n"
                   "Usage: lspiigs            start the server on stdin/stdout\n"
                   "       lspiigs --version  print the version and exit\n",
                   LSPIIGS_VERSION_STRING);
            return 0;
        }
    }
    fprintf(stderr, "Rosetta LSP started\n");
    lsp_dm_init();
    lsp_state_init();
    lsp_workspace_init();
    
    while (1) {
        /* Ledger LSP-04: a malformed message must not end the server.  Only a
         * clean EOF does; a framing error is answered and the stream resynced. */
        lsp_read_status_t rstatus = LSP_READ_OK;
        char *msg = lsp_read_message_ex(&rstatus);
        if (msg && rstatus == LSP_READ_PROTOCOL_ERROR) {
            /* Garbage was skipped to reach this message: report it, then serve
             * the message anyway -- dropping it would punish the client for the
             * previous sender's mistake. */
            fprintf(stderr, "lspiigs: skipped malformed framing before this "
                            "message\n");
            lsp_send_error_raw("null", LSP_ERR_PARSE,
                               "Malformed message framing (skipped)");
        }
        if (!msg) {
            if (rstatus == LSP_READ_PROTOCOL_ERROR) {
                fprintf(stderr, "lspiigs: malformed message framing -- "
                                "answering and resynchronising\n");
                lsp_send_error_raw("null", LSP_ERR_PARSE,
                                   "Malformed message framing");
                continue;
            }
            break;                  /* LSP_READ_EOF: the peer closed */
        }
        
        fprintf(stderr, "Received: %s\n", msg);

        lsp_message_info_t info;
        if (!lsp_parse_message_info(msg, &info)) {
            lsp_send_error_raw("null", LSP_ERR_PARSE, "Parse error");
            free(msg);
            continue;
        }

        if (!info.valid_jsonrpc) {
            const char *bad_id = info.id_present ? info.id_raw : "null";
            lsp_send_error_raw(bad_id, LSP_ERR_INVALID_REQUEST, "Invalid Request");
            lsp_message_info_free(&info);
            free(msg);
            continue;
        }

        if (!info.method) {
            lsp_message_info_free(&info);
            free(msg);
            continue;
        }

        if (strcmp(info.method, "$/cancelRequest") == 0) {
            char *cancel_id = NULL;
            if (lsp_extract_json_raw_path_alloc(msg, "params.id", &cancel_id)) {
                lsp_cancel_add(cancel_id);
                free(cancel_id);
            }
            lsp_message_info_free(&info);
            free(msg);
            continue;
        }

        if (info.id_present && lsp_cancel_check(info.id_raw)) {
            lsp_send_error_raw(info.id_raw, LSP_ERR_REQUEST_CANCELLED, "Request cancelled");
            lsp_cancel_remove(info.id_raw);
            lsp_message_info_free(&info);
            free(msg);
            continue;
        }

        if (strcmp(info.method, "initialize") == 0) {
            char *result = handle_initialize(msg);
            if (!result) {
                lsp_send_error_raw(info.id_present ? info.id_raw : "null", LSP_ERR_INTERNAL, "Initialization failed");
            } else {
                lsp_send_response(info.id_raw ? info.id_raw : "null", result);
                free(result);
            }
        }
        else if (strcmp(info.method, "initialized") == 0) {
            /* Notification: no response */
        }
        else if (strcmp(info.method, "workspace/didChangeWorkspaceFolders") == 0) {
            lsp_workspace_apply_change(msg);
        }
        else if (strcmp(info.method, "textDocument/didOpen") == 0) {
            handle_did_open(msg);
        }
        else if (strcmp(info.method, "textDocument/didChange") == 0) {
            handle_did_change(msg);
        }
        else if (strcmp(info.method, "textDocument/didClose") == 0) {
            handle_did_close(msg);
        }
        else if (strcmp(info.method, "textDocument/completion") == 0) {
            handle_completion(msg, info.id_raw);
        }
        else if (strcmp(info.method, "completionItem/resolve") == 0) {
            handle_completion_resolve(msg, info.id_raw);
        }
        else if (strcmp(info.method, "textDocument/hover") == 0) {
            handle_hover(msg, info.id_raw);
        }
        else if (strcmp(info.method, "textDocument/definition") == 0) {
            handle_definition(msg, info.id_raw);
        }
        else if (strcmp(info.method, "textDocument/documentSymbol") == 0) {
            handle_document_symbol(msg, info.id_raw);
        }
        else if (strcmp(info.method, "workspace/symbol") == 0) {
            handle_workspace_symbol(msg, info.id_raw);
        }
        else if (strcmp(info.method, "textDocument/formatting") == 0) {
            handle_formatting(msg, info.id_raw);
        }
        else if (strcmp(info.method, "textDocument/semanticTokens/full") == 0) {
            handle_semantic_tokens_full(msg, info.id_raw);
        }
        else if (strcmp(info.method, "textDocument/semanticTokens/range") == 0) {
            handle_semantic_tokens_range(msg, info.id_raw);
        }
        else if (strcmp(info.method, "shutdown") == 0) {
            lsp_send_response(info.id_raw ? info.id_raw : "null", "null");
        }
        else if (strcmp(info.method, "exit") == 0) {
            lsp_message_info_free(&info);
            free(msg);
            break;
        } else {
            if (info.id_present && !info.id_is_null) {
                lsp_send_error_raw(info.id_raw, LSP_ERR_METHOD_NOT_FOUND, "Method not found");
            }
        }

        lsp_message_info_free(&info);
        free(msg);
    }
    
    lsp_dm_shutdown();
    lsp_workspace_shutdown();
    lsp_state_shutdown();
    return 0;
}
