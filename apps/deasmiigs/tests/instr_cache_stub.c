/*
 * instr_cache_stub.c - Stub for test executables that don't link disasm.c
 *
 * Provides a no-op instr_cache_get that returns NULL, allowing
 * dead_code.c and func_analysis.c to fall back to opcode_lookup().
 */

#include <stdint.h>
#include <stddef.h>
#include "disasm_internal.h"

disasm_instr_t* instr_cache_get(disasm_context_t *ctx, uint32_t addr) {
    (void)ctx;
    (void)addr;
    return NULL;
}

/* Ledger DSM-79.  jump_tables.c now asks disasm.c which segment a dispatch
 * lives in and whether a relocation record starts at each table entry.  A
 * test that links jump_tables.c without disasm.c sees a single-segment image
 * with no records, which is what these answer. */
uint32_t disasm_flat_seg_base(const disasm_context_t *ctx, uint32_t flat_off) {
    (void)ctx;
    (void)flat_off;
    return 0;
}

const struct intraseg_site *disasm_intraseg_at(disasm_context_t *ctx,
                                               uint32_t addr, int len) {
    (void)ctx;
    (void)addr;
    (void)len;
    return NULL;
}

uint32_t disasm_flat_seg_end(const disasm_context_t *ctx, uint32_t flat_off) {
    (void)flat_off;
    return ctx ? (uint32_t)ctx->data_size : 0;
}

const struct interseg_site *disasm_interseg_at(disasm_context_t *ctx,
                                               uint32_t addr, int len) {
    (void)ctx;
    (void)addr;
    (void)len;
    return NULL;
}
