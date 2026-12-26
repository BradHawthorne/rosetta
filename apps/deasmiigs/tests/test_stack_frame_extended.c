/**
 * @file test_stack_frame_extended.c
 * @brief Extended tests for Phase 4 stack frame analysis APIs
 *
 * Tests the new frame type classification and pattern detection APIs.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "disasm_internal.h"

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
} while(0)

/*===========================================================================
 * Frame Type Name Tests
 *===========================================================================*/

static void test_frame_type_name(void) {
    printf("Testing frame_type_name()...\n");

    TEST_ASSERT(strcmp(frame_type_name(FRAME_NONE), "none") == 0,
                "FRAME_NONE returns 'none'");

    TEST_ASSERT(strcmp(frame_type_name(FRAME_DP_STANDARD), "dp_standard") == 0,
                "FRAME_DP_STANDARD returns 'dp_standard'");

    TEST_ASSERT(strcmp(frame_type_name(FRAME_DP_SIMPLE), "dp_simple") == 0,
                "FRAME_DP_SIMPLE returns 'dp_simple'");

    TEST_ASSERT(strcmp(frame_type_name(FRAME_PUSH_ONLY), "push_only") == 0,
                "FRAME_PUSH_ONLY returns 'push_only'");

    TEST_ASSERT(strcmp(frame_type_name(FRAME_CUSTOM), "custom") == 0,
                "FRAME_CUSTOM returns 'custom'");

    TEST_ASSERT(frame_type_name((frame_type_t)99) != NULL,
                "Invalid type returns non-NULL");
}

/*===========================================================================
 * Frame Init Tests
 *===========================================================================*/

static void test_frame_init(void) {
    printf("Testing frame_init()...\n");

    frame_info_t info;

    /* Initialize with garbage */
    memset(&info, 0xFF, sizeof(info));

    frame_init(&info);

    TEST_ASSERT(info.type == FRAME_NONE, "Type initialized to FRAME_NONE");
    TEST_ASSERT(info.local_size == 0, "local_size initialized to 0");
    TEST_ASSERT(info.frame_size == 0, "frame_size initialized to 0");
    TEST_ASSERT(info.local_count == 0, "local_count initialized to 0");
    TEST_ASSERT(!info.saves_dp, "saves_dp initialized to false");
    TEST_ASSERT(!info.saves_a, "saves_a initialized to false");

    /* NULL safety */
    frame_init(NULL);  /* Should not crash */
    TEST_ASSERT(1, "NULL safety for frame_init");
}

/*===========================================================================
 * Frame Add Local Tests
 *===========================================================================*/

static void test_frame_add_local(void) {
    printf("Testing frame_add_local()...\n");

    frame_info_t info;
    frame_init(&info);

    /* Add first local */
    TEST_ASSERT(frame_add_local(&info, -2, 2, false),
                "Added first local");
    TEST_ASSERT(info.local_count == 1, "local_count is 1");

    /* Add second local */
    TEST_ASSERT(frame_add_local(&info, -4, 2, false),
                "Added second local");
    TEST_ASSERT(info.local_count == 2, "local_count is 2");

    /* Add parameter */
    TEST_ASSERT(frame_add_local(&info, 4, 2, true),
                "Added parameter");
    TEST_ASSERT(info.locals[2].is_parameter, "Third entry is parameter");

    /* Duplicate offset updates existing */
    TEST_ASSERT(frame_add_local(&info, -2, 4, false),
                "Updated existing local");
    TEST_ASSERT(info.local_count == 3, "local_count still 3");
    TEST_ASSERT(info.locals[0].size == 4, "Size updated to 4");

    /* NULL safety */
    TEST_ASSERT(!frame_add_local(NULL, 0, 2, false),
                "NULL safety for frame_add_local");
}

/*===========================================================================
 * Frame Detect Setup Tests
 *===========================================================================*/

static void test_detect_dp_standard(void) {
    printf("Testing frame_detect_setup() - DP_STANDARD...\n");

    frame_info_t info;

    /* PHD; TSC; SEC; SBC #$0020; TCS; TCD pattern */
    uint8_t standard_prologue[] = {
        0x0B,                   /* PHD */
        0x3B,                   /* TSC */
        0x38,                   /* SEC */
        0xE9, 0x20, 0x00,       /* SBC #$0020 */
        0x1B,                   /* TCS */
        0x5B                    /* TCD */
    };

    size_t consumed = frame_detect_setup(standard_prologue, sizeof(standard_prologue), &info);

    TEST_ASSERT(consumed == sizeof(standard_prologue),
                "Consumed all bytes");
    TEST_ASSERT(info.type == FRAME_DP_STANDARD,
                "Detected DP_STANDARD frame");
    TEST_ASSERT(info.local_size == 0x20,
                "Local size is $20");
    TEST_ASSERT(info.frame_size == 0x22,
                "Frame size is $22 (locals + saved DP)");
    TEST_ASSERT(info.saves_dp,
                "Saves DP register");
    TEST_ASSERT(info.uses_dp_relative,
                "Uses DP-relative addressing");
}

static void test_detect_dp_simple(void) {
    printf("Testing frame_detect_setup() - DP_SIMPLE...\n");

    frame_info_t info;

    /* PHD; TSC; TCD pattern (no locals) */
    uint8_t simple_prologue[] = {
        0x0B,                   /* PHD */
        0x3B,                   /* TSC */
        0x5B                    /* TCD */
    };

    size_t consumed = frame_detect_setup(simple_prologue, sizeof(simple_prologue), &info);

    TEST_ASSERT(consumed == sizeof(simple_prologue),
                "Consumed all bytes");
    TEST_ASSERT(info.type == FRAME_DP_SIMPLE,
                "Detected DP_SIMPLE frame");
    TEST_ASSERT(info.local_size == 0,
                "No local variables");
    TEST_ASSERT(info.frame_size == 2,
                "Frame size is 2 (saved DP only)");
}

