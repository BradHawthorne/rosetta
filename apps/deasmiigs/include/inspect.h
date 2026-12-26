/**
 * @file inspect.h
 * @brief OMF file inspection and analysis
 *
 * Provides detailed inspection of OMF file structure including
 * segment headers, relocations, expressions, and raw data.
 *
 * Part of Sprint 7.2 - Archive Tools
 */

#ifndef INSPECT_H
#define INSPECT_H

#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include "lib65816_omf.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Inspection Options
 *===========================================================================*/

typedef struct {
    bool show_segments;      /* Show detailed segment information */
    bool show_relocations;   /* Show relocation records */
    bool show_symbols;       /* Show symbol table */
    bool show_hex;           /* Show hex dump of segment data */
    bool json_output;        /* Output as JSON */
    int  hex_limit;          /* Max bytes per segment for hex dump (0=all) */
    bool verbose;            /* Verbose output */
} inspect_options_t;

/* Default options */
#define INSPECT_OPTIONS_DEFAULT { \
    .show_segments = false, \
    .show_relocations = false, \
    .show_symbols = false, \
    .show_hex = false, \
    .json_output = false, \
    .hex_limit = 256, \
    .verbose = false \
}

/*===========================================================================
 * Inspection Result
 *===========================================================================*/

typedef struct {
    bool valid;              /* Is file valid OMF? */
    uint32_t file_size;      /* File size in bytes */
    uint32_t segment_count;  /* Number of segments */
    uint32_t total_code;     /* Total code/data bytes */
    uint32_t total_relocs;   /* Total relocation count */
    uint32_t total_intersegs;/* Total intersegment refs */
    uint32_t total_symbols;  /* Total symbol count */
    uint8_t omf_version;     /* OMF version (1 or 2) */
    char toolchain[32];      /* Detected toolchain */
    char error[256];         /* Error message if invalid */
} inspect_result_t;

/*===========================================================================
 * API Functions
 *===========================================================================*/

/**
 * Inspect an OMF file and print results
 * @param file_path Path to OMF file
 * @param options Inspection options
 * @param fp Output stream
 * @return true on success
 */
bool inspect_omf_file(const char *file_path,
                      const inspect_options_t *options,
                      FILE *fp);

/**
 * Inspect an already-loaded OMF file
 * @param omf Loaded OMF file
 * @param options Inspection options
 * @param fp Output stream
 */
void inspect_omf(const omf_file_t *omf,
                 const inspect_options_t *options,
                 FILE *fp);

/**
 * Get inspection summary without printing
 * @param omf Loaded OMF file
 * @param result Output result structure
 */
void inspect_get_summary(const omf_file_t *omf,
                         inspect_result_t *result);

/**
 * Print OMF summary
 * @param file_path Original file path (for display)
 * @param omf Loaded OMF file
 * @param fp Output stream
 */
void inspect_print_summary(const char *file_path,
                           const omf_file_t *omf,
                           FILE *fp);

/**
 * Print detailed segment information
 * @param omf Loaded OMF file
 * @param fp Output stream
 */
void inspect_print_segments(const omf_file_t *omf, FILE *fp);

/**
 * Print relocation records
 * @param omf Loaded OMF file
 * @param fp Output stream
 */
void inspect_print_relocations(const omf_file_t *omf, FILE *fp);

/**
 * Print symbol table
 * @param omf Loaded OMF file
 * @param fp Output stream
 */
void inspect_print_symbols(const omf_file_t *omf, FILE *fp);

/**
 * Print hex dump of segment data
 * @param omf Loaded OMF file
 * @param max_bytes Maximum bytes per segment (0=all)
 * @param fp Output stream
 */
void inspect_print_hex(const omf_file_t *omf, int max_bytes, FILE *fp);

/**
 * Print inspection as JSON
 * @param file_path Original file path
 * @param omf Loaded OMF file
 * @param options Inspection options
 * @param fp Output stream
 */
void inspect_print_json(const char *file_path,
                        const omf_file_t *omf,
                        const inspect_options_t *options,
                        FILE *fp);

/**
 * Get segment kind name
 * @param kind Segment kind value
 * @return String name
 */
const char *inspect_kind_name(uint16_t kind);

/**
 * Detect toolchain from OMF file content
 * @param omf Loaded OMF file
 * @return Toolchain name string
 */
const char *inspect_detect_toolchain(const omf_file_t *omf);

#ifdef __cplusplus
}
#endif

#endif /* INSPECT_H */
