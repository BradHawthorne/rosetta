/*
 * func_analysis.c - Function Analysis for deasmiigs
 *
 * Analyzes function characteristics including:
 * - Register usage tracking (reads, writes, clobbers)
 * - Calling convention detection (C, Pascal, Register, Toolbox, Interrupt)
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
 * Register Usage Analysis
 *===========================================================================*/

/* Register usage flags now live in disasm_internal.h (ledger DSM-10), so
 * dataflow.c can consult the same WRITE set this function derives. */

uint8_t get_opcode_reg_usage(uint8_t opcode) {
    uint8_t usage = 0;

    /* Ledger DSM-10.  The switch below classifies by OPCODE only, so `LDA
     * $1234,X` ($BD) recorded REG_A_WRITE and nothing else -- it never recorded
     * that **X was read**.  Every indexed form had the same hole: $BD $B9 $9D
     * $99 $A1 $B1 $91 $D1 and the rest.
     *
     * The consequence is not a missing annotation but a WRONG one.  Anything
     * asking "is X live here?" -- parameter detection, the emitted function
     * signature, dead-store analysis -- was told that a loop indexing through a
     * table does not use X, so X looked dead at the point where it is most
     * obviously alive.
     *
     * The index register a form reads is a property of the ADDRESSING MODE, not
     * of the mnemonic, so take it from the opcode table rather than extending
     * the case list by another forty entries and missing some. */
    const opcode_info_t *am_info = lib65816_get_opcode(opcode);
    if (am_info) {
        switch (am_info->addr_mode) {
            case AM_ABSOLUTE_X:
            case AM_ABSOLUTE_X_LONG:
            case AM_DP_X:
            case AM_DP_INDIRECT_X:
            case AM_ABSOLUTE_X_INDIRECT:
                usage |= REG_X_READ;
                break;
            case AM_ABSOLUTE_Y:
            case AM_ABSOLUTE_Y_LONG:
            case AM_DP_Y:
            case AM_DP_INDIRECT_Y:
            case AM_DP_INDIRECT_LONG_Y:
            case AM_SR_INDIRECT_Y:
                usage |= REG_Y_READ;
                break;
            default:
                break;
        }
    }

    /* Classify by opcode - this covers common cases */
    switch (opcode) {
        /* A register reads */
        case 0x85: case 0x8D: case 0x95: case 0x9D:  /* STA variants */
        case 0x99: case 0x81: case 0x91: case 0x87:
        case 0x97: case 0x8F: case 0x83: case 0x93:
            usage |= REG_A_READ;
            break;

        /* A register writes */
        case 0xA9: case 0xA5: case 0xB5: case 0xAD:  /* LDA variants */
        case 0xBD: case 0xB9: case 0xA1: case 0xB1:
        case 0xA7: case 0xB7: case 0xAF: case 0xBF:
        case 0xA3: case 0xB3:
            usage |= REG_A_WRITE;
            break;

        /* X register reads */
        case 0x86: case 0x8E: case 0x96:  /* STX */
            usage |= REG_X_READ;
            break;

        /* X register writes */
        case 0xA2: case 0xA6: case 0xB6: case 0xAE: case 0xBE:  /* LDX */
        case 0xE8: case 0xCA:  /* INX, DEX */
            usage |= REG_X_WRITE;
            break;

        /* Y register reads */
        case 0x84: case 0x8C: case 0x94:  /* STY */
            usage |= REG_Y_READ;
            break;

        /* Y register writes */
        case 0xA0: case 0xA4: case 0xB4: case 0xAC: case 0xBC:  /* LDY */
        case 0xC8: case 0x88:  /* INY, DEY */
            usage |= REG_Y_WRITE;
            break;

        /* Transfers */
        case 0xAA:  /* TAX */ usage |= REG_A_READ | REG_X_WRITE; break;
        case 0xA8:  /* TAY */ usage |= REG_A_READ | REG_Y_WRITE; break;
        case 0x8A:  /* TXA */ usage |= REG_X_READ | REG_A_WRITE; break;
        case 0x98:  /* TYA */ usage |= REG_Y_READ | REG_A_WRITE; break;
        case 0xBA:  /* TSX */ usage |= REG_X_WRITE; break;
        case 0x9A:  /* TXS */ usage |= REG_X_READ | REG_S_MODIFY; break;
        case 0x9B:  /* TXY */ usage |= REG_X_READ | REG_Y_WRITE; break;
        case 0xBB:  /* TYX */ usage |= REG_Y_READ | REG_X_WRITE; break;

        /* Stack ops */
        case 0x48:  /* PHA */ usage |= REG_A_READ | REG_S_MODIFY; break;
        case 0x68:  /* PLA */ usage |= REG_A_WRITE | REG_S_MODIFY; break;
        case 0xDA:  /* PHX */ usage |= REG_X_READ | REG_S_MODIFY; break;
        case 0xFA:  /* PLX */ usage |= REG_X_WRITE | REG_S_MODIFY; break;
        case 0x5A:  /* PHY */ usage |= REG_Y_READ | REG_S_MODIFY; break;
        case 0x7A:  /* PLY */ usage |= REG_Y_WRITE | REG_S_MODIFY; break;
        case 0x08: case 0x28:  /* PHP, PLP */ usage |= REG_S_MODIFY | REG_P_MODIFY; break;

        /* ALU ops that modify A */
        case 0x69: case 0x65: case 0x75: case 0x6D:  /* ADC */
        case 0x7D: case 0x79: case 0x61: case 0x71:
        case 0xE9: case 0xE5: case 0xF5: case 0xED:  /* SBC */
        case 0xFD: case 0xF9: case 0xE1: case 0xF1:
        case 0x29: case 0x25: case 0x35: case 0x2D:  /* AND */
        case 0x3D: case 0x39: case 0x21: case 0x31:
        case 0x09: case 0x05: case 0x15: case 0x0D:  /* ORA */
        case 0x1D: case 0x19: case 0x01: case 0x11:
        case 0x49: case 0x45: case 0x55: case 0x4D:  /* EOR */
        case 0x5D: case 0x59: case 0x41: case 0x51:
            usage |= REG_A_READ | REG_A_WRITE | REG_P_MODIFY;
            break;

        /* Compare ops (read only, set flags) */
        case 0xC9: case 0xC5: case 0xD5: case 0xCD:  /* CMP */
        case 0xDD: case 0xD9: case 0xC1: case 0xD1:
            usage |= REG_A_READ | REG_P_MODIFY;
            break;
        case 0xE0: case 0xE4: case 0xEC:  /* CPX */
            usage |= REG_X_READ | REG_P_MODIFY;
            break;
        case 0xC0: case 0xC4: case 0xCC:  /* CPY */
            usage |= REG_Y_READ | REG_P_MODIFY;
            break;
    }

    return usage;
}

