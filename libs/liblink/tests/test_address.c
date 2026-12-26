/**
 * @file test_address.c
 * @brief Unit tests for liblink address module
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

TEST(map_create) {
    liblink_map_t *map = liblink_map_create();
    ASSERT(map != NULL);
    ASSERT(map->count == 0);
    ASSERT(map->total_size == 0);
    liblink_map_free(map);
}

TEST(config_default) {
    liblink_config_t config = liblink_config_default();
    ASSERT(config.base_address == 0x2000);
    ASSERT(config.alignment == 1);
    ASSERT(config.respect_org == true);
    ASSERT(config.pack_segments == true);
    ASSERT(config.check_bank_boundaries == true);
}

TEST(align_address) {
    ASSERT(liblink_align_address(0x1000, 1) == 0x1000);
    ASSERT(liblink_align_address(0x1001, 4) == 0x1004);
    ASSERT(liblink_align_address(0x1004, 4) == 0x1004);
    ASSERT(liblink_align_address(0x1000, 256) == 0x1000);
    ASSERT(liblink_align_address(0x1001, 256) == 0x1100);
}

TEST(fits_in_bank) {
    ASSERT(liblink_fits_in_bank(0x0000, 0x100) == true);
    ASSERT(liblink_fits_in_bank(0xFFFF, 1) == true);
    ASSERT(liblink_fits_in_bank(0xFFFF, 2) == false);  /* Crosses to next bank */
    ASSERT(liblink_fits_in_bank(0x0000, 0x10000) == true);  /* Exactly one bank */
    ASSERT(liblink_fits_in_bank(0x0000, 0x10001) == false);
}

TEST(get_bank) {
    ASSERT(liblink_get_bank(0x0000) == 0);
    ASSERT(liblink_get_bank(0xFFFF) == 0);
    ASSERT(liblink_get_bank(0x10000) == 1);
    ASSERT(liblink_get_bank(0x1FFFF) == 1);
    ASSERT(liblink_get_bank(0x20000) == 2);
}

TEST(next_bank) {
    ASSERT(liblink_next_bank(0x0000) == 0x10000);
    ASSERT(liblink_next_bank(0x5000) == 0x10000);
    ASSERT(liblink_next_bank(0xFFFF) == 0x10000);
    ASSERT(liblink_next_bank(0x10000) == 0x20000);
}

TEST(kind_name) {
    ASSERT(strcmp(liblink_kind_name(LIBLINK_KIND_CODE), "CODE") == 0);
    ASSERT(strcmp(liblink_kind_name(LIBLINK_KIND_DATA), "DATA") == 0);
    ASSERT(strcmp(liblink_kind_name(LIBLINK_KIND_JUMP), "JUMP") == 0);
    ASSERT(strcmp(liblink_kind_name(LIBLINK_KIND_INIT), "INIT") == 0);
}

TEST(map_null_handling) {
    ASSERT(liblink_map_get_error(NULL) == NULL);
    ASSERT(liblink_map_find_placement(NULL, NULL) == NULL);
    ASSERT(liblink_map_find_by_segnum(NULL, 0) == NULL);
    liblink_map_free(NULL);  /* Should not crash */
}

/*===========================================================================
 * Main
 *===========================================================================*/

int main(void) {
    printf("liblink Address Tests\n");
    printf("======================\n\n");

    liblink_init();

    RUN_TEST(map_create);
    RUN_TEST(config_default);
    RUN_TEST(align_address);
    RUN_TEST(fits_in_bank);
    RUN_TEST(get_bank);
    RUN_TEST(next_bank);
    RUN_TEST(kind_name);
    RUN_TEST(map_null_handling);

    liblink_shutdown();

    printf("\n======================\n");
    printf("Results: %d passed, %d failed\n", tests_passed, tests_failed);

    return tests_failed > 0 ? 1 : 0;
}
