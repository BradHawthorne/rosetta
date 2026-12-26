/**
 * @file sim.c
 * @brief Headless 65816 Simulator Core
 *
 * Implements the main execution loop and opcode handling.
 */

#include "lib65816_sim.h"
#include "lib65816_opcodes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <float.h>

/*===========================================================================
 * Internal Helpers
 *===========================================================================*/

static void update_p_flags(sim_context_t *ctx, uint32_t val, int width) {
    /* Update N and Z flags based on value */
    if (val == 0) {
        ctx->regs.p |= CPU_FLAG_Z;
    } else {
        ctx->regs.p &= ~CPU_FLAG_Z;
    }

    uint32_t sign_bit = 0;
    if (width == 1) sign_bit = 0x80;
    else if (width == 2) sign_bit = 0x8000;
    else if (width == 4) sign_bit = 0x80000000;

    if (val & sign_bit) ctx->regs.p |= CPU_FLAG_N;
    else ctx->regs.p &= ~CPU_FLAG_N;
}

/* 65816 decimal (BCD) ADC.  width = 1 or 2 bytes.  Reads carry from C,
 * writes the packed-BCD sum to A and sets C/N/Z from the BCD result.
 *
 * V is the signed overflow of the INTERMEDIATE sum: the digits are added
 * one nibble at a time, each adjusted before the next is added, and V is
 * taken after every digit but the top one has been adjusted and before the
 * top digit is (bsnes algorithmADC8/ADC16; GSSquared agrees).  Its sign bit
 * is bit 3 of the top digit's raw sum, since the adjusted lower digits never
 * carry into it.  This used to be the plain binary sum, which agrees only
 * on inputs like the 79+79 that SIM-05 was accepted on: 79+00+C has the
 * intermediate $80 (V=1) and the binary sum $7A (V=0).  Ledger LOOPA-05 /
 * audit A33.  Only invoked when the D flag is set. */
static void sim_adc_decimal(sim_context_t *ctx, uint32_t op, int width) {
    int carry = (ctx->regs.p & CPU_FLAG_C) ? 1 : 0;
    uint32_t mask = (width == 1) ? 0xFFu : 0xFFFFu;
    uint32_t sign_bit = (width == 1) ? 0x80u : 0x8000u;
    uint32_t a = ctx->regs.a & mask;
    op &= mask;
    uint32_t result = 0;
    for (int byte = 0; byte < width; byte++) {
        uint32_t av = (a >> (byte * 8)) & 0xFF;
        uint32_t bv = (op >> (byte * 8)) & 0xFF;
        int lo = (int)(av & 0x0F) + (int)(bv & 0x0F) + carry;
        if (lo > 9) lo += 6;
        int hi = (int)(av >> 4) + (int)(bv >> 4) + (lo > 0x0F ? 1 : 0);
        if (byte == width - 1) {
            uint32_t inter = (hi & 0x08) ? sign_bit : 0;
            if (~(a ^ op) & (a ^ inter) & sign_bit) ctx->regs.p |= CPU_FLAG_V;
            else ctx->regs.p &= ~CPU_FLAG_V;
        }
        if (hi > 9) hi += 6;
        carry = (hi > 0x0F) ? 1 : 0;
        result |= ((uint32_t)(((hi & 0x0F) << 4) | (lo & 0x0F))) << (byte * 8);
    }
    if (carry) ctx->regs.p |= CPU_FLAG_C; else ctx->regs.p &= ~CPU_FLAG_C;
    if (width == 1) ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | (result & 0xFF);
    else            ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | (result & 0xFFFF);
    update_p_flags(ctx, result & mask, width);
}

/* 65816 decimal (BCD) SBC.  carry_in=1 means no borrow.  V is taken from the
 * pre-adjust binary difference (W65C816 / SIM-05 remainder), matching binary SBC. */
static void sim_sbc_decimal(sim_context_t *ctx, uint32_t op, int width) {
    int borrow = (ctx->regs.p & CPU_FLAG_C) ? 0 : 1;
    uint32_t mask = (width == 1) ? 0xFFu : 0xFFFFu;
    uint32_t sign_bit = (width == 1) ? 0x80u : 0x8000u;
    uint32_t a = ctx->regs.a & mask;
    op &= mask;
    uint32_t bin = (uint32_t)(a - op - (uint32_t)borrow);
    if ((a ^ op) & (a ^ bin) & sign_bit) ctx->regs.p |= CPU_FLAG_V;
    else ctx->regs.p &= ~CPU_FLAG_V;
    uint32_t result = 0;
    for (int byte = 0; byte < width; byte++) {
        int av = (int)((a >> (byte * 8)) & 0xFF);
        int bv = (int)((op >> (byte * 8)) & 0xFF);
        int lo = (av & 0x0F) - (bv & 0x0F) - borrow;
        int hi = (av >> 4) - (bv >> 4);
        if (lo < 0) { lo += 10; hi -= 1; }
        if (hi < 0) { hi += 10; borrow = 1; } else { borrow = 0; }
        result |= ((uint32_t)(((hi & 0x0F) << 4) | (lo & 0x0F))) << (byte * 8);
    }
    if (!borrow) ctx->regs.p |= CPU_FLAG_C; else ctx->regs.p &= ~CPU_FLAG_C;
    if (width == 1) ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | (result & 0xFF);
    else            ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | (result & 0xFFFF);
    update_p_flags(ctx, result & mask, width);
}

/* Apply an accumulator ALU operation given an already-fetched operand `op`.
 * fam = opcode & 0xE0: 0x00 ORA, 0x20 AND, 0x40 EOR, 0x60 ADC, 0xA0 LDA,
 * 0xC0 CMP, 0xE0 SBC.  (0x80 STA writes and is handled by the caller.)
 * Flag rules mirror the dp/abs ADC/SBC/CMP family handler. */
/* ---------------------------------------------------------------------------
 * Emulation-mode stack access.  Ledger SIM-03.
 *
 * In emulation mode the stack is exactly $0100-$01FF and the high byte is NOT
 * part of the pointer: the wrap happens per BYTE ACCESS, not at the end of an
 * instruction.  This code used to mask with `& 0xFFFF`, which is a bank-0
 * wrap and not a page-1 wrap, so a two-byte access starting at $0100 walked
 * into page 0 and one starting at $01FF walked into page 2.
 *
 * Measured against a second implementation: `JSR`/`RTS` with S=$0100 returned
 * to $2200 here and to $1003 there; `PLA` with S=$01FF read $0200 here and
 * $0100 there.  Both silent -- control simply transfers into whatever happens
 * to be at the wrong address.
 *
 * Native mode is unaffected: the stack is a full 16-bit pointer in bank 0.
 * ------------------------------------------------------------------------- */
/* ---------------------------------------------------------------------------
 * CPU bus accesses.  LOOPA-05 / audit A35.
 *
 * The W65C816S has a 24-bit address bus.  lib65816_sim_read16/write16 are
 * memory-API helpers over a 32-bit sparse space (it exists for the ext32
 * extension) and form the second byte as addr+1 unmasked, so a CPU access
 * that should wrap -- a 16-bit direct-page or stack word at $00FFFF, any
 * word at $FFFFFF, an a,X sum past $FFFFFF -- landed in bank 1, in a 25th
 * address bit, or in the next program bank.  The instruction core therefore
 * goes through these instead, and states the wrap for every byte:
 *
 *   cpu_rd8..cpu_wr32    24-bit wrap (datasheet 3.5: the data address space
 *                        is contiguous over 16 MB; 7.3: a,x may carry into
 *                        the next bank, and $FF wraps to $00)
 *   cpu_rd16_b0/_wr16_b0 bank-0 wrap for direct page and stack (3.3, 2.11,
 *                        7.1: "always within this range")
 *   sim_fetch*           instruction operand bytes at PBR:(PC+n) with the
 *                        16-bit PC wrapping inside the program bank (3.4)
 * ------------------------------------------------------------------------- */
#define SIM_A24 0xFFFFFFu

static inline uint8_t cpu_rd8(sim_context_t *ctx, uint32_t a)
{
    return lib65816_sim_read8(ctx, a & SIM_A24);
}
static inline void cpu_wr8(sim_context_t *ctx, uint32_t a, uint8_t v)
{
    lib65816_sim_write8(ctx, a & SIM_A24, v);
}
static inline uint16_t cpu_rd16(sim_context_t *ctx, uint32_t a)
{
    return (uint16_t)(cpu_rd8(ctx, a) | (cpu_rd8(ctx, a + 1) << 8));
}
static inline void cpu_wr16(sim_context_t *ctx, uint32_t a, uint16_t v)
{
    cpu_wr8(ctx, a, (uint8_t)(v & 0xFF));
    cpu_wr8(ctx, a + 1, (uint8_t)(v >> 8));
}
static inline uint32_t cpu_rd32(sim_context_t *ctx, uint32_t a)
{
    return (uint32_t)cpu_rd16(ctx, a) | ((uint32_t)cpu_rd16(ctx, a + 2) << 16);
}
static inline void cpu_wr32(sim_context_t *ctx, uint32_t a, uint32_t v)
{
    cpu_wr16(ctx, a, (uint16_t)(v & 0xFFFF));
    cpu_wr16(ctx, a + 2, (uint16_t)(v >> 16));
}
static inline uint16_t cpu_rd16_b0(sim_context_t *ctx, uint32_t a)
{
    return (uint16_t)(lib65816_sim_read8(ctx, a & 0xFFFFu) |
                      (lib65816_sim_read8(ctx, (a + 1) & 0xFFFFu) << 8));
}
static inline void cpu_wr16_b0(sim_context_t *ctx, uint32_t a, uint16_t v)
{
    lib65816_sim_write8(ctx, a & 0xFFFFu, (uint8_t)(v & 0xFF));
    lib65816_sim_write8(ctx, (a + 1) & 0xFFFFu, (uint8_t)(v >> 8));
}
/* For handlers that serve both a direct-page form (wrap = $FFFF) and an
 * absolute form (wrap = SIM_A24) from one body. */
static inline uint16_t cpu_rd16w(sim_context_t *ctx, uint32_t a, uint32_t wrap)
{
    return (uint16_t)(lib65816_sim_read8(ctx, a & wrap) |
                      (lib65816_sim_read8(ctx, (a + 1) & wrap) << 8));
}
static inline void cpu_wr16w(sim_context_t *ctx, uint32_t a, uint16_t v, uint32_t wrap)
{
    lib65816_sim_write8(ctx, a & wrap, (uint8_t)(v & 0xFF));
    lib65816_sim_write8(ctx, (a + 1) & wrap, (uint8_t)(v >> 8));
}
static inline uint8_t sim_fetch8(sim_context_t *ctx, uint32_t pc_long, uint32_t n)
{
    return lib65816_sim_read8(ctx, (pc_long & 0xFF0000u) | ((pc_long + n) & 0xFFFFu));
}
static inline uint16_t sim_fetch16(sim_context_t *ctx, uint32_t pc_long, uint32_t n)
{
    return (uint16_t)(sim_fetch8(ctx, pc_long, n) | (sim_fetch8(ctx, pc_long, n + 1) << 8));
}
static inline uint32_t sim_fetch32(sim_context_t *ctx, uint32_t pc_long, uint32_t n)
{
    return (uint32_t)sim_fetch16(ctx, pc_long, n) |
           ((uint32_t)sim_fetch16(ctx, pc_long, n + 2) << 16);
}

static inline uint32_t sim_stack_addr(const sim_context_t *ctx, uint32_t sp)
{
    return ctx->regs.e ? (0x0100u | (sp & 0xFFu)) : (sp & 0xFFFFu);
}

static inline uint32_t sim_stack_step(const sim_context_t *ctx, uint32_t sp,
                                      int delta)
{
    uint32_t n = (uint32_t)((int32_t)sp + delta);
    return ctx->regs.e ? (0x0100u | (n & 0xFFu)) : (n & 0xFFFFu);
}

static inline void sim_push8(sim_context_t *ctx, uint8_t v)
{
    cpu_wr8(ctx, sim_stack_addr(ctx, ctx->regs.s), v);
    ctx->regs.s = sim_stack_step(ctx, ctx->regs.s, -1);
}

static inline uint8_t sim_pull8(sim_context_t *ctx)
{
    ctx->regs.s = sim_stack_step(ctx, ctx->regs.s, +1);
    return cpu_rd8(ctx, sim_stack_addr(ctx, ctx->regs.s));
}

/* ---------------------------------------------------------------------------
 * Write the status register.  LOOPA-05 / audit A13.
 *
 * W65C816S datasheet 2.8: "The M and X flags are always equal to one in
 * Emulation mode."  7.8.3.1: "The REP and SEP instructions cannot modify
 * the M and X bits when in the Emulation mode."  PLP, RTI and REP used to
 * store whatever they were given, so `REP #$30` in emulation mode left
 * M=X=0, and the next XCE entered native mode with 16-bit A and X -- a
 * `LDA #$12` then consumed the following opcode as its high byte.
 *
 * Also applies the index truncation the datasheet requires when X goes
 * 0 -> 1 (2.7: "the high byte is forced to zero"), which PLP, SEP and RTI
 * each used to do through a local macro.
 * ------------------------------------------------------------------------- */
static inline void sim_set_p(sim_context_t *ctx, uint8_t newp)
{
    uint8_t prev = ctx->regs.p;
    if (ctx->regs.e) newp |= (uint8_t)(CPU_FLAG_M | CPU_FLAG_X);
    ctx->regs.p = newp;
    if ((newp & CPU_FLAG_X) && !(prev & CPU_FLAG_X)) {
        ctx->regs.x &= 0x000000FFu;
        ctx->regs.y &= 0x000000FFu;
    }
}

/* ---------------------------------------------------------------------------
 * Effective-address helpers.  Ledger SIM-01.
 *
 * This file implemented 209 of 256 opcodes, and the 47 missing ones were not
 * exotic: `LDA dp,X` and `STA dp,X` were among them, and they appear in almost
 * every real Apple II binary.  Reaching one stopped the simulator with
 * SIM_STOP_UNKNOWN_OPCODE and a frozen PC -- and because sim.c backs
 * tools/sim_runner.c, which backs tools/value_harness.py, the only C value
 * oracle in this tree silently could not run a large class of program.
 *
 * The 47 were all addressing-mode variants of operations that were already
 * present, so the gap was in address computation, not semantics.  Rather than
 * hand-write 47 more bespoke cases -- the pattern that produced the gap -- the
 * modes are factored here once and the opcodes below dispatch through them.
 *
 * Each helper returns a 24-bit effective address.  Bank handling follows the
 * W65C816: direct-page arithmetic wraps in bank 0, `abs,X`/`abs,Y` and
 * `(dp),Y` index off DBR and may carry into the next bank, `long`/`long,X`
 * carry a bank of their own, and stack-relative is always bank 0.
 * ------------------------------------------------------------------------- */

/* ---------------------------------------------------------------------------
 * Direct-page byte address.  LOOPA-05 / audit A04.
 *
 * `o` is the instruction's direct offset plus any index plus the byte number
 * within a multi-byte access (0 for the first byte, 1 for the second), not
 * yet masked.  W65C816S datasheet 7.2:
 *
 *   7.2.1  Direct, Direct,X and Direct,Y always address bank 0.  "When in
 *          the Emulation mode and DL equals zero, the direct addressing range
 *          is 000000 to 0000FF, except for [Direct] and [Direct],Y addressing
 *          modes and the PEI instruction" ...
 *   7.2.2  with DH != 0 and DL = 0 the range is 00DH00 to 00DHFF;
 *   7.2.3  with DL != 0 the range is the whole of bank 0.
 *
 * So in emulation mode with DL = 0 the sum wraps inside the direct page --
 * the 6502 zero-page wrap that `LDA $F0,X` with X >= $10 relies on, and that
 * the high byte of a (dp)/(dp),Y/(dp,X) pointer at offset $FF relies on.
 * This used to wrap only within bank 0, so those reads landed one page up
 * (in the stack page when D = 0) and asmiigs EMULATE VERIFY blessed the
 * wrong value.  [dp], [dp],Y and PEI are the stated exceptions and must use
 * sim_dp_addr_nowrap().
 * ------------------------------------------------------------------------- */
static inline uint32_t sim_dp_addr(const sim_context_t *ctx, uint32_t o)
{
    if (ctx->regs.e && (ctx->regs.dp & 0xFFu) == 0)
        return (ctx->regs.dp & 0xFF00u) | (o & 0xFFu);
    return (ctx->regs.dp + o) & 0xFFFFu;
}

/* The 7.2.1 exceptions ([dp], [dp],Y, PEI): bank-0 wrap only, in any mode. */
static inline uint32_t sim_dp_addr_nowrap(const sim_context_t *ctx, uint32_t o)
{
    return (ctx->regs.dp + o) & 0xFFFFu;
}

/* A 16-bit pointer held in the direct page, for (dp), (dp),Y and (dp,X):
 * each byte is addressed separately so the emulation-mode page wrap applies
 * to the high byte. */
static inline uint16_t sim_dp_ptr16(sim_context_t *ctx, uint32_t o)
{
    uint8_t lo = cpu_rd8(ctx, sim_dp_addr(ctx, o));
    uint8_t hi = cpu_rd8(ctx, sim_dp_addr(ctx, o + 1));
    return (uint16_t)((hi << 8) | lo);
}

/* dp,X and dp,Y -- direct-page indexed (see sim_dp_addr for the wrap). */
static inline uint32_t sim_ea_dp_idx(sim_context_t *ctx, uint8_t off, uint32_t idx)
{
    return sim_dp_addr(ctx, (uint32_t)off + idx);
}

/* (dp) -- direct-page indirect, pointer read from bank 0, target in DBR. */
static inline uint32_t sim_ea_dp_ind(sim_context_t *ctx, uint8_t off)
{
    uint16_t ptr = sim_dp_ptr16(ctx, off);
    return ((uint32_t)ctx->regs.dbr << 16) | ptr;
}

/* (dp),Y -- indirect indexed; the Y add may carry out of the DBR bank. */
static inline uint32_t sim_ea_dp_ind_y(sim_context_t *ctx, uint8_t off)
{
    uint16_t ptr = sim_dp_ptr16(ctx, off);
    return ((((uint32_t)ctx->regs.dbr << 16) | ptr) + (ctx->regs.y & 0xFFFF))
           & 0xFFFFFF;
}

/* [dp] -- direct-page indirect LONG; the pointer supplies its own bank. */
static inline uint32_t sim_ea_dp_indl(sim_context_t *ctx, uint8_t off)
{
    uint32_t base = sim_dp_addr_nowrap(ctx, off);
    uint32_t lo = cpu_rd16_b0(ctx, base);
    uint32_t bank = cpu_rd8(ctx, (base + 2) & 0xFFFF);
    return ((bank << 16) | lo) & 0xFFFFFF;
}

/* [dp],Y -- indirect long indexed. */
static inline uint32_t sim_ea_dp_indl_y(sim_context_t *ctx, uint8_t off)
{
    return (sim_ea_dp_indl(ctx, off) + (ctx->regs.y & 0xFFFF)) & 0xFFFFFF;
}

/* (sr,S),Y -- stack relative indirect indexed.  The pointer lives in bank 0
 * at S+offset; the target is DBR-relative and indexed by Y. */
static inline uint32_t sim_ea_sr_ind_y(sim_context_t *ctx, uint8_t off)
{
    uint16_t ptr = cpu_rd16_b0(ctx, (ctx->regs.s + off) & 0xFFFF);
    return ((((uint32_t)ctx->regs.dbr << 16) | ptr) + (ctx->regs.y & 0xFFFF))
           & 0xFFFFFF;
}

/* abs,X / abs,Y -- DBR-relative, may carry into the next bank. */
static inline uint32_t sim_ea_abs_idx(sim_context_t *ctx, uint16_t abs, uint32_t idx)
{
    return ((((uint32_t)ctx->regs.dbr << 16) | abs) + idx) & 0xFFFFFF;
}

/* long / long,X -- the operand carries its own bank. */
static inline uint32_t sim_ea_long_idx(uint32_t lng, uint32_t idx)
{
    return (lng + idx) & 0xFFFFFF;
}

/* Read an operand of the current accumulator width. */
static inline uint32_t sim_read_m(sim_context_t *ctx, uint32_t addr, bool m_flag)
{
    return m_flag ? cpu_rd8(ctx, addr)
                  : cpu_rd16(ctx, addr);
}

static inline void sim_write_m(sim_context_t *ctx, uint32_t addr, uint32_t v,
                               bool m_flag)
{
    if (m_flag) cpu_wr8(ctx, addr, (uint8_t)(v & 0xFF));
    else        cpu_wr16(ctx, addr, (uint16_t)(v & 0xFFFF));
}

/* The same for a direct-page or stack address: the second byte wraps in
 * bank 0 (datasheet 3.3, 7.1), not into bank 1. */
static inline uint32_t sim_read_m_b0(sim_context_t *ctx, uint32_t addr, bool m_flag)
{
    return m_flag ? cpu_rd8(ctx, addr) : cpu_rd16_b0(ctx, addr);
}

static inline void sim_write_m_b0(sim_context_t *ctx, uint32_t addr, uint32_t v,
                                  bool m_flag)
{
    if (m_flag) cpu_wr8(ctx, addr, (uint8_t)(v & 0xFF));
    else        cpu_wr16_b0(ctx, addr, (uint16_t)(v & 0xFFFF));
}

/* Load into an INDEX register, whose width follows the X flag. */
static inline void sim_load_index(sim_context_t *ctx, uint32_t *reg,
                                  uint32_t addr, bool x_flag, uint32_t wrap)
{
    if (x_flag) {
        uint8_t v = cpu_rd8(ctx, addr);
        *reg = (*reg & 0xFFFFFF00u) | v;
        update_p_flags(ctx, v, 1);
    } else {
        uint16_t v = cpu_rd16w(ctx, addr, wrap);
        *reg = (*reg & 0xFFFF0000u) | v;
        update_p_flags(ctx, v, 2);
    }
}

static inline void sim_store_index(sim_context_t *ctx, uint32_t reg,
                                   uint32_t addr, bool x_flag, uint32_t wrap)
{
    if (x_flag) cpu_wr8(ctx, addr, (uint8_t)(reg & 0xFF));
    else        cpu_wr16w(ctx, addr, (uint16_t)(reg & 0xFFFF), wrap);
}

