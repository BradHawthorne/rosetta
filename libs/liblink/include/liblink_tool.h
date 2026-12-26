/**
 * @file liblink_tool.h
 * @brief Apple IIgs Tool File Writer
 *
 * Writes complete Tool files with ExpressLoad format for Apple IIgs System 6.
 * Tool files are executable system toolbox modules that can be loaded
 * dynamically by GS/OS.
 *
 * A Tool file consists of:
 * - ExpressLoad header segment (with 0x7E marker)
 * - Multiple data segments (CODE, DATA, etc.)
 * - Proper Tool segment KIND flags
 * - Complete OMF v2 structure
 */

#ifndef LIBLINK_TOOL_H
#define LIBLINK_TOOL_H

#include <stdint.h>
#include <stdbool.h>
#include "liblink_expressload.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Data Structures
 *===========================================================================*/

/**
 * Tool file configuration
 */
typedef struct {
    const char *output_file;
    uint16_t tool_number;
    uint32_t base_address;
    bool use_expressload;
    bool merge_segments;
    bool verbose;
} liblink_tool_config_t;

/**
 * Tool writer context
 */
typedef struct {
    liblink_tool_config_t config;
    liblink_expressload_t *el;
    liblink_map_t *map;
    liblink_symbol_table_t *symbols;
    uint32_t total_size;
} liblink_tool_writer_t;

/*===========================================================================
 * Tool Writer Creation and Management
 *===========================================================================*/

/**
 * @brief Create a new Tool writer
 * @param config Tool file configuration
 * @param map Link map with segments
 * @param symbols Symbol table with exports
 * @return New Tool writer, or NULL on error
 */
liblink_tool_writer_t* liblink_tool_writer_create(
    const liblink_tool_config_t *config,
    liblink_map_t *map,
    liblink_symbol_table_t *symbols
);

/**
 * @brief Free a Tool writer
 * @param tw Tool writer to free
 */
void liblink_tool_writer_free(liblink_tool_writer_t *tw);

/*===========================================================================
 * Tool File Writing
 *===========================================================================*/

/**
 * @brief Write complete Tool file
 * @param tw Tool writer
 * @return true on success
 */
bool liblink_tool_writer_write(liblink_tool_writer_t *tw);

/**
 * @brief Write Tool file from link map (convenience function)
 * @param config Tool file configuration
 * @param map Link map with segments
 * @param symbols Symbol table with exports
 * @return true on success
 */
bool liblink_tool_write_from_map(
    const liblink_tool_config_t *config,
    liblink_map_t *map,
    liblink_symbol_table_t *symbols
);

/*===========================================================================
 * Configuration Helpers
 *===========================================================================*/

/**
 * @brief Initialize Tool configuration with defaults
 * @param config Configuration to initialize
 * @param output_file Output filename
 * @param tool_number Tool number
 */
void liblink_tool_config_init(
    liblink_tool_config_t *config,
    const char *output_file,
    uint16_t tool_number
);

/**
 * @brief Initialize Tool configuration from command-line options
 * @param config Configuration to initialize
 * @param output_file Output filename
 * @param tool_number Tool number
 * @param base_address Base load address
 * @param merge_segments Whether to merge segments
 */
void liblink_tool_config_init_from_options(
    liblink_tool_config_t *config,
    const char *output_file,
    uint16_t tool_number,
    uint32_t base_address,
    bool merge_segments
);

/*===========================================================================
 * Validation and Debugging
 *===========================================================================*/

/**
 * @brief Validate Tool configuration
 * @param config Configuration to validate
 * @return true if valid
 */
bool liblink_tool_config_validate(const liblink_tool_config_t *config);

/**
 * @brief Print Tool writer status
 * @param tw Tool writer
 * @param verbose Show detailed information
 */
void liblink_tool_writer_print(const liblink_tool_writer_t *tw, bool verbose);

/**
 * @brief Get Tool file size
 * @param tw Tool writer
 * @return Total file size in bytes
 */
uint32_t liblink_tool_writer_get_size(const liblink_tool_writer_t *tw);

#ifdef __cplusplus
}
#endif

#endif /* LIBLINK_TOOL_H */
