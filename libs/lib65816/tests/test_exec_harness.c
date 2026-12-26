/**
 * @file test_exec_harness.c
 * @brief Iteration 7 Tier 1: CPU execution harness (foundational)
 *
 * Per docs/design/DEBUG_ROADMAP.md, this is the Tier 1 "direct
 * execution" harness: CPU state machine + RAM, no toolbox, no OS.
 * Validates compiler correctness for pure-computation paths.
 *
 * Future tiers extend this:
 *   T2: minimal shell (GSOS/MiscTool/Memory/QuickDraw trap stubs)
 *   T3: full OS boot (KEGS + GS/OS 6.0.1 image)
 *
 * The harness takes a byte sequence (hand-assembled or extracted from
 * an OMF code segment), loads it at a known address, runs it to
 * completion (RTL terminates), and asserts expected register or
 * memory state.
 */

#include "lib65816_sim.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#define CHECK(x) do { \
    if (!(x)) { \
        fprintf(stderr, "FAILED at %s:%d: %s\n", __FILE__, __LINE__, #x); \
        exit(1); \
    } \
} while (0)

/*===========================================================================
 * Harness: load bytes, run until STP, return final register state.
 *
 * Convention: caller-provided bytes end with $DB (STP) to terminate
 * execution cleanly.  lib65816's sim handles STP/WAI as stop
 * conditions; other termination-like opcodes (RTS, RTL) aren't
 * fully handled in the minimal sim, so STP is the reliable sentinel.
 *
 * Note: the lib65816 sim is a partial implementation — opcode
 * coverage focuses on ALU, loads, stores, branches, and stop/wait.
 * Harness tests must stay within this vocabulary; future extension
 * (full opcode coverage) is a separate workstream from Iteration 7.
 *===========================================================================*/

#define EXEC_CODE_ADDR  0x8000   /* code loaded here in bank 0 */

static sim_context_t *exec_run(const uint8_t *bytes, size_t len,
                               uint64_t cycle_limit) {
    sim_context_t *ctx = lib65816_sim_create();
    CHECK(ctx != NULL);

    lib65816_sim_reset(ctx);
    lib65816_sim_load(ctx, EXEC_CODE_ADDR, bytes, len);

    /* Native mode, 16-bit A and X/Y (M=0, X=0) */
    ctx->regs.e = false;
    ctx->regs.p = 0x00;
    ctx->regs.s = 0x01FF;

    ctx->regs.pc = EXEC_CODE_ADDR;
    ctx->regs.pbr = 0x00;

    ctx->cycle_limit = cycle_limit;
    lib65816_sim_run(ctx);

    return ctx;
}

/*===========================================================================
 * Tests
 *===========================================================================*/

/* Program: LDA #$1234 / RTL — should leave A = $1234. */
static void test_lda_immediate_rtl(void) {
    printf("  lda_immediate_rtl: ");
    fflush(stdout);
    const uint8_t prog[] = {
        0xA9, 0x34, 0x12,   /* LDA #$1234 (16-bit immediate, LONGA) */
        0xDB,               /* STP — harness sentinel */
    };
    sim_context_t *ctx = exec_run(prog, sizeof(prog), 100);
    CHECK((ctx->regs.a & 0xFFFF) == 0x1234);
    lib65816_sim_destroy(ctx);
    printf("OK\n");
}

/* Program: LDA #$0005 / ADC #$0003 / RTL — arithmetic test. */
static void test_add_immediate(void) {
    printf("  add_immediate: ");
    fflush(stdout);
    const uint8_t prog[] = {
        0x18,                   /* CLC */
        0xA9, 0x05, 0x00,       /* LDA #$0005 */
        0x69, 0x03, 0x00,       /* ADC #$0003 */
        0xDB,                   /* STP */
    };
    sim_context_t *ctx = exec_run(prog, sizeof(prog), 100);
    CHECK((ctx->regs.a & 0xFFFF) == 0x0008);
    lib65816_sim_destroy(ctx);
    printf("OK\n");
}

