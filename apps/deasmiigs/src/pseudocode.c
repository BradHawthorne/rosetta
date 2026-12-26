/**
 * @file pseudocode.c
 * @brief C-like Pseudocode Generation for 65816 Instructions
 *
 * Generates readable C-like comments showing what instructions do.
 * Ported from original project_rosetta/decompiler/include/pseudocode.h
 *
 * Part of Sprint 6.2 - Pseudocode Output
 */

#include "pseudocode.h"
#include <stdio.h>
#include <string.h>

/*===========================================================================
 * Helper Functions
 *===========================================================================*/

/* Check if addressing mode is immediate */
static bool is_immediate(addr_mode_t mode) {
    return mode == AM_IMMEDIATE || mode == AM_IMMEDIATE_M || mode == AM_IMMEDIATE_X;
}

/* Check if addressing mode uses indirection */
static bool is_indirect(addr_mode_t mode) {
    switch (mode) {
        case AM_DP_INDIRECT:
        case AM_DP_INDIRECT_LONG:
        case AM_DP_INDIRECT_X:
        case AM_DP_INDIRECT_Y:
        case AM_DP_INDIRECT_LONG_Y:
        case AM_SR_INDIRECT_Y:
        case AM_ABSOLUTE_INDIRECT:
        case AM_ABSOLUTE_INDIRECT_LONG:
        case AM_ABSOLUTE_X_INDIRECT:
            return true;
        default:
            return false;
    }
}

/*===========================================================================
 * Operand Formatting
 *===========================================================================*/

int pseudocode_format_operand(addr_mode_t addr_mode, uint32_t operand,
                              const char *label_name,
                              char *buffer, size_t buf_size) {
    if (!buffer || buf_size < 16) return 0;

    /* Use label if provided */
    if (label_name && label_name[0]) {
        return snprintf(buffer, buf_size, "%s", label_name);
    }

    /* Format based on operand size */
    if (addr_mode == AM_ABSOLUTE_LONG || addr_mode == AM_ABSOLUTE_X_LONG ||
        addr_mode == AM_ABSOLUTE_Y_LONG) {
        return snprintf(buffer, buf_size, "$%06X", operand & 0xFFFFFF);
    } else if (addr_mode == AM_ABSOLUTE || addr_mode == AM_ABSOLUTE_X ||
               addr_mode == AM_ABSOLUTE_Y || addr_mode == AM_ABSOLUTE_INDIRECT ||
               addr_mode == AM_ABSOLUTE_INDIRECT_LONG ||
               addr_mode == AM_ABSOLUTE_X_INDIRECT ||
               addr_mode == AM_IMMEDIATE_M || addr_mode == AM_IMMEDIATE_X ||
               addr_mode == AM_RELATIVE_LONG) {
        return snprintf(buffer, buf_size, "$%04X", operand & 0xFFFF);
    } else {
        return snprintf(buffer, buf_size, "$%02X", operand & 0xFF);
    }
}

/*===========================================================================
 * Pseudocode Generation
 *===========================================================================*/

bool pseudocode_generate(mnemonic_t mnemonic, addr_mode_t addr_mode,
                         uint8_t opcode, uint32_t operand,
                         const char *label_name,
                         char *buffer, size_t buf_size) {
    pseudocode_config_t config = PSEUDOCODE_CONFIG_DEFAULT;
    return pseudocode_generate_ex(mnemonic, addr_mode, opcode, operand,
                                  label_name, &config, buffer, buf_size);
}

