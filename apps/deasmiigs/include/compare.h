/**
 * @file compare.h
 * @brief OMF and assembly file comparison tools
 *
 * Provides detailed byte-by-byte comparison of OMF files with segment-aware
 * diff analysis, and intelligent assembly file comparison.
 *
 * Part of Sprint 7.3 - Comparison Tools
 */

#ifndef COMPARE_H
#define COMPARE_H

#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include "lib65816_omf.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * OMF Comparison Types
 *===========================================================================*/

/**
 * Single byte difference in segment data
 */
typedef struct {
    uint32_t offset;        /* Offset within segment data */
    uint8_t  byte1;         /* Byte in file 1 */
    uint8_t  byte2;         /* Byte in file 2 */
} cmp_byte_diff_t;

/**
 * Header field difference
 */
typedef struct {
    const char *field_name; /* Name of differing field */
    uint32_t    value1;     /* Value in file 1 */
    uint32_t    value2;     /* Value in file 2 */
} cmp_header_diff_t;

/**
 * Segment comparison result
 */
typedef struct {
    int       seg_index;           /* Segment index */
    char      seg_name[32];        /* Segment name */
    bool      identical;           /* Are segments identical? */
    bool      only_in_file1;       /* Segment only exists in file 1 */
    bool      only_in_file2;       /* Segment only exists in file 2 */

    /* Header differences */
    cmp_header_diff_t *header_diffs;
    size_t             header_diff_count;

    /* Data differences */
    cmp_byte_diff_t   *byte_diffs;
    size_t             byte_diff_count;
    size_t             byte_diff_total;  /* Total diffs (may be truncated) */

    /* Size info */
    uint32_t data_size1;
    uint32_t data_size2;
} cmp_segment_result_t;

/**
 * Overall OMF comparison result
 */
typedef struct {
    bool      identical;           /* Are files identical? */
    uint32_t  file_size1;          /* Size of file 1 */
    uint32_t  file_size2;          /* Size of file 2 */
    int32_t   size_diff;           /* Size difference (file2 - file1) */

    uint32_t  segment_count1;      /* Segments in file 1 */
    uint32_t  segment_count2;      /* Segments in file 2 */

    /* Per-segment results */
    cmp_segment_result_t *segments;
    size_t                segment_count;

    /* Summary counts */
    uint32_t  segments_identical;
    uint32_t  segments_different;
    uint32_t  segments_only_file1;
    uint32_t  segments_only_file2;

    char summary[256];             /* Human-readable summary */
    char error[256];               /* Error message if comparison failed */
} cmp_omf_result_t;

/*===========================================================================
 * Comparison Options
 *===========================================================================*/

typedef struct {
    bool     verbose;             /* Verbose output */
    bool     show_hex;            /* Show hex dump of differences */
    bool     json_output;         /* Output as JSON */
    int      max_byte_diffs;      /* Max byte diffs per segment (0=all) */
    int      hex_context;         /* Lines of context for hex dump */
} cmp_options_t;

/* Default options */
#define CMP_OPTIONS_DEFAULT { \
    .verbose = false, \
    .show_hex = false, \
    .json_output = false, \
    .max_byte_diffs = 20, \
    .hex_context = 3 \
}

/*===========================================================================
 * OMF Comparison API
 *===========================================================================*/

/**
 * Compare two OMF files
 * @param file1 Path to first OMF file
 * @param file2 Path to second OMF file
 * @param options Comparison options
 * @param result Output result structure
 * @return true on success (comparison completed), false on error
 */
bool cmp_omf_files(const char *file1, const char *file2,
                   const cmp_options_t *options,
                   cmp_omf_result_t *result);

/**
 * Compare two already-loaded OMF files
 * @param omf1 First OMF file
 * @param omf2 Second OMF file
 * @param data1 Raw bytes of file 1
 * @param size1 Size of file 1
 * @param data2 Raw bytes of file 2
 * @param size2 Size of file 2
 * @param options Comparison options
 * @param result Output result structure
 */
void cmp_omf(const omf_file_t *omf1, const omf_file_t *omf2,
             const uint8_t *data1, size_t size1,
             const uint8_t *data2, size_t size2,
             const cmp_options_t *options,
             cmp_omf_result_t *result);

/**
 * Free comparison result resources
 * @param result Result to free
 */
void cmp_omf_result_free(cmp_omf_result_t *result);

/*===========================================================================
 * Output Functions
 *===========================================================================*/

/**
 * Print comparison result to stream
 * @param result Comparison result
 * @param file1 Path to file 1 (for display)
 * @param file2 Path to file 2 (for display)
 * @param fp Output stream
 */
void cmp_print_result(const cmp_omf_result_t *result,
                      const char *file1, const char *file2,
                      FILE *fp);

/**
 * Print comparison result as JSON
 * @param result Comparison result
 * @param file1 Path to file 1
 * @param file2 Path to file 2
 * @param fp Output stream
 */
void cmp_print_json(const cmp_omf_result_t *result,
                    const char *file1, const char *file2,
                    FILE *fp);

/**
 * Print hex dump of differences
 * @param data1 Raw bytes of file 1
 * @param size1 Size of file 1
 * @param data2 Raw bytes of file 2
 * @param size2 Size of file 2
 * @param result Comparison result (for segment info)
 * @param context Lines of context around differences
 * @param fp Output stream
 */
void cmp_print_hex_diff(const uint8_t *data1, size_t size1,
                        const uint8_t *data2, size_t size2,
                        const cmp_omf_result_t *result,
                        int context, FILE *fp);

/*===========================================================================
 * Assembly File Comparison (simplified)
 *===========================================================================*/

/**
 * Assembly diff options
 */
typedef struct {
    bool ignore_comments;    /* Ignore comment differences */
    bool ignore_whitespace;  /* Ignore whitespace differences */
    bool ignore_case;        /* Ignore case differences */
    bool ignore_addresses;   /* Normalize hex addresses */
    int  context_lines;      /* Lines of context */
} cmp_asm_options_t;

#define CMP_ASM_OPTIONS_DEFAULT { \
    .ignore_comments = false, \
    .ignore_whitespace = false, \
    .ignore_case = false, \
    .ignore_addresses = false, \
    .context_lines = 3 \
}

/**
 * Assembly diff statistics
 */
typedef struct {
    uint32_t lines_file1;
    uint32_t lines_file2;
    uint32_t lines_equal;
    uint32_t lines_inserted;
    uint32_t lines_deleted;
    uint32_t lines_changed;
    uint32_t blocks_changed;
    float    similarity;      /* 0.0 to 1.0 */
} cmp_asm_stats_t;

/**
 * Compare two assembly files
 * @param file1 Path to first ASM file
 * @param file2 Path to second ASM file
 * @param options Comparison options
 * @param stats Output statistics
 * @param fp Output stream for diff (NULL for stats only)
 * @return true if files are identical
 */
bool cmp_asm_files(const char *file1, const char *file2,
                   const cmp_asm_options_t *options,
                   cmp_asm_stats_t *stats,
                   FILE *fp);

/**
 * Print assembly diff statistics
 * @param stats Statistics
 * @param file1 Path to file 1
 * @param file2 Path to file 2
 * @param fp Output stream
 */
void cmp_asm_print_stats(const cmp_asm_stats_t *stats,
                         const char *file1, const char *file2,
                         FILE *fp);

#ifdef __cplusplus
}
#endif

#endif /* COMPARE_H */
