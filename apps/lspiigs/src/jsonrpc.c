#include "jsonrpc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include <stdint.h>

typedef enum {
    LSP_JSON_UNDEFINED = 0,
    LSP_JSON_OBJECT = 1,
    LSP_JSON_ARRAY = 2,
    LSP_JSON_STRING = 3,
    LSP_JSON_PRIMITIVE = 4
} lsp_json_type_t;

typedef struct {
    lsp_json_type_t type;
    int start;
    int end;
    int size;
    int parent;
} lsp_json_tok_t;

typedef struct {
    int pos;
    int toknext;
    int toksuper;
} lsp_json_parser_t;

extern void lsp_send_message(const char *content);

#define LSP_JSON_MAX_TOKENS 1024

static bool lsp_buffer_reserve(lsp_buffer_t *buf, size_t add_len) {
    if (!buf) return false;

    size_t needed = buf->length + add_len + 1;
    if (needed <= buf->capacity) return true;

    size_t new_cap = buf->capacity ? buf->capacity * 2 : 256;
    while (new_cap < needed) new_cap *= 2;

    char *new_data = realloc(buf->data, new_cap);
    if (!new_data) return false;

    buf->data = new_data;
    buf->capacity = new_cap;
    return true;
}

static bool lsp_buffer_append_char(lsp_buffer_t *buf, char c) {
    if (!lsp_buffer_reserve(buf, 1)) return false;
    buf->data[buf->length++] = c;
    buf->data[buf->length] = '\0';
    return true;
}

static bool lsp_buffer_append_bytes(lsp_buffer_t *buf, const char *data, size_t len) {
    if (!data || len == 0) return true;
    if (!lsp_buffer_reserve(buf, len)) return false;
    memcpy(buf->data + buf->length, data, len);
    buf->length += len;
    buf->data[buf->length] = '\0';
    return true;
}

void lsp_buffer_init(lsp_buffer_t *buf) {
    if (!buf) return;
    buf->data = NULL;
    buf->length = 0;
    buf->capacity = 0;
}

void lsp_buffer_free(lsp_buffer_t *buf) {
    if (!buf) return;
    free(buf->data);
    buf->data = NULL;
    buf->length = 0;
    buf->capacity = 0;
}

void lsp_buffer_append(lsp_buffer_t *buf, const char *str) {
    if (!buf || !str) return;
    size_t len = strlen(str);
    if (!lsp_buffer_reserve(buf, len)) return;
    memcpy(buf->data + buf->length, str, len);
    buf->length += len;
    buf->data[buf->length] = '\0';
}

void lsp_buffer_append_int(lsp_buffer_t *buf, int val) {
    char tmp[32];
    snprintf(tmp, sizeof(tmp), "%d", val);
    lsp_buffer_append(buf, tmp);
}

void lsp_buffer_append_json_string(lsp_buffer_t *buf, const char *str) {
    if (!buf || !str) return;

    for (const unsigned char *p = (const unsigned char *)str; *p; p++) {
        switch (*p) {
            case '\"': lsp_buffer_append(buf, "\\\""); break;
            case '\\': lsp_buffer_append(buf, "\\\\"); break;
            case '\b': lsp_buffer_append(buf, "\\b"); break;
            case '\f': lsp_buffer_append(buf, "\\f"); break;
            case '\n': lsp_buffer_append(buf, "\\n"); break;
            case '\r': lsp_buffer_append(buf, "\\r"); break;
            case '\t': lsp_buffer_append(buf, "\\t"); break;
            default:
                if (*p < 0x20) {
                    char esc[7];
                    snprintf(esc, sizeof(esc), "\\u%04X", *p);
                    lsp_buffer_append(buf, esc);
                } else {
                    lsp_buffer_append_char(buf, (char)*p);
                }
                break;
        }
    }
}

static void lsp_buffer_append_utf8(lsp_buffer_t *buf, uint32_t cp) {
    char out[4];
    size_t len = 0;

    if (cp <= 0x7F) {
        out[0] = (char)cp;
        len = 1;
    } else if (cp <= 0x7FF) {
        out[0] = (char)(0xC0 | (cp >> 6));
        out[1] = (char)(0x80 | (cp & 0x3F));
        len = 2;
    } else if (cp <= 0xFFFF) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F));
        len = 3;
    } else if (cp <= 0x10FFFF) {
        out[0] = (char)(0xF0 | (cp >> 18));
        out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[3] = (char)(0x80 | (cp & 0x3F));
        len = 4;
    } else {
        out[0] = '?';
        len = 1;
    }

    lsp_buffer_append_bytes(buf, out, len);
}

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

