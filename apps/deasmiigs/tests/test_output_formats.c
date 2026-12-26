/**
 * @file test_output_formats.c
 * @brief Tests for Phase 4 output formatting APIs
 *
 * Tests the new address format, comment style, and block formatting APIs.
 * This is a standalone test that includes the Phase 4 functions directly.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "hw/iigs_hardware.h"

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
 * Phase 4 Types (copied from disasm_internal.h for standalone test)
 *===========================================================================*/

typedef enum {
    ADDR_FMT_24BIT,
    ADDR_FMT_BANK_OFFSET,
    ADDR_FMT_16BIT,
    ADDR_FMT_DECIMAL
} addr_format_t;

typedef enum {
    COMMENT_STYLE_ASM,
    COMMENT_STYLE_C,
    COMMENT_STYLE_CPP,
    COMMENT_STYLE_NONE
} comment_style_t;

typedef enum {
    OPERAND_FMT_HEX,
    OPERAND_FMT_SYMBOLIC,
    OPERAND_FMT_BOTH
} operand_format_t;

typedef enum {
    ANNOT_MINIMAL = 0,
    ANNOT_NORMAL,
    ANNOT_VERBOSE,
    ANNOT_DEBUG
} annot_verbosity_t;

typedef struct {
    addr_format_t addr_format;
    comment_style_t comment_style;
    operand_format_t operand_format;
    annot_verbosity_t verbosity;
    bool show_bytes;
    bool show_labels;
    bool show_annotations;
    bool show_subsystem_headers;
    bool show_block_markers;
} output_config_t;

#define OUTPUT_CONFIG_DEFAULT { \
    ADDR_FMT_BANK_OFFSET, COMMENT_STYLE_ASM, OPERAND_FMT_HEX, \
    ANNOT_NORMAL, true, true, true, false, false \
}

/*===========================================================================
 * Phase 4 Functions Under Test (copied from output.c)
 *===========================================================================*/

static int output_format_address(uint32_t addr, addr_format_t fmt, char *buf, size_t len) {
    if (!buf || len == 0) return 0;

    switch (fmt) {
        case ADDR_FMT_24BIT:
            return snprintf(buf, len, "$%06X", addr & 0xFFFFFF);

        case ADDR_FMT_BANK_OFFSET:
            return snprintf(buf, len, "$%02X/%04X",
                          (addr >> 16) & 0xFF, addr & 0xFFFF);

        case ADDR_FMT_16BIT:
            return snprintf(buf, len, "$%04X", addr & 0xFFFF);

        case ADDR_FMT_DECIMAL:
            return snprintf(buf, len, "%u", addr);

        default:
            return snprintf(buf, len, "$%06X", addr & 0xFFFFFF);
    }
}

static int output_format_comment(const char *text, comment_style_t style, char *buf, size_t len) {
    if (!buf || len == 0) return 0;
    if (!text || !text[0]) {
        buf[0] = '\0';
        return 0;
    }

    switch (style) {
        case COMMENT_STYLE_ASM:
            return snprintf(buf, len, "; %s", text);

        case COMMENT_STYLE_C:
            return snprintf(buf, len, "/* %s */", text);

        case COMMENT_STYLE_CPP:
            return snprintf(buf, len, "// %s", text);

        case COMMENT_STYLE_NONE:
            return snprintf(buf, len, "%s", text);

        default:
            return snprintf(buf, len, "; %s", text);
    }
}

