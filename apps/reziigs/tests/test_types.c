/*
 * test_types.c - Unit tests for the Rez resource type system
 * Part of the Rosetta toolchain test suite
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "rez.h"

/* Stub for rez_parse (declared in types.c, defined in parser.c) */
bool rez_parse(rez_file_t *rf, const char *source, size_t length,
               const rez_options_t *options) {
    (void)rf; (void)source; (void)length; (void)options;
    return false;
}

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

/*=== Resource File Tests ===*/

TEST(file_create_free) {
    rez_file_t *rf = rez_file_create();
    ASSERT(rf != NULL);
    ASSERT(rf->count == 0);
    ASSERT(rf->capacity == 16);
    ASSERT(rf->resources != NULL);
    rez_file_free(rf);
}

TEST(file_free_null) {
    /* Should not crash */
    rez_file_free(NULL);
}

TEST(add_resource_basic) {
    rez_file_t *rf = rez_file_create();
    ASSERT(rf != NULL);

    uint8_t data[] = { 0x05, 'H', 'e', 'l', 'l', 'o' };
    ASSERT(rez_add_resource(rf, rPString, 1, "greeting", 0, data, sizeof(data)));
    ASSERT(rf->count == 1);
    ASSERT(rf->resources[0].type == rPString);
    ASSERT(rf->resources[0].id == 1);
    ASSERT(strcmp(rf->resources[0].name, "greeting") == 0);
    ASSERT(rf->resources[0].data_size == sizeof(data));
    ASSERT(memcmp(rf->resources[0].data, data, sizeof(data)) == 0);

    rez_file_free(rf);
}

TEST(add_resource_null_name) {
    rez_file_t *rf = rez_file_create();
    ASSERT(rf != NULL);

    uint8_t data[] = { 0x01 };
    ASSERT(rez_add_resource(rf, rIcon, 100, NULL, 0, data, 1));
    ASSERT(rf->count == 1);
    ASSERT(rf->resources[0].name == NULL);

    rez_file_free(rf);
}

TEST(add_resource_null_data) {
    rez_file_t *rf = rez_file_create();
    ASSERT(rf != NULL);

    ASSERT(rez_add_resource(rf, rCString, 1, NULL, 0, NULL, 0));
    ASSERT(rf->count == 1);
    ASSERT(rf->resources[0].data == NULL);
    ASSERT(rf->resources[0].data_size == 0);

    rez_file_free(rf);
}

TEST(add_resource_null_rf) {
    ASSERT(!rez_add_resource(NULL, rPString, 1, NULL, 0, NULL, 0));
}

TEST(add_resource_capacity_growth) {
    rez_file_t *rf = rez_file_create();
    ASSERT(rf != NULL);
    ASSERT(rf->capacity == 16);

    uint8_t data[] = { 0x00 };
    for (int i = 0; i < 20; i++) {
        ASSERT(rez_add_resource(rf, rPString, (uint32_t)i, NULL, 0, data, 1));
    }
    ASSERT(rf->count == 20);
    ASSERT(rf->capacity >= 20);

    rez_file_free(rf);
}

TEST(add_resource_with_attributes) {
    rez_file_t *rf = rez_file_create();
    ASSERT(rf != NULL);

    uint16_t attrs = attrLocked | purgeable3;
    ASSERT(rez_add_resource(rf, rWindow, 1, NULL, attrs, NULL, 0));
    ASSERT(rf->resources[0].attr == attrs);

    rez_file_free(rf);
}

/*=== Find Resource Tests ===*/

TEST(find_resource_found) {
    rez_file_t *rf = rez_file_create();
    ASSERT(rf != NULL);

    uint8_t data1[] = { 0x01 };
    uint8_t data2[] = { 0x02 };
    ASSERT(rez_add_resource(rf, rPString, 1, NULL, 0, data1, 1));
    ASSERT(rez_add_resource(rf, rCString, 2, NULL, 0, data2, 1));

    rez_resource_t *found = rez_find_resource(rf, rCString, 2);
    ASSERT(found != NULL);
    ASSERT(found->type == rCString);
    ASSERT(found->id == 2);
    ASSERT(found->data[0] == 0x02);

    rez_file_free(rf);
}

TEST(find_resource_not_found) {
    rez_file_t *rf = rez_file_create();
    ASSERT(rf != NULL);

    uint8_t data[] = { 0x01 };
    ASSERT(rez_add_resource(rf, rPString, 1, NULL, 0, data, 1));

    ASSERT(rez_find_resource(rf, rPString, 99) == NULL);
    ASSERT(rez_find_resource(rf, rCString, 1) == NULL);

    rez_file_free(rf);
}

TEST(find_resource_null_rf) {
    ASSERT(rez_find_resource(NULL, rPString, 1) == NULL);
}

/*=== Type Name Mapping Tests ===*/

TEST(type_name_known) {
    ASSERT(strcmp(rez_type_name(rIcon), "rIcon") == 0);
    ASSERT(strcmp(rez_type_name(rPString), "rPString") == 0);
    ASSERT(strcmp(rez_type_name(rCString), "rCString") == 0);
    ASSERT(strcmp(rez_type_name(rWindParam1), "rWindParam1") == 0);
    ASSERT(strcmp(rez_type_name(rMenu), "rMenu") == 0);
    ASSERT(strcmp(rez_type_name(rVersion), "rVersion") == 0);
}

