/**
 * @file test_symbol_lookup.c
 * @brief Unit tests for Unified Symbol Lookup
 *
 * Part of Rosetta v2 Phase 2: State Tracking & Symbol Lookup
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "symbol_lookup.h"

/*===========================================================================
 * Test Counters
 *===========================================================================*/

static int tests_run = 0;
static int tests_passed = 0;
static int tests_failed = 0;

#define TEST(name) \
    do { \
        printf("  Testing %s... ", #name); \
        tests_run++; \
        if (test_##name()) { \
            printf("PASSED\n"); \
            tests_passed++; \
        } else { \
            printf("FAILED\n"); \
            tests_failed++; \
        } \
    } while(0)

#define ASSERT(cond) \
    do { \
        if (!(cond)) { \
            printf("ASSERT FAILED: %s at line %d\n", #cond, __LINE__); \
            return 0; \
        } \
    } while(0)

#define ASSERT_STR(expected, actual) \
    do { \
        if (strcmp((expected), (actual)) != 0) { \
            printf("ASSERT_STR FAILED: expected '%s', got '%s' at line %d\n", \
                   (expected), (actual), __LINE__); \
            return 0; \
        } \
    } while(0)

/*===========================================================================
 * Initialization Tests
 *===========================================================================*/

static int test_init_shutdown(void) {
    /* Multiple init calls should be safe */
    symbol_lookup_init();
    symbol_lookup_init();

    /* Multiple shutdown calls should be safe */
    symbol_lookup_shutdown();
    symbol_lookup_shutdown();

    /* Re-init should work */
    symbol_lookup_init();
    return 1;
}

/*===========================================================================
 * Toolbox Lookup Tests
 *===========================================================================*/

static int test_toolbox_by_number(void) {
    symbol_lookup_init();

    /* Test Memory Manager NewHandle ($0209) */
    const toolbox_call_t *tb = symbol_lookup_toolbox(0x0209);
    ASSERT(tb != NULL);
    ASSERT_STR("NewHandle", tb->name);
    ASSERT(tb->tool_num == 2);
    ASSERT(tb->func_num == 9);
    ASSERT(tb->returns_value == true);

    /* Ledger DSM-12.  This asserted "TLStartUp" for $0101 -- the OLD, WRONG
     * contract.  The call number is `func << 8 | toolset`, so $0101 is tool set
     * $01 function $01, which on every IIgs tool set is `xxBootInit`.
     * `TLStartUp` is function $02, i.e. $0201.  The hand-written table was
     * missing BootInit and shed one from every entry after it, and this test
     * required that shift -- so it could never have caught it. */
    tb = symbol_lookup_toolbox(0x0101);
    ASSERT(tb != NULL);
    ASSERT_STR("TLBootInit", tb->name);

    /* NOTE the argument order: symbol_lookup_toolbox takes the INTERNAL form
     * `(tool << 8) | func`, not the raw LDX operand (which is `func << 8 |
     * tool`); callers byte-swap before calling -- see output.c:1918.  So
     * TLStartUp, tool $01 function $02, is 0x0102 here and $0201 in a register. */
    tb = symbol_lookup_toolbox(0x0102);
    ASSERT(tb != NULL);
    ASSERT_STR("TLStartUp", tb->name);

    /* Non-existent toolbox call */
    tb = symbol_lookup_toolbox(0xFFFF);
    ASSERT(tb == NULL);

    return 1;
}

static int test_toolbox_by_func(void) {
    symbol_lookup_init();

    /* Test lookup by tool/function numbers */
    const toolbox_call_t *tb = symbol_lookup_toolbox_func(2, 9);
    ASSERT(tb != NULL);
    ASSERT_STR("NewHandle", tb->name);

    /* Test DisposeHandle */
    tb = symbol_lookup_toolbox_func(2, 0x10);
    ASSERT(tb != NULL);
    ASSERT_STR("DisposeHandle", tb->name);

    return 1;
}

static int test_toolbox_by_name(void) {
    symbol_lookup_init();

    /* Case-insensitive lookup */
    uint16_t call = symbol_lookup_toolbox_by_name("NewHandle");
    ASSERT(call == 0x0209);

    call = symbol_lookup_toolbox_by_name("NEWHANDLE");
    ASSERT(call == 0x0209);

    call = symbol_lookup_toolbox_by_name("newhandle");
    ASSERT(call == 0x0209);

    /* Non-existent */
    call = symbol_lookup_toolbox_by_name("NotARealCall");
    ASSERT(call == 0);

    return 1;
}

static int test_toolbox_name(void) {
    symbol_lookup_init();

    const char *name = symbol_toolbox_name(0x0209);
    ASSERT(name != NULL);
    ASSERT_STR("NewHandle", name);

    name = symbol_toolbox_name(0xFFFF);
    ASSERT(name == NULL);

    return 1;
}

static int test_tool_name(void) {
    symbol_lookup_init();

    /* DSM-12: tool names now come from data/toolsets.tsv, which is the file the
     * interface generators already share, so there is one spelling instead of
     * two.  Set $01 is "Tool Locator / Message Center" there. */
    const char *name = symbol_tool_name(1);
    ASSERT(name != NULL);
    ASSERT_STR("Tool Locator / Message Center", name);

    name = symbol_tool_name(2);
    ASSERT(name != NULL);
    ASSERT_STR("Memory Manager", name);

    name = symbol_tool_name(4);
    ASSERT(name != NULL);
    ASSERT_STR("QuickDraw II", name);

    return 1;
}

static int test_toolbox_format(void) {
    symbol_lookup_init();
    char buf[256];

    /* Basic format */
    int len = symbol_format_toolbox(0x0209, buf, sizeof(buf), false);
    ASSERT(len > 0);
    ASSERT_STR("NewHandle", buf);

    /* Verbose format */
    len = symbol_format_toolbox(0x0209, buf, sizeof(buf), true);
    ASSERT(len > 0);
    ASSERT(strstr(buf, "NewHandle") != NULL);
    ASSERT(strstr(buf, "Memory Manager") != NULL);

    /* Unknown call */
    len = symbol_format_toolbox(0xFFFF, buf, sizeof(buf), false);
    ASSERT(len > 0);
    ASSERT(strstr(buf, "_Tool_FFFF") != NULL);

    return 1;
}

/*===========================================================================
 * GS/OS Lookup Tests
 *===========================================================================*/

static int test_gsos_by_number(void) {
    symbol_lookup_init();

    /* DSM-12: the table carries the canonical class-1 spellings from
     * data/sigdb.tsv -- `OpenGS` -- where it used to carry the ProDOS-16 style
     * `Open`.  `symbol_lookup_gsos_by_name` accepts BOTH, so a caller holding
     * either spelling still resolves; only the stored name changed. */
    const gsos_call_t *gs = symbol_lookup_gsos(0x2010);
    ASSERT(gs != NULL);
    ASSERT_STR("OpenGS", gs->name);
    ASSERT(gs->call_num == 0x2010);

    /* Test Create ($2001) */
    gs = symbol_lookup_gsos(0x2001);
    ASSERT(gs != NULL);
    ASSERT_STR("CreateGS", gs->name);   /* DSM-12 */

    /* Non-existent */
    gs = symbol_lookup_gsos(0x9999);
    ASSERT(gs == NULL);

    return 1;
}

static int test_gsos_by_name(void) {
    symbol_lookup_init();

    /* Case-insensitive lookup */
    uint16_t call = symbol_lookup_gsos_by_name("Open");
    ASSERT(call == 0x2010);

    call = symbol_lookup_gsos_by_name("OPEN");
    ASSERT(call == 0x2010);

    call = symbol_lookup_gsos_by_name("NotARealCall");
    ASSERT(call == 0);

    return 1;
}

static int test_gsos_name(void) {
    symbol_lookup_init();

    const char *name = symbol_gsos_name(0x2010);   /* DSM-12: canonical spelling */
    ASSERT(name != NULL);
    ASSERT_STR("OpenGS", name);

    name = symbol_gsos_name(0x9999);
    ASSERT(name == NULL);

    return 1;
}

static int test_gsos_format(void) {
    symbol_lookup_init();
    char buf[256];

    /* Basic format */
    int len = symbol_format_gsos(0x2010, buf, sizeof(buf), false);
    ASSERT(len > 0);
    ASSERT_STR("OpenGS", buf);   /* DSM-12 */

    /* Verbose format */
    len = symbol_format_gsos(0x2010, buf, sizeof(buf), true);
    ASSERT(len > 0);
    ASSERT(strstr(buf, "Open") != NULL);

    /* Unknown call */
    len = symbol_format_gsos(0x9999, buf, sizeof(buf), false);
    ASSERT(len > 0);
    ASSERT(strstr(buf, "_GS_9999") != NULL);

    return 1;
}

/*===========================================================================
 * ProDOS Lookup Tests
 *===========================================================================*/

static int test_prodos_by_number(void) {
    symbol_lookup_init();

    /* Test OPEN ($C8) */
    const prodos_call_t *pd = symbol_lookup_prodos(0xC8);
    ASSERT(pd != NULL);
    ASSERT_STR("OPEN", pd->name);
    ASSERT(pd->call_num == 0xC8);

    /* Test CREATE ($C0) */
    pd = symbol_lookup_prodos(0xC0);
    ASSERT(pd != NULL);
    ASSERT_STR("CREATE", pd->name);

    /* Non-existent */
    pd = symbol_lookup_prodos(0x00);
    ASSERT(pd == NULL);

    return 1;
}

static int test_prodos_by_name(void) {
    symbol_lookup_init();

    /* Case-insensitive lookup */
    uint8_t call = symbol_lookup_prodos_by_name("OPEN");
    ASSERT(call == 0xC8);

    call = symbol_lookup_prodos_by_name("open");
    ASSERT(call == 0xC8);

    call = symbol_lookup_prodos_by_name("NotARealCall");
    ASSERT(call == 0);

    return 1;
}

static int test_prodos_name(void) {
    symbol_lookup_init();

    const char *name = symbol_prodos_name(0xC8);
    ASSERT(name != NULL);
    ASSERT_STR("OPEN", name);

    name = symbol_prodos_name(0x00);
    ASSERT(name == NULL);

    return 1;
}

/*===========================================================================
 * Hardware Lookup Tests
 *===========================================================================*/

static int test_hardware_by_addr(void) {
    symbol_lookup_init();

    /* Test keyboard data register */
    const symbol_info_t *hw = symbol_lookup_hardware(0xC000);
    ASSERT(hw != NULL);
    ASSERT(hw->type == SYM_LOOKUP_HARDWARE);
    ASSERT(hw->value == 0xC000);

    return 1;
}

static int test_hardware_name(void) {
    symbol_lookup_init();

    const char *name = symbol_hardware_name(0xC000);
    ASSERT(name != NULL);

    return 1;
}

/*===========================================================================
 * ROM Lookup Tests
 *===========================================================================*/

static int test_rom_lookup(void) {
    symbol_lookup_init();

    /* Test Tool Dispatch */
    const symbol_info_t *rom = symbol_lookup_rom(0xE10000);
    ASSERT(rom != NULL);
    ASSERT(rom->type == SYM_LOOKUP_ROM);
    ASSERT_STR("_ToolDispatch", rom->name);

    /* Test GS/OS Dispatch */
    rom = symbol_lookup_rom(0xE100A8);
    ASSERT(rom != NULL);
    ASSERT_STR("_GSOSDispatch", rom->name);

    /* Test MLI Entry */
    rom = symbol_lookup_rom(0x00BF00);
    ASSERT(rom != NULL);
    ASSERT_STR("_MLIEntry", rom->name);

    /* Non-existent */
    rom = symbol_lookup_rom(0x123456);
    ASSERT(rom == NULL);

    return 1;
}

/*===========================================================================
 * Unified Lookup Tests
 *===========================================================================*/

static int test_unified_lookup_hardware(void) {
    symbol_lookup_init();

    /* Hardware address should be found */
    const symbol_info_t *sym = symbol_lookup(0xC000, 0);
    ASSERT(sym != NULL);
    ASSERT(sym->type == SYM_LOOKUP_HARDWARE);

    return 1;
}

static int test_unified_lookup_toolbox(void) {
    symbol_lookup_init();

    /* Toolbox call number */
    const symbol_info_t *sym = symbol_lookup(0x0209, 0);
    ASSERT(sym != NULL);
    ASSERT(sym->type == SYM_LOOKUP_TOOLBOX);
    ASSERT_STR("NewHandle", sym->name);

    return 1;
}

static int test_unified_lookup_gsos(void) {
    symbol_lookup_init();

    /* GS/OS call number */
    const symbol_info_t *sym = symbol_lookup(0x2010, 0);
    ASSERT(sym != NULL);
    ASSERT(sym->type == SYM_LOOKUP_GSOS);
    ASSERT_STR("OpenGS", sym->name);   /* DSM-12 */

    return 1;
}

static int test_lookup_by_name(void) {
    symbol_lookup_init();
    sym_lookup_type_t type;

    /* Toolbox */
    uint32_t value = symbol_lookup_by_name("NewHandle", &type);
    ASSERT(value == 0x0209);
    ASSERT(type == SYM_LOOKUP_TOOLBOX);

    /* GS/OS */
    value = symbol_lookup_by_name("Open", &type);
    ASSERT(value == 0x2010);
    ASSERT(type == SYM_LOOKUP_GSOS);

    /* ProDOS */
    value = symbol_lookup_by_name("OPEN", &type);
    /* OPEN appears in both GS/OS and ProDOS, GS/OS is searched first */
    ASSERT(value != 0);

    /* Non-existent */
    value = symbol_lookup_by_name("NotARealSymbol", &type);
    ASSERT(value == 0);
    ASSERT(type == SYM_LOOKUP_UNKNOWN);

    return 1;
}

/*===========================================================================
 * Statistics Tests
 *===========================================================================*/

static int test_statistics(void) {
    symbol_lookup_init();
    int toolbox = 0, gsos = 0, prodos = 0, hardware = 0, equates = 0;

    symbol_get_stats(&toolbox, &gsos, &prodos, &hardware, &equates);

    /* Should have some entries in each database */
    ASSERT(toolbox > 0);
    ASSERT(gsos > 0);
    ASSERT(prodos > 0);
    ASSERT(hardware > 0);
    ASSERT(equates > 0);  /* Sprint 4.1: LUMA equates */

    /* Total count should be sum */
    size_t total = symbol_get_total_count();
    ASSERT(total >= (size_t)(toolbox + gsos + prodos + hardware + equates));

    return 1;
}

/*===========================================================================
 * Symbol Type Name Tests
 *===========================================================================*/

static int test_type_names(void) {
    ASSERT_STR("unknown", symbol_type_name(SYM_LOOKUP_UNKNOWN));
    ASSERT_STR("toolbox", symbol_type_name(SYM_LOOKUP_TOOLBOX));
    ASSERT_STR("gsos", symbol_type_name(SYM_LOOKUP_GSOS));
    ASSERT_STR("prodos", symbol_type_name(SYM_LOOKUP_PRODOS));
    ASSERT_STR("hardware", symbol_type_name(SYM_LOOKUP_HARDWARE));
    ASSERT_STR("rom", symbol_type_name(SYM_LOOKUP_ROM));
    ASSERT_STR("user", symbol_type_name(SYM_LOOKUP_USER));
    ASSERT_STR("luma", symbol_type_name(SYM_LOOKUP_LUMA));

    /* Out of range should return "unknown" */
    ASSERT_STR("unknown", symbol_type_name((sym_lookup_type_t)999));

    return 1;
}

/*===========================================================================
 * Iteration Tests
 *===========================================================================*/

static int iteration_count;
static void count_callback(const symbol_info_t *sym, void *context) {
    (void)context;
    if (sym && sym->name) {
        iteration_count++;
    }
}

static int test_foreach_toolbox(void) {
    symbol_lookup_init();
    iteration_count = 0;

    symbol_foreach_toolbox(count_callback, NULL);

    /* Should iterate over all toolbox entries */
    int toolbox = 0;
    symbol_get_stats(&toolbox, NULL, NULL, NULL, NULL);
    ASSERT(iteration_count == toolbox);

    return 1;
}

static int test_foreach_gsos(void) {
    symbol_lookup_init();
    iteration_count = 0;

    symbol_foreach_gsos(count_callback, NULL);

    /* Should iterate over all GS/OS entries */
    int gsos = 0;
    symbol_get_stats(NULL, &gsos, NULL, NULL, NULL);
    ASSERT(iteration_count == gsos);

    return 1;
}

static int test_foreach_type(void) {
    symbol_lookup_init();
    iteration_count = 0;

    symbol_foreach_type(SYM_LOOKUP_PRODOS, count_callback, NULL);

    /* Should iterate over all ProDOS entries */
    int prodos = 0;
    symbol_get_stats(NULL, NULL, &prodos, NULL, NULL);
    ASSERT(iteration_count == prodos);

    return 1;
}

static int test_foreach_rom(void) {
    symbol_lookup_init();
    iteration_count = 0;

    symbol_foreach_type(SYM_LOOKUP_ROM, count_callback, NULL);

    /* Should iterate over ROM entries (at least the few we define) */
    ASSERT(iteration_count > 0);

    return 1;
}

/*===========================================================================
 * Edge Case Tests
 *===========================================================================*/

static int test_null_inputs(void) {
    symbol_lookup_init();

    /* NULL name lookups should return 0 */
    ASSERT(symbol_lookup_toolbox_by_name(NULL) == 0);
    ASSERT(symbol_lookup_gsos_by_name(NULL) == 0);
    ASSERT(symbol_lookup_prodos_by_name(NULL) == 0);
    ASSERT(symbol_lookup_by_name(NULL, NULL) == 0);

    /* NULL buffer for format should return 0 */
    ASSERT(symbol_format_toolbox(0x0209, NULL, 0, false) == 0);
    ASSERT(symbol_format_gsos(0x2010, NULL, 0, false) == 0);

    /* NULL callback should not crash */
    symbol_foreach_toolbox(NULL, NULL);
    symbol_foreach_gsos(NULL, NULL);
    symbol_foreach_type(SYM_LOOKUP_PRODOS, NULL, NULL);

    return 1;
}

static int test_small_buffer(void) {
    symbol_lookup_init();
    char buf[8];

    /* Small buffer should truncate but not crash */
    int len = symbol_format_toolbox(0x0209, buf, sizeof(buf), false);
    ASSERT(len > 0);
    /* NewHandle is 9 chars, so it gets truncated */

    return 1;
}

/*===========================================================================
 * Main Test Runner
 *===========================================================================*/

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;

    printf("=== Symbol Lookup Unit Tests ===\n\n");

    printf("Initialization tests:\n");
    TEST(init_shutdown);

    printf("\nToolbox lookup tests:\n");
    TEST(toolbox_by_number);
    TEST(toolbox_by_func);
    TEST(toolbox_by_name);
    TEST(toolbox_name);
    TEST(tool_name);
    TEST(toolbox_format);

    printf("\nGS/OS lookup tests:\n");
    TEST(gsos_by_number);
    TEST(gsos_by_name);
    TEST(gsos_name);
    TEST(gsos_format);

    printf("\nProDOS lookup tests:\n");
    TEST(prodos_by_number);
    TEST(prodos_by_name);
    TEST(prodos_name);

    printf("\nHardware lookup tests:\n");
    TEST(hardware_by_addr);
    TEST(hardware_name);

    printf("\nROM lookup tests:\n");
    TEST(rom_lookup);

    printf("\nUnified lookup tests:\n");
    TEST(unified_lookup_hardware);
    TEST(unified_lookup_toolbox);
    TEST(unified_lookup_gsos);
    TEST(lookup_by_name);

    printf("\nStatistics tests:\n");
    TEST(statistics);

    printf("\nSymbol type name tests:\n");
    TEST(type_names);

    printf("\nIteration tests:\n");
    TEST(foreach_toolbox);
    TEST(foreach_gsos);
    TEST(foreach_type);
    TEST(foreach_rom);

    printf("\nEdge case tests:\n");
    TEST(null_inputs);
    TEST(small_buffer);

    /* Cleanup */
    symbol_lookup_shutdown();

    printf("\n=== Test Summary ===\n");
    printf("Tests run:    %d\n", tests_run);
    printf("Tests passed: %d\n", tests_passed);
    printf("Tests failed: %d\n", tests_failed);

    return tests_failed > 0 ? 1 : 0;
}