static const char *subsystem_display_name(iigs_subsystem_t subsys) {
    switch (subsys) {
        case IIGS_SUBSYS_UNKNOWN:       return "Unknown Subsystem";
        case IIGS_SUBSYS_KEYBOARD:      return "Keyboard";
        case IIGS_SUBSYS_SPEAKER:       return "Speaker";
        case IIGS_SUBSYS_DOC:           return "Audio (DOC/Ensoniq)";
        case IIGS_SUBSYS_VGC:           return "Video Graphics Controller";
        case IIGS_SUBSYS_SHR:           return "Super Hi-Res Graphics";
        case IIGS_SUBSYS_MEMORY:        return "Memory Banking";
        case IIGS_SUBSYS_IWM:           return "Disk I/O (IWM)";
        case IIGS_SUBSYS_SMARTPORT:     return "SmartPort";
        case IIGS_SUBSYS_ADB:           return "ADB (Apple Desktop Bus)";
        case IIGS_SUBSYS_JOYSTICK:      return "Joystick/Paddle";
        case IIGS_SUBSYS_SERIAL:        return "Serial I/O";
        case IIGS_SUBSYS_CLOCK:         return "Real-Time Clock";
        case IIGS_SUBSYS_INTERRUPT:     return "Interrupts";
        case IIGS_SUBSYS_SHADOW:        return "Shadow Memory";
        case IIGS_SUBSYS_MEGA2:         return "Mega II";
        case IIGS_SUBSYS_SLOT:          return "Slot Peripherals";
        case IIGS_SUBSYS_ROM:           return "ROM Control";
        case IIGS_SUBSYS_VIDEO:         return "Video";
        case IIGS_SUBSYS_LANGUAGE_CARD: return "Language Card";
        default:                        return "Unknown Subsystem";
    }
}

static int output_format_subsystem_header(iigs_subsystem_t subsys,
                                          const output_config_t *config,
                                          char *buf, size_t len) {
    if (!buf || len == 0) return 0;

    output_config_t default_config = OUTPUT_CONFIG_DEFAULT;
    const output_config_t *cfg = config ? config : &default_config;

    const char *name = subsystem_display_name(subsys);
    char separator[80];

    memset(separator, '=', 60);
    separator[60] = '\0';

    int total = 0;

    switch (cfg->comment_style) {
        case COMMENT_STYLE_ASM:
            total = snprintf(buf, len,
                "; %s\n"
                "; === %s ===\n"
                "; %s\n",
                separator, name, separator);
            break;

        case COMMENT_STYLE_C:
            total = snprintf(buf, len,
                "/*\n"
                " * %s\n"
                " * === %s ===\n"
                " * %s\n"
                " */\n",
                separator, name, separator);
            break;

        case COMMENT_STYLE_CPP:
            total = snprintf(buf, len,
                "// %s\n"
                "// === %s ===\n"
                "// %s\n",
                separator, name, separator);
            break;

        case COMMENT_STYLE_NONE:
        default:
            total = snprintf(buf, len, "=== %s ===\n", name);
            break;
    }

    return total;
}

static int output_format_block_start(const char *name, uint32_t addr,
                                     const output_config_t *config,
                                     char *buf, size_t len) {
    if (!buf || len == 0) return 0;

    output_config_t default_config = OUTPUT_CONFIG_DEFAULT;
    const output_config_t *cfg = config ? config : &default_config;

    char addr_str[32];
    output_format_address(addr, cfg->addr_format, addr_str, sizeof(addr_str));

    const char *block_name = name ? name : "block";

    switch (cfg->comment_style) {
        case COMMENT_STYLE_ASM:
            return snprintf(buf, len, "; --- %s at %s ---\n",
                          block_name, addr_str);

        case COMMENT_STYLE_C:
            return snprintf(buf, len, "/* --- %s at %s --- */\n",
                          block_name, addr_str);

        case COMMENT_STYLE_CPP:
            return snprintf(buf, len, "// --- %s at %s ---\n",
                          block_name, addr_str);

        case COMMENT_STYLE_NONE:
        default:
            return snprintf(buf, len, "--- %s at %s ---\n",
                          block_name, addr_str);
    }
}

static int output_format_block_end(const output_config_t *config, char *buf, size_t len) {
    if (!buf || len == 0) return 0;

    output_config_t default_config = OUTPUT_CONFIG_DEFAULT;
    const output_config_t *cfg = config ? config : &default_config;

    switch (cfg->comment_style) {
        case COMMENT_STYLE_ASM:
            return snprintf(buf, len, "; --- end ---\n");

        case COMMENT_STYLE_C:
            return snprintf(buf, len, "/* --- end --- */\n");

        case COMMENT_STYLE_CPP:
            return snprintf(buf, len, "// --- end ---\n");

        case COMMENT_STYLE_NONE:
        default:
            return snprintf(buf, len, "--- end ---\n");
    }
}

