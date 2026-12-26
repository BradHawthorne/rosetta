/**
 * @file liblink.h
 * @brief Apple IIgs Linker Library - Main Header
 *
 * liblink provides linker functionality for Apple IIgs OMF files:
 * - Library archive support (reading .lib files)
 * - Bank-aware address assignment
 * - Relocation processing (RELOC, INTERSEG, SUPER records)
 * - ExpressLoad format generation
 * - Tool file generation
 *
 * All types are prefixed with liblink_ to avoid conflicts with lib65816.
 *
 * @version 1.1.0
 */

#ifndef LIBLINK_H
#define LIBLINK_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Library Version
 *===========================================================================*/

#define LIBLINK_VERSION_MAJOR 1
#define LIBLINK_VERSION_MINOR 1
#define LIBLINK_VERSION_PATCH 0

/**
 * @brief Get library version string
 * @return Version string (e.g., "1.1.0")
 */
const char* liblink_version(void);

/**
 * @brief Get library version number
 * @return Version as (major << 16) | (minor << 8) | patch
 */
uint32_t liblink_version_num(void);

/*===========================================================================
 * OMF Definitions (liblink-prefixed to avoid conflicts with lib65816)
 *===========================================================================*/

/* OMF Record Types - these are constants, can share with lib65816 */
#ifndef LIBLINK_OMF_RECORDS_DEFINED
#define LIBLINK_OMF_RECORDS_DEFINED
#define LIBLINK_OMF_END         0x00
#define LIBLINK_OMF_CONST_MIN   0x01
#define LIBLINK_OMF_CONST_MAX   0xDF
#define LIBLINK_OMF_ALIGN       0xE0
#define LIBLINK_OMF_ORG         0xE1
#define LIBLINK_OMF_RELOC       0xE2
#define LIBLINK_OMF_INTERSEG    0xE3
#define LIBLINK_OMF_USING       0xE4
#define LIBLINK_OMF_STRONG      0xE5
#define LIBLINK_OMF_GLOBAL      0xE6
#define LIBLINK_OMF_GEQU        0xE7
#define LIBLINK_OMF_MEM         0xE8
#define LIBLINK_OMF_EXPR        0xEB
#define LIBLINK_OMF_ZEXPR       0xEC
#define LIBLINK_OMF_BEXPR       0xED
#define LIBLINK_OMF_RELEXPR     0xEE
#define LIBLINK_OMF_LOCAL       0xEF
#define LIBLINK_OMF_EQU         0xF0
#define LIBLINK_OMF_DS          0xF1
#define LIBLINK_OMF_LCONST      0xF2
#define LIBLINK_OMF_LEXPR       0xF3
#define LIBLINK_OMF_ENTRY       0xF4
#define LIBLINK_OMF_cRELOC      0xF5
#define LIBLINK_OMF_cINTERSEG   0xF6
#define LIBLINK_OMF_SUPER       0xF7
#endif

/* Maximum sizes */
#define LIBLINK_MAX_SEGMENT_NAME  256
#define LIBLINK_MAX_SYMBOL_NAME   256

/* Segment kinds - prefixed versions */
#define LIBLINK_KIND_CODE       0x00
#define LIBLINK_KIND_DATA       0x01
#define LIBLINK_KIND_JUMP       0x02
#define LIBLINK_KIND_JUMPTAB    0x02
#define LIBLINK_KIND_PATHNAME   0x04
#define LIBLINK_KIND_LIBRARY    0x08
#define LIBLINK_KIND_LIBDICT    0x08
#define LIBLINK_KIND_DPSTACK    0x12
#define LIBLINK_KIND_INIT       0x10

/* Ledger LNK-42.  A load segment's BANKSIZE: 0 for a direct-page/stack
 * segment, $10000 otherwise.  Measured on every shipped GS/OS 6.0.1 load
 * file: INSTALLER `~direct` ($4812), ARCHIVER and TEACH `~Direct` ($0012)
 * hold 0; the other segments hold $10000 (MPW C's `~arrays` aside). */
static inline uint32_t liblink_load_banksize(uint16_t kind, uint32_t dflt) {
    return ((kind & 0x1F) == LIBLINK_KIND_DPSTACK) ? 0u : dflt;
}

