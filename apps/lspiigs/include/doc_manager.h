#ifndef LSP_DOC_MANAGER_H
#define LSP_DOC_MANAGER_H

#include "document.h"
#include <stdbool.h>

/* Initialize document manager */
void lsp_dm_init(void);

/* Cleanup document manager */
void lsp_dm_shutdown(void);

/* Add or update a document */
/* Takes ownership of content */
lsp_document_t* lsp_dm_open(const char *uri, const char *content, int version);

/* Get a document by URI */
lsp_document_t* lsp_dm_get(const char *uri);

/* Remove a document */
void lsp_dm_close(const char *uri);

typedef bool (*lsp_dm_iter_cb)(lsp_document_t *doc, void *user_data);
void lsp_dm_iterate(lsp_dm_iter_cb cb, void *user_data);

#endif
