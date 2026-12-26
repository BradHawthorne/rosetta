/**
 * @file workspace.c
 * @brief Workspace folder tracking
 */

#include "lsp_workspace.h"
#include "jsonrpc.h"
#include "platform_compat.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static char **g_folders = NULL;
static size_t g_folder_count = 0;
static size_t g_folder_cap = 0;

static void workspace_clear(void) {
    for (size_t i = 0; i < g_folder_count; i++) {
        free(g_folders[i]);
    }
    free(g_folders);
    g_folders = NULL;
    g_folder_count = 0;
    g_folder_cap = 0;
}

static bool workspace_ensure(size_t needed) {
    if (needed <= g_folder_cap) return true;
    size_t new_cap = g_folder_cap ? g_folder_cap * 2 : 8;
    while (new_cap < needed) new_cap *= 2;
    char **new_list = realloc(g_folders, new_cap * sizeof(char *));
    if (!new_list) return false;
    g_folders = new_list;
    g_folder_cap = new_cap;
    return true;
}

static void workspace_add(const char *uri) {
    if (!uri || !*uri) return;
    for (size_t i = 0; i < g_folder_count; i++) {
        if (strcmp(g_folders[i], uri) == 0) return;
    }
    if (!workspace_ensure(g_folder_count + 1)) return;
    char *copy = strdup(uri);
    if (!copy) return;  /* Allocation failed */
    g_folders[g_folder_count++] = copy;
}

static void workspace_remove(const char *uri) {
    if (!uri || !*uri) return;
    for (size_t i = 0; i < g_folder_count; i++) {
        if (strcmp(g_folders[i], uri) == 0) {
            free(g_folders[i]);
            g_folders[i] = g_folders[g_folder_count - 1];
            g_folder_count--;
            return;
        }
    }
}

void lsp_workspace_init(void) {
    workspace_clear();
}

void lsp_workspace_shutdown(void) {
    workspace_clear();
}

void lsp_workspace_set_from_initialize(const char *params_json) {
    if (!params_json) return;

    workspace_clear();

    char *root_uri = lsp_extract_json_string_path(params_json, "params.rootUri");
    if (!root_uri) {
        root_uri = lsp_extract_json_string_path(params_json, "params.rootPath");
    }

    int idx = 0;
    while (idx < 256) {
        char path[64];
        snprintf(path, sizeof(path), "params.workspaceFolders[%d].uri", idx);
        char *uri = lsp_extract_json_string_path(params_json, path);
        if (!uri) break;
        workspace_add(uri);
        free(uri);
        idx++;
    }

    if (g_folder_count == 0 && root_uri) {
        workspace_add(root_uri);
    }

    free(root_uri);
}

void lsp_workspace_apply_change(const char *params_json) {
    if (!params_json) return;

    int idx = 0;
    while (idx < 256) {
        char path[64];
        snprintf(path, sizeof(path), "params.event.added[%d].uri", idx);
        char *uri = lsp_extract_json_string_path(params_json, path);
        if (!uri) break;
        workspace_add(uri);
        free(uri);
        idx++;
    }

    idx = 0;
    while (idx < 256) {
        char path[64];
        snprintf(path, sizeof(path), "params.event.removed[%d].uri", idx);
        char *uri = lsp_extract_json_string_path(params_json, path);
        if (!uri) break;
        workspace_remove(uri);
        free(uri);
        idx++;
    }
}

size_t lsp_workspace_count(void) {
    return g_folder_count;
}

const char* lsp_workspace_get(size_t index) {
    if (index >= g_folder_count) return NULL;
    return g_folders[index];
}