/*===========================================================================
 * Address Format Tests
 *===========================================================================*/

static void test_format_address_24bit(void) {
    printf("Testing output_format_address() - 24-bit...\n");

    char buf[32];

    int len = output_format_address(0x01C030, ADDR_FMT_24BIT, buf, sizeof(buf));

    TEST_ASSERT(len > 0, "Returns positive length");
    TEST_ASSERT(strcmp(buf, "$01C030") == 0,
                "24-bit format: $01C030");

    output_format_address(0xE10000, ADDR_FMT_24BIT, buf, sizeof(buf));
    TEST_ASSERT(strcmp(buf, "$E10000") == 0,
                "24-bit format: $E10000");

    output_format_address(0x000000, ADDR_FMT_24BIT, buf, sizeof(buf));
    TEST_ASSERT(strcmp(buf, "$000000") == 0,
                "24-bit format: $000000");
}

static void test_format_address_bank_offset(void) {
    printf("Testing output_format_address() - bank/offset...\n");

    char buf[32];

    output_format_address(0x01C030, ADDR_FMT_BANK_OFFSET, buf, sizeof(buf));
    TEST_ASSERT(strcmp(buf, "$01/C030") == 0,
                "Bank/offset format: $01/C030");

    output_format_address(0xE10000, ADDR_FMT_BANK_OFFSET, buf, sizeof(buf));
    TEST_ASSERT(strcmp(buf, "$E1/0000") == 0,
                "Bank/offset format: $E1/0000");

    output_format_address(0x00C000, ADDR_FMT_BANK_OFFSET, buf, sizeof(buf));
    TEST_ASSERT(strcmp(buf, "$00/C000") == 0,
                "Bank/offset format: $00/C000");
}

static void test_format_address_16bit(void) {
    printf("Testing output_format_address() - 16-bit...\n");

    char buf[32];

    output_format_address(0x01C030, ADDR_FMT_16BIT, buf, sizeof(buf));
    TEST_ASSERT(strcmp(buf, "$C030") == 0,
                "16-bit format: $C030");

    output_format_address(0x000400, ADDR_FMT_16BIT, buf, sizeof(buf));
    TEST_ASSERT(strcmp(buf, "$0400") == 0,
                "16-bit format: $0400");
}

static void test_format_address_decimal(void) {
    printf("Testing output_format_address() - decimal...\n");

    char buf[32];

    output_format_address(0x01C030, ADDR_FMT_DECIMAL, buf, sizeof(buf));
    TEST_ASSERT(strcmp(buf, "114736") == 0,
                "Decimal format: 114736");

    output_format_address(0x000100, ADDR_FMT_DECIMAL, buf, sizeof(buf));
    TEST_ASSERT(strcmp(buf, "256") == 0,
                "Decimal format: 256");
}

static void test_format_address_null_safety(void) {
    printf("Testing output_format_address() - null safety...\n");

    char buf[32];

    TEST_ASSERT(output_format_address(0x1000, ADDR_FMT_24BIT, NULL, 32) == 0,
                "NULL buffer returns 0");
    TEST_ASSERT(output_format_address(0x1000, ADDR_FMT_24BIT, buf, 0) == 0,
                "Zero length returns 0");
}

/*===========================================================================
 * Comment Style Tests
 *===========================================================================*/

static void test_format_comment_asm(void) {
    printf("Testing output_format_comment() - ASM style...\n");

    char buf[128];

    int len = output_format_comment("Read keyboard", COMMENT_STYLE_ASM, buf, sizeof(buf));

    TEST_ASSERT(len > 0, "Returns positive length");
    TEST_ASSERT(strcmp(buf, "; Read keyboard") == 0,
                "ASM style: ; Read keyboard");
}

