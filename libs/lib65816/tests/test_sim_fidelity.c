/**
 * @file test_sim_fidelity.c
 * @brief W65C816S addressing, stack, decimal and cycle fidelity.  LOOPA-05.
 *
 * WHY THIS FILE EXISTS
 * --------------------
 * The 2026-10-22 closed-loop audit (docs/internal/LOOPAUDIT_2026-10-22.md,
 * findings A04, A13, A14, A34, A35) found that the shared simulator -- which
 * backs tools/sim_runner.c, tools/value_harness.py and asmiigs EMULATE/TIMING
 * -- disagreed with the W65C816S at the edges of the address space: the
 * emulation-mode direct page, the emulation-mode stack page, bank 0's top
 * byte, the 24-bit wrap and the program bank.  None of those edges had a
 * single assertion anywhere in the tree.
 *
 * Every expectation below is derived from the WDC W65C816S datasheet (the
 * March 13, 2024 edition, westerndesigncenter.com/wdc/documentation/
 * w65c816s.pdf), and the section is named next to the case.  They are NOT
 * derived from this simulator's output, and not from the paired GSSquared
 * core either: where the two cores disagree, the datasheet decides.
 *
 * Each case sets the CPU state directly, steps ONE instruction (or a stated
 * short sequence) and checks exact register / memory / cycle values.
 */

#include "lib65816_sim.h"
#include "lib65816_cpu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;
static int checks = 0;

#define CHECK(label, cond, fmt, ...) do {                                   \
    checks++;                                                               \
    if (cond) {                                                             \
        printf("  PASS  %s\n", (label));                                    \
    } else {                                                                \
        printf("  FAIL  %s -- " fmt "\n", (label), __VA_ARGS__);            \
        failures++;                                                         \
    }                                                                       \
} while (0)

#define CODE_AT 0x1000u

/* A CPU in a stated mode with the program at $00:1000.  `e` selects
 * emulation mode; `p` is the status register (M and X are forced to 1 by
 * the caller's choice of p when e=1, exactly as silicon holds them). */
static sim_context_t *mk(bool e, uint8_t p, uint16_t s)
{
    sim_context_t *c = lib65816_sim_create();
    c->regs.e = e;
    c->regs.p = p;
    c->regs.s = s;
    c->regs.pc = (uint16_t)CODE_AT;
    c->regs.pbr = 0;
    c->regs.dbr = 0;
    c->regs.dp = 0;
    c->regs.a = c->regs.x = c->regs.y = 0;
    c->regs.stopped = false;
    c->stop_reason = SIM_STOP_NONE;
    c->cycle_limit = 0;
    return c;
}

static void code(sim_context_t *c, const uint8_t *b, size_t n)
{
    for (size_t i = 0; i < n; i++)
        lib65816_sim_write8(c, CODE_AT + (uint32_t)i, b[i]);
}

static void poke(sim_context_t *c, uint32_t a, uint8_t v) { lib65816_sim_write8(c, a, v); }
static uint8_t peek(sim_context_t *c, uint32_t a) { return lib65816_sim_read8(c, a); }

/* ===========================================================================
 * A04.  Emulation-mode direct page wraps within its page when DL = 0.
 *
 * Datasheet 7.2.1: "When in the Emulation mode and DL equals zero, the direct
 * addressing range is 000000 to 0000FF, except for [Direct] and [Direct],Y
 * addressing modes and the PEI instruction which will increment from 0000FE
 * or 0000FF into the Stack area."  7.2.2: with DH != 0 and DL = 0 the range
 * is 00DH00 to 00DHFF, same exceptions.  7.2.3: with DL != 0 the range is the
 * whole of bank 0.
 *
 * So with E=1, D=$0000, X=$20, `LDA $F0,X` reads $0010, not $0110; the high
 * byte of a (dp)/(dp),Y/(dp,X) pointer read at offset $FF comes from offset
 * $00 of the same page.  A failure means every 6502 binary that relies on
 * zero-page wrap (very common -- `LDA $F0,X` with X>=$10 is idiomatic) reads
 * the stack page instead, and asmiigs `EMULATE VERIFY` blesses that value.
 * =========================================================================== */

/* The ALU family encoded by opcode & 0xE0, and an accumulator value that
 * makes the operation's result equal the operand's value ($5A) -- or, for
 * CMP and SBC, equal zero only when the operand is $5A. */
static void alu_setup(sim_context_t *c, uint8_t opc)
{
    switch (opc & 0xE0) {
        case 0x00: c->regs.a = 0x00; break;                 /* ORA */
        case 0x20: c->regs.a = 0xFF; break;                 /* AND */
        case 0x40: c->regs.a = 0x00; break;                 /* EOR */
        case 0x60: c->regs.a = 0x00; c->regs.p &= ~CPU_FLAG_C; break; /* ADC */
        case 0x80: c->regs.a = 0x5A; break;                 /* STA */
        case 0xA0: c->regs.a = 0x00; break;                 /* LDA */
        case 0xC0: c->regs.a = 0x5A; break;                 /* CMP */
        case 0xE0: c->regs.a = 0x5A; c->regs.p |= CPU_FLAG_C; break; /* SBC */
    }
}

/* Did the ALU op consume $5A (the correct operand) rather than $11? */
static bool alu_saw_5a(sim_context_t *c, uint8_t opc, uint32_t target)
{
    switch (opc & 0xE0) {
        case 0x80: return peek(c, target) == 0x5A;
        case 0xC0: return (c->regs.p & CPU_FLAG_Z) != 0;
        case 0xE0: return (c->regs.a & 0xFF) == 0x00;
        default:   return (c->regs.a & 0xFF) == 0x5A;
    }
}