/* Segment attributes (in kind_attr upper bits) */
#define LIBLINK_ATTR_BANK_RELATIVE  0x0100
#define LIBLINK_ATTR_SKIP           0x0200
#define LIBLINK_ATTR_RELOAD         0x0400
#define LIBLINK_ATTR_ABSOLUTE_BANK  0x0800
#define LIBLINK_ATTR_NOSPECIAL      0x1000
#define LIBLINK_ATTR_POSITION_IND   0x2000
#define LIBLINK_ATTR_PRIVATE        0x4000
#define LIBLINK_ATTR_DYNAMIC        0x8000

/* Body record types */
typedef enum {
    LIBLINK_RECORD_CONST = 1,
    LIBLINK_RECORD_RELOC = 0xF5,
    LIBLINK_RECORD_INTERSEG = 0xF6,
    LIBLINK_RECORD_LCONST = 0xF2,
    LIBLINK_RECORD_GLOBAL = 0xE6,
    LIBLINK_RECORD_ENTRY = 0xF4,
    LIBLINK_RECORD_SUPER = 0xF7,
    LIBLINK_RECORD_END = 0x00,
    LIBLINK_RECORD_ALIGN = 0xE0,
    LIBLINK_RECORD_ORG = 0xE1,
    LIBLINK_RECORD_EXPR = 0xEB,
    LIBLINK_RECORD_LOCAL = 0xEF,
    LIBLINK_RECORD_EQU = 0xF0
} liblink_record_type_t;

/* Generic record structure */
typedef struct {
    liblink_record_type_t type;
    union {
        struct {
            uint8_t *data;
            size_t length;
        } const_rec;
        struct {
            uint8_t size;
            uint8_t shift;
            uint32_t offset;
            uint32_t value;
        } reloc;
        struct {
            uint8_t size;
            uint8_t shift;
            uint32_t offset;
            uint16_t file_num;
            uint16_t segment_num;
            uint32_t target_offset;
        } interseg;
        struct {
            char name[LIBLINK_MAX_SYMBOL_NAME];
            uint32_t offset;
        } symbol;
        struct {
            uint8_t super_type;
            uint32_t length;
            uint8_t *data;
            size_t reloc_count;
        } super;
        struct {
            uint32_t alignment;
        } align;
        struct {
            uint32_t address;
        } org;
        struct {
            uint8_t size;
            uint8_t *data;
            size_t length;
        } expr;
        struct {
            char name[LIBLINK_MAX_SYMBOL_NAME];
            uint32_t value;
        } equ;
    };
} liblink_record_t;

/*===========================================================================
 * OMF Symbol/Reloc/Interseg Structures
 *===========================================================================*/

/* Symbol in a segment */
typedef struct {
    char name[LIBLINK_MAX_SYMBOL_NAME];
    uint32_t value;
    bool exported;
    bool imported;
    bool is_entry;
    bool is_absolute; /* Literal GEQU, not an address in the containing segment */
    bool is_private;  /* LNK-26: GLOBAL private flag -- the label is known only
                       * inside its own object file */
    bool is_local;    /* LNK-72: a $EF LOCAL or $F0 EQU -- defined only inside a
                       * data area, reached through USING (ORCA Linker 2.2.0) */
    uint16_t length_attr; /* LNK-73: the record's length attribute (ORCA Linker
                           * Define symLength); 0 for ENTRY and the house layout */
    uint8_t  type_attr;   /* LNK-73: the record's type attribute (symType) */
} liblink_omf_symbol_t;

/* Relocation record */
typedef struct {
    uint8_t size;           /* Size in bytes (1, 2, or 3) */
    uint8_t shift;          /* Bit shift */
    uint32_t offset;        /* Offset in segment */
    uint32_t value;         /* Value to relocate */
} liblink_reloc_t;

/* Inter-segment relocation */
typedef struct {
    uint8_t size;           /* Size in bytes (1, 2, or 3) */
    uint8_t shift;          /* Bit shift */
    uint32_t offset;        /* Offset in segment */
    uint16_t file_num;      /* File number (0 = same file) */
    uint16_t seg_num;       /* Target segment number */
    uint32_t seg_offset;    /* Offset within target segment */
} liblink_interseg_t;

