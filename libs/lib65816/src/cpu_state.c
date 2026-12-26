/**
 * @file cpu_state.c
 * @brief CPU State Tracking Implementation
 */

#include "lib65816_cpu.h"
#include <stdio.h>
#include <string.h>

/*===========================================================================
 * Opcode Constants for State Updates
 *===========================================================================*/

#define OP_REP  0xC2  /* Reset Processor Status Bits */
#define OP_SEP  0xE2  /* Set Processor Status Bits */
#define OP_XCE  0xFB  /* Exchange Carry and Emulation */
#define OP_CLC  0x18  /* Clear Carry */
#define OP_SEC  0x38  /* Set Carry */
#define OP_PHP  0x08  /* Push Processor Status */
#define OP_PLP  0x28  /* Pull Processor Status */
#define OP_WDM  0x42  /* ext32: Mode control (WDM #$32 = 32-bit on, WDM #$00 = off) */

/*===========================================================================
 * CPU State Functions
 *===========================================================================*/

void cpu_state_init(cpu_state_t *state) {
    if (!state) return;

    /* Power-on state: 6502 emulation mode */
    state->e_flag = true;   /* Emulation mode */
    state->m_flag = true;   /* 8-bit accumulator */
    state->x_flag = true;   /* 8-bit index registers */
    state->dp = 0x0000;     /* Direct page at $0000 */
    state->dbr = 0x00;      /* Data bank 0 */
    state->pbr = 0x00;      /* Program bank 0 */
    state->e32_flag = false; /* Not in 32-bit mode */
    state->c_flag = false;
    state->c_known = false;
    state->php_saved = false;
    state->php_m_flag = true;
    state->php_x_flag = true;
    state->php_c_flag = false;
    state->php_c_known = false;
}

void cpu_state_init_native(cpu_state_t *state, bool m_flag, bool x_flag) {
    if (!state) return;

    state->e_flag = false;  /* Native mode */
    state->m_flag = m_flag;
    state->x_flag = x_flag;
    state->dp = 0x0000;
    state->dbr = 0x00;
    state->pbr = 0x00;
    state->e32_flag = false; /* Not in 32-bit mode */
    state->c_flag = false;
    state->c_known = false;
    state->php_saved = false;
    state->php_m_flag = m_flag;
    state->php_x_flag = x_flag;
    state->php_c_flag = false;
    state->php_c_known = false;
}

void cpu_state_update(cpu_state_t *state, uint8_t opcode, const uint8_t *operand) {
    if (!state) return;

    switch (opcode) {
        case OP_REP:
            /* REP #$xx - Clear bits in processor status */
            if (operand) {
                if (operand[0] & CPU_FLAG_C) {
                    state->c_flag = false;
                    state->c_known = true;
                }
                if (!state->e_flag) {
                    if (operand[0] & CPU_FLAG_M) {
                        state->m_flag = false;  /* 16-bit accumulator */
                    }
                    if (operand[0] & CPU_FLAG_X) {
                        state->x_flag = false;  /* 16-bit index */
                    }
                }
            }
            break;

        case OP_SEP:
            /* SEP #$xx - Set bits in processor status */
            if (operand) {
                if (operand[0] & CPU_FLAG_C) {
                    state->c_flag = true;
                    state->c_known = true;
                }
                if (!state->e_flag) {
                    if (operand[0] & CPU_FLAG_M) {
                        state->m_flag = true;   /* 8-bit accumulator */
                    }
                    if (operand[0] & CPU_FLAG_X) {
                        state->x_flag = true;   /* 8-bit index */
                    }
                }
            }
            break;

        case OP_CLC:
            state->c_flag = false;
            state->c_known = true;
            break;

        case OP_SEC:
            state->c_flag = true;
            state->c_known = true;
            break;

        case OP_XCE:
            /* XCE - Exchange Carry and Emulation bits */
            if (!state->c_known) {
                break;
            }
            if (state->e_flag) {
                if (!state->c_flag) {
                    /* Entering native mode: M/X retain emulation values initially */
                    state->e_flag = false;
                }
                state->c_flag = true;  /* Old E bit */
            } else {
                bool enter_emulation = state->c_flag;
                state->c_flag = false; /* Old E bit */
                if (enter_emulation) {
                    state->e_flag = true;
                    state->m_flag = true;
                    state->x_flag = true;
                }
            }
            state->c_known = true;
            break;

        case OP_PHP:
            /* PHP saves current M/X flags — track them for PLP restore */
            state->php_saved = true;
            state->php_m_flag = state->m_flag;
            state->php_x_flag = state->x_flag;
            state->php_c_flag = state->c_flag;
            state->php_c_known = state->c_known;
            break;

        case OP_PLP:
            /* PLP restores processor status — if we tracked PHP, restore M/X */
            if (state->php_saved) {
                state->m_flag = state->php_m_flag;
                state->x_flag = state->php_x_flag;
                state->c_flag = state->php_c_flag;
                state->c_known = state->php_c_known;
                state->php_saved = false;
            }
            /* If no PHP was tracked, leave M/X unchanged (best guess) */
            break;

        case OP_WDM:
            /* WDM - ext32 mode control */
            /* WDM #$32 enables 32-bit mode, WDM #$00 disables it */
            if (operand) {
                if (operand[0] == 0x32) {
                    state->e32_flag = true;  /* Enable 32-bit mode */
                } else if (operand[0] == 0x00) {
                    state->e32_flag = false; /* Disable 32-bit mode */
                }
                /* Other WDM operands are reserved/NOP */
            }
            break;

        default:
            /* Most opcodes don't affect processor mode */
            break;
    }

    /* In emulation mode, M and X are always 1 */
    if (state->e_flag) {
        state->m_flag = true;
        state->x_flag = true;
    }
}

/*===========================================================================
 * LONGA/LONGI Directive Support
 *===========================================================================*/

void cpu_state_set_longa(cpu_state_t *state, bool on) {
    if (!state) return;

    /* LONGA ON means 16-bit accumulator (M=0) */
    /* LONGA OFF means 8-bit accumulator (M=1) */
    state->m_flag = !on;

    /* Setting LONGA implies native mode */
    state->e_flag = false;
}

void cpu_state_set_longi(cpu_state_t *state, bool on) {
    if (!state) return;

    /* LONGI ON means 16-bit index (X=0) */
    /* LONGI OFF means 8-bit index (X=1) */
    state->x_flag = !on;

    /* Setting LONGI implies native mode */
    state->e_flag = false;
}