static void sim_alu_acc(sim_context_t *ctx, uint8_t fam, uint32_t op, bool m_flag) {
    uint32_t mask = m_flag ? 0xFF : 0xFFFF;
    uint32_t bound = m_flag ? 0x100 : 0x10000;
    uint32_t sign_bit = m_flag ? 0x80 : 0x8000;
    uint32_t aval = ctx->regs.a & mask;
    int sz = m_flag ? 1 : 2;
    uint32_t r;
    switch (fam) {
        case 0x00: r = aval | op; break;   /* ORA */
        case 0x20: r = aval & op; break;   /* AND */
        case 0x40: r = aval ^ op; break;   /* EOR */
        case 0xA0: r = op; break;          /* LDA */
        case 0x60: {                       /* ADC */
            if (ctx->regs.p & CPU_FLAG_D) { sim_adc_decimal(ctx, op, sz); return; }
            bool c = (ctx->regs.p & CPU_FLAG_C) != 0;
            uint64_t sum = (uint64_t)aval + op + (c ? 1 : 0);
            if (sum >= bound) ctx->regs.p |= CPU_FLAG_C; else ctx->regs.p &= ~CPU_FLAG_C;
            r = (uint32_t)sum & mask;
            if (~(aval ^ op) & (aval ^ r) & sign_bit) ctx->regs.p |= CPU_FLAG_V;
            else ctx->regs.p &= ~CPU_FLAG_V;
            break;
        }
        case 0xE0: {                       /* SBC */
            if (ctx->regs.p & CPU_FLAG_D) { sim_sbc_decimal(ctx, op, sz); return; }
            bool c = (ctx->regs.p & CPU_FLAG_C) != 0;
            uint32_t diff = aval - op - (c ? 0 : 1);
            if (diff < bound) ctx->regs.p |= CPU_FLAG_C; else ctx->regs.p &= ~CPU_FLAG_C;
            r = diff & mask;
            if ((aval ^ op) & (aval ^ r) & sign_bit) ctx->regs.p |= CPU_FLAG_V;
            else ctx->regs.p &= ~CPU_FLAG_V;
            break;
        }
        case 0xC0: {                       /* CMP — N,Z,C only, no writeback */
            if (aval >= op) ctx->regs.p |= CPU_FLAG_C; else ctx->regs.p &= ~CPU_FLAG_C;
            update_p_flags(ctx, (aval - op) & mask, sz);
            return;
        }
        default: return;
    }
    if (m_flag) ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | (r & 0xFF);
    else        ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | (r & 0xFFFF);
    update_p_flags(ctx, r & mask, sz);
}

/*===========================================================================
 * Lifecycle
 *===========================================================================*/

sim_context_t* lib65816_sim_create(void) {
    sim_context_t *ctx = (sim_context_t*)calloc(1, sizeof(sim_context_t));
    if (ctx) {
        lib65816_sim_reset(ctx);
    }
    return ctx;
}

void lib65816_sim_destroy(sim_context_t *ctx) {
    if (!ctx) return;
    
    for (int i = 0; i < 65536; i++) {
        if (ctx->banks[i]) {
            free(ctx->banks[i]);
        }
    }
    free(ctx);
}

void lib65816_sim_reset(sim_context_t *ctx) {
    if (!ctx) return;
    
    /* Reset registers to power-on state */
    memset(&ctx->regs, 0, sizeof(sim_regs_t));
    ctx->regs.e = true;
    ctx->regs.e32 = false;
    ctx->regs.p = 0x34; /* IRQ disable, M=1, X=1 */
    ctx->regs.s = 0x01FF;
    
    /* Read reset vector */
    uint16_t reset_vector = lib65816_sim_read16(ctx, 0xFFFC);
    if (reset_vector == 0) reset_vector = 0x8000; /* Default if vector empty */
    
    ctx->regs.pc = reset_vector;
    ctx->regs.pbr = 0;
    ctx->regs.dbr = 0;
    
    ctx->regs.stopped = false;
    ctx->stop_reason = SIM_STOP_NONE;
    ctx->cycles = 0;
    ctx->unknown_opcode = 0;
    ctx->unknown_opcode_pc = 0;
    /* trap_bank_e1 is left as caller-set (not reset) so a configured
     * trap survives lib65816_sim_reset.  last_tool_call/count reset. */
    ctx->last_tool_call = 0;
    ctx->toolbox_call_count = 0;
    ctx->captured_output_len = 0;
    ctx->captured_output[0] = '\0';
    ctx->console_input_pos = 0;      /* RT-09: the text itself is caller-set */
    ctx->console_input_overrun = 0;
    ctx->next_handle_addr = 0;  /* lazily initialized to $9000 on first NewHandle */
    ctx->next_heap_addr = 0;    /* lazily initialized to $A000 */
    ctx->sane_dp = 0;
    ctx->sane_dp_unowned = 0;
    ctx->owned_count = 0;       /* check_sane_dp itself is caller-set */

    /* Sync cached CPU state */
    cpu_state_init(&ctx->cpu_state);
}

void lib65816_sim_add_owned(sim_context_t *ctx, uint32_t lo, uint32_t len) {
    if (!ctx || len == 0) return;
    if (ctx->owned_count >= sizeof ctx->owned_lo / sizeof ctx->owned_lo[0]) return;
    ctx->owned_lo[ctx->owned_count] = lo;
    ctx->owned_hi[ctx->owned_count] = lo + len;
    ctx->owned_count++;
}

/* Is [lo, lo+len) inside one owned range?  Ledger LOOPA-01. */
static bool sim_is_owned(const sim_context_t *ctx, uint32_t lo, uint32_t len) {
    for (uint32_t i = 0; i < ctx->owned_count; i++)
        if (lo >= ctx->owned_lo[i] && lo + len <= ctx->owned_hi[i])
            return true;
    return false;
}

/*===========================================================================
 * Execution
 *===========================================================================*/

/* ---------------------------------------------------------------------------
 * Cycle penalties.  Ledger SIM-06.
 *
 * This simulator counted cycles from a per-opcode constant in the opcode
 * table, with no adjustment for operand width, page crossing or direct-page
 * alignment.  Every one of ten probes came out low against a bus-driven
 * reference: `LDA #imm` with M=0 counted 2 where the datasheet says 3,
 * `INC abs` with M=0 counted 6 against 8, `ASL abs,X` 7 against 9.
 *
 * The base table is correct for 8-bit emulation mode -- which is what
 * `test_cycles` exercises, and why the gap went unnoticed -- so the fix is
 * additive: compute the datasheet's conditional penalties and add them.
 *
 * The penalties, per the W65C816 data sheet:
 *   +1  16-bit accumulator operand (M=0) on a memory or immediate access
 *   +2  16-bit read-modify-write on memory (M=0)
 *   +1  16-bit index operand (X=0) for the index loads/stores/compares
 *   +1  direct-page access when DL != 0 (the low byte of D is non-zero)
 *   +1  abs,X / abs,Y / (dp),Y when the index add crosses a page, or X=0
 *   +1  a taken branch that crosses a page, in emulation mode only
 *   +1  PHA/PLA with M=0, PHX/PHY/PLX/PLY with X=0
 *
 * Note what this does NOT claim: cycle counts are still derived from a table
 * plus rules, not from modelling the bus.  That is enough to be right about
 * the cases above and is not a general guarantee.
 * ------------------------------------------------------------------------- */
/*=======================================================================
 * SANE / FP816 model.  Ledger SIM-10.
 *
 * Every bank-$E1 tool call was stubbed to "success, do nothing", which
 * meant SANE was not emulated at all -- so no in-repo harness could
 * observe what the runtime's floating-point routines actually computed.
 * That gap is named as the blocker in two ledger entries: RT-01 (whose
 * `float_const_store` attribution had to be RETRACTED because nothing
 * could measure it) and CC-03 (severity 1, whose value claim is still
 * unverified for the same reason).  A float defect in `rt.s`, `libcg` or
 * either compiler was invisible by construction.
 *
 * This models the two tool sets the runtime actually calls:
 *
 *   $090A  FP816    core arithmetic and format conversion
 *   $0B0A  ELEMS816 transcendentals
 *
 * Calling convention, taken from `stdlib/runtime/rt.s` (the caller) and
 * `docs/api/toolbox/SANE.md` (the owned reference).  Arguments are pushed
 * deepest-first as SrcAddr(4), DstAddr(4), OPWORD(2); the tool reads
 * through the pointers, updates *DstAddr IN PLACE, and removes all of it.
 * ELEMS816 pushes DstAddr(4), OPWORD(2) only -- one operand, in place.
 * Interception happens BEFORE the JSL pushes a return address, so the
 * OPWORD sits at SP+1 (the same convention the NewHandle stub uses).
 *
 * OPWORD layout -- ledger LOOPA-01.  Taken from APPLE'S CODE, not from the
 * caller: GSToolbox/SANE/sane.asm `Eight16` does `pla / sta opword / xba /
 * tay / and #$7` for the operand format and `and #$1f` on the unswapped
 * word for the operation.  So bits 0-4 are the operation and bits 8-10 the
 * format of the non-Extended operand (the source of an arithmetic op or of
 * FOZ2X, the destination of FOX2Z); bits 12-14 are the Extended side and
 * are 0 for every call the runtime makes.  The codes are ORCA's E16.SANE
 * FFEXT $000, FFDBL $100, FFSGL $200, FFLNG $300, FFINT $400, FFCOMP $500.
 * Bits 5-7 are not read.
 *
 * This model used to read the format from bits 5-7 with LongInt = 5 and
 * Comp = 3, because it was written FROM rt.s, whose ten conversions used
 * that encoding (`~LTOF` = $00AE).  It agreed with the runtime and with
 * `rt_sane_format_codes`, which was written from the same document, and
 * all three were wrong: on the real SANE every conversion ran as Extended,
 * and a GS/OS-launched program's (int)(1.5*2.25*100.0) came back 0.  The
 * ELEMS816 operation codes had the same history (see below).
 *
 * PRECISION.  SANE Extended is the x87 80-bit format -- sign bit, 15-bit
 * biased exponent, and a 64-bit significand with an EXPLICIT integer bit.
 * Where the host `long double` is that same format (gcc/clang on x86) the
 * model is exact.  Where it is not (MSVC, where `long double` is `double`)
 * the significand is rounded to 53 bits on the way in, so a value needing
 * more than 53 bits of precision is approximated.  That is stated rather
 * than hidden: `lib65816_sim_sane_is_exact()` reports which of the two a
 * build got, and the tests assert values a double represents exactly, so
 * they mean the same thing on both.
 *=======================================================================*/

/* Is the host's long double the 80-bit format SANE Extended uses? */
bool lib65816_sim_set_console_input(sim_context_t *ctx, const char *text,
                                    size_t len) {
    if (!ctx || len > sizeof(ctx->console_input)) return false;
    if (len) memcpy(ctx->console_input, text, len);
    ctx->console_input_len = (uint32_t)len;
    ctx->console_input_pos = 0;
    ctx->console_input_overrun = 0;
    ctx->console_input_set = true;
    return true;
}

bool lib65816_sim_sane_is_exact(void) {
    return LDBL_MANT_DIG == 64;
}

/* OPWORD bits 8-10 (ORCA E16.SANE FFxxx >> 8).  Ledger LOOPA-01. */
#define SANE_FMT_EXTENDED 0
#define SANE_FMT_DOUBLE   1
#define SANE_FMT_SINGLE   2
#define SANE_FMT_LONGINT  3
#define SANE_FMT_INTEGER  4
#define SANE_FMT_COMP     5

/* Read a 10-byte SANE Extended value.  Explicit-integer-bit format: the
 * significand is a whole 64-bit integer, so the value is
 * significand x 2^(exponent - 16383 - 63). */
static long double sane_read_ext(sim_context_t *ctx, uint32_t addr) {
    uint64_t sig = 0;
    for (int i = 7; i >= 0; i--)
        sig = (sig << 8) | lib65816_sim_read8(ctx, addr + (uint32_t)i);
    uint16_t se = (uint16_t)(lib65816_sim_read8(ctx, addr + 8) |
                             (lib65816_sim_read8(ctx, addr + 9) << 8));
    int sign = (se & 0x8000) ? -1 : 1;
    int exp = se & 0x7FFF;

    if (exp == 0x7FFF) {
        if ((sig & 0x7FFFFFFFFFFFFFFFULL) == 0)
            return sign < 0 ? -INFINITY : INFINITY;
        return NAN;
    }
    if (exp == 0 && sig == 0) return sign < 0 ? -0.0L : 0.0L;
    /* ldexpl on a 64-bit integer significand is exact when the host type
     * can hold it, and correctly rounded when it cannot. */
    return (long double)sign * ldexpl((long double)sig, exp - 16383 - 63);
}

static void sane_write_ext(sim_context_t *ctx, uint32_t addr, long double v) {
    uint64_t sig = 0;
    uint16_t se = 0;

    if (isnan(v)) {
        se = 0x7FFF;
        sig = 0xC000000000000000ULL;      /* quiet NaN */
    } else if (isinf(v)) {
        se = (uint16_t)(v < 0 ? 0xFFFF : 0x7FFF);
        sig = 0x8000000000000000ULL;
    } else if (v == 0.0L) {
        se = (uint16_t)(signbit(v) ? 0x8000 : 0x0000);
        sig = 0;
    } else {
        int sign = signbit(v) ? 1 : 0;
        long double a = fabsl(v);
        int e2 = 0;
        long double m = frexpl(a, &e2);   /* a = m * 2^e2, 0.5 <= m < 1 */
        /* Scale the significand to a whole 64-bit integer with the top bit
         * set: m * 2^64 lies in [2^63, 2^64). */
        long double scaled = ldexpl(m, 64);
        sig = (uint64_t)scaled;
        int exp = e2 - 1 + 16383;
        if (exp <= 0) {           /* underflow: denormal or zero */
            exp = 0;
            sig = 0;
        } else if (exp >= 0x7FFF) {
            exp = 0x7FFF;         /* overflow to infinity */
            sig = 0x8000000000000000ULL;
        }
        se = (uint16_t)((sign ? 0x8000 : 0) | (exp & 0x7FFF));
    }

    for (int i = 0; i < 8; i++)
        lib65816_sim_write8(ctx, addr + (uint32_t)i, (uint8_t)(sig >> (8 * i)));
    lib65816_sim_write8(ctx, addr + 8, (uint8_t)(se & 0xFF));
    lib65816_sim_write8(ctx, addr + 9, (uint8_t)(se >> 8));
}

/* Read/write the narrow formats a conversion names. */
static long double sane_read_fmt(sim_context_t *ctx, uint32_t addr, int fmt) {
    switch (fmt) {
        case SANE_FMT_EXTENDED:
            return sane_read_ext(ctx, addr);
        case SANE_FMT_DOUBLE: {
            uint64_t b = 0;
            double d;
            for (int i = 7; i >= 0; i--)
                b = (b << 8) | lib65816_sim_read8(ctx, addr + (uint32_t)i);
            memcpy(&d, &b, sizeof d);
            return (long double)d;
        }
        case SANE_FMT_SINGLE: {
            uint32_t b = 0;
            float f;
            for (int i = 3; i >= 0; i--)
                b = (b << 8) | lib65816_sim_read8(ctx, addr + (uint32_t)i);
            memcpy(&f, &b, sizeof f);
            return (long double)f;
        }
        case SANE_FMT_COMP: {
            uint64_t b = 0;
            for (int i = 7; i >= 0; i--)
                b = (b << 8) | lib65816_sim_read8(ctx, addr + (uint32_t)i);
            return (long double)(int64_t)b;
        }
        case SANE_FMT_INTEGER: {
            uint16_t b = (uint16_t)(lib65816_sim_read8(ctx, addr) |
                                    (lib65816_sim_read8(ctx, addr + 1) << 8));
            return (long double)(int16_t)b;
        }
        case SANE_FMT_LONGINT: {
            uint32_t b = 0;
            for (int i = 3; i >= 0; i--)
                b = (b << 8) | lib65816_sim_read8(ctx, addr + (uint32_t)i);
            return (long double)(int32_t)b;
        }
        default:
            return 0.0L;
    }
}

static void sane_write_fmt(sim_context_t *ctx, uint32_t addr, int fmt,
                           long double v) {
    switch (fmt) {
        case SANE_FMT_EXTENDED:
            sane_write_ext(ctx, addr, v);
            break;
        case SANE_FMT_DOUBLE: {
            double d = (double)v;
            uint64_t b;
            memcpy(&b, &d, sizeof b);
            for (int i = 0; i < 8; i++)
                lib65816_sim_write8(ctx, addr + (uint32_t)i, (uint8_t)(b >> (8 * i)));
            break;
        }
        case SANE_FMT_SINGLE: {
            float f = (float)v;
            uint32_t b;
            memcpy(&b, &f, sizeof b);
            for (int i = 0; i < 4; i++)
                lib65816_sim_write8(ctx, addr + (uint32_t)i, (uint8_t)(b >> (8 * i)));
            break;
        }
        case SANE_FMT_COMP: {
            /* SANE's round-to-nearest-even, which is what FOX2Z does; the
             * runtime's ~FTOQ relies on it (`~Round` shares the path). */
            uint64_t b = (uint64_t)(int64_t)nearbyintl(v);
            for (int i = 0; i < 8; i++)
                lib65816_sim_write8(ctx, addr + (uint32_t)i, (uint8_t)(b >> (8 * i)));
            break;
        }
        case SANE_FMT_INTEGER: {
            uint16_t b = (uint16_t)(int16_t)nearbyintl(v);
            lib65816_sim_write8(ctx, addr,     (uint8_t)(b & 0xFF));
            lib65816_sim_write8(ctx, addr + 1, (uint8_t)(b >> 8));
            break;
        }
        case SANE_FMT_LONGINT: {
            uint32_t b = (uint32_t)(int32_t)nearbyintl(v);
            for (int i = 0; i < 4; i++)
                lib65816_sim_write8(ctx, addr + (uint32_t)i, (uint8_t)(b >> (8 * i)));
            break;
        }
        default:
            break;
    }
}

/* A SANE decimal record's value.  Ledger PC-24.  Layout and rules from
 * Apple's D2B (GSToolbox/SANE/sane.asm, Kenton Hanson 1986): the sign is the
 * WORD at 0 (nonzero = negative), the exponent the signed word at 2, and the
 * significand a length-prefixed digit string at 4 (BgnSgDg), of which at
 * most 28 digits (SigDigLn) are read.  An empty string or one starting with
 * '0' is zero; 'I' is infinity; 'N' is a NaN.  The value is
 * sig * 10^exp, correctly rounded by the host's strtold. */
static long double sane_read_decimal(sim_context_t *ctx, uint32_t addr) {
    bool neg = lib65816_sim_read16(ctx, addr) != 0;
    int16_t exp = (int16_t)lib65816_sim_read16(ctx, addr + 2);
    unsigned len = lib65816_sim_read8(ctx, addr + 4);
    if (len > 28) len = 28;
    char buf[48];
    unsigned n = 0;
    for (unsigned i = 0; i < len; i++)
        buf[n++] = (char)lib65816_sim_read8(ctx, addr + 5 + i);
    long double v;
    if (n == 0 || buf[0] == '0') {
        v = 0.0L;
    } else if ((buf[0] & 0xDF) == 'I') {
        v = INFINITY;
    } else if ((buf[0] & 0xDF) == 'N') {
        v = NAN;
    } else {
        snprintf(buf + n, sizeof(buf) - n, "e%d", exp);
        v = strtold(buf, NULL);
    }
    return neg ? -v : v;
}

/* FP816 ($090A) operation codes, low five bits of the OPWORD. */
#define FO_ADD   0x00
#define FO_SUB   0x02
#define FO_MUL   0x04
#define FO_DIV   0x06
#define FO_D2B   0x09
#define FO_REM   0x0C
#define FO_NEG   0x0D
#define FO_Z2X   0x0E
#define FO_ABS   0x0F
#define FO_X2Z   0x10
#define FO_SQRT  0x12
#define FO_TTI   0x16

/* ELEMS816 ($0B0A) operation codes -- ledger LOOPA-01.  From Apple's
 * GSToolbox/SANE/elems.asm: ElemCtrl pulls the low byte of the OPWORD and
 * halves it into ELEMSTAB, whose entries run LNX LOG2X LN1X LOG21X EXPX
 * EXP2X EXP1X EXP21X XPWRI XPWRY COMPOUND ANNUITY ATANX SINX COSX TANX
 * RANDOMX; ORCA's E16.SANE agrees (FOATANX $18, FOSINX $1A, FOCOSX $1C,
 * FOTANX $1E).  These read SINX $18, COSX $1A, ATANX $1E -- copied from
 * rt.s and docs/api/toolbox/SANE.md, which had the same table one slot off
 * -- so on real SANE the runtime's sin computed atan, cos computed sin and
 * atan computed tan while this model agreed with it. */
#define EL_LNX    0x00
#define EL_EXPX   0x08
#define EL_ATANX  0x18
#define EL_SINX   0x1A
#define EL_COSX   0x1C
#define EL_TANX   0x1E

/* SANE decimal conversions.  Ledger P-sane-dec.  Rules from Apple's code,
 * GSToolbox/SANE/sane.asm, not from docs/api/toolbox/SANE.md (whose
 * Dec2Str/Str2Dec entries named no DecForm and other call numbers):
 *
 *   B2D (FP816 opcode $0B; FX2DEC = FFEXT+FOB2D): pops the decimal record,
 *     the source, the format.  DecForm is style (word: 0 FLOAT, else FIXED)
 *     and digits (signed word).  FLOAT gives `digits` significant digits
 *     (at least one), FIXED gives `digits` places after the point.  Zero is
 *     sig "0"; infinity "I"; a NaN "N".  The model rounds with the host's
 *     printf (to nearest), as SANE's default rounding direction does.
 *   DecStr816 ($0A0A) opcodes (FOPSTR2DEC 0, FODEC2STR 1, FOCSTR2DEC 2):
 *     Str2Dec saves its return and pulls validPrefix, decimal, index and the
 *     Pascal string pointers; Dec2Str pulls the string, decimal and format
 *     pointers.  Dec2Str's text: '-' when negative, else a blank in FLOAT
 *     style and nothing in FIXED; FLOAT is d[.ddd][zeros]e+n / e-n with
 *     n = exp + length - 1; FIXED places the point by exp (0.0ddd when
 *     exp + length <= 0) and pads to `digits` places; a length of 0 or more
 *     than 28, an exponent outside -128..127 in FIXED style, or more than 80
 *     characters is the string "?".  CStr2Dec and NaN text are not modelled
 *     (counted in sane_unmodelled). */
#define FO_B2D 0x0B

static void sane_put_decimal(sim_context_t *ctx, uint32_t addr, bool neg,
                             int exp, const char *sig) {
    size_t len = strlen(sig);
    if (len > 28) len = 28;
    lib65816_sim_write16(ctx, addr, neg ? 1 : 0);
    lib65816_sim_write16(ctx, addr + 2, (uint16_t)(int16_t)exp);
    lib65816_sim_write8(ctx, addr + 4, (uint8_t)len);
    for (size_t i = 0; i < len; i++)
        lib65816_sim_write8(ctx, addr + 5 + (uint32_t)i, (uint8_t)sig[i]);
}

static void sane_b2d(sim_context_t *ctx, uint32_t fmt_addr, uint32_t src,
                     uint32_t dec) {
    int style = lib65816_sim_read16(ctx, fmt_addr);
    int digits = (int16_t)lib65816_sim_read16(ctx, fmt_addr + 2);
    long double v = sane_read_ext(ctx, src);
    bool neg = signbit(v) != 0;
    long double a = fabsl(v);
    char buf[160], sig[64];
    int exp = 0, n = 0;
    if (isnan(v)) { sane_put_decimal(ctx, dec, neg, 0, "N"); return; }
    if (isinf(v)) { sane_put_decimal(ctx, dec, neg, 0, "I"); return; }
    if (a == 0.0L) { sane_put_decimal(ctx, dec, neg, 0, "0"); return; }
    if (style == 0) {
        int nd = digits < 1 ? 1 : (digits > 28 ? 28 : digits);
        snprintf(buf, sizeof buf, "%.*Le", nd - 1, a);
        char *e = strchr(buf, 'e');
        for (char *p = buf; e && p < e; p++)
            if (*p >= '0' && *p <= '9') sig[n++] = *p;
        sig[n] = 0;
        exp = (e ? atoi(e + 1) : 0) - (nd - 1);
    } else if (digits >= 0 && digits <= 60) {
        snprintf(buf, sizeof buf, "%.*Lf", digits, a);
        for (char *p = buf; *p && n < 63; p++)
            if (*p >= '0' && *p <= '9' && (n || *p != '0')) sig[n++] = *p;
        sig[n] = 0;
        exp = -digits;
        if (n == 0) { sig[n++] = '0'; sig[n] = 0; exp = 0; }
        if (n > 28) ctx->sane_unmodelled++;   /* SANE's overflow form */
    } else {
        ctx->sane_unmodelled++;
        sig[0] = '0'; sig[1] = 0;
    }
    sane_put_decimal(ctx, dec, neg, exp, sig);
}