void analyze_register_usage(disasm_context_t *ctx) {
    if (!ctx->data || ctx->data_size == 0) return;

    /* Analyze each detected function */
    for (size_t f = 0; f < ctx->func_info_count; f++) {
        uint32_t entry = ctx->func_info[f].entry;
        uint32_t end = ctx->func_info[f].end;
        uint32_t offset = entry - ctx->base_address;
        uint32_t end_offset = end - ctx->base_address;

        if (offset >= ctx->data_size) continue;
        if (end_offset > ctx->data_size) end_offset = (uint32_t)ctx->data_size;

        uint8_t usage = 0;
        uint8_t written_before_read = 0;  /* For clobber detection */
        uint8_t read_mask = 0;

        /* Scan function instructions */
        while (offset < end_offset) {
            uint8_t opcode = ctx->data[offset];
            mnemonic_t mnemonic;
            addr_mode_t mode;
            int len;

            /* Use instruction cache for correct M/X-dependent sizes */
            uint32_t iaddr = ctx->base_address + offset;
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

            uint8_t op_usage = get_opcode_reg_usage(opcode);
            usage |= op_usage;

            /* Track if register written before read (clobbered) */
            if ((op_usage & REG_A_WRITE) && !(read_mask & REG_A_READ)) {
                written_before_read |= REG_A_WRITE;
            }
            if ((op_usage & REG_X_WRITE) && !(read_mask & REG_X_READ)) {
                written_before_read |= REG_X_WRITE;
            }
            if ((op_usage & REG_Y_WRITE) && !(read_mask & REG_Y_READ)) {
                written_before_read |= REG_Y_WRITE;
            }

            read_mask |= (op_usage & (REG_A_READ | REG_X_READ | REG_Y_READ));

            offset += len;
        }

        /* Store analysis results in func_info (Sprint 5.5) */
        ctx->func_info[f].reg_usage = usage;
        ctx->func_info[f].written_before_read = written_before_read;
    }
}

/*===========================================================================
 * Calling Convention Detection
 *===========================================================================*/

