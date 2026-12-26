/**
 * @file test_opcodes.c
 * @brief Unit tests for 65816 opcode table
 */

#include "lib65816.h"
#include "lib65816_opcodes.h"
#include <stdio.h>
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
 * Opcode Info Tests
 *===========================================================================*/

TEST(opcode_info_valid) {
    const opcode_info_t *info = lib65816_get_opcode(0x00);  /* BRK */
    ASSERT(info != NULL);
    ASSERT(info->opcode == 0x00);
    ASSERT(info->mnemonic == I_BRK);
    ASSERT(strcmp(info->name, "BRK") == 0);
}

TEST(opcode_nop) {
    const opcode_info_t *info = lib65816_get_opcode(0xEA);  /* NOP */
    ASSERT(info != NULL);
    ASSERT(info->opcode == 0xEA);
    ASSERT(info->mnemonic == I_NOP);
    ASSERT(info->addr_mode == AM_IMPLIED);
    ASSERT(info->base_size == 1);
}

TEST(opcode_lda_modes) {
    /* LDA #imm */
    const opcode_info_t *imm = lib65816_get_opcode(0xA9);
    ASSERT(imm != NULL);
    ASSERT(imm->mnemonic == I_LDA);
    ASSERT(imm->addr_mode == AM_IMMEDIATE_M);

    /* LDA abs */
    const opcode_info_t *abs = lib65816_get_opcode(0xAD);
    ASSERT(abs != NULL);
    ASSERT(abs->mnemonic == I_LDA);
    ASSERT(abs->addr_mode == AM_ABSOLUTE);
    ASSERT(abs->base_size == 3);

    /* LDA dp */
    const opcode_info_t *dp = lib65816_get_opcode(0xA5);
    ASSERT(dp != NULL);
    ASSERT(dp->mnemonic == I_LDA);
    ASSERT(dp->addr_mode == AM_DIRECT_PAGE);
    ASSERT(dp->base_size == 2);
}

TEST(opcode_branch_flags) {
    /* BRA - unconditional, so F_JUMP not F_BRANCH */
    const opcode_info_t *bra = lib65816_get_opcode(0x80);
    ASSERT(bra != NULL);
    ASSERT(bra->mnemonic == I_BRA);
    ASSERT(bra->flags & F_JUMP);

    /* JMP abs */
    const opcode_info_t *jmp = lib65816_get_opcode(0x4C);
    ASSERT(jmp != NULL);
    ASSERT(jmp->mnemonic == I_JMP);
    ASSERT(jmp->flags & F_JUMP);

    /* JSR abs */
    const opcode_info_t *jsr = lib65816_get_opcode(0x20);
    ASSERT(jsr != NULL);
    ASSERT(jsr->mnemonic == I_JSR);
    ASSERT(jsr->flags & F_CALL);

    /* RTS */
    const opcode_info_t *rts = lib65816_get_opcode(0x60);
    ASSERT(rts != NULL);
    ASSERT(rts->mnemonic == I_RTS);
    ASSERT(rts->flags & F_RETURN);
}

TEST(opcode_65816_specific) {
    /* REP */
    const opcode_info_t *rep = lib65816_get_opcode(0xC2);
    ASSERT(rep != NULL);
    ASSERT(rep->mnemonic == I_REP);
    ASSERT(rep->flags & F_MODE);

    /* SEP */
    const opcode_info_t *sep = lib65816_get_opcode(0xE2);
    ASSERT(sep != NULL);
    ASSERT(sep->mnemonic == I_SEP);
    ASSERT(sep->flags & F_MODE);

    /* XCE */
    const opcode_info_t *xce = lib65816_get_opcode(0xFB);
    ASSERT(xce != NULL);
    ASSERT(xce->mnemonic == I_XCE);
    ASSERT(xce->flags & F_MODE);
}

/*===========================================================================
 * Encoding Tests
 *===========================================================================*/

