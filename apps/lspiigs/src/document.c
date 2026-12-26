#include "document.h"
#include "platform_compat.h"
#include <stdlib.h>
#include <string.h>

/* Ledger LSP-04.  The line index recorded WHERE each line starts and threw away
 * HOW it ended: the `\r` and the `\n` were both overwritten with NUL, and
 * nothing remembered which had been there.  Two consequences, and the second is
 * the one that corrupts an edit rather than merely reformatting one:
 *
 *   * `lsp_doc_to_string` rejoined every line with `\n`, so the first edit to a
 *     CRLF document silently rewrote the whole file to LF -- and `formatting`
 *     returns a whole-document edit, so merely formatting did it.
 *   * `lsp_doc_position_offset` added `strlen(line) + 1` for every preceding
 *     line, i.e. it assumed a one-byte terminator. In a CRLF document every
 *     line drifts one byte from the client's view: on line 200 an edit lands
 *     200 bytes early, in the middle of some other line.
 *
 * `line_eol[i]` now carries the terminator length that actually followed line i
 * (0 last line, 1 LF, 2 CRLF), so both the offset arithmetic and the rejoin use
 * what the document really contains.  Mixed endings survive, because the record
 * is per line rather than a document-wide guess. */
static void build_line_index(lsp_document_t *doc) {
    if (doc->lines) free(doc->lines);
    if (doc->line_eol) free(doc->line_eol);
    doc->line_count = 0;
    doc->line_capacity = 128;
    doc->lines = calloc(doc->line_capacity, sizeof(char*));
    doc->line_eol = calloc(doc->line_capacity, sizeof(unsigned char));
    if (!doc->lines || !doc->line_eol) {
        free(doc->lines);   doc->lines = NULL;
        free(doc->line_eol); doc->line_eol = NULL;
        doc->line_capacity = 0;
        return;
    }

    char *p = doc->content;
    doc->lines[doc->line_count++] = p;

    while (*p) {
        if (*p == '\n') {
            unsigned char eol = 1;       /* LF */
            *p = '\0'; /* Terminate line */
            if (p > doc->content && p[-1] == '\r') {
                p[-1] = '\0';
                eol = 2;                 /* CRLF */
            }
            doc->line_eol[doc->line_count - 1] = eol;

            /* Add next line start */
            if (doc->line_count >= doc->line_capacity) {
                size_t new_cap = doc->line_capacity * 2;
                char **new_lines = realloc(doc->lines, new_cap * sizeof(char*));
                if (!new_lines) {
                    return;
                }
                doc->lines = new_lines;
                unsigned char *new_eol =
                    realloc(doc->line_eol, new_cap * sizeof(unsigned char));
                if (!new_eol) {
                    return;
                }
                doc->line_eol = new_eol;
                memset(doc->line_eol + doc->line_capacity, 0,
                       (new_cap - doc->line_capacity) * sizeof(unsigned char));
                doc->line_capacity = new_cap;
            }
            doc->line_eol[doc->line_count] = 0;   /* until proven otherwise */
            doc->lines[doc->line_count++] = p + 1;
        }
        p++;
    }
}

static void lsp_doc_clear_symbols(lsp_document_t *doc) {
    if (!doc) return;
    if (doc->symbols) {
        symtab_free(doc->symbols);
        doc->symbols = NULL;
    }
    doc->symbols_version = 0;
}

lsp_document_t* lsp_doc_create(const char *uri, const char *content, int version) {
    if (!uri || !content) return NULL;
    lsp_document_t *doc = calloc(1, sizeof(lsp_document_t));
    if (!doc) return NULL;
    
    doc->uri = strdup(uri);
    doc->content = strdup(content);
    doc->version = version;
    if (!doc->uri || !doc->content) {
        free(doc->uri);
        free(doc->content);
        free(doc);
        return NULL;
    }
    
    doc->symbols = NULL;
    doc->symbols_version = 0;
    build_line_index(doc);
    return doc;
}

void lsp_doc_free(lsp_document_t *doc) {
    if (!doc) return;
    lsp_doc_clear_symbols(doc);
    free(doc->uri);
    free(doc->content);
    free(doc->lines);
    free(doc->line_eol);
    free(doc);
}

