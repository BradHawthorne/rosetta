/**
 * @file lib65816.h
 * @brief Main public API for lib65816 - Shared 65816 CPU Library
 *
 * lib65816 provides core 65816 functionality shared by all Project Rosetta tools:
 * - Opcode tables and instruction encoding/decoding
 * - OMF v2.1 file reading and writing
 * - Symbol table management
 * - Common utility functions
 * - CPU state tracking (M/X flags)
 *
 * ARCHITECTURE:
 *   This library is the SINGLE SOURCE OF TRUTH for 65816 CPU operations.
 *   All tools (asmiigs, linkiigs, deasmiigs) link against this library
 *   to ensure symmetric encode/decode for round-trip accuracy.
 *
 * @version 2.0.0
 * @date December 2025
 */

#ifndef LIB65816_H
#define LIB65816_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Version Information
 *===========================================================================*/

#define LIB65816_VERSION_MAJOR 2
#define LIB65816_VERSION_MINOR 0
#define LIB65816_VERSION_PATCH 0

const char* lib65816_version(void);

/*===========================================================================
 * Include Component Headers
 *===========================================================================*/

#include "lib65816_opcodes.h"   /* Opcode tables and instruction handling */
#include "lib65816_omf.h"       /* OMF v2.1 format handling */
#include "lib65816_symbols.h"   /* Symbol table management */
#include "lib65816_util.h"      /* Common utility functions */
#include "lib65816_cpu.h"       /* CPU state tracking */

/*===========================================================================
 * Library Initialization/Cleanup
 *===========================================================================*/

/**
 * @brief Initialize the library
 * @return 0 on success, non-zero on error
 *
 * Call once before using any library functions.
 * Initializes opcode tables, LUMA database (if available), etc.
 */
int lib65816_init(void);

/**
 * @brief Clean up library resources
 *
 * Call once when done using the library.
 */
void lib65816_cleanup(void);

/*===========================================================================
 * Error Handling
 *===========================================================================*/

/**
 * @brief Get the last error message
 * @return Pointer to error string, or NULL if no error
 */
const char* lib65816_get_error(void);

/**
 * @brief Clear the last error
 */
void lib65816_clear_error(void);

#ifdef __cplusplus
}
#endif

#endif /* LIB65816_H */