static void test_a04_emulation_dp_wrap(void)
{
    char label[128];
    printf("A04: emulation-mode direct page wraps in its page when DL=0 (7.2)\n");

    /* dp,X for the eight ALU families: E=1, D=0, X=$20, operand $F0.
     * $0010 holds the right value, $0110 the wrong one. */
    static const uint8_t dpx_ops[] = { 0x15, 0x35, 0x55, 0x75, 0x95, 0xB5, 0xD5, 0xF5 };
    for (size_t i = 0; i < sizeof dpx_ops; i++) {
        uint8_t opc = dpx_ops[i];
        sim_context_t *c = mk(true, 0x34, 0x01FF);
        uint8_t b[] = { opc, 0xF0 };
        code(c, b, sizeof b);
        c->regs.x = 0x20;
        alu_setup(c, opc);
        if ((opc & 0xE0) != 0x80) { poke(c, 0x0010, 0x5A); poke(c, 0x0110, 0x11); }
        else                      { poke(c, 0x0010, 0x00); poke(c, 0x0110, 0x11); }
        lib65816_sim_step(c);
        snprintf(label, sizeof label, "E D=0 $%02X $F0,X X=$20 uses $0010", opc);
        CHECK(label, alu_saw_5a(c, opc, 0x0010) && peek(c, 0x0110) == 0x11,
              "A=$%02X P=$%02X [$0010]=$%02X [$0110]=$%02X",
              c->regs.a & 0xFF, c->regs.p, peek(c, 0x0010), peek(c, 0x0110));
        lib65816_sim_destroy(c);
    }

    /* (dp,X) for the eight families: pointer at $0010/$0011 -> $1234 ($5A);
     * the unwrapped pointer at $0110/$0111 -> $5678 ($11). */
    static const uint8_t dpxi_ops[] = { 0x01, 0x21, 0x41, 0x61, 0x81, 0xA1, 0xC1, 0xE1 };
    for (size_t i = 0; i < sizeof dpxi_ops; i++) {
        uint8_t opc = dpxi_ops[i];
        sim_context_t *c = mk(true, 0x34, 0x01FF);
        uint8_t b[] = { opc, 0xF0 };
        code(c, b, sizeof b);
        c->regs.x = 0x20;
        alu_setup(c, opc);
        poke(c, 0x0010, 0x34); poke(c, 0x0011, 0x12);
        poke(c, 0x0110, 0x78); poke(c, 0x0111, 0x56);
        poke(c, 0x1234, (opc & 0xE0) == 0x80 ? 0x00 : 0x5A);
        poke(c, 0x5678, 0x11);
        lib65816_sim_step(c);
        snprintf(label, sizeof label, "E D=0 $%02X ($F0,X) X=$20 pointer from $0010", opc);
        CHECK(label, alu_saw_5a(c, opc, 0x1234) && peek(c, 0x5678) == 0x11,
              "A=$%02X P=$%02X [$1234]=$%02X [$5678]=$%02X",
              c->regs.a & 0xFF, c->regs.p, peek(c, 0x1234), peek(c, 0x5678));
        lib65816_sim_destroy(c);
    }

    /* (dp) and (dp),Y with the pointer at $FF: low byte $00FF, high byte from
     * $0000 (same page), not $0100.  Y=0 for the (dp),Y forms. */
    static const uint8_t ind_ops[] = {
        0x12, 0x32, 0x52, 0x72, 0x92, 0xB2, 0xD2, 0xF2,     /* (dp)   */
        0x11, 0x31, 0x51, 0x71, 0x91, 0xB1, 0xD1, 0xF1      /* (dp),Y */
    };
    for (size_t i = 0; i < sizeof ind_ops; i++) {
        uint8_t opc = ind_ops[i];
        sim_context_t *c = mk(true, 0x34, 0x01FF);
        uint8_t b[] = { opc, 0xFF };
        code(c, b, sizeof b);
        alu_setup(c, opc);
        poke(c, 0x00FF, 0x34); poke(c, 0x0000, 0x12); poke(c, 0x0100, 0x56);
        poke(c, 0x1234, (opc & 0xE0) == 0x80 ? 0x00 : 0x5A);
        poke(c, 0x5634, 0x11);
        lib65816_sim_step(c);
        snprintf(label, sizeof label, "E D=0 $%02X pointer at $FF takes its high byte from $0000", opc);
        CHECK(label, alu_saw_5a(c, opc, 0x1234) && peek(c, 0x5634) == 0x11,
              "A=$%02X P=$%02X [$1234]=$%02X [$5634]=$%02X",
              c->regs.a & 0xFF, c->regs.p, peek(c, 0x1234), peek(c, 0x5634));
        lib65816_sim_destroy(c);
    }

    /* Index loads/stores and read-modify-write through dp,X / dp,Y. */
    {
        sim_context_t *c = mk(true, 0x34, 0x01FF);
        uint8_t b[] = { 0xB6, 0xF0 };                   /* LDX $F0,Y */
        code(c, b, sizeof b); c->regs.y = 0x20;
        poke(c, 0x0010, 0x5A); poke(c, 0x0110, 0x11);
        lib65816_sim_step(c);
        CHECK("E D=0 LDX $F0,Y Y=$20 reads $0010", (c->regs.x & 0xFFFF) == 0x5A,
              "X=$%04X", c->regs.x & 0xFFFF);
        lib65816_sim_destroy(c);
    }
    {
        sim_context_t *c = mk(true, 0x34, 0x01FF);
        uint8_t b[] = { 0xB4, 0xF0 };                   /* LDY $F0,X */
        code(c, b, sizeof b); c->regs.x = 0x20;
        poke(c, 0x0010, 0x5A); poke(c, 0x0110, 0x11);
        lib65816_sim_step(c);
        CHECK("E D=0 LDY $F0,X X=$20 reads $0010", (c->regs.y & 0xFFFF) == 0x5A,
              "Y=$%04X", c->regs.y & 0xFFFF);
        lib65816_sim_destroy(c);
    }
    {
        sim_context_t *c = mk(true, 0x34, 0x01FF);
        uint8_t b[] = { 0x96, 0xF0 };                   /* STX $F0,Y */
        code(c, b, sizeof b); c->regs.y = 0x20; c->regs.x = 0x5A;
        poke(c, 0x0110, 0x11);
        lib65816_sim_step(c);
        CHECK("E D=0 STX $F0,Y Y=$20 writes $0010",
              peek(c, 0x0010) == 0x5A && peek(c, 0x0110) == 0x11,
              "[$0010]=$%02X [$0110]=$%02X", peek(c, 0x0010), peek(c, 0x0110));
        lib65816_sim_destroy(c);
    }
    {
        sim_context_t *c = mk(true, 0x34, 0x01FF);
        uint8_t b[] = { 0x94, 0xF0 };                   /* STY $F0,X */
        code(c, b, sizeof b); c->regs.x = 0x20; c->regs.y = 0x5A;
        poke(c, 0x0110, 0x11);
        lib65816_sim_step(c);
        CHECK("E D=0 STY $F0,X X=$20 writes $0010",
              peek(c, 0x0010) == 0x5A && peek(c, 0x0110) == 0x11,
              "[$0010]=$%02X [$0110]=$%02X", peek(c, 0x0010), peek(c, 0x0110));
        lib65816_sim_destroy(c);
    }
    {
        sim_context_t *c = mk(true, 0x34, 0x01FF);
        uint8_t b[] = { 0x74, 0xF0 };                   /* STZ $F0,X */
        code(c, b, sizeof b); c->regs.x = 0x20;
        poke(c, 0x0010, 0x5A); poke(c, 0x0110, 0x11);
        lib65816_sim_step(c);
        CHECK("E D=0 STZ $F0,X X=$20 clears $0010",
              peek(c, 0x0010) == 0x00 && peek(c, 0x0110) == 0x11,
              "[$0010]=$%02X [$0110]=$%02X", peek(c, 0x0010), peek(c, 0x0110));
        lib65816_sim_destroy(c);
    }
    {
        sim_context_t *c = mk(true, 0x34, 0x01FF);
        uint8_t b[] = { 0x34, 0xF0 };                   /* BIT $F0,X */
        code(c, b, sizeof b); c->regs.x = 0x20; c->regs.a = 0x00;
        poke(c, 0x0010, 0x5A); poke(c, 0x0110, 0x11);   /* $5A: V=1; $11: V=0 */
        lib65816_sim_step(c);
        CHECK("E D=0 BIT $F0,X X=$20 tests $0010 (V from bit 6 of $5A)",
              (c->regs.p & CPU_FLAG_V) != 0, "P=$%02X", c->regs.p);
        lib65816_sim_destroy(c);
    }
    /* RMW dp,X: INC DEC ASL LSR ROL ROR, carry clear.  $0010=$5A. */
    {
        static const struct { uint8_t opc; uint8_t want; const char *name; } rmw[] = {
            { 0xF6, 0x5B, "INC" }, { 0xD6, 0x59, "DEC" }, { 0x16, 0xB4, "ASL" },
            { 0x56, 0x2D, "LSR" }, { 0x36, 0xB4, "ROL" }, { 0x76, 0x2D, "ROR" },
        };
        for (size_t i = 0; i < sizeof rmw / sizeof rmw[0]; i++) {
            sim_context_t *c = mk(true, 0x34, 0x01FF);
            uint8_t b[] = { rmw[i].opc, 0xF0 };
            code(c, b, sizeof b); c->regs.x = 0x20;
            poke(c, 0x0010, 0x5A); poke(c, 0x0110, 0x11);
            lib65816_sim_step(c);
            snprintf(label, sizeof label, "E D=0 %s $F0,X X=$20 modifies $0010", rmw[i].name);
            CHECK(label, peek(c, 0x0010) == rmw[i].want && peek(c, 0x0110) == 0x11,
                  "[$0010]=$%02X (want $%02X) [$0110]=$%02X",
                  peek(c, 0x0010), rmw[i].want, peek(c, 0x0110));
            lib65816_sim_destroy(c);
        }
    }

    /* 7.2.2: DH != 0, DL = 0 -> the wrap is within page DH. */
    {
        sim_context_t *c = mk(true, 0x34, 0x01FF);
        uint8_t b[] = { 0xB5, 0xF0 };
        code(c, b, sizeof b); c->regs.x = 0x20; c->regs.dp = 0x0300;
        poke(c, 0x0310, 0x5A); poke(c, 0x0410, 0x11);
        lib65816_sim_step(c);
        CHECK("E D=$0300 LDA $F0,X X=$20 reads $0310 (7.2.2)",
              (c->regs.a & 0xFF) == 0x5A, "A=$%02X", c->regs.a & 0xFF);
        lib65816_sim_destroy(c);
    }
    /* 7.2.3: DL != 0 -> no page wrap; the whole of bank 0 is addressable. */
    {
        sim_context_t *c = mk(true, 0x34, 0x01FF);
        uint8_t b[] = { 0xB5, 0xF0 };
        code(c, b, sizeof b); c->regs.x = 0x20; c->regs.dp = 0x0001;
        poke(c, 0x0111, 0x5A); poke(c, 0x0011, 0x11);
        lib65816_sim_step(c);
        CHECK("E D=$0001 LDA $F0,X X=$20 reads $0111 (7.2.3, no wrap)",
              (c->regs.a & 0xFF) == 0x5A, "A=$%02X", c->regs.a & 0xFF);
        lib65816_sim_destroy(c);
    }
    /* Native mode never page-wraps (7.2.1 first sentence). */
    {
        sim_context_t *c = mk(false, 0x30, 0x01FF);
        uint8_t b[] = { 0xB5, 0xF0 };
        code(c, b, sizeof b); c->regs.x = 0x20;
        poke(c, 0x0110, 0x5A); poke(c, 0x0010, 0x11);
        lib65816_sim_step(c);
        CHECK("native D=0 LDA $F0,X X=$20 reads $0110 (no page wrap)",
              (c->regs.a & 0xFF) == 0x5A, "A=$%02X", c->regs.a & 0xFF);
        lib65816_sim_destroy(c);
    }
    /* The 7.2.1 exceptions: [dp] and PEI increment from $FE/$FF into the
     * stack page even with E=1, DL=0.  These must NOT wrap. */
    {
        sim_context_t *c = mk(true, 0x34, 0x01FF);
        uint8_t b[] = { 0xA7, 0xFE };                   /* LDA [$FE] */
        code(c, b, sizeof b);
        poke(c, 0x00FE, 0x34); poke(c, 0x00FF, 0x12); poke(c, 0x0100, 0x02);
        poke(c, 0x0000, 0x00);
        poke(c, 0x021234, 0x5A); poke(c, 0x001234, 0x11);
        lib65816_sim_step(c);
        CHECK("E D=0 LDA [$FE] takes its bank byte from $0100 (7.2.1 exception)",
              (c->regs.a & 0xFF) == 0x5A, "A=$%02X", c->regs.a & 0xFF);
        lib65816_sim_destroy(c);
    }
    {
        sim_context_t *c = mk(true, 0x34, 0x01F0);
        uint8_t b[] = { 0xD4, 0xFF };                   /* PEI ($FF) */
        code(c, b, sizeof b);
        poke(c, 0x00FF, 0x34); poke(c, 0x0100, 0x12); poke(c, 0x0000, 0x99);
        lib65816_sim_step(c);
        CHECK("E D=0 PEI ($FF) reads $00FF/$0100 (7.2.1 exception)",
              peek(c, 0x01F0) == 0x12 && peek(c, 0x01EF) == 0x34,
              "[$01F0]=$%02X [$01EF]=$%02X", peek(c, 0x01F0), peek(c, 0x01EF));
        lib65816_sim_destroy(c);
    }
}