void lsp_doc_update(lsp_document_t *doc, const char *content, int version) {
    if (!doc || !content) return;
    lsp_doc_clear_symbols(doc);
    free(doc->content);
    doc->content = strdup(content);
    if (!doc->content) {
        doc->content = strdup("");
        if (!doc->content) {
            doc->line_count = 0;
            doc->version = version;
            return;
        }
    }
    doc->version = version;
    build_line_index(doc);
}

const char* lsp_doc_get_line(lsp_document_t *doc, size_t index) {
    if (!doc || index >= doc->line_count) return NULL;
    return doc->lines[index];
}

size_t lsp_doc_get_line_length(lsp_document_t *doc, size_t index) {
    if (!doc || index >= doc->line_count || !doc->lines[index]) return 0;
    return strlen(doc->lines[index]);
}

char* lsp_doc_to_string(lsp_document_t *doc) {
    if (!doc || !doc->lines) return NULL;
    size_t total = 0;
    for (size_t i = 0; i < doc->line_count; i++) {
        total += strlen(doc->lines[i]);
        /* Ledger LSP-04: the terminator this line actually had, not a guess. */
        total += doc->line_eol ? doc->line_eol[i]
                               : (size_t)(i + 1 < doc->line_count);
    }

    char *out = malloc(total + 1);
    if (!out) return NULL;
    size_t pos = 0;
    for (size_t i = 0; i < doc->line_count; i++) {
        size_t len = strlen(doc->lines[i]);
        memcpy(out + pos, doc->lines[i], len);
        pos += len;
        unsigned char eol = doc->line_eol
            ? doc->line_eol[i]
            : (unsigned char)(i + 1 < doc->line_count);
        if (eol == 2) out[pos++] = '\r';
        if (eol >= 1) out[pos++] = '\n';
    }
    out[pos] = '\0';
    return out;
}

static size_t lsp_doc_position_offset(lsp_document_t *doc, int line, int character) {
    if (!doc || line < 0) return 0;
    size_t offset = 0;
    size_t lcount = doc->line_count;
    size_t target_line = (size_t)line;
    if (target_line > lcount) target_line = lcount;
    for (size_t i = 0; i < target_line && i < lcount; i++) {
        /* Ledger LSP-04: `+ 1` assumed a one-byte terminator, so every line
         * of a CRLF document drifted one byte from the client's view. */
        offset += strlen(doc->lines[i]) +
                  (doc->line_eol ? doc->line_eol[i] : 1);
    }
    if (target_line < lcount) {
        size_t line_len = strlen(doc->lines[target_line]);
        size_t col = (character < 0) ? 0 : (size_t)character;
        if (col > line_len) col = line_len;
        offset += col;
    }
    return offset;
}

bool lsp_doc_apply_change(lsp_document_t *doc,
                          int start_line, int start_char,
                          int end_line, int end_char,
                          const char *text, int version) {
    if (!doc || !text) return false;

    char *old_text = lsp_doc_to_string(doc);
    if (!old_text) return false;

    size_t old_len = strlen(old_text);
    size_t start_off = lsp_doc_position_offset(doc, start_line, start_char);
    size_t end_off = lsp_doc_position_offset(doc, end_line, end_char);
    if (start_off > old_len) start_off = old_len;
    if (end_off > old_len) end_off = old_len;
    if (end_off < start_off) end_off = start_off;

    size_t new_text_len = strlen(text);
    size_t new_len = old_len - (end_off - start_off) + new_text_len;
    char *new_buf = malloc(new_len + 1);
    if (!new_buf) {
        free(old_text);
        return false;
    }

    memcpy(new_buf, old_text, start_off);
    memcpy(new_buf + start_off, text, new_text_len);
    memcpy(new_buf + start_off + new_text_len, old_text + end_off, old_len - end_off);
    new_buf[new_len] = '\0';

    lsp_doc_update(doc, new_buf, version);
    free(new_buf);
    free(old_text);
    return true;
}