static void sane_put_pstr(sim_context_t *ctx, uint32_t addr, const char *s) {
    size_t len = strlen(s);
    lib65816_sim_write8(ctx, addr, (uint8_t)len);
    for (size_t i = 0; i < len; i++)
        lib65816_sim_write8(ctx, addr + 1 + (uint32_t)i, (uint8_t)s[i]);
}

static void sane_dec2str(sim_context_t *ctx, uint32_t fmt_addr, uint32_t dec,
                         uint32_t dst) {
    bool fixed = (lib65816_sim_read16(ctx, fmt_addr) & 0xFF) != 0;
    int digits = (int16_t)lib65816_sim_read16(ctx, fmt_addr + 2);
    bool neg = (lib65816_sim_read16(ctx, dec) & 1) != 0;
    int exp = (int16_t)lib65816_sim_read16(ctx, dec + 2);
    int len = lib65816_sim_read8(ctx, dec + 4);
    char sig[32], out[200];
    int n = 0;
    if (digits < -128 || digits > 127 || len == 0 || len > 28) {
        sane_put_pstr(ctx, dst, "?");
        return;
    }
    for (int i = 0; i < len; i++)
        sig[i] = (char)lib65816_sim_read8(ctx, dec + 5 + (uint32_t)i);
    if (neg) out[n++] = '-';
    else if (!fixed) out[n++] = ' ';
    char first = sig[0];
    if (first == '?') { sane_put_pstr(ctx, dst, "?"); return; }
    if (first == '0') { exp = 0; len = 1; }
    else if ((first & 0xDF) == 'N') {
        ctx->sane_unmodelled++;
        memcpy(out + n, "NAN", 3); n += 3; out[n] = 0;
        sane_put_pstr(ctx, dst, out);
        return;
    } else if ((first & 0xDF) == 'I') {
        memcpy(out + n, "INF", 3); n += 3; out[n] = 0;
        sane_put_pstr(ctx, dst, out);
        return;
    }
    if (!fixed) {
        out[n++] = sig[0];
        if (digits < 2) digits = 1;
        if (digits > 1 || len > 1) {
            out[n++] = '.';
            for (int i = 1; i < len; i++) out[n++] = sig[i];
        }
        for (int z = digits - len; z > 0 && n < 180; z--) out[n++] = '0';
        int e = exp + len - 1;
        n += snprintf(out + n, sizeof out - (size_t)n, "e%c%d",
                      e < 0 ? '-' : '+', e < 0 ? -e : e);
    } else {
        if (exp < -128 || exp > 127) { sane_put_pstr(ctx, dst, "?"); return; }
        int t = exp + len;
        if (t <= 0) {
            out[n++] = '0'; out[n++] = '.';
            for (int z = -t; z > 0 && n < 180; z--) out[n++] = '0';
            for (int i = 0; i < len && n < 180; i++) out[n++] = sig[i];
        } else if (exp < 0) {
            for (int i = 0; i < t; i++) out[n++] = sig[i];
            out[n++] = '.';
            for (int i = t; i < len; i++) out[n++] = sig[i];
        } else {
            for (int i = 0; i < len; i++) out[n++] = sig[i];
            for (int z = exp; z > 0 && n < 180; z--) out[n++] = '0';
            exp = 0;
            if (digits > 0) out[n++] = '.';
        }
        for (int z = exp + digits; z > 0 && n < 180; z--) out[n++] = '0';
    }
    out[n] = 0;
    sane_put_pstr(ctx, dst, n > 80 ? "?" : out);
}

static void sane_str2dec(sim_context_t *ctx, uint32_t str, uint32_t idx_addr,
                         uint32_t dec, uint32_t vp_addr) {
    int len = lib65816_sim_read8(ctx, str);
    int i = (int16_t)lib65816_sim_read16(ctx, idx_addr);
    int start = i;
#define CH(k) ((char)lib65816_sim_read8(ctx, str + (uint32_t)(k)))
    while (i <= len && (CH(i) == ' ' || CH(i) == '\t')) i++;
    bool neg = false;
    if (i <= len && (CH(i) == '+' || CH(i) == '-')) { neg = CH(i) == '-'; i++; }
    if (i + 2 <= len && (CH(i) & 0xDF) == 'I' && (CH(i + 1) & 0xDF) == 'N' &&
        (CH(i + 2) & 0xDF) == 'F') {
        sane_put_decimal(ctx, dec, neg, 0, "I");
        i += 3;
    } else {
        char sig[32];
        int n = 0, exp = 0, ndig = 0;
        bool dot = false;
        for (; i <= len; i++) {
            char c = CH(i);
            if (c == '.' && !dot) { dot = true; continue; }
            if (c < '0' || c > '9') break;
            ndig++;
            if (n == 0 && c == '0') { if (dot) exp--; continue; }
            if (n < 28) { sig[n++] = c; if (dot) exp--; }
            else if (!dot) exp++;
        }
        if (ndig && i <= len && (CH(i) & 0xDF) == 'E') {
            int j = i + 1, es = 1, ev = 0, ed = 0;
            if (j <= len && (CH(j) == '+' || CH(j) == '-')) { es = CH(j) == '-' ? -1 : 1; j++; }
            while (j <= len && CH(j) >= '0' && CH(j) <= '9' && ev < 100000) {
                ev = ev * 10 + (CH(j) - '0'); j++; ed++;
            }
            if (ed) { exp += es * ev; i = j; }
        }
        if (!ndig) {
            ctx->sane_unmodelled++;          /* SANE delivers a signalling NaN */
            sane_put_decimal(ctx, dec, neg, 0, "N");
            i = start;
        } else if (n == 0) {
            sane_put_decimal(ctx, dec, neg, 0, "0");
        } else {
            sig[n] = 0;
            sane_put_decimal(ctx, dec, neg, exp, sig);
        }
    }
#undef CH
    lib65816_sim_write16(ctx, idx_addr, (uint16_t)i);
    lib65816_sim_write16(ctx, vp_addr, i > len ? 1 : 0);
}

/* DecStr816 ($0A0A).  `ctx->regs.s` points just below the OPWORD. */
static void sim_decstr_call(sim_context_t *ctx) {
    uint32_t sp = ctx->regs.s & 0xFFFF;
    uint16_t op = lib65816_sim_read16(ctx, (sp + 1) & 0xFFFF);
#define ARG(o) (lib65816_sim_read32(ctx, (sp + (o)) & 0xFFFF) & 0xFFFFFF)
    if (op == 0x0001) {
        sane_dec2str(ctx, ARG(11), ARG(7), ARG(3));
        ctx->regs.s += 14;
    } else if (op == 0x0000) {
        sane_str2dec(ctx, ARG(15), ARG(11), ARG(7), ARG(3));
        ctx->regs.s += 18;
    } else {
        ctx->sane_unmodelled++;
        ctx->regs.s += 18;
    }
#undef ARG
}

/* Execute one SANE call.  `ctx->regs.s` points just below the OPWORD. */
static void sim_sane_call(sim_context_t *ctx, uint16_t toolnum) {
    uint32_t sp = ctx->regs.s & 0xFFFF;
    uint16_t opword = lib65816_sim_read16(ctx, (sp + 1) & 0xFFFF);
    int op = opword & 0x1F;
    int fmt = (opword >> 8) & 0x07;   /* see "OPWORD layout" above */

    uint32_t dst = lib65816_sim_read32(ctx, (sp + 3) & 0xFFFF) & 0xFFFFFF;

    if (toolnum == 0x0A0A) {          /* DecStr816 -- ledger P-sane-dec */
        sim_decstr_call(ctx);
        return;
    }
    if (toolnum == 0x090A && op == FO_B2D) {
        /* Three addresses: decimal (top), source, format.  P-sane-dec. */
        uint32_t src3 = lib65816_sim_read32(ctx, (sp + 7) & 0xFFFF) & 0xFFFFFF;
        uint32_t fmt3 = lib65816_sim_read32(ctx, (sp + 11) & 0xFFFF) & 0xFFFFFF;
        sane_b2d(ctx, fmt3, src3, dst);
        ctx->regs.s += 14;
        return;
    }

    if (toolnum == 0x0B0A) {
        /* ELEMS816: one operand, updated in place.  DstAddr(4) + OPWORD(2).
         * The operation is the whole low byte (ElemCtrl's 8-bit PLA). */
        long double d = sane_read_ext(ctx, dst);
        switch (opword & 0xFF) {
            case EL_LNX:   d = logl(d);   break;
            case EL_EXPX:  d = expl(d);   break;
            case EL_SINX:  d = sinl(d);   break;
            case EL_COSX:  d = cosl(d);   break;
            case EL_ATANX: d = atanl(d);  break;
            case EL_TANX:  d = tanl(d);   break;
            default:
                ctx->sane_unmodelled++;
                ctx->regs.s += 6;
                return;
        }
        sane_write_ext(ctx, dst, d);
        ctx->regs.s += 6;
        return;
    }

    /* FP816 has BOTH arities, and the frame size differs with them.  The
     * one-address operations (SANE calls them monadic) push DstAddr(4) +
     * OPWORD(2) and update the destination in place; the two-address ones push
     * SrcAddr(4) as well.  `rt.s` uses both shapes -- `~Sqrt` and the FOTTI
     * step inside `~FTOI` are one-address, `~FADD` and the conversions are
     * two -- so a model that assumed a single frame size read its source
     * operand from four bytes of the caller's stack and then popped four bytes
     * too many.  That is exactly what `float_int_roundtrip` caught: `(int)7.0f`
     * came back 16418. */
    bool one_address = (op == FO_SQRT || op == FO_TTI ||
                        op == FO_NEG  || op == FO_ABS);
    if (one_address) {
        /* The operand's format is bits 8-10 here too (Eight16's `sqr` and
         * `tti` copy the source format to the destination's). */
        long double d = sane_read_fmt(ctx, dst, fmt);
        switch (op) {
            case FO_SQRT: d = sqrtl(d);  break;
            case FO_TTI:  d = truncl(d); break;
            case FO_NEG:  d = -d;        break;
            case FO_ABS:  d = fabsl(d);  break;
            default:      break;
        }
        sane_write_fmt(ctx, dst, fmt, d);
        ctx->regs.s += 6;
        return;
    }

    uint32_t src = lib65816_sim_read32(ctx, (sp + 7) & 0xFFFF) & 0xFFFFFF;

    switch (op) {
        case FO_D2B:
            /* Decimal record to binary.  Ledger PC-24.  The format bits name
             * the DESTINATION (D2B: `stx fence2 ;set destination format`). */
            sane_write_fmt(ctx, dst, fmt, sane_read_decimal(ctx, src));
            break;
        case FO_Z2X:
            /* Convert TO extended: the SOURCE carries the named format. */
            sane_write_ext(ctx, dst, sane_read_fmt(ctx, src, fmt));
            break;
        case FO_X2Z:
            /* Convert FROM extended: the DESTINATION carries it. */
            sane_write_fmt(ctx, dst, fmt, sane_read_ext(ctx, src));
            break;
        default: {
            /* Destination Extended; the SOURCE may be any format (FADDI,
             * FMULD ...: Eight16 unpacks it with the bits 8-10 format). */
            long double d = sane_read_ext(ctx, dst);
            long double s = sane_read_fmt(ctx, src, fmt);
            switch (op) {
                case FO_ADD:  d = d + s;              break;
                case FO_SUB:  d = d - s;              break;
                case FO_MUL:  d = d * s;              break;
                case FO_DIV:  d = d / s;              break;
                case FO_REM:  d = fmodl(d, s);        break;
                default:
                    /* An operation the model does not implement must not
                     * quietly return the destination unchanged -- that is the
                     * stub behaviour this whole model exists to replace.  Count
                     * it so a harness can assert none were hit. */
                    ctx->sane_unmodelled++;
                    ctx->regs.s += 10;
                    return;
            }
            sane_write_ext(ctx, dst, d);
            break;
        }
    }
    ctx->regs.s += 10;
}

static int sim_cycle_penalty(sim_context_t *ctx, const opcode_info_t *info,
                             uint32_t pc_long, bool m_flag, bool x_flag)
{
    if (!info) return 0;
    int p = 0;

    /* Which register's width governs this instruction's operand? */
    bool acc_width = false, idx_width = false, rmw = false, store = false;
    switch (info->mnemonic) {
        case I_ADC: case I_AND: case I_CMP: case I_EOR:
        case I_LDA: case I_ORA: case I_SBC: case I_BIT:
            acc_width = true; break;
        /* LOOPA-05 / A34: STZ stores M-width data, so Table 5-7 note (1)
         * "add 1 cycle for M=0" applies to it as to STA; it was missing. */
        case I_STA: case I_STZ:
            acc_width = true; store = true; break;
        case I_LDX: case I_LDY: case I_STX: case I_STY:
        case I_CPX: case I_CPY:
            idx_width = true; break;
        case I_ASL: case I_LSR: case I_ROL: case I_ROR:
        case I_INC: case I_DEC: case I_TSB: case I_TRB:
            rmw = true; break;
        case I_PHA: case I_PLA:
            if (!m_flag) p += 1;
            return p;
        case I_PHX: case I_PLX: case I_PHY: case I_PLY:
            if (!x_flag) p += 1;
            return p;
        case I_RTI:
            /* Table base is emulation (6). Native pulls PBR for +1 (datasheet 7). */
            if (!ctx->regs.e) p += 1;
            return p;
        default:
            break;
    }

    addr_mode_t am = info->addr_mode;
    bool is_memory = (am != AM_IMPLIED && am != AM_ACCUMULATOR
                      && am != AM_RELATIVE && am != AM_RELATIVE_LONG
                      && am != AM_BLOCK_MOVE);

    /* Width penalties. */
    if (acc_width && !m_flag && is_memory) p += 1;
    if (idx_width && !x_flag && is_memory) p += 1;
    if (rmw && !m_flag && am != AM_ACCUMULATOR && is_memory) p += 2;

    /* Direct page not page-aligned costs an extra cycle on every DP form. */
    if ((ctx->regs.dp & 0xFF) != 0) {
        switch (am) {
            case AM_DIRECT_PAGE: case AM_DP_X: case AM_DP_Y:
            case AM_DP_INDIRECT: case AM_DP_INDIRECT_X: case AM_DP_INDIRECT_Y:
            case AM_DP_INDIRECT_LONG: case AM_DP_INDIRECT_LONG_Y:
                p += 1;
                break;
            default: break;
        }
    }

    /* Index crossing a page boundary (or a 16-bit index) costs one more --
     * but NOT for read-modify-write, where that cycle is already in the base
     * count (ASL abs,X is 7 whether or not the index crosses a page), and NOT
     * for a store.  LOOPA-05 / A34: Table 5-7 note (4) is "Add 1 cycle for
     * indexing across page boundaries, or write, or X=0" -- ONE cycle (3a/4a
     * in rows 6a, 7 and 13) that a store always takes (7.5: it "becomes a
     * standard cycle for the Store instruction"), and the opcode table's
     * base counts for STA a,x / a,y / (d),y and STZ a,x (5/5/6/5) already
     * include it.  Adding it again made a page-crossing STA abs,X cost 6. */
    if (!rmw && !store &&
        (am == AM_ABSOLUTE_X || am == AM_ABSOLUTE_Y || am == AM_DP_INDIRECT_Y)) {
        if (!x_flag) {
            p += 1;
        } else {
            uint32_t base, idx;
            if (am == AM_DP_INDIRECT_Y) {
                uint8_t off = sim_fetch8(ctx, pc_long, 1);
                base = sim_dp_ptr16(ctx, off);
                idx  = ctx->regs.y & 0xFFFF;
            } else {
                base = sim_fetch16(ctx, pc_long, 1);
                idx  = (am == AM_ABSOLUTE_X ? ctx->regs.x : ctx->regs.y) & 0xFFFF;
            }
            if (((base & 0xFF00) != ((base + idx) & 0xFF00))) p += 1;
        }
    }
    return p;
}