static char *json_unescape_string(const char *start, size_t len) {
    lsp_buffer_t out;
    lsp_buffer_init(&out);

    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)start[i];
        if (c != '\\') {
            lsp_buffer_append_char(&out, (char)c);
            continue;
        }

        if (i + 1 >= len) break;
        char esc = start[++i];
        switch (esc) {
            case '\"': lsp_buffer_append_char(&out, '\"'); break;
            case '\\': lsp_buffer_append_char(&out, '\\'); break;
            case '/':  lsp_buffer_append_char(&out, '/'); break;
            case 'b':  lsp_buffer_append_char(&out, '\b'); break;
            case 'f':  lsp_buffer_append_char(&out, '\f'); break;
            case 'n':  lsp_buffer_append_char(&out, '\n'); break;
            case 'r':  lsp_buffer_append_char(&out, '\r'); break;
            case 't':  lsp_buffer_append_char(&out, '\t'); break;
            case 'u': {
                if (i + 4 >= len) break;
                int h1 = hex_val(start[i + 1]);
                int h2 = hex_val(start[i + 2]);
                int h3 = hex_val(start[i + 3]);
                int h4 = hex_val(start[i + 4]);
                if (h1 < 0 || h2 < 0 || h3 < 0 || h4 < 0) break;

                uint32_t cp = (uint32_t)((h1 << 12) | (h2 << 8) | (h3 << 4) | h4);
                i += 4;

                if (cp >= 0xD800 && cp <= 0xDBFF) {
                    if (i + 6 < len && start[i + 1] == '\\' && start[i + 2] == 'u') {
                        int h5 = hex_val(start[i + 3]);
                        int h6 = hex_val(start[i + 4]);
                        int h7 = hex_val(start[i + 5]);
                        int h8 = hex_val(start[i + 6]);
                        if (h5 >= 0 && h6 >= 0 && h7 >= 0 && h8 >= 0) {
                            uint32_t low = (uint32_t)((h5 << 12) | (h6 << 8) | (h7 << 4) | h8);
                            if (low >= 0xDC00 && low <= 0xDFFF) {
                                cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                                i += 6;
                            }
                        }
                    }
                }

                lsp_buffer_append_utf8(&out, cp);
                break;
            }
            default:
                lsp_buffer_append_char(&out, esc);
                break;
        }
    }

    /* Ledger LSP-03.  An EMPTY JSON string appended nothing, so `out.data` was
     * still NULL and this returned NULL -- indistinguishable from "the key is
     * absent", which is what every caller reads NULL as.  `handle_did_change`
     * treats it as end-of-list, so a range DELETE (`"text":""`) was skipped
     * along with every later change in the same batch: backspace never reached
     * the server and its buffer drifted permanently out of sync with the
     * editor.  An empty `didOpen` was dropped the same way.
     *
     * Both extraction entry points already return NULL before reaching here
     * when the key is missing, so materialising "" here is what separates the
     * two cases. */
    if (!out.data) {
        out.data = calloc(1, 1);
    }
    return out.data;
}

void lsp_send_response(const char *id, const char *result) {
    if (!id || !result) return;
    if (strcmp(id, "null") == 0) return;

    lsp_buffer_t buf;
    lsp_buffer_init(&buf);

    lsp_buffer_append(&buf, "{\"jsonrpc\":\"2.0\",\"id\":");
    lsp_buffer_append(&buf, id);
    lsp_buffer_append(&buf, ",\"result\":");
    lsp_buffer_append(&buf, result);
    lsp_buffer_append(&buf, "}");

    lsp_send_message(buf.data ? buf.data : "");
    lsp_buffer_free(&buf);
}

void lsp_send_error(const char *id, int code, const char *message) {
    if (!id || strcmp(id, "null") == 0) return;

    lsp_buffer_t buf;
    lsp_buffer_init(&buf);

    lsp_buffer_append(&buf, "{\"jsonrpc\":\"2.0\",\"id\":");
    lsp_buffer_append(&buf, id);
    lsp_buffer_append(&buf, ",\"error\":{\"code\":");
    lsp_buffer_append_int(&buf, code);
    lsp_buffer_append(&buf, ",\"message\":\"");
    lsp_buffer_append_json_string(&buf, message ? message : "Unknown error");
    lsp_buffer_append(&buf, "\"}}");

    lsp_send_message(buf.data ? buf.data : "");
    lsp_buffer_free(&buf);
}