/* Program: decrement via ADC #$FFFF until A=0.  Exercises BNE branch.
   (SBC / DEC / DEA aren't yet implemented in lib65816's sim.)
   Branch target must include the CLC each iteration, otherwise carry
   propagates and the loop becomes infinite.  Offset 0xFA = -6 targets
   CLC at $8003 from PC-after-BNE at $8009. */
static void test_branch_decrement(void) {
    printf("  branch_decrement: ");
    fflush(stdout);
    const uint8_t prog[] = {
        /* $8000 */ 0xA9, 0x05, 0x00,       /* LDA #$0005 */
        /* $8003 */ 0x18,                   /* CLC */
        /* $8004 */ 0x69, 0xFF, 0xFF,       /* ADC #$FFFF (add -1 mod 2^16) */
        /* $8007 */ 0xD0, 0xFA,             /* BNE -6 ; back to CLC */
        /* $8009 */ 0xDB,                   /* STP */
    };
    sim_context_t *ctx = exec_run(prog, sizeof(prog), 1000);
    CHECK((ctx->regs.a & 0xFFFF) == 0x0000);
    lib65816_sim_destroy(ctx);
    printf("OK\n");
}

/* Program: store A to memory, read back, verify.
   LDA #$DEAD / STA $4000 / RTL.  Harness reads memory after.  */
static void test_memory_store(void) {
    printf("  memory_store: ");
    fflush(stdout);
    const uint8_t prog[] = {
        0xA9, 0xAD, 0xDE,       /* LDA #$DEAD */
        0x8D, 0x00, 0x40,       /* STA $4000 (absolute, bank 0) */
        0xDB,                   /* STP */
    };
    sim_context_t *ctx = exec_run(prog, sizeof(prog), 100);
    uint16_t stored = lib65816_sim_read16(ctx, 0x4000);
    CHECK(stored == 0xDEAD);
    lib65816_sim_destroy(ctx);
    printf("OK\n");
}

/* JSL/RTL roundtrip: main calls sub at $8020, sub sets A=$4242 then
   returns, main STPs.  Exercises the full long-call + long-return
   protocol including 3-byte stack framing and PBR tracking. */
static void test_jsl_rtl_roundtrip(void) {
    printf("  jsl_rtl_roundtrip: ");
    fflush(stdout);
    uint8_t prog[0x24] = {0};
    prog[0x00] = 0x22; prog[0x01] = 0x20; prog[0x02] = 0x80; prog[0x03] = 0x00; /* JSL $008020 */
    prog[0x04] = 0xDB;                                                          /* STP */
    prog[0x20] = 0xA9; prog[0x21] = 0x42; prog[0x22] = 0x42;                    /* LDA #$4242 */
    prog[0x23] = 0x6B;                                                          /* RTL */
    sim_context_t *ctx = exec_run(prog, sizeof(prog), 100);
    CHECK(ctx->unknown_opcode == 0);
    CHECK((ctx->regs.a & 0xFFFF) == 0x4242);
    CHECK(ctx->regs.s == 0x01FF);  /* stack balanced */
    lib65816_sim_destroy(ctx);
    printf("OK\n");
}

/* Prologue/epilogue frame protocol matching libcg's exact emission:
     TSC ; SEC ; SBC #n ; TCS ; PHD ; TCD          (no second TSC)
     [body]
     PLD ; TSC ; CLC ; ADC #n ; TCS ; RTL          (epilogue)
   DP after prologue = post-JSL-S minus n.  DP+0 is the high byte of the
   saved DP (which PHD wrote at DP-1/DP), so locals start at DP+2 and
   up through DP+n.  This test uses a 4-byte frame and stores/loads at
   DP+2 — verifies that direct-page access through the new DP works
   without clobbering the saved DP. */
