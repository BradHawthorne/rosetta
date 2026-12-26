/**
 * @file lib65816_opcodes.h
 * @brief 65816 Opcode Tables and Instruction Handling
 *
 * This is the SINGLE SOURCE OF TRUTH for 65816 instruction definitions.
 * Used by both assembler (encoding) and disassembler (decoding) to ensure
 * symmetric round-trip accuracy.
 *
 * Supports:
 * - All 256 opcodes
 * - All 27 addressing modes
 * - M/X flag-dependent immediate sizes
 * - Control flow analysis flags
 */

#ifndef LIB65816_OPCODES_H
#define LIB65816_OPCODES_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Instruction Mnemonics (92 unique)
 *===========================================================================*/

typedef enum {
    /* Arithmetic */
    I_ADC, I_SBC,

    /* Logical */
    I_AND, I_ORA, I_EOR,

    /* Shift/Rotate */
    I_ASL, I_LSR, I_ROL, I_ROR,

    /* Compare */
    I_CMP, I_CPX, I_CPY, I_BIT,

    /* Increment/Decrement */
    I_INC, I_INX, I_INY,
    I_DEC, I_DEX, I_DEY,

    /* Load/Store */
    I_LDA, I_LDX, I_LDY,
    I_STA, I_STX, I_STY, I_STZ,

    /* Transfer */
    I_TAX, I_TAY, I_TXA, I_TYA,
    I_TSX, I_TXS, I_TXY, I_TYX,
    I_TCD, I_TDC, I_TCS, I_TSC,

    /* Stack */
    I_PHA, I_PHX, I_PHY,
    I_PLA, I_PLX, I_PLY,
    I_PHB, I_PHD, I_PHK, I_PHP,
    I_PLB, I_PLD, I_PLP,
    I_PEA, I_PEI, I_PER,

    /* Branch */
    I_BCC, I_BCS, I_BEQ, I_BMI,
    I_BNE, I_BPL, I_BRA, I_BRL,
    I_BVC, I_BVS,

    /* Jump/Call */
    I_JMP, I_JML, I_JSR, I_JSL,

    /* Return */
    I_RTS, I_RTL, I_RTI,

    /* Flag Operations */
    I_CLC, I_CLD, I_CLI, I_CLV,
    I_SEC, I_SED, I_SEI,
    I_REP, I_SEP, I_XCE,

    /* Bit Operations */
    I_TSB, I_TRB,

    /* Block Move */
    I_MVN, I_MVP,

    /* Miscellaneous */
    I_NOP, I_WDM,
    I_BRK, I_COP,
    I_STP, I_WAI,
    I_XBA,

    /* Long Branch Pseudo-Instructions (MPW IIgs) */
    /* These expand to inverted-branch + BRL when target is out of range */
    I_JEQ, I_JNE, I_JCC, I_JCS,
    I_JMI, I_JPL, I_JVC, I_JVS,

    /* Smart Branch Pseudo-Instruction (Rosetta v2.1.0) */
    /* BRAS: Auto-selects BRL (±32KB) or JMP (within bank) */
    I_BRAS,

    /* ext32 Extension Instructions (WDM-prefixed) */
    /* Math */
    I_MUL, I_MULS, I_DIV, I_DIVS, I_MOD, I_MODS,
    /* Barrel Shifter */
    I_SHL, I_SHR, I_ASR, I_ROTL, I_ROTR,
    /* Arithmetic */
    I_ADD, I_SUB,
    /* Bit Operations */
    I_FFB,
    /* Register Save/Restore */
    I_SAVR, I_RESR, I_CFRC,
    /* ISA Mode */
    I_ENM, I_EXM,
    /* GPR Transfers (operand = register number 0-7) */
    I_TAR, I_TRA, I_TXR, I_TRX, I_TYR, I_TRY,
    /* HAL Traps (operand = trap number 0-15) */
    I_HAL,

    /* M68K-style branch aliases (expanded to 65816 branch pairs) */
    I_BLE, I_BGT, I_BHI, I_BLO, I_BHS, I_BLS, I_BGE, I_BLT,

    I_COUNT,        /* Number of mnemonics */
    I_INVALID = -1  /* Invalid/unknown instruction */
} mnemonic_t;

/*===========================================================================
 * Addressing Modes (27 modes)
 *===========================================================================*/