/* ===========================================================================
 * A13.  Emulation-mode stack page and the forced M/X bits.
 *
 * Datasheet 7.1: "In the Emulation mode, the Stack address range is 000100
 * to 0001FF.  The following opcodes and addressing modes will increment or
 * decrement beyond this range when accessing two or three bytes: JSL, JSR
 * (a,x), PEA, PEI, PER, PHD, PLD, RTL".  Every other stack access -- the
 * 6502 set: PHA PLA PHP PLP PHX PLX PHY PLY JSR RTS RTI -- stays in page 1.
 *
 * Datasheet 2.8: "The M and X flags are always equal to one in Emulation
 * mode."  7.8.3.1: "The REP and SEP instructions cannot modify the M and X
 * bits when in the Emulation mode."  A PLP or RTI that pulls M=X=0 in
 * emulation mode therefore leaves them 1, and an XCE to native afterwards
 * enters native mode with 8-bit A and X (7.10: leaving emulation changes no
 * other bit).  A failure here means a pull reads the wrong page, a return
 * lands at the wrong PC, or native code after XCE is decoded at the wrong
 * width -- the instruction stream desynchronises silently.
 * =========================================================================== */
static void test_a13_emulation_stack(void)
{
    printf("A13: emulation-mode stack page and forced M/X (7.1, 2.8, 7.8.3.1)\n");

    /* RTI at S=$01FE: P from $01FF, PCL from $0100, PCH from $0101. */
    {
        sim_context_t *c = mk(true, 0x34, 0x01FE);
        uint8_t b[] = { 0x40 };
        code(c, b, sizeof b);
        poke(c, 0x01FF, 0x00);                          /* pulled P: M=X=0 */
        poke(c, 0x0100, 0x34); poke(c, 0x0101, 0x12);
        poke(c, 0x0200, 0xCD); poke(c, 0x0201, 0xAB);
        lib65816_sim_step(c);
        CHECK("E RTI at S=$01FE returns to $1234 (pulls wrap in page 1)",
              c->regs.pc == 0x1234 && (c->regs.s & 0xFFFF) == 0x0101,
              "PC=$%04X S=$%04X", c->regs.pc, c->regs.s & 0xFFFF);
        CHECK("E RTI pulling P=$00 leaves M=X=1 (P=$30)", c->regs.p == 0x30,
              "P=$%02X", c->regs.p);
        lib65816_sim_destroy(c);
    }
    /* PLP at S=$01FF reads $0100. */
    {
        sim_context_t *c = mk(true, 0x34, 0x01FF);
        uint8_t b[] = { 0x28 };
        code(c, b, sizeof b);
        poke(c, 0x0100, 0x03); poke(c, 0x0200, 0xC0);
        lib65816_sim_step(c);
        CHECK("E PLP at S=$01FF pulls $03 from $0100 -> P=$33 (M/X forced)",
              c->regs.p == 0x33 && (c->regs.s & 0xFFFF) == 0x0100,
              "P=$%02X S=$%04X", c->regs.p, c->regs.s & 0xFFFF);
        lib65816_sim_destroy(c);
    }
    /* PLX / PLY at S=$01FF read $0100. */
    {
        static const uint8_t ops[] = { 0xFA, 0x7A };
        for (size_t i = 0; i < 2; i++) {
            sim_context_t *c = mk(true, 0x34, 0x01FF);
            uint8_t b[] = { ops[i] };
            code(c, b, sizeof b);
            poke(c, 0x0100, 0x77); poke(c, 0x0200, 0x99);
            lib65816_sim_step(c);
            uint32_t r = (i == 0 ? c->regs.x : c->regs.y) & 0xFFFF;
            CHECK(i == 0 ? "E PLX at S=$01FF reads $0100 -> X=$77"
                         : "E PLY at S=$01FF reads $0100 -> Y=$77",
                  r == 0x77 && (c->regs.s & 0xFFFF) == 0x0100,
                  "reg=$%04X S=$%04X", r, c->regs.s & 0xFFFF);
            lib65816_sim_destroy(c);
        }
    }
    /* PHX / PHY / PHP at S=$0100 write $0100 and wrap S to $01FF. */
    {
        static const uint8_t ops[] = { 0xDA, 0x5A, 0x08 };
        static const char *names[] = { "PHX", "PHY", "PHP" };
        for (size_t i = 0; i < 3; i++) {
            sim_context_t *c = mk(true, 0x34, 0x0100);
            uint8_t b[] = { ops[i], ops[i] };
            code(c, b, sizeof b);
            c->regs.x = 0x5A; c->regs.y = 0x5A;
            lib65816_sim_step(c);
            lib65816_sim_step(c);
            uint8_t want = (i == 2) ? 0x34 : 0x5A;
            char label[96];
            snprintf(label, sizeof label,
                     "E %s twice from S=$0100 writes $0100 then $01FF", names[i]);
            CHECK(label, peek(c, 0x0100) == want && peek(c, 0x01FF) == want &&
                         peek(c, 0x00FF) == 0x00 && (c->regs.s & 0xFFFF) == 0x01FE,
                  "[$0100]=$%02X [$01FF]=$%02X [$00FF]=$%02X S=$%04X",
                  peek(c, 0x0100), peek(c, 0x01FF), peek(c, 0x00FF),
                  c->regs.s & 0xFFFF);
            lib65816_sim_destroy(c);
        }
    }
    /* JSR (a,x) is in the 7.1 list: it does NOT wrap.  S=$0100: PCH to
     * $0100, PCL to $00FF, and S is then held in page 1 as $01FE. */
    {
        sim_context_t *c = mk(true, 0x34, 0x0100);
        uint8_t b[] = { 0xFC, 0x00, 0x30 };
        code(c, b, sizeof b);
        poke(c, 0x3000, 0x00); poke(c, 0x3001, 0x20);
        poke(c, 0x00FF, 0xEE); poke(c, 0x01FF, 0xEE);
        lib65816_sim_step(c);
        CHECK("E JSR ($3000,X) at S=$0100 pushes $10 to $0100 and $02 to $00FF",
              peek(c, 0x0100) == 0x10 && peek(c, 0x00FF) == 0x02 &&
              peek(c, 0x01FF) == 0xEE && (c->regs.s & 0xFFFF) == 0x01FE &&
              c->regs.pc == 0x2000,
              "[$0100]=$%02X [$00FF]=$%02X [$01FF]=$%02X S=$%04X PC=$%04X",
              peek(c, 0x0100), peek(c, 0x00FF), peek(c, 0x01FF),
              c->regs.s & 0xFFFF, c->regs.pc);
        lib65816_sim_destroy(c);
    }
    /* REP #$30 cannot clear M/X in emulation mode (7.8.3.1); PHP then pushes
     * them set. */
    {
        sim_context_t *c = mk(true, 0x34, 0x01FF);
        uint8_t b[] = { 0xC2, 0x30, 0x08 };             /* REP #$30 ; PHP */
        code(c, b, sizeof b);
        lib65816_sim_step(c);
        CHECK("E REP #$30 leaves P=$34", c->regs.p == 0x34, "P=$%02X", c->regs.p);
        lib65816_sim_step(c);
        CHECK("E REP #$30 ; PHP pushes $34", peek(c, 0x01FF) == 0x34,
              "[$01FF]=$%02X", peek(c, 0x01FF));
        lib65816_sim_destroy(c);
    }
    /* REP #$30 ; CLC ; XCE ; LDA #$12 ; NOP -- after XCE the CPU is native
     * with M=X=1 still set, so LDA #$12 is two bytes and the NOP executes. */
    {
        sim_context_t *c = mk(true, 0x30, 0x01FF);
        uint8_t b[] = { 0xC2, 0x30, 0x18, 0xFB, 0xA9, 0x12, 0xEA, 0xDB };
        code(c, b, sizeof b);
        for (int i = 0; i < 4; i++) lib65816_sim_step(c);
        CHECK("E REP #$30;CLC;XCE;LDA #$12 -> native, P=$31, A=$0012, PC=$1006",
              !c->regs.e && c->regs.p == 0x31 && (c->regs.a & 0xFFFF) == 0x0012 &&
              c->regs.pc == 0x1006,
              "E=%d P=$%02X A=$%04X PC=$%04X", (int)c->regs.e, c->regs.p,
              c->regs.a & 0xFFFF, c->regs.pc);
        lib65816_sim_destroy(c);
    }
    /* PLP $C0 ; CLC ; XCE -- the pulled M=X=0 never reaches P, so native
     * mode is entered with P=$F1 (N V M X set, carry from the old E). */
    {
        sim_context_t *c = mk(true, 0x34, 0x01FE);
        uint8_t b[] = { 0x28, 0x18, 0xFB };
        code(c, b, sizeof b);
        poke(c, 0x01FF, 0xC0);
        for (int i = 0; i < 3; i++) lib65816_sim_step(c);
        CHECK("E PLP($C0);CLC;XCE -> native with P=$F1",
              !c->regs.e && c->regs.p == 0xF1,
              "E=%d P=$%02X", (int)c->regs.e, c->regs.p);
        lib65816_sim_destroy(c);
    }
    /* Guards: the 7.1 list really does leave page 1 (already correct). */
    {
        sim_context_t *c = mk(true, 0x34, 0x0100);
        uint8_t b[] = { 0xF4, 0x34, 0x12 };             /* PEA $1234 */
        code(c, b, sizeof b);
        lib65816_sim_step(c);
        CHECK("E PEA at S=$0100 writes $12 to $0100 and $34 to $00FF (7.1)",
              peek(c, 0x0100) == 0x12 && peek(c, 0x00FF) == 0x34 &&
              (c->regs.s & 0xFFFF) == 0x01FE,
              "[$0100]=$%02X [$00FF]=$%02X S=$%04X",
              peek(c, 0x0100), peek(c, 0x00FF), c->regs.s & 0xFFFF);
        lib65816_sim_destroy(c);
    }
    /* Native PLP/REP may clear M and X (the force is emulation-only). */
    {
        sim_context_t *c = mk(false, 0x34, 0x01FF);
        uint8_t b[] = { 0xC2, 0x30 };
        code(c, b, sizeof b);
        lib65816_sim_step(c);
        CHECK("native REP #$30 clears M and X (P=$04)", c->regs.p == 0x04,
              "P=$%02X", c->regs.p);
        lib65816_sim_destroy(c);
    }
}

