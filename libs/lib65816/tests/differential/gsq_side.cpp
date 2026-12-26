/* gssquared side of the differential harness. Links the prebuilt gs2 static libs.
   READ-ONLY w.r.t. both repos: nothing here is written back into either tree. */
#include <SDL3/SDL.h>
#include <cstdio>
#include <cstring>

#include "clock.hpp"
#include "gs2.hpp"
#include "cpus/cpu_implementations.cpp"
#include "mmus/mmu.hpp"
#include "NClock.hpp"

extern "C" {
#include "vectors.h"
}

gs2_app_t gs2_app_inues;
uint64_t debug_level = 0;

#define CODE_ADDR 0x1000

static uint8_t memory[16 * 1024 * 1024];   /* full 16MB so long/[dp] probes resolve */

static void seed_all() {
    uint32_t a;
    for (a = 0; a < (DIFF_BANKS << 16); a++) memory[a] = seed_any(a);
    for (a = 0; a < 0x200; a++) {
        memory[0x020000u + 0x1200u + a] = (uint8_t)(0xA0 + (a & 0x0F));
        memory[0x030000u + a]           = (uint8_t)(0xC0 + (a & 0x0F));
    }
    memory[0x0020] = 0x00; memory[0x0021] = 0x30;
    memory[0x0024] = 0x00; memory[0x0025] = 0x30; memory[0x0026] = 0x00;
    memory[0x0010] = 0x5A; memory[0x0011] = 0x5B;
    memory[0x0012] = 0x5C; memory[0x0013] = 0x5D;
    memory[0x0014] = 0x5E; memory[0x0015] = 0x5F;
    for (a = 0; a < 0x100; a++) memory[0x3000u + a] = (uint8_t)(0x80 + (a & 0x1F));
    for (a = 0; a < 0x100; a++) memory[0x3100u + a] = (uint8_t)(0x40 + (a & 0x1F));
    for (a = 0x0100; a < 0x0200; a++) memory[a] = (uint8_t)(a & 0xFF);
    memory[0xFFE4] = 0x00; memory[0xFFE5] = 0x40;
    memory[0xFFE6] = 0x10; memory[0xFFE7] = 0x40;
    memory[0xFFEE] = 0x20; memory[0xFFEF] = 0x40;
    memory[0xFFFE] = 0x30; memory[0xFFFF] = 0x40;
    memory[0xFFF4] = 0x40; memory[0xFFF5] = 0x40;
}

static uint32_t digest() {
    uint32_t h = 2166136261u, a;
    for (a = 0; a < (DIFF_BANKS << 16); a++) { h ^= memory[a]; h *= 16777619u; }
    return h;
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    gs2_app_inues.base_path = "./";
    gs2_app_inues.pref_path = gs2_app_inues.base_path;
    gs2_app_inues.console_mode = true;

    /* Flat RAM over the whole 16MB the 65816 can address: 65536 pages of 256
     * bytes.  The second argument is the PAGE SIZE.  It read 0x1000000, a
     * 16 MB page, and the fork's MMU forms the in-page offset as a uint16_t,
     * so every bank folded onto bank 0 and a bank-handling defect on the
     * lib65816 side agreed with the reference (audit A15). */
    MMU *mmu = new MMU(65536, 256);
    for (int i = 0; i < 65536; i++) mmu->map_page_both(i, &memory[i * 256], "TEST RAM");

    cpu_state *cpu = new cpu_state(PROCESSOR_65816);
    NClock *clock = new NClock(CLOCK_SET_US, CLOCK_FREE_RUN);
    cpu->cpun = createCPU(PROCESSOR_65816, clock);
    cpu->core = cpu->cpun.get();
    cpu->trace = false;
    cpu->set_mmu(mmu);

    for (int i = 0; i < NVECS; i++) {
        const tvec *v = &VECS[i];
        seed_all();
        for (int k = 0; k < v->codelen; k++) memory[DIFF_CODE(v, k)] = v->code[k];

        cpu->E  = v->e ? 1 : 0;
        cpu->pc = CODE_ADDR;
        cpu->pb = v->pbr;
        cpu->db = v->dbr;
        cpu->a  = v->a;
        cpu->x  = v->x;
        cpu->y  = v->y;
        cpu->sp = v->s;
        cpu->d  = v->dp;
        cpu->p  = (uint8_t)v->p;
        cpu->clock_stopped = false;
        cpu->rdy = false;

        uint64_t c0 = clock->get_cycles();
        for (int k = 0; k < v->nsteps; k++) {
            cpu->core = cpu->cpun.get();
            cpu->cpun->execute_next(cpu);
            if (cpu->clock_stopped || cpu->rdy) break;
        }
        uint64_t cyc = clock->get_cycles() - c0;

        printf("%-24s A=%04X X=%04X Y=%04X S=%04X D=%04X DBR=%02X PBR=%02X PC=%04X P=%02X E=%d CYC=%llu MEM=%08X \n",
               v->name,
               (unsigned)cpu->a, (unsigned)cpu->x, (unsigned)cpu->y, (unsigned)cpu->sp,
               (unsigned)cpu->d, (unsigned)cpu->db, (unsigned)cpu->pb, (unsigned)cpu->pc,
               (unsigned)cpu->p, (int)cpu->E,
               (unsigned long long)cyc, digest());
    }
    return 0;
}
