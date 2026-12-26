/**
 * @file test_sim_conformance.c
 * @brief W65C816 architectural-state conformance.  Ledger SIM-02/04/05.
 *
 * WHY THIS FILE EXISTS
 * --------------------
 * `sim.c` is the backend of `tools/sim_runner.c`, which is the backend of
 * `tools/value_harness.py` -- the only C value oracle in this tree.  Nothing
 * had ever checked it against a second implementation until 2026-08-28, when a
 * differential harness (see tests/differential/) ran 103 identical instruction
 * sequences through this core and the 65816 core in the paired gssquared
 * emulator: 60 agreed exactly, 28 disagreed on architectural state, 15 more on
 * cycle counts.  On essentially every disagreement the reference matched the
 * W65C816 datasheet and this core was wrong.
 *
 * These assertions pin the three state defects that have been fixed.  They are
 * written against the DATASHEET, not against the other implementation -- that
 * core has two confirmed cycle defects of its own (ledger GSQ-11), so "agrees
 * with gssquared" is not the standard.  Where the two disagree, the datasheet
 * decides.
 *
 * Each test states what a failure would mean, because a conformance assertion
 * with no rationale is the first thing someone deletes when it goes red.
 */

#include "lib65816_sim.h"
#include "lib65816_cpu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

#define CHECK(label, cond, fmt, ...) do {                                   \
    if (cond) {                                                             \
        printf("  PASS  %s\n", (label));                                    \
    } else {                                                                \
        printf("  FAIL  %s -- " fmt "\n", (label), __VA_ARGS__);            \
        failures++;                                                         \
    }                                                                       \
} while (0)

/* Load a program at $00:8000, append STP, and run it to completion.
 *
 * NOTE for anyone extending this file: lib65816_sim_step() returns CYCLES
 * CONSUMED, not a status.  A loop written as `if (step(ctx) != 0) break;`
 * therefore stops after the first instruction and every subsequent assertion
 * passes vacuously against a register that was never written.  That mistake
 * was made here first time round and caught only because a *different*
 * assertion in the same file expected a non-zero value.  Drive with
 * lib65816_sim_run() and a terminating STP, as test_sim.c does. */
static sim_context_t *run(const uint8_t *code, size_t n)
{
    sim_context_t *ctx = lib65816_sim_create();
    lib65816_sim_load(ctx, 0x8000, code, n);
    lib65816_sim_write8(ctx, 0x8000 + (uint32_t)n, 0xDB);   /* STP */
    ctx->regs.pbr = 0x00;
    ctx->regs.pc  = 0x8000;
    ctx->cycle_limit = 10000;
    lib65816_sim_run(ctx);
    return ctx;
}

/* --------------------------------------------------------------------------
 * SIM-02.  XCE into emulation must leave a state real silicon can hold.
 *
 * A failure here means the simulator is running 16-bit A/X while claiming
 * emulation mode.  Apple II binaries live entirely in emulation mode, so every
 * instruction after the switch would execute at the wrong width -- and the
 * value harness would be validating against a CPU that does not exist.
 * -------------------------------------------------------------------------- */
static void test_xce_into_emulation(void)
{
    printf("SIM-02: XCE native -> emulation\n");
    /* CLC, XCE (-> native), REP #$30 (16-bit A/X), LDX #$EEEE, SEC, XCE */
    static const uint8_t code[] = {
        0x18,                   /* CLC          */
        0xFB,                   /* XCE  -> native */
        0xC2, 0x30,             /* REP #$30     */
        0xA2, 0xEE, 0xEE,       /* LDX #$EEEE   */
        0x38,                   /* SEC          */
        0xFB                    /* XCE  -> emulation */
    };
    sim_context_t *ctx = run(code, sizeof(code));

    CHECK("E is set", ctx->regs.e, "e=%d", (int)ctx->regs.e);
    CHECK("M is forced to 1", (ctx->regs.p & CPU_FLAG_M) != 0,
          "P=$%02X", ctx->regs.p);
    CHECK("X is forced to 1", (ctx->regs.p & CPU_FLAG_X) != 0,
          "P=$%02X", ctx->regs.p);
    CHECK("index registers truncate to 8 bits",
          (ctx->regs.x & 0xFF00) == 0, "X=$%04X", ctx->regs.x & 0xFFFF);
    CHECK("stack pointer is pinned to page 1",
          (ctx->regs.s & 0xFF00) == 0x0100, "S=$%04X", ctx->regs.s & 0xFFFF);
    lib65816_sim_destroy(ctx);
}