/* ===========================================================================
 * A14.  Stack-relative ADC/SBC honour decimal mode.
 *
 * Decimal mode is a property of ADC and SBC, not of an addressing mode:
 * every ADC/SBC opcode adds/subtracts in BCD when D=1.  $63/$E3 (d,s) did
 * binary arithmetic unconditionally.  The checks pin A and C only; the
 * decimal V rule is pinned separately, by A33 below.
 * =========================================================================== */
static void a14_case(const char *label, uint8_t opc, bool m16, bool carry,
                     uint16_t a, uint16_t operand, uint16_t want_a, bool want_c)
{
    /* Native, D=1.  S=$01F0; d,s operand $01 -> $01F1.  For (d,s),Y the
     * pointer at $01F1 is $3000 and Y=0, so the operand lives at $3000. */
    uint8_t p = (uint8_t)(CPU_FLAG_D | CPU_FLAG_X | (m16 ? 0 : CPU_FLAG_M) |
                          (carry ? CPU_FLAG_C : 0));
    sim_context_t *c = mk(false, p, 0x01F0);
    uint8_t b[] = { opc, 0x01 };
    code(c, b, sizeof b);
    c->regs.a = a;
    bool indirect = (opc & 0x10) != 0;
    uint32_t at = indirect ? 0x3000u : 0x01F1u;
    if (indirect) { poke(c, 0x01F1, 0x00); poke(c, 0x01F2, 0x30); }
    poke(c, at, (uint8_t)(operand & 0xFF));
    poke(c, at + 1, (uint8_t)(operand >> 8));
    lib65816_sim_step(c);
    uint16_t got = (uint16_t)(c->regs.a & (m16 ? 0xFFFF : 0xFF));
    bool got_c = (c->regs.p & CPU_FLAG_C) != 0;
    CHECK(label, got == want_a && got_c == want_c,
          "A=$%04X C=%d (want A=$%04X C=%d)", got, (int)got_c, want_a, (int)want_c);
    lib65816_sim_destroy(c);
}

static void test_a14_stack_relative_decimal(void)
{
    printf("A14: ADC/SBC stack-relative in decimal mode\n");
    a14_case("D=1 ADC $01,S  m8  $09+$01      = $10",   0x63, false, false, 0x09,   0x01,   0x10,   false);
    a14_case("D=1 SBC $01,S  m8  $10-$01      = $09",   0xE3, false, true,  0x10,   0x01,   0x09,   true);
    a14_case("D=1 ADC $01,S  m8  $99+$01      = $00 C", 0x63, false, false, 0x99,   0x01,   0x00,   true);
    a14_case("D=1 SBC $01,S  m8  $00-$01      = $99 !C",0xE3, false, true,  0x00,   0x01,   0x99,   false);
    a14_case("D=1 ADC $01,S  m16 $0999+$0001  = $1000", 0x63, true,  false, 0x0999, 0x0001, 0x1000, false);
    a14_case("D=1 SBC $01,S  m16 $1000-$0001  = $0999", 0xE3, true,  true,  0x1000, 0x0001, 0x0999, true);
    /* (d,s),Y already routed through the decimal-aware ALU: guards. */
    a14_case("D=1 ADC ($01,S),Y m8 $09+$01    = $10",   0x73, false, false, 0x09,   0x01,   0x10,   false);
    a14_case("D=1 SBC ($01,S),Y m8 $10-$01    = $09",   0xF3, false, true,  0x10,   0x01,   0x09,   true);
    a14_case("D=1 ADC ($01,S),Y m16 $0999+1   = $1000", 0x73, true,  false, 0x0999, 0x0001, 0x1000, false);
    /* CMP is never decimal: $10 vs $01 -> C=1, A unchanged. */
    a14_case("D=1 CMP $01,S  m8  binary compare",       0xC3, false, false, 0x10,   0x01,   0x10,   true);
}

/* ===========================================================================
 * A33.  Decimal-mode ADC takes V from the intermediate result.
 *
 * The W65C816S adds BCD one nibble at a time, adjusting each digit before
 * the next is added, and V is the signed overflow of the sum as it stands
 * after every digit but the TOP one has been adjusted -- bsnes
 * algorithmADC8/ADC16, whose decimal path is validated against hardware
 * test ROMs.  GSSquared, the closed-loop emulator, implements the same rule.
 * lib65816 took V from the plain binary sum, which only agrees on the vector
 * SIM-05 was accepted on (79+79): on 79+00+C the intermediate is $80, a
 * positive-plus-positive overflow, and the binary sum $7A is not.  Recorded
 * against GSSquared (audit A33): ADC8 79+00+C -> P=$F8 (N V M X D),
 * ADC16 7999+0000+C -> P=$C8.  A result, C, N and Z were already correct
 * for every input; SBC's V already matched the chain for every 8-bit input
 * and a 400k-sample 16-bit set, so SBC appears here only as a guard.
 * =========================================================================== */
static void a33_case(const char *label, bool sbc, bool m16, bool carry,
                     uint16_t a, uint16_t operand, uint16_t want_a,
                     bool want_c, bool want_v, bool want_n)
{
    uint8_t p = (uint8_t)(CPU_FLAG_D | CPU_FLAG_X | (m16 ? 0 : CPU_FLAG_M) |
                          (carry ? CPU_FLAG_C : 0));
    sim_context_t *c = mk(false, p, 0x01F0);
    uint8_t b[] = { sbc ? 0xE9 : 0x69, (uint8_t)(operand & 0xFF),
                    (uint8_t)(operand >> 8) };
    code(c, b, m16 ? 3 : 2);
    c->regs.a = a;
    lib65816_sim_step(c);
    uint16_t got = (uint16_t)(c->regs.a & (m16 ? 0xFFFF : 0xFF));
    bool got_c = (c->regs.p & CPU_FLAG_C) != 0;
    bool got_v = (c->regs.p & CPU_FLAG_V) != 0;
    bool got_n = (c->regs.p & CPU_FLAG_N) != 0;
    CHECK(label, got == want_a && got_c == want_c && got_v == want_v &&
                 got_n == want_n,
          "A=$%04X C=%d V=%d N=%d (want A=$%04X C=%d V=%d N=%d)",
          got, (int)got_c, (int)got_v, (int)got_n,
          want_a, (int)want_c, (int)want_v, (int)want_n);
    lib65816_sim_destroy(c);
}

