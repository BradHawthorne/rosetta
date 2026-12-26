#include "handlers.h"
#include "jsonrpc.h"
#include "text_utils.h"
#include "document.h"
#include "lib65816_opcodes.h"
#include "lib65816_symbols.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

void handle_hover(const char *params, char *id) {
    /* Parse position */
    int line_num = 0;
    int col_num = 0;

    (void)lsp_extract_json_int_path(params, "params.position.line", &line_num);
    (void)lsp_extract_json_int_path(params, "params.position.character", &col_num);
    if (line_num < 0) line_num = 0;
    if (col_num < 0) col_num = 0;
    char *uri = lsp_extract_json_string_path(params, "params.textDocument.uri");
    
    /* Get document line */
    lsp_document_t *doc = lsp_get_document(uri);
    if (!doc) {
        free(uri);
        lsp_send_response(id, "null");
        return;
    }
    
    const char *line_text = lsp_doc_get_line(doc, line_num);
    if (!line_text) {
        free(uri);
        lsp_send_response(id, "null");
        return;
    }
    
    char word[64];
    /* Ledger LSP-05: `col_num` arrives as a UTF-16 code-unit offset. */
    int byte_col = lsp_utf16_col_to_byte(line_text, col_num);
    lsp_get_word_at_pos(line_text, byte_col, word, sizeof(word));
    
    if (word[0] == '\0') {
        free(uri);
        lsp_send_response(id, "null");
        return;
    }
    
    /* Check mnemonic */
    mnemonic_t m = lib65816_parse_mnemonic(word);
    if (m != I_INVALID) {
        lsp_buffer_t buf;
        lsp_buffer_init(&buf);
        
        lsp_buffer_append(&buf, "{\"contents\": {\"kind\": \"markdown\", \"value\": \"**");
        lsp_buffer_append_json_string(&buf, word);
        lsp_buffer_append(&buf, "** (65816 Instruction)\\n\\n");
        
        const opcode_info_t *infos[32];
        int count = lib65816_get_opcodes_for_mnemonic(m, infos, 32);
        
        if (count > 0 && infos[0]->name) {
             /* Use first entry name/desc if available, otherwise just list modes */
        }
        
        lsp_buffer_append(&buf, "Supported Addressing Modes:\\n");
        
        for (int i = 0; i < count; i++) {
            const char *mode_str = lib65816_addr_mode_str(infos[i]->addr_mode);
            lsp_buffer_append(&buf, "- ");
            lsp_buffer_append_json_string(&buf, mode_str);
            lsp_buffer_append(&buf, " (");
            
            char num[32];
            snprintf(num, sizeof(num), "%d", infos[i]->cycles);
            lsp_buffer_append(&buf, num);
            lsp_buffer_append(&buf, " cycles, ");

            snprintf(num, sizeof(num), "%d", infos[i]->base_size);
            lsp_buffer_append(&buf, num);
            lsp_buffer_append(&buf, " bytes)\\n");
        }
        
        lsp_buffer_append(&buf, "\"}}");
        
        lsp_send_response(id, buf.data);
        lsp_buffer_free(&buf);
        free(uri);
        return;
    }
    
    /* Check for symbol definition */
    if (doc->symbols) {
        symbol_t *sym = symtab_lookup(doc->symbols, word);
        if (sym) {
            lsp_buffer_t buf;
            lsp_buffer_init(&buf);

            lsp_buffer_append(&buf, "{\"contents\": {\"kind\": \"markdown\", \"value\": \"**");
            lsp_buffer_append_json_string(&buf, sym->name ? sym->name : word);
            lsp_buffer_append(&buf, "**");

            const char *type_str = "Label";
            switch (sym->type) {
                case SYM_EQUATE:  type_str = "Equate"; break;
                case SYM_SET:     type_str = "Variable (SET)"; break;
                case SYM_MACRO:   type_str = "Macro"; break;
                case SYM_EXTERNAL: type_str = "External"; break;
                case SYM_ENTRY:   type_str = "Entry Point"; break;
                case SYM_PROC:    type_str = "Procedure"; break;
                case SYM_LOCAL:   type_str = "Local Label"; break;
                case SYM_PRIVATE: type_str = "Private Label"; break;
                default: break;
            }

            lsp_buffer_append(&buf, " (");
            lsp_buffer_append_json_string(&buf, type_str);
            lsp_buffer_append(&buf, ")\\n\\n");

            /* Ledger LSP-05.  This printed `Value: $0000 (0)` for EVERY equate,
             * because `analysis.c` stored a hard-coded zero for every symbol.
             * A number in the answer position is read AS the answer, so the
             * wrong one is worse than none: `wInContent equ $0013` hovered as
             * zero.  Literals are now evaluated at definition time; anything
             * this server cannot evaluate is marked SYMF_FORWARD and says so,
             * quoting the defining line so the reader still gets the fact they
             * came for. */
            if (sym->type == SYM_EQUATE || sym->type == SYM_SET) {
                if (!(sym->flags & SYMF_FORWARD)) {
                    char val[48];
                    snprintf(val, sizeof(val), "Value: $%04X (%u)\\\\n",
                             sym->value, sym->value);
                    lsp_buffer_append(&buf, val);
                } else {
                    const char *defline = lsp_doc_get_line(doc, sym->line);
                    lsp_buffer_append(&buf, "Value: ");
                    if (defline) {
                        const char *q = defline;
                        while (*q && !isspace((unsigned char)*q)) q++;   /* label */
                        while (*q && isspace((unsigned char)*q)) q++;
                        while (*q && !isspace((unsigned char)*q)) q++;   /* EQU */
                        while (*q && isspace((unsigned char)*q)) q++;
                        char opnd[96];
                        size_t n = 0;
                        while (q[n] && q[n] != ';' && n + 1 < sizeof(opnd)) n++;
                        while (n > 0 && (q[n-1] == ' ' || q[n-1] == '\t')) n--;
                        memcpy(opnd, q, n);
                        opnd[n] = '\0';
                        lsp_buffer_append_json_string(&buf, opnd[0] ? opnd : "?");
                    } else {
                        lsp_buffer_append(&buf, "?");
                    }
                    lsp_buffer_append(&buf, "  (expression; not evaluated by the "
                                            "language server)\\\\n");
                }
            }

            char line_info[64];
            snprintf(line_info, sizeof(line_info), "Defined on line %u", sym->line + 1);
            lsp_buffer_append(&buf, line_info);

            lsp_buffer_append(&buf, "\"}}");

            lsp_send_response(id, buf.data);
            lsp_buffer_free(&buf);
            free(uri);
            return;
        }
    }

    /* Fallback */
    lsp_send_response(id, "null");
    free(uri);
}