/* External reference (imported symbol at a specific code offset) */
typedef struct {
    uint8_t size;           /* Operand size in bytes (1, 2, or 3) */
    uint8_t shift;          /* Bit shift count */
    uint32_t offset;        /* Offset within segment data */
    char name[LIBLINK_MAX_SYMBOL_NAME];  /* Symbol name to resolve */
} liblink_extern_ref_t;

/* I-EXPR: a deferred general OMF expression record ($EB/$EC/$ED/$EE/$F3) whose
 * tree was NOT the simple 0x83-extern fast-path. Collected at read time (always,
 * ledger LNK-67); resolved in the linker's process_relocations() pass via
 * omf_expr_eval(). */
#define LIBLINK_MAX_EXPR_BYTES 255
typedef struct {
    uint32_t patch_offset;  /* offset of the op_size placeholder bytes in seg data */
    uint32_t origin;        /* RELEXPR displacement origin relative to record PC */
    uint8_t  op_size;       /* number of placeholder bytes to overwrite (1..4) */
    uint8_t  record_type;   /* the OMF opcode: $EB/$EC/$ED/$EE/$F3 (semantic check) */
    uint16_t expr_len;      /* length of the captured expression byte stream */
    uint8_t  expr_bytes[LIBLINK_MAX_EXPR_BYTES];  /* the captured expression tree */
} liblink_expr_ref_t;

/* LNK-72: a $E4 USING record -- a data area the segment uses from `pos` (the
 * body offset the record was read at) to its end (ORCA Linker pass2 Using). */
typedef struct {
    char     name[LIBLINK_MAX_SYMBOL_NAME];
    uint32_t pos;
} liblink_using_t;

/* OMF Segment */
struct liblink_segment {
    /* Header fields */
    uint32_t bytecnt;
    uint32_t resspc;
    uint32_t length;
    uint8_t  lablen;
    uint8_t  numlen;
    uint8_t  version;
    uint32_t banksize;
    uint16_t kind;          /* Kind (low byte) */
    uint16_t kind_attr;     /* Kind + Attributes combined */
    uint16_t unused;        /* Reserved; Rosetta may store segment CPU metadata */
    uint32_t org;
    uint32_t align;
    uint8_t  numsex;
    uint16_t seg_num;
    uint32_t entry;
    uint16_t dispname;
    uint16_t dispdata;
    char     seg_name[LIBLINK_MAX_SEGMENT_NAME];
    /* LNK-30: the LOADNAME field (the load segment this segment goes into),
       trailing blanks and NULs dropped; "" when blank. */
    char     load_name[11];
    /* Set by the reader when the header's DISPDATA disagrees with the body
       offset recomputed from the actual SEGNAME length. The reader stays robust
       (it parses via the recomputed offset), but a load file with a stale
       DISPDATA is REJECTED by linkiigs --verify: the real GS/OS System Loader
       trusts the header DISPDATA and would mis-locate the body (error $1104). */
    bool     dispdata_stale;

    /* Body data */
    uint8_t *data;
    size_t   data_len;
    size_t   data_capacity;

    /* Parsed records */
    liblink_record_t *records;
    size_t record_count;
    size_t record_capacity;

    /* Symbols */
    liblink_omf_symbol_t *symbols;
    size_t symbol_count;
    size_t symbol_capacity;

    /* Relocations */
    liblink_reloc_t *relocs;
    size_t reloc_count;
    size_t reloc_capacity;

    /* Inter-segment relocations */
    liblink_interseg_t *intersegs;
    size_t interseg_count;
    size_t interseg_capacity;

    /* Ledger LNK-08.  Relocation records whose patch site lies outside the
     * segment data are dropped on READ.  This counts them so the caller can
     * refuse to emit an object built from a truncated relocation set -- the
     * drop used to be silent for $F5/$F6/$F7 and merely a warning for
     * $E2/$E3, while generate_output() re-emitted the bogus offset anyway. */
    size_t dropped_relocs;

    /* Ledger LNK-10.  Set when record parsing gave up part-way and the reader
     * fell back to copying the raw record stream in as segment data -- which
     * DISCARDS every relocation, interseg and symbol already parsed.  That
     * fallback used to be entirely silent. */
    bool parse_degraded;

    /* External references (imported symbols needing linker resolution) */
    liblink_extern_ref_t *extern_refs;
    size_t extern_ref_count;
    size_t extern_ref_capacity;

