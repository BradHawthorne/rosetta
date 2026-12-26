/**
 * @file const_prop.c
 * @brief Constant Propagation Analysis Module
 *
 * Tracks constant values through registers and memory to identify
 * compile-time constants and enable further optimization.
 *
 * Features:
 * - Value lattice with multiple states (undefined, constant, range, unknown)
 * - Register constant tracking (A, X, Y, S, DP, DBR, PBR, P)
 * - Memory constant tracking for known store locations
 * - Arithmetic operation propagation (INC, DEC, ASL, LSR, AND, ORA, EOR)
 * - Transfer instruction propagation (TAX, TAY, TXA, TYA)
 * - M/X flag awareness for proper value width
 *
 * Extracted from Iteration 39 during Sprint 1.2 modularization.
 */

#include "disasm_internal.h"
#include "deasm_bytes.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/*===========================================================================
 * Context Management
 *===========================================================================*/

/**
 * Create constant propagation context
 */
constprop_ctx_t *constprop_create(void) {
    constprop_ctx_t *ctx = calloc(1, sizeof(constprop_ctx_t));
    if (!ctx) return NULL;

    ctx->mem_capacity = 256;
    ctx->mem_consts = calloc(ctx->mem_capacity, sizeof(const_mem_t));
    if (!ctx->mem_consts) {
        free(ctx);
        return NULL;
    }

    /* Initialize registers to undefined */
    for (int i = 0; i < CREG_COUNT; i++) {
        ctx->regs[i].state = CONST_UNDEF;
        ctx->regs[i].width = 2;  /* Default 16-bit */
    }

    /* Stack pointer typically starts at known range */
    ctx->regs[CREG_S].state = CONST_RANGE;
    ctx->regs[CREG_S].min_val = 0x0100;
    ctx->regs[CREG_S].max_val = 0x01FF;

    ctx->m_flag = false;  /* Start with 16-bit A */
    ctx->x_flag = false;  /* Start with 16-bit X/Y */

    return ctx;
}

/**
 * Destroy constant propagation context
 */
void constprop_destroy(constprop_ctx_t *ctx) {
    if (!ctx) return;
    free(ctx->mem_consts);
    free(ctx);
}

/**
 * Reset context for new analysis pass
 */
void constprop_reset(constprop_ctx_t *ctx) {
    if (!ctx) return;

    /* Reset registers to undefined */
    for (int i = 0; i < CREG_COUNT; i++) {
        ctx->regs[i].state = CONST_UNDEF;
        ctx->regs[i].width = 2;
    }

    /* Reset stack pointer range */
    ctx->regs[CREG_S].state = CONST_RANGE;
    ctx->regs[CREG_S].min_val = 0x0100;
    ctx->regs[CREG_S].max_val = 0x01FF;

    /* Clear memory constants */
    ctx->mem_count = 0;

    /* Reset statistics */
    ctx->constants_found = 0;
    ctx->loads_optimized = 0;
    ctx->branches_resolved = 0;
    ctx->compares_resolved = 0;

    /* Reset flags */
    ctx->m_flag = false;
    ctx->x_flag = false;
}

/*===========================================================================
 * Register Value Tracking
 *===========================================================================*/

/**
 * Set register to constant value
 */
static void constprop_set_reg(constprop_ctx_t *ctx, const_reg_t reg,
                              uint32_t value, uint32_t addr) {
    if (!ctx || reg >= CREG_COUNT) return;

    ctx->regs[reg].state = CONST_VALUE;
    ctx->regs[reg].value = value;
    ctx->regs[reg].def_addr = addr;
    ctx->regs[reg].width = (reg == CREG_A && ctx->m_flag) ||
                            ((reg == CREG_X || reg == CREG_Y) && ctx->x_flag) ? 1 : 2;
    ctx->constants_found++;
}

/**
 * Set register to unknown value
 */
