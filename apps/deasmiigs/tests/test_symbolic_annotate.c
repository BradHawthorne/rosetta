/**
 * @file test_symbolic_annotate.c
 * @brief Unit tests for Symbolic Annotation Engine
 *
 * Part of Rosetta v2 Phase 3: Annotation Engine & User Symbols
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "symbolic_annotate.h"
#include "hw/io_patterns.h"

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
 * Access Type Tests
 *===========================================================================*/

static int test_access_type_read(void) {
    /* LDA absolute */
    ASSERT(annot_get_access_type(0xAD) == INST_ACCESS_READ);
    /* LDX absolute */
    ASSERT(annot_get_access_type(0xAE) == INST_ACCESS_READ);
    /* LDY absolute */
    ASSERT(annot_get_access_type(0xAC) == INST_ACCESS_READ);
    /* CMP immediate */
    ASSERT(annot_get_access_type(0xC9) == INST_ACCESS_READ);
    /* AND absolute */
    ASSERT(annot_get_access_type(0x2D) == INST_ACCESS_READ);
    /* ORA absolute */
    ASSERT(annot_get_access_type(0x0D) == INST_ACCESS_READ);
    /* BIT absolute */
    ASSERT(annot_get_access_type(0x2C) == INST_ACCESS_READ);
    return 1;
}

static int test_access_type_write(void) {
    /* STA absolute */
    ASSERT(annot_get_access_type(0x8D) == INST_ACCESS_WRITE);
    /* STX absolute */
    ASSERT(annot_get_access_type(0x8E) == INST_ACCESS_WRITE);
    /* STY absolute */
    ASSERT(annot_get_access_type(0x8C) == INST_ACCESS_WRITE);
    /* STZ absolute */
    ASSERT(annot_get_access_type(0x9C) == INST_ACCESS_WRITE);
    return 1;
}

static int test_access_type_rmw(void) {
    /* INC absolute */
    ASSERT(annot_get_access_type(0xEE) == INST_ACCESS_RMW);
    /* DEC absolute */
    ASSERT(annot_get_access_type(0xCE) == INST_ACCESS_RMW);
    /* ASL absolute */
    ASSERT(annot_get_access_type(0x0E) == INST_ACCESS_RMW);
    /* LSR absolute */
    ASSERT(annot_get_access_type(0x4E) == INST_ACCESS_RMW);
    /* ROL absolute */
    ASSERT(annot_get_access_type(0x2E) == INST_ACCESS_RMW);
    /* ROR absolute */
    ASSERT(annot_get_access_type(0x6E) == INST_ACCESS_RMW);
    /* TRB absolute */
    ASSERT(annot_get_access_type(0x1C) == INST_ACCESS_RMW);
    /* TSB absolute */
    ASSERT(annot_get_access_type(0x0C) == INST_ACCESS_RMW);
    return 1;
}

static int test_access_type_execute(void) {
    /* JMP absolute */
    ASSERT(annot_get_access_type(0x4C) == INST_ACCESS_EXECUTE);
    /* JMP long */
    ASSERT(annot_get_access_type(0x5C) == INST_ACCESS_EXECUTE);
    /* JSR absolute */
    ASSERT(annot_get_access_type(0x20) == INST_ACCESS_EXECUTE);
    /* JSL long */
    ASSERT(annot_get_access_type(0x22) == INST_ACCESS_EXECUTE);
    return 1;
}

static int test_access_type_none(void) {
    /* NOP */
    ASSERT(annot_get_access_type(0xEA) == INST_ACCESS_NONE);
    /* CLC */
    ASSERT(annot_get_access_type(0x18) == INST_ACCESS_NONE);
    /* SEC */
    ASSERT(annot_get_access_type(0x38) == INST_ACCESS_NONE);
    /* TAX */
    ASSERT(annot_get_access_type(0xAA) == INST_ACCESS_NONE);
    return 1;
}