static void test_format_comment_c(void) {
    printf("Testing output_format_comment() - C style...\n");

    char buf[128];

    output_format_comment("Read keyboard", COMMENT_STYLE_C, buf, sizeof(buf));
    TEST_ASSERT(strcmp(buf, "/* Read keyboard */") == 0,
                "C style: /* Read keyboard */");
}

static void test_format_comment_cpp(void) {
    printf("Testing output_format_comment() - C++ style...\n");

    char buf[128];

    output_format_comment("Read keyboard", COMMENT_STYLE_CPP, buf, sizeof(buf));
    TEST_ASSERT(strcmp(buf, "// Read keyboard") == 0,
                "C++ style: // Read keyboard");
}

static void test_format_comment_none(void) {
    printf("Testing output_format_comment() - no marker...\n");

    char buf[128];

    output_format_comment("Read keyboard", COMMENT_STYLE_NONE, buf, sizeof(buf));
    TEST_ASSERT(strcmp(buf, "Read keyboard") == 0,
                "No marker: Read keyboard");
}

static void test_format_comment_empty(void) {
    printf("Testing output_format_comment() - empty text...\n");

    char buf[128];
    buf[0] = 'X';

    int len = output_format_comment("", COMMENT_STYLE_ASM, buf, sizeof(buf));
    TEST_ASSERT(len == 0 && buf[0] == '\0',
                "Empty text returns empty string");

    len = output_format_comment(NULL, COMMENT_STYLE_ASM, buf, sizeof(buf));
    TEST_ASSERT(len == 0,
                "NULL text returns 0");
}

/*===========================================================================
 * Subsystem Header Tests
 *===========================================================================*/

static void test_format_subsystem_header(void) {
    printf("Testing output_format_subsystem_header()...\n");

    char buf[512];
    output_config_t config = OUTPUT_CONFIG_DEFAULT;

    config.comment_style = COMMENT_STYLE_ASM;
    int len = output_format_subsystem_header(IIGS_SUBSYS_KEYBOARD, &config, buf, sizeof(buf));

    TEST_ASSERT(len > 0, "Returns positive length");
    TEST_ASSERT(strstr(buf, "Keyboard") != NULL,
                "Contains subsystem name");
    TEST_ASSERT(strstr(buf, ";") != NULL,
                "Contains ASM comment marker");

    config.comment_style = COMMENT_STYLE_C;
    output_format_subsystem_header(IIGS_SUBSYS_VIDEO, &config, buf, sizeof(buf));
    TEST_ASSERT(strstr(buf, "Video") != NULL,
                "Contains Video");
    TEST_ASSERT(strstr(buf, "/*") != NULL,
                "Contains C comment marker");

    output_format_subsystem_header(IIGS_SUBSYS_IWM, &config, buf, sizeof(buf));
    TEST_ASSERT(strstr(buf, "Disk") != NULL,
                "Contains Disk I/O");

    output_format_subsystem_header(IIGS_SUBSYS_DOC, &config, buf, sizeof(buf));
    TEST_ASSERT(strstr(buf, "Audio") != NULL,
                "Contains Audio");

    output_format_subsystem_header(IIGS_SUBSYS_ADB, &config, buf, sizeof(buf));
    TEST_ASSERT(strstr(buf, "ADB") != NULL,
                "Contains ADB");

    len = output_format_subsystem_header(IIGS_SUBSYS_MEMORY, NULL, buf, sizeof(buf));
    TEST_ASSERT(len > 0 && strstr(buf, "Memory") != NULL,
                "NULL config uses defaults");
}

/*===========================================================================
 * Block Formatting Tests
 *===========================================================================*/