    /* I-EXPR: deferred general-expression records (resolved in the linker's
     * deferred-expr apply pass). */
    liblink_expr_ref_t *expr_refs;
    size_t expr_ref_count;
    size_t expr_ref_capacity;

    /* LNK-72: $E4 USING records, in record order. */
    liblink_using_t *usings;
    size_t using_count;
    size_t using_capacity;

    /* Error handling */
    char *error;
};
typedef struct liblink_segment liblink_segment_t;

/* OMF File */
struct liblink_omf_file {
    char *filename;
    liblink_segment_t **segments;
    size_t segment_count;
    size_t segment_capacity;
    bool has_error;
    char error[512];
    /* True when this file is a final GS/OS LOAD file (executable), not a relinkable
       object. A load file by OMF spec carries NO symbol-definition (GLOBAL $E6 /
       ENTRY $F4) or external-reference (EXPR $EB) records — its entry point lives in
       the header ENTRY field. Emitting those records makes the GS/OS System Loader
       reject the file with error $110A. linkiigs sets this for --format s16; the
       relinkable OMF object path leaves it false so objects keep their symbols. */
    bool is_load_file;
    /* LNK-29: the address the image is linked at (linkiigs --base); 0 for a
       relocatable image, as MPW LinkIIGS links one. */
    uint32_t image_base;
};
typedef struct liblink_omf_file liblink_omf_file_t;

/*===========================================================================
 * Symbol Table
 *===========================================================================*/

typedef enum {
    LIBLINK_SYMBOL_UNDEFINED = 0,
    LIBLINK_SYMBOL_DEFINED,
    LIBLINK_SYMBOL_EXPORTED,
    LIBLINK_SYMBOL_IMPORTED
} liblink_symbol_type_t;

typedef struct {
    char *name;
    uint32_t value;
    uint16_t segment;
    liblink_symbol_type_t type;
    bool is_weak;
} liblink_symbol_entry_t;

struct liblink_symbol_table {
    liblink_symbol_entry_t *entries;
    size_t count;
    size_t capacity;
};
typedef struct liblink_symbol_table liblink_symbol_table_t;

/* Symbol table functions */
liblink_symbol_table_t *liblink_symbol_table_create(void);
void liblink_symbol_table_free(liblink_symbol_table_t *table);
bool liblink_symbol_table_add(liblink_symbol_table_t *table, const char *name, uint32_t value,
                              uint16_t segment, liblink_symbol_type_t type);
liblink_symbol_entry_t *liblink_symbol_table_find(const liblink_symbol_table_t *table, const char *name);

/*===========================================================================
 * OMF File Functions
 *===========================================================================*/

liblink_omf_file_t *liblink_omf_file_create(void);
void liblink_omf_file_free(liblink_omf_file_t *file);
liblink_omf_file_t *liblink_omf_file_read(const char *filename);
liblink_omf_file_t *liblink_omf_file_read_mem(const uint8_t *data, size_t size);
bool liblink_omf_file_write(const liblink_omf_file_t *file, const char *filename);

/* Ledger LNK-70.  Write `file` as a load file in the form APW 1.0's linker
 * writes (OMF version 1, LABLEN 10; Apple's aii.busybox and the APDA samples):
 * per segment a 64-byte v1 header, one LCONST, a DS for trailing reserved
 * space, then every relocation in offset order as cRELOC / cINTERSEG (RELOC /
 * INTERSEG when a field passes 16 bits), END, and zero fill to the block.  A
 * relocated field holds its shifted value.  False with liblink_get_error()
 * for what version 1 cannot state (KIND bits 8-12 other than absolute bank,
 * a name longer than 10, a library dictionary). */
bool liblink_omf_file_write_apw1(const liblink_omf_file_t *file, const char *filename);

/* GSOS61-44.  Emit the relocation records of one load-file segment.
 * Two or more patchable sites of one SUPER class become one $F7; every
 * other site stays cRELOC/RELOC or cINTERSEG/INTERSEG, in its original
 * order, with the same bytes the one-record writer used.  Packed sites
 * are rewritten in `image` to the displacement the System Loader adds
 * to (the 16-bit cRELOC value, or the interseg segment offset).  The
 * caller frees *out.  *out is NULL when *out_len is 0.  False means the
 * encode could not be allocated; no partial buffer is returned. */