int lib65816_sim_step(sim_context_t *ctx) {
    if (!ctx || ctx->regs.stopped) return 0;
    
    uint32_t pc_long = (ctx->regs.pbr << 16) | ctx->regs.pc;
    uint8_t opcode = cpu_rd8(ctx, pc_long);
    
    int bytes_consumed = 1;
    const opcode_info_t *info = lib65816_get_opcode(opcode);
    int cycles = info ? info->cycles : 2;
    
    /* Flag handling */
    bool m_flag = (ctx->regs.p & CPU_FLAG_M) || ctx->regs.e;
    /* Ledger SIM-06: the table's count is the 8-bit, page-aligned,
     * no-page-cross case.  Add the datasheet's conditional penalties. */
    {
        bool x_flag_c = (ctx->regs.p & CPU_FLAG_X) || ctx->regs.e;
        cycles += sim_cycle_penalty(ctx, info, pc_long, m_flag, x_flag_c);
    }
    
    /* Helper for branching */
    /* SIM-06: a taken branch costs one more when it crosses a page -- but only
     * in emulation mode.  In native mode the 65816 does not pay that penalty,
     * and adding it there would be a different wrong answer. */
    #define BRANCH(cond) do { \
        int8_t offset = (int8_t)sim_fetch8(ctx, pc_long, 1); \
        if (cond) { \
            uint16_t from = (uint16_t)(ctx->regs.pc + 2); \
            ctx->regs.pc += offset; \
            cycles += 1; \
            if (ctx->regs.e && \
                ((from & 0xFF00) != (((uint16_t)(from + offset)) & 0xFF00))) \
                cycles += 1; \
        } \
        bytes_consumed += 1; \
    } while(0)

    switch (opcode) {
        /* NOP */
        case 0xEA: break;

        /* BRK (trap) */
        case 0x00:
            ctx->stop_reason = SIM_STOP_BRK;
            ctx->regs.stopped = true;
            bytes_consumed = 2;
            break;

        /* COP (trap) */
        case 0x02:
            ctx->stop_reason = SIM_STOP_COP;
            ctx->regs.stopped = true;
            bytes_consumed = 2;
            break;
            
        /* Flag Ops */
        case 0x18: ctx->regs.p &= ~CPU_FLAG_C; break; /* CLC */
        case 0x38: ctx->regs.p |= CPU_FLAG_C; break;  /* SEC */
        case 0x58: ctx->regs.p &= ~CPU_FLAG_I; break; /* CLI */
        case 0x78: ctx->regs.p |= CPU_FLAG_I; break;  /* SEI */
        case 0xB8: ctx->regs.p &= ~CPU_FLAG_V; break; /* CLV */
        case 0xD8: ctx->regs.p &= ~CPU_FLAG_D; break; /* CLD */
        case 0xF8: ctx->regs.p |= CPU_FLAG_D; break;  /* SED */
        
        /* Branches */
        case 0x90: BRANCH(!(ctx->regs.p & CPU_FLAG_C)); break; /* BCC */
        case 0xB0: BRANCH(ctx->regs.p & CPU_FLAG_C); break;    /* BCS */
        case 0xF0: BRANCH(ctx->regs.p & CPU_FLAG_Z); break;    /* BEQ */
        case 0xD0: BRANCH(!(ctx->regs.p & CPU_FLAG_Z)); break; /* BNE */
        case 0x10: BRANCH(!(ctx->regs.p & CPU_FLAG_N)); break; /* BPL */
        case 0x30: BRANCH(ctx->regs.p & CPU_FLAG_N); break;    /* BMI */
        case 0x50: BRANCH(!(ctx->regs.p & CPU_FLAG_V)); break; /* BVC */
        case 0x70: BRANCH(ctx->regs.p & CPU_FLAG_V); break;    /* BVS */
        
        /* BRA (Branch Always).  The table's 3 already counts the taken-branch
         * cycle.  LOOPA-05 / A34: Table 5-7 row 20 lists BRA among the
         * branches subject to note (6), "Add 1 cycle if branch is taken
         * across page boundaries in 6502 emulation mode (E=1)"; BEQ paid it
         * here and BRA did not. */
        case 0x80: {
            int8_t offset = (int8_t)sim_fetch8(ctx, pc_long, 1);
            uint16_t from = (uint16_t)(ctx->regs.pc + 2);
            ctx->regs.pc += offset;
            if (ctx->regs.e &&
                ((from & 0xFF00) != (((uint16_t)(from + offset)) & 0xFF00)))
                cycles += 1;
            bytes_consumed += 1;
            break;
        }
        
        /* BRL (Branch Long Always) */
        case 0x82: {
            int16_t offset = (int16_t)sim_fetch16(ctx, pc_long, 1);
            ctx->regs.pc += offset;
            bytes_consumed += 2;
            break;
        }

        /* WDM (0x42) - ext32 Mode Switch */
        case 0x42: {
            uint8_t sig = sim_fetch8(ctx, pc_long, 1);
            if (sig == 0x32) ctx->regs.e32 = true;
            else if (sig == 0x00) ctx->regs.e32 = false;
            bytes_consumed = 2;
            break;
        }

        /* LDA Immediate */
        case 0xA9: 
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | sim_fetch8(ctx, pc_long, 1);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
                bytes_consumed += 1;
            } else if (ctx->regs.e32) {
                ctx->regs.a = sim_fetch32(ctx, pc_long, 1);
                update_p_flags(ctx, ctx->regs.a, 4);
                bytes_consumed += 4;
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | sim_fetch16(ctx, pc_long, 1);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
                bytes_consumed += 2;
            }
            break;
            
        /* ADC Immediate (0x69) */
        case 0x69: {
            if ((ctx->regs.p & CPU_FLAG_D) && !ctx->regs.e32) {  /* decimal ADC #imm */
                uint32_t dop = m_flag ? sim_fetch8(ctx, pc_long, 1)
                                       : sim_fetch16(ctx, pc_long, 1);
                sim_adc_decimal(ctx, dop, m_flag ? 1 : 2);
                bytes_consumed += m_flag ? 1 : 2;
                break;
            }
            uint32_t op;
            uint64_t sum;
            bool c = (ctx->regs.p & CPU_FLAG_C) != 0;

            if (m_flag) {
                op = sim_fetch8(ctx, pc_long, 1);
                sum = (ctx->regs.a & 0xFF) + op + c;
                if (sum > 0xFF) ctx->regs.p |= CPU_FLAG_C; else ctx->regs.p &= ~CPU_FLAG_C;
                uint32_t a8 = ctx->regs.a & 0xFF;
                uint32_t op8 = op & 0xFF;
                uint32_t sum8 = (uint32_t)sum & 0xFF;
                if (~(a8 ^ op8) & (a8 ^ sum8) & 0x80)
                    ctx->regs.p |= CPU_FLAG_V; else ctx->regs.p &= ~CPU_FLAG_V;
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | (sum & 0xFF);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
                bytes_consumed += 1;
            } else if (ctx->regs.e32) {
                op = sim_fetch32(ctx, pc_long, 1);
                sum = (uint64_t)ctx->regs.a + op + c;
                if (sum > 0xFFFFFFFF) ctx->regs.p |= CPU_FLAG_C; else ctx->regs.p &= ~CPU_FLAG_C;
                uint32_t sum32 = (uint32_t)sum;
                if (~(ctx->regs.a ^ op) & (ctx->regs.a ^ sum32) & 0x80000000)
                    ctx->regs.p |= CPU_FLAG_V; else ctx->regs.p &= ~CPU_FLAG_V;
                ctx->regs.a = (uint32_t)sum;
                update_p_flags(ctx, ctx->regs.a, 4);
                bytes_consumed += 4;
            } else {
                op = sim_fetch16(ctx, pc_long, 1);
                sum = (ctx->regs.a & 0xFFFF) + op + c;
                if (sum > 0xFFFF) ctx->regs.p |= CPU_FLAG_C; else ctx->regs.p &= ~CPU_FLAG_C;
                uint32_t a16 = ctx->regs.a & 0xFFFF;
                uint32_t op16 = op & 0xFFFF;
                uint32_t sum16 = (uint32_t)sum & 0xFFFF;
                if (~(a16 ^ op16) & (a16 ^ sum16) & 0x8000)
                    ctx->regs.p |= CPU_FLAG_V; else ctx->regs.p &= ~CPU_FLAG_V;
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | (sum & 0xFFFF);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
                bytes_consumed += 2;
            }
            break;
        }
        
        /* CMP Immediate (0xC9) */
        case 0xC9: {
            uint32_t op;
            if (m_flag) {
                op = sim_fetch8(ctx, pc_long, 1);
                uint32_t diff = (ctx->regs.a & 0xFF) - (op & 0xFF);
                if ((ctx->regs.a & 0xFF) >= op) ctx->regs.p |= CPU_FLAG_C; else ctx->regs.p &= ~CPU_FLAG_C;
                update_p_flags(ctx, diff & 0xFF, 1);
                bytes_consumed += 1;
            } else if (ctx->regs.e32) {
                op = sim_fetch32(ctx, pc_long, 1);
                uint64_t diff = (uint64_t)ctx->regs.a - op;
                if (ctx->regs.a >= op) ctx->regs.p |= CPU_FLAG_C; else ctx->regs.p &= ~CPU_FLAG_C;
                update_p_flags(ctx, (uint32_t)diff, 4);
                bytes_consumed += 4;
            } else {
                op = sim_fetch16(ctx, pc_long, 1);
                uint32_t diff = (ctx->regs.a & 0xFFFF) - (op & 0xFFFF);
                if ((ctx->regs.a & 0xFFFF) >= op) ctx->regs.p |= CPU_FLAG_C; else ctx->regs.p &= ~CPU_FLAG_C;
                update_p_flags(ctx, diff & 0xFFFF, 2);
                bytes_consumed += 2;
            }
            break;
        }

        /* STA Absolute */
        case 0x8D: {
            uint16_t addr = sim_fetch16(ctx, pc_long, 1);
            uint32_t target = (ctx->regs.dbr << 16) | addr;
            if (m_flag) {
                cpu_wr8(ctx, target, ctx->regs.a & 0xFF);
            } else {
                cpu_wr16(ctx, target, (uint16_t)ctx->regs.a);
            }
            bytes_consumed += 2;
            break;
        }
        
        /* STP (Stop) or WAI (Wait) */
        case 0xDB: /* STP */
            ctx->stop_reason = SIM_STOP_STP;
            ctx->regs.stopped = true;
            break;
        case 0xCB: /* WAI */
            ctx->stop_reason = SIM_STOP_WAI;
            ctx->regs.stopped = true;
            break;
            
        /* RTS */
        case 0x60: {
            /* SIM-03: a 16-bit read at s+1 does not wrap inside page 1; pull
             * the two bytes individually so an E-mode RTS at the page edge
             * returns to the right address. */
            uint8_t lo = sim_pull8(ctx);
            uint8_t hi = sim_pull8(ctx);
            ctx->regs.pc = (uint16_t)((hi << 8) | lo);
            bytes_consumed = 1;
            break;
        }

        /*-----------------------------------------------------------------
         * Stack / transfer / subroutine opcodes.  Minimal set needed to
         * execute libcg-emitted compiled code (prologue/epilogue/call).
         * All transfers/PHD/PLD are always 16-bit regardless of M flag
         * (per W65C816 datasheet).  Stack is bank 0 in native mode.
         *-----------------------------------------------------------------*/

        /* SBC Immediate (0xE9) — Phase 8: now computes V flag.
         * Signed-overflow for subtraction: V = (a ^ op) & (a ^ result) & sign_bit
         * (operands have different signs AND result differs from a). */
        case 0xE9: {
            if ((ctx->regs.p & CPU_FLAG_D) && !ctx->regs.e32) {  /* decimal SBC #imm */
                uint32_t dop = m_flag ? sim_fetch8(ctx, pc_long, 1)
                                       : sim_fetch16(ctx, pc_long, 1);
                sim_sbc_decimal(ctx, dop, m_flag ? 1 : 2);
                bytes_consumed += m_flag ? 1 : 2;
                break;
            }
            uint32_t op;
            bool c = (ctx->regs.p & CPU_FLAG_C) != 0;
            if (m_flag) {
                op = sim_fetch8(ctx, pc_long, 1);
                uint32_t a8 = ctx->regs.a & 0xFF;
                uint32_t diff = a8 - op - (c ? 0 : 1);
                if (diff < 0x100) ctx->regs.p |= CPU_FLAG_C; else ctx->regs.p &= ~CPU_FLAG_C;
                uint32_t res8 = diff & 0xFF;
                if ((a8 ^ op) & (a8 ^ res8) & 0x80)
                    ctx->regs.p |= CPU_FLAG_V; else ctx->regs.p &= ~CPU_FLAG_V;
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | res8;
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
                bytes_consumed += 1;
            } else if (ctx->regs.e32) {
                /* ext32 32-bit mode: 4-byte immediate (mirrors ADC 0x69). */
                op = sim_fetch32(ctx, pc_long, 1);
                uint64_t sub = (uint64_t)op + (c ? 0 : 1);
                if ((uint64_t)ctx->regs.a >= sub) ctx->regs.p |= CPU_FLAG_C;
                else ctx->regs.p &= ~CPU_FLAG_C;
                uint32_t res32 = (uint32_t)((uint64_t)ctx->regs.a - sub);
                if ((ctx->regs.a ^ op) & (ctx->regs.a ^ res32) & 0x80000000)
                    ctx->regs.p |= CPU_FLAG_V; else ctx->regs.p &= ~CPU_FLAG_V;
                ctx->regs.a = res32;
                update_p_flags(ctx, ctx->regs.a, 4);
                bytes_consumed += 4;
            } else {
                op = sim_fetch16(ctx, pc_long, 1);
                uint32_t a16 = ctx->regs.a & 0xFFFF;
                uint32_t diff = a16 - op - (c ? 0 : 1);
                if (diff < 0x10000) ctx->regs.p |= CPU_FLAG_C; else ctx->regs.p &= ~CPU_FLAG_C;
                uint32_t res16 = diff & 0xFFFF;
                if ((a16 ^ op) & (a16 ^ res16) & 0x8000)
                    ctx->regs.p |= CPU_FLAG_V; else ctx->regs.p &= ~CPU_FLAG_V;
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | res16;
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
                bytes_consumed += 2;
            }
            break;
        }

        /* ADC/SBC/CMP — memory forms (dp, abs, dp,X, abs,X, abs,Y).
         * Reads M-sized op from effective address; ADC adds with carry,
         * SBC subtracts with borrow, CMP compares (A - op, no writeback).
         * Sets C/N/Z flags appropriately. */
        case 0x65: case 0x75: case 0x6D: case 0x7D: case 0x79:  /* ADC dp/dp,X/abs/abs,X/abs,Y */
        case 0xE5: case 0xF5: case 0xED: case 0xFD: case 0xF9:  /* SBC dp/dp,X/abs/abs,X/abs,Y */
        case 0xC5: case 0xD5: case 0xCD: case 0xDD: case 0xD9:  /* CMP dp/dp,X/abs/abs,X/abs,Y */
        {
            uint8_t opc = cpu_rd8(ctx, pc_long);
            uint32_t addr;
            uint32_t wrap = SIM_A24;   /* $FFFF for the direct-page forms (A35) */
            int operand_bytes;
            /* low nibble pattern: 5=dp, 5+0x10=dp,X, D=abs, D+0x10=abs,X, 9=abs,Y */
            uint8_t lo = opc & 0x1F;
            if (lo == 0x05) {
                uint8_t off = sim_fetch8(ctx, pc_long, 1);
                addr = (ctx->regs.dp + off) & 0xFFFF;
                wrap = 0xFFFFu;
                operand_bytes = 1;
            } else if (lo == 0x15) {
                uint8_t off = sim_fetch8(ctx, pc_long, 1);
                addr = sim_dp_addr(ctx, off + (ctx->regs.x & 0xFFFF));
                wrap = 0xFFFFu;
                operand_bytes = 1;
            } else if (lo == 0x0D) {
                uint16_t off = sim_fetch16(ctx, pc_long, 1);
                addr = (ctx->regs.dbr << 16) | off;
                operand_bytes = 2;
            } else if (lo == 0x1D) {
                uint16_t off = sim_fetch16(ctx, pc_long, 1);
                addr = ((ctx->regs.dbr << 16) | off) + (ctx->regs.x & 0xFFFF);
                operand_bytes = 2;
            } else /* 0x19 */ {
                uint16_t off = sim_fetch16(ctx, pc_long, 1);
                addr = ((ctx->regs.dbr << 16) | off) + (ctx->regs.y & 0xFFFF);
                operand_bytes = 2;
            }
            uint32_t op = m_flag ? cpu_rd8(ctx, addr)
                                  : cpu_rd16w(ctx, addr, wrap);
            uint8_t fam = opc & 0xE0;  /* 0x60=ADC, 0xE0=SBC, 0xC0=CMP */
            bool c = (ctx->regs.p & CPU_FLAG_C) != 0;
            uint32_t mask = m_flag ? 0xFF : 0xFFFF;
            uint32_t bound = m_flag ? 0x100 : 0x10000;
            uint32_t sign_bit = m_flag ? 0x80 : 0x8000;
            uint32_t aval = ctx->regs.a & mask;
            if (fam == 0x60 && (ctx->regs.p & CPU_FLAG_D)) {  /* decimal ADC */
                sim_adc_decimal(ctx, op, m_flag ? 1 : 2);
            } else if (fam == 0x60) {  /* ADC */
                uint64_t sum = aval + op + (c ? 1 : 0);
                if (sum >= bound) ctx->regs.p |= CPU_FLAG_C;
                else              ctx->regs.p &= ~CPU_FLAG_C;
                /* Phase 8 — V flag: ADC overflow when (a,op) same sign
                 * AND result different sign.  Formula: ~(a^op) & (a^res) & sign */
                uint32_t res = (uint32_t)sum & mask;
                if (~(aval ^ op) & (aval ^ res) & sign_bit)
                    ctx->regs.p |= CPU_FLAG_V; else ctx->regs.p &= ~CPU_FLAG_V;
                if (m_flag) {
                    ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | (sum & 0xFF);
                    update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
                } else {
                    ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | (sum & 0xFFFF);
                    update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
                }
            } else if (fam == 0xE0 && (ctx->regs.p & CPU_FLAG_D)) {  /* decimal SBC */
                sim_sbc_decimal(ctx, op, m_flag ? 1 : 2);
            } else if (fam == 0xE0) {  /* SBC */
                uint32_t diff = aval - op - (c ? 0 : 1);
                if (diff < bound) ctx->regs.p |= CPU_FLAG_C;
                else              ctx->regs.p &= ~CPU_FLAG_C;
                /* Phase 8 — V flag: SBC overflow when (a,op) different
                 * signs AND result differs from a.  Formula: (a^op) & (a^res) & sign */
                uint32_t res = diff & mask;
                if ((aval ^ op) & (aval ^ res) & sign_bit)
                    ctx->regs.p |= CPU_FLAG_V; else ctx->regs.p &= ~CPU_FLAG_V;
                if (m_flag) {
                    ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | (diff & 0xFF);
                    update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
                } else {
                    ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | (diff & 0xFFFF);
                    update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
                }
            } else /* 0xC0 CMP */ {
                /* CMP affects N, Z, C only — NOT V (per W65C816 datasheet). */
                uint32_t diff = aval - op;
                if (aval >= op) ctx->regs.p |= CPU_FLAG_C;
                else            ctx->regs.p &= ~CPU_FLAG_C;
                update_p_flags(ctx, diff & mask, m_flag ? 1 : 2);
            }
            bytes_consumed += operand_bytes;
            break;
        }

        /* Transfer opcodes.
         *
         * Ledger SIM-04.  These used to be unconditionally 16-bit, with the
         * comment "all 16-bit, not M-sensitive".  That is true of the four
         * C/S/D transfers below and FALSE of the register transfers: on the
         * W65C816 the width of TAX/TAY/TXA/TYA/TSX comes from the DESTINATION's
         * size flag, and TXS is special-cased in emulation mode.  Measured
         * against a second implementation: TAX with X=1 and A=$1234 put $1234
         * into X here and $34 on the reference core.  TXS is different: native
         * mode always transfers the full 16-bit X (datasheet); a reference that
         * truncates to XL when X=1 is the one that diverges (LOOP-04 / GSQ).
         *
         * Note x_flag/m_flag already fold in emulation mode (E forces both). */
        case 0x3B: /* TSC: A = S  -- always 16-bit */
            ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | (ctx->regs.s & 0xFFFF);
            update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            break;
        case 0x1B: /* TCS: S = A  -- always 16-bit (E forces S high = $01) */
            ctx->regs.s = (ctx->regs.s & 0xFFFF0000) | (ctx->regs.a & 0xFFFF);
            if (ctx->regs.e) ctx->regs.s = 0x0100 | (ctx->regs.s & 0xFF);
            break;
        case 0x5B: /* TCD: DP = A  -- always 16-bit */
            ctx->regs.dp = (uint16_t)ctx->regs.a;
            update_p_flags(ctx, ctx->regs.dp, 2);
            break;
        case 0x7B: /* TDC: A = DP  -- always 16-bit */
            ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | ctx->regs.dp;
            update_p_flags(ctx, ctx->regs.dp, 2);
            break;
        case 0xAA: { /* TAX -- width from X */
            bool xf = (ctx->regs.p & CPU_FLAG_X) || ctx->regs.e;
            if (xf) {
                ctx->regs.x = (ctx->regs.x & 0xFFFFFF00) | (ctx->regs.a & 0xFF);
                update_p_flags(ctx, ctx->regs.x & 0xFF, 1);
            } else {
                ctx->regs.x = (ctx->regs.x & 0xFFFF0000) | (ctx->regs.a & 0xFFFF);
                update_p_flags(ctx, ctx->regs.x & 0xFFFF, 2);
            }
            break;
        }
        case 0xA8: { /* TAY -- width from X */
            bool xf = (ctx->regs.p & CPU_FLAG_X) || ctx->regs.e;
            if (xf) {
                ctx->regs.y = (ctx->regs.y & 0xFFFFFF00) | (ctx->regs.a & 0xFF);
                update_p_flags(ctx, ctx->regs.y & 0xFF, 1);
            } else {
                ctx->regs.y = (ctx->regs.y & 0xFFFF0000) | (ctx->regs.a & 0xFFFF);
                update_p_flags(ctx, ctx->regs.y & 0xFFFF, 2);
            }
            break;
        }
        case 0x8A: { /* TXA -- width from M */
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | (ctx->regs.x & 0xFF);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | (ctx->regs.x & 0xFFFF);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            break;
        }
        case 0x98: { /* TYA -- width from M */
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | (ctx->regs.y & 0xFF);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | (ctx->regs.y & 0xFFFF);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            break;
        }

        /* Push / Pull.  Stack in bank 0; PHA/PLA are M-sensitive, PHD/PLD
         * and PHB/PLB are fixed width. */
        case 0x48: /* PHA -- SIM-03: push per byte so E-mode wraps in page 1 */
            if (m_flag) {
                sim_push8(ctx, (uint8_t)(ctx->regs.a & 0xFF));
            } else {
                cpu_wr16_b0(ctx, (ctx->regs.s - 1) & 0xFFFF, ctx->regs.a & 0xFFFF);
                ctx->regs.s -= 2;
            }
            break;
        case 0x68: /* PLA -- SIM-03: pull per byte so E-mode wraps in page 1 */
            if (m_flag) {
                uint8_t v = sim_pull8(ctx);
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | v;
                update_p_flags(ctx, v, 1);
            } else {
                uint8_t lo = sim_pull8(ctx);
                uint8_t hi = sim_pull8(ctx);
                uint16_t v = (uint16_t)((hi << 8) | lo);
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | v;
                update_p_flags(ctx, v, 2);
            }
            break;
        case 0x0B: /* PHD */
            cpu_wr16_b0(ctx, (ctx->regs.s - 1) & 0xFFFF, ctx->regs.dp);
            ctx->regs.s -= 2;
            break;
        case 0x2B: /* PLD */
            ctx->regs.s += 2;
            ctx->regs.dp = cpu_rd16_b0(ctx, (ctx->regs.s - 1) & 0xFFFF);
            update_p_flags(ctx, ctx->regs.dp, 2);
            break;
        case 0x8B: /* PHB */
            cpu_wr8(ctx, ctx->regs.s & 0xFFFF, ctx->regs.dbr);
            ctx->regs.s -= 1;
            break;
        case 0xAB: /* PLB */
            ctx->regs.s += 1;
            ctx->regs.dbr = cpu_rd8(ctx, ctx->regs.s & 0xFFFF);
            update_p_flags(ctx, ctx->regs.dbr, 1);
            break;
        case 0x08: /* PHP -- a 6502 stack op: wraps in page 1 (7.1).  In
                    * emulation mode P already holds M=X=1 (sim_set_p), so
                    * bits 5 and 4 are pushed set, as silicon pushes them. */
            sim_push8(ctx, ctx->regs.p);
            break;

        case 0x28: /* PLP -- page-1 wrap in emulation mode (7.1); M/X forced
                    * to 1 there (2.8), index truncation via sim_set_p. */
            sim_set_p(ctx, sim_pull8(ctx));
            break;

        /* SEP / REP — set/reset P bits from immediate mask.  REP cannot clear
         * M or X in emulation mode (7.8.3.1); sim_set_p enforces it. */
        case 0xE2: /* SEP #imm */
            sim_set_p(ctx, (uint8_t)(ctx->regs.p | sim_fetch8(ctx, pc_long, 1)));
            bytes_consumed += 1;
            break;
        case 0xC2: /* REP #imm */
            sim_set_p(ctx, (uint8_t)(ctx->regs.p & ~sim_fetch8(ctx, pc_long, 1)));
            bytes_consumed += 1;
            break;

        /* JSL abs long (0x22): push PBR, PCH, PCL of return addr
         * (= address of last byte of JSL), then jump to 24-bit target.
         *
         * If trap_bank_e1 is enabled and the target lands in bank $E1
         * (the toolbox dispatcher) we intercept: log the call (X holds
         * the tool function code), zero A as success, and skip the JSL
         * entirely.  This lets crt0-linked programs run their TextStartUp
         * / SANEStartUp / QuitGS prologue without unknown-opcode trapping
         * inside ROM code we don't have loaded. */
        case 0x22: {
            uint32_t target = sim_fetch8(ctx, pc_long, 1) |
                              (sim_fetch8(ctx, pc_long, 2) << 8) |
                              ((uint32_t)sim_fetch8(ctx, pc_long, 3) << 16);
            if (ctx->trap_bank_e1 && ((target >> 16) & 0xFF) == 0xE1) {
                /* GS/OS dispatcher at $E100A8: inline call_num (2) +
                 * pBlock_ptr (4) = 6 bytes follow the JSL.  QuitGS
                 * stops the sim; other calls skip silently. */
                if ((target & 0xFFFF) == 0x00A8) {
                    uint16_t call_num = sim_fetch16(ctx, pc_long, 4);
                    ctx->last_tool_call = call_num;
                    ctx->toolbox_call_count++;
                    if (call_num == 0x2029) {
                        /* QuitGS — clean program termination */
                        ctx->stop_reason = SIM_STOP_QUIT_GSOS;
                        ctx->regs.stopped = true;
                        bytes_consumed = 0;
                        break;
                    }
                    /* Other GS/OS call: A=0 success, skip JSL+inline */
                    ctx->regs.a = (ctx->regs.a & 0xFFFF0000);
                    ctx->regs.p &= ~CPU_FLAG_C;
                    bytes_consumed = 10;  /* JSL(4) + call_num(2) + ptr(4) */
                    break;
                }
                /* Generic toolbox call: tool num in X, success return.
                 * Tier 2 stubs for specific TextTools functions: pull
                 * the would-be-printed char/string from the stack and
                 * append to ctx->captured_output for test inspection. */
                uint16_t toolnum = (uint16_t)(ctx->regs.x & 0xFFFF);
                ctx->last_tool_call = toolnum;
                ctx->toolbox_call_count++;
                if (toolnum == 0x180C) {
                    /* WriteChar (tool $0C, func $18) — char on stack as 16-bit */
                    uint16_t ch = cpu_rd16(ctx, (ctx->regs.s + 1) & 0xFFFF);
                    ctx->regs.s += 2;
                    if (ctx->captured_output_len + 1 < sizeof(ctx->captured_output)) {
                        ctx->captured_output[ctx->captured_output_len++] = (char)(ch & 0xFF);
                        ctx->captured_output[ctx->captured_output_len] = '\0';
                    }
                } else if (toolnum == 0x220C) {
                    /* ReadChar (tool $0C, func $22).  Ledger RT-09.  The
                     * caller pushes a result word and then the echo flag
                     * (Apple's Animation/InitSeg.aii: `pha / PushWord #0 /
                     * _ReadChar / pla`; APW TextTool.p `ReadChar(echoFlag)`).
                     * The tool removes the flag and leaves the character in
                     * the result word.  It used to fall to the generic stub,
                     * which removed nothing, so a caller that pushed only the
                     * result word stayed balanced here and lost two bytes of
                     * its stack on the machine. */
                    uint16_t echo = cpu_rd16(ctx, (ctx->regs.s + 1) & 0xFFFF);
                    ctx->regs.s += 2;
                    if (ctx->console_input_set) {
                        uint16_t ch = 0x0D;
                        if (ctx->console_input_pos < ctx->console_input_len)
                            ch = (uint8_t)ctx->console_input[ctx->console_input_pos++];
                        else
                            ctx->console_input_overrun++;
                        cpu_wr16(ctx, (ctx->regs.s + 1) & 0xFFFF, ch);
                        if (echo && ctx->captured_output_len + 1 < sizeof(ctx->captured_output)) {
                            ctx->captured_output[ctx->captured_output_len++] = (char)ch;
                            ctx->captured_output[ctx->captured_output_len] = '\0';
                        }
                    }
                } else if (toolnum == 0x1A0C) {
                    /* WriteCString (tool $0C, func $1A) — pointer on stack as 32-bit */
                    uint32_t ptr = cpu_rd32(ctx, (ctx->regs.s + 1) & 0xFFFF);
                    ctx->regs.s += 4;
                    /* Read NUL-terminated string from ptr; cap at remaining buffer */
                    while (ctx->captured_output_len + 1 < sizeof(ctx->captured_output)) {
                        uint8_t c = cpu_rd8(ctx, ptr++);
                        if (c == 0) break;
                        ctx->captured_output[ctx->captured_output_len++] = (char)c;
                    }
                    ctx->captured_output[ctx->captured_output_len] = '\0';
                } else if (toolnum == 0x0902) {
                    /* NewHandle (Memory Manager $0902).
                     * Args (deepest-first): result_space(4), size(4),
                     * userID(2), attributes(2), location(4) — total 16 bytes.
                     * Stub: bump-allocate a master pointer in $00:9000+
                     * pointing at heap memory in $00:A000+; write 4-byte
                     * handle (= master-pointer address) to result_space.
                     * Consume 12 bytes of non-result args.
                     *
                     * Layout from current SP (top):
                     *   SP+ 1.. 4: location (4)
                     *   SP+ 5.. 6: attributes (2)
                     *   SP+ 7.. 8: userID (2)
                     *   SP+ 9..12: size (4)
                     *   SP+13..16: result_space (4)
                     */
                    /* size is a 4-byte argument; read16 truncated allocations
                     * >= 64KB so the bump heap advanced too little and later
                     * blocks overlapped. */
                    uint32_t size = cpu_rd32(ctx, (ctx->regs.s + 9) & 0xFFFF);
                    /* Handle table at $C000, heap at $D000 — well above
                     * the linked program range ($8000..~$9500 for typical
                     * fixtures) to avoid collision with code/data.  Old
                     * defaults ($9000/$A000) sat too close to the linked
                     * rt.s helpers, so a stray return address that landed
                     * in the handle table region would execute the
                     * master-pointer bytes as opcodes (ptr_rec crash). */
                    uint32_t handle_addr = ctx->next_handle_addr ?
                                           ctx->next_handle_addr : 0x00C000;
                    uint32_t heap_addr = ctx->next_heap_addr ?
                                         ctx->next_heap_addr : 0x00D000;
                    /* Every block is the program's: record it, so a direct
                     * page handed to SANEStartUp from it counts as owned
                     * (ledger LOOPA-01).  The stub does not honour attrPage
                     * ($0004); test_memory_values' malloc_size_t relies on
                     * consecutive blocks being contiguous. */
                    ctx->next_handle_addr = handle_addr + 4;
                    ctx->next_heap_addr = heap_addr + size;
                    lib65816_sim_add_owned(ctx, heap_addr, size);
                    /* Write 24-bit master pointer (lo, hi, bank) at handle_addr */
                    cpu_wr8(ctx, handle_addr,     heap_addr & 0xFF);
                    cpu_wr8(ctx, handle_addr + 1, (heap_addr >> 8) & 0xFF);
                    cpu_wr8(ctx, handle_addr + 2, (heap_addr >> 16) & 0xFF);
                    cpu_wr8(ctx, handle_addr + 3, 0);
                    /* Consume 12 bytes of args */
                    ctx->regs.s += 12;
                    /* Write handle into result_space (now at SP+1..4) */
                    cpu_wr32(ctx, (ctx->regs.s + 1) & 0xFFFF, handle_addr);
                } else if (toolnum == 0x090A || toolnum == 0x0B0A ||
                           toolnum == 0x0A0A) {   /* DecStr816: P-sane-dec */
                    /* SANE FP816 / ELEMS816 -- modelled, not stubbed.
                     * Ledger SIM-10: the generic path below returns "success,
                     * do nothing", which for a floating-point call means the
                     * destination keeps whatever it held.  Every float result
                     * in every harness was therefore an artefact of the stub. */
                    sim_sane_call(ctx, toolnum);
                } else if (toolnum == 0x020A) {
                    /* SANEStartUp (tool $0A, func $02).  ONE word: the
                     * direct page.  Ledger LOOPA-01 corrects RT-04 here,
                     * which modelled TWO words (user ID + direct page) from
                     * docs/api/toolbox/SANE.md -- and matched crt0, which
                     * pushed both, so the sim stayed balanced while the real
                     * tool left a word behind.  Apple's own SaneStartup
                     * (external/GSOS_6.0.1_source/GSToolbox/SANE/sane.asm)
                     * reads `lda ZPToUse,s` with ZPToUse = RTL2+3 = 7 -- the
                     * single word above the two return addresses -- and
                     * exits through oEndCall2, which removes two bytes. */
                    uint16_t dp = lib65816_sim_read16(ctx, (ctx->regs.s + 1) & 0xFFFF);
                    ctx->sane_dp = dp;
                    if (ctx->check_sane_dp && !sim_is_owned(ctx, dp, 0x100))
                        ctx->sane_dp_unowned++;
                    ctx->regs.s += 2;
                } else if (toolnum == 0x0202) {
                    /* MMStartUp (tool $02, func $02): returns a user ID word
                     * in the result space the caller pushed.  Not used by crt0
                     * today, but a caller that does use it must not be left
                     * with its result space on the stack. */
                    cpu_wr16(ctx, (ctx->regs.s + 1) & 0xFFFF, 0x1001);
                } else if (toolnum == 0x0D0B) {
                    /* LongDivide (Integer Math $0D0B).  Ledger PC-tool-rec.
                     * Args (top first): divisor(4), dividend(4); result space
                     * (8, pushed first): quotient then remainder, which the
                     * caller pulls in that order (A.U.G/Finder: `_LongDivide
                     * / pla / sta BlocksIn1MB / plx / plx / plx`).  The stub
                     * divides as unsigned; its tests use operands where
                     * signed and unsigned agree.  A zero divisor is not
                     * modelled (both results 0). */
                    uint32_t divisor = cpu_rd32(ctx, (ctx->regs.s + 1) & 0xFFFF);
                    uint32_t dividend = cpu_rd32(ctx, (ctx->regs.s + 5) & 0xFFFF);
                    ctx->regs.s += 8;
                    uint32_t q = divisor ? dividend / divisor : 0;
                    uint32_t r = divisor ? dividend % divisor : 0;
                    cpu_wr32(ctx, (ctx->regs.s + 1) & 0xFFFF, q);
                    cpu_wr32(ctx, (ctx->regs.s + 5) & 0xFFFF, r);
                } else if (toolnum == 0x1002) {
                    /* DisposeHandle (Memory Manager $1002).
                     * Args: handle(4).  Just consume the 4 bytes; no
                     * actual freeing in our stub heap. */
                    ctx->regs.s += 4;
                } else if (toolnum == 0x1A02) {
                    /* FindHandle (Memory Manager $1A02).
                     * Args: ptr(4).  Result slot at SP+5..8 (deepest).
                     * The real GS/OS scans the master-pointer table for
                     * the handle whose dereference matches `ptr`.  Our
                     * heap stub bump-allocated handles at $9000+ and
                     * master pointers at $A000+; reverse-lookup by
                     * walking handle slots and comparing their stored
                     * master pointer.  Falls back to handle=ptr-0x1000
                     * if no match (good enough for ~DISPOSE which then
                     * passes the result to DisposeHandle, which our
                     * stub no-ops anyway).
                     *
                     * Stack discipline matters more than result fidelity:
                     * pre-fix this case was missing, so the FindHandle
                     * args and result slot sat unconsumed on the stack,
                     * desyncing ~DISPOSE's subsequent PLAs and causing
                     * a post-output crash (PC jumped to data memory). */
                    uint32_t in_ptr = cpu_rd32(ctx, (ctx->regs.s + 1) & 0xFFFF);
                    uint32_t found_handle = 0;
                    for (uint32_t h = 0xC000; h < ctx->next_handle_addr; h += 4) {
                        uint32_t mp = cpu_rd8(ctx, h) |
                                      (cpu_rd8(ctx, h + 1) << 8) |
                                      ((uint32_t)cpu_rd8(ctx, h + 2) << 16);
                        if (mp == in_ptr) { found_handle = h; break; }
                    }
                    /* Consume 4-byte pointer arg */
                    ctx->regs.s += 4;
                    /* Write handle into result_space (now at SP+1..4) */
                    cpu_wr32(ctx, (ctx->regs.s + 1) & 0xFFFF, found_handle);
                }
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000);
                ctx->regs.p &= ~CPU_FLAG_C;
                bytes_consumed = 4;
                break;
            }
            /* Address of the 4th byte of the JSL: PBR stays, the 16-bit PC wraps
             * inside the bank (datasheet 3.4; LOOPA-05 / A35). */
            uint32_t ret_pc = (pc_long & 0xFF0000u) | ((pc_long + 3) & 0xFFFFu);
            cpu_wr8(ctx, ctx->regs.s & 0xFFFF, (ret_pc >> 16) & 0xFF);
            cpu_wr8(ctx, (ctx->regs.s - 1) & 0xFFFF, (ret_pc >> 8) & 0xFF);
            cpu_wr8(ctx, (ctx->regs.s - 2) & 0xFFFF, ret_pc & 0xFF);
            ctx->regs.s -= 3;
            ctx->regs.pbr = (target >> 16) & 0xFF;
            ctx->regs.pc = target & 0xFFFF;
            bytes_consumed = 0;
            break;
        }

        /* RTL (0x6B): pull PCL, PCH, PBR; PC = pulled 16-bit + 1, PBR unchanged +0 */
        case 0x6B: {
            uint8_t pcl = cpu_rd8(ctx, (ctx->regs.s + 1) & 0xFFFF);
            uint8_t pch = cpu_rd8(ctx, (ctx->regs.s + 2) & 0xFFFF);
            uint8_t pbr = cpu_rd8(ctx, (ctx->regs.s + 3) & 0xFFFF);
            ctx->regs.s += 3;
            uint32_t ret = ((pch << 8) | pcl) + 1;
            ctx->regs.pc = ret & 0xFFFF;
            ctx->regs.pbr = pbr;
            bytes_consumed = 0;
            break;
        }

        /* JSR abs (0x20): push PCH, PCL of (PC+2 = last byte of JSR);
         * 16-bit jump within current bank. */
        case 0x20: {
            uint16_t target = sim_fetch16(ctx, pc_long, 1);
            uint32_t ret_pc = ctx->regs.pc + 2;  /* last byte of JSR */
            /* SIM-03: push through the helpers so each byte wraps inside
             * page 1 in emulation mode. */
            sim_push8(ctx, (uint8_t)((ret_pc >> 8) & 0xFF));
            sim_push8(ctx, (uint8_t)(ret_pc & 0xFF));
            ctx->regs.pc = target;
            bytes_consumed = 0;
            break;
        }

        /* LDA dp (0xA5) — load from direct page */
        case 0xA5: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.dp + off) & 0xFFFF;
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | cpu_rd8(ctx, addr);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | cpu_rd16_b0(ctx, addr);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            bytes_consumed += 1;
            break;
        }

        /* STA dp (0x85) — store to direct page */
        case 0x85: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.dp + off) & 0xFFFF;
            if (m_flag) {
                cpu_wr8(ctx, addr, ctx->regs.a & 0xFF);
            } else {
                cpu_wr16_b0(ctx, addr, ctx->regs.a & 0xFFFF);
            }
            bytes_consumed += 1;
            break;
        }

        /* ORA/AND/EOR stack-relative ($03/$23/$43): off,S.  libcg emits these
         * for bitwise or/and/xor (PC_BIO/PC_BAD/PC_BXR); they were missing and
         * halted the validator on any program using integer bitwise ops. */
        case 0x03: case 0x23: case 0x43: {
            uint8_t opc = cpu_rd8(ctx, pc_long);
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.s + off) & 0xFFFF;
            uint32_t op = m_flag ? cpu_rd8(ctx, addr)
                                  : cpu_rd16_b0(ctx, addr);
            sim_alu_acc(ctx, opc & 0xE0, op, m_flag);  /* 0x00 ORA/0x20 AND/0x40 EOR */
            bytes_consumed += 1;
            break;
        }

        /* ADC/SBC/CMP stack-relative ($63/$E3/$C3): off,S — M-flag sized.
         *
         * LOOPA-05 / A14: this used to be a bespoke binary-only copy of the
         * ALU and never looked at CPU_FLAG_D, so SED;SEC;SBC $01,S gave $0F
         * where every other SBC addressing mode gives the BCD $09.  Route it
         * through sim_alu_acc, which every other ALU addressing mode uses
         * and which dispatches to sim_adc_decimal / sim_sbc_decimal. */
        case 0x63: case 0xE3: case 0xC3: {
            uint8_t opc = cpu_rd8(ctx, pc_long);
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.s + off) & 0xFFFF;
            uint32_t op = m_flag ? cpu_rd8(ctx, addr)
                                  : cpu_rd16_b0(ctx, addr);
            sim_alu_acc(ctx, opc & 0xE0, op, m_flag);  /* 0x60 ADC/0xE0 SBC/0xC0 CMP */
            bytes_consumed += 1;
            break;
        }

        /* LDA (dp),Y (0xB1) — indirect-indexed.  Used by libcg's
         * large-frame code path: frame self-pointer at DP[$0C-$0D]
         * points to the frame base; Y holds the 16-bit offset. */
        case 0xB1: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint16_t ptr = sim_dp_ptr16(ctx, off);
            uint32_t addr = ((ctx->regs.dbr << 16) | ptr) + (ctx->regs.y & 0xFFFF);
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | cpu_rd8(ctx, addr);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | cpu_rd16(ctx, addr);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            bytes_consumed += 1;
            break;
        }

        /* STA (dp),Y (0x91) */
        case 0x91: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint16_t ptr = sim_dp_ptr16(ctx, off);
            uint32_t addr = ((ctx->regs.dbr << 16) | ptr) + (ctx->regs.y & 0xFFFF);
            if (m_flag) {
                cpu_wr8(ctx, addr, ctx->regs.a & 0xFF);
            } else {
                cpu_wr16(ctx, addr, ctx->regs.a & 0xFFFF);
            }
            bytes_consumed += 1;
            break;
        }

        /* STA (dp) (0x92) — DP indirect store (no index).  Used by
         * cciigs for indirect-pointer stores (e.g. *p = x). */
        case 0x92: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint16_t ptr = sim_dp_ptr16(ctx, off);
            uint32_t addr = (ctx->regs.dbr << 16) | ptr;
            if (m_flag) {
                cpu_wr8(ctx, addr, ctx->regs.a & 0xFF);
            } else {
                cpu_wr16(ctx, addr, ctx->regs.a & 0xFFFF);
            }
            bytes_consumed += 1;
            break;
        }

        /* LDA [dp] (0xA7) — indirect long, no index.  Reads 24-bit
         * pointer from DP+off, then loads value from that 24-bit
         * address (no DBR add — pointer is fully qualified). */
        case 0xA7: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t dp_addr = (ctx->regs.dp + off) & 0xFFFF;
            uint32_t target =
                  cpu_rd8(ctx, dp_addr)
                | (cpu_rd8(ctx, (dp_addr + 1) & 0xFFFF) << 8)
                | ((uint32_t)cpu_rd8(ctx, (dp_addr + 2) & 0xFFFF) << 16);
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | cpu_rd8(ctx, target);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | cpu_rd16(ctx, target);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            bytes_consumed += 1;
            break;
        }

        /* LDA [dp],Y (0xB7) — indirect long indexed Y. */
        case 0xB7: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t dp_addr = (ctx->regs.dp + off) & 0xFFFF;
            uint32_t target =
                  cpu_rd8(ctx, dp_addr)
                | (cpu_rd8(ctx, (dp_addr + 1) & 0xFFFF) << 8)
                | ((uint32_t)cpu_rd8(ctx, (dp_addr + 2) & 0xFFFF) << 16);
            target += (ctx->regs.y & 0xFFFF);
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | cpu_rd8(ctx, target);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | cpu_rd16(ctx, target);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            bytes_consumed += 1;
            break;
        }

        /* STA [dp] (0x87) — indirect long store. */
        case 0x87: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t dp_addr = (ctx->regs.dp + off) & 0xFFFF;
            uint32_t target =
                  cpu_rd8(ctx, dp_addr)
                | (cpu_rd8(ctx, (dp_addr + 1) & 0xFFFF) << 8)
                | ((uint32_t)cpu_rd8(ctx, (dp_addr + 2) & 0xFFFF) << 16);
            if (m_flag) cpu_wr8(ctx, target, ctx->regs.a & 0xFF);
            else        cpu_wr16(ctx, target, ctx->regs.a & 0xFFFF);
            bytes_consumed += 1;
            break;
        }

        /* STA [dp],Y (0x97) — indirect long indexed Y. */
        case 0x97: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t dp_addr = (ctx->regs.dp + off) & 0xFFFF;
            uint32_t target =
                  cpu_rd8(ctx, dp_addr)
                | (cpu_rd8(ctx, (dp_addr + 1) & 0xFFFF) << 8)
                | ((uint32_t)cpu_rd8(ctx, (dp_addr + 2) & 0xFFFF) << 16);
            target += (ctx->regs.y & 0xFFFF);
            if (m_flag) cpu_wr8(ctx, target, ctx->regs.a & 0xFF);
            else        cpu_wr16(ctx, target, ctx->regs.a & 0xFFFF);
            bytes_consumed += 1;
            break;
        }

        /* LDA (dp) (0xB2) — indirect (no index).  DP indirect. */
        case 0xB2: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint16_t ptr = sim_dp_ptr16(ctx, off);
            uint32_t addr = (ctx->regs.dbr << 16) | ptr;
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | cpu_rd8(ctx, addr);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | cpu_rd16(ctx, addr);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            bytes_consumed += 1;
            break;
        }

        /* LDA stack-relative (0xA3): LDA offset,S.  Stack in bank 0. */
        case 0xA3: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.s + off) & 0xFFFF;
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | cpu_rd8(ctx, addr);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | cpu_rd16_b0(ctx, addr);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            bytes_consumed += 1;
            break;
        }

        /* STA stack-relative (0x83) */
        case 0x83: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.s + off) & 0xFFFF;
            if (m_flag) {
                cpu_wr8(ctx, addr, ctx->regs.a & 0xFF);
            } else {
                cpu_wr16_b0(ctx, addr, ctx->regs.a & 0xFFFF);
            }
            bytes_consumed += 1;
            break;
        }

        /* LDA absolute long (0xAF): 3-byte operand */
        case 0xAF: {
            uint32_t addr = sim_fetch8(ctx, pc_long, 1) |
                            (sim_fetch8(ctx, pc_long, 2) << 8) |
                            ((uint32_t)sim_fetch8(ctx, pc_long, 3) << 16);
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | cpu_rd8(ctx, addr);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | cpu_rd16(ctx, addr);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            bytes_consumed += 3;
            break;
        }

        /* STA absolute long (0x8F) */
        case 0x8F: {
            uint32_t addr = sim_fetch8(ctx, pc_long, 1) |
                            (sim_fetch8(ctx, pc_long, 2) << 8) |
                            ((uint32_t)sim_fetch8(ctx, pc_long, 3) << 16);
            if (m_flag) {
                cpu_wr8(ctx, addr, ctx->regs.a & 0xFF);
            } else {
                cpu_wr16(ctx, addr, ctx->regs.a & 0xFFFF);
            }
            bytes_consumed += 3;
            break;
        }

        /* JMP absolute (0x4C): 16-bit jump within current bank */
        case 0x4C: {
            uint16_t target = sim_fetch16(ctx, pc_long, 1);
            ctx->regs.pc = target;
            bytes_consumed = 0;
            break;
        }

        /* JMP absolute long (0x5C): 24-bit jump, crosses banks */
        case 0x5C: {
            uint32_t target = sim_fetch8(ctx, pc_long, 1) |
                              (sim_fetch8(ctx, pc_long, 2) << 8) |
                              ((uint32_t)sim_fetch8(ctx, pc_long, 3) << 16);
            ctx->regs.pbr = (target >> 16) & 0xFF;
            ctx->regs.pc = target & 0xFFFF;
            bytes_consumed = 0;
            break;
        }

        /* JML [abs] (0xDC): absolute indirect long.  Operand is a
         * 16-bit address in bank 0; the 3 bytes there give low, high,
         * bank of the target.  Used by ~CALLIND for procedural-param
         * indirect calls. */
        case 0xDC: {
            uint16_t ind = sim_fetch16(ctx, pc_long, 1);
            uint32_t target = cpu_rd8(ctx, ind & 0xFFFF) |
                              (cpu_rd8(ctx, (ind + 1) & 0xFFFF) << 8) |
                              ((uint32_t)cpu_rd8(ctx, (ind + 2) & 0xFFFF) << 16);
            ctx->regs.pbr = (target >> 16) & 0xFF;
            ctx->regs.pc = target & 0xFFFF;
            bytes_consumed = 0;
            break;
        }

        /* JMP (abs) (0x6C): indirect through 16-bit pointer in bank 0 */
        case 0x6C: {
            uint16_t ind = sim_fetch16(ctx, pc_long, 1);
            ctx->regs.pc = cpu_rd16_b0(ctx, ind & 0xFFFF);
            bytes_consumed = 0;
            break;
        }

        /* JMP (abs,X) (0x7C): indexed indirect — used by cciigs switch
         * dispatch.  Reads the 16-bit pointer at (PBR:abs+X) and sets PC.
         * Same bank as the instruction (no DBR lookup). */
        case 0x7C: {
            uint16_t base = sim_fetch16(ctx, pc_long, 1);
            uint32_t ind = ((uint32_t)ctx->regs.pbr << 16)
                         | ((base + (ctx->regs.x & 0xFFFF)) & 0xFFFF);
            /* Both pointer bytes come from the program bank (7.9); the
             * second wraps inside it (A35). */
            ctx->regs.pc = (uint16_t)(cpu_rd8(ctx, ind) |
                (cpu_rd8(ctx, (ind & 0xFF0000u) | ((ind + 1) & 0xFFFFu)) << 8));
            bytes_consumed = 0;
            break;
        }

        /* CMP dp (0xC5) is handled by the unified ADC/SBC/CMP block above. */

        /* STA abs,X (0x9D) — store A to abs+X (DBR-relative). */
        case 0x9D: {
            uint16_t off = sim_fetch16(ctx, pc_long, 1);
            uint32_t addr = ((ctx->regs.dbr << 16) | off) + (ctx->regs.x & 0xFFFF);
            if (m_flag) cpu_wr8(ctx, addr, ctx->regs.a & 0xFF);
            else        cpu_wr16(ctx, addr, ctx->regs.a & 0xFFFF);
            bytes_consumed += 2;
            break;
        }
        /* STA abs,Y (0x99) */
        case 0x99: {
            uint16_t off = sim_fetch16(ctx, pc_long, 1);
            uint32_t addr = ((ctx->regs.dbr << 16) | off) + (ctx->regs.y & 0xFFFF);
            if (m_flag) cpu_wr8(ctx, addr, ctx->regs.a & 0xFF);
            else        cpu_wr16(ctx, addr, ctx->regs.a & 0xFFFF);
            bytes_consumed += 2;
            break;
        }
        /* LDA abs,X (0xBD) */
        case 0xBD: {
            uint16_t off = sim_fetch16(ctx, pc_long, 1);
            uint32_t addr = ((ctx->regs.dbr << 16) | off) + (ctx->regs.x & 0xFFFF);
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | cpu_rd8(ctx, addr);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | cpu_rd16(ctx, addr);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            bytes_consumed += 2;
            break;
        }
        /* LDA abs,Y (0xB9) */
        case 0xB9: {
            uint16_t off = sim_fetch16(ctx, pc_long, 1);
            uint32_t addr = ((ctx->regs.dbr << 16) | off) + (ctx->regs.y & 0xFFFF);
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | cpu_rd8(ctx, addr);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | cpu_rd16(ctx, addr);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            bytes_consumed += 2;
            break;
        }

        /* LDX abs (0xAE) — X-flag sensitive load from abs addr (DBR). */
        case 0xAE: {
            uint16_t off = sim_fetch16(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.dbr << 16) | off;
            if ((ctx->regs.p & CPU_FLAG_X) || ctx->regs.e) {
                ctx->regs.x = (ctx->regs.x & 0xFFFFFF00) | cpu_rd8(ctx, addr);
                update_p_flags(ctx, ctx->regs.x & 0xFF, 1);
            } else {
                ctx->regs.x = (ctx->regs.x & 0xFFFF0000) | cpu_rd16(ctx, addr);
                update_p_flags(ctx, ctx->regs.x & 0xFFFF, 2);
            }
            bytes_consumed += 2;
            break;
        }

        /* LDY abs (0xAC) — X-flag sensitive load from abs addr (DBR).
         * Emitted by libcg/Pascal for absolute-addressed loop counters
         * (e.g. LDY _si in ~INSERT shift loops).  Pairs with LDX abs above. */
        case 0xAC: {
            uint16_t off = sim_fetch16(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.dbr << 16) | off;
            if ((ctx->regs.p & CPU_FLAG_X) || ctx->regs.e) {
                ctx->regs.y = (ctx->regs.y & 0xFFFFFF00) | cpu_rd8(ctx, addr);
                update_p_flags(ctx, ctx->regs.y & 0xFF, 1);
            } else {
                ctx->regs.y = (ctx->regs.y & 0xFFFF0000) | cpu_rd16(ctx, addr);
                update_p_flags(ctx, ctx->regs.y & 0xFFFF, 2);
            }
            bytes_consumed += 2;
            break;
        }

        /* STX dp (0x86) — store X to direct page */
        case 0x86: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.dp + off) & 0xFFFF;
            if ((ctx->regs.p & CPU_FLAG_X) || ctx->regs.e) {
                cpu_wr8(ctx, addr, ctx->regs.x & 0xFF);
            } else {
                cpu_wr16_b0(ctx, addr, ctx->regs.x & 0xFFFF);
            }
            bytes_consumed += 1;
            break;
        }
        /* STY dp (0x84) */
        case 0x84: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.dp + off) & 0xFFFF;
            if ((ctx->regs.p & CPU_FLAG_X) || ctx->regs.e) {
                cpu_wr8(ctx, addr, ctx->regs.y & 0xFF);
            } else {
                cpu_wr16_b0(ctx, addr, ctx->regs.y & 0xFFFF);
            }
            bytes_consumed += 1;
            break;
        }
        /* LDX dp (0xA6) */
        case 0xA6: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.dp + off) & 0xFFFF;
            if ((ctx->regs.p & CPU_FLAG_X) || ctx->regs.e) {
                ctx->regs.x = (ctx->regs.x & 0xFFFFFF00) | cpu_rd8(ctx, addr);
                update_p_flags(ctx, ctx->regs.x & 0xFF, 1);
            } else {
                ctx->regs.x = (ctx->regs.x & 0xFFFF0000) | cpu_rd16_b0(ctx, addr);
                update_p_flags(ctx, ctx->regs.x & 0xFFFF, 2);
            }
            bytes_consumed += 1;
            break;
        }
        /* LDY dp (0xA4) */
        case 0xA4: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.dp + off) & 0xFFFF;
            if ((ctx->regs.p & CPU_FLAG_X) || ctx->regs.e) {
                ctx->regs.y = (ctx->regs.y & 0xFFFFFF00) | cpu_rd8(ctx, addr);
                update_p_flags(ctx, ctx->regs.y & 0xFF, 1);
            } else {
                ctx->regs.y = (ctx->regs.y & 0xFFFF0000) | cpu_rd16_b0(ctx, addr);
                update_p_flags(ctx, ctx->regs.y & 0xFFFF, 2);
            }
            bytes_consumed += 1;
            break;
        }

        /* STX abs (0x8E) */
        case 0x8E: {
            uint16_t off = sim_fetch16(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.dbr << 16) | off;
            if ((ctx->regs.p & CPU_FLAG_X) || ctx->regs.e) {
                cpu_wr8(ctx, addr, ctx->regs.x & 0xFF);
            } else {
                cpu_wr16(ctx, addr, ctx->regs.x & 0xFFFF);
            }
            bytes_consumed += 2;
            break;
        }

        /* LDA absolute (0xAD) — uses DBR */
        case 0xAD: {
            uint16_t off = sim_fetch16(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.dbr << 16) | off;
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | cpu_rd8(ctx, addr);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | cpu_rd16(ctx, addr);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            bytes_consumed += 2;
            break;
        }

        /* PEA abs (0xF4): push 16-bit immediate onto stack.  Used by
         * libcg to push constants in calling convention and to set up
         * address arguments. */
        case 0xF4: {
            uint16_t v = sim_fetch16(ctx, pc_long, 1);
            cpu_wr16_b0(ctx, (ctx->regs.s - 1) & 0xFFFF, v);
            ctx->regs.s -= 2;
            bytes_consumed += 2;
            break;
        }

        /* PEI dp (0xD4): push 16-bit value at direct-page offset. */
        case 0xD4: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint16_t v = cpu_rd16_b0(ctx, (ctx->regs.dp + off) & 0xFFFF);
            cpu_wr16_b0(ctx, (ctx->regs.s - 1) & 0xFFFF, v);
            ctx->regs.s -= 2;
            bytes_consumed += 1;
            break;
        }

        /* PER rel16 (0x62): push PC+3 + signed 16-bit offset.  Used to
         * push addresses of local labels for indirect calls. */
        case 0x62: {
            int16_t off = (int16_t)sim_fetch16(ctx, pc_long, 1);
            uint16_t v = (uint16_t)(ctx->regs.pc + 3 + off);
            cpu_wr16_b0(ctx, (ctx->regs.s - 1) & 0xFFFF, v);
            ctx->regs.s -= 2;
            bytes_consumed += 2;
            break;
        }

        /* X/Y register stack ops.  X and Y width follows X flag (0=16-bit). */
        case 0xDA: /* PHX */
            if ((ctx->regs.p & CPU_FLAG_X) || ctx->regs.e) {
                sim_push8(ctx, (uint8_t)(ctx->regs.x & 0xFF));   /* page-1 wrap in E (7.1) */
            } else {
                cpu_wr16_b0(ctx, (ctx->regs.s - 1) & 0xFFFF, ctx->regs.x & 0xFFFF);
                ctx->regs.s -= 2;
            }
            break;
        case 0xFA: /* PLX */
            if ((ctx->regs.p & CPU_FLAG_X) || ctx->regs.e) {
                uint8_t v = sim_pull8(ctx);   /* page-1 wrap in E (7.1) */
                ctx->regs.x = (ctx->regs.x & 0xFFFFFF00) | v;
                update_p_flags(ctx, v, 1);
            } else {
                ctx->regs.s += 2;
                uint16_t v = cpu_rd16_b0(ctx, (ctx->regs.s - 1) & 0xFFFF);
                ctx->regs.x = (ctx->regs.x & 0xFFFF0000) | v;
                update_p_flags(ctx, v, 2);
            }
            break;
        case 0x5A: /* PHY */
            if ((ctx->regs.p & CPU_FLAG_X) || ctx->regs.e) {
                sim_push8(ctx, (uint8_t)(ctx->regs.y & 0xFF));   /* page-1 wrap in E (7.1) */
            } else {
                cpu_wr16_b0(ctx, (ctx->regs.s - 1) & 0xFFFF, ctx->regs.y & 0xFFFF);
                ctx->regs.s -= 2;
            }
            break;
        case 0x7A: /* PLY */
            if ((ctx->regs.p & CPU_FLAG_X) || ctx->regs.e) {
                uint8_t v = sim_pull8(ctx);   /* page-1 wrap in E (7.1) */
                ctx->regs.y = (ctx->regs.y & 0xFFFFFF00) | v;
                update_p_flags(ctx, v, 1);
            } else {
                ctx->regs.s += 2;
                uint16_t v = cpu_rd16_b0(ctx, (ctx->regs.s - 1) & 0xFFFF);
                ctx->regs.y = (ctx->regs.y & 0xFFFF0000) | v;
                update_p_flags(ctx, v, 2);
            }
            break;

        /* Phase 9a — BIT (5 forms): N from bit-7 of op, V from bit-6 of
         * op, Z from (A & op) == 0.  Size follows M flag.  Immediate
         * form ($89) is special: ONLY updates Z (per W65C816 datasheet —
         * N and V are unchanged for BIT #imm). */
        case 0x24: /* BIT dp */
        case 0x2C: /* BIT abs */
        case 0x34: /* BIT dp,X */
        case 0x3C: /* BIT abs,X */
        {
            uint8_t opc = cpu_rd8(ctx, pc_long);
            uint32_t addr;
            uint32_t wrap = SIM_A24;   /* $FFFF for the direct-page forms (A35) */
            int operand_bytes;
            if (opc == 0x24) {
                uint8_t off = sim_fetch8(ctx, pc_long, 1);
                addr = (ctx->regs.dp + off) & 0xFFFF;
                wrap = 0xFFFFu;
                operand_bytes = 1;
            } else if (opc == 0x34) {
                uint8_t off = sim_fetch8(ctx, pc_long, 1);
                addr = sim_dp_addr(ctx, off + (ctx->regs.x & 0xFFFF));
                wrap = 0xFFFFu;
                operand_bytes = 1;
            } else if (opc == 0x2C) {
                uint16_t off = sim_fetch16(ctx, pc_long, 1);
                addr = (ctx->regs.dbr << 16) | off;
                operand_bytes = 2;
            } else /* 0x3C */ {
                uint16_t off = sim_fetch16(ctx, pc_long, 1);
                addr = ((ctx->regs.dbr << 16) | off) + (ctx->regs.x & 0xFFFF);
                operand_bytes = 2;
            }
            uint32_t op = m_flag ? cpu_rd8(ctx, addr)
                                 : cpu_rd16w(ctx, addr, wrap);
            uint32_t mask = m_flag ? 0xFF : 0xFFFF;
            uint32_t sign_bit = m_flag ? 0x80 : 0x8000;
            uint32_t v_bit    = m_flag ? 0x40 : 0x4000;
            uint32_t aval = ctx->regs.a & mask;
            if (op & sign_bit) ctx->regs.p |= CPU_FLAG_N; else ctx->regs.p &= ~CPU_FLAG_N;
            if (op & v_bit)    ctx->regs.p |= CPU_FLAG_V; else ctx->regs.p &= ~CPU_FLAG_V;
            if ((aval & op) == 0) ctx->regs.p |= CPU_FLAG_Z; else ctx->regs.p &= ~CPU_FLAG_Z;
            bytes_consumed += operand_bytes;
            break;
        }
        case 0x89: /* BIT #imm — ONLY affects Z, not N or V */
        {
            uint32_t op;
            uint32_t mask;
            if (m_flag) {
                op = sim_fetch8(ctx, pc_long, 1);
                mask = 0xFF;
                bytes_consumed += 1;
            } else {
                op = sim_fetch16(ctx, pc_long, 1);
                mask = 0xFFFF;
                bytes_consumed += 2;
            }
            uint32_t aval = ctx->regs.a & mask;
            if ((aval & op) == 0) ctx->regs.p |= CPU_FLAG_Z; else ctx->regs.p &= ~CPU_FLAG_Z;
            break;
        }

        /* Phase 9a — TSX ($BA): transfer SP to X.  X size follows X
         * flag (0=16-bit).  Sets N/Z from result. */
        case 0xBA:
            if ((ctx->regs.p & CPU_FLAG_X) || ctx->regs.e) {
                ctx->regs.x = (ctx->regs.x & 0xFFFFFF00) | (ctx->regs.s & 0xFF);
                update_p_flags(ctx, ctx->regs.x & 0xFF, 1);
            } else {
                ctx->regs.x = (ctx->regs.x & 0xFFFF0000) | (ctx->regs.s & 0xFFFF);
                update_p_flags(ctx, ctx->regs.x & 0xFFFF, 2);
            }
            break;

        /* Phase 9a — TXS ($9A): transfer X to SP.  Always uses full X
         * width (16-bit in native mode regardless of X flag, per W65C816
         * datasheet; 8-bit in emulation mode with high byte forced to 1).
         * No flags affected. */
        case 0x9A:
            if (ctx->regs.e) {
                /* Emulation mode: SP high byte is forced to $01 */
                ctx->regs.s = 0x0100 | (ctx->regs.x & 0xFF);
            } else {
                ctx->regs.s = ctx->regs.x & 0xFFFF;
            }
            break;

        /* Phase 9a — XBA ($EB): exchange A high and low bytes.  Always
         * 16-bit operation regardless of M flag.  Sets N/Z from the NEW
         * low byte (per W65C816 datasheet). */
        case 0xEB: {
            uint32_t a = ctx->regs.a & 0xFFFF;
            uint32_t swapped = ((a & 0xFF) << 8) | ((a >> 8) & 0xFF);
            ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | swapped;
            /* Flags from the new low byte (which is the old high byte) */
            update_p_flags(ctx, swapped & 0xFF, 1);
            break;
        }

        /* Phase 9a — PHK ($4B): push PBR (program bank register).
         * Single-byte push.  No flags affected. */
        case 0x4B:
            cpu_wr8(ctx, ctx->regs.s & 0xFFFF,
                                ctx->regs.pbr & 0xFF);
            ctx->regs.s -= 1;
            break;

        /* Phase 9a — TXY ($9B) / TYX ($BB): transfer between X and Y.
         * Width follows X flag.  Sets N/Z from result. */
        case 0x9B:
            if ((ctx->regs.p & CPU_FLAG_X) || ctx->regs.e) {
                ctx->regs.y = (ctx->regs.y & 0xFFFFFF00) | (ctx->regs.x & 0xFF);
                update_p_flags(ctx, ctx->regs.y & 0xFF, 1);
            } else {
                ctx->regs.y = (ctx->regs.y & 0xFFFF0000) | (ctx->regs.x & 0xFFFF);
                update_p_flags(ctx, ctx->regs.y & 0xFFFF, 2);
            }
            break;
        case 0xBB:
            if ((ctx->regs.p & CPU_FLAG_X) || ctx->regs.e) {
                ctx->regs.x = (ctx->regs.x & 0xFFFFFF00) | (ctx->regs.y & 0xFF);
                update_p_flags(ctx, ctx->regs.x & 0xFF, 1);
            } else {
                ctx->regs.x = (ctx->regs.x & 0xFFFF0000) | (ctx->regs.y & 0xFFFF);
                update_p_flags(ctx, ctx->regs.x & 0xFFFF, 2);
            }
            break;

        /* LDX/LDY immediate — X-flag sensitive (X=0 → 16-bit) */
        case 0xA2: /* LDX #imm */
            if ((ctx->regs.p & CPU_FLAG_X) || ctx->regs.e) {
                ctx->regs.x = (ctx->regs.x & 0xFFFFFF00) | sim_fetch8(ctx, pc_long, 1);
                update_p_flags(ctx, ctx->regs.x & 0xFF, 1);
                bytes_consumed += 1;
            } else {
                ctx->regs.x = (ctx->regs.x & 0xFFFF0000) | sim_fetch16(ctx, pc_long, 1);
                update_p_flags(ctx, ctx->regs.x & 0xFFFF, 2);
                bytes_consumed += 2;
            }
            break;
        case 0xA0: /* LDY #imm */
            if ((ctx->regs.p & CPU_FLAG_X) || ctx->regs.e) {
                ctx->regs.y = (ctx->regs.y & 0xFFFFFF00) | sim_fetch8(ctx, pc_long, 1);
                update_p_flags(ctx, ctx->regs.y & 0xFF, 1);
                bytes_consumed += 1;
            } else {
                ctx->regs.y = (ctx->regs.y & 0xFFFF0000) | sim_fetch16(ctx, pc_long, 1);
                update_p_flags(ctx, ctx->regs.y & 0xFFFF, 2);
                bytes_consumed += 2;
            }
            break;

        /* INX/DEX/INY/DEY — 1-byte implied, X-flag sensitive */
        case 0xE8: /* INX */
            if ((ctx->regs.p & CPU_FLAG_X) || ctx->regs.e) {
                ctx->regs.x = (ctx->regs.x & 0xFFFFFF00) | ((ctx->regs.x + 1) & 0xFF);
                update_p_flags(ctx, ctx->regs.x & 0xFF, 1);
            } else {
                ctx->regs.x = (ctx->regs.x & 0xFFFF0000) | ((ctx->regs.x + 1) & 0xFFFF);
                update_p_flags(ctx, ctx->regs.x & 0xFFFF, 2);
            }
            break;
        case 0xCA: /* DEX */
            if ((ctx->regs.p & CPU_FLAG_X) || ctx->regs.e) {
                ctx->regs.x = (ctx->regs.x & 0xFFFFFF00) | ((ctx->regs.x - 1) & 0xFF);
                update_p_flags(ctx, ctx->regs.x & 0xFF, 1);
            } else {
                ctx->regs.x = (ctx->regs.x & 0xFFFF0000) | ((ctx->regs.x - 1) & 0xFFFF);
                update_p_flags(ctx, ctx->regs.x & 0xFFFF, 2);
            }
            break;
        case 0xC8: /* INY */
            if ((ctx->regs.p & CPU_FLAG_X) || ctx->regs.e) {
                ctx->regs.y = (ctx->regs.y & 0xFFFFFF00) | ((ctx->regs.y + 1) & 0xFF);
                update_p_flags(ctx, ctx->regs.y & 0xFF, 1);
            } else {
                ctx->regs.y = (ctx->regs.y & 0xFFFF0000) | ((ctx->regs.y + 1) & 0xFFFF);
                update_p_flags(ctx, ctx->regs.y & 0xFFFF, 2);
            }
            break;
        case 0x88: /* DEY */
            if ((ctx->regs.p & CPU_FLAG_X) || ctx->regs.e) {
                ctx->regs.y = (ctx->regs.y & 0xFFFFFF00) | ((ctx->regs.y - 1) & 0xFF);
                update_p_flags(ctx, ctx->regs.y & 0xFF, 1);
            } else {
                ctx->regs.y = (ctx->regs.y & 0xFFFF0000) | ((ctx->regs.y - 1) & 0xFFFF);
                update_p_flags(ctx, ctx->regs.y & 0xFFFF, 2);
            }
            break;

        /* INA/DEA (0x1A / 0x3A) — increment/decrement accumulator */
        case 0x1A:
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | ((ctx->regs.a + 1) & 0xFF);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | ((ctx->regs.a + 1) & 0xFFFF);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            break;
        case 0x3A:
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | ((ctx->regs.a - 1) & 0xFF);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | ((ctx->regs.a - 1) & 0xFFFF);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            break;

        /* AND/ORA/EOR absolute long — al = 3-byte address.
         * rt.s uses these heavily (`ORA >~IOFile+2` etc.). */
        case 0x2F: { /* AND al */
            uint32_t addr = sim_fetch8(ctx, pc_long, 1) |
                            (sim_fetch8(ctx, pc_long, 2) << 8) |
                            ((uint32_t)sim_fetch8(ctx, pc_long, 3) << 16);
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) |
                              ((ctx->regs.a & cpu_rd8(ctx, addr)) & 0xFF);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) |
                              ((ctx->regs.a & cpu_rd16(ctx, addr)) & 0xFFFF);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            bytes_consumed += 3;
            break;
        }
        case 0x0F: { /* ORA al */
            uint32_t addr = sim_fetch8(ctx, pc_long, 1) |
                            (sim_fetch8(ctx, pc_long, 2) << 8) |
                            ((uint32_t)sim_fetch8(ctx, pc_long, 3) << 16);
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) |
                              ((ctx->regs.a | cpu_rd8(ctx, addr)) & 0xFF);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) |
                              ((ctx->regs.a | cpu_rd16(ctx, addr)) & 0xFFFF);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            bytes_consumed += 3;
            break;
        }
        /* CMP [dp],Y ($D7) — DP-indirect-long-Y compare.  Used by ~SCMP. */
        case 0xD7: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t dp_addr = (ctx->regs.dp + off) & 0xFFFF;
            uint32_t target =
                  cpu_rd8(ctx, dp_addr)
                | (cpu_rd8(ctx, (dp_addr + 1) & 0xFFFF) << 8)
                | ((uint32_t)cpu_rd8(ctx, (dp_addr + 2) & 0xFFFF) << 16);
            target += (ctx->regs.y & 0xFFFF);
            uint32_t op = m_flag ? cpu_rd8(ctx, target)
                                  : cpu_rd16(ctx, target);
            uint32_t aval = ctx->regs.a & (m_flag ? 0xFF : 0xFFFF);
            uint32_t diff = aval - op;
            if (aval >= op) ctx->regs.p |= CPU_FLAG_C;
            else            ctx->regs.p &= ~CPU_FLAG_C;
            update_p_flags(ctx, diff & (m_flag ? 0xFF : 0xFFFF), m_flag ? 1 : 2);
            bytes_consumed += 1;
            break;
        }

        /* ORA [dp],Y / AND [dp],Y / EOR [dp],Y — DP-indirect-long indexed.
         * Used by rt.s set ops (~SETUNION/INTER/DIFF) to apply bitwise
         * combine across a 32-byte set buffer reached via two pointer
         * pairs at DP. */
        case 0x17:   /* ORA [dp],Y */
        case 0x37:   /* AND [dp],Y */
        case 0x57: { /* EOR [dp],Y */
            uint8_t opc = cpu_rd8(ctx, pc_long);
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t dp_addr = (ctx->regs.dp + off) & 0xFFFF;
            uint32_t target =
                  cpu_rd8(ctx, dp_addr)
                | (cpu_rd8(ctx, (dp_addr + 1) & 0xFFFF) << 8)
                | ((uint32_t)cpu_rd8(ctx, (dp_addr + 2) & 0xFFFF) << 16);
            target += (ctx->regs.y & 0xFFFF);
            uint32_t op = m_flag ? cpu_rd8(ctx, target)
                                  : cpu_rd16(ctx, target);
            uint32_t aval = ctx->regs.a & (m_flag ? 0xFF : 0xFFFF);
            uint32_t result;
            uint8_t fam = opc & 0xE0;  /* 0=ORA, 0x20=AND, 0x40=EOR */
            if      (fam == 0x00) result = aval | op;
            else if (fam == 0x20) result = aval & op;
            else                  result = aval ^ op;
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | (result & 0xFF);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | (result & 0xFFFF);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            bytes_consumed += 1;
            break;
        }

        /* CPX/CPY abs ($EC/$CC) — X-flag sized, DBR-relative. */
        case 0xEC: case 0xCC: {
            bool x_flag = (ctx->regs.p & CPU_FLAG_X) || ctx->regs.e;
            uint16_t off = sim_fetch16(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.dbr << 16) | off;
            uint32_t reg = (cpu_rd8(ctx, pc_long) == 0xEC)
                         ? ctx->regs.x : ctx->regs.y;
            uint32_t op;
            if (x_flag) {
                op = cpu_rd8(ctx, addr);
                uint32_t diff = (reg & 0xFF) - (op & 0xFF);
                if ((reg & 0xFF) >= op) ctx->regs.p |= CPU_FLAG_C;
                else                    ctx->regs.p &= ~CPU_FLAG_C;
                update_p_flags(ctx, diff & 0xFF, 1);
            } else {
                op = cpu_rd16(ctx, addr);
                uint32_t diff = (reg & 0xFFFF) - (op & 0xFFFF);
                if ((reg & 0xFFFF) >= op) ctx->regs.p |= CPU_FLAG_C;
                else                      ctx->regs.p &= ~CPU_FLAG_C;
                update_p_flags(ctx, diff & 0xFFFF, 2);
            }
            bytes_consumed += 2;
            break;
        }
        /* CPX/CPY dp ($E4/$C4) — X-flag sized, DP-relative. */
        case 0xE4: case 0xC4: {
            bool x_flag = (ctx->regs.p & CPU_FLAG_X) || ctx->regs.e;
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.dp + off) & 0xFFFF;
            uint32_t reg = (cpu_rd8(ctx, pc_long) == 0xE4)
                         ? ctx->regs.x : ctx->regs.y;
            uint32_t op;
            if (x_flag) {
                op = cpu_rd8(ctx, addr);
                uint32_t diff = (reg & 0xFF) - (op & 0xFF);
                if ((reg & 0xFF) >= op) ctx->regs.p |= CPU_FLAG_C;
                else                    ctx->regs.p &= ~CPU_FLAG_C;
                update_p_flags(ctx, diff & 0xFF, 1);
            } else {
                op = cpu_rd16_b0(ctx, addr);
                uint32_t diff = (reg & 0xFFFF) - (op & 0xFFFF);
                if ((reg & 0xFFFF) >= op) ctx->regs.p |= CPU_FLAG_C;
                else                      ctx->regs.p &= ~CPU_FLAG_C;
                update_p_flags(ctx, diff & 0xFFFF, 2);
            }
            bytes_consumed += 1;
            break;
        }

        /* CPX/CPY immediate ($E0/$C0) — X-flag sized.  Used in tight
         * loops with `CPY #N / BCC loop` (set ops, block moves). */
        case 0xE0: case 0xC0: {
            bool x_flag = (ctx->regs.p & CPU_FLAG_X) || ctx->regs.e;
            uint32_t reg = (cpu_rd8(ctx, pc_long) == 0xE0)
                         ? ctx->regs.x : ctx->regs.y;
            uint32_t op;
            if (x_flag) {
                op = sim_fetch8(ctx, pc_long, 1);
                uint32_t diff = (reg & 0xFF) - (op & 0xFF);
                if ((reg & 0xFF) >= op) ctx->regs.p |= CPU_FLAG_C;
                else                    ctx->regs.p &= ~CPU_FLAG_C;
                update_p_flags(ctx, diff & 0xFF, 1);
                bytes_consumed += 1;
            } else {
                op = sim_fetch16(ctx, pc_long, 1);
                uint32_t diff = (reg & 0xFFFF) - (op & 0xFFFF);
                if ((reg & 0xFFFF) >= op) ctx->regs.p |= CPU_FLAG_C;
                else                      ctx->regs.p &= ~CPU_FLAG_C;
                update_p_flags(ctx, diff & 0xFFFF, 2);
                bytes_consumed += 2;
            }
            break;
        }

        case 0x4F: { /* EOR al */
            uint32_t addr = sim_fetch8(ctx, pc_long, 1) |
                            (sim_fetch8(ctx, pc_long, 2) << 8) |
                            ((uint32_t)sim_fetch8(ctx, pc_long, 3) << 16);
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) |
                              ((ctx->regs.a ^ cpu_rd8(ctx, addr)) & 0xFF);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) |
                              ((ctx->regs.a ^ cpu_rd16(ctx, addr)) & 0xFFFF);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            bytes_consumed += 3;
            break;
        }

        /* AND/ORA/EOR — memory forms (dp / abs / dp,X / abs,X / abs,Y).
         * Same shape as the ADC/SBC/CMP block: read M-sized value at
         * effective address, apply bitop, store back to A. */
        case 0x05: case 0x15: case 0x0D: case 0x1D: case 0x19:  /* ORA */
        case 0x25: case 0x35: case 0x2D: case 0x3D: case 0x39:  /* AND */
        case 0x45: case 0x55: case 0x4D: case 0x5D: case 0x59:  /* EOR */
        {
            uint8_t opc = cpu_rd8(ctx, pc_long);
            uint32_t addr;
            uint32_t wrap = SIM_A24;   /* $FFFF for the direct-page forms (A35) */
            int operand_bytes;
            uint8_t lo = opc & 0x1F;
            if (lo == 0x05) {
                uint8_t off = sim_fetch8(ctx, pc_long, 1);
                addr = (ctx->regs.dp + off) & 0xFFFF;
                wrap = 0xFFFFu;
                operand_bytes = 1;
            } else if (lo == 0x15) {
                uint8_t off = sim_fetch8(ctx, pc_long, 1);
                addr = sim_dp_addr(ctx, off + (ctx->regs.x & 0xFFFF));
                wrap = 0xFFFFu;
                operand_bytes = 1;
            } else if (lo == 0x0D) {
                uint16_t off = sim_fetch16(ctx, pc_long, 1);
                addr = (ctx->regs.dbr << 16) | off;
                operand_bytes = 2;
            } else if (lo == 0x1D) {
                uint16_t off = sim_fetch16(ctx, pc_long, 1);
                addr = ((ctx->regs.dbr << 16) | off) + (ctx->regs.x & 0xFFFF);
                operand_bytes = 2;
            } else /* 0x19 */ {
                uint16_t off = sim_fetch16(ctx, pc_long, 1);
                addr = ((ctx->regs.dbr << 16) | off) + (ctx->regs.y & 0xFFFF);
                operand_bytes = 2;
            }
            uint32_t op = m_flag ? cpu_rd8(ctx, addr)
                                  : cpu_rd16w(ctx, addr, wrap);
            uint32_t aval = ctx->regs.a & (m_flag ? 0xFF : 0xFFFF);
            uint32_t result;
            uint8_t fam = opc & 0xE0;  /* 0=ORA, 0x20=AND, 0x40=EOR */
            if      (fam == 0x00) result = aval | op;
            else if (fam == 0x20) result = aval & op;
            else                  result = aval ^ op;
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | (result & 0xFF);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | (result & 0xFFFF);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            bytes_consumed += operand_bytes;
            break;
        }

        /* AND/ORA/EOR — immediate.  M-flag sized. */
        case 0x29: { /* AND imm */
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) |
                              ((ctx->regs.a & sim_fetch8(ctx, pc_long, 1)) & 0xFF);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
                bytes_consumed += 1;
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) |
                              ((ctx->regs.a & sim_fetch16(ctx, pc_long, 1)) & 0xFFFF);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
                bytes_consumed += 2;
            }
            break;
        }
        case 0x09: { /* ORA imm */
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) |
                              ((ctx->regs.a | sim_fetch8(ctx, pc_long, 1)) & 0xFF);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
                bytes_consumed += 1;
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) |
                              ((ctx->regs.a | sim_fetch16(ctx, pc_long, 1)) & 0xFFFF);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
                bytes_consumed += 2;
            }
            break;
        }
        case 0x49: { /* EOR imm */
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) |
                              ((ctx->regs.a ^ sim_fetch8(ctx, pc_long, 1)) & 0xFF);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
                bytes_consumed += 1;
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) |
                              ((ctx->regs.a ^ sim_fetch16(ctx, pc_long, 1)) & 0xFFFF);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
                bytes_consumed += 2;
            }
            break;
        }

        /* ASL/LSR/ROL/ROR — accumulator forms */
        case 0x0A: { /* ASL A */
            uint32_t v = m_flag ? (ctx->regs.a & 0xFF) : (ctx->regs.a & 0xFFFF);
            uint32_t result = v << 1;
            uint32_t bound = m_flag ? 0x100 : 0x10000;
            if (result & bound) ctx->regs.p |= CPU_FLAG_C; else ctx->regs.p &= ~CPU_FLAG_C;
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | (result & 0xFF);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | (result & 0xFFFF);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            break;
        }
        case 0x4A: { /* LSR A */
            uint32_t v = m_flag ? (ctx->regs.a & 0xFF) : (ctx->regs.a & 0xFFFF);
            if (v & 1) ctx->regs.p |= CPU_FLAG_C; else ctx->regs.p &= ~CPU_FLAG_C;
            uint32_t result = v >> 1;
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | (result & 0xFF);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | (result & 0xFFFF);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            break;
        }
        case 0x2A: { /* ROL A */
            uint32_t v = m_flag ? (ctx->regs.a & 0xFF) : (ctx->regs.a & 0xFFFF);
            uint32_t cin = (ctx->regs.p & CPU_FLAG_C) ? 1 : 0;
            uint32_t result = (v << 1) | cin;
            uint32_t bound = m_flag ? 0x100 : 0x10000;
            if (result & bound) ctx->regs.p |= CPU_FLAG_C; else ctx->regs.p &= ~CPU_FLAG_C;
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | (result & 0xFF);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | (result & 0xFFFF);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            break;
        }
        case 0x6A: { /* ROR A */
            uint32_t v = m_flag ? (ctx->regs.a & 0xFF) : (ctx->regs.a & 0xFFFF);
            uint32_t cin = (ctx->regs.p & CPU_FLAG_C) ? 1 : 0;
            uint32_t bit = m_flag ? 0x80 : 0x8000;
            uint32_t result = (v >> 1) | (cin ? bit : 0);
            if (v & 1) ctx->regs.p |= CPU_FLAG_C; else ctx->regs.p &= ~CPU_FLAG_C;
            if (m_flag) {
                ctx->regs.a = (ctx->regs.a & 0xFFFFFF00) | (result & 0xFF);
                update_p_flags(ctx, ctx->regs.a & 0xFF, 1);
            } else {
                ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | (result & 0xFFFF);
                update_p_flags(ctx, ctx->regs.a & 0xFFFF, 2);
            }
            break;
        }

        /* ASL/LSR/ROL/ROR — memory forms (dp / abs).  Shared body via a
         * macro-style block: read M-sized value at addr, shift, write back,
         * update C and NZ flags. */
        case 0x06:   /* ASL dp */
        case 0x16:   /* ASL dp,X */
        case 0x0E:   /* ASL abs */
        case 0x1E:   /* ASL abs,X */
        case 0x46:   /* LSR dp */
        case 0x56:   /* LSR dp,X */
        case 0x4E:   /* LSR abs */
        case 0x5E:   /* LSR abs,X */
        case 0x26:   /* ROL dp */
        case 0x36:   /* ROL dp,X */
        case 0x2E:   /* ROL abs */
        case 0x3E:   /* ROL abs,X */
        case 0x66:   /* ROR dp */
        case 0x76:   /* ROR dp,X */
        case 0x6E:   /* ROR abs */
        case 0x7E:   /* ROR abs,X */
        {
            uint8_t opc = cpu_rd8(ctx, pc_long);
            uint32_t addr;
            uint32_t wrap = SIM_A24;   /* $FFFF for the direct-page forms (A35) */
            int operand_bytes;
            bool is_dp = (opc & 0x0F) == 0x06;       /* dp forms end in 6 */
            bool is_indexed_x = (opc & 0x10) != 0;   /* high nibble even=plain, odd=,X */
            if (is_dp) {
                uint8_t off = sim_fetch8(ctx, pc_long, 1);
                addr = sim_dp_addr(ctx, off + (is_indexed_x ? (ctx->regs.x & 0xFFFF) : 0));
                wrap = 0xFFFFu;
                operand_bytes = 1;
            } else {
                uint16_t off = sim_fetch16(ctx, pc_long, 1);
                addr = (ctx->regs.dbr << 16) | off;
                if (is_indexed_x) addr += (ctx->regs.x & 0xFFFF);
                operand_bytes = 2;
            }
            uint32_t v = m_flag ? cpu_rd8(ctx, addr)
                                : cpu_rd16w(ctx, addr, wrap);
            uint32_t cin = (ctx->regs.p & CPU_FLAG_C) ? 1 : 0;
            uint32_t bound = m_flag ? 0x100 : 0x10000;
            uint32_t bit_top = m_flag ? 0x80 : 0x8000;
            uint32_t result;
            uint8_t op_fam = opc & 0xC0;  /* 0=ASL/LSR/ROL/ROR family by 0x20 step */
            switch (opc & 0xE0) {
                case 0x00: /* ASL */
                    result = v << 1;
                    if (result & bound) ctx->regs.p |= CPU_FLAG_C;
                    else                ctx->regs.p &= ~CPU_FLAG_C;
                    break;
                case 0x40: /* LSR */
                    if (v & 1) ctx->regs.p |= CPU_FLAG_C;
                    else        ctx->regs.p &= ~CPU_FLAG_C;
                    result = v >> 1;
                    break;
                case 0x20: /* ROL */
                    result = (v << 1) | cin;
                    if (result & bound) ctx->regs.p |= CPU_FLAG_C;
                    else                ctx->regs.p &= ~CPU_FLAG_C;
                    break;
                case 0x60: /* ROR */
                    result = (v >> 1) | (cin ? bit_top : 0);
                    if (v & 1) ctx->regs.p |= CPU_FLAG_C;
                    else        ctx->regs.p &= ~CPU_FLAG_C;
                    break;
                default:
                    result = v;
                    break;
            }
            (void)op_fam;
            if (m_flag) {
                cpu_wr8(ctx, addr, (uint8_t)(result & 0xFF));
                update_p_flags(ctx, result & 0xFF, 1);
            } else {
                cpu_wr16w(ctx, addr, (uint16_t)(result & 0xFFFF), wrap);
                update_p_flags(ctx, result & 0xFFFF, 2);
            }
            bytes_consumed += operand_bytes;
            break;
        }

        /* INC/DEC dp + abs */
        case 0xE6: { /* INC dp */
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.dp + off) & 0xFFFF;
            if (m_flag) {
                uint8_t v = cpu_rd8(ctx, addr) + 1;
                cpu_wr8(ctx, addr, v);
                update_p_flags(ctx, v, 1);
            } else {
                uint16_t v = cpu_rd16_b0(ctx, addr) + 1;
                cpu_wr16_b0(ctx, addr, v);
                update_p_flags(ctx, v, 2);
            }
            bytes_consumed += 1;
            break;
        }
        case 0xC6: { /* DEC dp */
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.dp + off) & 0xFFFF;
            if (m_flag) {
                uint8_t v = cpu_rd8(ctx, addr) - 1;
                cpu_wr8(ctx, addr, v);
                update_p_flags(ctx, v, 1);
            } else {
                uint16_t v = cpu_rd16_b0(ctx, addr) - 1;
                cpu_wr16_b0(ctx, addr, v);
                update_p_flags(ctx, v, 2);
            }
            bytes_consumed += 1;
            break;
        }
        case 0xEE: { /* INC abs */
            uint16_t off = sim_fetch16(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.dbr << 16) | off;
            if (m_flag) {
                uint8_t v = cpu_rd8(ctx, addr) + 1;
                cpu_wr8(ctx, addr, v);
                update_p_flags(ctx, v, 1);
            } else {
                uint16_t v = cpu_rd16(ctx, addr) + 1;
                cpu_wr16(ctx, addr, v);
                update_p_flags(ctx, v, 2);
            }
            bytes_consumed += 2;
            break;
        }
        case 0xCE: { /* DEC abs */
            uint16_t off = sim_fetch16(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.dbr << 16) | off;
            if (m_flag) {
                uint8_t v = cpu_rd8(ctx, addr) - 1;
                cpu_wr8(ctx, addr, v);
                update_p_flags(ctx, v, 1);
            } else {
                uint16_t v = cpu_rd16(ctx, addr) - 1;
                cpu_wr16(ctx, addr, v);
                update_p_flags(ctx, v, 2);
            }
            bytes_consumed += 2;
            break;
        }

        /* STZ abs (0x9C) and dp (0x64) */
        case 0x9C: { /* STZ abs */
            uint16_t off = sim_fetch16(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.dbr << 16) | off;
            if (m_flag) cpu_wr8(ctx, addr, 0);
            else        cpu_wr16(ctx, addr, 0);
            bytes_consumed += 2;
            break;
        }
        case 0x64: { /* STZ dp */
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.dp + off) & 0xFFFF;
            if (m_flag) cpu_wr8(ctx, addr, 0);
            else        cpu_wr16_b0(ctx, addr, 0);
            bytes_consumed += 1;
            break;
        }

        /* (dp,X) indexed-indirect: ORA/AND/EOR/ADC/STA/LDA/CMP/SBC.
         * EA = DBR : pointer at direct (off + X), both pointer bytes
         * through sim_dp_addr (emulation-mode page wrap, A04). */
        case 0x01: case 0x21: case 0x41: case 0x61:
        case 0x81: case 0xA1: case 0xC1: case 0xE1: {
            uint8_t opc = cpu_rd8(ctx, pc_long);
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint16_t ptr = sim_dp_ptr16(ctx, off + (ctx->regs.x & 0xFFFF));
            uint32_t addr = ((uint32_t)ctx->regs.dbr << 16) | ptr;
            uint8_t fam = opc & 0xE0;
            if (fam == 0x80) { /* STA */
                if (m_flag) cpu_wr8(ctx, addr, ctx->regs.a & 0xFF);
                else        cpu_wr16(ctx, addr, ctx->regs.a & 0xFFFF);
            } else {
                uint32_t op = m_flag ? cpu_rd8(ctx, addr)
                                      : cpu_rd16(ctx, addr);
                sim_alu_acc(ctx, fam, op, m_flag);
            }
            bytes_consumed += 1;
            break;
        }

        /* INC/DEC dp,X (0xF6/0xD6) and abs,X (0xFE/0xDE) */
        case 0xF6: case 0xD6: case 0xFE: case 0xDE: {
            uint8_t opc = cpu_rd8(ctx, pc_long);
            uint32_t addr;
            uint32_t wrap = SIM_A24;   /* $FFFF for the direct-page forms (A35) */
            if (opc == 0xF6 || opc == 0xD6) { /* dp,X */
                uint8_t off = sim_fetch8(ctx, pc_long, 1);
                addr = sim_dp_addr(ctx, off + (ctx->regs.x & 0xFFFF));
                wrap = 0xFFFFu;
                bytes_consumed += 1;
            } else { /* abs,X */
                uint16_t off = sim_fetch16(ctx, pc_long, 1);
                addr = (((uint32_t)ctx->regs.dbr << 16) | off) + (ctx->regs.x & 0xFFFF);
                bytes_consumed += 2;
            }
            int delta = (opc == 0xF6 || opc == 0xFE) ? 1 : -1;
            if (m_flag) {
                uint8_t v = (uint8_t)(cpu_rd8(ctx, addr) + delta);
                cpu_wr8(ctx, addr, v);
                update_p_flags(ctx, v, 1);
            } else {
                uint16_t v = (uint16_t)(cpu_rd16w(ctx, addr, wrap) + delta);
                cpu_wr16w(ctx, addr, v, wrap);
                update_p_flags(ctx, v, 2);
            }
            break;
        }

        /* STZ dp,X (0x74) and abs,X (0x9E) */
        case 0x74: case 0x9E: {
            uint8_t opc = cpu_rd8(ctx, pc_long);
            uint32_t addr;
            uint32_t wrap = SIM_A24;   /* $FFFF for the direct-page forms (A35) */
            if (opc == 0x74) { /* dp,X */
                uint8_t off = sim_fetch8(ctx, pc_long, 1);
                addr = sim_dp_addr(ctx, off + (ctx->regs.x & 0xFFFF));
                wrap = 0xFFFFu;
                bytes_consumed += 1;
            } else { /* abs,X */
                uint16_t off = sim_fetch16(ctx, pc_long, 1);
                addr = (((uint32_t)ctx->regs.dbr << 16) | off) + (ctx->regs.x & 0xFFFF);
                bytes_consumed += 2;
            }
            if (m_flag) cpu_wr8(ctx, addr, 0);
            else        cpu_wr16w(ctx, addr, 0, wrap);
            break;
        }

        /* TSB/TRB — test and set/reset memory bits against A.
         * Z = ((A & mem) == 0); TSB sets mem|=A, TRB sets mem&=~A.  N unaffected. */
        case 0x04: case 0x0C: case 0x14: case 0x1C: {
            uint8_t opc = cpu_rd8(ctx, pc_long);
            uint32_t addr;
            uint32_t wrap = SIM_A24;   /* $FFFF for the direct-page forms (A35) */
            if (opc == 0x04 || opc == 0x14) { /* dp */
                uint8_t off = sim_fetch8(ctx, pc_long, 1);
                addr = (ctx->regs.dp + off) & 0xFFFF;
                wrap = 0xFFFFu;
                bytes_consumed += 1;
            } else { /* abs */
                uint16_t off = sim_fetch16(ctx, pc_long, 1);
                addr = ((uint32_t)ctx->regs.dbr << 16) | off;
                bytes_consumed += 2;
            }
            bool trb = (opc == 0x14 || opc == 0x1C);
            if (m_flag) {
                uint8_t mem = cpu_rd8(ctx, addr);
                uint8_t a = ctx->regs.a & 0xFF;
                if ((mem & a) == 0) ctx->regs.p |= CPU_FLAG_Z; else ctx->regs.p &= ~CPU_FLAG_Z;
                cpu_wr8(ctx, addr, trb ? (mem & ~a) : (mem | a));
            } else {
                uint16_t mem = cpu_rd16w(ctx, addr, wrap);
                uint16_t a = ctx->regs.a & 0xFFFF;
                if ((mem & a) == 0) ctx->regs.p |= CPU_FLAG_Z; else ctx->regs.p &= ~CPU_FLAG_Z;
                cpu_wr16w(ctx, addr, trb ? (mem & ~a) : (mem | a), wrap);
            }
            break;
        }

        /* MVN (0x54, incrementing) / MVP (0x44, decrementing) block move.
         * Operand bytes: dest bank, src bank.  Silicon moves ONE byte per
         * instruction execution: A is the remaining count (bytes = A+1), X/Y
         * are adjusted, DBR becomes destbank, and PC stays on the MVN/MVP
         * until A wraps from 0 to $FFFF (last byte).  lib65816_sim_run and
         * the differential harness therefore re-enter until the block ends.
         * Cycles stay at the table's 7 per byte (SIM-06 / LOOP-04). */
        case 0x54: case 0x44: {
            uint8_t opc = cpu_rd8(ctx, pc_long);
            uint8_t destbank = sim_fetch8(ctx, pc_long, 1);
            uint8_t srcbank  = sim_fetch8(ctx, pc_long, 2);
            bool inc = (opc == 0x54);
            /* LOOPA-06 / audit A12: with x=1 (always so in emulation mode)
             * X and Y are 8 bits wide and step as 8-bit values, so the move
             * stays in page zero of each bank (Eyes/Lichty; bsnes
             * instructionBlockMove8).  This stepped 16 bits regardless. */
            uint32_t imask = (ctx->regs.e || (ctx->regs.p & CPU_FLAG_X)) ? 0xFFu : 0xFFFFu;
            uint16_t sx = (uint16_t)(ctx->regs.x & imask);
            uint16_t dy = (uint16_t)(ctx->regs.y & imask);
            uint8_t b = cpu_rd8(ctx, ((uint32_t)srcbank << 16) | sx);
            cpu_wr8(ctx, ((uint32_t)destbank << 16) | dy, b);
            if (inc) {
                ctx->regs.x = (ctx->regs.x & 0xFFFF0000) | ((sx + 1u) & imask);
                ctx->regs.y = (ctx->regs.y & 0xFFFF0000) | ((dy + 1u) & imask);
            } else {
                ctx->regs.x = (ctx->regs.x & 0xFFFF0000) | ((sx - 1u) & imask);
                ctx->regs.y = (ctx->regs.y & 0xFFFF0000) | ((dy - 1u) & imask);
            }
            uint16_t cnt = ctx->regs.a & 0xFFFF;
            ctx->regs.a = (ctx->regs.a & 0xFFFF0000) | ((cnt - 1) & 0xFFFF);
            ctx->regs.dbr = destbank;
            if (cnt == 0) {
                /* Last byte done: advance past opcode + two bank operands. */
                bytes_consumed += 2;
            } else {
                /* More bytes remain: leave PC on the MVN/MVP opcode. */
                bytes_consumed = 0;
            }
            break;
        }

        /* RTI — pull P, PC (and PBR in native mode).  Returns to the exact
         * pushed PC (no +1, unlike RTS/RTL). */
        case 0x40: {
            /* LOOPA-05 / A13: RTI is a 6502 stack op, so in emulation mode
             * each pull wraps inside page 1 (datasheet 7.1); it used to read
             * (S+n) & $FFFF, which at S=$01FE took PCL/PCH from $0200/$0201.
             * Native mode pulls PBR as a fourth byte. */
            uint8_t p   = sim_pull8(ctx);
            uint8_t pcl = sim_pull8(ctx);
            uint8_t pch = sim_pull8(ctx);
            /* Ledger SIM-05: pulling a P with X=1 truncates the index
             * registers, exactly as PLP and SEP do.  sim_set_p also holds
             * M=X=1 in emulation mode (2.8). */
            sim_set_p(ctx, p);
            ctx->regs.pc = (uint16_t)((pch << 8) | pcl);
            if (!ctx->regs.e)
                ctx->regs.pbr = sim_pull8(ctx);
            bytes_consumed = 0; /* PC set directly */
            break;
        }

        /* SBC [dp],Y — DP-indirect-long indexed (mirrors CMP [dp],Y 0xD7).
         * Used by the C ~strcmp helper. */
        case 0xF7: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t dp_addr = (ctx->regs.dp + off) & 0xFFFF;
            uint32_t target =
                  cpu_rd8(ctx, dp_addr)
                | (cpu_rd8(ctx, (dp_addr + 1) & 0xFFFF) << 8)
                | ((uint32_t)cpu_rd8(ctx, (dp_addr + 2) & 0xFFFF) << 16);
            target += (ctx->regs.y & 0xFFFF);
            uint32_t op = m_flag ? cpu_rd8(ctx, target)
                                  : cpu_rd16(ctx, target);
            sim_alu_acc(ctx, 0xE0 /* SBC */, op, m_flag);
            bytes_consumed += 1;
            break;
        }

        /* STY abs (0x8C) */
        case 0x8C: {
            uint16_t off = sim_fetch16(ctx, pc_long, 1);
            uint32_t addr = (ctx->regs.dbr << 16) | off;
            if ((ctx->regs.p & CPU_FLAG_X) || ctx->regs.e) {
                cpu_wr8(ctx, addr, ctx->regs.y & 0xFF);
            } else {
                cpu_wr16(ctx, addr, ctx->regs.y & 0xFFFF);
            }
            bytes_consumed += 2;
            break;
        }

        /* XCE (0xFB): exchange C and E flags.
         *
         * Ledger SIM-02.  This used to set E and nothing else -- its own comment
         * conceded "We track only E" -- which leaves the CPU in a state real
         * silicon cannot hold: 16-bit A and X while claiming emulation mode.
         * Every subsequent instruction then runs at the wrong width, and Apple
         * II binaries live entirely in emulation mode, so this was the single
         * highest-leverage divergence for the CIDAR round-trip claims.
         * Measured against a second implementation: after SEC; XCE this core
         * reported E=1 P=$00 X=$EEEE, the reference E=1 P=$30 X=$00EE.
         *
         * Entering emulation forces M=X=1, pins the stack to page 1, and
         * truncates the index registers.  Leaving emulation changes nothing
         * else -- a program must REP #$30 explicitly, which is why the old
         * comment's first clause was right and its conclusion was not. */
        case 0xFB: {
            bool old_e = ctx->regs.e;
            bool old_c = (ctx->regs.p & CPU_FLAG_C) != 0;
            ctx->regs.e = old_c;
            if (old_e) ctx->regs.p |= CPU_FLAG_C;
            else ctx->regs.p &= ~CPU_FLAG_C;
            if (!old_e && ctx->regs.e) {          /* native -> emulation */
                ctx->regs.p |= (CPU_FLAG_M | CPU_FLAG_X);
                ctx->regs.s  = 0x0100 | (ctx->regs.s & 0xFF);
                ctx->regs.x &= 0x000000FF;
                ctx->regs.y &= 0x000000FF;
            }
            break;
        }

        /* ==================================================================
         * Ledger SIM-01: the 47 addressing-mode variants this simulator was
         * missing.  Grouped by mode and dispatched through the helpers above;
         * the ALU family is `opcode & 0xE0`, exactly as the existing sites use.
         * ================================================================== */

        /* ORA/AND/EOR/ADC/CMP/SBC [dp] -- DP indirect long */
        case 0x07: case 0x27: case 0x47: case 0x67: case 0xC7: case 0xE7: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t addr = sim_ea_dp_indl(ctx, off);
            sim_alu_acc(ctx, opcode & 0xE0, sim_read_m(ctx, addr, m_flag), m_flag);
            bytes_consumed += 1;
            break;
        }

        /* ORA/AND/EOR/ADC/CMP/SBC (dp),Y */
        case 0x11: case 0x31: case 0x51: case 0x71: case 0xD1: case 0xF1: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t addr = sim_ea_dp_ind_y(ctx, off);
            sim_alu_acc(ctx, opcode & 0xE0, sim_read_m(ctx, addr, m_flag), m_flag);
            bytes_consumed += 1;
            break;
        }

        /* ORA/AND/EOR/ADC/CMP/SBC (dp) -- DP indirect */
        case 0x12: case 0x32: case 0x52: case 0x72: case 0xD2: case 0xF2: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t addr = sim_ea_dp_ind(ctx, off);
            sim_alu_acc(ctx, opcode & 0xE0, sim_read_m(ctx, addr, m_flag), m_flag);
            bytes_consumed += 1;
            break;
        }

        /* ORA/AND/EOR/ADC/LDA/CMP/SBC (sr,S),Y */
        case 0x13: case 0x33: case 0x53: case 0x73:
        case 0xB3: case 0xD3: case 0xF3: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t addr = sim_ea_sr_ind_y(ctx, off);
            sim_alu_acc(ctx, opcode & 0xE0, sim_read_m(ctx, addr, m_flag), m_flag);
            bytes_consumed += 1;
            break;
        }

        /* ADC [dp],Y  (the SBC and CMP forms are implemented elsewhere) */
        case 0x77: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            uint32_t addr = sim_ea_dp_indl_y(ctx, off);
            sim_alu_acc(ctx, 0x60 /* ADC */, sim_read_m(ctx, addr, m_flag), m_flag);
            bytes_consumed += 1;
            break;
        }

        /* ADC/CMP/SBC long -- absolute long, no index */
        case 0x6F: case 0xCF: case 0xEF: {
            uint32_t lng = sim_fetch16(ctx, pc_long, 1)
                         | ((uint32_t)sim_fetch8(ctx, pc_long, 3) << 16);
            sim_alu_acc(ctx, opcode & 0xE0, sim_read_m(ctx, lng, m_flag), m_flag);
            bytes_consumed += 3;
            break;
        }

        /* ORA/AND/EOR/ADC/LDA/CMP/SBC long,X */
        case 0x1F: case 0x3F: case 0x5F: case 0x7F:
        case 0xBF: case 0xDF: case 0xFF: {
            uint32_t lng = sim_fetch16(ctx, pc_long, 1)
                         | ((uint32_t)sim_fetch8(ctx, pc_long, 3) << 16);
            uint32_t addr = sim_ea_long_idx(lng, ctx->regs.x & 0xFFFF);
            sim_alu_acc(ctx, opcode & 0xE0, sim_read_m(ctx, addr, m_flag), m_flag);
            bytes_consumed += 3;
            break;
        }

        /* STA long,X */
        case 0x9F: {
            uint32_t lng = sim_fetch16(ctx, pc_long, 1)
                         | ((uint32_t)sim_fetch8(ctx, pc_long, 3) << 16);
            sim_write_m(ctx, sim_ea_long_idx(lng, ctx->regs.x & 0xFFFF),
                        ctx->regs.a, m_flag);
            bytes_consumed += 3;
            break;
        }

        /* STA (sr,S),Y */
        case 0x93: {
            uint8_t off = sim_fetch8(ctx, pc_long, 1);
            sim_write_m(ctx, sim_ea_sr_ind_y(ctx, off), ctx->regs.a, m_flag);
            bytes_consumed += 1;
            break;
        }

        /* LDA dp,X / STA dp,X -- among the commonest instructions in any
         * 6502-family binary, and among the 47 that were missing. */
        case 0xB5: {
            uint32_t addr = sim_ea_dp_idx(ctx,
                                sim_fetch8(ctx, pc_long, 1),
                                ctx->regs.x & 0xFFFF);
            sim_alu_acc(ctx, 0xA0 /* LDA */, sim_read_m_b0(ctx, addr, m_flag), m_flag);
            bytes_consumed += 1;
            break;
        }
        case 0x95: {
            uint32_t addr = sim_ea_dp_idx(ctx,
                                sim_fetch8(ctx, pc_long, 1),
                                ctx->regs.x & 0xFFFF);
            sim_write_m_b0(ctx, addr, ctx->regs.a, m_flag);
            bytes_consumed += 1;
            break;
        }

        /* LDX dp,Y / STX dp,Y / LDY dp,X / STY dp,X -- index width */
        case 0xB6: {
            bool xf = (ctx->regs.p & CPU_FLAG_X) || ctx->regs.e;
            sim_load_index(ctx, &ctx->regs.x,
                sim_ea_dp_idx(ctx, sim_fetch8(ctx, pc_long, 1),
                              ctx->regs.y & 0xFFFF), xf, 0xFFFFu);
            bytes_consumed += 1;
            break;
        }
        case 0x96: {
            bool xf = (ctx->regs.p & CPU_FLAG_X) || ctx->regs.e;
            sim_store_index(ctx, ctx->regs.x,
                sim_ea_dp_idx(ctx, sim_fetch8(ctx, pc_long, 1),
                              ctx->regs.y & 0xFFFF), xf, 0xFFFFu);
            bytes_consumed += 1;
            break;
        }
        case 0xB4: {
            bool xf = (ctx->regs.p & CPU_FLAG_X) || ctx->regs.e;
            sim_load_index(ctx, &ctx->regs.y,
                sim_ea_dp_idx(ctx, sim_fetch8(ctx, pc_long, 1),
                              ctx->regs.x & 0xFFFF), xf, 0xFFFFu);
            bytes_consumed += 1;
            break;
        }
        case 0x94: {
            bool xf = (ctx->regs.p & CPU_FLAG_X) || ctx->regs.e;
            sim_store_index(ctx, ctx->regs.y,
                sim_ea_dp_idx(ctx, sim_fetch8(ctx, pc_long, 1),
                              ctx->regs.x & 0xFFFF), xf, 0xFFFFu);
            bytes_consumed += 1;
            break;
        }

        /* LDY abs,X / LDX abs,Y */
        case 0xBC: {
            bool xf = (ctx->regs.p & CPU_FLAG_X) || ctx->regs.e;
            sim_load_index(ctx, &ctx->regs.y,
                sim_ea_abs_idx(ctx, sim_fetch16(ctx, pc_long, 1),
                               ctx->regs.x & 0xFFFF), xf, SIM_A24);
            bytes_consumed += 2;
            break;
        }
        case 0xBE: {
            bool xf = (ctx->regs.p & CPU_FLAG_X) || ctx->regs.e;
            sim_load_index(ctx, &ctx->regs.x,
                sim_ea_abs_idx(ctx, sim_fetch16(ctx, pc_long, 1),
                               ctx->regs.y & 0xFFFF), xf, SIM_A24);
            bytes_consumed += 2;
            break;
        }

        /* JSR (abs,X) -- the pointer is fetched from the PROGRAM bank, and the
         * return address is pushed BEFORE the second operand fetch on real
         * silicon; the observable result is the same either way here.
         *
         * LOOPA-05 / A13: JSR (a,x) is one of the 65816 instructions that
         * datasheet 7.1 says "will increment or decrement beyond" page 1 in
         * emulation mode, so it must NOT use the page-wrapping sim_push8:
         * at S=$0100 the low byte goes to $00FF, not $01FF.  S itself is
         * re-pinned to page 1 at the end of the step. */
        case 0xFC: {
            uint16_t base = sim_fetch16(ctx, pc_long, 1);
            uint32_t ptr  = ((uint32_t)ctx->regs.pbr << 16)
                          | (uint16_t)(base + (ctx->regs.x & 0xFFFF));
            uint16_t target = (uint16_t)(cpu_rd8(ctx, ptr) |
                (cpu_rd8(ctx, (ptr & 0xFF0000u) | ((ptr + 1) & 0xFFFFu)) << 8));
            uint32_t ret_pc = ctx->regs.pc + 2;   /* last byte of the JSR */
            cpu_wr8(ctx, ctx->regs.s & 0xFFFF,
                                (uint8_t)((ret_pc >> 8) & 0xFF));
            cpu_wr8(ctx, (ctx->regs.s - 1) & 0xFFFF,
                                (uint8_t)(ret_pc & 0xFF));
            ctx->regs.s -= 2;
            ctx->regs.pc = target;
            bytes_consumed = 0;
            break;
        }

        default:
            /* Unknown / unimplemented opcode.  Previously fell through as
             * NOP which could silently hide compiler-correctness bugs.
             * Now we record the opcode + PC and stop so the harness can
             * report it. */
            ctx->unknown_opcode = opcode;
            ctx->unknown_opcode_pc = pc_long;
            ctx->stop_reason = SIM_STOP_UNKNOWN_OPCODE;
            ctx->regs.stopped = true;
            bytes_consumed = 0;  /* don't advance past unknown opcode */
            break;
    }
    
    /* Emulation mode: the stack pointer is confined to page 1 ($0100-$01FF).
     * Only TXS forced the high byte before; push/pull/JSR/JSL let S leak into
     * page 0 at the boundary.  Force it back after each instruction so the
     * next instruction's stack accesses (and S wrapping) stay in page 1, as on
     * a real 6502/65816 in emulation mode. */
    if (ctx->regs.e)
        ctx->regs.s = 0x0100 | (ctx->regs.s & 0x00FF);
    ctx->regs.pc = (uint16_t)(ctx->regs.pc + bytes_consumed);
    ctx->cycles += cycles;
    
    return cycles;
}

