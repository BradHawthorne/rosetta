/**
 * @file liblink_expressload.h
 * @brief ExpressLoad Format Support
 *
 * ExpressLoad is a fast-loading optimization introduced in System 5.0.
 * It provides a segment index table at the beginning of Tool files for
 * rapid loading and dynamic relocation.
 *
 * ExpressLoad format:
 * - Marker: 0x7E byte at SEGNAME location in header
 * - Index: Table of segment offsets, sizes, and metadata
 * - Body: Segment data with LCONST records
 */

#ifndef LIBLINK_EXPRESSLOAD_H
#define LIBLINK_EXPRESSLOAD_H

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include "liblink_address.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Constants
 *===========================================================================*/

#define LIBLINK_EXPRESSLOAD_MARKER 0x7E

/*===========================================================================
 * Data Structures
 *===========================================================================*/

/**
 * ExpressLoad segment entry
 */
typedef struct {
    uint32_t file_offset;
    uint32_t mem_size;
    uint32_t file_size;
    uint16_t kind;
    uint16_t segment_num;
    uint32_t load_address;
    uint32_t resspc;  /* OMF RESSPC; preserved on ExpressLoad wrap */
    uint32_t align;   /* OMF ALIGN of the load segment (LNK-49) */
    char segname[256];
    uint8_t *data;  /* Segment data (owned by this structure) */
    /* RelocDict: OMF reloc records (cRELOC/cINTERSEG/SUPER/RELOC/INTERSEG)
     * written after LCONST and before END — Apple ExpressLoad Process_Reloc
     * input shape. Owned by this entry; may be NULL/0 when none. */
    uint8_t *reloc_dict;
    uint32_t reloc_dict_len;
} liblink_express_entry_t;

/**
 * ExpressLoad index structure
 */
typedef struct {
    uint32_t segment_count;
    liblink_express_entry_t *entries;
    uint32_t total_size;
    uint32_t index_size;
} liblink_expressload_t;

/**
 * ExpressLoad configuration
 */
typedef struct {
    bool merge_segments;
    bool preserve_names;
    uint32_t base_address;
    uint16_t tool_number;
} liblink_expressload_config_t;

/*===========================================================================
 * Creation and Management
 *===========================================================================*/

/**
 * @brief Create a new ExpressLoad index
 * @return New ExpressLoad structure, or NULL on error
 */
liblink_expressload_t* liblink_expressload_create(void);

/**
 * @brief Free an ExpressLoad index
 * @param el ExpressLoad structure to free
 */
void liblink_expressload_free(liblink_expressload_t *el);

/**
 * @brief Add a segment to the ExpressLoad index
 * @param el ExpressLoad structure
 * @param segname Segment name
 * @param kind Segment KIND flags
 * @param load_addr Load address
 * @param data Segment data (will be copied)
 * @param data_size Size of segment data
 * @return true on success
 */
bool liblink_expressload_add_segment(
    liblink_expressload_t *el,
    const char *segname,
    uint16_t kind,
    uint32_t load_addr,
    const uint8_t *data,
    uint32_t data_size
);

/**
 * @brief Calculate total file size needed
 * @param el ExpressLoad structure
 * @return Total file size in bytes
 */
uint32_t liblink_expressload_calculate_size(const liblink_expressload_t *el);

/*===========================================================================
 * Generation from Link Map
 *===========================================================================*/

/**
 * @brief Generate ExpressLoad from link map
 * @param map Link map containing segments
 * @param symbols Symbol table for exports
 * @param config ExpressLoad configuration
 * @return New ExpressLoad structure, or NULL on error
 */
liblink_expressload_t* liblink_expressload_from_map(
    const liblink_map_t *map,
    const liblink_symbol_table_t *symbols,
    const liblink_expressload_config_t *config
);

/*===========================================================================
 * File Writing
 *===========================================================================*/

/**
 * @brief Write ExpressLoad header segment
 * @param f Output file
 * @param el ExpressLoad structure
 * @return true on success
 */
bool liblink_expressload_write_header(FILE *f, const liblink_expressload_t *el);

/**
 * @brief Write ExpressLoad body segments
 * @param f Output file
 * @param el ExpressLoad structure
 * @return true on success
 */
bool liblink_expressload_write_body(FILE *f, const liblink_expressload_t *el);

/**
 * @brief Write complete ExpressLoad file
 * @param filename Output filename
 * @param el ExpressLoad structure
 * @return true on success
 */
bool liblink_expressload_write_file(const char *filename, const liblink_expressload_t *el);


/**
 * @brief Attach a RelocDict blob to a previously added segment
 * @param el ExpressLoad structure
 * @param segment_index 0-based entry index
 * @param dict Encoded OMF reloc records (copied; may be NULL if len==0)
 * @param dict_len Byte length of dict
 * @return true on success
 */
bool liblink_expressload_set_reloc_dict(
    liblink_expressload_t *el,
    uint32_t segment_index,
    const uint8_t *dict,
    uint32_t dict_len
);

/**
 * @brief Override mem_size (OMF LENGTH) and resspc after add_segment
 * @param mem_size Memory LENGTH (>= file_size). 0 keeps current.
 * @param resspc Reserved space beyond LENGTH
 */
bool liblink_expressload_set_mem_meta(
    liblink_expressload_t *el,
    uint32_t segment_index,
    uint32_t mem_size,
    uint32_t resspc
);

/*===========================================================================
 * Validation
 *===========================================================================*/

/**
 * @brief Validate ExpressLoad structure
 * @param el ExpressLoad structure
 * @return true if valid
 */
bool liblink_expressload_validate(const liblink_expressload_t *el);

/**
 * @brief Print ExpressLoad structure for debugging
 * @param el ExpressLoad structure
 * @param verbose Show detailed segment information
 */
void liblink_expressload_print(const liblink_expressload_t *el, bool verbose);

/*===========================================================================
 * Helpers
 *===========================================================================*/

/**
 * @brief Calculate segment offset in file
 * @param el ExpressLoad structure
 * @param segment_index Index of segment
 * @return File offset
 */
uint32_t liblink_expressload_get_segment_offset(
    const liblink_expressload_t *el,
    uint32_t segment_index
);

/**
 * @brief Find segment by name
 * @param el ExpressLoad structure
 * @param segname Segment name to find
 * @return Entry, or NULL if not found
 */
liblink_express_entry_t* liblink_expressload_find_segment(
    const liblink_expressload_t *el,
    const char *segname
);

#ifdef __cplusplus
}
#endif

#endif /* LIBLINK_EXPRESSLOAD_H */