bool liblink_emit_load_reloc_records(uint8_t *image, size_t image_len,
                                     const liblink_reloc_t *relocs, size_t reloc_count,
                                     const liblink_interseg_t *intersegs, size_t interseg_count,
                                     uint8_t **out, size_t *out_len);

/* LNK-29/LNK-33: in a load file linked at 0, write each cRELOC and RELOC
 * record's value, unshifted and cut to the field size, into its site. */
void liblink_load_fields_unshifted(uint8_t *image, size_t image_len,
                                   const uint8_t *recs, size_t rec_len);

/* LNK-32: as above; `own_seg` (1..12) is this segment's number in the output,
 * so a 2-byte shift -16 relocation packs as SUPER INTERSEG25+own_seg. */
bool liblink_emit_load_reloc_records_seg(uint8_t *image, size_t image_len,
                                         const liblink_reloc_t *relocs, size_t reloc_count,
                                         const liblink_interseg_t *intersegs, size_t interseg_count,
                                         uint16_t own_seg,
                                         uint8_t **out, size_t *out_len);

/**
 * @brief Write OMF file to flat binary format
 *
 * Creates a flat binary image by placing each segment's data at its ORG address.
 * The output file spans from the lowest segment address to the highest,
 * with uninitialized regions filled with zeros.
 *
 * @param file OMF file to write
 * @param filename Output filename
 * @return true on success, false on error
 */
bool liblink_omf_file_write_binary(const liblink_omf_file_t *file, const char *filename);

/*===========================================================================
 * OMF Segment Functions
 *===========================================================================*/

/**
 * @brief Add a new segment to an OMF file
 * @param file OMF file
 * @param name Segment name
 * @param kind Segment kind (LIBLINK_KIND_*)
 * @return Pointer to new segment, or NULL on error
 */
liblink_segment_t *liblink_omf_add_segment(liblink_omf_file_t *file, const char *name, uint16_t kind);

/**
 * @brief Append a single byte to segment data
 * @param seg Segment
 * @param byte Byte to append
 * @return true on success
 */
bool liblink_segment_append_byte(liblink_segment_t *seg, uint8_t byte);

/**
 * @brief Append data to a segment
 * @param seg Segment
 * @param data Data to append
 * @param len Length of data
 * @return true on success
 */
bool liblink_segment_append(liblink_segment_t *seg, const uint8_t *data, size_t len);

/**
 * @brief Add a symbol to a segment
 * @param seg Segment
 * @param name Symbol name
 * @param value Symbol value
 * @param exported Whether symbol is exported
 * @return true on success
 */
bool liblink_segment_add_symbol(liblink_segment_t *seg, const char *name, uint32_t value, bool exported);
bool liblink_segment_add_entry(liblink_segment_t *seg, const char *name, uint32_t value);

/**
 * @brief Add a relocation entry to a segment
 * @param seg Segment
 * @param size Size in bytes (1-3)
 * @param shift Shift amount
 * @param offset Offset within segment
 * @param value Relocation value
 * @return true on success
 */
bool liblink_segment_add_reloc(liblink_segment_t *seg, uint8_t size, uint8_t shift,
                               uint32_t offset, uint32_t value);

/**
 * @brief Add an intersegment relocation entry
 * @param seg Segment
 * @param size Size in bytes (1-3)
 * @param shift Shift amount
 * @param offset Offset within segment
 * @param file_num File number (0 for same file)
 * @param seg_num Target segment number
 * @param seg_offset Target offset
 * @return true on success
 */
bool liblink_segment_add_interseg(liblink_segment_t *seg, uint8_t size, uint8_t shift,
                                  uint32_t offset, uint16_t file_num,
                                  uint16_t seg_num, uint32_t seg_offset);

/**
 * @brief Add an external reference (imported symbol needing linker resolution)
 * @param seg Segment
 * @param size Operand size in bytes (1-3)
 * @param shift Shift amount
 * @param offset Offset within segment data
 * @param name Symbol name to resolve
 * @return true on success
 */
bool liblink_segment_add_extern_ref(liblink_segment_t *seg, uint8_t size, uint8_t shift,
                                     uint32_t offset, const char *name);