static void test_frame_prologue_epilogue(void) {
    printf("  frame_prologue_epilogue: ");
    fflush(stdout);
    uint8_t prog[0x40] = {0};
    prog[0x00] = 0x22; prog[0x01] = 0x20; prog[0x02] = 0x80; prog[0x03] = 0x00; /* JSL $008020 */
    prog[0x04] = 0xDB;                                                          /* STP */

    /* Subroutine at $8020 — libcg-style prologue */
    int p = 0x20;
    prog[p++] = 0x3B;                                             /* TSC */
    prog[p++] = 0x38;                                             /* SEC */
    prog[p++] = 0xE9; prog[p++] = 0x04; prog[p++] = 0x00;         /* SBC #$0004 */
    prog[p++] = 0x1B;                                             /* TCS */
    prog[p++] = 0x0B;                                             /* PHD */
    prog[p++] = 0x5B;                                             /* TCD */
    /* Write $BEEF to local at DP+2, then read it back */
    prog[p++] = 0xA9; prog[p++] = 0xEF; prog[p++] = 0xBE;         /* LDA #$BEEF */
    prog[p++] = 0x85; prog[p++] = 0x02;                           /* STA $02 (DP+2) */
    prog[p++] = 0xA9; prog[p++] = 0x00; prog[p++] = 0x00;         /* LDA #$0000 */
    prog[p++] = 0xA5; prog[p++] = 0x02;                           /* LDA $02 */
    /* Save A in Y across the epilogue (matches libcg's TAY/TYA pattern). */
    prog[p++] = 0xA8;                                             /* TAY */
    /* epilogue — clobbers A */
    prog[p++] = 0x2B;                                             /* PLD */
    prog[p++] = 0x3B;                                             /* TSC */
    prog[p++] = 0x18;                                             /* CLC */
    prog[p++] = 0x69; prog[p++] = 0x04; prog[p++] = 0x00;         /* ADC #$0004 */
    prog[p++] = 0x1B;                                             /* TCS */
    prog[p++] = 0x98;                                             /* TYA — restore return value */
    prog[p++] = 0x6B;                                             /* RTL */

    sim_context_t *ctx = exec_run(prog, sizeof(prog), 500);
    CHECK(ctx->unknown_opcode == 0);
    CHECK((ctx->regs.a & 0xFFFF) == 0xBEEF);
    CHECK(ctx->regs.s == 0x01FF);  /* stack balanced */
    CHECK(ctx->regs.dp == 0x0000);  /* PLD restored DP */
    lib65816_sim_destroy(ctx);
    printf("OK\n");
}

/* Stack-relative parameter access matching libcg's call emission:
     caller pushes param via LDA #.../PHA, then JSL.
     After JSL with no prologue, S=$01FA.  Param is at $01FE/$01FF, so
     offset from S is 4: LDA $04,S reads the param.
   Sub reads param, doubles it, writes result to $4000 (absolute long).
   Caller discards param and STPs.  Harness verifies memory at $4000. */
static void test_stack_rel_param(void) {
    printf("  stack_rel_param: ");
    fflush(stdout);
    uint8_t prog[0x40] = {0};
    int p = 0;
    prog[p++] = 0xA9; prog[p++] = 0xCD; prog[p++] = 0xAB;         /* LDA #$ABCD */
    prog[p++] = 0x48;                                             /* PHA */
    prog[p++] = 0x22; prog[p++] = 0x20; prog[p++] = 0x80; prog[p++] = 0x00; /* JSL $008020 */
    prog[p++] = 0x68;                                             /* PLA (discard) */
    prog[p++] = 0xDB;                                             /* STP */

    /* Subroutine at $8020 */
    p = 0x20;
    prog[p++] = 0xA3; prog[p++] = 0x04;                           /* LDA $04,S */
    prog[p++] = 0x18;                                             /* CLC */
    prog[p++] = 0x69; prog[p++] = 0xCD; prog[p++] = 0xAB;         /* ADC #$ABCD */
    prog[p++] = 0x8F; prog[p++] = 0x00; prog[p++] = 0x40; prog[p++] = 0x00; /* STA $004000 */
    prog[p++] = 0x6B;                                             /* RTL */

    sim_context_t *ctx = exec_run(prog, sizeof(prog), 200);
    CHECK(ctx->unknown_opcode == 0);
    /* $ABCD + $ABCD = $1579A; low 16 bits = $579A */
    CHECK(lib65816_sim_read16(ctx, 0x4000) == 0x579A);
    CHECK(ctx->regs.s == 0x01FF);
    lib65816_sim_destroy(ctx);
    printf("OK\n");
}

