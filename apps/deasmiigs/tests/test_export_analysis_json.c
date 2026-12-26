/**
 * @file test_export_analysis_json.c
 * @brief Regression tests for export_analysis JSON fields
 *
 * Validates that pattern confidence and variable sections are present.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "disasm_internal.h"
#include "export_analysis.h"

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST_ASSERT(cond, msg) do { \
    if (cond) { \
        tests_passed++; \
        printf("  PASS: %s\n", msg); \
    } else { \
        tests_failed++; \
        printf("  FAIL: %s\n", msg); \
    } \
} while (0)

static char *read_text_file(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);
    if (size < 0) { fclose(fp); return NULL; }
    fseek(fp, 0, SEEK_SET);
    char *buf = (char*)malloc((size_t)size + 1);
    if (!buf) { fclose(fp); return NULL; }
    size_t got = fread(buf, 1, (size_t)size, fp);
    fclose(fp);
    buf[got] = '\0';
    return buf;
}

int main(void) {
    printf("Testing export_analysis JSON fields...\n");

    disasm_context_t ctx;
    memset(&ctx, 0, sizeof(ctx));

    uint8_t data[1] = { 0x00 };
    ctx.data = data;
    ctx.data_size = sizeof(data);
    ctx.base_address = 0x1000;
    /* Embed an Apple II high-ASCII byte (0xE9) so we can assert the JSON
     * string emitter escapes it as é rather than passing the raw
     * (invalid-UTF-8) byte through verbatim. */
    ctx.options.input_file = "hi\xE9.bin";
    ctx.options.input_format = DISASM_INPUT_BINARY;
    ctx.hw_context.subsys_accesses[IIGS_SUBSYS_KEYBOARD] = 3;

    pattern_match_t patterns[1];
    memset(patterns, 0, sizeof(patterns));
    patterns[0].type = PATTERN_TOOLBOX_CALL;
    patterns[0].start_addr = 0x1000;
    patterns[0].end_addr = 0x1002;
    strcpy(patterns[0].description, "Toolbox call");
    ctx.patterns = patterns;
    ctx.pattern_count = 1;

    var_info_t vars[1];
    memset(vars, 0, sizeof(vars));
    vars[0].func_entry = 0x1000;
    vars[0].location = 1; /* DP */
    vars[0].offset = 0x20;
    vars[0].size = 2;
    vars[0].first_def = 0x1004;
    vars[0].last_use = 0x1006;
    strcpy(vars[0].name, "dp_20");
    ctx.variables = vars;
    ctx.var_count = 1;

    const char *out_path = "test_export_analysis.json";
    bool ok = export_analysis_json(&ctx, out_path);
    TEST_ASSERT(ok, "export_analysis_json returns true");

    char *payload = read_text_file(out_path);
    TEST_ASSERT(payload != NULL, "export_analysis_json output readable");
    if (payload) {
        TEST_ASSERT(strstr(payload, "\"confidence\"") != NULL,
                    "Pattern confidence field present");
        TEST_ASSERT(strstr(payload, "\"variables\"") != NULL,
                    "Variables section present");
        TEST_ASSERT(strstr(payload, "\"location\"") != NULL,
                    "Variable location field present");
        TEST_ASSERT(strstr(payload, "\"recovery\"") != NULL,
                    "Recovery section present");
        TEST_ASSERT(strstr(payload, "\"keyboard\": 3") != NULL,
                    "Hardware subsystem name and access count exported");
        TEST_ASSERT(strstr(payload, "\"heuristic_targets\"") != NULL,
                    "Recovery heuristic_targets field present");
        TEST_ASSERT(strstr(payload, "\\u00e9") != NULL,
                    "High-ASCII byte escaped as \\u00e9 in JSON");
        TEST_ASSERT(strchr(payload, (char)0xE9) == NULL,
                    "No raw high-ASCII byte leaks into JSON output");
        free(payload);
    }

    remove(out_path);

    printf("\nSummary: %d passed, %d failed\n", tests_passed, tests_failed);
    return tests_failed ? 1 : 0;
}