TEST(type_name_unknown) {
    ASSERT(strcmp(rez_type_name(0x0000), "unknown") == 0);
    ASSERT(strcmp(rez_type_name(0xFFFF), "unknown") == 0);
}

TEST(type_from_name_known) {
    ASSERT(rez_type_from_name("rIcon") == rIcon);
    ASSERT(rez_type_from_name("rPString") == rPString);
    ASSERT(rez_type_from_name("rWindParam1") == rWindParam1);
}

TEST(type_from_name_case_insensitive) {
    ASSERT(rez_type_from_name("RICON") == rIcon);
    ASSERT(rez_type_from_name("rpstring") == rPString);
}

TEST(type_from_name_unknown) {
    ASSERT(rez_type_from_name("rNonExistent") == 0);
    ASSERT(rez_type_from_name(NULL) == 0);
}

/*=== Validation Tests ===*/

TEST(duplicate_resource_warning) {
    rez_file_t *rf = rez_file_create();
    ASSERT(rf != NULL);

    uint8_t data1[] = { 0x01 };
    uint8_t data2[] = { 0x02 };
    ASSERT(rez_add_resource(rf, rPString, 1, "first", 0, data1, 1));
    ASSERT(rf->warning_count == 0);

    /* Same type+ID should produce a warning */
    ASSERT(rez_add_resource(rf, rPString, 1, "second", 0, data2, 1));
    ASSERT(rf->warning_count == 1);
    /* Ledger REZ-01.  This used to require the warning to be IN
     * `rf->error` -- the channel a failed compile is read from -- which
     * is the defect, not the contract: a later genuine write failure
     * printed this stale message as its own reason, and nothing printed
     * the duplicate.  The warning now goes to stderr where it happens;
     * the error channel stays clean unless the compile actually failed,
     * which under a non-strict run it did not. */
    ASSERT(rf->error == NULL);

    /* Last-wins: the duplicate OVERWRITES in place, so there is exactly one
       (type,id) entry (not two appended) — a valid single-index fork. */
    ASSERT(rf->count == 1);

    rez_file_free(rf);
}

TEST(duplicate_different_type_ok) {
    rez_file_t *rf = rez_file_create();
    ASSERT(rf != NULL);

    uint8_t data[] = { 0x01 };
    /* Same ID but different type — not a duplicate */
    ASSERT(rez_add_resource(rf, rPString, 1, NULL, 0, data, 1));
    ASSERT(rez_add_resource(rf, rCString, 1, NULL, 0, data, 1));
    ASSERT(rf->warning_count == 0);
    ASSERT(rf->count == 2);

    rez_file_free(rf);
}

TEST(duplicate_different_id_ok) {
    rez_file_t *rf = rez_file_create();
    ASSERT(rf != NULL);

    uint8_t data[] = { 0x01 };
    /* Same type but different ID — not a duplicate */
    ASSERT(rez_add_resource(rf, rPString, 1, NULL, 0, data, 1));
    ASSERT(rez_add_resource(rf, rPString, 2, NULL, 0, data, 1));
    ASSERT(rf->warning_count == 0);
    ASSERT(rf->count == 2);

    rez_file_free(rf);
}

TEST(warning_count_accumulates) {
    rez_file_t *rf = rez_file_create();
    ASSERT(rf != NULL);

    uint8_t data[] = { 0x01 };
    ASSERT(rez_add_resource(rf, rPString, 1, NULL, 0, data, 1));
    ASSERT(rez_add_resource(rf, rPString, 1, NULL, 0, data, 1)); /* dup 1 */
    ASSERT(rez_add_resource(rf, rPString, 1, NULL, 0, data, 1)); /* dup 2 */
    ASSERT(rf->warning_count == 2);

    rez_file_free(rf);
}

/*=== Error Message Tests ===*/

TEST(get_error_null) {
    const char *err = rez_get_error(NULL);
    ASSERT(err != NULL);
    ASSERT(strcmp(err, "Invalid resource file") == 0);
}

TEST(get_error_none) {
    rez_file_t *rf = rez_file_create();
    ASSERT(rf != NULL);
    const char *err = rez_get_error(rf);
    ASSERT(err == NULL); /* No error set */
    rez_file_free(rf);
}

int main(void) {
    printf("reziigs types tests\n");

    RUN_TEST(file_create_free);
    RUN_TEST(file_free_null);
    RUN_TEST(add_resource_basic);
    RUN_TEST(add_resource_null_name);
    RUN_TEST(add_resource_null_data);
    RUN_TEST(add_resource_null_rf);
    RUN_TEST(add_resource_capacity_growth);
    RUN_TEST(add_resource_with_attributes);
    RUN_TEST(find_resource_found);
    RUN_TEST(find_resource_not_found);
    RUN_TEST(find_resource_null_rf);
    RUN_TEST(type_name_known);
    RUN_TEST(type_name_unknown);
    RUN_TEST(type_from_name_known);
    RUN_TEST(type_from_name_case_insensitive);
    RUN_TEST(type_from_name_unknown);
    RUN_TEST(duplicate_resource_warning);
    RUN_TEST(duplicate_different_type_ok);
    RUN_TEST(duplicate_different_id_ok);
    RUN_TEST(warning_count_accumulates);
    RUN_TEST(get_error_null);
    RUN_TEST(get_error_none);

    printf("\nResults: %d passed, %d failed\n", tests_passed, tests_failed);
    return tests_failed > 0 ? 1 : 0;
}