/* End-to-end compiler pattern: caller pushes two integer params via
   PEA (matches libcg's preferred immediate push), JSLs a sub, sub reads
   both params via stack-relative, sums them, stores result to $4000,
   returns.  Mirrors what `function add(a,b: integer): integer` would
   emit.  Verifies PEA, stack-rel reads, and JSL/RTL with multi-param
   frames.

   Caller S walk:
     start       $01FF
     PEA $0005   $01FD  (low at $01FE, high at $01FF)
     PEA $0003   $01FB
     JSL         $01F8
   Sub sees S = $01F8.  Stack layout:
     $01F9 PCL  $01FA PCH  $01FB PBR
     $01FC lo(b)=$03  $01FD hi(b)=$00
     $01FE lo(a)=$05  $01FF hi(a)=$00
   So b is at S+4, a is at S+6. */
static void test_two_param_call(void) {
    printf("  two_param_call: ");
    fflush(stdout);
    uint8_t prog[0x40] = {0};
    int p = 0;
    prog[p++] = 0xF4; prog[p++] = 0x05; prog[p++] = 0x00; /* PEA $0005 */
    prog[p++] = 0xF4; prog[p++] = 0x03; prog[p++] = 0x00; /* PEA $0003 */
    prog[p++] = 0x22; prog[p++] = 0x20; prog[p++] = 0x80; prog[p++] = 0x00; /* JSL $008020 */
    /* clean up 4 bytes of params: two PLX  */
    prog[p++] = 0xFA;                                    /* PLX */
    prog[p++] = 0xFA;                                    /* PLX */
    prog[p++] = 0xDB;                                    /* STP */

    /* Sub at $8020: load a, add b, store to $4000, return. */
    p = 0x20;
    prog[p++] = 0xA3; prog[p++] = 0x06;                  /* LDA $06,S (= a = 5) */
    prog[p++] = 0x18;                                    /* CLC */
    prog[p++] = 0x63; prog[p++] = 0x04;                  /* ADC $04,S (= b = 3) */
    prog[p++] = 0x8F; prog[p++] = 0x00; prog[p++] = 0x40; prog[p++] = 0x00; /* STA $004000 */
    prog[p++] = 0x6B;                                    /* RTL */

    sim_context_t *ctx = exec_run(prog, sizeof(prog), 300);
    CHECK(ctx->unknown_opcode == 0);
    CHECK(lib65816_sim_read16(ctx, 0x4000) == 0x0008);
    CHECK(ctx->regs.s == 0x01FF);
    lib65816_sim_destroy(ctx);
    printf("OK\n");
}

/* Large-frame indirect-indexed access matching Iteration 3 codegen:
     TDC ; STA $0C              (save frame self-pointer at DP+$0C)
     LDY #$0218 ; STA ($0C),Y   (write through self-pointer)
     LDY #$0218 ; LDA ($0C),Y   (read through self-pointer)
   Verifies that offsets > 255 can be reached via the self-pointer,
   which is how libcg accesses locals when frame size exceeds 255. */
