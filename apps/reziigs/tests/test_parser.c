/*
 * test_parser.c - Parser validation tests for reziigs
 * Tests semantic validation: unknown types, duplicate IDs, resource parsing
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "rez.h"

/* Forward declaration from parser.c */
bool rez_parse(rez_file_t *rf, const char *source, size_t length,
               const rez_options_t *options);

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST(name) static void test_##name(void)
#define RUN_TEST(name) do { \
    printf("  %-50s ", #name); \
    test_##name(); \
    printf("PASS\n"); \
    tests_passed++; \
} while(0)

#define ASSERT(cond) do { \
    if (!(cond)) { \
        printf("FAIL at line %d: %s\n", __LINE__, #cond); \
        tests_failed++; \
        return; \
    } \
} while(0)

static const rez_options_t DEFAULT_OPTS = {
    .include_paths = NULL,
    .include_count = 0,
    .verbose = false,
    .debug = false,
    .output_format = "resource"
};

/*=== Basic Parsing ===*/

TEST(parse_empty) {
    rez_file_t *rf = rez_file_create();
    ASSERT(rf != NULL);
    ASSERT(rez_parse(rf, "", 0, &DEFAULT_OPTS));
    ASSERT(rf->count == 0);
    rez_file_free(rf);
}

TEST(parse_pstring) {
    rez_file_t *rf = rez_file_create();
    const char *src = "resource rPString(1) { $\"05 48656C6C6F\" };";
    ASSERT(rez_parse(rf, src, strlen(src), &DEFAULT_OPTS));
    ASSERT(rf->count == 1);
    ASSERT(rf->resources[0].type == rPString);
    ASSERT(rf->resources[0].id == 1);
    ASSERT(rf->resources[0].data_size == 6);
    rez_file_free(rf);
}

TEST(parse_cstring) {
    rez_file_t *rf = rez_file_create();
    const char *src = "resource rCString(10) { \"Hello\" };";
    ASSERT(rez_parse(rf, src, strlen(src), &DEFAULT_OPTS));
    ASSERT(rf->count == 1);
    ASSERT(rf->resources[0].type == rCString);
    ASSERT(rf->resources[0].id == 10);
    rez_file_free(rf);
}

TEST(parse_numeric_type) {
    rez_file_t *rf = rez_file_create();
    const char *src = "resource $8006 (1) { $\"03 414243\" };";
    ASSERT(rez_parse(rf, src, strlen(src), &DEFAULT_OPTS));
    ASSERT(rf->count == 1);
    ASSERT(rf->resources[0].type == 0x8006); /* rPString */
    rez_file_free(rf);
}

TEST(parse_multiple_resources) {
    rez_file_t *rf = rez_file_create();
    const char *src =
        "resource rPString(1) { $\"01 41\" };\n"
        "resource rPString(2) { $\"01 42\" };\n"
        "resource rCString(1) { \"test\" };\n";
    ASSERT(rez_parse(rf, src, strlen(src), &DEFAULT_OPTS));
    ASSERT(rf->count == 3);
    ASSERT(rf->warning_count == 0);
    rez_file_free(rf);
}

TEST(parse_with_name) {
    rez_file_t *rf = rez_file_create();
    const char *src = "resource rPString(1, \"greeting\") { $\"05 48656C6C6F\" };";
    ASSERT(rez_parse(rf, src, strlen(src), &DEFAULT_OPTS));
    ASSERT(rf->count == 1);
    ASSERT(rf->resources[0].name != NULL);
    ASSERT(strcmp(rf->resources[0].name, "greeting") == 0);
    rez_file_free(rf);
}

/*=== Semantic Validation ===*/

TEST(reject_unknown_type_name) {
    rez_file_t *rf = rez_file_create();
    const char *src = "resource rBogusType(1) { $\"01\" };";
    ASSERT(!rez_parse(rf, src, strlen(src), &DEFAULT_OPTS));
    ASSERT(rf->error != NULL);
    ASSERT(strstr(rf->error, "Unknown resource type") != NULL);
    ASSERT(rf->count == 0);
    rez_file_free(rf);
}

TEST(reject_zero_type_code) {
    rez_file_t *rf = rez_file_create();
    const char *src = "resource 0 (1) { $\"01\" };";
    ASSERT(!rez_parse(rf, src, strlen(src), &DEFAULT_OPTS));
    ASSERT(rf->error != NULL);
    ASSERT(strstr(rf->error, "Invalid resource type code 0") != NULL);
    rez_file_free(rf);
}

