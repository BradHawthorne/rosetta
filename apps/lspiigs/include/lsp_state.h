#ifndef LSP_STATE_H
#define LSP_STATE_H

#include <stdbool.h>

typedef struct {
    int text_sync_kind; /* 1 = full, 2 = incremental */
} lsp_server_state_t;

void lsp_state_init(void);
void lsp_state_shutdown(void);
const lsp_server_state_t* lsp_state_get(void);
void lsp_state_set_text_sync_kind(int kind);

void lsp_cancel_add(const char *id_raw);
bool lsp_cancel_check(const char *id_raw);
void lsp_cancel_remove(const char *id_raw);
void lsp_cancel_clear(void);

#endif
