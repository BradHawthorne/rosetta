/**
 * @file test_sim_32.c
 * @brief Unit tests for ext32 Simulator Features
 */

#include "lib65816_sim.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

#define CHECK(x) do { \
    if (!(x)) { \
        fprintf(stderr, "FAILED: %s (line %d)\\n", #x, __LINE__); \
        exit(1); \
    } \
} while(0)

static void test_32bit_ops(void) {
    printf("Testing ext32 operations...\n");
    sim_context_t *ctx = lib65816_sim_create();
    
    /* 
     * PROGRAM:
     *   CLC           ; 18
     *   XCE           ; 18 FB (switch to Native) - No, CLC; XCE is 18 FB
     *   REP #$30      ; C2 30 (16-bit mode)
     *   WDM #$32      ; 42 32 (Enable 32-bit)
     *   LDA #$12345678; A9 78 56 34 12
     *   ADC #$11111111; 69 11 11 11 11
     *   WDM #$00      ; 42 00 (Disable 32-bit)
     *   STP           ; DB
     */
    
    /* NOTE: My sim implementation of XCE/REP is minimal?
       Let's check sim.c. I didn't implement XCE or REP in the big switch!
       I implemented CLC, SEC... and basic ALU. 
       
       Wait, I need REP/SEP/XCE for switching modes in the test.
       Or I can just preset the register state in C.
    */
    
    ctx->regs.e = false;
    ctx->regs.p = 0; /* M=0, X=0 */
    ctx->regs.pc = 0x1000;
    
    uint8_t prog[] = {
        0x18,                   /* CLC */
        0x42, 0x32,             /* WDM #$32 -> 32-bit mode */
        0xA9, 0x78, 0x56, 0x34, 0x12, /* LDA #$12345678 */
        0x69, 0x11, 0x11, 0x11, 0x11, /* ADC #$11111111 */
        0x42, 0x00,             /* WDM #$00 -> 16-bit mode */
        0xDB                    /* STP */
    };
    
    lib65816_sim_load(ctx, 0x1000, prog, sizeof(prog));
    
    lib65816_sim_run(ctx);
    
    CHECK(ctx->regs.e32 == false); /* Should be disabled at end */
    CHECK(ctx->regs.a == 0x23456789);
    
    lib65816_sim_destroy(ctx);
    printf("OK\n");
}

int main(void) {
    test_32bit_ops();
    return 0;
}
