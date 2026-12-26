/**
 * @file test_loops_extended.c
 * @brief Extended tests for Phase 4 loop analysis APIs
 *
 * Tests the new induction variable detection, loop lookup, and nesting APIs.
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
 * Induction Variable Tests
 *===========================================================================*/

static void test_induction_modifier(void) {
    printf("Testing loop_is_induction_modifier()...\n");

    induction_var_t var;

    /* Test INX (0xE8) */
    TEST_ASSERT(loop_is_induction_modifier(0xE8, &var) && var == INDUCT_X,
                "INX detected as X modifier");

    /* Test DEX (0xCA) */
    TEST_ASSERT(loop_is_induction_modifier(0xCA, &var) && var == INDUCT_X,
                "DEX detected as X modifier");

    /* Test INY (0xC8) */
    TEST_ASSERT(loop_is_induction_modifier(0xC8, &var) && var == INDUCT_Y,
                "INY detected as Y modifier");

    /* Test DEY (0x88) */
    TEST_ASSERT(loop_is_induction_modifier(0x88, &var) && var == INDUCT_Y,
                "DEY detected as Y modifier");

    /* Test INC A (0x1A) */
    TEST_ASSERT(loop_is_induction_modifier(0x1A, &var) && var == INDUCT_A,
                "INC A detected as A modifier");

    /* Test DEC A (0x3A) */
    TEST_ASSERT(loop_is_induction_modifier(0x3A, &var) && var == INDUCT_A,
                "DEC A detected as A modifier");

    /* Test non-modifier (LDA #) */
    TEST_ASSERT(!loop_is_induction_modifier(0xA9, &var),
                "LDA not detected as modifier");

    /* Test NULL safety */
    TEST_ASSERT(!loop_is_induction_modifier(0xE8, NULL),
                "NULL safety check");
}

static void test_induction_test(void) {
    printf("Testing loop_is_induction_test()...\n");

    induction_var_t var;

    /* Test CPX immediate (0xE0) */
    TEST_ASSERT(loop_is_induction_test(0xE0, &var) && var == INDUCT_X,
                "CPX immediate detected as X test");

    /* Test CPX dp (0xE4) */
    TEST_ASSERT(loop_is_induction_test(0xE4, &var) && var == INDUCT_X,
                "CPX dp detected as X test");

    /* Test CPX absolute (0xEC) */
    TEST_ASSERT(loop_is_induction_test(0xEC, &var) && var == INDUCT_X,
                "CPX absolute detected as X test");

    /* Test CPY immediate (0xC0) */
    TEST_ASSERT(loop_is_induction_test(0xC0, &var) && var == INDUCT_Y,
                "CPY immediate detected as Y test");

    /* Test CMP immediate (0xC9) */
    TEST_ASSERT(loop_is_induction_test(0xC9, &var) && var == INDUCT_A,
                "CMP immediate detected as A test");

    /* Test non-test (BNE) */
    TEST_ASSERT(!loop_is_induction_test(0xD0, &var),
                "BNE not detected as test");
}

static void test_induction_name(void) {
    printf("Testing loop_induction_name()...\n");

    TEST_ASSERT(strcmp(loop_induction_name(INDUCT_X), "X") == 0,
                "INDUCT_X returns 'X'");

    TEST_ASSERT(strcmp(loop_induction_name(INDUCT_Y), "Y") == 0,
                "INDUCT_Y returns 'Y'");

    TEST_ASSERT(strcmp(loop_induction_name(INDUCT_A), "A") == 0,
                "INDUCT_A returns 'A'");

    TEST_ASSERT(strcmp(loop_induction_name(INDUCT_NONE), "none") == 0,
                "INDUCT_NONE returns 'none'");
}

static void test_detect_counted(void) {
    printf("Testing loop_detect_counted()...\n");

    loop_induction_t induction;

    /* DEX; BNE pattern (countdown loop) */
    TEST_ASSERT(loop_detect_counted(0xD0, 0xCA, 0, &induction) &&
                induction.type == INDUCT_X &&
                induction.step == -1,
                "DEX; BNE detected as counted loop");

    /* DEY; BNE pattern */
    TEST_ASSERT(loop_detect_counted(0xD0, 0x88, 0, &induction) &&
                induction.type == INDUCT_Y &&
                induction.step == -1,
                "DEY; BNE detected as counted loop");

    /* DEC A; BNE pattern */
    TEST_ASSERT(loop_detect_counted(0xD0, 0x3A, 0, &induction) &&
                induction.type == INDUCT_A &&
                induction.step == -1,
                "DEC A; BNE detected as counted loop");

    /* INX; BNE pattern */
    TEST_ASSERT(loop_detect_counted(0xD0, 0xE8, 0, &induction) &&
                induction.type == INDUCT_X &&
                induction.step == 1,
                "INX; BNE detected as counted loop");

    /* CPX #10; BNE pattern */
    TEST_ASSERT(loop_detect_counted(0xD0, 0xE0, 10, &induction) &&
                induction.type == INDUCT_X &&
                induction.final_value == 10,
                "CPX #10; BNE detected as counted loop");

    /* Non-loop pattern (JMP) */
    TEST_ASSERT(!loop_detect_counted(0x4C, 0xCA, 0, &induction),
                "JMP not detected as counted loop");

    /* NULL safety */
    TEST_ASSERT(!loop_detect_counted(0xD0, 0xCA, 0, NULL),
                "NULL safety check");
}

/*===========================================================================
 * Loop Lookup Tests
 *===========================================================================*/

