/**
 * @file sim_mem.c
 * @brief Simulator Memory Management
 *
 * Implements sparse memory model using 64KB banks.
 */

#include "lib65816_sim.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

/*===========================================================================
 * Internal Helpers
 *===========================================================================*/

static uint8_t* get_bank(sim_context_t *ctx, uint16_t bank_idx, bool allocate) {
    if (!ctx) return NULL;
    
    if (!ctx->banks[bank_idx]) {
        if (allocate) {
            ctx->banks[bank_idx] = (uint8_t*)calloc(65536, 1);
        } else {
            return NULL;
        }
    }
    return ctx->banks[bank_idx];
}

/*===========================================================================
 * Memory API
 *===========================================================================*/

void lib65816_sim_write8(sim_context_t *ctx, uint32_t addr, uint8_t val) {
    if (!ctx) return;
    
    /* Check callback first */
    if (ctx->mem_hook) {
        if (ctx->mem_hook(ctx->user_data, addr, &val, true)) {
            return;
        }
    }
    
    /* Handle memory wrap for 32-bit address space */
    /* addr &= 0xFFFFFFFF; (Implicit) */
    uint16_t bank_idx = (addr >> 16) & 0xFFFF;
    uint16_t offset = addr & 0xFFFF;
    
    uint8_t *bank = get_bank(ctx, bank_idx, true);
    if (bank) {
        bank[offset] = val;
    }
}

uint8_t lib65816_sim_read8(sim_context_t *ctx, uint32_t addr) {
    if (!ctx) return 0;
    
    uint8_t val = 0;
    
    /* Check callback first */
    if (ctx->mem_hook) {
        if (ctx->mem_hook(ctx->user_data, addr, &val, false)) {
            return val;
        }
    }
    
    /* Handle memory wrap */
    /* addr &= 0xFFFFFFFF; (Implicit) */
    uint16_t bank_idx = (addr >> 16) & 0xFFFF;
    uint16_t offset = addr & 0xFFFF;
    
    uint8_t *bank = get_bank(ctx, bank_idx, false);
    if (bank) {
        return bank[offset];
    }
    
    return 0; /* Unmapped memory returns 0 */
}

void lib65816_sim_write16(sim_context_t *ctx, uint32_t addr, uint16_t val) {
    lib65816_sim_write8(ctx, addr, val & 0xFF);
    lib65816_sim_write8(ctx, addr + 1, (val >> 8) & 0xFF);
}

uint16_t lib65816_sim_read16(sim_context_t *ctx, uint32_t addr) {
    uint8_t lo = lib65816_sim_read8(ctx, addr);
    uint8_t hi = lib65816_sim_read8(ctx, addr + 1);
    return (hi << 8) | lo;
}

void lib65816_sim_write32(sim_context_t *ctx, uint32_t addr, uint32_t val) {
    lib65816_sim_write16(ctx, addr, val & 0xFFFF);
    lib65816_sim_write16(ctx, addr + 2, (val >> 16) & 0xFFFF);
}

uint32_t lib65816_sim_read32(sim_context_t *ctx, uint32_t addr) {
    uint16_t lo = lib65816_sim_read16(ctx, addr);
    uint16_t hi = lib65816_sim_read16(ctx, addr + 2);
    /* Promote before shifting: uint16_t otherwise promotes to signed int,
     * making values with bit 31 set undefined on 32-bit-int hosts. */
    return ((uint32_t)hi << 16) | lo;
}

void lib65816_sim_load(sim_context_t *ctx, uint32_t addr, const uint8_t *data, size_t size) {
    if (!ctx || !data || size == 0) return;
    if (addr == UINT32_MAX) return;

    uint32_t max_len = UINT32_MAX - addr;
    if (size > (size_t)max_len) {
        size = (size_t)max_len;
    }
    if (size == 0) return;

    for (size_t i = 0; i < size; i++) {
        lib65816_sim_write8(ctx, addr + (uint32_t)i, data[i]);
    }
}
