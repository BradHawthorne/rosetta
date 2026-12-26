/**
 * @file lsp_state.c
 * @brief Global state for LSP server behavior
 */

#include "lsp_state.h"
#include "platform_compat.h"
#include <stdlib.h>
#include <string.h>

static lsp_server_state_t g_state;

static char **g_cancelled = NULL;
static size_t g_cancelled_count = 0;
static size_t g_cancelled_cap = 0;

void lsp_state_init(void) {
    g_state.text_sync_kind = 1;
    g_cancelled_count = 0;
    g_cancelled_cap = 0;
    free(g_cancelled);
    g_cancelled = NULL;
}

void lsp_state_shutdown(void) {
    lsp_cancel_clear();
}

const lsp_server_state_t* lsp_state_get(void) {
    return &g_state;
}

void lsp_state_set_text_sync_kind(int kind) {
    if (kind != 1 && kind != 2) return;
    g_state.text_sync_kind = kind;
}

static bool cancel_ensure_capacity(size_t needed) {
    if (needed <= g_cancelled_cap) return true;
    size_t new_cap = g_cancelled_cap ? g_cancelled_cap * 2 : 16;
    while (new_cap < needed) new_cap *= 2;
    char **new_list = realloc(g_cancelled, new_cap * sizeof(char *));
    if (!new_list) return false;
    g_cancelled = new_list;
    g_cancelled_cap = new_cap;
    return true;
}

void lsp_cancel_add(const char *id_raw) {
    if (!id_raw || strcmp(id_raw, "null") == 0) return;
    for (size_t i = 0; i < g_cancelled_count; i++) {
        if (strcmp(g_cancelled[i], id_raw) == 0) return;
    }
    if (!cancel_ensure_capacity(g_cancelled_count + 1)) return;
    char *copy = strdup(id_raw);
    if (!copy) return;  /* Allocation failed */
    g_cancelled[g_cancelled_count++] = copy;
}

bool lsp_cancel_check(const char *id_raw) {
    if (!id_raw || strcmp(id_raw, "null") == 0) return false;
    for (size_t i = 0; i < g_cancelled_count; i++) {
        if (strcmp(g_cancelled[i], id_raw) == 0) return true;
    }
    return false;
}

void lsp_cancel_remove(const char *id_raw) {
    if (!id_raw) return;
    for (size_t i = 0; i < g_cancelled_count; i++) {
        if (strcmp(g_cancelled[i], id_raw) == 0) {
            free(g_cancelled[i]);
            g_cancelled[i] = g_cancelled[g_cancelled_count - 1];
            g_cancelled_count--;
            return;
        }
    }
}

void lsp_cancel_clear(void) {
    for (size_t i = 0; i < g_cancelled_count; i++) {
        free(g_cancelled[i]);
    }
    free(g_cancelled);
    g_cancelled = NULL;
    g_cancelled_count = 0;
    g_cancelled_cap = 0;
}