static void constprop_set_unknown(constprop_ctx_t *ctx, const_reg_t reg) {
    if (!ctx || reg >= CREG_COUNT) return;
    ctx->regs[reg].state = CONST_UNKNOWN;
}

/**
 * Set register to known range
 */
static void constprop_set_range(constprop_ctx_t *ctx, const_reg_t reg,
                                uint32_t min_val, uint32_t max_val) {
    if (!ctx || reg >= CREG_COUNT) return;
    ctx->regs[reg].state = CONST_RANGE;
    ctx->regs[reg].min_val = min_val;
    ctx->regs[reg].max_val = max_val;
}

/**
 * Check if register has known constant value
 */
bool constprop_is_const(const constprop_ctx_t *ctx, const_reg_t reg) {
    if (!ctx || reg >= CREG_COUNT) return false;
    return ctx->regs[reg].state == CONST_VALUE;
}

/**
 * Get constant value of register
 */
uint32_t constprop_get_value(const constprop_ctx_t *ctx, const_reg_t reg) {
    if (!ctx || reg >= CREG_COUNT) return 0;
    return ctx->regs[reg].value;
}

/**
 * Get register state
 */
const_state_t constprop_get_state(const constprop_ctx_t *ctx, const_reg_t reg) {
    if (!ctx || reg >= CREG_COUNT) return CONST_UNKNOWN;
    return ctx->regs[reg].state;
}

/*===========================================================================
 * Memory Constant Tracking
 *===========================================================================*/

/**
 * Add memory constant
 */
static void constprop_add_mem(constprop_ctx_t *ctx, uint32_t addr,
                              const const_val_t *val, bool is_dp) {
    if (!ctx || !val) return;

    /* Check if already exists - update it */
    for (size_t i = 0; i < ctx->mem_count; i++) {
        if (ctx->mem_consts[i].addr == addr) {
            ctx->mem_consts[i].value = *val;
            return;
        }
    }

    /* Grow array if needed */
    if (ctx->mem_count >= ctx->mem_capacity) {
        size_t new_cap = ctx->mem_capacity * 2;
        const_mem_t *new_mem = realloc(ctx->mem_consts, new_cap * sizeof(const_mem_t));
        if (!new_mem) return;
        ctx->mem_consts = new_mem;
        ctx->mem_capacity = new_cap;
    }

    const_mem_t *m = &ctx->mem_consts[ctx->mem_count++];
    m->addr = addr;
    m->value = *val;
    m->is_absolute = !is_dp;
    m->is_dp = is_dp;
}

/**
 * Look up memory constant
 */
const const_val_t *constprop_get_mem(const constprop_ctx_t *ctx, uint32_t addr) {
    if (!ctx) return NULL;

    for (size_t i = 0; i < ctx->mem_count; i++) {
        if (ctx->mem_consts[i].addr == addr) {
            return &ctx->mem_consts[i].value;
        }
    }
    return NULL;
}

/*===========================================================================
 * Instruction Analysis
 *===========================================================================*/

/**
 * Analyze single instruction for constant propagation
 */