static void test_a33_decimal_overflow(void)
{
    printf("A33: decimal-mode V from the intermediate result\n");
    /* The two recorded GSSquared disagreements. */
    a33_case("D=1 ADC m8  $79+$00+C     = $80 V N",     false, false, true,  0x79,   0x00,   0x80,   false, true,  true);
    a33_case("D=1 ADC m16 $7999+$0000+C = $8000 V N",   false, true,  true,  0x7999, 0x0000, 0x8000, false, true,  true);
    /* Same intermediate reached by a non-zero operand, carry clear. */
    a33_case("D=1 ADC m8  $00+$79+C     = $80 V N",     false, false, true,  0x00,   0x79,   0x80,   false, true,  true);
    /* The reverse: binary $80+$F9+1 overflows, the chain's $180 does not. */
    a33_case("D=1 ADC m8  $80+$F9+C     = $E0 C !V",    false, false, true,  0x80,   0xF9,   0xE0,   true,  false, true);
    /* Guards: inputs on which both rules agree, including the SIM-05 vector. */
    a33_case("D=1 ADC m8  $79+$79       = $58 C V",     false, false, false, 0x79,   0x79,   0x58,   true,  true,  false);
    a33_case("D=1 ADC m8  $50+$50       = $00 C V",     false, false, false, 0x50,   0x50,   0x00,   true,  true,  false);
    a33_case("D=1 ADC m16 $5000+$5000   = $0000 C V",   false, true,  false, 0x5000, 0x5000, 0x0000, true,  true,  false);
    a33_case("D=1 ADC m8  $12+$34       = $46",         false, false, false, 0x12,   0x34,   0x46,   false, false, false);
    a33_case("D=1 SBC m8  $80-$01       = $79 C V",     true,  false, true,  0x80,   0x01,   0x79,   true,  true,  false);
    a33_case("D=1 SBC m8  $00-$01       = $99 !C",      true,  false, true,  0x00,   0x01,   0x99,   false, false, true);
}

/* ===========================================================================
 * A12.  MVN/MVP step 8-bit index registers as 8-bit values.
 *
 * With x=1 (and always in emulation mode) X and Y are 8 bits wide, and a
 * block move steps them as such: the move is confined to page zero of each
 * bank (Eyes/Lichty, "Programming the 65816"; bsnes instructionBlockMove8,
 * which adjusts X.l/Y.l with the high bytes held at zero).  lib65816 always
 * stepped 16 bits, so X=$00FE walked to $0100 and copied from $0100 instead
 * of wrapping to $0000.  The fork's core made the same change on 2026-09-11
 * (4bcab908) to agree with lib65816 on vectors that began with X=$3000 under
 * x=1 -- a state silicon cannot hold -- so the CPU differential cannot settle
 * this; it is a fork companion item.  A is the 16-bit count in either case.
 * =========================================================================== */
static void a12_case(const char *label, bool mvn, bool e, bool x8,
                     uint16_t x, uint16_t y, uint16_t want_x, uint16_t want_y,
                     const uint16_t dst[3], const uint16_t src[3])
{
    uint8_t p = (uint8_t)(CPU_FLAG_M | (x8 ? CPU_FLAG_X : 0));
    sim_context_t *c = mk(e, p, 0x01FF);
    uint8_t b[] = { mvn ? 0x54 : 0x44, 0x00, 0x00 };
    code(c, b, sizeof b);
    for (uint32_t a = 0; a < 0x200; a++) poke(c, a, (uint8_t)(0x40 + (a & 0x3F)));
    for (uint32_t a = 0x0100; a < 0x0200; a++) poke(c, a, (uint8_t)(0xC0 ^ (a & 0x3F)));
    uint8_t want[3];
    for (int i = 0; i < 3; i++) want[i] = peek(c, src[i]);
    c->regs.a = 2; c->regs.x = x; c->regs.y = y;
    for (int i = 0; i < 3; i++) lib65816_sim_step(c);
    bool bytes_ok = true;
    for (int i = 0; i < 3; i++) bytes_ok &= peek(c, dst[i]) == want[i];
    CHECK(label,
          bytes_ok && (c->regs.x & 0xFFFF) == want_x && (c->regs.y & 0xFFFF) == want_y &&
          (c->regs.a & 0xFFFF) == 0xFFFF && c->regs.pc == CODE_AT + 3,
          "X=$%04X Y=$%04X A=$%04X PC=$%04X bytes %s (want X=$%04X Y=$%04X A=$FFFF PC=$%04X)",
          (unsigned)(c->regs.x & 0xFFFF), (unsigned)(c->regs.y & 0xFFFF),
          (unsigned)(c->regs.a & 0xFFFF), (unsigned)c->regs.pc,
          bytes_ok ? "ok" : "WRONG", want_x, want_y, (unsigned)(CODE_AT + 3));
    lib65816_sim_destroy(c);
}

static void test_a12_block_move_index_width(void)
{
    printf("A12: MVN/MVP with 8-bit index registers\n");
    static const uint16_t n_dst[3] = { 0x0010, 0x0011, 0x0012 };
    static const uint16_t n_src8[3] = { 0x00FE, 0x00FF, 0x0000 };
    static const uint16_t n_src16[3] = { 0x00FE, 0x00FF, 0x0100 };
    static const uint16_t p_dst[3] = { 0x0012, 0x0011, 0x0010 };
    static const uint16_t p_src8[3] = { 0x0001, 0x0000, 0x00FF };
    a12_case("MVN x=1 X=$FE wraps in page 0 -> X=$01 Y=$13", true,  false, true,
             0x00FE, 0x0010, 0x0001, 0x0013, n_dst, n_src8);
    a12_case("MVP x=1 X=$01 wraps in page 0 -> X=$FE Y=$0F", false, false, true,
             0x0001, 0x0012, 0x00FE, 0x000F, p_dst, p_src8);
    a12_case("MVN E=1 X=$FE wraps in page 0 -> X=$01 Y=$13", true,  true,  true,
             0x00FE, 0x0010, 0x0001, 0x0013, n_dst, n_src8);
    /* Guard: x=0 is a 16-bit move and carries into $0100. */
    a12_case("MVN x=0 X=$00FE carries -> X=$0101 Y=$0013",  true,  false, false,
             0x00FE, 0x0010, 0x0101, 0x0013, n_dst, n_src16);
}

/* ===========================================================================
 * A35.  Bank-0 wrap for direct page and stack, 24-bit wrap for data, and
 * the program counter wraps inside the program bank.
 *
 * Datasheet 3.3 / 7.2.1: the effective address of Direct, Direct,X and
 * Direct,Y "is always in Bank 0 (000000-00FFFF)" -- including the second
 * byte of a 16-bit access.  2.11 / 7.1: "The bank address for all stack
 * operations is Bank zero"; Stack and Stack Relative effective addresses
 * "will always be within this range" in native mode.
 * 3.5: "The Data Address space is contiguous throughout the 16 MByte address
 * space" for a, a,x, a,y, al, al,x (and the indirect forms that end in a
 * 24-bit address): a 16 MB space wraps from $FFFFFF to $000000, never to a
 * 25th address bit.  7.3: indexing from ZZFFXX may reach ZZ+1,00YY.
 * 3.4: the Program Bank register is not affected "by incrementing the
 * Program Counter from FFFF" -- operand bytes are fetched from PBR:PC+n with
 * the 16-bit PC wrapping inside the bank.
 * =========================================================================== */