uint64_t lib65816_sim_run(sim_context_t *ctx) {
    if (!ctx) return 0;
    
    uint64_t start_cycles = ctx->cycles;
    
    while (!ctx->regs.stopped) {
        if (ctx->cycle_limit > 0 && ctx->cycles >= ctx->cycle_limit) {
            ctx->stop_reason = SIM_STOP_CYCLE_LIMIT;
            ctx->regs.stopped = true;
            break;
        }
        lib65816_sim_step(ctx);
    }
    
    return ctx->cycles - start_cycles;
}

const char *lib65816_sim_stop_reason_name(sim_stop_reason_t reason) {
    switch (reason) {
        case SIM_STOP_NONE: return "none";
        case SIM_STOP_STP: return "stp";
        case SIM_STOP_WAI: return "wai";
        case SIM_STOP_BRK: return "brk";
        case SIM_STOP_COP: return "cop";
        case SIM_STOP_QUIT_GSOS: return "quit-gsos";
        case SIM_STOP_UNKNOWN_OPCODE: return "unknown-opcode";
        case SIM_STOP_CYCLE_LIMIT: return "cycle-limit";
        case SIM_STOP_EXTERNAL: return "external";
        default: return "invalid";
    }
}

/*===========================================================================
 * OMF Bridge
 *
 * Walks an omf_file_t and loads every non-empty segment into sim
 * memory.  Each segment gets its own base address: the first lands
 * at load_addr, subsequent ones are packed immediately after the
 * previous one (no alignment honored — Tier 1 scope).  After load,
 * applies both intra-segment relocations (own offset → own base +
 * value) and intersegment references (patches into this segment
 * that point to another segment's address).
 *
 * Returns the total bytes loaded across all segments.
 * entry_out (if non-NULL) receives the first non-empty segment's
 * declared entry point, so caller can start execution at load_addr
 * + entry_out.  Multi-entry OMFs are not supported; the first entry
 * wins.
 *===========================================================================*/

