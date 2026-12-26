/**
 * @file semantic_tokens.c
 * @brief textDocument/semanticTokens handlers
 */

#include "handlers.h"
#include "jsonrpc.h"
#include "doc_manager.h"
#include "parser.h"
#include "lib65816_opcodes.h"
#include "platform_compat.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

typedef struct {
    int line;
    int start;
    int length;
    int type;
    int modifiers;
} lsp_token_t;

typedef struct {
    lsp_token_t *items;
    size_t count;
    size_t cap;
} lsp_token_list_t;

static void tokens_init(lsp_token_list_t *list) {
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

static void tokens_free(lsp_token_list_t *list) {
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

static void tokens_add(lsp_token_list_t *list, int line, int start, int length, int type) {
    if (length <= 0) return;
    if (list->count >= list->cap) {
        size_t new_cap = list->cap ? list->cap * 2 : 64;
        lsp_token_t *new_items = realloc(list->items, new_cap * sizeof(lsp_token_t));
        if (!new_items) return;
        list->items = new_items;
        list->cap = new_cap;
    }
    lsp_token_t *t = &list->items[list->count++];
    t->line = line;
    t->start = start;
    t->length = length;
    t->type = type;
    t->modifiers = 0;
}

static bool is_register_token(const char *token) {
    if (!token || !*token) return false;
    if (strcasecmp(token, "A") == 0) return true;
    if (strcasecmp(token, "X") == 0) return true;
    if (strcasecmp(token, "Y") == 0) return true;
    if (strcasecmp(token, "S") == 0) return true;
    if (strcasecmp(token, "SP") == 0) return true;
    if (strcasecmp(token, "DBR") == 0) return true;
    if (strcasecmp(token, "PBR") == 0) return true;
    if (strcasecmp(token, "DP") == 0) return true;
    if (strcasecmp(token, "PC") == 0) return true;
    if (strcasecmp(token, "SR") == 0) return true;
    if (strcasecmp(token, "P") == 0) return true;
    return false;
}

static void tokenize_line(const char *line, int line_num, lsp_token_list_t *out) {
    if (!line) return;
    int len = (int)strlen(line);
    int i = 0;

    while (i < len && isspace((unsigned char)line[i])) i++;
    if (i >= len) return;

    if (line[i] == ';') {
        tokens_add(out, line_num, i, len - i, 2); /* comment */
        return;
    }

    /* First token */
    int first_start = i;
    int first_end = first_start;
    while (first_end < len && (isalnum((unsigned char)line[first_end]) ||
           line[first_end] == '_' || line[first_end] == '.' || line[first_end] == '@')) {
        first_end++;
    }

    bool had_label = false;
    char first_token[64] = {0};
    int first_len = first_end - first_start;
    if (first_len > 0 && first_len < (int)sizeof(first_token)) {
        memcpy(first_token, line + first_start, (size_t)first_len);
        first_token[first_len] = '\0';
    }

    if (first_end < len && line[first_end] == ':') {
        tokens_add(out, line_num, first_start, first_end - first_start + 1, 6);
        had_label = true;
        i = first_end + 1;
    } else {
        i = first_start;
    }

    while (i < len && isspace((unsigned char)line[i])) i++;
    if (i >= len) return;

    int tok_start = i;
    int tok_end = tok_start;
    while (tok_end < len && !isspace((unsigned char)line[tok_end])) tok_end++;
    char token[64];
    int tok_len = tok_end - tok_start;
    if (tok_len > 0 && tok_len < (int)sizeof(token)) {
        memcpy(token, line + tok_start, (size_t)tok_len);
        token[tok_len] = '\0';

        if (!had_label && first_len > 0 && tok_start == first_start) {
            /* Check for EQU/SET-style label without colon */
            int look = tok_end;
            while (look < len && isspace((unsigned char)line[look])) look++;
            int next_start = look;
            int next_end = next_start;
            while (next_end < len && !isspace((unsigned char)line[next_end])) next_end++;
            char next_token[64] = {0};
            int next_len = next_end - next_start;
            if (next_len > 0 && next_len < (int)sizeof(next_token)) {
                memcpy(next_token, line + next_start, (size_t)next_len);
                next_token[next_len] = '\0';
            }

            if (next_len > 0 &&
                (strcasecmp(next_token, "EQU") == 0 ||
                 strcasecmp(next_token, "GEQU") == 0 ||
                 strcasecmp(next_token, "SET") == 0 ||
                 next_token[0] == '.' || is_directive(next_token))) {
                tokens_add(out, line_num, first_start, first_len, 6);
                tok_start = next_start;
                tok_end = next_end;
                tok_len = next_len;
                memcpy(token, next_token, (size_t)next_len + 1);
            }
        }

        if (token[0] == '.' || is_directive(token)) {
            tokens_add(out, line_num, tok_start, tok_len, 1);
        } else if (lib65816_parse_mnemonic(token) != I_INVALID) {
            tokens_add(out, line_num, tok_start, tok_len, 0);
        }
    }

    /* Scan rest for numbers, strings, comments */
    i = tok_end;
    while (i < len) {
        if (line[i] == ';') {
            tokens_add(out, line_num, i, len - i, 2);
            break;
        }
        if (line[i] == '\"') {
            int start = i++;
            while (i < len && line[i] != '\"') i++;
            if (i < len) i++;
            tokens_add(out, line_num, start, i - start, 4);
            continue;
        }
        if (line[i] == '#' && i + 1 < len) {
            i++;
        }
        if (isdigit((unsigned char)line[i]) || line[i] == '$' || line[i] == '%') {
            int start = i;
            i++;
            while (i < len && (isalnum((unsigned char)line[i]) || line[i] == '_' || line[i] == '$')) i++;
            tokens_add(out, line_num, start, i - start, 3);
            continue;
        }
        if (isalpha((unsigned char)line[i]) || line[i] == '_' || line[i] == '@') {
            int start = i;
            i++;
            while (i < len && (isalnum((unsigned char)line[i]) || line[i] == '_' || line[i] == '@' || line[i] == '.')) i++;
            int wlen = i - start;
            if (wlen > 0 && wlen < 32) {
                char word[32];
                memcpy(word, line + start, (size_t)wlen);
                word[wlen] = '\0';
                if (is_register_token(word)) {
                    tokens_add(out, line_num, start, wlen, 5);
                }
            }
            continue;
        }
        i++;
    }
}

static char* build_semantic_tokens(lsp_document_t *doc, int start_line, int end_line) {
    lsp_token_list_t tokens;
    tokens_init(&tokens);

    if (!doc) return NULL;
    if (start_line < 0) start_line = 0;
    if (end_line < 0 || end_line >= (int)doc->line_count) end_line = (int)doc->line_count - 1;

    for (int i = start_line; i <= end_line; i++) {
        tokenize_line(lsp_doc_get_line(doc, (size_t)i), i, &tokens);
    }

    lsp_buffer_t buf;
    lsp_buffer_init(&buf);
    lsp_buffer_append(&buf, "{\"data\":[");

    int prev_line = 0;
    int prev_start = 0;
    for (size_t i = 0; i < tokens.count; i++) {
        lsp_token_t *t = &tokens.items[i];
        int delta_line = t->line - prev_line;
        int delta_start = delta_line == 0 ? (t->start - prev_start) : t->start;

        if (i > 0) lsp_buffer_append(&buf, ",");
        lsp_buffer_append_int(&buf, delta_line);
        lsp_buffer_append(&buf, ",");
        lsp_buffer_append_int(&buf, delta_start);
        lsp_buffer_append(&buf, ",");
        lsp_buffer_append_int(&buf, t->length);
        lsp_buffer_append(&buf, ",");
        lsp_buffer_append_int(&buf, t->type);
        lsp_buffer_append(&buf, ",");
        lsp_buffer_append_int(&buf, t->modifiers);

        prev_line = t->line;
        prev_start = t->start;
    }

    lsp_buffer_append(&buf, "]}");
    tokens_free(&tokens);
    return buf.data;
}

void handle_semantic_tokens_full(const char *params, char *id) {
    char *uri = lsp_extract_json_string_path(params, "params.textDocument.uri");
    lsp_document_t *doc = lsp_get_document(uri);
    if (!doc) {
        free(uri);
        lsp_send_response(id, "{\"data\":[]}");
        return;
    }

    char *result = build_semantic_tokens(doc, 0, (int)doc->line_count - 1);
    if (!result) {
        free(uri);
        lsp_send_response(id, "{\"data\":[]}");
        return;
    }

    lsp_send_response(id, result);
    free(result);
    free(uri);
}

void handle_semantic_tokens_range(const char *params, char *id) {
    char *uri = lsp_extract_json_string_path(params, "params.textDocument.uri");
    lsp_document_t *doc = lsp_get_document(uri);
    if (!doc) {
        free(uri);
        lsp_send_response(id, "{\"data\":[]}");
        return;
    }

    int start_line = 0;
    int end_line = (int)doc->line_count - 1;
    (void)lsp_extract_json_int_path(params, "params.range.start.line", &start_line);
    (void)lsp_extract_json_int_path(params, "params.range.end.line", &end_line);

    char *result = build_semantic_tokens(doc, start_line, end_line);
    if (!result) {
        free(uri);
        lsp_send_response(id, "{\"data\":[]}");
        return;
    }

    lsp_send_response(id, result);
    free(result);
    free(uri);
}
