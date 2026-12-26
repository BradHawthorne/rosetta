/**
 * @file debug_info.h
 * @brief Debug Symbol File Generation
 *
 * Handles writing symbol and debugging information in various formats.
 * Part of asmiigs (Rosetta Assembler).
 */

#ifndef ASMIIGS_DEBUG_INFO_H
#define ASMIIGS_DEBUG_INFO_H

#include "codegen.h"
#include <stdbool.h>

#define ROSETTA_DEBUG_LINE_FLAG_STMT 0x0001u

/* Debug formats */
typedef enum {
    DEBUG_FORMAT_ROSETTA = 0,   /* Native JSON format (rich metadata) */
    DEBUG_FORMAT_GSBUG   = 1,   /* Apple IIgs GSBug format */
    DEBUG_FORMAT_MAME    = 2,   /* MAME/VICE label file format */
    DEBUG_FORMAT_VICE    = 3,   /* VICE label file (alias for MAME) */
} debug_format_t;

/*===========================================================================
 * Public API
 *===========================================================================*/

/**
 * @brief Write debug information to file
 * @param filename Output filename
 * @param gen Code generator context (contains symbols and state)
 * @param format Output format
 * @return 0 on success, -1 on error
 */
int debug_write_file(const char *filename, codegen_t *gen, debug_format_t format);

/**
 * @brief Reset collected Rosetta source debug state
 * @param gen Code generator context
 */
void debug_info_reset(codegen_t *gen);

/**
 * @brief Free collected Rosetta source debug state
 * @param gen Code generator context
 */
void debug_info_free(codegen_t *gen);

/**
 * @brief Record a line-address mapping for emitted bytes
 * @param gen Code generator context
 * @param file Source file path
 * @param line Source line number
 * @param column Source column (1-based)
 * @param flags Line flags
 * @return 0 on success, -1 on error
 */
int debug_info_record_line(codegen_t *gen, const char *file, uint32_t line,
                           uint16_t column, uint16_t flags);

/**
 * @brief Write Rosetta text debug sidecar for linker/emulator consumption
 * @param filename Output filename
 * @param gen Code generator context
 * @param input_file Primary input file for metadata
 * @return 0 on success, -1 on error
 */
int debug_write_rosetta_sidecar(const char *filename, const codegen_t *gen,
                                const char *input_file);

/**
 * @brief Parse debug format string
 * @param str Format name (e.g. "json", "gsbug", "mame")
 * @return Format enum, or DEBUG_FORMAT_ROSETTA if unknown
 */
debug_format_t debug_parse_format(const char *str);

#endif /* ASMIIGS_DEBUG_INFO_H */
