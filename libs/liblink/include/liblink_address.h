/**
 * @file liblink_address.h
 * @brief Bank-Aware Address Assignment
 *
 * Assigns final addresses to all segments and resolves symbol addresses:
 * - Collects segments from all input files
 * - Sorts segments by type and attributes
 * - Applies alignment requirements
 * - Handles bank boundaries (64KB limits)
 * - Assigns sequential base addresses
 * - Generates link map for debugging
 */

#ifndef LIBLINK_ADDRESS_H
#define LIBLINK_ADDRESS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

/* Forward declarations for types defined in liblink.h */
typedef struct liblink_segment liblink_segment_t;
typedef struct liblink_symbol_table liblink_liblink_symbol_table_t;

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Constants
 *===========================================================================*/

#define LIBLINK_BANK_SIZE 0x10000  /* 64KB bank size */

/* Additional segment kinds not in main header */
#define LIBLINK_KIND_ABSBANK    0x0020

/*===========================================================================
 * Data Structures
 *===========================================================================*/

/**
 * Segment placement in memory
 */
typedef struct {
    liblink_segment_t *segment;
    uint32_t base_address;
    uint32_t end_address;
    uint32_t size;
    uint16_t bank;
    bool is_absolute;
    uint16_t input_file_num;
    uint16_t input_seg_num;
    uint16_t output_seg_num;
    const char *source_file;  /* Source filename for debugging */
} liblink_placement_t;

/**
 * Link map - complete memory layout
 */
struct liblink_map {
    liblink_placement_t *placements;
    size_t count;
    size_t capacity;

    uint32_t total_size;
    uint32_t lowest_address;
    uint32_t highest_address;
    uint16_t banks_used;

    char *error;
};
typedef struct liblink_map liblink_map_t;

/**
 * Linker configuration
 */
typedef struct {
    uint32_t base_address;
    uint32_t alignment;
    bool respect_org;
    bool pack_segments;
    bool check_bank_boundaries;
} liblink_config_t;

/*===========================================================================
 * Link Map Management
 *===========================================================================*/

/**
 * @brief Create a new link map
 * @return New link map, or NULL on error
 */
liblink_map_t* liblink_map_create(void);

/**
 * @brief Free a link map
 * @param map Link map to free
 */
void liblink_map_free(liblink_map_t *map);

/**
 * @brief Get last error message
 * @param map Link map
 * @return Error string, or NULL if no error
 */
const char* liblink_map_get_error(const liblink_map_t *map);

/**
 * @brief Get default linker configuration
 * @return Default configuration
 */
liblink_config_t liblink_config_default(void);

/*===========================================================================
 * Segment Collection
 *===========================================================================*/

/**
 * @brief Add a segment to the link map
 * @param map Link map
 * @param segment Segment to add
 * @param source_file Source filename (for debugging)
 * @return true on success
 */
bool liblink_map_add_segment(
    liblink_map_t *map,
    liblink_segment_t *segment,
    const char *source_file
);

/**
 * @brief Sort segments by type and attributes
 * @param map Link map
 */
void liblink_map_sort_segments(liblink_map_t *map);

/*===========================================================================
 * Address Assignment
 *===========================================================================*/

/**
 * @brief Assign addresses to all segments
 * @param map Link map
 * @param config Linker configuration
 * @return true on success
 */
bool liblink_map_assign_addresses(liblink_map_t *map, const liblink_config_t *config);

/**
 * @brief Update symbol table with resolved addresses
 * @param map Link map
 * @param symbols Symbol table
 * @return true on success
 */
bool liblink_map_resolve_symbols(liblink_map_t *map, liblink_symbol_table_t *symbols);

/**
 * @brief Find placement for a segment
 * @param map Link map
 * @param segment Segment to find
 * @return Placement, or NULL if not found
 */
liblink_placement_t* liblink_map_find_placement(
    liblink_map_t *map,
    const liblink_segment_t *segment
);

/**
 * @brief Find placement by segment number
 * @param map Link map
 * @param segnum Segment number
 * @return Placement, or NULL if not found
 */
liblink_placement_t* liblink_map_find_by_segnum(
    liblink_map_t *map,
    uint16_t segnum
);

/*===========================================================================
 * Alignment & Bank Handling
 *===========================================================================*/

/**
 * @brief Align address to boundary
 * @param address Current address
 * @param alignment Alignment requirement (power of 2)
 * @return Aligned address
 */
uint32_t liblink_align_address(uint32_t address, uint32_t alignment);

/**
 * @brief Check if segment fits in current bank
 * @param address Current address
 * @param size Segment size
 * @return true if fits
 */
bool liblink_fits_in_bank(uint32_t address, uint32_t size);

/**
 * @brief Get bank number for address
 * @param address Memory address
 * @return Bank number (0-255)
 */
uint16_t liblink_get_bank(uint32_t address);

/**
 * @brief Move to next bank boundary
 * @param address Current address
 * @return Address of next bank
 */
uint32_t liblink_next_bank(uint32_t address);

/*===========================================================================
 * Validation
 *===========================================================================*/

/**
 * @brief Validate link map for correctness
 * @param map Link map
 * @return true if valid
 */
bool liblink_map_validate(const liblink_map_t *map);

/**
 * @brief Check for segment overlaps
 * @param map Link map
 * @return true if overlaps detected
 */
bool liblink_map_has_overlaps(const liblink_map_t *map);

/**
 * @brief Check for bank boundary violations
 * @param map Link map
 * @return true if violations detected
 */
bool liblink_map_has_bank_violations(const liblink_map_t *map);

/*===========================================================================
 * Output
 *===========================================================================*/

/**
 * @brief Print link map report
 * @param map Link map
 * @param out Output file
 */
void liblink_map_print(const liblink_map_t *map, FILE *out);

/**
 * @brief Print detailed link map with symbols
 * @param map Link map
 * @param symbols Symbol table
 * @param out Output file
 */
void liblink_map_print_detailed(
    const liblink_map_t *map,
    const liblink_symbol_table_t *symbols,
    FILE *out
);

/**
 * @brief Print memory usage statistics
 * @param map Link map
 * @param out Output file
 */
void liblink_map_print_stats(const liblink_map_t *map, FILE *out);

/**
 * @brief Export link map as JSON
 * @param map Link map
 * @param symbols Symbol table (optional)
 * @param filename Output filename
 * @return true on success
 */
bool liblink_map_export_json(
    const liblink_map_t *map,
    const liblink_symbol_table_t *symbols,
    const char *filename
);

/*===========================================================================
 * Utilities
 *===========================================================================*/

/**
 * @brief Get segment kind name
 * @param kind Segment kind value
 * @return String representation
 */
const char* liblink_kind_name(uint16_t kind);

/**
 * @brief Get segment type description
 * @param kind Segment kind value
 * @return Human-readable description
 */
const char* liblink_kind_description(uint16_t kind);

#ifdef __cplusplus
}
#endif

#endif /* LIBLINK_ADDRESS_H */
