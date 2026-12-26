#include "handlers.h"
#include "jsonrpc.h"
#include "analysis.h"
#include "text_utils.h"
#include "lib65816_symbols.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* Access internal analysis from main context? 
   No, analysis is transient in handle_did_open.
   We need to store the symbol table from the last analysis.
*/

/* We need a way to access the symbol table. 
   I'll modify analysis.c to store the latest symbol table in a global or attached to document.
   Currently lsp_analyze creates a NEW symbol table each time and frees it.
   I should persist it.
*/

/* For MVP: Just parse the file again? 
   Or better: lsp_doc should hold the analysis result.
*/

/* Update lsp_document_t in document.h to hold analysis result? 
   Or just a void* user_data.
*/

/* Assuming I can access the symbol table via some global or re-analysis */
/* Let's re-analyze for now as it's stateless and robust for MVP. */

void handle_definition(const char *params, char *id) {
    /* Parse position */
    int line_num = 0;
    int col_num = 0;

    (void)lsp_extract_json_int_path(params, "params.position.line", &line_num);
    (void)lsp_extract_json_int_path(params, "params.position.character", &col_num);
    if (line_num < 0) line_num = 0;
    if (col_num < 0) col_num = 0;
    char *uri = lsp_extract_json_string_path(params, "params.textDocument.uri");
    
    lsp_document_t *doc = lsp_get_document(uri);
    if (!doc) {
        free(uri);
        lsp_send_response(id, "null");
        return;
    }
    
    symbol_table_t *symbols = NULL;
    lsp_analysis_t *an = NULL;
    if (doc->symbols && doc->symbols_version == doc->version) {
        symbols = doc->symbols;
    } else {
        an = lsp_analyze(doc);
        if (!an) {
            free(uri);
            lsp_send_response(id, "null");
            return;
        }
        if (doc->symbols) {
            symtab_free(doc->symbols);
        }
        doc->symbols = an->symbols;
        doc->symbols_version = doc->version;
        symbols = doc->symbols;
        an->symbols = NULL;
        lsp_analysis_free(an);
        an = NULL;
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
    
    if (word[0]) {
        symbol_t *sym = symtab_lookup(symbols, word);
        if (sym) {
            lsp_buffer_t buf;
            lsp_buffer_init(&buf);
            
            /* Construct Location */
            lsp_buffer_append(&buf, "{\"uri\": \"");
            /* Use doc URI or sym->file if available */
            /* sym->file isn't populated by parser yet? parser.c sets line.file_name? */
            /* In analysis.c, I didn't set file_name in parsed_line_t? */
            /* parser.c sets it if provided. */
            
            if (sym->file) lsp_buffer_append_json_string(&buf, sym->file);
            else lsp_buffer_append_json_string(&buf, doc->uri);
            
            lsp_buffer_append(&buf, "\", \"range\": {");
            
            char num[128];
            snprintf(num, sizeof(num), "\"start\": {\"line\": %d, \"character\": 0},", sym->line);
            lsp_buffer_append(&buf, num);
            /* Ledger LSP-05: was the literal column 100.  An assembly label
             * starts at column 0, so the range end is its length. */
            snprintf(num, sizeof(num),
                     "\"end\": {\"line\": %d, \"character\": %d}",
                     sym->line, sym->name ? (int)strlen(sym->name) : 0);
            lsp_buffer_append(&buf, num);
            
            lsp_buffer_append(&buf, "}}");
            
            lsp_send_response(id, buf.data);
            lsp_buffer_free(&buf);
            
            free(uri);
            return;
        }
    }
    
    lsp_send_response(id, "null");
    free(uri);
}