static int test_access_type_str(void) {
    ASSERT_STR("none", annot_access_type_str(INST_ACCESS_NONE));
    ASSERT_STR("read", annot_access_type_str(INST_ACCESS_READ));
    ASSERT_STR("write", annot_access_type_str(INST_ACCESS_WRITE));
    ASSERT_STR("rmw", annot_access_type_str(INST_ACCESS_RMW));
    ASSERT_STR("execute", annot_access_type_str(INST_ACCESS_EXECUTE));
    return 1;
}

/*===========================================================================
 * I/O Access Detection Tests
 *===========================================================================*/

static int test_is_io_access(void) {
    /* LDA from I/O range */
    ASSERT(annot_is_io_access(0xAD, 0xC000) == true);
    ASSERT(annot_is_io_access(0xAD, 0xC030) == true);
    ASSERT(annot_is_io_access(0xAD, 0xC0FF) == true);

    /* STA to I/O range */
    ASSERT(annot_is_io_access(0x8D, 0xC010) == true);

    /* Outside I/O range */
    ASSERT(annot_is_io_access(0xAD, 0x1000) == false);
    ASSERT(annot_is_io_access(0xAD, 0xD000) == false);

    /* Sprint 2.4: Extended I/O ranges now recognized */
    ASSERT(annot_is_io_access(0xAD, 0xC100) == true);   /* Slot 1 ROM */
    ASSERT(annot_is_io_access(0xAD, 0xC7FF) == true);   /* Slot 7 ROM end */
    ASSERT(annot_is_io_access(0xAD, 0xC800) == true);   /* Slot expansion ROM */
    ASSERT(annot_is_io_access(0xAD, 0xCFFF) == true);   /* Slot expansion ROM end */

    /* Non-memory opcode */
    ASSERT(annot_is_io_access(0xEA, 0xC000) == false);  /* NOP */

    return 1;
}

/*===========================================================================
 * I/O Annotation Tests
 *===========================================================================*/

static int test_generate_io_keyboard(void) {
    io_patterns_init();
    annot_init();

    inst_context_t ctx = {
        .pc = 0x1000,
        .opcode = 0xAD,  /* LDA absolute */
        .effective_addr = 0xC000,
        .access = INST_ACCESS_READ,
        .data_known = false
    };

    annot_result_t result;
    annot_config_t config = ANNOT_CONFIG_DEFAULT;

    ASSERT(annot_generate_io(&ctx, &config, &result) == true);
    ASSERT(result.is_io == true);
    ASSERT(result.subsystem == IIGS_SUBSYS_KEYBOARD);
    ASSERT(result.confidence >= ANNOT_CONF_HIGH);

    return 1;
}

static int test_generate_io_speaker(void) {
    io_patterns_init();
    annot_init();

    inst_context_t ctx = {
        .pc = 0x1000,
        .opcode = 0x8D,  /* STA absolute */
        .effective_addr = 0xC030,
        .access = INST_ACCESS_WRITE,
        .data_known = false
    };

    annot_result_t result;
    annot_config_t config = ANNOT_CONFIG_DEFAULT;

    ASSERT(annot_generate_io(&ctx, &config, &result) == true);
    ASSERT(result.is_io == true);
    ASSERT(result.subsystem == IIGS_SUBSYS_SPEAKER);

    return 1;
}

static int test_generate_io_unknown(void) {
    io_patterns_init();
    annot_init();

    inst_context_t ctx = {
        .pc = 0x1000,
        .opcode = 0xAD,
        .effective_addr = 0xC0FE,  /* Less common register */
        .access = INST_ACCESS_READ,
        .data_known = false
    };

    annot_result_t result;
    annot_config_t config = ANNOT_CONFIG_DEFAULT;

    /* Should still generate annotation even for unknown I/O */
    bool generated = annot_generate_io(&ctx, &config, &result);
    ASSERT(generated == true);
    ASSERT(result.is_io == true);

    return 1;
}

static int test_generate_io_non_io(void) {
    annot_init();

    inst_context_t ctx = {
        .pc = 0x1000,
        .opcode = 0xAD,
        .effective_addr = 0x2000,  /* Not I/O range */
        .access = INST_ACCESS_READ,
        .data_known = false
    };

    annot_result_t result;
    annot_config_t config = ANNOT_CONFIG_DEFAULT;

    ASSERT(annot_generate_io(&ctx, &config, &result) == false);

    return 1;
}