static void constprop_analyze_instr(constprop_ctx_t *ctx,
                                    uint8_t opcode, const uint8_t *operand_bytes,
                                    size_t instr_size, uint32_t addr) {
    if (!ctx) return;

    uint32_t operand = 0;

    /* Extract operand based on instruction length */
    if (instr_size >= 2 && operand_bytes) {
        operand = operand_bytes[0];
        if (instr_size >= 3) {
            operand |= (uint32_t)operand_bytes[1] << 8;
            if (instr_size >= 4) {
                operand |= (uint32_t)operand_bytes[2] << 16;
            }
        }
    }

    switch (opcode) {
        /* LDA immediate */
        case 0xA9:
            constprop_set_reg(ctx, CREG_A, operand, addr);
            ctx->loads_optimized++;
            break;

        /* LDX immediate */
        case 0xA2:
            constprop_set_reg(ctx, CREG_X, operand, addr);
            ctx->loads_optimized++;
            break;

        /* LDY immediate */
        case 0xA0:
            constprop_set_reg(ctx, CREG_Y, operand, addr);
            ctx->loads_optimized++;
            break;

        /* TXA - transfer X to A */
        case 0x8A:
            if (constprop_is_const(ctx, CREG_X)) {
                constprop_set_reg(ctx, CREG_A,
                                  constprop_get_value(ctx, CREG_X), addr);
            } else {
                constprop_set_unknown(ctx, CREG_A);
            }
            break;

        /* TYA - transfer Y to A */
        case 0x98:
            if (constprop_is_const(ctx, CREG_Y)) {
                constprop_set_reg(ctx, CREG_A,
                                  constprop_get_value(ctx, CREG_Y), addr);
            } else {
                constprop_set_unknown(ctx, CREG_A);
            }
            break;

        /* TAX - transfer A to X */
        case 0xAA:
            if (constprop_is_const(ctx, CREG_A)) {
                constprop_set_reg(ctx, CREG_X,
                                  constprop_get_value(ctx, CREG_A), addr);
            } else {
                constprop_set_unknown(ctx, CREG_X);
            }
            break;

        /* TAY - transfer A to Y */
        case 0xA8:
            if (constprop_is_const(ctx, CREG_A)) {
                constprop_set_reg(ctx, CREG_Y,
                                  constprop_get_value(ctx, CREG_A), addr);
            } else {
                constprop_set_unknown(ctx, CREG_Y);
            }
            break;

        /* INX */
        case 0xE8:
            if (constprop_is_const(ctx, CREG_X)) {
                uint32_t val = constprop_get_value(ctx, CREG_X) + 1;
                uint32_t mask = ctx->x_flag ? 0xFF : 0xFFFF;
                constprop_set_reg(ctx, CREG_X, val & mask, addr);
            } else {
                constprop_set_unknown(ctx, CREG_X);
            }
            break;

        /* DEX */
        case 0xCA:
            if (constprop_is_const(ctx, CREG_X)) {
                uint32_t val = constprop_get_value(ctx, CREG_X) - 1;
                uint32_t mask = ctx->x_flag ? 0xFF : 0xFFFF;
                constprop_set_reg(ctx, CREG_X, val & mask, addr);
            } else {
                constprop_set_unknown(ctx, CREG_X);
            }
            break;

        /* INY */
        case 0xC8:
            if (constprop_is_const(ctx, CREG_Y)) {
                uint32_t val = constprop_get_value(ctx, CREG_Y) + 1;
                uint32_t mask = ctx->x_flag ? 0xFF : 0xFFFF;
                constprop_set_reg(ctx, CREG_Y, val & mask, addr);
            } else {
                constprop_set_unknown(ctx, CREG_Y);
            }
            break;

        /* DEY */
        case 0x88:
            if (constprop_is_const(ctx, CREG_Y)) {
                uint32_t val = constprop_get_value(ctx, CREG_Y) - 1;
                uint32_t mask = ctx->x_flag ? 0xFF : 0xFFFF;
                constprop_set_reg(ctx, CREG_Y, val & mask, addr);
            } else {
                constprop_set_unknown(ctx, CREG_Y);
            }
            break;

        /* INC A */
        case 0x1A:
            if (constprop_is_const(ctx, CREG_A)) {
                uint32_t val = constprop_get_value(ctx, CREG_A) + 1;
                uint32_t mask = ctx->m_flag ? 0xFF : 0xFFFF;
                constprop_set_reg(ctx, CREG_A, val & mask, addr);
            } else {
                constprop_set_unknown(ctx, CREG_A);
            }
            break;

        /* DEC A */
        case 0x3A:
            if (constprop_is_const(ctx, CREG_A)) {
                uint32_t val = constprop_get_value(ctx, CREG_A) - 1;
                uint32_t mask = ctx->m_flag ? 0xFF : 0xFFFF;
                constprop_set_reg(ctx, CREG_A, val & mask, addr);
            } else {
                constprop_set_unknown(ctx, CREG_A);
            }
            break;

        /* ASL A */
        case 0x0A:
            if (constprop_is_const(ctx, CREG_A)) {
                uint32_t val = constprop_get_value(ctx, CREG_A) << 1;
                uint32_t mask = ctx->m_flag ? 0xFF : 0xFFFF;
                constprop_set_reg(ctx, CREG_A, val & mask, addr);
            } else {
                constprop_set_unknown(ctx, CREG_A);
            }
            break;

        /* LSR A */
        case 0x4A:
            if (constprop_is_const(ctx, CREG_A)) {
                uint32_t val = constprop_get_value(ctx, CREG_A) >> 1;
                constprop_set_reg(ctx, CREG_A, val, addr);
            } else {
                constprop_set_unknown(ctx, CREG_A);
            }
            break;

        /* ROL A - needs carry, so result unknown unless we track carry */
        case 0x2A:
            constprop_set_unknown(ctx, CREG_A);
            break;

        /* ROR A - needs carry, so result unknown unless we track carry */
        case 0x6A:
            constprop_set_unknown(ctx, CREG_A);
            break;

        /* AND immediate */
        case 0x29:
            if (constprop_is_const(ctx, CREG_A)) {
                uint32_t val = constprop_get_value(ctx, CREG_A) & operand;
                constprop_set_reg(ctx, CREG_A, val, addr);
            } else {
                constprop_set_unknown(ctx, CREG_A);
            }
            break;

        /* ORA immediate */
        case 0x09:
            if (constprop_is_const(ctx, CREG_A)) {
                uint32_t val = constprop_get_value(ctx, CREG_A) | operand;
                constprop_set_reg(ctx, CREG_A, val, addr);
            } else {
                constprop_set_unknown(ctx, CREG_A);
            }
            break;

        /* EOR immediate */
        case 0x49:
            if (constprop_is_const(ctx, CREG_A)) {
                uint32_t val = constprop_get_value(ctx, CREG_A) ^ operand;
                constprop_set_reg(ctx, CREG_A, val, addr);
            } else {
                constprop_set_unknown(ctx, CREG_A);
            }
            break;

        /* ADC immediate - carry is generally unknown */
        case 0x69:
            constprop_set_unknown(ctx, CREG_A);
            break;

        /* SBC immediate - carry is generally unknown */
        case 0xE9:
            constprop_set_unknown(ctx, CREG_A);
            break;

        /* REP - clear processor bits */
        case 0xC2:
            if (operand & 0x20) ctx->m_flag = false;  /* Clear M flag */
            if (operand & 0x10) ctx->x_flag = false;  /* Clear X flag */
            break;

        /* SEP - set processor bits */
        case 0xE2:
            if (operand & 0x20) ctx->m_flag = true;   /* Set M flag */
            if (operand & 0x10) ctx->x_flag = true;   /* Set X flag */
            break;

        /* STA - track if we know the value */
        case 0x85: case 0x95: case 0x8D: case 0x9D:
        case 0x99: case 0x8F: case 0x81: case 0x91:
        case 0x87: case 0x97: case 0x92: case 0x83: case 0x93:
            if (constprop_is_const(ctx, CREG_A)) {
                const_val_t val;
                val.state = CONST_VALUE;
                val.value = constprop_get_value(ctx, CREG_A);
                val.def_addr = addr;
                val.width = ctx->m_flag ? 1 : 2;
                constprop_add_mem(ctx, operand, &val, opcode == 0x85);
            }
            break;

        /* LDA from memory - check if location has known value */
        case 0xA5: case 0xB5: case 0xAD: case 0xBD:
        case 0xB9: case 0xAF: case 0xA1: case 0xB1:
        case 0xA7: case 0xB7: case 0xB2: case 0xA3: case 0xB3: {
            const const_val_t *mem_val = constprop_get_mem(ctx, operand);
            if (mem_val && mem_val->state == CONST_VALUE) {
                constprop_set_reg(ctx, CREG_A, mem_val->value, addr);
                ctx->loads_optimized++;
            } else {
                constprop_set_unknown(ctx, CREG_A);
            }
            break;
        }

        /* PHA - doesn't change A, but could track on stack */
        case 0x48:
            break;

        /* PLA - A becomes unknown (we don't track stack precisely) */
        case 0x68:
            constprop_set_unknown(ctx, CREG_A);
            break;

        /* PHX/PHY - don't change X/Y */
        case 0xDA: case 0x5A:
            break;

        /* PLX - X becomes unknown */
        case 0xFA:
            constprop_set_unknown(ctx, CREG_X);
            break;

        /* PLY - Y becomes unknown */
        case 0x7A:
            constprop_set_unknown(ctx, CREG_Y);
            break;

        /* JSR/JSL - callee may modify registers */
        case 0x20: case 0x22: case 0xFC:
            constprop_set_unknown(ctx, CREG_A);
            constprop_set_unknown(ctx, CREG_X);
            constprop_set_unknown(ctx, CREG_Y);
            break;

        /* XBA - exchange B and A (low bytes) */
        case 0xEB:
            constprop_set_unknown(ctx, CREG_A);
            break;

        /* TXS - transfer X to S */
        case 0x9A:
            if (constprop_is_const(ctx, CREG_X)) {
                constprop_set_reg(ctx, CREG_S,
                                  constprop_get_value(ctx, CREG_X), addr);
            } else {
                constprop_set_unknown(ctx, CREG_S);
            }
            break;

        /* TSX - transfer S to X */
        case 0xBA:
            if (constprop_is_const(ctx, CREG_S)) {
                constprop_set_reg(ctx, CREG_X,
                                  constprop_get_value(ctx, CREG_S), addr);
            } else if (ctx->regs[CREG_S].state == CONST_RANGE) {
                constprop_set_range(ctx, CREG_X,
                                    ctx->regs[CREG_S].min_val,
                                    ctx->regs[CREG_S].max_val);
            } else {
                constprop_set_unknown(ctx, CREG_X);
            }
            break;

        default:
            /* Many other instructions may modify registers */
            break;
    }
}

