/**
 * @file pcode_format.h
 * @brief UCSD Pascal .CODE file format parser
 *
 * Parses Apple Pascal / UCSD p-System .CODE files (codefile type).
 * Supports segment dictionary, procedure dictionary, and segment extraction.
 * Reference: Apple Pascal Operating System Reference Manual, pp. IV-17+
 */

#ifndef PCODE_FORMAT_H
#define PCODE_FORMAT_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Constants
 *===========================================================================*/

#define PCODE_MAX_SEGMENTS      16
#define PCODE_SEG_NAME_LEN      8
#define PCODE_BLOCK_SIZE        512
#define PCODE_MAX_PROCS         255
#define PCODE_COPYRIGHT_LEN     80

/*===========================================================================
 * Segment Kinds (from UCSD p-System II.1)
 *===========================================================================*/

typedef enum {
    PCODE_SEG_LINKED          = 0,  /* Linked p-code, ready to execute */
    PCODE_SEG_HOSTSEG         = 1,  /* Native code (6502 on Apple II) */
    PCODE_SEG_SEGPROC         = 2,  /* Segment procedure */
    PCODE_SEG_UNITSEG         = 3,  /* Unit segment */
    PCODE_SEG_SEPRTSEG        = 4,  /* Separate segment */
    PCODE_SEG_UNLINKED_INTRIN = 5,  /* Unlinked intrinsic unit */
    PCODE_SEG_LINKED_INTRIN   = 6,  /* Linked intrinsic unit */
    PCODE_SEG_DATASEG         = 7,  /* Data segment */
} pcode_seg_kind_t;

/*===========================================================================
 * Machine Types
 *===========================================================================*/

typedef enum {
    PCODE_MTYPE_UNDEF       = 0,
    PCODE_MTYPE_PCODE_MSB   = 1,   /* P-code, most significant byte first */
    PCODE_MTYPE_PCODE_LSB   = 2,   /* P-code, least significant byte first */
    PCODE_MTYPE_PDP11       = 3,
    PCODE_MTYPE_8080        = 4,
    PCODE_MTYPE_Z80         = 5,
    PCODE_MTYPE_GA440       = 6,
    PCODE_MTYPE_6502        = 7,
    PCODE_MTYPE_6800        = 8,
    PCODE_MTYPE_TI9900      = 9,
} pcode_mtype_t;

/*===========================================================================
 * Procedure Attributes (from JTAB area at end of procedure code)
 *===========================================================================*/

typedef struct {
    int proc_num;               /* Procedure number (from JTAB byte) */
    int lex_level;              /* Lexical nesting level (-1 = native) */
    uint16_t enter_ic;          /* Entry instruction counter (code start) */
    uint16_t exit_ic;           /* Exit instruction counter */
    uint16_t param_size;        /* Parameter size in words */
    uint16_t data_size;         /* Local data size in words */
    uint16_t jtab_pos;          /* Position of JTAB attr block (proc_num byte) */
    bool is_native;             /* True if lex_level < 0 (HostSegment code) */
} pcode_proc_info_t;

/*===========================================================================
 * Segment Descriptor
 *===========================================================================*/

typedef struct {
    char name[PCODE_SEG_NAME_LEN + 1]; /* Null-terminated segment name */
    pcode_seg_kind_t kind;
    uint16_t code_addr;         /* Block address (× PCODE_BLOCK_SIZE for offset) */
    uint16_t code_length;       /* Length in bytes (from segment directory) */
    uint16_t block_size;        /* Block-aligned size (actual disk allocation) */
    uint16_t text_addr;         /* Text address (for units) */
    uint8_t seg_num;            /* Segment number */
    pcode_mtype_t mtype;        /* Machine type */
    uint8_t version;            /* P-code version */
    bool active;                /* True if this slot is populated */

    /* Extracted procedure dictionary */
    int proc_count;
    pcode_proc_info_t procs[PCODE_MAX_PROCS];
} pcode_segment_t;

/*===========================================================================
 * Codefile (top-level container)
 *===========================================================================*/

typedef struct {
    pcode_segment_t segments[PCODE_MAX_SEGMENTS];
    int active_count;           /* Number of non-empty segments */
    char copyright[PCODE_COPYRIGHT_LEN + 1];

    /* Raw file data (owned by caller) */
    const uint8_t *file_data;
    size_t file_size;
} pcode_codefile_t;

/*===========================================================================
 * API Functions
 *===========================================================================*/

/**
 * Parse a .CODE file's segment dictionary.
 * @param cf      Output codefile structure (caller-allocated)
 * @param data    Raw file bytes
 * @param size    File size in bytes
 * @return 0 on success, -1 on error (too small, invalid format)
 */
int pcode_parse_codefile(pcode_codefile_t *cf, const uint8_t *data, size_t size);

/**
 * Check if a buffer looks like a UCSD Pascal .CODE file.
 * Performs heuristic validation of the segment dictionary.
 * @param data    Raw file bytes
 * @param size    File size in bytes
 * @return true if this appears to be a valid .CODE file
 */
bool pcode_is_codefile(const uint8_t *data, size_t size);

/**
 * Get a pointer to a segment's raw code bytes.
 * @param cf        Parsed codefile
 * @param seg_idx   Segment index (0-15)
 * @param out_size  Receives segment size in bytes
 * @return Pointer into cf->file_data, or NULL if segment is empty/invalid
 */
const uint8_t *pcode_get_segment_data(const pcode_codefile_t *cf,
                                       int seg_idx, size_t *out_size);

/**
 * Parse the procedure dictionary for a segment.
 * Populates cf->segments[seg_idx].procs[] and proc_count.
 * @param cf        Parsed codefile
 * @param seg_idx   Segment index (0-15)
 * @return Number of procedures found, or -1 on error
 */
int pcode_parse_proc_dict(pcode_codefile_t *cf, int seg_idx);

/**
 * Create a synthetic single-segment codefile from raw data.
 * Used for non-standard codefiles (e.g., Wizardry ASCII.KRN) that
 * lack a standard segment dictionary in the first 512 bytes.
 * Scans for JTAB attribute blocks to discover procedure boundaries.
 * @param cf      Output codefile structure (caller-allocated)
 * @param data    Raw file bytes
 * @param size    File size in bytes
 * @param name    Segment name (up to 8 chars, or NULL for "UNKNOWN")
 * @return Number of procedures found (>= 1)
 */
int pcode_create_synthetic(pcode_codefile_t *cf, const uint8_t *data,
                           size_t size, const char *name);

/**
 * Get the kind name as a string.
 * @param kind  Segment kind enum
 * @return Static string like "Linked", "HostSegment", etc.
 */
const char *pcode_seg_kind_name(pcode_seg_kind_t kind);

/**
 * Print a summary of the codefile to the given stream.
 * @param cf    Parsed codefile
 * @param out   Output stream (e.g., stdout)
 */
void pcode_print_summary(const pcode_codefile_t *cf, FILE *out);

#ifdef __cplusplus
}
#endif

#endif /* PCODE_FORMAT_H */
