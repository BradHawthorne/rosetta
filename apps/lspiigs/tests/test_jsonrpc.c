#include "jsonrpc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void lsp_send_message(const char *content) {
    (void)content;
}

static int fail(const char *msg) {
    fprintf(stderr, "test_jsonrpc: %s\n", msg);
    return 1;
}

static int assert_str_eq(const char *got, const char *expected, const char *msg) {
    if (!got || !expected || strcmp(got, expected) != 0) {
        fprintf(stderr, "test_jsonrpc: %s\n  got: '%s'\n  exp: '%s'\n",
                msg, got ? got : "(null)", expected ? expected : "(null)");
        return 0;
    }
    return 1;
}

int main(void) {
    int ok = 1;

    const char *json1 = "{\"text\":\"Line1\\nLine2\\\"Q\\\"\\\\end\"}";
    char *s1 = lsp_extract_json_string(json1, "text");
    if (!assert_str_eq(s1, "Line1\nLine2\"Q\"\\end", "extract escaped string")) ok = 0;
    free(s1);

    const char *json2 = "{\"u\":\"\\u0041\\u0042\"}";
    char *s2 = lsp_extract_json_string(json2, "u");
    if (!assert_str_eq(s2, "AB", "extract unicode escape")) ok = 0;
    free(s2);

    int v = 0;
    if (!lsp_extract_json_int("{\"line\":42}", "line", &v) || v != 42) {
        ok = 0;
        fail("extract integer");
    }

    const char *json3 = "{\"params\":{\"textDocument\":{\"uri\":\"file:///t.s\",\"version\":7},\"contentChanges\":[{\"text\":\"ABC\"}]}}";
    char *s3 = lsp_extract_json_string_path(json3, "params.textDocument.uri");
    if (!assert_str_eq(s3, "file:///t.s", "path string")) ok = 0;
    free(s3);
    int v3 = 0;
    if (!lsp_extract_json_int_path(json3, "params.textDocument.version", &v3) || v3 != 7) {
        ok = 0;
        fail("path int");
    }
    char *s4 = lsp_extract_json_string_path(json3, "params.contentChanges[0].text");
    if (!assert_str_eq(s4, "ABC", "path array string")) ok = 0;
    free(s4);

    const char *json4 =
        "{\"root\":{\"items\":[{\"name\":\"first\"},{\"name\":\"second\",\"meta\":{\"tags\":[\"a\",\"b\"]}}]}}";
    char *s5 = lsp_extract_json_string_path(json4, "root.items[1].name");
    if (!assert_str_eq(s5, "second", "nested array object string")) ok = 0;
    free(s5);
    char *s6 = lsp_extract_json_string_path(json4, "root.items[1].meta.tags[0]");
    if (!assert_str_eq(s6, "a", "nested array within object string")) ok = 0;
    free(s6);

    lsp_buffer_t buf;
    lsp_buffer_init(&buf);
    char raw[] = "A\nB\t\"\\\x01";
    lsp_buffer_append_json_string(&buf, raw);
    if (!assert_str_eq(buf.data, "A\\nB\\t\\\"\\\\\\u0001", "escape string")) ok = 0;
    lsp_buffer_free(&buf);

    return ok ? 0 : 1;
}
