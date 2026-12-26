/**
 * @file test_cycles.c
 * @brief Cycle accuracy spot checks
 */

#include "lib65816_sim.h"
#include "lib65816_cpu.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK_EQ(got, exp, msg) do { \
    if ((got) != (exp)) { \
        fprintf(stderr, "FAILED: %s (got=%d exp=%d)\n", msg, (got), (exp)); \
        exit(1); \
    } \
} while(0)

static void run_single(uint8_t opcode, const uint8_t *oper, size_t oper_len, int expected_cycles, const char *msg) {
    sim_context_t *ctx = lib65816_sim_create();
    ctx->regs.e = true;
    ctx->regs.p = CPU_FLAG_M | CPU_FLAG_X;

    uint8_t program[8] = {0};
    program[0] = opcode;
    for (size_t i = 0; i < oper_len; i++) {
        program[1 + i] = oper[i];
    }
    program[1 + oper_len] = 0xDB; /* STP */

    lib65816_sim_load(ctx, 0x1000, program, 2 + oper_len);
    ctx->regs.pc = 0x1000;
    int cycles = lib65816_sim_step(ctx);
    CHECK_EQ(cycles, expected_cycles, msg);
    lib65816_sim_destroy(ctx);
}

static void test_branches(void) {
    sim_context_t *ctx = lib65816_sim_create();
    ctx->regs.e = true;
    ctx->regs.p = CPU_FLAG_M | CPU_FLAG_X;

    uint8_t program[] = { 0xF0, 0x00, 0xDB }; /* BEQ +0, STP */
    lib65816_sim_load(ctx, 0x1000, program, sizeof(program));
    ctx->regs.pc = 0x1000;
    ctx->regs.p |= CPU_FLAG_Z;
    int cycles = lib65816_sim_step(ctx);
    CHECK_EQ(cycles, 3, "BEQ taken cycles");

    ctx->regs.pc = 0x1000;
    ctx->regs.p &= ~CPU_FLAG_Z;
    cycles = lib65816_sim_step(ctx);
    CHECK_EQ(cycles, 2, "BEQ not taken cycles");

    lib65816_sim_destroy(ctx);
}

int main(void) {
    printf("=== lib65816 Cycle Tests ===\n");
    run_single(0xEA, NULL, 0, 2, "NOP cycles");
    run_single(0x18, NULL, 0, 2, "CLC cycles");
    uint8_t imm = 0x01;
    run_single(0xA9, &imm, 1, 2, "LDA #imm cycles");
    uint8_t abs_addr[] = {0x00, 0x20};
    run_single(0x8D, abs_addr, 2, 4, "STA abs cycles");
    uint8_t br_off = 0x00;
    run_single(0x80, &br_off, 1, 3, "BRA cycles");
    uint8_t brl_off[] = {0x00, 0x00};
    run_single(0x82, brl_off, 2, 4, "BRL cycles");
    test_branches();
    printf("All cycle tests passed.\n");
    return 0;
}