/* --------------------------------------------------------------------------
 * SIM-04.  Register transfers take their width from the DESTINATION flag.
 *
 * A failure means a transfer wrote a 16-bit value into a register the program
 * had declared 8-bit.  The old code did this unconditionally, with a comment
 * asserting transfers are "not M-sensitive" -- true of TCS/TSC/TCD/TDC, false
 * of these four.
 * -------------------------------------------------------------------------- */
static void test_transfer_widths(void)
{
    printf("SIM-04: transfer width follows the destination flag\n");
    /* CLC XCE; REP #$30; LDA #$1234; SEP #$10 (8-bit index); TAX */
    static const uint8_t code[] = {
        0x18, 0xFB,             /* CLC, XCE -> native */
        0xC2, 0x30,             /* REP #$30           */
        0xA9, 0x34, 0x12,       /* LDA #$1234         */
        0xE2, 0x10,             /* SEP #$10  (X=1)    */
        0xAA                    /* TAX                */
    };
    sim_context_t *ctx = run(code, sizeof(code));
    CHECK("TAX with X=1 moves only the low byte",
          (ctx->regs.x & 0xFFFF) == 0x0034, "X=$%04X (want $0034)",
          ctx->regs.x & 0xFFFF);
    lib65816_sim_destroy(ctx);

    /* Same, but 16-bit index: the full value must move. */
    static const uint8_t code16[] = {
        0x18, 0xFB,
        0xC2, 0x30,
        0xA9, 0x34, 0x12,
        0xAA
    };
    ctx = run(code16, sizeof(code16));
    CHECK("TAX with X=0 moves all 16 bits",
          (ctx->regs.x & 0xFFFF) == 0x1234, "X=$%04X (want $1234)",
          ctx->regs.x & 0xFFFF);
    lib65816_sim_destroy(ctx);

    /* TXA with M=1 must leave the accumulator's high byte alone. */
    static const uint8_t codetxa[] = {
        0x18, 0xFB,
        0xC2, 0x30,             /* REP #$30            */
        0xA9, 0xFF, 0xAB,       /* LDA #$ABFF          */
        0xA2, 0x22, 0x11,       /* LDX #$1122          */
        0xE2, 0x20,             /* SEP #$20  (M=1)     */
        0x8A                    /* TXA                 */
    };
    ctx = run(codetxa, sizeof(codetxa));
    CHECK("TXA with M=1 writes only A's low byte",
          (ctx->regs.a & 0xFFFF) == 0xAB22, "A=$%04X (want $AB22)",
          ctx->regs.a & 0xFFFF);
    lib65816_sim_destroy(ctx);
}

/* --------------------------------------------------------------------------
 * SIM-05.  RTI pulling a P with X=1 truncates the index registers.
 *
 * PLP and SEP already did this; RTI did not -- the signature of a fix applied
 * in two places out of three.  A failure means an interrupt return leaves
 * 16-bit index registers behind while the flags say 8-bit, and every
 * subsequent indexed access reads from the wrong address.
 * -------------------------------------------------------------------------- */
static void test_rti_truncates_index(void)
{
    printf("SIM-05: RTI honours the pulled X flag\n");
    sim_context_t *ctx = lib65816_sim_create();

    /* Native mode, 16-bit index, X/Y loaded wide, then RTI pulls P with X=1. */
    static const uint8_t code[] = {
        0x18, 0xFB,             /* CLC, XCE -> native */
        0xC2, 0x30,             /* REP #$30           */
        0xA2, 0xEE, 0xEE,       /* LDX #$EEEE         */
        0xA0, 0xDD, 0xDD,       /* LDY #$DDDD         */
        0x40                    /* RTI                */
    };
    lib65816_sim_load(ctx, 0x8000, code, sizeof(code));
    ctx->regs.pbr = 0x00;
    ctx->regs.pc  = 0x8000;

    /* Stack frame for RTI: P (with X set), PCL, PCH, PBR. */
    ctx->regs.s = 0x01F0;
    lib65816_sim_write8(ctx, 0x01F1, CPU_FLAG_X);   /* P: X=1 */
    lib65816_sim_write8(ctx, 0x01F2, 0x00);         /* PCL    */
    lib65816_sim_write8(ctx, 0x01F3, 0x90);         /* PCH    */
    lib65816_sim_write8(ctx, 0x01F4, 0x00);         /* PBR    */

    lib65816_sim_write8(ctx, 0x9000, 0xDB);      /* STP at the RTI target */
    ctx->cycle_limit = 10000;
    lib65816_sim_run(ctx);

    CHECK("the pulled X flag is set", (ctx->regs.p & CPU_FLAG_X) != 0,
          "P=$%02X", ctx->regs.p);
    CHECK("X truncated to 8 bits by RTI",
          (ctx->regs.x & 0xFF00) == 0, "X=$%04X", ctx->regs.x & 0xFFFF);
    CHECK("Y truncated to 8 bits by RTI",
          (ctx->regs.y & 0xFF00) == 0, "Y=$%04X", ctx->regs.y & 0xFFFF);
    lib65816_sim_destroy(ctx);
}

