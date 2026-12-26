#include "doc_manager.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

typedef struct doc_node {
    struct doc_node *next;
    lsp_document_t *doc;
} doc_node_t;

static doc_node_t *g_docs = NULL;

void lsp_dm_init(void) {
    g_docs = NULL;
}

void lsp_dm_shutdown(void) {
    doc_node_t *node = g_docs;
    while (node) {
        doc_node_t *next = node->next;
        lsp_doc_free(node->doc);
        free(node);
        node = next;
    }
    g_docs = NULL;
}

lsp_document_t* lsp_dm_get(const char *uri) {
    if (!uri) return NULL;
    
    doc_node_t *node = g_docs;
    while (node) {
        if (strcmp(node->doc->uri, uri) == 0) {
            return node->doc;
        }
        node = node->next;
    }
    return NULL;
}

lsp_document_t* lsp_dm_open(const char *uri, const char *content, int version) {
    if (!uri || !content) return NULL;
    
    /* Check if exists */
    lsp_document_t *existing = lsp_dm_get(uri);
    if (existing) {
        lsp_doc_update(existing, content, version);
        return existing;
    }
    
    /* Create new */
    lsp_document_t *new_doc = lsp_doc_create(uri, content, version);
    if (!new_doc) return NULL;
    
    doc_node_t *node = malloc(sizeof(doc_node_t));
    if (!node) {
        lsp_doc_free(new_doc);
        return NULL;
    }
    
    node->doc = new_doc;
    node->next = g_docs;
    g_docs = node;
    
    return new_doc;
}

void lsp_dm_close(const char *uri) {
    if (!uri) return;
    
    doc_node_t **curr = &g_docs;
    while (*curr) {
        doc_node_t *entry = *curr;
        if (strcmp(entry->doc->uri, uri) == 0) {
            *curr = entry->next;
            lsp_doc_free(entry->doc);
            free(entry);
            return;
        }
        curr = &entry->next;
    }
}

void lsp_dm_iterate(lsp_dm_iter_cb cb, void *user_data) {
    if (!cb) return;
    doc_node_t *node = g_docs;
    while (node) {
        doc_node_t *next = node->next;
        if (!cb(node->doc, user_data)) {
            return;
        }
        node = next;
    }
}