static void test_detect_push_only(void) {
    printf("Testing frame_detect_setup() - PUSH_ONLY...\n");

    frame_info_t info;

    /* PHX; PHY; PHA pattern */
    uint8_t push_prologue[] = {
        0xDA,                   /* PHX */
        0x5A,                   /* PHY */
        0x48                    /* PHA */
    };

    size_t consumed = frame_detect_setup(push_prologue, sizeof(push_prologue), &info);

    TEST_ASSERT(consumed == sizeof(push_prologue),
                "Consumed all bytes");
    TEST_ASSERT(info.type == FRAME_PUSH_ONLY,
                "Detected PUSH_ONLY frame");
    TEST_ASSERT(info.saves_x, "Saves X");
    TEST_ASSERT(info.saves_y, "Saves Y");
    TEST_ASSERT(info.saves_a, "Saves A");
    TEST_ASSERT(info.frame_size == 6,
                "Frame size is 6 (2+2+2)");
}

static void test_detect_no_frame(void) {
    printf("Testing frame_detect_setup() - no frame...\n");

    frame_info_t info;

    /* LDA #$00; RTS pattern - not a prologue */
    uint8_t no_prologue[] = {
        0xA9, 0x00,             /* LDA #$00 */
        0x60                    /* RTS */
    };

    size_t consumed = frame_detect_setup(no_prologue, sizeof(no_prologue), &info);

    TEST_ASSERT(consumed == 0,
                "Consumed 0 bytes for non-prologue");
    TEST_ASSERT(info.type == FRAME_NONE,
                "Detected FRAME_NONE");
}

/*===========================================================================
 * Frame Is DP Teardown Tests
 *===========================================================================*/

static void test_is_dp_teardown(void) {
    printf("Testing frame_is_dp_teardown()...\n");

    /* Simple PLD */
    uint8_t simple[] = { 0x2B };  /* PLD */
    TEST_ASSERT(frame_is_dp_teardown(simple, sizeof(simple)),
                "Simple PLD is teardown");

    /* TDC; TCS; PLD pattern */
    uint8_t standard[] = { 0x7B, 0x1B, 0x2B };  /* TDC; TCS; PLD */
    TEST_ASSERT(frame_is_dp_teardown(standard, sizeof(standard)),
                "TDC; TCS; PLD is teardown");

    /* PLA; PLX; PLD pattern */
    uint8_t with_pulls[] = { 0x68, 0xFA, 0x2B };  /* PLA; PLX; PLD */
    TEST_ASSERT(frame_is_dp_teardown(with_pulls, sizeof(with_pulls)),
                "PLA; PLX; PLD is teardown");

    /* Not a teardown */
    uint8_t not_teardown[] = { 0x60 };  /* RTS */
    TEST_ASSERT(!frame_is_dp_teardown(not_teardown, sizeof(not_teardown)),
                "RTS is not teardown");

    /* NULL safety */
    TEST_ASSERT(!frame_is_dp_teardown(NULL, 0),
                "NULL safety");
}

/*===========================================================================
 * Frame Format Summary Tests
 *===========================================================================*/

static void test_frame_format_summary(void) {
    printf("Testing frame_format_summary()...\n");

    char buf[256];
    frame_info_t info;

    /* DP_STANDARD with locals and saved regs */
    frame_init(&info);
    info.type = FRAME_DP_STANDARD;
    info.frame_size = 34;
    info.local_size = 32;
    info.saves_dp = true;
    info.saves_x = true;
    info.saves_y = true;

    const char *result = frame_format_summary(&info, buf, sizeof(buf));

    TEST_ASSERT(result != NULL, "Returns non-NULL");
    TEST_ASSERT(strstr(buf, "dp_standard") != NULL,
                "Contains frame type");
    TEST_ASSERT(strstr(buf, "34") != NULL,
                "Contains frame size");
    TEST_ASSERT(strstr(buf, "32") != NULL,
                "Contains local size");
    TEST_ASSERT(strstr(buf, "D") != NULL,
                "Shows saved DP");
    TEST_ASSERT(strstr(buf, "X") != NULL,
                "Shows saved X");
    TEST_ASSERT(strstr(buf, "Y") != NULL,
                "Shows saved Y");

    /* NULL safety */
    TEST_ASSERT(frame_format_summary(NULL, buf, sizeof(buf)) == NULL,
                "NULL info returns NULL");
    TEST_ASSERT(frame_format_summary(&info, NULL, sizeof(buf)) == NULL,
                "NULL buffer returns NULL");
    TEST_ASSERT(frame_format_summary(&info, buf, 0) == NULL,
                "Zero length returns NULL");
}

/*===========================================================================
 * Main
 *===========================================================================*/

int main(void) {
    printf("=== Stack Frame Extended Tests (Phase 4) ===\n\n");

    /* Type name tests */
    test_frame_type_name();

    /* Init tests */
    test_frame_init();

    /* Add local tests */
    test_frame_add_local();

    /* Detect setup tests */
    test_detect_dp_standard();
    test_detect_dp_simple();
    test_detect_push_only();
    test_detect_no_frame();

    /* Teardown tests */
    test_is_dp_teardown();

    /* Format tests */
    test_frame_format_summary();

    printf("\n=== Results ===\n");
    printf("Passed: %d\n", tests_passed);
    printf("Failed: %d\n", tests_failed);

    return tests_failed > 0 ? 1 : 0;
}