/* --------------------------------------------------------------------------
 * SIM-03.  In emulation mode the stack pointer wraps WITHIN page 1, per byte
 * access -- not merely at the end of an instruction.
 *
 * A failure means a push or pull that crosses the page boundary touches page 0
 * or page 2 instead of wrapping.  On real hardware the stack in emulation mode
 * is exactly $0100-$01FF and the high byte is not part of the pointer.  The
 * consequence is silent and total: a JSR/RTS pair at S=$0100 returns to the
 * wrong address, so control transfers into whatever happens to be there.
 * -------------------------------------------------------------------------- */
static void test_emulation_stack_wrap(void)
{
    printf("SIM-03: emulation-mode stack wraps inside page 1\n");

    /* JSR then RTS with the stack pointer at the very bottom of page 1, so the
     * two-byte return address must wrap $0100 -> $01FF. */
    sim_context_t *ctx = lib65816_sim_create();
    static const uint8_t code[] = {
        0x20, 0x10, 0x80,       /* $8000: JSR $8010  */
        0xDB                    /* $8003: STP        */
    };
    lib65816_sim_load(ctx, 0x8000, code, sizeof(code));
    lib65816_sim_write8(ctx, 0x8010, 0x60);          /* $8010: RTS */
    ctx->regs.e   = true;                            /* emulation mode */
    ctx->regs.p  |= (CPU_FLAG_M | CPU_FLAG_X);
    ctx->regs.pbr = 0x00;
    ctx->regs.pc  = 0x8000;
    ctx->regs.s   = 0x0100;                          /* bottom of page 1 */
    ctx->cycle_limit = 10000;
    lib65816_sim_run(ctx);

    /* RTS lands on the STP at $8003, which then executes and advances PC by
     * one -- so the observable end state is $8004.  (A first draft asserted
     * $8003 and was simply wrong about where a completed run stops; the fix
     * under test moves this from $0003 to $8004, and $0003 is the value the
     * pre-fix simulator produces.) */
    CHECK("JSR/RTS at S=$0100 returns through the instruction after the JSR",
          ctx->regs.pc == 0x8004, "PC=$%04X (want $8004; pre-fix gives $0003)",
          ctx->regs.pc);
    CHECK("the stack pointer stayed inside page 1",
          (ctx->regs.s & 0xFF00) == 0x0100, "S=$%04X", ctx->regs.s & 0xFFFF);
    lib65816_sim_destroy(ctx);

    /* PLA with S=$01FF must read $0100, not $0200. */
    ctx = lib65816_sim_create();
    static const uint8_t pla[] = { 0x68, 0xDB };     /* PLA, STP */
    lib65816_sim_load(ctx, 0x8000, pla, sizeof(pla));
    lib65816_sim_write8(ctx, 0x0100, 0x5A);          /* the wrapped slot */
    lib65816_sim_write8(ctx, 0x0200, 0xA5);          /* the unwrapped one */
    ctx->regs.e   = true;
    ctx->regs.p  |= (CPU_FLAG_M | CPU_FLAG_X);
    ctx->regs.pbr = 0x00;
    ctx->regs.pc  = 0x8000;
    ctx->regs.s   = 0x01FF;
    ctx->cycle_limit = 10000;
    lib65816_sim_run(ctx);

    CHECK("PLA at S=$01FF reads $0100, not $0200",
          (ctx->regs.a & 0xFF) == 0x5A, "A=$%02X (want $5A, got $A5 if unwrapped)",
          ctx->regs.a & 0xFF);
    lib65816_sim_destroy(ctx);
}

/* --------------------------------------------------------------------------
 * SIM-01.  Every opcode the simulator claims to support must actually decode.
 *
 * 47 addressing-mode variants were missing, including `LDA dp,X` ($B5) and
 * `STA dp,X` ($95) -- instructions that appear in nearly every 6502-family
 * binary.  Reaching one stopped the run with SIM_STOP_UNKNOWN_OPCODE and a
 * frozen PC.  Because this simulator backs the only C value oracle in the
 * tree, that silently bounded what the oracle could validate.
 *
 * A failure here means an opcode is still undecodable.  The list is the exact
 * set the differential harness reported as missing, so this test is also the
 * record of what that harness found.
 * -------------------------------------------------------------------------- */