static void test_large_frame_indirect(void) {
    printf("  large_frame_indirect: ");
    fflush(stdout);
    uint8_t prog[0x20] = {0};
    int p = 0;
    /* Set DP to a known base, then emulate the self-ptr + indirect access.
       DP = $2000, self-ptr at $200C-$200D will hold $2000.
       LDY #$0010 / STA($0C),Y writes at $2010. */
    prog[p++] = 0xA9; prog[p++] = 0x00; prog[p++] = 0x20;  /* LDA #$2000 */
    prog[p++] = 0x5B;                                      /* TCD  (DP=$2000) */
    prog[p++] = 0x7B;                                      /* TDC  (A=DP=$2000) */
    prog[p++] = 0x85; prog[p++] = 0x0C;                    /* STA $0C */
    prog[p++] = 0xA9; prog[p++] = 0xAF; prog[p++] = 0xFE;  /* LDA #$FEAF */
    prog[p++] = 0xA0; prog[p++] = 0x10; prog[p++] = 0x00;  /* LDY #$0010 */
    prog[p++] = 0x91; prog[p++] = 0x0C;                    /* STA ($0C),Y */
    prog[p++] = 0xA9; prog[p++] = 0x00; prog[p++] = 0x00;  /* LDA #$0000 (clear) */
    prog[p++] = 0xB1; prog[p++] = 0x0C;                    /* LDA ($0C),Y */
    prog[p++] = 0xDB;                                      /* STP */

    sim_context_t *ctx = exec_run(prog, sizeof(prog), 200);
    CHECK(ctx->unknown_opcode == 0);
    CHECK((ctx->regs.a & 0xFFFF) == 0xFEAF);
    /* Verify the write actually went through the self-pointer to $2010 */
    CHECK(lib65816_sim_read16(ctx, 0x2010) == 0xFEAF);
    lib65816_sim_destroy(ctx);
    printf("OK\n");
}

/* Toolbox trap: LDX #$1F02 (TextStartUp), JSL $E10000, then store the
   recorded call number to memory and STP.  With trap_bank_e1 enabled
   the JSL is intercepted instead of jumping to ROM (which the sim has
   no code for).  Verifies last_tool_call and toolbox_call_count are
   populated and execution continues past the trap. */
static void test_toolbox_trap(void) {
    printf("  toolbox_trap: ");
    fflush(stdout);
    const uint8_t prog[] = {
        0xA2, 0x02, 0x1F,             /* LDX #$1F02  (TextStartUp) */
        0x22, 0x00, 0x00, 0xE1,       /* JSL $E10000 */
        0xA2, 0x03, 0x1F,             /* LDX #$1F03  (TextShutDown) */
        0x22, 0x00, 0x00, 0xE1,       /* JSL $E10000 */
        0xDB,                         /* STP */
    };
    sim_context_t *ctx = lib65816_sim_create();
    lib65816_sim_reset(ctx);
    ctx->trap_bank_e1 = true;  /* enable trap */
    lib65816_sim_load(ctx, EXEC_CODE_ADDR, prog, sizeof(prog));
    ctx->regs.e = false;
    ctx->regs.p = 0x00;
    ctx->regs.s = 0x01FF;
    ctx->regs.pc = EXEC_CODE_ADDR;
    ctx->regs.pbr = 0x00;
    ctx->cycle_limit = 200;
    lib65816_sim_run(ctx);
    CHECK(ctx->unknown_opcode == 0);
    CHECK(ctx->regs.stopped);
    CHECK(ctx->toolbox_call_count == 2);
    CHECK(ctx->last_tool_call == 0x1F03);   /* second call's X */
    CHECK(ctx->regs.s == 0x01FF);           /* stack untouched by trap */
    /* Read the counters before the context is freed (ASan: use-after-free). */
    uint32_t calls = ctx->toolbox_call_count;
    uint16_t last = ctx->last_tool_call;
    lib65816_sim_destroy(ctx);
    printf("OK (calls=%u, last=$%04X)\n",
           calls, last);
}

/* WriteChar trap: pushes 'H' 'i' '!' as 16-bit values then calls
   $180C three times.  Verifies captured_output receives "Hi!". */