void lsp_send_error_raw(const char *id, int code, const char *message) {
    if (!id) return;

    lsp_buffer_t buf;
    lsp_buffer_init(&buf);

    lsp_buffer_append(&buf, "{\"jsonrpc\":\"2.0\",\"id\":");
    lsp_buffer_append(&buf, id);
    lsp_buffer_append(&buf, ",\"error\":{\"code\":");
    lsp_buffer_append_int(&buf, code);
    lsp_buffer_append(&buf, ",\"message\":\"");
    lsp_buffer_append_json_string(&buf, message ? message : "Unknown error");
    lsp_buffer_append(&buf, "\"}}");

    lsp_send_message(buf.data ? buf.data : "");
    lsp_buffer_free(&buf);
}

void lsp_send_notification(const char *method, const char *params) {
    if (!method) return;

    lsp_buffer_t buf;
    lsp_buffer_init(&buf);

    lsp_buffer_append(&buf, "{\"jsonrpc\":\"2.0\",\"method\":\"");
    lsp_buffer_append_json_string(&buf, method);
    lsp_buffer_append(&buf, "\"");
    if (params) {
        lsp_buffer_append(&buf, ",\"params\":");
        lsp_buffer_append(&buf, params);
    }
    lsp_buffer_append(&buf, "}");

    lsp_send_message(buf.data ? buf.data : "");
    lsp_buffer_free(&buf);
}

static const char *find_json_key(const char *json, const char *key) {
    if (!json || !key || strlen(key) > 124) return NULL;

    char pattern[128];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);

    const char *p = json;
    while ((p = strstr(p, pattern)) != NULL) {
        const char *q = p + strlen(pattern);
        while (*q && isspace((unsigned char)*q)) q++;
        if (*q != ':') {
            p = q;
            continue;
        }
        q++;
        while (*q && isspace((unsigned char)*q)) q++;
        return q;
    }

    return NULL;
}

static void lsp_json_init(lsp_json_parser_t *parser) {
    parser->pos = 0;
    parser->toknext = 0;
    parser->toksuper = -1;
}

/* Ledger LSP-02: `lsp_json_parse` returns -1 both for malformed JSON and for
 * "ran out of tokens", and the caller has to tell them apart -- retrying a
 * syntax error with a bigger pool just wastes time growing to the ceiling.
 * The parser is used by a single-threaded stdio server, so a file-static flag
 * is enough and needs no API change. */
static bool lsp_json_pool_exhausted = false;

static lsp_json_tok_t *lsp_json_alloc_token(lsp_json_tok_t *tokens, int num_tokens, lsp_json_parser_t *parser) {
    if (parser->toknext >= num_tokens) { lsp_json_pool_exhausted = true; return NULL; }
    lsp_json_tok_t *tok = &tokens[parser->toknext++];
    tok->start = tok->end = -1;
    tok->size = 0;
    tok->parent = -1;
    tok->type = LSP_JSON_UNDEFINED;
    return tok;
}

static void lsp_json_fill_token(lsp_json_tok_t *token, lsp_json_type_t type, int start, int end) {
    token->type = type;
    token->start = start;
    token->end = end;
    token->size = 0;
}