static void test_a35_bank_wraps(void)
{
    char label[128];
    printf("A35: bank-0 / 24-bit / program-bank wrap (3.3, 3.4, 3.5, 7.1, 7.3)\n");

    /* 16-bit LDA dp with D=$FFFE, offset $01: bytes $00FFFF and $000000. */
    {
        sim_context_t *c = mk(false, 0x00, 0x01FF);
        uint8_t b[] = { 0xA5, 0x01 };
        code(c, b, sizeof b); c->regs.dp = 0xFFFE;
        poke(c, 0xFFFF, 0x34); poke(c, 0x0000, 0x12); poke(c, 0x010000, 0x99);
        lib65816_sim_step(c);
        CHECK("native m16 LDA $01 with D=$FFFE reads $FFFF/$0000 -> $1234",
              (c->regs.a & 0xFFFF) == 0x1234, "A=$%04X", c->regs.a & 0xFFFF);
        lib65816_sim_destroy(c);
    }
    /* 16-bit STA dp at $FFFF writes its high byte to $0000. */
    {
        sim_context_t *c = mk(false, 0x00, 0x01FF);
        uint8_t b[] = { 0x85, 0x01 };
        code(c, b, sizeof b); c->regs.dp = 0xFFFE; c->regs.a = 0xABCD;
        lib65816_sim_step(c);
        CHECK("native m16 STA $01 with D=$FFFE writes $FFFF/$0000",
              peek(c, 0xFFFF) == 0xCD && peek(c, 0x0000) == 0xAB &&
              peek(c, 0x010000) == 0x00,
              "[$FFFF]=$%02X [$0000]=$%02X [$010000]=$%02X",
              peek(c, 0xFFFF), peek(c, 0x0000), peek(c, 0x010000));
        lib65816_sim_destroy(c);
    }
    /* 16-bit LDA dp,X at $FFFF (x16). */
    {
        sim_context_t *c = mk(false, 0x00, 0x01FF);
        uint8_t b[] = { 0xB5, 0xFF };
        code(c, b, sizeof b); c->regs.x = 0xFF00;
        poke(c, 0xFFFF, 0x34); poke(c, 0x0000, 0x12); poke(c, 0x010000, 0x99);
        lib65816_sim_step(c);
        CHECK("native m16 LDA $FF,X X=$FF00 reads $FFFF/$0000 -> $1234",
              (c->regs.a & 0xFFFF) == 0x1234, "A=$%04X", c->regs.a & 0xFFFF);
        lib65816_sim_destroy(c);
    }
    /* 16-bit LDX dp at $FFFF. */
    {
        sim_context_t *c = mk(false, 0x00, 0x01FF);
        uint8_t b[] = { 0xA6, 0xFF };
        code(c, b, sizeof b); c->regs.dp = 0xFF00;
        poke(c, 0xFFFF, 0x34); poke(c, 0x0000, 0x12); poke(c, 0x010000, 0x99);
        lib65816_sim_step(c);
        CHECK("native x16 LDX $FF with D=$FF00 reads $FFFF/$0000 -> $1234",
              (c->regs.x & 0xFFFF) == 0x1234, "X=$%04X", c->regs.x & 0xFFFF);
        lib65816_sim_destroy(c);
    }
    /* 16-bit INC dp at $FFFF (read-modify-write, both bytes in bank 0). */
    {
        sim_context_t *c = mk(false, 0x00, 0x01FF);
        uint8_t b[] = { 0xE6, 0xFF };
        code(c, b, sizeof b); c->regs.dp = 0xFF00;
        poke(c, 0xFFFF, 0xFF); poke(c, 0x0000, 0x12);
        lib65816_sim_step(c);
        CHECK("native m16 INC $FF with D=$FF00 -> [$FFFF]=$00 [$0000]=$13",
              peek(c, 0xFFFF) == 0x00 && peek(c, 0x0000) == 0x13 &&
              peek(c, 0x010000) == 0x00,
              "[$FFFF]=$%02X [$0000]=$%02X [$010000]=$%02X",
              peek(c, 0xFFFF), peek(c, 0x0000), peek(c, 0x010000));
        lib65816_sim_destroy(c);
    }
    /* PEI ($01) with D=$FFFE: the pushed word comes from $FFFF/$0000. */
    {
        sim_context_t *c = mk(false, 0x30, 0x01F0);
        uint8_t b[] = { 0xD4, 0x01 };
        code(c, b, sizeof b); c->regs.dp = 0xFFFE;
        poke(c, 0xFFFF, 0x34); poke(c, 0x0000, 0x12); poke(c, 0x010000, 0x99);
        lib65816_sim_step(c);
        CHECK("native PEI ($01) with D=$FFFE pushes $1234",
              peek(c, 0x01F0) == 0x12 && peek(c, 0x01EF) == 0x34,
              "[$01F0]=$%02X [$01EF]=$%02X", peek(c, 0x01F0), peek(c, 0x01EF));
        lib65816_sim_destroy(c);
    }
    /* [dp] pointer at $FFFF: pointer bytes $FFFF, $0000, $0001. */
    {
        sim_context_t *c = mk(false, 0x30, 0x01FF);
        uint8_t b[] = { 0xA7, 0xFF };
        code(c, b, sizeof b); c->regs.dp = 0xFF00;
        poke(c, 0xFFFF, 0x34); poke(c, 0x0000, 0x12); poke(c, 0x0001, 0x02);
        poke(c, 0x010000, 0x77); poke(c, 0x010001, 0x07);
        poke(c, 0x021234, 0x5A);
        lib65816_sim_step(c);
        CHECK("native LDA [$FF] with D=$FF00 takes its pointer from $FFFF/$0000/$0001",
              (c->regs.a & 0xFF) == 0x5A, "A=$%02X", c->regs.a & 0xFF);
        lib65816_sim_destroy(c);
    }
    /* [dp] 16-bit data at $FFFFFF: high byte from $000000. */
    {
        sim_context_t *c = mk(false, 0x00, 0x01FF);
        uint8_t b[] = { 0xA7, 0x40 };
        code(c, b, sizeof b);
        poke(c, 0x40, 0xFF); poke(c, 0x41, 0xFF); poke(c, 0x42, 0xFF);
        poke(c, 0xFFFFFF, 0xB2); poke(c, 0x000000, 0x11);
        lib65816_sim_step(c);
        CHECK("native m16 LDA [$40] -> $FFFFFF reads $FFFFFF/$000000 -> $11B2",
              (c->regs.a & 0xFFFF) == 0x11B2, "A=$%04X", c->regs.a & 0xFFFF);
        lib65816_sim_destroy(c);
    }
    /* [dp],Y crossing $FFFFFF. */
    {
        sim_context_t *c = mk(false, 0x30, 0x01FF);
        uint8_t b[] = { 0xB7, 0x40 };
        code(c, b, sizeof b); c->regs.y = 0x20;
        poke(c, 0x40, 0xF0); poke(c, 0x41, 0xFF); poke(c, 0x42, 0xFF);
        poke(c, 0x000010, 0x5A); poke(c, 0x01000010, 0x77);
        lib65816_sim_step(c);
        CHECK("native LDA [$40],Y ptr=$FFFFF0 Y=$20 reads $000010",
              (c->regs.a & 0xFF) == 0x5A, "A=$%02X", c->regs.a & 0xFF);
        lib65816_sim_destroy(c);
    }
    /* al,X / al 16-bit at $FFFFFF. */
    {
        sim_context_t *c = mk(false, 0x00, 0x01FF);
        uint8_t b[] = { 0xBF, 0xFF, 0xFF, 0xFF };           /* LDA $FFFFFF,X */
        code(c, b, sizeof b); c->regs.x = 0;
        poke(c, 0xFFFFFF, 0xB2); poke(c, 0x000000, 0x11);
        lib65816_sim_step(c);
        CHECK("native m16 LDA $FFFFFF,X X=0 reads $FFFFFF/$000000 -> $11B2",
              (c->regs.a & 0xFFFF) == 0x11B2, "A=$%04X", c->regs.a & 0xFFFF);
        lib65816_sim_destroy(c);
    }
    {
        sim_context_t *c = mk(false, 0x00, 0x01FF);
        uint8_t b[] = { 0xAF, 0xFF, 0xFF, 0xFF };           /* LDA $FFFFFF */
        code(c, b, sizeof b);
        poke(c, 0xFFFFFF, 0xB2); poke(c, 0x000000, 0x11);
        lib65816_sim_step(c);
        CHECK("native m16 LDA $FFFFFF reads $FFFFFF/$000000 -> $11B2",
              (c->regs.a & 0xFFFF) == 0x11B2, "A=$%04X", c->regs.a & 0xFFFF);
        lib65816_sim_destroy(c);
    }
    {
        sim_context_t *c = mk(false, 0x00, 0x01FF);
        uint8_t b[] = { 0x8F, 0xFF, 0xFF, 0xFF };           /* STA $FFFFFF */
        code(c, b, sizeof b); c->regs.a = 0xABCD;
        lib65816_sim_step(c);
        CHECK("native m16 STA $FFFFFF writes $FFFFFF/$000000",
              peek(c, 0xFFFFFF) == 0xCD && peek(c, 0x000000) == 0xAB &&
              peek(c, 0x01000000) == 0x00,
              "[$FFFFFF]=$%02X [$000000]=$%02X [$1000000]=$%02X",
              peek(c, 0xFFFFFF), peek(c, 0x000000), peek(c, 0x01000000));
        lib65816_sim_destroy(c);
    }
    /* Absolute indexed with DBR=$FF: $FF:FFF0 + $20 = $00:0010 (24-bit). */
    {
        static const uint8_t ops[] = {
            0x1D, 0x3D, 0x5D, 0x7D, 0x9D, 0xBD, 0xDD, 0xFD,   /* a,X */
            0x19, 0x39, 0x59, 0x79, 0x99, 0xB9, 0xD9, 0xF9    /* a,Y */
        };
        for (size_t i = 0; i < sizeof ops; i++) {
            uint8_t opc = ops[i];
            sim_context_t *c = mk(false, 0x20, 0x01FF);     /* m8, x16 */
            uint8_t b[] = { opc, 0xF0, 0xFF };
            code(c, b, sizeof b);
            c->regs.dbr = 0xFF; c->regs.x = 0x20; c->regs.y = 0x20;
            alu_setup(c, opc);
            poke(c, 0x000010, (opc & 0xE0) == 0x80 ? 0x00 : 0x5A);
            poke(c, 0x01000010, 0x11);
            lib65816_sim_step(c);
            snprintf(label, sizeof label, "native $%02X $FFF0,%c DBR=$FF idx=$20 -> $000010",
                     opc, (opc & 0x10) && (opc & 0x0F) == 0x0D ? 'X' : 'Y');
            CHECK(label, alu_saw_5a(c, opc, 0x000010) && peek(c, 0x01000010) == 0x11,
                  "A=$%02X P=$%02X [$000010]=$%02X [$1000010]=$%02X",
                  c->regs.a & 0xFF, c->regs.p, peek(c, 0x000010), peek(c, 0x01000010));
            lib65816_sim_destroy(c);
        }
    }
    /* RMW / STZ / BIT / index loads through a,X with DBR=$FF. */
    {
        static const struct { uint8_t opc; const char *name; } ops[] = {
            { 0xFE, "INC" }, { 0xDE, "DEC" }, { 0x1E, "ASL" }, { 0x5E, "LSR" },
            { 0x3E, "ROL" }, { 0x7E, "ROR" }, { 0x9E, "STZ" }, { 0x3C, "BIT" },
            { 0xBC, "LDY" },
        };
        for (size_t i = 0; i < sizeof ops / sizeof ops[0]; i++) {
            sim_context_t *c = mk(false, 0x20, 0x01FF);
            uint8_t b[] = { ops[i].opc, 0xF0, 0xFF };
            code(c, b, sizeof b);
            c->regs.dbr = 0xFF; c->regs.x = 0x20; c->regs.a = 0;
            poke(c, 0x000010, 0x5A); poke(c, 0x01000010, 0x11);
            lib65816_sim_step(c);
            bool ok;
            switch (ops[i].opc) {
                case 0xFE: ok = peek(c, 0x10) == 0x5B; break;
                case 0xDE: ok = peek(c, 0x10) == 0x59; break;
                case 0x1E: case 0x3E: ok = peek(c, 0x10) == 0xB4; break;
                case 0x5E: case 0x7E: ok = peek(c, 0x10) == 0x2D; break;
                case 0x9E: ok = peek(c, 0x10) == 0x00; break;
                case 0x3C: ok = (c->regs.p & CPU_FLAG_V) != 0; break;
                default:   ok = (c->regs.y & 0xFFFF) == 0x5A; break;
            }
            snprintf(label, sizeof label, "native %s $FFF0,X DBR=$FF X=$20 -> $000010",
                     ops[i].name);
            CHECK(label, ok && peek(c, 0x01000010) == 0x11,
                  "[$000010]=$%02X [$1000010]=$%02X P=$%02X Y=$%04X",
                  peek(c, 0x10), peek(c, 0x01000010), c->regs.p, c->regs.y & 0xFFFF);
            lib65816_sim_destroy(c);
        }
    }
    /* (dp),Y with DBR=$FF crossing $FFFFFF. */
    {
        sim_context_t *c = mk(false, 0x20, 0x01FF);
        uint8_t b[] = { 0xB1, 0x40 };
        code(c, b, sizeof b); c->regs.dbr = 0xFF; c->regs.y = 0x20;
        poke(c, 0x40, 0xF0); poke(c, 0x41, 0xFF);
        poke(c, 0x000010, 0x5A); poke(c, 0x01000010, 0x11);
        lib65816_sim_step(c);
        CHECK("native LDA ($40),Y DBR=$FF ptr=$FFF0 Y=$20 reads $000010",
              (c->regs.a & 0xFF) == 0x5A, "A=$%02X", c->regs.a & 0xFF);
        lib65816_sim_destroy(c);
    }
    /* 16-bit LDA abs at $12:FFFF crosses into $13:0000 (3.5) -- guard. */
    {
        sim_context_t *c = mk(false, 0x00, 0x01FF);
        uint8_t b[] = { 0xAD, 0xFF, 0xFF };
        code(c, b, sizeof b); c->regs.dbr = 0x12;
        poke(c, 0x12FFFF, 0x34); poke(c, 0x130000, 0x12); poke(c, 0x120000, 0x99);
        lib65816_sim_step(c);
        CHECK("native m16 LDA $FFFF DBR=$12 reads $12FFFF/$130000 (guard)",
              (c->regs.a & 0xFFFF) == 0x1234, "A=$%04X", c->regs.a & 0xFFFF);
        lib65816_sim_destroy(c);
    }
    /* ... and at $FF:FFFF into $00:0000. */
    {
        sim_context_t *c = mk(false, 0x00, 0x01FF);
        uint8_t b[] = { 0xAD, 0xFF, 0xFF };
        code(c, b, sizeof b); c->regs.dbr = 0xFF;
        poke(c, 0xFFFFFF, 0x34); poke(c, 0x000000, 0x12);
        lib65816_sim_step(c);
        CHECK("native m16 LDA $FFFF DBR=$FF reads $FFFFFF/$000000",
              (c->regs.a & 0xFFFF) == 0x1234, "A=$%04X", c->regs.a & 0xFFFF);
        lib65816_sim_destroy(c);
    }
    /* Stack: 16-bit pushes at S=$0000 and pulls at S=$FFFE stay in bank 0. */
    {
        static const struct { uint8_t b[3]; size_t n; const char *name; } ops[] = {
            { { 0x48 },             1, "PHA (m16)" },
            { { 0xF4, 0xCD, 0xAB }, 3, "PEA $ABCD" },
            { { 0x0B },             1, "PHD" },
            { { 0xDA },             1, "PHX (x16)" },
            { { 0x5A },             1, "PHY (x16)" },
            { { 0x62, 0x00, 0x00 }, 3, "PER" },
        };
        for (size_t i = 0; i < sizeof ops / sizeof ops[0]; i++) {
            sim_context_t *c = mk(false, 0x00, 0x0000);
            code(c, ops[i].b, ops[i].n);
            c->regs.a = 0xABCD; c->regs.x = 0xABCD; c->regs.y = 0xABCD;
            c->regs.dp = 0xABCD;
            if (ops[i].b[0] == 0x62) { c->regs.pc = 0xABCA; code(c, ops[i].b, 0);
                poke(c, 0xABCA, 0x62); poke(c, 0xABCB, 0x00); poke(c, 0xABCC, 0x00); }
            lib65816_sim_step(c);
            snprintf(label, sizeof label, "native %s at S=$0000 writes $0000/$FFFF, S=$FFFE",
                     ops[i].name);
            CHECK(label, peek(c, 0x0000) == 0xAB && peek(c, 0xFFFF) == 0xCD &&
                         peek(c, 0x010000) == 0x00 && (c->regs.s & 0xFFFF) == 0xFFFE,
                  "[$0000]=$%02X [$FFFF]=$%02X [$010000]=$%02X S=$%04X",
                  peek(c, 0x0000), peek(c, 0xFFFF), peek(c, 0x010000),
                  c->regs.s & 0xFFFF);
            lib65816_sim_destroy(c);
        }
    }
    {
        static const struct { uint8_t opc; const char *name; } ops[] = {
            { 0x2B, "PLD" }, { 0xFA, "PLX (x16)" }, { 0x7A, "PLY (x16)" },
            { 0x68, "PLA (m16)" },
        };
        for (size_t i = 0; i < sizeof ops / sizeof ops[0]; i++) {
            sim_context_t *c = mk(false, 0x00, 0xFFFE);
            uint8_t b[] = { ops[i].opc };
            code(c, b, sizeof b);
            poke(c, 0xFFFF, 0x34); poke(c, 0x0000, 0x12); poke(c, 0x010000, 0x99);
            lib65816_sim_step(c);
            uint32_t r = ops[i].opc == 0x2B ? c->regs.dp :
                         ops[i].opc == 0xFA ? c->regs.x :
                         ops[i].opc == 0x7A ? c->regs.y : c->regs.a;
            snprintf(label, sizeof label, "native %s at S=$FFFE reads $FFFF/$0000 -> $1234",
                     ops[i].name);
            CHECK(label, (r & 0xFFFF) == 0x1234 && (c->regs.s & 0xFFFF) == 0x0000,
                  "reg=$%04X S=$%04X", r & 0xFFFF, c->regs.s & 0xFFFF);
            lib65816_sim_destroy(c);
        }
    }
    /* Stack relative 16-bit at S+off = $FFFF, and (d,s),Y's pointer. */
    {
        sim_context_t *c = mk(false, 0x00, 0xFFFE);
        uint8_t b[] = { 0xA3, 0x01 };
        code(c, b, sizeof b);
        poke(c, 0xFFFF, 0x34); poke(c, 0x0000, 0x12); poke(c, 0x010000, 0x99);
        lib65816_sim_step(c);
        CHECK("native m16 LDA $01,S at S=$FFFE reads $FFFF/$0000 -> $1234",
              (c->regs.a & 0xFFFF) == 0x1234, "A=$%04X", c->regs.a & 0xFFFF);
        lib65816_sim_destroy(c);
    }
    {
        sim_context_t *c = mk(false, 0x30, 0xFFFE);
        uint8_t b[] = { 0xB3, 0x01 };
        code(c, b, sizeof b);
        poke(c, 0xFFFF, 0x34); poke(c, 0x0000, 0x12); poke(c, 0x010000, 0x99);
        poke(c, 0x1234, 0x5A); poke(c, 0x9934, 0x11);
        lib65816_sim_step(c);
        CHECK("native LDA ($01,S),Y at S=$FFFE takes its pointer from $FFFF/$0000",
              (c->regs.a & 0xFF) == 0x5A, "A=$%02X", c->regs.a & 0xFF);
        lib65816_sim_destroy(c);
    }
    /* JMP (a) pointer at $FFFF: high byte from $0000 (pointer is in bank 0). */
    {
        sim_context_t *c = mk(false, 0x30, 0x01FF);
        uint8_t b[] = { 0x6C, 0xFF, 0xFF };
        code(c, b, sizeof b);
        poke(c, 0xFFFF, 0x34); poke(c, 0x0000, 0x12); poke(c, 0x010000, 0x99);
        lib65816_sim_step(c);
        CHECK("native JMP ($FFFF) loads PC from $FFFF/$0000 -> $1234",
              c->regs.pc == 0x1234, "PC=$%04X", c->regs.pc);
        lib65816_sim_destroy(c);
    }
    /* JMP (a,x) / JSR (a,x): the pointer is in the program bank (7.9), so
     * its second byte at PBR:$FFFF+1 is PBR:$0000. */
    {
        static const uint8_t ops[] = { 0x7C, 0xFC };
        for (size_t i = 0; i < 2; i++) {
            sim_context_t *c = mk(false, 0x30, 0x01FF);
            c->regs.pbr = 0x01; c->regs.pc = 0x1000;
            poke(c, 0x011000, ops[i]); poke(c, 0x011001, 0xFF); poke(c, 0x011002, 0xFF);
            poke(c, 0x01FFFF, 0x34); poke(c, 0x010000, 0x12); poke(c, 0x020000, 0x99);
            lib65816_sim_step(c);
            CHECK(i == 0 ? "native JMP ($FFFF,X) PBR=$01 reads $01FFFF/$010000 -> $1234"
                         : "native JSR ($FFFF,X) PBR=$01 reads $01FFFF/$010000 -> $1234",
                  c->regs.pc == 0x1234 && c->regs.pbr == 0x01,
                  "PBR=$%02X PC=$%04X", c->regs.pbr, c->regs.pc);
            lib65816_sim_destroy(c);
        }
    }
    /* Operand fetch wraps inside the program bank (3.4). */
    {
        sim_context_t *c = mk(false, 0x30, 0x01FF);
        c->regs.pbr = 0x01; c->regs.pc = 0xFFFF;
        poke(c, 0x01FFFF, 0xA9); poke(c, 0x010000, 0xC0); poke(c, 0x020000, 0x00);
        lib65816_sim_step(c);
        CHECK("native LDA # at $01:FFFF fetches its operand from $01:0000",
              (c->regs.a & 0xFF) == 0xC0 && c->regs.pbr == 0x01 && c->regs.pc == 0x0001,
              "A=$%02X PBR=$%02X PC=$%04X", c->regs.a & 0xFF, c->regs.pbr, c->regs.pc);
        lib65816_sim_destroy(c);
    }
    {
        /* JSL at $4B:FFFE: operand bytes $4B:FFFF, $4B:0000, $4B:0001.
         * Return address = last JSL byte = $4B:0001 -> pushes $4B,$00,$01. */
        sim_context_t *c = mk(false, 0x30, 0x01FF);
        c->regs.pbr = 0x4B; c->regs.pc = 0xFFFE;
        poke(c, 0x4BFFFE, 0x22); poke(c, 0x4BFFFF, 0x00); poke(c, 0x4B0000, 0x20);
        poke(c, 0x4B0001, 0x05);
        poke(c, 0x4C0000, 0x30); poke(c, 0x4C0001, 0x06);
        lib65816_sim_step(c);
        CHECK("native JSL at $4B:FFFE jumps to $05:2000",
              c->regs.pbr == 0x05 && c->regs.pc == 0x2000,
              "PBR=$%02X PC=$%04X", c->regs.pbr, c->regs.pc);
        CHECK("native JSL at $4B:FFFE pushes return $4B:0001",
              peek(c, 0x01FF) == 0x4B && peek(c, 0x01FE) == 0x00 && peek(c, 0x01FD) == 0x01,
              "[$01FF]=$%02X [$01FE]=$%02X [$01FD]=$%02X",
              peek(c, 0x01FF), peek(c, 0x01FE), peek(c, 0x01FD));
        lib65816_sim_destroy(c);
    }
}