static void patch_at(sim_context_t *ctx, uint32_t addr, uint32_t value,
                     uint8_t size, int8_t shift) {
    if (shift >= 32 || shift <= -32) value = 0;
    else if (shift > 0) value <<= shift;
    else if (shift < 0) value >>= (-shift);
    switch (size) {
        case 1: lib65816_sim_write8(ctx, addr, value & 0xFF); break;
        case 2: lib65816_sim_write16(ctx, addr, value & 0xFFFF); break;
        case 3:
            lib65816_sim_write8(ctx, addr,     value & 0xFF);
            lib65816_sim_write8(ctx, addr + 1, (value >> 8) & 0xFF);
            lib65816_sim_write8(ctx, addr + 2, (value >> 16) & 0xFF);
            break;
        case 4: lib65816_sim_write32(ctx, addr, value); break;
        default: break;
    }
}

static bool sim_omf_export_value(const omf_file_t *omf, const uint32_t *seg_base,
                                 size_t seg_count, const char *name,
                                 uint32_t *value) {
    for (size_t i = 0; i < seg_count; i++) {
        const omf_segment_t *seg = &omf->segments[i];
        for (size_t j = 0; j < seg->symbol_count; j++) {
            const omf_symbol_t *sym = &seg->symbols[j];
            /* EQU/LOCAL metadata is not a global definition. Data-area and
             * USING scopes need a separate resolver; an external reference
             * must never bind to a local symbol found by a flat name scan. */
            if (sym->exported && sym->name[0] && strcmp(sym->name, name) == 0) {
                *value = sym->value;
                if (!sym->is_absolute)
                    *value += seg_base[i] - seg->org;
                return true;
            }
        }
    }
    return false;
}