call_conv_t detect_calling_convention(disasm_context_t *ctx,
                                      uint32_t func_entry) {
    if (!ctx->data || ctx->data_size == 0) return CALL_CONV_UNKNOWN;

    uint32_t offset = func_entry - ctx->base_address;
    if (offset >= ctx->data_size) return CALL_CONV_UNKNOWN;

    /* Check for interrupt handler signature */
    /* Typically starts with PHB; PHD or just has RTI at end */
    bool has_phb = false, has_phd = false, has_rti = false;
    bool has_pld = false, has_plb = false;

    /* Scan first 20 bytes for prologue patterns */
    for (size_t i = 0; i < 20 && offset + i < ctx->data_size; i++) {
        uint8_t op = ctx->data[offset + i];
        if (op == 0x8B) has_phb = true;  /* PHB */
        if (op == 0x0B) has_phd = true;  /* PHD */
    }

    /* Scan for epilogue patterns */
    for (size_t f = 0; f < ctx->func_info_count; f++) {
        if (ctx->func_info[f].entry == func_entry) {
            uint32_t end = ctx->func_info[f].end;
            uint32_t end_off = end - ctx->base_address;
            if (end_off > 0 && end_off <= ctx->data_size) {
                /* Check last few bytes */
                for (size_t i = 1; i <= 5 && end_off >= i; i++) {
                    uint8_t op = ctx->data[end_off - i];
                    if (op == 0x2B) has_pld = true;  /* PLD */
                    if (op == 0xAB) has_plb = true;  /* PLB */
                    if (op == 0x40) has_rti = true;  /* RTI */
                }
            }
            break;
        }
    }

    /* Suppress unused variable warnings */
    (void)has_phb;
    (void)has_phd;
    (void)has_pld;
    (void)has_plb;

    /* Interrupt handler: has RTI or classic PHB/PHD prologue with PLD/PLB epilogue */
    if (has_rti) {
        return CALL_CONV_INTERRUPT;
    }

    /* Toolbox style: checks for TSC pattern (stack frame setup) */
    if (offset + 3 < ctx->data_size) {
        if (ctx->data[offset] == 0x3B &&      /* TSC */
            ctx->data[offset + 1] == 0x38) {  /* SEC */
            return CALL_CONV_TOOLBOX;
        }
    }

    /* Pascal convention: callee pops params (RTS preceded by stack adjustment) */
    for (size_t f = 0; f < ctx->func_info_count; f++) {
        if (ctx->func_info[f].entry == func_entry) {
            /* If stack_depth is negative, callee popped params = Pascal */
            if (ctx->func_info[f].stack_depth < 0) {
                return CALL_CONV_PASCAL;
            }
            break;
        }
    }

    /* Register convention: uses A/X/Y for first params without stack pushes */
    /* Detected by immediate use of registers without prior PLA/PLX */
    bool first_is_reg_use = false;
    for (size_t i = 0; i < 10 && offset + i < ctx->data_size; i++) {
        uint8_t op = ctx->data[offset + i];
        /* Skip REP/SEP mode changes */
        if (op == 0xC2 || op == 0xE2) { i++; continue; }
        /* Look for immediate register use */
        if (op == 0x85 || op == 0x8D || /* STA */
            op == 0x86 || op == 0x8E || /* STX */
            op == 0x84 || op == 0x8C) { /* STY */
            first_is_reg_use = true;
            break;
        }
        /* Found a pull = likely stack-based */
        if (op == 0x68 || op == 0xFA || op == 0x7A) { /* PLA/PLX/PLY */
            break;
        }
    }

    if (first_is_reg_use) {
        return CALL_CONV_REGISTER;
    }

    /* Default to C convention */
    return CALL_CONV_C;
}

void analyze_calling_conventions(disasm_context_t *ctx) {
    if (!ctx->data || ctx->data_size == 0) return;

    for (size_t f = 0; f < ctx->func_info_count; f++) {
        uint32_t entry = ctx->func_info[f].entry;
        call_conv_t conv = detect_calling_convention(ctx, entry);

        /* Store in func_info (Sprint 5.5) */
        ctx->func_info[f].call_conv = (uint8_t)conv;

        /* Also add as a pattern annotation for verbose output */
        if (conv != CALL_CONV_UNKNOWN) {
            const char *desc = "Unknown convention";
            switch (conv) {
                case CALL_CONV_C: desc = "C calling convention"; break;
                case CALL_CONV_PASCAL: desc = "Pascal calling convention"; break;
                case CALL_CONV_REGISTER: desc = "Register calling convention"; break;
                case CALL_CONV_TOOLBOX: desc = "IIgs Toolbox convention"; break;
                case CALL_CONV_INTERRUPT: desc = "Interrupt handler"; break;
                default: break;
            }
            add_pattern(ctx, PATTERN_PROLOGUE, entry, entry + 10, desc);
        }
    }
}