typedef enum {
    AM_IMPLIED,                 /* Implied (no operand) - NOP, RTS */
    AM_ACCUMULATOR,             /* Accumulator - ASL A */
    AM_IMMEDIATE,               /* Immediate 8-bit - LDA #$12 */
    AM_IMMEDIATE_M,             /* Immediate (M flag) - LDA #$1234 */
    AM_IMMEDIATE_X,             /* Immediate (X flag) - LDX #$1234 */
    AM_ABSOLUTE,                /* Absolute - LDA $1234 */
    AM_ABSOLUTE_LONG,           /* Absolute long - LDA $123456 */
    AM_ABSOLUTE_X,              /* Absolute,X - LDA $1234,X */
    AM_ABSOLUTE_X_LONG,         /* Absolute long,X - LDA $123456,X */
    AM_ABSOLUTE_Y_LONG,         /* Absolute long,Y - LDA $123456,Y (ext32) */
    AM_ABSOLUTE_Y,              /* Absolute,Y - LDA $1234,Y */
    AM_DIRECT_PAGE,             /* Direct page - LDA $12 */
    AM_DP_X,                    /* Direct page,X - LDA $12,X */
    AM_DP_Y,                    /* Direct page,Y - LDX $12,Y */
    AM_DP_INDIRECT,             /* DP indirect - LDA ($12) */
    AM_DP_INDIRECT_LONG,        /* DP indirect long - LDA [$12] */
    AM_DP_INDIRECT_X,           /* DP indexed indirect - LDA ($12,X) */
    AM_DP_INDIRECT_Y,           /* DP indirect indexed - LDA ($12),Y */
    AM_DP_INDIRECT_LONG_Y,      /* DP indirect long,Y - LDA [$12],Y */
    AM_STACK_RELATIVE,          /* Stack relative - LDA $12,S */
    AM_SR_INDIRECT_Y,           /* Stack relative indirect,Y - LDA ($12,S),Y */
    AM_RELATIVE,                /* Relative 8-bit - BEQ label */
    AM_RELATIVE_LONG,           /* Relative 16-bit - BRL label */
    AM_BLOCK_MOVE,              /* Block move - MVN $12,$34 */
    AM_ABSOLUTE_INDIRECT,       /* Absolute indirect - JMP ($1234) */
    AM_ABSOLUTE_INDIRECT_LONG,  /* Absolute indirect long - JML [$1234] */
    AM_ABSOLUTE_X_INDIRECT,     /* Absolute indexed indirect - JMP ($1234,X) */
    AM_COUNT,
    AM_INVALID = -1
} addr_mode_t;

/*===========================================================================
 * Instruction Flags (for control flow analysis)
 *===========================================================================*/

typedef enum {
    F_NONE      = 0x00,
    F_BRANCH    = 0x01,  /* Conditional branch */
    F_JUMP      = 0x02,  /* Unconditional jump */
    F_CALL      = 0x04,  /* Subroutine call */
    F_RETURN    = 0x08,  /* Return from subroutine */
    F_STOP      = 0x10,  /* Stops execution (BRK, STP, WAI) */
    F_MODE      = 0x20,  /* Changes processor mode (REP, SEP, XCE) */
    F_INDIRECT  = 0x40,  /* Indirect addressing (computed target) */
    F_GS832_EXT = 0x80,  /* ext32 WDM extension (emit $42 prefix) */
} instr_flags_t;

/*===========================================================================
 * CPU Target Types
 *===========================================================================*/

/**
 * CPU target types for instruction validation
 */
typedef enum {
    CPU_6502      = 0x01,  /* Original 6502 (Apple II, II+) */
    CPU_65C02     = 0x02,  /* 65C02 (Apple IIc, IIe Enhanced) */
    CPU_65816     = 0x04,  /* 65816 (Apple IIgs) */
    CPU_EXT32   = 0x08,  /* ext32 (32-bit extension) */

    /* Convenience masks */
    CPU_ALL       = 0x0F,  /* All CPUs */
    CPU_CMOS      = 0x0E,  /* 65C02 and later */
    CPU_16BIT     = 0x0C,  /* 65816 and later */
} cpu_target_t;

/*===========================================================================
 * Opcode Information Structure
 *===========================================================================*/

typedef struct {
    uint8_t       opcode;      /* Raw opcode byte (0x00-0xFF) */
    mnemonic_t    mnemonic;    /* Instruction mnemonic */
    addr_mode_t   addr_mode;   /* Addressing mode */
    uint8_t       base_size;   /* Base instruction size in bytes */
    uint8_t       cycles;      /* Base cycle count */
    instr_flags_t flags;       /* Control flow flags */
    uint8_t       cpu_mask;    /* CPU compatibility mask (cpu_target_t) */
    const char   *name;        /* Mnemonic string (e.g., "LDA") */
} opcode_info_t;

/*===========================================================================
 * Opcode Lookup Functions
 *===========================================================================*/

/**
 * @brief Get opcode information by opcode byte
 * @param opcode The opcode byte (0x00-0xFF)
 * @return Pointer to opcode info, never NULL (returns BRK info for invalid)
 */
const opcode_info_t* lib65816_get_opcode(uint8_t opcode);

/**
 * @brief Get opcode information by mnemonic and addressing mode
 * @param mnemonic The instruction mnemonic
 * @param mode The addressing mode
 * @return Pointer to opcode info, or NULL if combination is invalid
 */
const opcode_info_t* lib65816_find_opcode(mnemonic_t mnemonic, addr_mode_t mode);

