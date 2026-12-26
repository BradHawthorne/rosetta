#ifndef LSP_HANDLERS_H
#define LSP_HANDLERS_H

#include "document.h"

/* Handlers */
char* handle_initialize(const char *params);
void handle_did_open(const char *params);
void handle_did_change(const char *params);
void handle_did_close(const char *params);
void handle_completion(const char *params, char *id);
void handle_completion_resolve(const char *params, char *id);
void handle_hover(const char *params, char *id);
void handle_definition(const char *params, char *id);
void handle_document_symbol(const char *params, char *id);
void handle_workspace_symbol(const char *params, char *id);
void handle_formatting(const char *params, char *id);
void handle_semantic_tokens_full(const char *params, char *id);
void handle_semantic_tokens_range(const char *params, char *id);

/* Accessors */
lsp_document_t* lsp_get_active_document(void);
lsp_document_t* lsp_get_document(const char *uri);

#endif