/*===========================================================================
 * Main Analysis Entry Point
 *===========================================================================*/

/**
 * Analyze code for constant propagation
 */
void constprop_analyze(disasm_context_t *ctx) {
    if (!ctx || !ctx->data || ctx->data_size == 0) return;

    /* Create constant propagation context if needed */
    if (!ctx->constprop) {
        ctx->constprop = constprop_create();
        if (!ctx->constprop) return;
    } else {
        constprop_reset(ctx->constprop);
    }

    constprop_ctx_t *cp = ctx->constprop;
    cpu_state_t local_state = ctx->cpu_state;  /* Local copy - never write back */
    cp->m_flag = local_state.m_flag;
    cp->x_flag = local_state.x_flag;

    size_t offset = 0;
    while (offset < ctx->data_size) {
        uint32_t addr = ctx->base_address + (uint32_t)offset;

        /* Skip if not code (is_code is a bitset, 1 bit per byte offset) */
        if (ctx->is_code && !(ctx->is_code[offset / 8] & (1u << (offset % 8)))) {
            offset++;
            continue;
        }

        uint8_t opcode = ctx->data[offset];

        /* Get instruction info */
        const opcode_info_t *info = lib65816_get_opcode(opcode);
        if (!info) {
            offset++;
            continue;
        }

        int operand_size = lib65816_get_operand_size(info->addr_mode,
                                                      cp->m_flag, cp->x_flag, false);
        /* EXT-04: a truncated instruction at the end of the data stops the
         * walk; no short operand is analysed. */
        bool truncated = false;
        const uint8_t *operand_bytes = deasm_operand(ctx->data, offset, ctx->data_size,
                                                    (size_t)(operand_size > 0 ? operand_size : 0),
                                                    &truncated);
        if (truncated) break;
        size_t instr_len = 1 + (size_t)(operand_size > 0 ? operand_size : 0);
        constprop_analyze_instr(cp, opcode, operand_bytes,
                                instr_len, addr);

        /* Update local mode flags from REP/SEP (never mutate ctx->cpu_state) */
        if (info->flags & F_MODE) {
            cpu_state_update(&local_state, opcode, operand_bytes);
            cp->m_flag = local_state.m_flag;
            cp->x_flag = local_state.x_flag;
        }

        offset += 1 + operand_size;
    }
}