static const uint8_t SIM01_MISSING[] = {
    0x07, 0x11, 0x12, 0x13, 0x1F, 0x27, 0x31, 0x32, 0x33, 0x3F,
    0x47, 0x51, 0x52, 0x53, 0x5F, 0x67, 0x6F, 0x71, 0x72, 0x73,
    0x77, 0x7F, 0x93, 0x94, 0x95, 0x96, 0x9F, 0xB3, 0xB4, 0xB5,
    0xB6, 0xBC, 0xBE, 0xBF, 0xC7, 0xCF, 0xD1, 0xD2, 0xD3, 0xDF,
    0xE7, 0xEF, 0xF1, 0xF2, 0xF3, 0xFC, 0xFF
};

static void test_missing_opcodes_decode(void)
{
    printf("SIM-01: the 47 previously-unimplemented opcodes decode\n");
    int undecodable = 0;
    uint8_t first_bad = 0;

    for (size_t i = 0; i < sizeof(SIM01_MISSING); i++) {
        uint8_t op = SIM01_MISSING[i];
        sim_context_t *ctx = lib65816_sim_create();
        /* opcode + three operand bytes covers every width, then STP. */
        uint8_t prog[5] = { op, 0x10, 0x20, 0x02, 0xDB };
        lib65816_sim_load(ctx, 0x8000, prog, sizeof(prog));
        /* A landing pad for JSR (abs,X) and any control transfer. */
        for (uint32_t a = 0x0000; a < 0x0400; a++)
            lib65816_sim_write8(ctx, a, 0xDB);
        lib65816_sim_write8(ctx, 0x2010, 0xDB);
        ctx->regs.pbr = 0x00;
        ctx->regs.pc  = 0x8000;
        ctx->regs.s   = 0x01F0;
        ctx->cycle_limit = 2000;
        lib65816_sim_run(ctx);

        if (ctx->stop_reason == SIM_STOP_UNKNOWN_OPCODE) {
            if (!undecodable) first_bad = op;
            undecodable++;
        }
        lib65816_sim_destroy(ctx);
    }

    CHECK("all 47 decode (none stops on UNKNOWN_OPCODE)",
          undecodable == 0, "%d still undecodable, first $%02X",
          undecodable, first_bad);
}

/* `LDA dp,X` and `STA dp,X` are worth asserting on VALUE, not just on decode:
 * a case that decodes and computes the wrong address is the failure mode this
 * whole phase is about. */
static void test_dp_indexed_values(void)
{
    printf("SIM-01: dp,X addressing computes the right address\n");
    sim_context_t *ctx = lib65816_sim_create();
    static const uint8_t code[] = {
        0xA2, 0x04,             /* LDX #$04        */
        0xB5, 0x10,             /* LDA $10,X  -> $0014 */
        0x95, 0x20,             /* STA $20,X  -> $0024 */
        0xDB                    /* STP             */
    };
    lib65816_sim_load(ctx, 0x8000, code, sizeof(code));
    lib65816_sim_write8(ctx, 0x0014, 0x5A);
    ctx->regs.e = true;                       /* 8-bit A and X */
    ctx->regs.p |= (CPU_FLAG_M | CPU_FLAG_X);
    ctx->regs.pbr = 0x00;
    ctx->regs.pc  = 0x8000;
    ctx->regs.s   = 0x01F0;
    ctx->cycle_limit = 2000;
    lib65816_sim_run(ctx);

    CHECK("LDA $10,X with X=4 reads $0014",
          (ctx->regs.a & 0xFF) == 0x5A, "A=$%02X (want $5A)", ctx->regs.a & 0xFF);
    CHECK("STA $20,X with X=4 writes $0024",
          lib65816_sim_read8(ctx, 0x0024) == 0x5A, "[$0024]=$%02X (want $5A)",
          lib65816_sim_read8(ctx, 0x0024));
    lib65816_sim_destroy(ctx);
}

/* --------------------------------------------------------------------------
 * SIM-06.  Cycle counts must include the datasheet's conditional penalties.
 *
 * The simulator counted from a per-opcode constant with no adjustment for
 * operand width, page crossing or direct-page alignment, so every one of these
 * probes came out low.  The base table is right for 8-bit emulation mode --
 * which is exactly what `test_cycles` exercises, and why this went unnoticed
 * for so long.
 *
 * A failure means any `--cycles` figure the assembler reports, and any timing
 * claim resting on it, is understated wherever 16-bit widths, indexing or page
 * crossings occur -- which is most real code.
 *
 * These cases are measured one instruction at a time: set up the mode, then
 * time the single instruction under test.
 * -------------------------------------------------------------------------- */
