/**
 * @file liblink_relocation.h
 * @brief Relocation Processing
 *
 * Applies relocations to code segments:
 * - Processes cRELOC records
 * - Handles INTERSEG relocations
 * - Patches code bytes with resolved addresses
 * - Supports different relocation sizes (1/2/3/4 bytes)
 * - Validates patched values
 */

#ifndef LIBLINK_RELOCATION_H
#define LIBLINK_RELOCATION_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

/* Forward declarations for types defined in liblink.h */
typedef struct liblink_segment liblink_segment_t;
typedef struct liblink_symbol_table liblink_liblink_symbol_table_t;

/* Forward declarations for types in other modules */
typedef struct liblink_map liblink_map_t;

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Data Structures
 *===========================================================================*/

/**
 * Relocation type
 */
typedef enum {
    LIBLINK_RELOC_ABSOLUTE,   /* Absolute address relocation */
    LIBLINK_RELOC_SEGMENT,    /* Segment-relative relocation */
    LIBLINK_RELOC_INTERSEG,   /* Inter-segment relocation */
} liblink_reloc_type_t;

/**
 * Processed relocation entry
 */
typedef struct {
    uint32_t offset;              /* Offset in segment to patch */
    uint32_t target_value;        /* Value to patch in */
    uint8_t size;                 /* Size in bytes (1, 2, 3, or 4) */
    uint8_t shift;                /* Right shift amount */
    liblink_reloc_type_t type;    /* Relocation type */
    const char *symbol_name;      /* External symbol name (not owned) */

    /* For INTERSEG relocations */
    uint16_t target_segment_num;  /* Target segment number */
    uint32_t target_offset;       /* Offset within target segment */

    /* Source info */
    liblink_segment_t *segment;       /* Segment being patched */
    bool is_applied;              /* Has been applied? */
} liblink_reloc_entry_t;

/**
 * Relocation table for a link session
 */
typedef struct {
    liblink_reloc_entry_t *entries;
    size_t count;
    size_t capacity;

    size_t applied_count;
    size_t failed_count;

    char *error;
} liblink_reloc_table_t;

/*===========================================================================
 * Relocation Table Management
 *===========================================================================*/

/**
 * @brief Create a new relocation table
 * @return New relocation table, or NULL on error
 */
liblink_reloc_table_t* liblink_reloc_table_create(void);

/**
 * @brief Free a relocation table
 * @param table Relocation table to free
 */
void liblink_reloc_table_free(liblink_reloc_table_t *table);

/**
 * @brief Get last error message
 * @param table Relocation table
 * @return Error string, or NULL if no error
 */
const char* liblink_reloc_table_get_error(const liblink_reloc_table_t *table);

/*===========================================================================
 * Relocation Collection
 *===========================================================================*/

/**
 * @brief Collect relocations from OMF segment
 * @param table Relocation table
 * @param segment OMF segment containing relocations
 * @return true on success
 */
bool liblink_reloc_collect_from_segment(
    liblink_reloc_table_t *table,
    liblink_segment_t *segment
);

/**
 * @brief Collect relocations from link map segments
 * @param table Relocation table
 * @param map Link map with segments
 * @return true on success
 */
bool liblink_reloc_collect_from_map(
    liblink_reloc_table_t *table,
    const liblink_map_t *map
);

/*===========================================================================
 * Relocation Resolution & Application
 *===========================================================================*/

/**
 * @brief Resolve all relocations using link map and symbol table
 * @param table Relocation table
 * @param map Link map with segment addresses
 * @param symbols Symbol table for external references
 * @return true on success
 */
bool liblink_reloc_resolve(
    liblink_reloc_table_t *table,
    const liblink_map_t *map,
    const liblink_symbol_table_t *symbols
);

/**
 * @brief Apply all relocations (patch code bytes)
 * @param table Relocation table
 * @return true on success
 */
bool liblink_reloc_apply(liblink_reloc_table_t *table);

/**
 * @brief Apply a single relocation
 * @param reloc Relocation to apply
 * @return true on success
 */
bool liblink_reloc_apply_single(liblink_reloc_entry_t *reloc);

/*===========================================================================
 * Patching Functions
 *===========================================================================*/

/**
 * @brief Patch 1-byte value at offset
 * @param data Segment data
 * @param data_size Size of segment data
 * @param offset Offset to patch
 * @param value Value to write
 * @return true on success
 */
bool liblink_patch_byte(uint8_t *data, size_t data_size, uint32_t offset, uint8_t value);

/**
 * @brief Patch 2-byte value at offset
 * @param data Segment data
 * @param data_size Size of segment data
 * @param offset Offset to patch
 * @param value Value to write
 * @return true on success
 */
bool liblink_patch_word(uint8_t *data, size_t data_size, uint32_t offset, uint16_t value);

/**
 * @brief Patch 3-byte value at offset
 * @param data Segment data
 * @param data_size Size of segment data
 * @param offset Offset to patch
 * @param value Value to write (24-bit)
 * @return true on success
 */
bool liblink_patch_long(uint8_t *data, size_t data_size, uint32_t offset, uint32_t value);

/**
 * @brief Patch 4-byte value at offset
 * @param data Segment data
 * @param data_size Size of segment data
 * @param offset Offset to patch
 * @param value Value to write
 * @return true on success
 */
bool liblink_patch_dword(uint8_t *data, size_t data_size, uint32_t offset, uint32_t value);

/*===========================================================================
 * Validation
 *===========================================================================*/

/**
 * @brief Validate all relocations have been resolved
 * @param table Relocation table
 * @return true if all resolved
 */
bool liblink_reloc_all_resolved(const liblink_reloc_table_t *table);

/**
 * @brief Validate all relocations have been applied
 * @param table Relocation table
 * @return true if all applied
 */
bool liblink_reloc_all_applied(const liblink_reloc_table_t *table);

/**
 * @brief Check if relocation target is in valid range
 * @param reloc Relocation entry
 * @return true if value fits in size
 */
bool liblink_reloc_validate_value(const liblink_reloc_entry_t *reloc);

/*===========================================================================
 * Debugging
 *===========================================================================*/

/**
 * @brief Print relocation table summary
 * @param table Relocation table
 * @param out Output file
 */
void liblink_reloc_print(const liblink_reloc_table_t *table, FILE *out);

/**
 * @brief Print detailed relocation information
 * @param table Relocation table
 * @param out Output file
 */
void liblink_reloc_print_detailed(const liblink_reloc_table_t *table, FILE *out);

/**
 * @brief Print relocation statistics
 * @param table Relocation table
 * @param out Output file
 */
void liblink_reloc_print_stats(const liblink_reloc_table_t *table, FILE *out);

/**
 * @brief Get relocation type name
 * @param type Relocation type
 * @return String representation
 */
const char* liblink_reloc_type_name(liblink_reloc_type_t type);

#ifdef __cplusplus
}
#endif

#endif /* LIBLINK_RELOCATION_H */