size_t lib65816_sim_load_omf(sim_context_t *ctx, const omf_file_t *omf,
                             uint32_t load_addr, uint32_t *entry_out) {
    if (!ctx || !omf || omf->has_error) return 0;

    /* First pass: assign a base address to each non-empty segment. */
    #define MAX_SEGS 64
    uint32_t seg_base[MAX_SEGS] = {0};
    bool seg_loaded[MAX_SEGS] = {false};
    size_t total = 0;
    uint32_t cursor = load_addr;
    bool have_entry = false;
    uint32_t first_entry = 0;
    uint32_t first_base = load_addr;

    for (size_t i = 0; i < omf->segment_count && i < MAX_SEGS; i++) {
        const omf_segment_t *seg = &omf->segments[i];
        if (seg->data_len == 0) continue;
        /* Ledger LOOPA-02.  GS/OS InitialLoad skips DYNAMIC segments
         * (KIND bit 15; GS.OS/Loader/Init.Load.a "if this segment is Dynamic,
         * skip it").  This loader placed them, so an ExpressLoad file's
         * `~ExpressLoad` index (KIND $8001) was loaded at the load address and
         * run as the program's entry -- no ExpressLoad link could execute here,
         * which is part of why its stale segment numbers were never seen. */
        if (seg->kind & 0x8000) continue;
        seg_base[i] = cursor;
        seg_loaded[i] = true;
        if (!have_entry) {
            first_entry = seg->entry;
            first_base = cursor;
            have_entry = true;
        }
        lib65816_sim_load(ctx, cursor, seg->data, seg->data_len);
        cursor += seg->data_len;
        total += seg->data_len;
    }

    /* Second pass: apply relocations, now that every segment has a base. */
    for (size_t i = 0; i < omf->segment_count && i < MAX_SEGS; i++) {
        const omf_segment_t *seg = &omf->segments[i];
        if (!seg_loaded[i]) continue;
        uint32_t base = seg_base[i];

        for (size_t j = 0; j < seg->reloc_count; j++) {
            const omf_reloc_t *r = &seg->relocs[j];
            uint32_t resolved = (base & 0xFFFFFF) + r->value;
            patch_at(ctx, base + r->offset, resolved, r->size, (int8_t)r->shift);
        }

        for (size_t j = 0; j < seg->interseg_count; j++) {
            const omf_interseg_t *is = &seg->intersegs[j];
            /* OMF v2.1 seg_num is 1-based externally but our array is
             * 0-based.  Bounds-check and then compute target address. */
            size_t target_idx = (is->seg_num > 0 ? is->seg_num - 1 : 0);
            if (target_idx >= omf->segment_count || target_idx >= MAX_SEGS) continue;
            if (!seg_loaded[target_idx]) continue; /* unloaded (empty or dynamic) */
            uint32_t target_base = seg_base[target_idx];
            uint32_t resolved = (target_base & 0xFFFFFF) + is->seg_offset;
            patch_at(ctx, base + is->offset, resolved, is->size, (int8_t)is->shift);
        }

        /* Resolve external references by name lookup across ALL loaded
         * segments' exported symbols.  GS/OS does this at load time;
         * we simulate the same behaviour so linkiigs output (which
         * preserves extern_refs as EXPR records) executes correctly.
         *
         * Symbol value semantics depend on the producer:
         *   - asmiigs writes seg-relative (seg->org == 0)
         *   - linkiigs writes absolute (seg->org == --base)
         * Both cases are handled by `value + (base - org)`: when
         * org=0 this becomes value+base (seg-relative→absolute);
         * when org=base this becomes value (already absolute). */
        for (size_t j = 0; j < seg->extern_ref_count; j++) {
            const omf_extern_ref_t *ref = &seg->extern_refs[j];
            uint32_t resolved = 0, subtracted = 0;
            size_t seg_count = omf->segment_count < MAX_SEGS ? omf->segment_count : MAX_SEGS;
            const char *missing = NULL;
            if (!sim_omf_export_value(omf, seg_base, seg_count, ref->name, &resolved))
                missing = ref->name;
            else if (ref->name2[0] &&
                     !sim_omf_export_value(omf, seg_base, seg_count, ref->name2, &subtracted))
                missing = ref->name2;
            if (missing) {
                fprintf(stderr, "lib65816: unresolved external '%s' in segment '%s' at $%X\n",
                        missing, seg->seg_name, ref->offset);
                return 0;
            }
            resolved = resolved - subtracted + (uint32_t)ref->addend;
            patch_at(ctx, base + ref->offset, resolved,
                     ref->size, (int8_t)ref->shift);
        }
    }

    if (entry_out) *entry_out = first_entry;
    (void)first_base;
    return total;
    #undef MAX_SEGS
}

bool lib65816_sim_get_flag(sim_context_t *ctx, char flag_char) {
    if (!ctx) return false;
    switch (flag_char) {
        case 'n': case 'N': return (ctx->regs.p & CPU_FLAG_N) != 0;
        case 'v': case 'V': return (ctx->regs.p & CPU_FLAG_V) != 0;
        case 'm': case 'M': return (ctx->regs.p & CPU_FLAG_M) != 0;
        case 'x': case 'X': return (ctx->regs.p & CPU_FLAG_X) != 0;
        case 'd': case 'D': return (ctx->regs.p & CPU_FLAG_D) != 0;
        case 'i': case 'I': return (ctx->regs.p & CPU_FLAG_I) != 0;
        case 'z': case 'Z': return (ctx->regs.p & CPU_FLAG_Z) != 0;
        case 'c': case 'C': return (ctx->regs.p & CPU_FLAG_C) != 0;
        case 'e': case 'E': return ctx->regs.e;
        default: return false;
    }
}
