/**
 * @file linkiigs.h
 * @brief Main linker API header
 *
 * LinkIIgs - 65816 Linker for Apple IIgs
 * Part of the Project Rosetta Toolchain v2.0.0
 */

#ifndef LINKIIGS_H
#define LINKIIGS_H

#include "liblink.h"
#include "lib65816_opcodes.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Version is defined in rosetta_version.h */
#include "rosetta_version.h"

/*===========================================================================
 * Linker Options
 *===========================================================================*/

/* ORCA/MPW LinkIIGS `-lseg[:KIND] name`: an output LOAD segment descriptor.
 * kind is the full 16-bit OMF KIND word (e.g. 0x3000 = CODE+NOSPECIAL+static).
 * org is the per-segment `-org` address; org_set distinguishes an explicit
 * origin of zero from "no -org" (the segment stays relocatable at ORG 0). */
typedef struct {
    const char *name;
    uint16_t    kind;
    bool        kind_set;   /* LNK-28: `-lseg:KIND`; else the input's attributes */
    uint32_t    org;
    bool        org_set;
} link_lseg_desc_t;

/* ORCA-Link input file with an optional `obj(SYM1,SYM2,...)` segment selector list
 * and the `-lseg` group it belongs to. selectors==NULL means include ALL segments. */
typedef struct {
    const char  *path;
    int          load_seg_index;    /* index into load_segs[]; 0 when no -lseg used */
    const char **selectors;         /* NULL = bare obj (all segments) */
    int          selector_count;
    uint32_t     org;               /* LNK-63: a later `-org` ahead of this input */
    bool         org_set;
} link_input_desc_t;

