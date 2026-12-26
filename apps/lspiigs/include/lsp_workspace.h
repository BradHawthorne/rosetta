#ifndef LSP_WORKSPACE_H
#define LSP_WORKSPACE_H

#include <stddef.h>

void lsp_workspace_init(void);
void lsp_workspace_shutdown(void);
void lsp_workspace_set_from_initialize(const char *params_json);
void lsp_workspace_apply_change(const char *params_json);

size_t lsp_workspace_count(void);
const char* lsp_workspace_get(size_t index);

#endif
