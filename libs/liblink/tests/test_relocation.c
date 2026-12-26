/**
 * @file test_relocation.c
 * @brief Unit tests for liblink relocation module
 */

#include "liblink.h"
#include <stdio.h>
#include <string.h>

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST(name) static void test_##name(void)
#define RUN_TEST(name) do { \
    printf("  Running %s...", #name); \
    test_##name(); \
    printf(" PASS\n"); \
    tests_passed++; \
} while(0)

#define ASSERT(cond) do { \
    if (!(cond)) { \
        printf(" FAIL\n"); \
        printf("    Assertion failed: %s\n", #cond); \
        printf("    At %s:%d\n", __FILE__, __LINE__); \
        tests_failed++; \
        return; \
    } \
} while(0)

/*===========================================================================
 * Tests
 *===========================================================================*/

TEST(table_create) {
    liblink_reloc_table_t *table = liblink_reloc_table_create();
    ASSERT(table != NULL);
    ASSERT(table->count == 0);
    ASSERT(table->applied_count == 0);
    ASSERT(table->failed_count == 0);
    liblink_reloc_table_free(table);
}

TEST(patch_byte) {
    uint8_t data[16] = {0};
    ASSERT(liblink_patch_byte(data, 16, 0, 0xAB) == true);
    ASSERT(data[0] == 0xAB);

    ASSERT(liblink_patch_byte(data, 16, 15, 0xCD) == true);
    ASSERT(data[15] == 0xCD);

    /* Out of bounds */
    ASSERT(liblink_patch_byte(data, 16, 16, 0xFF) == false);
    ASSERT(liblink_patch_byte(NULL, 16, 0, 0xFF) == false);
}

TEST(patch_word) {
    uint8_t data[16] = {0};
    ASSERT(liblink_patch_word(data, 16, 0, 0x1234) == true);
    ASSERT(data[0] == 0x34);  /* Little-endian */
    ASSERT(data[1] == 0x12);

    /* Out of bounds */
    ASSERT(liblink_patch_word(data, 16, 15, 0x1234) == false);
}

TEST(patch_long) {
    uint8_t data[16] = {0};
    ASSERT(liblink_patch_long(data, 16, 0, 0x123456) == true);
    ASSERT(data[0] == 0x56);
    ASSERT(data[1] == 0x34);
    ASSERT(data[2] == 0x12);

    /* Out of bounds */
    ASSERT(liblink_patch_long(data, 16, 14, 0x123456) == false);
}

TEST(patch_dword) {
    uint8_t data[16] = {0};
    ASSERT(liblink_patch_dword(data, 16, 0, 0x12345678) == true);
    ASSERT(data[0] == 0x78);
    ASSERT(data[1] == 0x56);
    ASSERT(data[2] == 0x34);
    ASSERT(data[3] == 0x12);

    /* Out of bounds */
    ASSERT(liblink_patch_dword(data, 16, 13, 0x12345678) == false);
}

TEST(reloc_type_name) {
    ASSERT(strcmp(liblink_reloc_type_name(LIBLINK_RELOC_ABSOLUTE), "ABSOLUTE") == 0);
    ASSERT(strcmp(liblink_reloc_type_name(LIBLINK_RELOC_SEGMENT), "SEGMENT") == 0);
    ASSERT(strcmp(liblink_reloc_type_name(LIBLINK_RELOC_INTERSEG), "INTERSEG") == 0);
}

TEST(validate_value) {
    liblink_reloc_entry_t reloc = {0};

    reloc.size = 1;
    reloc.target_value = 0xFF;
    ASSERT(liblink_reloc_validate_value(&reloc) == true);
    reloc.target_value = 0x100;
    ASSERT(liblink_reloc_validate_value(&reloc) == false);

    reloc.size = 2;
    reloc.target_value = 0xFFFF;
    ASSERT(liblink_reloc_validate_value(&reloc) == true);
    reloc.target_value = 0x10000;
    ASSERT(liblink_reloc_validate_value(&reloc) == false);

    reloc.size = 3;
    reloc.target_value = 0xFFFFFF;
    ASSERT(liblink_reloc_validate_value(&reloc) == true);
    reloc.target_value = 0x1000000;
    ASSERT(liblink_reloc_validate_value(&reloc) == false);
}

TEST(table_null_handling) {
    ASSERT(liblink_reloc_table_get_error(NULL) == NULL);
    ASSERT(liblink_reloc_all_resolved(NULL) == false);
    ASSERT(liblink_reloc_all_applied(NULL) == false);
    liblink_reloc_table_free(NULL);  /* Should not crash */
}

/*===========================================================================
 * Main
 *===========================================================================*/

int main(void) {
    printf("liblink Relocation Tests\n");
    printf("=========================\n\n");

    liblink_init();

    RUN_TEST(table_create);
    RUN_TEST(patch_byte);
    RUN_TEST(patch_word);
    RUN_TEST(patch_long);
    RUN_TEST(patch_dword);
    RUN_TEST(reloc_type_name);
    RUN_TEST(validate_value);
    RUN_TEST(table_null_handling);

    liblink_shutdown();

    printf("\n=========================\n");
    printf("Results: %d passed, %d failed\n", tests_passed, tests_failed);

    return tests_failed > 0 ? 1 : 0;
}