/**
 * @brief I-EXPR: record a deferred general-expression patch site.
 * @param seg          Segment carrying the expression record
 * @param patch_offset Offset of the op_size placeholder bytes in seg->data
 * @param op_size      Number of placeholder bytes to overwrite (1..4)
 * @param record_type  OMF opcode ($EB/$EC/$ED/$EE/$F3) for the semantic check
 * @param expr_bytes   The captured expression byte stream
 * @param expr_len     Length of expr_bytes (clamped to LIBLINK_MAX_EXPR_BYTES)
 * @return true on success
 */
bool liblink_segment_add_expr_ref(liblink_segment_t *seg, uint32_t patch_offset,
                                  uint8_t op_size, uint8_t record_type,
                                  const uint8_t *expr_bytes, size_t expr_len);

/*===========================================================================
 * Utility Functions
 *===========================================================================*/

static inline uint16_t liblink_read_u16_le(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static inline uint32_t liblink_read_u24_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
}

static inline uint32_t liblink_read_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline void liblink_write_u16_le(uint8_t *p, uint16_t v) {
    p[0] = v & 0xFF;
    p[1] = (v >> 8) & 0xFF;
}

static inline void liblink_write_u24_le(uint8_t *p, uint32_t v) {
    p[0] = v & 0xFF;
    p[1] = (v >> 8) & 0xFF;
    p[2] = (v >> 16) & 0xFF;
}

static inline void liblink_write_u32_le(uint8_t *p, uint32_t v) {
    p[0] = v & 0xFF;
    p[1] = (v >> 8) & 0xFF;
    p[2] = (v >> 16) & 0xFF;
    p[3] = (v >> 24) & 0xFF;
}

/* Safe string duplication */
static inline char *liblink_strdup(const char *s) {
    if (!s) return NULL;
    size_t len = strlen(s) + 1;
    char *dup = (char *)malloc(len);
    if (dup) memcpy(dup, s, len);
    return dup;
}

/* Allocate zeroed memory */
static inline void *liblink_alloc_zero(size_t size) {
    void *p = malloc(size);
    if (p) memset(p, 0, size);
    return p;
}

/* Safe realloc (preserves original on failure) */
static inline void *liblink_realloc_safe(void *ptr, size_t size) {
    void *new_ptr = realloc(ptr, size);
    return new_ptr ? new_ptr : ptr;
}

/* Safe string copy */
static inline void liblink_strcpy(char *dest, const char *src, size_t dest_size) {
    if (!dest || !src || dest_size == 0) return;
    size_t src_len = strlen(src);
    size_t copy_len = src_len < dest_size - 1 ? src_len : dest_size - 1;
    memcpy(dest, src, copy_len);
    dest[copy_len] = '\0';
}

/* Portable case-insensitive string compare */
static inline int liblink_strcasecmp(const char *s1, const char *s2) {
    if (!s1 || !s2) return s1 ? 1 : (s2 ? -1 : 0);
    while (*s1 && *s2) {
        int c1 = (*s1 >= 'A' && *s1 <= 'Z') ? (*s1 + 32) : *s1;
        int c2 = (*s2 >= 'A' && *s2 <= 'Z') ? (*s2 + 32) : *s2;
        if (c1 != c2) return c1 - c2;
        s1++; s2++;
    }
    return (unsigned char)*s1 - (unsigned char)*s2;
}

#ifdef __cplusplus
}
#endif

/* Include module headers after base definitions */
#include "liblink_archive.h"
#include "liblink_address.h"
#include "liblink_relocation.h"
#include "liblink_expressload.h"
#include "liblink_tool.h"

/*===========================================================================
 * Library Initialization
 *===========================================================================*/

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the liblink library
 * @return 0 on success, -1 on error
 */
int liblink_init(void);

/**
 * @brief Shutdown the liblink library
 */
void liblink_shutdown(void);

/**
 * @brief Get the last error message
 * @return Error message string, or NULL if no error
 */
const char* liblink_get_error(void);

/**
 * @brief Set an error message
 * @param fmt Format string
 * @param ... Format arguments
 */
void liblink_set_error(const char *fmt, ...);

/**
 * @brief Clear the last error
 */
void liblink_clear_error(void);

#ifdef __cplusplus
}
#endif

#endif /* LIBLINK_H */
