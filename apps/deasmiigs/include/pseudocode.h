/**
 * @file pseudocode.h
 * @brief C-like Pseudocode Generation for 65816 Instructions
 *
 * Generates readable C-like comments showing what instructions do.
 * Used with --pseudocode flag to enhance code readability.
 *
 * Part of Sprint 6.2 - Pseudocode Output
 */

#ifndef PSEUDOCODE_H
#define PSEUDOCODE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "lib65816_opcodes.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Pseudocode Configuration
 *===========================================================================*/

typedef struct {
    bool show_flags;        /* Show flag effects (e.g., "// sets Z,N") */
    bool show_indirect;     /* Show dereferencing with * notation */
    bool verbose_branches;  /* Show full branch conditions */
    bool use_labels;        /* Prefer label names over addresses */
} pseudocode_config_t;

/* Default configuration */
#define PSEUDOCODE_CONFIG_DEFAULT { \
    .show_flags = false,            \
    .show_indirect = true,          \
    .verbose_branches = true,       \
    .use_labels = true              \
}

/*===========================================================================
 * Pseudocode Generation API
 *===========================================================================*/

/**
 * Generate pseudocode comment for an instruction
 * @param mnemonic Instruction mnemonic enum
 * @param addr_mode Addressing mode enum
 * @param opcode Raw opcode byte
 * @param operand Operand value
 * @param label_name Optional label name for operand (NULL if none)
 * @param buffer Output buffer for pseudocode string
 * @param buf_size Size of output buffer
 * @return true if pseudocode was generated
 */
bool pseudocode_generate(mnemonic_t mnemonic, addr_mode_t addr_mode,
                         uint8_t opcode, uint32_t operand,
                         const char *label_name,
                         char *buffer, size_t buf_size);

/**
 * Generate pseudocode with custom configuration
 * @param mnemonic Instruction mnemonic enum
 * @param addr_mode Addressing mode enum
 * @param opcode Raw opcode byte
 * @param operand Operand value
 * @param label_name Optional label name for operand (NULL if none)
 * @param config Pseudocode generation configuration
 * @param buffer Output buffer for pseudocode string
 * @param buf_size Size of output buffer
 * @return true if pseudocode was generated
 */
bool pseudocode_generate_ex(mnemonic_t mnemonic, addr_mode_t addr_mode,
                            uint8_t opcode, uint32_t operand,
                            const char *label_name,
                            const pseudocode_config_t *config,
                            char *buffer, size_t buf_size);

/**
 * Format operand as a C-like expression
 * @param addr_mode Addressing mode
 * @param operand Raw operand value
 * @param label_name Optional label name (NULL to use hex)
 * @param buffer Output buffer
 * @param buf_size Buffer size
 * @return Length of formatted string
 */
int pseudocode_format_operand(addr_mode_t addr_mode, uint32_t operand,
                              const char *label_name,
                              char *buffer, size_t buf_size);

#ifdef __cplusplus
}
#endif

#endif /* PSEUDOCODE_H */