static void test_writechar_capture(void) {
    printf("  writechar_capture: ");
    fflush(stdout);
    const uint8_t prog[] = {
        /* 'H' */
        0xF4, 'H', 0x00,                  /* PEA $0048 */
        0xA2, 0x0C, 0x18,                 /* LDX #$180C */
        0x22, 0x00, 0x00, 0xE1,           /* JSL $E10000 */
        /* 'i' */
        0xF4, 'i', 0x00,                  /* PEA $0069 */
        0xA2, 0x0C, 0x18,                 /* LDX #$180C */
        0x22, 0x00, 0x00, 0xE1,           /* JSL $E10000 */
        /* '!' */
        0xF4, '!', 0x00,                  /* PEA $0021 */
        0xA2, 0x0C, 0x18,                 /* LDX #$180C */
        0x22, 0x00, 0x00, 0xE1,           /* JSL $E10000 */
        0xDB,                             /* STP */
    };
    sim_context_t *ctx = lib65816_sim_create();
    lib65816_sim_reset(ctx);
    ctx->trap_bank_e1 = true;
    lib65816_sim_load(ctx, EXEC_CODE_ADDR, prog, sizeof(prog));
    ctx->regs.e = false;
    ctx->regs.p = 0x00;
    ctx->regs.s = 0x01FF;
    ctx->regs.pc = EXEC_CODE_ADDR;
    ctx->regs.pbr = 0x00;
    ctx->cycle_limit = 200;
    lib65816_sim_run(ctx);
    CHECK(ctx->unknown_opcode == 0);
    CHECK(ctx->regs.stopped);
    CHECK(ctx->captured_output_len == 3);
    CHECK(strcmp(ctx->captured_output, "Hi!") == 0);
    /* Stack should be balanced: each WriteChar pulls its 2-byte arg */
    CHECK(ctx->regs.s == 0x01FF);
    printf("OK (\"%s\")\n", ctx->captured_output);
    lib65816_sim_destroy(ctx);
}

/* Program: LDA #$00 / <unknown opcode $FC> — proves the sim stops on
   unknown opcodes rather than silently treating them as NOP. */
/* Opcode-table completeness.  Ledger SIM-01.
 *
 * This test used to prove the UNKNOWN_OPCODE trap fires, using $FC
 * (JSR (abs,X)) as its sentinel -- with the comment "not implemented in sim".
 * That was true of 47 opcodes, including LDA dp,X and STA dp,X, which appear
 * in nearly every 6502-family binary; reaching one froze the simulator that
 * backs the only C value oracle in this tree.
 *
 * All 256 now decode, so the sentinel no longer exists and the old assertion
 * cannot be written.  Rather than pick a new sentinel -- there is none, and
 * inventing one would mean leaving an opcode unimplemented on purpose -- this
 * asserts the stronger property directly: the table is complete.  The trap is
 * still the mechanism by which a regression would surface; a future edit that
 * drops an opcode makes this test report exactly which one, through the same
 * `unknown_opcode` field the old test checked. */
static void test_opcode_table_complete(void) {
    printf("  opcode_table_complete: ");
    fflush(stdout);
    int undecodable = 0;
    int first_bad = -1;
    for (int op = 0; op < 256; op++) {
        /* opcode + three operand bytes covers every width, then STP. */
        const uint8_t prog[5] = { (uint8_t)op, 0x10, 0x20, 0x02, 0xDB };
        sim_context_t *ctx = exec_run(prog, sizeof(prog), 200);
        if (ctx->stop_reason == SIM_STOP_UNKNOWN_OPCODE) {
            if (first_bad < 0) first_bad = (int)ctx->unknown_opcode;
            undecodable++;
        }
        lib65816_sim_destroy(ctx);
    }
    if (undecodable) {
        printf("FAILED: %d opcode(s) undecodable, first $%02X\n",
               undecodable, first_bad);
        exit(1);
    }
    printf("OK (256/256 decode)\n");
}

int main(void) {
    printf("=== lib65816 Iteration 7 Tier 1 execution harness ===\n");
    test_lda_immediate_rtl();
    test_add_immediate();
    test_branch_decrement();
    test_memory_store();
    test_jsl_rtl_roundtrip();
    test_frame_prologue_epilogue();
    test_stack_rel_param();
    test_two_param_call();
    test_large_frame_indirect();
    test_toolbox_trap();
    test_writechar_capture();
    test_opcode_table_complete();
    printf("All exec-harness tests passed.\n");
    return 0;
}
