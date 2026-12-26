#include "handlers.h"
#include "jsonrpc.h"
#include "lib65816_opcodes.h"
#include "lib65816_symbols.h"
#include "document.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* One completion item per document symbol.  `kind` follows the LSP
 * CompletionItemKind enum: 12 Value (an equate is a constant), 6 Variable (a
 * SET is reassignable), 3 Function (a macro is invoked), 14 Keyword otherwise. */
static bool completion_add_symbol(symbol_t *sym, void *user_data) {
    struct ctx_t { lsp_buffer_t *buf; bool *first; };
    struct ctx_t *c = (struct ctx_t *)user_data;
    if (!sym || !sym->name || !sym->name[0]) return true;
    /* Scoped/mangled internal keys are not names anyone types. */
    if (sym->name[0] == '_' && sym->name[1] == 's') return true;

    int kind = 14;                       /* Keyword */
    const char *detail = "Label";
    switch (sym->type) {
        case SYM_EQUATE: kind = 12; detail = "Equate"; break;
        case SYM_SET:    kind =  6; detail = "Variable (SET)"; break;
        case SYM_MACRO:  kind =  3; detail = "Macro"; break;
        case SYM_PROC:   kind =  3; detail = "Procedure"; break;
        default:         kind = 14; detail = "Label"; break;
    }

    if (!*c->first) lsp_buffer_append(c->buf, ",");
    *c->first = false;
    lsp_buffer_append(c->buf, "{\"label\":\"");
    lsp_buffer_append_json_string(c->buf, sym->name);
    lsp_buffer_append(c->buf, "\",\"kind\":");
    lsp_buffer_append_int(c->buf, kind);
    lsp_buffer_append(c->buf, ",\"detail\":\"");
    lsp_buffer_append_json_string(c->buf, detail);
    /* Sort document symbols ahead of the instruction set. */
    lsp_buffer_append(c->buf, "\",\"sortText\":\"0");
    lsp_buffer_append_json_string(c->buf, sym->name);
    lsp_buffer_append(c->buf, "\",\"data\":\"symbol:");
    lsp_buffer_append_json_string(c->buf, sym->name);
    lsp_buffer_append(c->buf, "\"}");
    return true;
}

void handle_completion(const char *params, char *id) {
    /* Ledger LSP-05.  This did `(void)params;` and returned the same ~9.8 KB
     * list of every 65816 mnemonic plus seven hard-coded directives, for every
     * request, in every file.  The one thing a programmer completes most often --
     * a name they wrote themselves -- was the one thing it could never offer, and
     * because it always answered with SOMETHING the failure looked like a short
     * list rather than a handler that never read its arguments.
     *
     * The document's own symbols come first in the list: labels, equates and
     * macros the analysis pass already collected.  Clients sort by their own
     * rules, but `sortText` puts document symbols ahead of the instruction set,
     * which is the order a reader wants when both match a prefix. */
    char *uri = lsp_extract_json_string_path(params, "params.textDocument.uri");
    lsp_document_t *doc = uri ? lsp_get_document(uri) : NULL;
    
    lsp_buffer_t buf;
    lsp_buffer_init(&buf);
    
    lsp_buffer_append(&buf, "[");
    
    bool first = true;

    if (doc && doc->symbols) {
        struct { lsp_buffer_t *buf; bool *first; } ctx = { &buf, &first };
        symtab_iterate(doc->symbols, completion_add_symbol, &ctx);
    }
    for (int i = 0; i < I_COUNT; i++) {
        const char *name = lib65816_mnemonic_str((mnemonic_t)i);
        if (!name) continue;
        
        if (!first) lsp_buffer_append(&buf, ",");
        first = false;
        
        lsp_buffer_append(&buf, "{\"label\":\"");
        lsp_buffer_append_json_string(&buf, name);
        lsp_buffer_append(&buf, "\",\"kind\":1,\"detail\":\"65816 Opcode\",\"data\":\"opcode:");
        lsp_buffer_append_json_string(&buf, name);
        lsp_buffer_append(&buf, "\"}");
    }
    
    /* Add some directives manually */
    const char *common_directives[] = {"ORG", "DC.B", "DC.W", "START", "END", "PROC", "ENDP", NULL};
    for (int i = 0; common_directives[i]; i++) {
        if (!first) lsp_buffer_append(&buf, ",");
        first = false;
        
        lsp_buffer_append(&buf, "{\"label\":\"");
        lsp_buffer_append_json_string(&buf, common_directives[i]);
        lsp_buffer_append(&buf, "\",\"kind\":14,\"detail\":\"Directive\",\"data\":\"directive:");
        lsp_buffer_append_json_string(&buf, common_directives[i]);
        lsp_buffer_append(&buf, "\"}"); /* 14 = Keyword */
    }
    
    lsp_buffer_append(&buf, "]");
    
    lsp_send_response(id, buf.data);
    
    lsp_buffer_free(&buf);
    free(uri);
}

void handle_completion_resolve(const char *params, char *id) {
    char *data = lsp_extract_json_string_path(params, "params.data");
    char *label = lsp_extract_json_string_path(params, "params.label");

    const char *fallback = label ? label : (data ? data : "");

    lsp_buffer_t buf;
    lsp_buffer_init(&buf);

    lsp_buffer_append(&buf, "{");
    lsp_buffer_append(&buf, "\"label\":\"");
    lsp_buffer_append_json_string(&buf, fallback);
    lsp_buffer_append(&buf, "\"");

    if (data && strncmp(data, "opcode:", 7) == 0) {
        const char *mnemonic = data + 7;
        mnemonic_t m = lib65816_parse_mnemonic(mnemonic);
        if (m != I_INVALID) {
            lsp_buffer_append(&buf, ",\"detail\":\"65816 Opcode\"");
            lsp_buffer_append(&buf, ",\"documentation\":{\"kind\":\"markdown\",\"value\":\"**");
            lsp_buffer_append_json_string(&buf, mnemonic);
            lsp_buffer_append(&buf, "** opcode\"}");
        }
    } else if (data && strncmp(data, "symbol:", 7) == 0) {
        /* A name from the document being edited.  Resolve gets no document
         * URI, so this reports what the item already carries rather than
         * inventing a value -- the same rule hover follows. */
        lsp_buffer_append(&buf, ",\"detail\":\"Defined in this document\"");
        lsp_buffer_append(&buf, ",\"documentation\":{\"kind\":\"markdown\",\"value\":\"**");
        lsp_buffer_append_json_string(&buf, data + 7);
        lsp_buffer_append(&buf, "** - hover it for its value\"}");
    } else if (data && strncmp(data, "directive:", 10) == 0) {
        const char *dir = data + 10;
        lsp_buffer_append(&buf, ",\"detail\":\"Directive\"");
        lsp_buffer_append(&buf, ",\"documentation\":{\"kind\":\"markdown\",\"value\":\"**");
        lsp_buffer_append_json_string(&buf, dir);
        lsp_buffer_append(&buf, "** directive\"}");
    }

    if (data) {
        lsp_buffer_append(&buf, ",\"data\":\"");
        lsp_buffer_append_json_string(&buf, data);
        lsp_buffer_append(&buf, "\"");
    }

    lsp_buffer_append(&buf, "}");

    lsp_send_response(id, buf.data);

    lsp_buffer_free(&buf);
    free(data);
    free(label);
}