/*===========================================================================
 * Call Annotation Tests
 *===========================================================================*/

static int test_generate_call_toolbox(void) {
    annot_init();

    inst_context_t ctx = {
        .pc = 0x1000,
        .opcode = 0x22,  /* JSL */
        .effective_addr = 0xE10000,
        .access = INST_ACCESS_EXECUTE,
        .data_known = false
    };

    annot_result_t result;
    annot_config_t config = ANNOT_CONFIG_DEFAULT;

    ASSERT(annot_generate_call(&ctx, &config, &result) == true);
    ASSERT_STR("_ToolDispatch", result.symbol);
    ASSERT(result.subsystem == IIGS_SUBSYS_ROM);
    ASSERT(result.confidence == ANNOT_CONF_CERTAIN);

    return 1;
}

static int test_generate_call_gsos(void) {
    annot_init();

    inst_context_t ctx = {
        .pc = 0x1000,
        .opcode = 0x22,  /* JSL */
        .effective_addr = 0xE100A8,
        .access = INST_ACCESS_EXECUTE,
        .data_known = false
    };

    annot_result_t result;
    annot_config_t config = ANNOT_CONFIG_DEFAULT;

    ASSERT(annot_generate_call(&ctx, &config, &result) == true);
    ASSERT_STR("_GSOSDispatch", result.symbol);

    return 1;
}

static int test_generate_call_prodos(void) {
    annot_init();

    inst_context_t ctx = {
        .pc = 0x1000,
        .opcode = 0x20,  /* JSR */
        .effective_addr = 0xBF00,
        .access = INST_ACCESS_EXECUTE,
        .data_known = false
    };

    annot_result_t result;
    annot_config_t config = ANNOT_CONFIG_DEFAULT;

    ASSERT(annot_generate_call(&ctx, &config, &result) == true);
    ASSERT_STR("_MLIEntry", result.symbol);

    return 1;
}

/*===========================================================================
 * Formatting Tests
 *===========================================================================*/

static int test_format_minimal(void) {
    annot_init();
    io_patterns_init();

    inst_context_t ctx = {
        .pc = 0x1000,
        .opcode = 0xAD,
        .effective_addr = 0xC030,
        .access = INST_ACCESS_READ
    };

    annot_result_t result;
    annot_config_t config = {
        .verbosity = ANNOT_MINIMAL,
        .format = ANNOT_FMT_ASM,
        .show_subsystem = false,
        .show_side_effects = false,
        .show_confidence = false
    };

    ASSERT(annot_generate_io(&ctx, &config, &result) == true);

    char buf[256];
    int len = annot_format(&result, &ctx, &config, buf, sizeof(buf));
    ASSERT(len > 0);
    ASSERT(strstr(buf, "; ") != NULL);  /* ASM comment prefix */
    ASSERT(strstr(buf, result.symbol) != NULL);

    return 1;
}

static int test_format_normal(void) {
    annot_init();
    io_patterns_init();

    inst_context_t ctx = {
        .pc = 0x1000,
        .opcode = 0xAD,
        .effective_addr = 0xC030,
        .access = INST_ACCESS_READ
    };

    annot_result_t result;
    annot_config_t config = ANNOT_CONFIG_DEFAULT;

    ASSERT(annot_generate_io(&ctx, &config, &result) == true);

    char buf[256];
    int len = annot_format(&result, &ctx, &config, buf, sizeof(buf));
    ASSERT(len > 0);
    /* Should include description */
    ASSERT(strlen(buf) > strlen(result.symbol) + 3);

    return 1;
}

static int test_format_verbose(void) {
    annot_init();
    io_patterns_init();

    inst_context_t ctx = {
        .pc = 0x1000,
        .opcode = 0x8D,  /* STA */
        .effective_addr = 0xC030,
        .access = INST_ACCESS_WRITE
    };

    annot_result_t result;
    annot_config_t config = {
        .verbosity = ANNOT_VERBOSE,
        .format = ANNOT_FMT_ASM,
        .show_subsystem = true,
        .show_side_effects = true,
        .show_confidence = false
    };

    ASSERT(annot_generate_io(&ctx, &config, &result) == true);

    char buf[256];
    int len = annot_format(&result, &ctx, &config, buf, sizeof(buf));
    ASSERT(len > 0);
    /* Should include subsystem prefix */
    ASSERT(strstr(buf, "[") != NULL);

    return 1;
}

