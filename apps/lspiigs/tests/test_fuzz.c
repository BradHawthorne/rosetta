#include "jsonrpc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void lsp_send_message(const char *content) {
    (void)content;
}

int main(void) {
    srand(12345);
    for (int i = 0; i < 5000; i++) {
        int len = rand() % 256;
        char *buf = malloc((size_t)len + 1);
        if (!buf) return 1;
        for (int j = 0; j < len; j++) {
            int r = 32 + (rand() % 95);
            buf[j] = (char)r;
        }
        buf[len] = '\0';

        char *s = lsp_extract_json_string_path(buf, "params.textDocument.uri");
        free(s);
        int v = 0;
        (void)lsp_extract_json_int_path(buf, "params.textDocument.version", &v);
        char raw[64];
        (void)lsp_extract_json_raw_path(buf, "id", raw, sizeof(raw));

        free(buf);
    }

    const char *json = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\"}";
    lsp_message_info_t info;
    if (!lsp_parse_message_info(json, &info)) return 1;
    if (!info.valid_jsonrpc) return 1;
    lsp_message_info_free(&info);

    return 0;
}
