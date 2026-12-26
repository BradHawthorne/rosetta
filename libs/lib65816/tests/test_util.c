/**
 * @file test_util.c
 * @brief Unit tests for utility functions
 */

#include "lib65816.h"
#include "lib65816_util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST(name) static void test_##name(void)
#define RUN_TEST(name) do { \
    printf("  Testing " #name "... "); \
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

/*===========================================================================
 * Endian Tests
 *===========================================================================*/

TEST(read_u16_le) {
    uint8_t data[] = { 0x34, 0x12 };
    uint16_t val = read_u16_le(data);
    ASSERT(val == 0x1234);
}

TEST(read_u24_le) {
    uint8_t data[] = { 0x56, 0x34, 0x12 };
    uint32_t val = read_u24_le(data);
    ASSERT(val == 0x123456);
}

TEST(read_u32_le) {
    uint8_t data[] = { 0x78, 0x56, 0x34, 0x12 };
    uint32_t val = read_u32_le(data);
    ASSERT(val == 0x12345678);
}

/* High-bit MSB: buf[3] >= 0x80 must not invoke signed-overflow UB and must
 * yield the full unsigned value (regression for the int-promotion bug). */
TEST(read_u32_le_high_bit) {
    uint8_t data[] = { 0x00, 0x00, 0x00, 0x80 };
    ASSERT(read_u32_le(data) == 0x80000000u);

    uint8_t all_ff[] = { 0xFF, 0xFF, 0xFF, 0xFF };
    ASSERT(read_u32_le(all_ff) == 0xFFFFFFFFu);

    uint8_t mixed[] = { 0x21, 0x43, 0x65, 0x87 };
    ASSERT(read_u32_le(mixed) == 0x87654321u);
}

TEST(write_u16_le) {
    uint8_t data[2];
    write_u16_le(data, 0x1234);
    ASSERT(data[0] == 0x34);
    ASSERT(data[1] == 0x12);
}

TEST(write_u24_le) {
    uint8_t data[3];
    write_u24_le(data, 0x123456);
    ASSERT(data[0] == 0x56);
    ASSERT(data[1] == 0x34);
    ASSERT(data[2] == 0x12);
}

TEST(write_u32_le) {
    uint8_t data[4];
    write_u32_le(data, 0x12345678);
    ASSERT(data[0] == 0x78);
    ASSERT(data[1] == 0x56);
    ASSERT(data[2] == 0x34);
    ASSERT(data[3] == 0x12);
}

/*===========================================================================
 * String Tests
 *===========================================================================*/

TEST(strdup_safe) {
    char *s = strdup_safe("hello");
    ASSERT(s != NULL);
    ASSERT(strcmp(s, "hello") == 0);
    free(s);

    char *n = strdup_safe(NULL);
    ASSERT(n == NULL);
}

TEST(strcasecmp_portable) {
    ASSERT(strcasecmp_portable("hello", "hello") == 0);
    ASSERT(strcasecmp_portable("HELLO", "hello") == 0);
    ASSERT(strcasecmp_portable("Hello", "HELLO") == 0);
    ASSERT(strcasecmp_portable("abc", "abd") < 0);
    ASSERT(strcasecmp_portable("abd", "abc") > 0);
}

/*===========================================================================
 * Hash Tests
 *===========================================================================*/

TEST(hash_djb2) {
    uint32_t h1 = hash_djb2("test");
    uint32_t h2 = hash_djb2("test");
    ASSERT(h1 == h2);  /* Same string, same hash */

    uint32_t h3 = hash_djb2("Test");
    ASSERT(h1 != h3);  /* Case matters */

    uint32_t h4 = hash_djb2("hello");
    ASSERT(h1 != h4);  /* Different strings, different hash */
}

TEST(hash_djb2_nocase) {
    uint32_t h1 = hash_djb2_nocase("test");
    uint32_t h2 = hash_djb2_nocase("TEST");
    uint32_t h3 = hash_djb2_nocase("Test");
    ASSERT(h1 == h2);
    ASSERT(h2 == h3);
}

/*===========================================================================
 * Buffer Tests
 *===========================================================================*/

TEST(buffer_init_test) {
    buffer_t buf;
    int result = buffer_init(&buf, 64);
    ASSERT(result == 0);
    ASSERT(buf.size == 0);
    ASSERT(buf.capacity >= 64);
    buffer_free(&buf);
}

TEST(buffer_append_test) {
    buffer_t buf;
    buffer_init(&buf, 16);

    uint8_t data1[] = { 1, 2, 3, 4 };
    int ok = buffer_append(&buf, data1, sizeof(data1));
    ASSERT(ok == 0);
    ASSERT(buf.size == 4);

    uint8_t data2[] = { 5, 6, 7, 8 };
    ok = buffer_append(&buf, data2, sizeof(data2));
    ASSERT(ok == 0);
    ASSERT(buf.size == 8);

    ASSERT(buf.data[0] == 1);
    ASSERT(buf.data[7] == 8);

    buffer_free(&buf);
}

TEST(buffer_grow) {
    buffer_t buf;
    buffer_init(&buf, 4);
    size_t initial = buf.capacity;

    /* Write more than initial capacity */
    uint8_t data[32];
    memset(data, 0xAA, sizeof(data));
    int ok = buffer_append(&buf, data, sizeof(data));
    ASSERT(ok == 0);
    ASSERT(buf.size == 32);
    ASSERT(buf.capacity > initial);

    buffer_free(&buf);
}

TEST(buffer_append_byte_test) {
    buffer_t buf;
    buffer_init(&buf, 8);

    buffer_append_byte(&buf, 0x12);
    buffer_append_byte(&buf, 0x34);
    ASSERT(buf.size == 2);
    ASSERT(buf.data[0] == 0x12);
    ASSERT(buf.data[1] == 0x34);

    buffer_free(&buf);
}

/*===========================================================================
 * Error Handling Tests
 *===========================================================================*/

TEST(error_handling) {
    clear_error();
    ASSERT(get_error() == NULL || strlen(get_error()) == 0);

    set_error("Test error %d", 42);
    const char *err = get_error();
    ASSERT(err != NULL);
    ASSERT(strstr(err, "Test error 42") != NULL);

    clear_error();
    ASSERT(get_error() == NULL || strlen(get_error()) == 0);
}

/*===========================================================================
 * Allocation Tests
 *===========================================================================*/

TEST(alloc_zero) {
    uint8_t *mem = (uint8_t*)alloc_zero(64);
    ASSERT(mem != NULL);

    /* Verify zeroed */
    for (int i = 0; i < 64; i++) {
        ASSERT(mem[i] == 0);
    }

    free(mem);
}

/*===========================================================================
 * Main
 *===========================================================================*/

int main(void) {
    printf("lib65816 utility tests\n");
    printf("======================\n");

    lib65816_init();

    RUN_TEST(read_u16_le);
    RUN_TEST(read_u24_le);
    RUN_TEST(read_u32_le);
    RUN_TEST(read_u32_le_high_bit);
    RUN_TEST(write_u16_le);
    RUN_TEST(write_u24_le);
    RUN_TEST(write_u32_le);
    RUN_TEST(strdup_safe);
    RUN_TEST(strcasecmp_portable);
    RUN_TEST(hash_djb2);
    RUN_TEST(hash_djb2_nocase);
    RUN_TEST(buffer_init_test);
    RUN_TEST(buffer_append_test);
    RUN_TEST(buffer_grow);
    RUN_TEST(buffer_append_byte_test);
    RUN_TEST(error_handling);
    RUN_TEST(alloc_zero);

    lib65816_cleanup();

    printf("======================\n");
    printf("Results: %d passed, %d failed\n", tests_passed, tests_failed);

    return tests_failed > 0 ? 1 : 0;
}