static void test_loop_find_by_head(void) {
    printf("Testing loop_find_by_head()...\n");

    /* Create a mock context with loops */
    disasm_context_t ctx;
    memset(&ctx, 0, sizeof(ctx));

    loop_info_t loops[3];
    memset(loops, 0, sizeof(loops));
    loops[0].header_addr = 0x1000;
    loops[0].tail_addr = 0x1020;
    loops[1].header_addr = 0x2000;
    loops[1].tail_addr = 0x2050;
    loops[2].header_addr = 0x3000;
    loops[2].tail_addr = 0x3010;

    ctx.loops = loops;
    ctx.loop_count = 3;

    /* Find existing loop */
    loop_info_t *found = loop_find_by_head(&ctx, 0x2000);
    TEST_ASSERT(found != NULL && found->header_addr == 0x2000,
                "Found loop at $2000");

    /* Find non-existent loop */
    TEST_ASSERT(loop_find_by_head(&ctx, 0x4000) == NULL,
                "NULL for non-existent loop");

    /* NULL context */
    TEST_ASSERT(loop_find_by_head(NULL, 0x1000) == NULL,
                "NULL for NULL context");
}

static void test_loop_find_containing(void) {
    printf("Testing loop_find_containing()...\n");

    disasm_context_t ctx;
    memset(&ctx, 0, sizeof(ctx));

    /* Nested loops: outer 0x1000-0x1100, inner 0x1020-0x1080 */
    loop_info_t loops[2];
    memset(loops, 0, sizeof(loops));
    loops[0].header_addr = 0x1000;
    loops[0].tail_addr = 0x1100;
    loops[1].header_addr = 0x1020;
    loops[1].tail_addr = 0x1080;

    ctx.loops = loops;
    ctx.loop_count = 2;

    /* Address in inner loop - should find inner */
    loop_info_t *found = loop_find_containing(&ctx, 0x1050);
    TEST_ASSERT(found != NULL && found->header_addr == 0x1020,
                "Found innermost loop for $1050");

    /* Address in outer but not inner */
    found = loop_find_containing(&ctx, 0x1090);
    TEST_ASSERT(found != NULL && found->header_addr == 0x1000,
                "Found outer loop for $1090");

    /* Address outside all loops */
    TEST_ASSERT(loop_find_containing(&ctx, 0x2000) == NULL,
                "NULL for address outside loops");
}

static void test_loop_mark_inner(void) {
    printf("Testing loop_mark_inner()...\n");

    disasm_context_t ctx;
    memset(&ctx, 0, sizeof(ctx));

    /* Three loops: outer contains middle, middle contains inner */
    loop_info_t loops[3];
    memset(loops, 0, sizeof(loops));
    loops[0].header_addr = 0x1000;  /* outer */
    loops[0].tail_addr = 0x1100;
    loops[1].header_addr = 0x1020;  /* middle */
    loops[1].tail_addr = 0x1080;
    loops[2].header_addr = 0x1030;  /* inner */
    loops[2].tail_addr = 0x1050;

    ctx.loops = loops;
    ctx.loop_count = 3;

    loop_mark_inner(&ctx);

    /* Only innermost should be marked as inner */
    TEST_ASSERT(!loops[0].is_inner, "Outer loop is not inner");
    TEST_ASSERT(!loops[1].is_inner, "Middle loop is not inner");
    TEST_ASSERT(loops[2].is_inner, "Innermost loop is inner");

    /* Parent relationships */
    TEST_ASSERT(loops[0].parent_head == 0, "Outer has no parent");
    TEST_ASSERT(loops[1].parent_head == 0x1000, "Middle parent is outer");
    TEST_ASSERT(loops[2].parent_head == 0x1020, "Inner parent is middle");
}

static void test_loop_format_label(void) {
    printf("Testing loop_format_label()...\n");

    char buf[64];
    loop_info_t loop;
    memset(&loop, 0, sizeof(loop));

    /* For loop */
    loop.type = LOOP_FOR;
    loop.header_addr = 0x1234;
    loop.is_inner = false;
    loop.nesting_level = 0;
    TEST_ASSERT(loop_format_label(&loop, buf, sizeof(buf)) != NULL &&
                strstr(buf, "for") != NULL && strstr(buf, "001234") != NULL,
                "For loop label format");

    /* Counted loop, inner */
    loop.type = LOOP_COUNTED;
    loop.header_addr = 0x5678;
    loop.is_inner = true;
    TEST_ASSERT(loop_format_label(&loop, buf, sizeof(buf)) != NULL &&
                strstr(buf, "count") != NULL && strstr(buf, "inner") != NULL,
                "Counted inner loop label format");

    /* While loop, nested */
    loop.type = LOOP_WHILE;
    loop.header_addr = 0xABCD;
    loop.is_inner = false;
    loop.nesting_level = 2;
    TEST_ASSERT(loop_format_label(&loop, buf, sizeof(buf)) != NULL &&
                strstr(buf, "while") != NULL && strstr(buf, "n2") != NULL,
                "While nested loop label format");

    /* NULL safety */
    TEST_ASSERT(loop_format_label(NULL, buf, sizeof(buf)) == NULL,
                "NULL loop returns NULL");
    TEST_ASSERT(loop_format_label(&loop, NULL, sizeof(buf)) == NULL,
                "NULL buffer returns NULL");
}

/*===========================================================================
 * Main
 *===========================================================================*/

int main(void) {
    printf("=== Loop Extended Tests (Phase 4) ===\n\n");

    /* Induction variable tests */
    test_induction_modifier();
    test_induction_test();
    test_induction_name();
    test_detect_counted();

    /* Loop lookup tests */
    test_loop_find_by_head();
    test_loop_find_containing();
    test_loop_mark_inner();
    test_loop_format_label();

    printf("\n=== Results ===\n");
    printf("Passed: %d\n", tests_passed);
    printf("Failed: %d\n", tests_failed);

    return tests_failed > 0 ? 1 : 0;
}
