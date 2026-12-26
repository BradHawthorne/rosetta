/**
 * @file lib65816_cpu.h
 * @brief CPU State Tracking - M/X Flag Management
 *
 * Tracks the 65816 processor state for accurate instruction sizing.
 * Critical for:
 * - asmiigs: Correct immediate operand sizes during assembly
 * - deasmiigs: Accurate disassembly with REP/SEP tracking
 *
 * The 65816 has variable-length immediate operands based on:
 * - M flag: Accumulator size (0 = 16-bit, 1 = 8-bit)
 * - X flag: Index register size (0 = 16-bit, 1 = 8-bit)
 * - E flag: Emulation mode (forces 8-bit)
 */

#ifndef LIB65816_CPU_H
#define LIB65816_CPU_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * CPU State Structure
 *===========================================================================*/

typedef struct {
    bool     m_flag;     /* Memory/Accumulator size: true = 8-bit, false = 16-bit */
    bool     x_flag;     /* Index register size: true = 8-bit, false = 16-bit */
    bool     e_flag;     /* Emulation mode: true = 6502 emulation */
    bool     e32_flag;   /* ext32: 32-bit mode active (WDM #$32 on, WDM #$00 off) */
    bool     c_flag;     /* Carry flag when known */
    bool     c_known;    /* True if carry tracking is reliable */
    uint16_t dp;         /* Direct Page register */
    uint8_t  dbr;        /* Data Bank Register */
    uint8_t  pbr;        /* Program Bank Register */
    bool     php_saved;  /* True if PHP saved M/X flags (for PLP restore) */
    bool     php_m_flag; /* Saved M flag from PHP */
    bool     php_x_flag; /* Saved X flag from PHP */
    bool     php_c_flag; /* Saved carry flag from PHP */
    bool     php_c_known; /* Saved carry-known state from PHP */
} cpu_state_t;

/*===========================================================================
 * CPU State Functions
 *===========================================================================*/

/**
 * @brief Initialize CPU state to power-on defaults
 * @param state CPU state to initialize
 *
 * Default: Emulation mode (E=1, M=1, X=1)
 */
void cpu_state_init(cpu_state_t *state);

/**
 * @brief Initialize CPU state for native mode
 * @param state CPU state to initialize
 * @param m_flag Initial M flag
 * @param x_flag Initial X flag
 *
 * Sets E=0, uses provided M/X flags
 */
void cpu_state_init_native(cpu_state_t *state, bool m_flag, bool x_flag);

/**
 * @brief Update CPU state based on instruction
 * @param state CPU state to update
 * @param opcode The opcode byte
 * @param operand Pointer to operand bytes (for REP/SEP)
 *
 * Handles:
 * - REP: Clears bits in P register
 * - SEP: Sets bits in P register
 * - XCE: Exchanges C and E flags
 * - PLP: Could change M/X (marks as unknown)
 */
void cpu_state_update(cpu_state_t *state, uint8_t opcode, const uint8_t *operand);

/*===========================================================================
 * REP/SEP Bit Definitions
 *===========================================================================*/

#define CPU_FLAG_C  0x01  /* Carry */
#define CPU_FLAG_Z  0x02  /* Zero */
#define CPU_FLAG_I  0x04  /* IRQ disable */
#define CPU_FLAG_D  0x08  /* Decimal mode */
#define CPU_FLAG_X  0x10  /* Index register size (break in emulation) */
#define CPU_FLAG_M  0x20  /* Accumulator size (unused in emulation) */
#define CPU_FLAG_V  0x40  /* Overflow */
#define CPU_FLAG_N  0x80  /* Negative */

/*===========================================================================
 * LONGA/LONGI Directive Support
 *===========================================================================*/

/**
 * @brief Apply LONGA directive
 * @param state CPU state
 * @param on true for LONGA ON (16-bit), false for LONGA OFF (8-bit)
 */
void cpu_state_set_longa(cpu_state_t *state, bool on);

/**
 * @brief Apply LONGI directive
 * @param state CPU state
 * @param on true for LONGI ON (16-bit), false for LONGI OFF (8-bit)
 */
void cpu_state_set_longi(cpu_state_t *state, bool on);

#ifdef __cplusplus
}
#endif

#endif /* LIB65816_CPU_H */