TEST(encode_implied) {
    uint8_t buf[4];
    int len;
    int result = lib65816_encode(I_NOP, AM_IMPLIED, 0, true, true, false, buf, &len);
    ASSERT(result == 0);
    ASSERT(len == 1);
    ASSERT(buf[0] == 0xEA);
}

TEST(encode_immediate) {
    uint8_t buf[4];
    int len;
    int result = lib65816_encode(I_LDA, AM_IMMEDIATE_M, 0x42, true, true, false, buf, &len);
    ASSERT(result == 0);
    ASSERT(len == 2);
    ASSERT(buf[0] == 0xA9);
    ASSERT(buf[1] == 0x42);
}

TEST(encode_absolute) {
    uint8_t buf[4];
    int len;
    int result = lib65816_encode(I_LDA, AM_ABSOLUTE, 0x1234, true, true, false, buf, &len);
    ASSERT(result == 0);
    ASSERT(len == 3);
    ASSERT(buf[0] == 0xAD);
    ASSERT(buf[1] == 0x34);  /* Low byte first */
    ASSERT(buf[2] == 0x12);
}

TEST(encode_long) {
    uint8_t buf[4];
    int len;
    int result = lib65816_encode(I_LDA, AM_ABSOLUTE_LONG, 0x123456, true, true, false, buf, &len);
    ASSERT(result == 0);
    ASSERT(len == 4);
    ASSERT(buf[0] == 0xAF);
    ASSERT(buf[1] == 0x56);
    ASSERT(buf[2] == 0x34);
    ASSERT(buf[3] == 0x12);
}

/*===========================================================================
 * Mnemonic String Tests
 *===========================================================================*/

TEST(mnemonic_strings) {
    ASSERT(strcmp(lib65816_mnemonic_str(I_LDA), "LDA") == 0);
    ASSERT(strcmp(lib65816_mnemonic_str(I_STA), "STA") == 0);
    ASSERT(strcmp(lib65816_mnemonic_str(I_BRK), "BRK") == 0);
    ASSERT(strcmp(lib65816_mnemonic_str(I_XCE), "XCE") == 0);

    ASSERT(lib65816_parse_mnemonic("LDA") == I_LDA);
    ASSERT(lib65816_parse_mnemonic("lda") == I_LDA);  /* Case insensitive */
    ASSERT(lib65816_parse_mnemonic("XCE") == I_XCE);
    ASSERT(lib65816_parse_mnemonic("XXX") == I_INVALID);
}

/*===========================================================================
 * Addressing Mode String Tests
 *===========================================================================*/

TEST(addr_mode_strings) {
    ASSERT(lib65816_addr_mode_str(AM_IMPLIED) != NULL);
    ASSERT(lib65816_addr_mode_str(AM_IMMEDIATE) != NULL);
    ASSERT(lib65816_addr_mode_str(AM_ABSOLUTE) != NULL);
    ASSERT(lib65816_addr_mode_str(AM_DIRECT_PAGE) != NULL);
}

/*===========================================================================
 * Main
 *===========================================================================*/

int main(void) {
    printf("lib65816 opcode tests\n");
    printf("=====================\n");

    lib65816_init();

    RUN_TEST(opcode_info_valid);
    RUN_TEST(opcode_nop);
    RUN_TEST(opcode_lda_modes);
    RUN_TEST(opcode_branch_flags);
    RUN_TEST(opcode_65816_specific);
    RUN_TEST(encode_implied);
    RUN_TEST(encode_immediate);
    RUN_TEST(encode_absolute);
    RUN_TEST(encode_long);
    RUN_TEST(mnemonic_strings);
    RUN_TEST(addr_mode_strings);

    lib65816_cleanup();

    printf("=====================\n");
    printf("Results: %d passed, %d failed\n", tests_passed, tests_failed);

    return tests_failed > 0 ? 1 : 0;
}