static int test_format_c_style(void) {
    annot_init();
    io_patterns_init();

    inst_context_t ctx = {
        .pc = 0x1000,
        .opcode = 0xAD,
        .effective_addr = 0xC030,
        .access = INST_ACCESS_READ
    };

    annot_result_t result;
    annot_config_t config = {
        .verbosity = ANNOT_NORMAL,
        .format = ANNOT_FMT_C,
        .show_subsystem = false,
        .show_side_effects = false,
        .show_confidence = false
    };

    ASSERT(annot_generate_io(&ctx, &config, &result) == true);

    char buf[256];
    int len = annot_format(&result, &ctx, &config, buf, sizeof(buf));
    ASSERT(len > 0);
    ASSERT(strstr(buf, "/*") != NULL);
    ASSERT(strstr(buf, "*/") != NULL);

    return 1;
}

static int test_format_cpp_style(void) {
    annot_init();
    io_patterns_init();

    inst_context_t ctx = {
        .pc = 0x1000,
        .opcode = 0xAD,
        .effective_addr = 0xC030,
        .access = INST_ACCESS_READ
    };

    annot_result_t result;
    annot_config_t config = {
        .verbosity = ANNOT_NORMAL,
        .format = ANNOT_FMT_CPP,
        .show_subsystem = false,
        .show_side_effects = false,
        .show_confidence = false
    };

    ASSERT(annot_generate_io(&ctx, &config, &result) == true);

    char buf[256];
    int len = annot_format(&result, &ctx, &config, buf, sizeof(buf));
    ASSERT(len > 0);
    ASSERT(strstr(buf, "// ") != NULL);

    return 1;
}

/*===========================================================================
 * Convenience Function Tests
 *===========================================================================*/

static int test_mnemonic_io(void) {
    annot_init();
    io_patterns_init();

    inst_context_t ctx = {
        .pc = 0x1000,
        .opcode = 0xAD,
        .effective_addr = 0xC030,
        .access = INST_ACCESS_READ
    };

    char buf[256];
    int len = annot_mnemonic_io(&ctx, "LDA", buf, sizeof(buf));
    ASSERT(len > 0);
    ASSERT(strstr(buf, "LDA") != NULL);

    return 1;
}

static int test_symbolic_operand(void) {
    io_patterns_init();

    char buf[64];
    int len = annot_symbolic_operand(0xC030, buf, sizeof(buf));
    ASSERT(len > 0);
    /* Should return symbol name, not just hex */

    /* Non-I/O address should return hex */
    len = annot_symbolic_operand(0x2000, buf, sizeof(buf));
    ASSERT(len > 0);
    ASSERT(strstr(buf, "$") != NULL);

    return 1;
}

static int test_io_instruction(void) {
    annot_init();
    io_patterns_init();

    char buf[256];
    int len = annot_io_instruction(0x1000, 0xAD, 0xC030, buf, sizeof(buf));
    ASSERT(len > 0);
    ASSERT(strstr(buf, ";") != NULL);

    return 1;
}

/*===========================================================================
 * Side Effects Tests
 *===========================================================================*/

static int test_has_side_effects_speaker(void) {
    io_patterns_init();

    ASSERT(annot_has_side_effects(0xC030, false) == true);  /* Speaker read */
    ASSERT(annot_has_side_effects(0xC030, true) == true);   /* Speaker write */

    return 1;
}

static int test_has_side_effects_keyboard(void) {
    io_patterns_init();

    ASSERT(annot_has_side_effects(0xC010, true) == true);  /* Keyboard strobe */

    return 1;
}

static int test_get_side_effects(void) {
    io_patterns_init();

    char buf[128];
    int len = annot_get_side_effects(0xC030, false, buf, sizeof(buf));
    ASSERT(len > 0);
    /* Speaker should have side effects description */

    return 1;
}