/*===========================================================================
 * Statistics and Reporting
 *===========================================================================*/

/**
 * Get constant propagation statistics
 */
void constprop_get_stats(const constprop_ctx_t *ctx, size_t *constants,
                         size_t *loads, size_t *branches) {
    if (!ctx) return;
    if (constants) *constants = ctx->constants_found;
    if (loads) *loads = ctx->loads_optimized;
    if (branches) *branches = ctx->branches_resolved;
}

/**
 * Get register name for reporting
 */
static const char *const_reg_name(const_reg_t reg) {
    static const char *names[] = {"A", "X", "Y", "S", "DP", "DBR", "PBR", "P"};
    return (reg < CREG_COUNT) ? names[reg] : "?";
}

/**
 * Print constant propagation report
 */
void constprop_print(const constprop_ctx_t *ctx, FILE *fp) {
    if (!ctx || !fp) return;

    fprintf(fp, "\n; Constant Propagation Analysis\n");
    fprintf(fp, "; =============================\n");
    fprintf(fp, "; Constants found: %zu\n", ctx->constants_found);
    fprintf(fp, "; Loads with known value: %zu\n", ctx->loads_optimized);
    fprintf(fp, "; Branches resolved: %zu\n", ctx->branches_resolved);
    fprintf(fp, "; Compares resolved: %zu\n", ctx->compares_resolved);
    fprintf(fp, "; Memory constants tracked: %zu\n", ctx->mem_count);

    /* Show current register state */
    fprintf(fp, ";\n; Final register state:\n");
    for (int i = 0; i < CREG_COUNT; i++) {
        const const_val_t *v = &ctx->regs[i];
        fprintf(fp, ";   %s: ", const_reg_name((const_reg_t)i));
        switch (v->state) {
            case CONST_UNDEF:
                fprintf(fp, "undefined\n");
                break;
            case CONST_VALUE:
                fprintf(fp, "$%04X (set at $%06X)\n",
                        v->value & 0xFFFF, v->def_addr);
                break;
            case CONST_RANGE:
                fprintf(fp, "[$%04X-$%04X]\n", v->min_val, v->max_val);
                break;
            case CONST_NONZERO:
                fprintf(fp, "non-zero\n");
                break;
            case CONST_ZERO:
                fprintf(fp, "zero\n");
                break;
            case CONST_UNKNOWN:
                fprintf(fp, "unknown\n");
                break;
        }
    }

    /* Show memory constants (first 20) */
    if (ctx->mem_count > 0) {
        fprintf(fp, ";\n; Memory constants (first 20):\n");
        size_t show = ctx->mem_count < 20 ? ctx->mem_count : 20;
        for (size_t i = 0; i < show; i++) {
            const const_mem_t *m = &ctx->mem_consts[i];
            if (m->value.state == CONST_VALUE) {
                fprintf(fp, ";   $%06X = $%04X (%s)\n",
                        m->addr, m->value.value & 0xFFFF,
                        m->is_dp ? "dp" : "abs");
            }
        }
        if (ctx->mem_count > 20) {
            fprintf(fp, ";   ... and %zu more\n", ctx->mem_count - 20);
        }
    }
}