static int lsp_json_parse(const char *js, lsp_json_tok_t *tokens, int num_tokens) {
    lsp_json_parser_t parser;
    lsp_json_pool_exhausted = false;
    lsp_json_init(&parser);

    for (; js[parser.pos] != '\0'; parser.pos++) {
        char c = js[parser.pos];
        switch (c) {
            case '{':
            case '[': {
                lsp_json_tok_t *tok = lsp_json_alloc_token(tokens, num_tokens, &parser);
                if (!tok) return -1;
                tok->type = (c == '{') ? LSP_JSON_OBJECT : LSP_JSON_ARRAY;
                tok->start = parser.pos;
                tok->parent = parser.toksuper;
                if (parser.toksuper != -1) {
                    tokens[parser.toksuper].size++;
                }
                parser.toksuper = parser.toknext - 1;
                break;
            }
            case '}':
            case ']': {
                lsp_json_type_t type = (c == '}') ? LSP_JSON_OBJECT : LSP_JSON_ARRAY;
                int i = parser.toknext - 1;
                for (; i >= 0; i--) {
                    if (tokens[i].start != -1 && tokens[i].end == -1) {
                        if (tokens[i].type != type) return -1;
                        tokens[i].end = parser.pos + 1;
                        parser.toksuper = tokens[i].parent;
                        break;
                    }
                }
                if (i < 0) return -1;
                break;
            }
            case '\"': {
                int start = parser.pos + 1;
                for (parser.pos++; js[parser.pos] != '\0'; parser.pos++) {
                    c = js[parser.pos];
                    if (c == '\"') {
                        lsp_json_tok_t *tok = lsp_json_alloc_token(tokens, num_tokens, &parser);
                        if (!tok) return -1;
                        lsp_json_fill_token(tok, LSP_JSON_STRING, start, parser.pos);
                        tok->parent = parser.toksuper;
                        if (parser.toksuper != -1) tokens[parser.toksuper].size++;
                        break;
                    }
                    if (c == '\\' && js[parser.pos + 1] != '\0') {
                        parser.pos++;
                    }
                }
                if (js[parser.pos] == '\0') return -1;
                break;
            }
            case '\t':
            case '\r':
            case '\n':
            case ' ':
            case ':':
            case ',': {
                break;
            }
            default: {
                int start = parser.pos;
                while (js[parser.pos] != '\0') {
                    c = js[parser.pos];
                    if (c == ',' || c == '}' || c == ']' || c == '\t' || c == '\r' || c == '\n' || c == ' ') {
                        break;
                    }
                    parser.pos++;
                }
                lsp_json_tok_t *tok = lsp_json_alloc_token(tokens, num_tokens, &parser);
                if (!tok) return -1;
                lsp_json_fill_token(tok, LSP_JSON_PRIMITIVE, start, parser.pos);
                tok->parent = parser.toksuper;
                if (parser.toksuper != -1) tokens[parser.toksuper].size++;
                parser.pos--;
                break;
            }
        }
    }

    for (int i = parser.toknext - 1; i >= 0; i--) {
        if (tokens[i].start != -1 && tokens[i].end == -1) {
            return -1;
        }
    }

    return parser.toknext;
}

static int lsp_json_token_streq(const char *js, const lsp_json_tok_t *tok, const char *s) {
    if (!tok || tok->type != LSP_JSON_STRING) return 0;
    int len = tok->end - tok->start;
    return (int)strlen(s) == len && strncmp(js + tok->start, s, (size_t)len) == 0;
}

static int lsp_json_skip(const lsp_json_tok_t *tokens, int index) {
    int end = index + 1;
    int count = 0;
    if (tokens[index].type == LSP_JSON_OBJECT || tokens[index].type == LSP_JSON_ARRAY) {
        count = tokens[index].size;
    }
    while (count > 0) {
        int child = end;
        end = lsp_json_skip(tokens, child);
        count--;
    }
    return end;
}

static int lsp_json_find_key(const char *js, const lsp_json_tok_t *tokens, int tokcount, int obj_index, const char *key) {
    if (obj_index < 0 || obj_index >= tokcount) return -1;
    if (tokens[obj_index].type != LSP_JSON_OBJECT) return -1;

    int end = lsp_json_skip(tokens, obj_index);
    if (end < 0 || end > tokcount) return -1;

    int i = obj_index + 1;
    while (i < end) {
        const lsp_json_tok_t *k = &tokens[i];
        if (k->type != LSP_JSON_STRING) {
            return -1;
        }
        if (lsp_json_token_streq(js, k, key)) {
            if (i + 1 < end) {
                return i + 1;
            }
            return -1;
        }
        if (i + 1 >= end) return -1;
        int next = lsp_json_skip(tokens, i + 1);
        if (next <= i + 1 || next > end) return -1;
        i = next;
    }
    return -1;
}

static int lsp_json_array_nth(const lsp_json_tok_t *tokens, int tokcount, int arr_index, int nth) {
    if (arr_index < 0 || arr_index >= tokcount) return -1;
    if (tokens[arr_index].type != LSP_JSON_ARRAY) return -1;
    if (nth < 0 || nth >= tokens[arr_index].size) return -1;

    int i = arr_index + 1;
    for (int idx = 0; idx < tokens[arr_index].size; idx++) {
        if (idx == nth) return i;
        i = lsp_json_skip(tokens, i);
    }
    return -1;
}

/* Ledger LSP-02.  The token pool was a fixed 1024-entry stack array at five
 * call sites: 252 capability sub-objects parsed and 253 failed, a ceiling around
 * 9.3 KB, while a real editor's `initialize` payload is tens of KB.  The server
 * rejected the handshake, so it was unusable regardless of anything else.
 *
 * Grow instead: start where the fixed pool was, double on exhaustion, and stop
 * on a syntax error rather than growing to the ceiling for a message that will
 * never parse.  The 4 M-token ceiling is ~64 MB of tokens -- far past any real
 * payload, and there so a malformed stream cannot make the server allocate
 * without bound.
 *
 * Returns the token count and stores the malloc'd array in *out; the caller
 * frees it. */