typedef struct {
    /* Input/Output */
    const char **input_files;       /* Array of input OMF files (flat / legacy) */
    int input_file_count;
    /* ORCA-Link multi-named-segment (-lseg) + selective (obj(SYMS)) link.
     * When load_seg_count > 0, input_descs[] supersedes input_files[]: each entry
     * carries its target load segment + per-object segment selectors. */
    link_lseg_desc_t  *load_segs;
    int                load_seg_count;
    link_input_desc_t *input_descs;
    int                input_desc_count;
    const char **debug_inputs;      /* Array of debug input mappings */
    int debug_input_count;
    const char *output_file;        /* Output file path */
    const char *map_file;           /* Map file path (optional) */
    const char *debug_info_file;    /* Grove/Rosetta debug sidecar path */

    /* Library paths */
    const char **library_paths;
    int library_path_count;

    /* Libraries to link (-l option) */
    const char **libraries;
    int library_count;

    /* Linking options */
    bool generate_map;              /* Generate map file */
    bool emit_debug_info;           /* Generate Grove/Rosetta debug sidecar */
    bool verbose;                   /* Verbose output */
    bool strip_symbols;             /* Strip symbol information (LNK-76): the OMF
                                       output omits GLOBAL/ENTRY/EXPR records */
    bool case_sensitive;            /* LNK-13: distinguish `_Exit` from
                                     * `_exit`.  Mirrors asmiigs's -c;
                                     * default off, as asmiigs's is. */
    bool incremental;              /* Enable incremental linking */
    const char *incremental_cache; /* Cache file for incremental linking */

    /* Output options */
    uint32_t base_address;          /* Base load address */
    uint16_t file_type;             /* ProDOS file type */
    uint32_t aux_type;              /* ProDOS aux type */
    const char *output_segname;     /* Output segment name (OMF) */
    bool loadname_segments;         /* LNK-38: MPW LinkIIGS, one load segment per LOADNAME */
    bool mpw_library_order;         /* LNK-41: MPW LinkIIGS library pull order (hash buckets) */
    bool omf1;                      /* LNK-70: load file as APW 1.0's linker writes it (OMF v1) */
    bool output_segname_set;        /* --segname was given; else the first
                                     * input segment that has data names it */
    uint32_t default_org;           /* `-org` with no current -lseg */
    bool default_org_set;

    /* Output format */
    enum {
        LINK_OUTPUT_OMF,            /* Standard OMF executable */
        LINK_OUTPUT_BINARY,         /* Raw binary */
        LINK_OUTPUT_S16,            /* S16 format */
        LINK_OUTPUT_EXPRESSLOAD,    /* ExpressLoad format */
        LINK_OUTPUT_TOOL,           /* Tool file format */
        LINK_OUTPUT_IIX             /* WozIX IIX executable */
    } output_format;

    /* ExpressLoad/Tool options */
    bool use_expressload;           /* Generate ExpressLoad header */
    uint16_t tool_number;           /* Tool number (for Tool output) */
    bool map_json;                  /* Generate JSON map file */

    /* Dead code elimination (Sprint 3.2) */
    bool gc_sections;               /* Remove unreferenced segments */

    /* Statistics (Sprint 3.3) */
    bool show_stats;                /* Show output file statistics */

    /* Emit a final GS/OS LOAD file rather than a relinkable object: suppresses
       the GLOBAL $E6 / ENTRY $F4 / EXPR $EB symbol records, which the System
       Loader rejects with $110A. liblink already implements the suppression
       (liblink.c, `if (!file->is_load_file)`) and documents the rule at
       liblink.h; only --format s16 ever set the flag, so every other final link
       shipped the records anyway. */
    bool load_file;

    /* GSOS61-49.  One line per output segment, "name $XXXXXX", using the
     * ORG written into that segment's header.  Zero is written. */
    const char *orgmap_file;

    /* Bank overflow checking (Sprint 3.4) */
    uint32_t bank_size;             /* Bank size in bytes (default 0x10000 = 64KB) */
    bool warn_bank_cross;           /* Warn instead of error on bank crossing */
    bool auto_bank_advance;         /* If a non-bank-relative segment would
                                       cross a bank boundary AND it fits in a
                                       single bank, advance current_addr to
                                       the next bank base before placing it.
                                       Default: ON — matches ORCA-Link / shipped
                                       GS/OS-Link behavior.  Disable for
                                       diagnostic builds where you want the
                                       error to surface raw. */

    /* CPU target (Sprint 0) */
    cpu_target_t cpu_target;        /* Target CPU for opcode validation */

    /* ROM building mode */
    bool rom_mode;                  /* Enable ROM building mode */
    uint32_t rom_size;              /* ROM size in bytes (0 = auto-size) */
    uint8_t rom_fill;               /* Fill byte for empty regions (default 0xFF) */

    /* Linker script */
    const char *script_file;        /* Linker script file path (optional) */
} link_options_t;

/*===========================================================================
 * Linker Script Section Placement
 *===========================================================================*/

#define LINK_SCRIPT_MAX_SECTIONS 32

typedef struct {
    char     name[256];             /* Section/segment name */
    uint32_t address;               /* Target address (24-bit) */
} link_script_section_t;

typedef struct {
    link_script_section_t sections[LINK_SCRIPT_MAX_SECTIONS];
    int count;
} link_script_t;

/*===========================================================================
 * Linker Context
 *===========================================================================*/

typedef struct link_context_s link_context_t;

/*===========================================================================
 * API Functions
 *===========================================================================*/

/**
 * Create a new linker context
 * @param options Linker options
 * @return New context or NULL on error
 */
link_context_t* link_create(const link_options_t *options);

/**
 * Free a linker context
 * @param ctx Context to free
 */
void link_free(link_context_t *ctx);

/**
 * Link input files
 * @param ctx Linker context
 * @return 0 on success, non-zero on error
 */
int link_execute(link_context_t *ctx);

/**
 * Get error count
 * @param ctx Linker context
 * @return Number of errors encountered
 */
int link_get_error_count(const link_context_t *ctx);

/**
 * Get warning count
 * @param ctx Linker context
 * @return Number of warnings encountered
 */
int link_get_warning_count(const link_context_t *ctx);

/**
 * Get last error message
 * @param ctx Linker context
 * @return Error message or NULL
 */
const char* link_get_error(const link_context_t *ctx);

#ifdef __cplusplus
}
#endif

#endif /* LINKIIGS_H */