/* ===========================================================================
 * A34.  Cycle counts for stores, STZ and BRA.
 *
 * Datasheet Table 5-7 notes (page 43):
 *   (1) "add 1 cycle for M=0 or X=0" (16-bit data);
 *   (4) "Add 1 cycle for indexing across page boundaries, or write, or X=0"
 *       -- ONE cycle (cycle 3a/4a in rows 6a, 7 and 13), present for any of
 *       the three reasons.  7.5 says the same: the optional cycle "becomes a
 *       standard cycle for the Store instruction".  The opcode matrix
 *       (page 31) already counts it for stores: "STA abs,x takes 5 cycles
 *       when M=1", STA a,y 5, STA (d),y 6, STZ a,x 5.  A store therefore
 *       never pays it a second time for a page cross or X=0;
 *   (6) "Add 1 cycle if branch is taken across page boundaries in 6502
 *       emulation mode (E=1)" -- Table 5-7 row 20 lists BRA with (5)(6).
 * STZ stores M-width data (row 6a, row 10a), so note (1) applies to it.
 * =========================================================================== */
static int cycles_of(bool e, uint8_t p, const uint8_t *b, size_t n,
                     uint16_t x, uint16_t y, uint16_t ptr_at_40)
{
    sim_context_t *c = mk(e, p, 0x01FF);
    code(c, b, n);
    c->regs.x = x; c->regs.y = y;
    poke(c, 0x40, (uint8_t)(ptr_at_40 & 0xFF));
    poke(c, 0x41, (uint8_t)(ptr_at_40 >> 8));
    int cy = lib65816_sim_step(c);
    lib65816_sim_destroy(c);
    return cy;
}