TEST(warn_duplicate_type_id) {
    rez_file_t *rf = rez_file_create();
    const char *src =
        "resource rPString(1) { $\"01 41\" };\n"
        "resource rPString(1) { $\"01 42\" };\n";
    ASSERT(rez_parse(rf, src, strlen(src), &DEFAULT_OPTS));
    /* Last-wins: the second definition overwrites the first in place, so one
       (type,id) entry remains — and a warning is still generated. */
    ASSERT(rf->count == 1);
    ASSERT(rf->warning_count == 1);
    /* Ledger REZ-01: the warning no longer poisons the error channel.
     * See the sibling assertion in test_types.c. */
    ASSERT(rf->error == NULL);
    rez_file_free(rf);
}

TEST(no_warn_different_type_same_id) {
    rez_file_t *rf = rez_file_create();
    const char *src =
        "resource rPString(1) { $\"01 41\" };\n"
        "resource rCString(1) { \"A\" };\n";
    ASSERT(rez_parse(rf, src, strlen(src), &DEFAULT_OPTS));
    ASSERT(rf->count == 2);
    ASSERT(rf->warning_count == 0);
    rez_file_free(rf);
}

/*=== Error Cases ===*/

TEST(error_missing_lparen) {
    rez_file_t *rf = rez_file_create();
    const char *src = "resource rPString 1) { $\"01\" };";
    ASSERT(!rez_parse(rf, src, strlen(src), &DEFAULT_OPTS));
    rez_file_free(rf);
}

TEST(error_missing_rbrace) {
    rez_file_t *rf = rez_file_create();
    const char *src = "resource rPString(1) { $\"01\"";
    ASSERT(!rez_parse(rf, src, strlen(src), &DEFAULT_OPTS));
    rez_file_free(rf);
}

/*=== Item-5: unknown resource attribute fidelity ===*/

/* A KNOWN attribute name maps to its bit and parses (here "preload" = resPreLoad
 * = $0040), regardless of strict mode — the known-attr table absorbs it. */
TEST(known_attr_applied) {
    rez_file_t *rf = rez_file_create();
    const char *src = "resource rPString(1, \"n\", preload) { $\"01 41\" };";
    ASSERT(rez_parse(rf, src, strlen(src), &DEFAULT_OPTS));
    ASSERT(rf->count == 1);
    ASSERT((rf->resources[0].attr & 0x0040) == 0x0040);
    rez_file_free(rf);
}

/* An UNKNOWN attribute is no longer SILENTLY dropped: by default it warns but
 * still parses (back-compat with existing sources). */
TEST(unknown_attr_warns_by_default) {
    rez_file_t *rf = rez_file_create();
    const char *src = "resource rPString(1, \"n\", bogusattr) { $\"01 41\" };";
    ASSERT(rez_parse(rf, src, strlen(src), &DEFAULT_OPTS));
    ASSERT(rf->count == 1);
    rez_file_free(rf);
}

/* Under --strict the same unknown attribute is FAIL-LOUD (closes the fidelity
 * trap where a dropped attr silently produced wrong resource flags). */
TEST(unknown_attr_strict_fails) {
    rez_file_t *rf = rez_file_create();
    rez_options_t strict = DEFAULT_OPTS;
    strict.strict = true;
    const char *src = "resource rPString(1, \"n\", bogusattr) { $\"01 41\" };";
    ASSERT(!rez_parse(rf, src, strlen(src), &strict));
    rez_file_free(rf);
}

int main(void) {
    printf("reziigs parser tests\n");

    RUN_TEST(parse_empty);
    RUN_TEST(parse_pstring);
    RUN_TEST(parse_cstring);
    RUN_TEST(parse_numeric_type);
    RUN_TEST(parse_multiple_resources);
    RUN_TEST(parse_with_name);
    RUN_TEST(reject_unknown_type_name);
    RUN_TEST(reject_zero_type_code);
    RUN_TEST(warn_duplicate_type_id);
    RUN_TEST(no_warn_different_type_same_id);
    RUN_TEST(error_missing_lparen);
    RUN_TEST(error_missing_rbrace);
    RUN_TEST(known_attr_applied);
    RUN_TEST(unknown_attr_warns_by_default);
    RUN_TEST(unknown_attr_strict_fails);

    printf("\nResults: %d passed, %d failed\n", tests_passed, tests_failed);
    return tests_failed > 0 ? 1 : 0;
}