/*===========================================================================
 * Subsystem Information Tests
 *===========================================================================*/

static int test_subsystem_description(void) {
    const char *desc = annot_subsystem_description(IIGS_SUBSYS_KEYBOARD);
    ASSERT(desc != NULL);
    ASSERT(strlen(desc) > 0);

    desc = annot_subsystem_description(IIGS_SUBSYS_SPEAKER);
    ASSERT(desc != NULL);

    return 1;
}

static int test_subsystem_short_name(void) {
    const char *name = annot_subsystem_short_name(IIGS_SUBSYS_KEYBOARD);
    ASSERT(name != NULL);
    ASSERT_STR("KBD", name);

    name = annot_subsystem_short_name(IIGS_SUBSYS_SPEAKER);
    ASSERT_STR("SPKR", name);

    return 1;
}

/*===========================================================================
 * Confidence Tests
 *===========================================================================*/

static int test_confidence_str(void) {
    ASSERT_STR("unknown", annot_confidence_str(ANNOT_CONF_NONE));
    ASSERT_STR("low", annot_confidence_str(ANNOT_CONF_LOW));
    ASSERT_STR("medium", annot_confidence_str(ANNOT_CONF_MEDIUM));
    ASSERT_STR("high", annot_confidence_str(ANNOT_CONF_HIGH));
    ASSERT_STR("certain", annot_confidence_str(ANNOT_CONF_CERTAIN));

    return 1;
}

/*===========================================================================
 * Edge Case Tests
 *===========================================================================*/

static int test_null_inputs(void) {
    annot_result_t result;
    annot_config_t config = ANNOT_CONFIG_DEFAULT;

    ASSERT(annot_generate_io(NULL, &config, &result) == false);
    ASSERT(annot_generate_io(NULL, NULL, &result) == false);

    ASSERT(annot_format(NULL, NULL, NULL, NULL, 0) == 0);

    char buf[64];
    ASSERT(annot_mnemonic_io(NULL, "LDA", buf, sizeof(buf)) == 0);
    ASSERT(annot_symbolic_operand(0xC000, NULL, 0) == 0);

    return 1;
}

/*===========================================================================
 * Main Test Runner
 *===========================================================================*/

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;

    printf("=== Symbolic Annotation Unit Tests ===\n\n");

    printf("Access type tests:\n");
    TEST(access_type_read);
    TEST(access_type_write);
    TEST(access_type_rmw);
    TEST(access_type_execute);
    TEST(access_type_none);
    TEST(access_type_str);

    printf("\nI/O access detection tests:\n");
    TEST(is_io_access);

    printf("\nI/O annotation tests:\n");
    TEST(generate_io_keyboard);
    TEST(generate_io_speaker);
    TEST(generate_io_unknown);
    TEST(generate_io_non_io);

    printf("\nCall annotation tests:\n");
    TEST(generate_call_toolbox);
    TEST(generate_call_gsos);
    TEST(generate_call_prodos);

    printf("\nFormatting tests:\n");
    TEST(format_minimal);
    TEST(format_normal);
    TEST(format_verbose);
    TEST(format_c_style);
    TEST(format_cpp_style);

    printf("\nConvenience function tests:\n");
    TEST(mnemonic_io);
    TEST(symbolic_operand);
    TEST(io_instruction);

    printf("\nSide effects tests:\n");
    TEST(has_side_effects_speaker);
    TEST(has_side_effects_keyboard);
    TEST(get_side_effects);

    printf("\nSubsystem information tests:\n");
    TEST(subsystem_description);
    TEST(subsystem_short_name);

    printf("\nConfidence tests:\n");
    TEST(confidence_str);

    printf("\nEdge case tests:\n");
    TEST(null_inputs);

    /* Cleanup */
    annot_shutdown();
    io_patterns_shutdown();

    printf("\n=== Test Summary ===\n");
    printf("Tests run:    %d\n", tests_run);
    printf("Tests passed: %d\n", tests_passed);
    printf("Tests failed: %d\n", tests_failed);

    return tests_failed > 0 ? 1 : 0;
}