static void test_format_block_start(void) {
    printf("Testing output_format_block_start()...\n");

    char buf[256];
    output_config_t config = OUTPUT_CONFIG_DEFAULT;

    config.comment_style = COMMENT_STYLE_ASM;
    config.addr_format = ADDR_FMT_24BIT;

    int len = output_format_block_start("function", 0x01C030, &config, buf, sizeof(buf));

    TEST_ASSERT(len > 0, "Returns positive length");
    TEST_ASSERT(strstr(buf, "function") != NULL,
                "Contains block name");
    TEST_ASSERT(strstr(buf, "$01C030") != NULL,
                "Contains address");
    TEST_ASSERT(strstr(buf, ";") != NULL,
                "Contains ASM comment marker");

    config.comment_style = COMMENT_STYLE_CPP;
    config.addr_format = ADDR_FMT_BANK_OFFSET;

    output_format_block_start("loop", 0x02F000, &config, buf, sizeof(buf));
    TEST_ASSERT(strstr(buf, "loop") != NULL,
                "Contains loop");
    TEST_ASSERT(strstr(buf, "//") != NULL,
                "Contains C++ comment marker");
    TEST_ASSERT(strstr(buf, "$02/F000") != NULL,
                "Contains bank/offset address");

    output_format_block_start(NULL, 0x1000, &config, buf, sizeof(buf));
    TEST_ASSERT(strstr(buf, "block") != NULL,
                "NULL name uses 'block'");
}

static void test_format_block_end(void) {
    printf("Testing output_format_block_end()...\n");

    char buf[128];
    output_config_t config = OUTPUT_CONFIG_DEFAULT;

    config.comment_style = COMMENT_STYLE_ASM;
    int len = output_format_block_end(&config, buf, sizeof(buf));

    TEST_ASSERT(len > 0, "Returns positive length");
    TEST_ASSERT(strstr(buf, "end") != NULL,
                "Contains 'end'");
    TEST_ASSERT(strstr(buf, ";") != NULL,
                "Contains ASM comment marker");

    config.comment_style = COMMENT_STYLE_C;
    output_format_block_end(&config, buf, sizeof(buf));
    TEST_ASSERT(strstr(buf, "/*") != NULL && strstr(buf, "*/") != NULL,
                "Contains C comment markers");
}

/*===========================================================================
 * Default Config Tests
 *===========================================================================*/

static void test_default_config(void) {
    printf("Testing OUTPUT_CONFIG_DEFAULT...\n");

    output_config_t config = OUTPUT_CONFIG_DEFAULT;

    TEST_ASSERT(config.addr_format == ADDR_FMT_BANK_OFFSET,
                "Default addr_format is BANK_OFFSET");
    TEST_ASSERT(config.comment_style == COMMENT_STYLE_ASM,
                "Default comment_style is ASM");
    TEST_ASSERT(config.operand_format == OPERAND_FMT_HEX,
                "Default operand_format is HEX");
    TEST_ASSERT(config.verbosity == ANNOT_NORMAL,
                "Default verbosity is NORMAL");
    TEST_ASSERT(config.show_bytes == true,
                "Default show_bytes is true");
    TEST_ASSERT(config.show_labels == true,
                "Default show_labels is true");
    TEST_ASSERT(config.show_annotations == true,
                "Default show_annotations is true");
    TEST_ASSERT(config.show_subsystem_headers == false,
                "Default show_subsystem_headers is false");
    TEST_ASSERT(config.show_block_markers == false,
                "Default show_block_markers is false");
}

/*===========================================================================
 * Main
 *===========================================================================*/

int main(void) {
    printf("=== Output Format Tests (Phase 4) ===\n\n");

    test_format_address_24bit();
    test_format_address_bank_offset();
    test_format_address_16bit();
    test_format_address_decimal();
    test_format_address_null_safety();

    test_format_comment_asm();
    test_format_comment_c();
    test_format_comment_cpp();
    test_format_comment_none();
    test_format_comment_empty();

    test_format_subsystem_header();

    test_format_block_start();
    test_format_block_end();

    test_default_config();

    printf("\n=== Results ===\n");
    printf("Passed: %d\n", tests_passed);
    printf("Failed: %d\n", tests_failed);

    return tests_failed > 0 ? 1 : 0;
}
