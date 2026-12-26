/*
 * dead_code.c - Dead Code Detection for deasmiigs
 *
 * Identifies unreachable code regions by performing reachability analysis
 * from known entry points and function starts.
 *
 * Part of Project Rosetta v2.0.0
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "deasmiigs.h"
#include "disasm_internal.h"
#include <lib65816.h>

/*===========================================================================
 * Dead Code Detection
 *===========================================================================*/

void detect_dead_code(disasm_context_t *ctx) {
    if (!ctx->data || ctx->data_size == 0) return;
    if (!ctx->is_code || !ctx->xrefs) return;

    /* Mark all code that IS reachable from entry points */
    uint8_t *reachable = alloc_zero(ctx->data_size);
    if (!reachable) return;

    /* Start with known entry points (functions) */
    uint32_t *worklist = alloc_zero(1024 * sizeof(uint32_t));
    size_t work_count = 0;
    size_t work_cap = 1024;

    /* Add all known function entries to worklist */
    for (size_t f = 0; f < ctx->function_count && work_count < work_cap; f++) {
        uint32_t addr = ctx->functions[f];
        uint32_t off = addr - ctx->base_address;
        if (off < ctx->data_size && !reachable[off]) {
            worklist[work_count++] = addr;
            reachable[off] = 1;
        }
    }

    /* Add entry point if set */
    if (ctx->options.entry_point != 0) {
        uint32_t off = ctx->options.entry_point - ctx->base_address;
        if (off < ctx->data_size && !reachable[off]) {
            worklist[work_count++] = ctx->options.entry_point;
            reachable[off] = 1;
        }
    }

    /* Process worklist - mark all reachable code */
    while (work_count > 0) {
        uint32_t addr = worklist[--work_count];
        uint32_t offset = addr - ctx->base_address;

        if (offset >= ctx->data_size) continue;

        /* Trace through this basic block */
        while (offset < ctx->data_size) {
            if (!(ctx->is_code[offset / 8] & (1u << (offset % 8)))) break;
            if (reachable[offset] > 1) break;  /* Already traced */
            reachable[offset] = 2;  /* Mark as traced */

            uint8_t opcode = ctx->data[offset];
            mnemonic_t mnemonic;
            addr_mode_t mode;
            int len;

            /* Use instruction cache for correct M/X-dependent sizes */
            uint32_t iaddr = ctx->base_address + (uint32_t)offset;
            disasm_instr_t *cached = instr_cache_get(ctx, iaddr);
            if (cached) {
                len = cached->byte_count;
                mnemonic = cached->mnemonic;
                mode = cached->addr_mode;
            } else {
                len = opcode_lookup(opcode, ctx->cpu_state.m_flag,
                                   ctx->cpu_state.x_flag, &mnemonic, &mode);
            }
            if (len <= 0) break;

            /* Mark all bytes of instruction as reachable */
            for (int i = 1; i < len && offset + i < ctx->data_size; i++) {
                reachable[offset + i] = 2;
            }

            /* Add branch/jump targets to worklist */
            bool is_unconditional = false;

            switch (opcode) {
                case 0x20:  /* JSR abs */
                case 0x22:  /* JSL */
                    /* Call - continue after */
                    break;

                case 0x4C:  /* JMP abs */
                case 0x5C:  /* JML */
                case 0x80:  /* BRA */
                case 0x82:  /* BRL */
                    is_unconditional = true;
                    /* Fall through to add target */
                    /* FALLTHROUGH */

                case 0x10: case 0x30: case 0x50: case 0x70:  /* Bxx */
                case 0x90: case 0xB0: case 0xD0: case 0xF0: {
                    uint32_t target = 0;

                    if (opcode == 0x20 || opcode == 0x4C) {
                        if (offset + 2 < ctx->data_size) {
                            target = ctx->data[offset + 1] |
                                     (ctx->data[offset + 2] << 8);
                        }
                    } else if (opcode == 0x22 || opcode == 0x5C) {
                        if (offset + 3 < ctx->data_size) {
                            target = ctx->data[offset + 1] |
                                     (ctx->data[offset + 2] << 8) |
                                     (ctx->data[offset + 3] << 16);
                        }
                    } else if (opcode == 0x82) {  /* BRL */
                        if (offset + 2 < ctx->data_size) {
                            int16_t disp = (int16_t)(ctx->data[offset + 1] |
                                                    (ctx->data[offset + 2] << 8));
                            target = addr + 3 + disp;
                        }
                    } else {  /* Short branch */
                        if (offset + 1 < ctx->data_size) {
                            int8_t disp = (int8_t)ctx->data[offset + 1];
                            target = addr + 2 + disp;
                        }
                    }

                    if (target != 0) {
                        uint32_t t_off = target - ctx->base_address;
                        if (t_off < ctx->data_size && !reachable[t_off]) {
                            if (work_count < work_cap) {
                                worklist[work_count++] = target;
                                reachable[t_off] = 1;
                            }
                        }
                    }
                    break;
                }

                case 0x60:  /* RTS */
                case 0x6B:  /* RTL */
                case 0x40:  /* RTI */
                    is_unconditional = true;
                    break;
            }

            offset += len;

            if (is_unconditional) break;
        }
    }

    /* Find dead code regions */
    size_t dead_start = 0;
    bool in_dead = false;

    for (size_t i = 0; i < ctx->data_size; i++) {
        if ((ctx->is_code[i / 8] & (1u << (i % 8))) && reachable[i] < 2) {
            /* This is code but not reachable = dead */
            if (!in_dead) {
                dead_start = i;
                in_dead = true;
            }
        } else {
            if (in_dead) {
                /* End of dead region */
                uint32_t start_addr = ctx->base_address + (uint32_t)dead_start;
                uint32_t end_addr = ctx->base_address + (uint32_t)i - 1;
                add_pattern(ctx, PATTERN_NONE, start_addr, end_addr,
                           "Dead code (unreachable)");
                in_dead = false;
            }
        }
    }

    /* Handle dead region at end */
    if (in_dead) {
        uint32_t start_addr = ctx->base_address + (uint32_t)dead_start;
        uint32_t end_addr = ctx->base_address + (uint32_t)ctx->data_size - 1;
        add_pattern(ctx, PATTERN_NONE, start_addr, end_addr,
                   "Dead code (unreachable)");
    }

    free(worklist);
    free(reachable);
}