static int cycles_of(const uint8_t *setup, size_t nsetup,
                     const uint8_t *insn, size_t ninsn, uint16_t dp)
{
    sim_context_t *ctx = lib65816_sim_create();
    uint8_t prog[32];
    size_t n = 0;
    for (size_t i = 0; i < nsetup; i++) prog[n++] = setup[i];
    size_t at = n;
    for (size_t i = 0; i < ninsn; i++) prog[n++] = insn[i];
    prog[n++] = 0xDB;                              /* STP */
    lib65816_sim_load(ctx, 0x8000, prog, n);
    ctx->regs.pbr = 0x00;
    ctx->regs.pc  = 0x8000;
    ctx->regs.s   = 0x01F0;
    ctx->cycle_limit = 5000;

    /* Run the setup, then time exactly one instruction. */
    while (ctx->regs.pc < 0x8000 + at && !ctx->regs.stopped)
        lib65816_sim_step(ctx);
    ctx->regs.dp = dp;
    uint64_t before = ctx->cycles;
    lib65816_sim_step(ctx);
    int c = (int)(ctx->cycles - before);
    lib65816_sim_destroy(ctx);
    return c;
}

/* CLC/XCE -> native, then REP #$30 for 16-bit A and X. */
static const uint8_t NATIVE16[] = { 0x18, 0xFB, 0xC2, 0x30 };

static void test_cycle_penalties(void)
{
    printf("SIM-06: cycle counts include the datasheet penalties\n");

    struct { const char *label; const uint8_t insn[6]; size_t n; int want; uint16_t dp; }
    cases[] = {
        { "LDA #imm with M=0 costs 3",        { 0xA9, 0x34, 0x12 },       3, 3, 0x0000 },
        { "LDA abs with M=0 costs 5",         { 0xAD, 0x00, 0x30 },       3, 5, 0x0000 },
        { "PHA with M=0 costs 4",             { 0x48 },                   1, 4, 0x0000 },
        { "INC abs with M=0 costs 8",         { 0xEE, 0x00, 0x30 },       3, 8, 0x0000 },
        { "ASL abs,X with M=0 costs 9",       { 0x1E, 0x00, 0x30 },       3, 9, 0x0000 },
        { "LDA abs,X with M=0,X=0 costs 6",   { 0xBD, 0x00, 0x30 },       3, 6, 0x0000 },
        /* base 3, +1 for the 16-bit operand, +1 for DL!=0.  The audit quoted 4
           for this probe because it measured the 8-bit case; the penalties
           compose, so under REP #$30 the right answer is 5. */
        { "LDA dp with DL!=0 and M=0 costs 5", { 0xA5, 0x10 },        2, 5, 0x0080 },
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        int got = cycles_of(NATIVE16, sizeof(NATIVE16),
                            cases[i].insn, cases[i].n, cases[i].dp);
        CHECK(cases[i].label, got == cases[i].want, "got %d, want %d",
              got, cases[i].want);
    }

    /* LOOP-04: table base for RTI is emulation (6); native pulls PBR (+1). */
    {
        sim_context_t *ctx = lib65816_sim_create();
        lib65816_sim_reset(ctx);
        ctx->regs.e = false;
        ctx->regs.p = 0;
        ctx->regs.s = 0x01F0;
        lib65816_sim_write8(ctx, 0x01F1, 0x00);
        lib65816_sim_write8(ctx, 0x01F2, 0x00);
        lib65816_sim_write8(ctx, 0x01F3, 0x20);
        lib65816_sim_write8(ctx, 0x01F4, 0x00);
        lib65816_sim_write8(ctx, 0x1000, 0x40); /* RTI */
        ctx->regs.pc = 0x1000;
        int cyc = lib65816_sim_step(ctx);
        CHECK("RTI native costs 7", cyc == 7, "got %d, want 7", cyc);
        lib65816_sim_destroy(ctx);
    }
}

int main(void)
{
    printf("65816 architectural-state conformance (ledger SIM-01..SIM-06)\n\n");
    test_xce_into_emulation();
    printf("\n");
    test_transfer_widths();
    printf("\n");
    test_rti_truncates_index();
    printf("\n");
    test_emulation_stack_wrap();
    printf("\n");
    test_missing_opcodes_decode();
    printf("\n");
    test_dp_indexed_values();
    printf("\n");
    test_cycle_penalties();
    printf("\n");
    if (failures) {
        printf("FAILED: %d conformance assertion(s)\n", failures);
        return 1;
    }
    printf("PASSED: architectural state matches the W65C816 datasheet\n");
    return 0;
}