/**
 * @brief Get all opcodes for a given mnemonic
 * @param mnemonic The instruction mnemonic
 * @param out_opcodes Array to fill with matching opcodes (caller provides)
 * @param max_count Maximum number of results to return
 * @return Number of opcodes found
 */
int lib65816_get_opcodes_for_mnemonic(mnemonic_t mnemonic,
                                       const opcode_info_t **out_opcodes,
                                       int max_count);

/*===========================================================================
 * Mnemonic String Functions
 *===========================================================================*/

/**
 * @brief Parse a mnemonic string to enum
 * @param str Mnemonic string (e.g., "LDA", "lda")
 * @return Mnemonic enum, or I_INVALID if not recognized
 */
mnemonic_t lib65816_parse_mnemonic(const char *str);

/**
 * @brief Get mnemonic string from enum
 * @param mnemonic The mnemonic enum
 * @return Mnemonic string (e.g., "LDA"), or "???" if invalid
 */
const char* lib65816_mnemonic_str(mnemonic_t mnemonic);

/*===========================================================================
 * Addressing Mode Functions
 *===========================================================================*/

/**
 * @brief Get addressing mode name
 * @param mode The addressing mode
 * @return Human-readable name (e.g., "Absolute,X")
 */
const char* lib65816_addr_mode_str(addr_mode_t mode);

/**
 * @brief Get operand size for addressing mode
 * @param mode The addressing mode
 * @param m_flag Current M flag state (true = 8-bit A)
 * @param x_flag Current X flag state (true = 8-bit X/Y)
 * @param e32_flag ext32 32-bit mode (true = 32-bit registers)
 * @return Operand size in bytes (0-4)
 */
int lib65816_get_operand_size(addr_mode_t mode, bool m_flag, bool x_flag, bool e32_flag);

/**
 * @brief Get total instruction size
 * @param opcode The opcode byte
 * @param m_flag Current M flag state
 * @param x_flag Current X flag state
 * @param e32_flag ext32 32-bit mode (true = 32-bit registers)
 * @return Total instruction size in bytes (1-5)
 */
int lib65816_get_instruction_size(uint8_t opcode, bool m_flag, bool x_flag, bool e32_flag);

/*===========================================================================
 * Instruction Encoding (for assembler)
 *===========================================================================*/

/**
 * @brief Encode an instruction to bytes
 * @param mnemonic Instruction mnemonic
 * @param mode Addressing mode
 * @param operand Operand value (if applicable)
 * @param m_flag Current M flag state
 * @param x_flag Current X flag state
 * @param e32_flag ext32 32-bit mode (true = 32-bit registers)
 * @param out_bytes Output buffer (at least 5 bytes for 32-bit mode)
 * @param out_size Receives the instruction size
 * @return 0 on success, -1 on error
 */
int lib65816_encode(mnemonic_t mnemonic, addr_mode_t mode, uint32_t operand,
                    bool m_flag, bool x_flag, bool e32_flag,
                    uint8_t *out_bytes, int *out_size);

/*===========================================================================
 * Instruction Decoding (for disassembler)
 *===========================================================================*/

/**
 * @brief Decode instruction from bytes
 * @param bytes Pointer to instruction bytes
 * @param max_len Maximum bytes available
 * @param m_flag Current M flag state
 * @param x_flag Current X flag state
 * @param e32_flag ext32 32-bit mode (true = 32-bit registers)
 * @param out_mnemonic Receives the mnemonic
 * @param out_mode Receives the addressing mode
 * @param out_operand Receives the operand value
 * @return Instruction size in bytes, or -1 on error
 */
int lib65816_decode(const uint8_t *bytes, size_t max_len,
                    bool m_flag, bool x_flag, bool e32_flag,
                    cpu_target_t cpu_target,
                    mnemonic_t *out_mnemonic, addr_mode_t *out_mode,
                    uint32_t *out_operand);

/*===========================================================================
 * CPU Target Validation Functions
 *===========================================================================*/

/**
 * @brief Validate if an opcode is valid for a target CPU
 * @param opcode The opcode byte (0x00-0xFF)
 * @param target Target CPU (CPU_6502, CPU_65C02, CPU_65816, or CPU_EXT32)
 * @return true if opcode is valid for the target CPU
 */
bool lib65816_validate_opcode_for_cpu(uint8_t opcode, cpu_target_t target);

/**
 * @brief Get CPU target name string
 * @param target The CPU target
 * @return Human-readable name (e.g., "6502", "65C02", "65816", "EXT32")
 */
const char* lib65816_cpu_name(cpu_target_t target);

/**
 * @brief Parse a CPU target string
 * @param str CPU name string (e.g., "6502", "65C02", "65816", "EXT32")
 * @return CPU target enum, or 0 if not recognized
 */
cpu_target_t lib65816_parse_cpu(const char *str);

#ifdef __cplusplus
}
#endif

#endif /* LIB65816_OPCODES_H */
