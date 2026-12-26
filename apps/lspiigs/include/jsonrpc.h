#ifndef LSP_JSONRPC_H
#define LSP_JSONRPC_H

#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} lsp_buffer_t;

void lsp_buffer_init(lsp_buffer_t *buf);
void lsp_buffer_free(lsp_buffer_t *buf);
void lsp_buffer_append(lsp_buffer_t *buf, const char *str);
void lsp_buffer_append_int(lsp_buffer_t *buf, int val);
void lsp_buffer_append_json_string(lsp_buffer_t *buf, const char *str);

/* Read message from stdin (Content-Length header) */
/* Ledger LSP-04.  `lsp_read_message*` returns NULL for BOTH a clean EOF and a
 * malformed message, and main() broke out of its loop on NULL -- so a truncated
 * body, `Content-Length: -5`, a saturating huge value, a header block with no
 * Content-Length, and an over-cap message each KILLED THE SERVER with exit 0,
 * no error response and no resynchronisation.  The `_ex` forms report which it
 * was, so the caller can answer and keep serving. */
typedef enum {
    LSP_READ_OK = 0,        /* a complete message was read */
    LSP_READ_EOF,           /* the peer closed the stream: shut down normally */
    LSP_READ_PROTOCOL_ERROR /* malformed framing: answer, resync, keep serving */
} lsp_read_status_t;

char* lsp_read_message(void);
char* lsp_read_message_from(FILE *in);
char* lsp_read_message_ex(lsp_read_status_t *status);
char* lsp_read_message_from_ex(FILE *in, lsp_read_status_t *status);
void lsp_send_message_to(FILE *out, const char *content);

/* Send response */
void lsp_send_response(const char *id, const char *result);
void lsp_send_error(const char *id, int code, const char *message);
void lsp_send_error_raw(const char *id, int code, const char *message);
void lsp_send_notification(const char *method, const char *params);

/* JSON-RPC error codes */
#define LSP_ERR_PARSE            (-32700)
#define LSP_ERR_INVALID_REQUEST  (-32600)
#define LSP_ERR_METHOD_NOT_FOUND (-32601)
#define LSP_ERR_INVALID_PARAMS   (-32602)
#define LSP_ERR_INTERNAL         (-32603)
#define LSP_ERR_REQUEST_CANCELLED (-32800)

typedef struct {
    char *id_raw;
    bool id_present;
    bool id_is_null;
    char *method;
    bool valid_jsonrpc;
} lsp_message_info_t;

bool lsp_parse_message_info(const char *json, lsp_message_info_t *info);
void lsp_message_info_free(lsp_message_info_t *info);

/* Parsing helpers */
/* Extract string value for key (caller must free result) */
char* lsp_extract_json_string(const char *json, const char *key);
bool lsp_extract_json_int(const char *json, const char *key, int *out);
char* lsp_extract_json_string_path(const char *json, const char *path);
bool lsp_extract_json_int_path(const char *json, const char *path, int *out);
bool lsp_extract_json_raw_path(const char *json, const char *path, char *out, size_t out_size);
bool lsp_extract_json_raw_path_alloc(const char *json, const char *path, char **out);

#endif
