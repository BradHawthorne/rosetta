/* Rosetta lib65816 side of the differential harness. READ-ONLY w.r.t. both repos. */
#include "lib65816_sim.h"
#include <stdio.h>
#include <string.h>
#include "vectors.h"

#define CODE_ADDR 0x1000

static void seed_all(sim_context_t *ctx) {
    uint32_t a;
    for (a = 0; a < (DIFF_BANKS << 16); a++) lib65816_sim_write8(ctx, a, seed_any(a));
    /* bank 2 + bank 7E targets for long/[dp] probes */
    for (a = 0; a < 0x200; a++) {
        lib65816_sim_write8(ctx, 0x020000u + 0x1200u + a, (uint8_t)(0xA0 + (a & 0x0F)));
        lib65816_sim_write8(ctx, 0x030000u + a, (uint8_t)(0xC0 + (a & 0x0F)));
    }
    /* deterministic pointers */
    lib65816_sim_write8(ctx, 0x0020, 0x00); lib65816_sim_write8(ctx, 0x0021, 0x30); /* (dp) -> $3000 */
    lib65816_sim_write8(ctx, 0x0024, 0x00); lib65816_sim_write8(ctx, 0x0025, 0x30);
    lib65816_sim_write8(ctx, 0x0026, 0x00); /* [dp] -> 00/3000 */
    lib65816_sim_write8(ctx, 0x0010, 0x5A); lib65816_sim_write8(ctx, 0x0011, 0x5B);
    lib65816_sim_write8(ctx, 0x0012, 0x5C); lib65816_sim_write8(ctx, 0x0013, 0x5D);
    lib65816_sim_write8(ctx, 0x0014, 0x5E); lib65816_sim_write8(ctx, 0x0015, 0x5F);
    for (a = 0; a < 0x100; a++) lib65816_sim_write8(ctx, 0x3000u + a, (uint8_t)(0x80 + (a & 0x1F)));
    for (a = 0; a < 0x100; a++) lib65816_sim_write8(ctx, 0x3100u + a, (uint8_t)(0x40 + (a & 0x1F)));
    /* stack contents so PLA/PLP/RTI/RTS/sr,S have known input */
    for (a = 0x0100; a < 0x0200; a++) lib65816_sim_write8(ctx, a, (uint8_t)(a & 0xFF));
    /* vectors */
    lib65816_sim_write8(ctx, 0xFFE4, 0x00); lib65816_sim_write8(ctx, 0xFFE5, 0x40); /* COP native */
    lib65816_sim_write8(ctx, 0xFFE6, 0x10); lib65816_sim_write8(ctx, 0xFFE7, 0x40); /* BRK native */
    lib65816_sim_write8(ctx, 0xFFEE, 0x20); lib65816_sim_write8(ctx, 0xFFEF, 0x40);
    lib65816_sim_write8(ctx, 0xFFFE, 0x30); lib65816_sim_write8(ctx, 0xFFFF, 0x40); /* IRQ/BRK emu */
    lib65816_sim_write8(ctx, 0xFFF4, 0x40); lib65816_sim_write8(ctx, 0xFFF5, 0x40); /* COP emu */
}

static uint32_t digest(sim_context_t *ctx) {
    uint32_t h = 2166136261u, a;
    for (a = 0; a < (DIFF_BANKS << 16); a++) { h ^= lib65816_sim_read8(ctx, a); h *= 16777619u; }
    return h;
}

int main(void) {
    int i;
    for (i = 0; i < NVECS; i++) {
        const tvec *v = &VECS[i];
        sim_context_t *ctx = lib65816_sim_create();
        int k, unk = 0; uint64_t cyc = 0;
        lib65816_sim_reset(ctx);
        seed_all(ctx);
        for (k = 0; k < v->codelen; k++)
            lib65816_sim_write8(ctx, DIFF_CODE(v, k), v->code[k]);
        ctx->regs.a = v->a; ctx->regs.x = v->x; ctx->regs.y = v->y;
        ctx->regs.s = v->s; ctx->regs.dp = v->dp;
        ctx->regs.dbr = v->dbr; ctx->regs.pbr = v->pbr;
        ctx->regs.p = v->p; ctx->regs.e = v->e ? true : false;
        ctx->regs.pc = CODE_ADDR;
        ctx->regs.stopped = false;
        ctx->stop_reason = SIM_STOP_NONE;
        ctx->unknown_opcode = 0;
        ctx->cycle_limit = 0;
        for (k = 0; k < v->nsteps; k++) {
            int c = lib65816_sim_step(ctx);
            if (c > 0) cyc += (uint64_t)c;
            if (ctx->unknown_opcode) { unk = 1; break; }
            if (ctx->regs.stopped) break;
        }
        printf("%-24s A=%04X X=%04X Y=%04X S=%04X D=%04X DBR=%02X PBR=%02X PC=%04X P=%02X E=%d CYC=%llu MEM=%08X %s\n",
               v->name,
               (unsigned)(ctx->regs.a & 0xFFFF), (unsigned)(ctx->regs.x & 0xFFFF),
               (unsigned)(ctx->regs.y & 0xFFFF), (unsigned)(ctx->regs.s & 0xFFFF),
               ctx->regs.dp, ctx->regs.dbr, ctx->regs.pbr, ctx->regs.pc,
               ctx->regs.p, ctx->regs.e ? 1 : 0,
               (unsigned long long)cyc, digest(ctx),
               unk ? "UNIMPLEMENTED-OPCODE" : "");
        lib65816_sim_destroy(ctx);
    }
    return 0;
}