static int lsp_json_parse_dynamic(const char *js, lsp_json_tok_t **out) {
    int cap = 1024;
    *out = NULL;
    for (;;) {
        lsp_json_tok_t *toks = (lsp_json_tok_t *)malloc((size_t)cap * sizeof(*toks));
        if (!toks) return -1;
        int n = lsp_json_parse(js, toks, cap);
        if (n >= 0) { *out = toks; return n; }
        free(toks);
        if (!lsp_json_pool_exhausted) return -1;   /* malformed, not too big */
        if (cap >= (1 << 22)) return -1;
        cap *= 2;
    }
}

static int lsp_json_find_path(const char *js, const lsp_json_tok_t *tokens, int tokcount, const char *path) {
    if (!path || tokcount <= 0) return -1;

    int current = 0;
    const char *p = path;
    char key[128];

    while (*p) {
        size_t key_len = 0;
        while (*p && *p != '.' && *p != '[') {
            if (key_len + 1 < sizeof(key)) key[key_len++] = *p;
            p++;
        }
        key[key_len] = '\0';
        if (key_len > 0) {
            current = lsp_json_find_key(js, tokens, tokcount, current, key);
            if (current < 0) return -1;
        }

        if (*p == '[') {
            p++;
            int idx = 0;
            while (*p && *p != ']') {
                if (!isdigit((unsigned char)*p)) return -1;
                idx = idx * 10 + (*p - '0');
                p++;
            }
            if (*p != ']') return -1;
            p++;
            current = lsp_json_array_nth(tokens, tokcount, current, idx);
            if (current < 0) return -1;
        }

        if (*p == '.') p++;
    }

    return current;
}

char* lsp_extract_json_string(const char *json, const char *key) {
    const char *p = find_json_key(json, key);
    if (!p || *p != '"') return NULL;

    p++;
    const char *start = p;
    while (*p) {
        if (*p == '\\') {
            p++;
            if (*p) p++;
            continue;
        }
        if (*p == '"') break;
        p++;
    }

    if (*p != '"') return NULL;

    size_t len = (size_t)(p - start);
    return json_unescape_string(start, len);
}

bool lsp_extract_json_int(const char *json, const char *key, int *out) {
    if (!out) return false;

    const char *p = find_json_key(json, key);
    if (!p) return false;

    char *end = NULL;
    long val = strtol(p, &end, 10);
    if (p == end) return false;

    *out = (int)val;
    return true;
}

char* lsp_extract_json_string_path(const char *json, const char *path) {
    if (!json || !path) return NULL;

    lsp_json_tok_t *tokens = NULL;          /* ledger LSP-02: grown as needed */
    int tokcount = lsp_json_parse_dynamic(json, &tokens);
    if (tokcount < 1) { free(tokens); return NULL; }

    int idx = lsp_json_find_path(json, tokens, tokcount, path);
    if (idx < 0 || tokens[idx].type != LSP_JSON_STRING) { free(tokens); return NULL; }

    size_t len = (size_t)(tokens[idx].end - tokens[idx].start);
    char *res = json_unescape_string(json + tokens[idx].start, len);
    free(tokens);                       /* leaked on this path before */
    return res;
}

bool lsp_extract_json_int_path(const char *json, const char *path, int *out) {
    if (!json || !path || !out) return false;

    lsp_json_tok_t *tokens = NULL;          /* ledger LSP-02: grown as needed */
    int tokcount = lsp_json_parse_dynamic(json, &tokens);
    if (tokcount < 1) { free(tokens); return false; }

    int idx = lsp_json_find_path(json, tokens, tokcount, path);
    if (idx < 0 || tokens[idx].type != LSP_JSON_PRIMITIVE) { free(tokens); return false; }

    char *end = NULL;
    long val = strtol(json + tokens[idx].start, &end, 10);
    if (!end || end == json + tokens[idx].start) { free(tokens); return false; }
    *out = (int)val;
    free(tokens); return true;
}