bool pseudocode_generate_ex(mnemonic_t mnemonic, addr_mode_t addr_mode,
                            uint8_t opcode, uint32_t operand,
                            const char *label_name,
                            const pseudocode_config_t *config,
                            char *buffer, size_t buf_size) {
    (void)opcode;   /* Currently unused - may be used for mode-specific output */
    (void)config;   /* Currently unused - may be used for future config options */

    if (!buffer || buf_size < 32) return false;

    buffer[0] = '\0';

    /* Format operand for display */
    char op[64] = {0};
    pseudocode_format_operand(addr_mode, operand, label_name, op, sizeof(op));

    /* Determine memory access prefix */
    const char *mem_prefix = "";
    if (is_indirect(addr_mode)) {
        mem_prefix = "**";
    } else if (!is_immediate(addr_mode) && addr_mode != AM_IMPLIED &&
               addr_mode != AM_ACCUMULATOR) {
        mem_prefix = "*";
    }

    /* Add index suffix for indexed modes */
    char indexed_op[80];
    switch (addr_mode) {
        case AM_ABSOLUTE_X:
        case AM_ABSOLUTE_X_LONG:
        case AM_DP_X:
        case AM_DP_INDIRECT_X:
            snprintf(indexed_op, sizeof(indexed_op), "%s[X]", op);
            strncpy(op, indexed_op, sizeof(op) - 1);
            break;
        case AM_ABSOLUTE_Y:
        case AM_ABSOLUTE_Y_LONG:
        case AM_DP_Y:
        case AM_DP_INDIRECT_Y:
        case AM_DP_INDIRECT_LONG_Y:
        case AM_SR_INDIRECT_Y:
            snprintf(indexed_op, sizeof(indexed_op), "%s[Y]", op);
            strncpy(op, indexed_op, sizeof(op) - 1);
            break;
        case AM_STACK_RELATIVE:
            snprintf(indexed_op, sizeof(indexed_op), "SP[%s]", op);
            strncpy(op, indexed_op, sizeof(op) - 1);
            mem_prefix = "";  /* Already showing stack access */
            break;
        default:
            break;
    }

    switch (mnemonic) {
        /* Load instructions */
        case I_LDA:
            if (is_immediate(addr_mode)) {
                snprintf(buffer, buf_size, "A = %s", op);
            } else {
                snprintf(buffer, buf_size, "A = %s%s", mem_prefix, op);
            }
            return true;

        case I_LDX:
            if (is_immediate(addr_mode)) {
                snprintf(buffer, buf_size, "X = %s", op);
            } else {
                snprintf(buffer, buf_size, "X = %s%s", mem_prefix, op);
            }
            return true;

        case I_LDY:
            if (is_immediate(addr_mode)) {
                snprintf(buffer, buf_size, "Y = %s", op);
            } else {
                snprintf(buffer, buf_size, "Y = %s%s", mem_prefix, op);
            }
            return true;

        /* Store instructions */
        case I_STA:
            snprintf(buffer, buf_size, "%s%s = A", mem_prefix, op);
            return true;

        case I_STX:
            snprintf(buffer, buf_size, "%s%s = X", mem_prefix, op);
            return true;

        case I_STY:
            snprintf(buffer, buf_size, "%s%s = Y", mem_prefix, op);
            return true;

        case I_STZ:
            snprintf(buffer, buf_size, "%s%s = 0", mem_prefix, op);
            return true;

        /* Transfer instructions */
        case I_TAX: snprintf(buffer, buf_size, "X = A"); return true;
        case I_TAY: snprintf(buffer, buf_size, "Y = A"); return true;
        case I_TXA: snprintf(buffer, buf_size, "A = X"); return true;
        case I_TYA: snprintf(buffer, buf_size, "A = Y"); return true;
        case I_TXS: snprintf(buffer, buf_size, "SP = X"); return true;
        case I_TSX: snprintf(buffer, buf_size, "X = SP"); return true;
        case I_TXY: snprintf(buffer, buf_size, "Y = X"); return true;
        case I_TYX: snprintf(buffer, buf_size, "X = Y"); return true;
        case I_TCD: snprintf(buffer, buf_size, "DP = A"); return true;
        case I_TDC: snprintf(buffer, buf_size, "A = DP"); return true;
        case I_TCS: snprintf(buffer, buf_size, "SP = A"); return true;
        case I_TSC: snprintf(buffer, buf_size, "A = SP"); return true;

        /* Arithmetic instructions */
        case I_ADC:
            if (is_immediate(addr_mode)) {
                snprintf(buffer, buf_size, "A += %s + C", op);
            } else {
                snprintf(buffer, buf_size, "A += %s%s + C", mem_prefix, op);
            }
            return true;

        case I_SBC:
            if (is_immediate(addr_mode)) {
                snprintf(buffer, buf_size, "A -= %s - !C", op);
            } else {
                snprintf(buffer, buf_size, "A -= %s%s - !C", mem_prefix, op);
            }
            return true;

        case I_INC:
            if (addr_mode == AM_ACCUMULATOR) {
                snprintf(buffer, buf_size, "A++");
            } else {
                snprintf(buffer, buf_size, "(%s%s)++", mem_prefix, op);
            }
            return true;

        case I_DEC:
            if (addr_mode == AM_ACCUMULATOR) {
                snprintf(buffer, buf_size, "A--");
            } else {
                snprintf(buffer, buf_size, "(%s%s)--", mem_prefix, op);
            }
            return true;

        case I_INX: snprintf(buffer, buf_size, "X++"); return true;
        case I_INY: snprintf(buffer, buf_size, "Y++"); return true;
        case I_DEX: snprintf(buffer, buf_size, "X--"); return true;
        case I_DEY: snprintf(buffer, buf_size, "Y--"); return true;

        /* Logical instructions */
        case I_AND:
            if (is_immediate(addr_mode)) {
                snprintf(buffer, buf_size, "A &= %s", op);
            } else {
                snprintf(buffer, buf_size, "A &= %s%s", mem_prefix, op);
            }
            return true;

        case I_ORA:
            if (is_immediate(addr_mode)) {
                snprintf(buffer, buf_size, "A |= %s", op);
            } else {
                snprintf(buffer, buf_size, "A |= %s%s", mem_prefix, op);
            }
            return true;

        case I_EOR:
            if (is_immediate(addr_mode)) {
                snprintf(buffer, buf_size, "A ^= %s", op);
            } else {
                snprintf(buffer, buf_size, "A ^= %s%s", mem_prefix, op);
            }
            return true;

        /* Shift/rotate instructions */
        case I_ASL:
            if (addr_mode == AM_ACCUMULATOR) {
                snprintf(buffer, buf_size, "A <<= 1");
            } else {
                snprintf(buffer, buf_size, "%s%s <<= 1", mem_prefix, op);
            }
            return true;

        case I_LSR:
            if (addr_mode == AM_ACCUMULATOR) {
                snprintf(buffer, buf_size, "A >>= 1");
            } else {
                snprintf(buffer, buf_size, "%s%s >>= 1", mem_prefix, op);
            }
            return true;

        case I_ROL:
            if (addr_mode == AM_ACCUMULATOR) {
                snprintf(buffer, buf_size, "A = rol(A)");
            } else {
                snprintf(buffer, buf_size, "%s%s = rol(%s%s)", mem_prefix, op, mem_prefix, op);
            }
            return true;

        case I_ROR:
            if (addr_mode == AM_ACCUMULATOR) {
                snprintf(buffer, buf_size, "A = ror(A)");
            } else {
                snprintf(buffer, buf_size, "%s%s = ror(%s%s)", mem_prefix, op, mem_prefix, op);
            }
            return true;

        /* Compare instructions */
        case I_CMP:
            if (is_immediate(addr_mode)) {
                snprintf(buffer, buf_size, "cmp(A, %s)", op);
            } else {
                snprintf(buffer, buf_size, "cmp(A, %s%s)", mem_prefix, op);
            }
            return true;

        case I_CPX:
            if (is_immediate(addr_mode)) {
                snprintf(buffer, buf_size, "cmp(X, %s)", op);
            } else {
                snprintf(buffer, buf_size, "cmp(X, %s%s)", mem_prefix, op);
            }
            return true;

        case I_CPY:
            if (is_immediate(addr_mode)) {
                snprintf(buffer, buf_size, "cmp(Y, %s)", op);
            } else {
                snprintf(buffer, buf_size, "cmp(Y, %s%s)", mem_prefix, op);
            }
            return true;

        /* Branch instructions */
        case I_BEQ: snprintf(buffer, buf_size, "if (Z) goto %s", op); return true;
        case I_BNE: snprintf(buffer, buf_size, "if (!Z) goto %s", op); return true;
        case I_BCS: snprintf(buffer, buf_size, "if (C) goto %s", op); return true;
        case I_BCC: snprintf(buffer, buf_size, "if (!C) goto %s", op); return true;
        case I_BMI: snprintf(buffer, buf_size, "if (N) goto %s", op); return true;
        case I_BPL: snprintf(buffer, buf_size, "if (!N) goto %s", op); return true;
        case I_BVS: snprintf(buffer, buf_size, "if (V) goto %s", op); return true;
        case I_BVC: snprintf(buffer, buf_size, "if (!V) goto %s", op); return true;
        case I_BRA: snprintf(buffer, buf_size, "goto %s", op); return true;
        case I_BRL: snprintf(buffer, buf_size, "goto %s", op); return true;

        /* Jump/call instructions */
        case I_JMP:
            if (is_indirect(addr_mode)) {
                snprintf(buffer, buf_size, "goto *%s", op);
            } else {
                snprintf(buffer, buf_size, "goto %s", op);
            }
            return true;

        case I_JML:
            if (is_indirect(addr_mode)) {
                snprintf(buffer, buf_size, "goto *%s", op);
            } else {
                snprintf(buffer, buf_size, "goto %s", op);
            }
            return true;

        case I_JSR:
            if (is_indirect(addr_mode)) {
                snprintf(buffer, buf_size, "call (*%s)()", op);
            } else {
                snprintf(buffer, buf_size, "call %s()", op);
            }
            return true;

        case I_JSL:
            snprintf(buffer, buf_size, "call %s()", op);
            return true;

        /* Return instructions */
        case I_RTS: snprintf(buffer, buf_size, "return"); return true;
        case I_RTL: snprintf(buffer, buf_size, "return"); return true;
        case I_RTI: snprintf(buffer, buf_size, "return_interrupt()"); return true;

        /* Stack push instructions */
        case I_PHA: snprintf(buffer, buf_size, "push(A)"); return true;
        case I_PHX: snprintf(buffer, buf_size, "push(X)"); return true;
        case I_PHY: snprintf(buffer, buf_size, "push(Y)"); return true;
        case I_PHB: snprintf(buffer, buf_size, "push(DBR)"); return true;
        case I_PHD: snprintf(buffer, buf_size, "push(DP)"); return true;
        case I_PHK: snprintf(buffer, buf_size, "push(PBR)"); return true;
        case I_PHP: snprintf(buffer, buf_size, "push(P)"); return true;
        case I_PEA: snprintf(buffer, buf_size, "push(%s)", op); return true;
        case I_PEI: snprintf(buffer, buf_size, "push(*%s)", op); return true;
        case I_PER: snprintf(buffer, buf_size, "push(PC+%s)", op); return true;

        /* Stack pull instructions */
        case I_PLA: snprintf(buffer, buf_size, "A = pop()"); return true;
        case I_PLX: snprintf(buffer, buf_size, "X = pop()"); return true;
        case I_PLY: snprintf(buffer, buf_size, "Y = pop()"); return true;
        case I_PLB: snprintf(buffer, buf_size, "DBR = pop()"); return true;
        case I_PLD: snprintf(buffer, buf_size, "DP = pop()"); return true;
        case I_PLP: snprintf(buffer, buf_size, "P = pop()"); return true;

        /* Flag instructions */
        case I_SEC: snprintf(buffer, buf_size, "C = 1"); return true;
        case I_CLC: snprintf(buffer, buf_size, "C = 0"); return true;
        case I_SEI: snprintf(buffer, buf_size, "I = 1"); return true;
        case I_CLI: snprintf(buffer, buf_size, "I = 0"); return true;
        case I_SED: snprintf(buffer, buf_size, "D = 1"); return true;
        case I_CLD: snprintf(buffer, buf_size, "D = 0"); return true;
        case I_CLV: snprintf(buffer, buf_size, "V = 0"); return true;

        /* 65816 specific */
        case I_XCE: snprintf(buffer, buf_size, "swap(E, C)"); return true;
        case I_REP: snprintf(buffer, buf_size, "P &= ~%s", op); return true;
        case I_SEP: snprintf(buffer, buf_size, "P |= %s", op); return true;
        case I_XBA: snprintf(buffer, buf_size, "swap(A.lo, A.hi)"); return true;
        case I_WAI: snprintf(buffer, buf_size, "wait_interrupt()"); return true;
        case I_STP: snprintf(buffer, buf_size, "halt()"); return true;
        case I_WDM: snprintf(buffer, buf_size, "/* reserved */"); return true;

        /* Bit test */
        case I_BIT:
            if (is_immediate(addr_mode)) {
                snprintf(buffer, buf_size, "test(A & %s)", op);
            } else {
                snprintf(buffer, buf_size, "test(A & %s%s)", mem_prefix, op);
            }
            return true;

        case I_TRB:
            snprintf(buffer, buf_size, "%s%s &= ~A", mem_prefix, op);
            return true;

        case I_TSB:
            snprintf(buffer, buf_size, "%s%s |= A", mem_prefix, op);
            return true;

        /* Block move instructions */
        case I_MVN:
            snprintf(buffer, buf_size, "memcpy(dst++, src++, A+1)");
            return true;

        case I_MVP:
            snprintf(buffer, buf_size, "memcpy(dst--, src--, A+1)");
            return true;

        /* Interrupt instructions */
        case I_BRK:
            snprintf(buffer, buf_size, "breakpoint()");
            return true;

        case I_COP:
            snprintf(buffer, buf_size, "coprocessor(%s)", op);
            return true;

        /* NOP */
        case I_NOP:
            snprintf(buffer, buf_size, "/* nop */");
            return true;

        default:
            return false;
    }
}