static void test_a34_cycles(void)
{
    printf("A34: cycle counts for stores, STZ and BRA (Table 5-7 notes 1, 4, 6)\n");
    static const struct {
        const char *label; bool e; uint8_t p; uint8_t b[3]; size_t n;
        uint16_t x, y, ptr; int want;
    } cases[] = {
        /* Stores: the note-4 cycle is in the base count, never doubled. */
        { "STA $10F0,X  m8 x8 page-cross          = 5", false, 0x30, {0x9D,0xF0,0x10}, 3, 0x20, 0,    0,      5 },
        { "STA $10F0,Y  m8 x8 page-cross          = 5", false, 0x30, {0x99,0xF0,0x10}, 3, 0,    0x20, 0,      5 },
        { "STA $1000,X  m8 x16 (X=0)              = 5", false, 0x20, {0x9D,0x00,0x10}, 3, 0x01, 0,    0,      5 },
        { "STA ($40),Y  m8 x8 page-cross          = 6", false, 0x30, {0x91,0x40,0x00}, 2, 0,    0x20, 0x10F0, 6 },
        { "STA ($40),Y  m16 x16                   = 7", false, 0x00, {0x91,0x40,0x00}, 2, 0,    0x01, 0x1000, 7 },
        { "STZ $10F0,X  m8 x8 page-cross          = 5", false, 0x30, {0x9E,0xF0,0x10}, 3, 0x20, 0,    0,      5 },
        /* STZ is M-width: note 1. */
        { "STZ $10     m16                        = 4", false, 0x10, {0x64,0x10,0x00}, 2, 0,    0,    0,      4 },
        { "STZ $1000   m16                        = 5", false, 0x10, {0x9C,0x00,0x10}, 3, 0,    0,    0,      5 },
        { "STZ $10,X   m16                        = 5", false, 0x10, {0x74,0x10,0x00}, 2, 0x01, 0,    0,      5 },
        { "STZ $1000,X m16 x8 no cross            = 6", false, 0x10, {0x9E,0x00,0x10}, 3, 0x01, 0,    0,      6 },
        /* BRA pays note 6 in emulation mode, like the conditional branches. */
        { "E BRA -$10 from $1002 crosses a page   = 4", true,  0x34, {0x80,0xF0,0x00}, 2, 0,    0,    0,      4 },
        /* Guards (already right). */
        { "E BRA +$00 no cross                    = 3", true,  0x34, {0x80,0x00,0x00}, 2, 0,    0,    0,      3 },
        { "native BRA -$10 page-cross (E=0)       = 3", false, 0x30, {0x80,0xF0,0x00}, 2, 0,    0,    0,      3 },
        { "E BEQ -$10 taken page-cross            = 4", true,  0x36, {0xF0,0xF0,0x00}, 2, 0,    0,    0,      4 },
        { "LDA $10F0,X  m8 x8 page-cross          = 5", false, 0x30, {0xBD,0xF0,0x10}, 3, 0x20, 0,    0,      5 },
        { "LDA $1000,X  m8 x8 no cross            = 4", false, 0x30, {0xBD,0x00,0x10}, 3, 0x01, 0,    0,      4 },
        { "STA $1000,X  m8 x8 no cross            = 5", false, 0x30, {0x9D,0x00,0x10}, 3, 0x01, 0,    0,      5 },
        { "STA $1000,X  m16 x8                    = 6", false, 0x10, {0x9D,0x00,0x10}, 3, 0x01, 0,    0,      6 },
        { "STZ $10     m8                         = 3", false, 0x30, {0x64,0x10,0x00}, 2, 0,    0,    0,      3 },
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        int got = cycles_of(cases[i].e, cases[i].p, cases[i].b, cases[i].n,
                            cases[i].x, cases[i].y, cases[i].ptr);
        CHECK(cases[i].label, got == cases[i].want, "cycles=%d want %d",
              got, cases[i].want);
    }
}

int main(void)
{
    printf("=== lib65816 W65C816S fidelity (LOOPA-05) ===\n");
    test_a04_emulation_dp_wrap();
    test_a13_emulation_stack();
    test_a14_stack_relative_decimal();
    test_a33_decimal_overflow();
    test_a12_block_move_index_width();
    test_a35_bank_wraps();
    test_a34_cycles();
    printf("\n%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