bool lsp_extract_json_raw_path(const char *json, const char *path, char *out, size_t out_size) {
    if (!json || !path || !out || out_size == 0) return false;

    lsp_json_tok_t *tokens = NULL;          /* ledger LSP-02: grown as needed */
    int tokcount = lsp_json_parse_dynamic(json, &tokens);
    if (tokcount < 1) { free(tokens); return false; }

    int idx = lsp_json_find_path(json, tokens, tokcount, path);
    if (idx < 0) { free(tokens); return false; }

    if (tokens[idx].type == LSP_JSON_STRING) {
        int start = tokens[idx].start - 1;
        int end = tokens[idx].end + 1;
        if (start < 0 || end < start) { free(tokens); return false; }
        size_t len = (size_t)(end - start);
        if (len + 1 > out_size) { free(tokens); return false; }
        memcpy(out, json + start, len);
        out[len] = '\0';
        free(tokens); return true;
    }

    size_t len = (size_t)(tokens[idx].end - tokens[idx].start);
    if (len + 1 > out_size) { free(tokens); return false; }
    memcpy(out, json + tokens[idx].start, len);
    out[len] = '\0';
    free(tokens); return true;
}

bool lsp_extract_json_raw_path_alloc(const char *json, const char *path, char **out) {
    if (!json || !path || !out) return false;

    lsp_json_tok_t *tokens = NULL;          /* ledger LSP-02: grown as needed */
    int tokcount = lsp_json_parse_dynamic(json, &tokens);
    if (tokcount < 1) { free(tokens); return false; }

    int idx = lsp_json_find_path(json, tokens, tokcount, path);
    if (idx < 0) { free(tokens); return false; }

    int start = tokens[idx].start;
    int end = tokens[idx].end;
    if (tokens[idx].type == LSP_JSON_STRING) {
        start -= 1;
        end += 1;
        if (start < 0) { free(tokens); return false; }
    }
    if (end < start) { free(tokens); return false; }
    size_t len = (size_t)(end - start);
    char *buf = malloc(len + 1);
    if (!buf) { free(tokens); return false; }
    memcpy(buf, json + start, len);
    buf[len] = '\0';
    *out = buf;
    free(tokens); return true;
}

static bool lsp_json_copy_token_raw(const char *json, const lsp_json_tok_t *tok, char **out) {
    if (!json || !tok || !out) return false;
    int start = tok->start;
    int end = tok->end;
    if (tok->type == LSP_JSON_STRING) {
        start -= 1;
        end += 1;
        if (start < 0) return false;
    }
    if (end < start) return false;
    size_t len = (size_t)(end - start);
    char *buf = malloc(len + 1);
    if (!buf) return false;
    memcpy(buf, json + start, len);
    buf[len] = '\0';
    *out = buf;
    return true;
}

bool lsp_parse_message_info(const char *json, lsp_message_info_t *info) {
    if (!json || !info) return false;
    memset(info, 0, sizeof(*info));

    lsp_json_tok_t *tokens = NULL;          /* ledger LSP-02: grown as needed */
    int tokcount = lsp_json_parse_dynamic(json, &tokens);
    if (tokcount < 1) { free(tokens); return false; }
    if (tokens[0].type != LSP_JSON_OBJECT) { free(tokens); return true; }

    int jsonrpc_idx = lsp_json_find_path(json, tokens, tokcount, "jsonrpc");
    if (jsonrpc_idx >= 0 && tokens[jsonrpc_idx].type == LSP_JSON_STRING) {
        info->valid_jsonrpc = lsp_json_token_streq(json, &tokens[jsonrpc_idx], "2.0") != 0;
    }

    int method_idx = lsp_json_find_path(json, tokens, tokcount, "method");
    if (method_idx >= 0 && tokens[method_idx].type == LSP_JSON_STRING) {
        size_t len = (size_t)(tokens[method_idx].end - tokens[method_idx].start);
        info->method = json_unescape_string(json + tokens[method_idx].start, len);
    }

    int id_idx = lsp_json_find_path(json, tokens, tokcount, "id");
    if (id_idx >= 0) {
        info->id_present = true;
        (void)lsp_json_copy_token_raw(json, &tokens[id_idx], &info->id_raw);
        if (tokens[id_idx].type == LSP_JSON_PRIMITIVE) {
            size_t len = (size_t)(tokens[id_idx].end - tokens[id_idx].start);
            if (len == 4 && strncmp(json + tokens[id_idx].start, "null", len) == 0) {
                info->id_is_null = true;
            }
        }
    }

    free(tokens); return true;
}

void lsp_message_info_free(lsp_message_info_t *info) {
    if (!info) return;
    free(info->id_raw);
    free(info->method);
    memset(info, 0, sizeof(*info));
}
