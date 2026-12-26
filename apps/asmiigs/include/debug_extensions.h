/**
 * @file debug_extensions.h
 * @brief Rosetta Debug Extensions Data Structures
 *
 * Data structures for full implementation of Rosetta debug directives:
 * - DEBUG_BREAKPOINT, DEBUG_WATCH, DEBUG_TRACE
 * - DEBUG_SYMBOLS file generation
 * - TIMING_START/END cycle counting
 * - ROMPATCH IPS file generation
 * - RESOURCE fork generation
 * - DISKIMAGE creation
 * - EMULATE code execution
 */

#ifndef ASMIIGS_DEBUG_EXTENSIONS_H
#define ASMIIGS_DEBUG_EXTENSIONS_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Debug Information Structures
 *===========================================================================*/

/* Breakpoint entry */
typedef struct {
    uint32_t    address;            /* Breakpoint address */
    char        condition[128];     /* Optional condition expression */
    bool        is_conditional;     /* Has condition */
    int         hit_count;          /* Number of times to hit before breaking */
    bool        enabled;            /* Whether breakpoint is active */
} debug_breakpoint_t;

/* Watchpoint entry */
typedef struct {
    uint32_t    address;            /* Watch address */
    uint8_t     size;               /* Watch size (1, 2, 4) */
    char        name[64];           /* Symbol name for display */
    uint8_t     flags;              /* 1=read, 2=write, 3=both */
    bool        enabled;            /* Whether watchpoint is active */
} debug_watchpoint_t;

/* Trace point entry */
typedef struct {
    uint32_t    address;            /* Trace address */
    char        message[128];       /* Trace message */
    bool        log_regs;           /* Log register state */
    bool        log_stack;          /* Log stack contents */
} debug_tracepoint_t;

/* Debug symbol formats */
typedef enum {
    DEBUG_FMT_ROSETTA,  /* Binary format with type info */
    DEBUG_FMT_GSBUG,    /* Apple IIgs System Debugger format */
    DEBUG_FMT_ORCA,     /* ORCA/APW .sym format */
    DEBUG_FMT_JSON,     /* JSON export for modern tools */
    DEBUG_FMT_MAME      /* MAME debugger .sym format */
} debug_sym_format_t;

/* Debug info collection */
typedef struct {
    /* Output settings */
    char                debug_sym_file[256];
    debug_sym_format_t  debug_sym_format;
    bool                debug_sym_enabled;

    /* Breakpoints */
    debug_breakpoint_t  breakpoints[256];
    int                 breakpoint_count;

    /* Watchpoints */
    debug_watchpoint_t  watchpoints[256];
    int                 watchpoint_count;

    /* Tracepoints */
    debug_tracepoint_t  tracepoints[256];
    int                 tracepoint_count;
} debug_info_t;

/*===========================================================================
 * Timing Region Structures
 *===========================================================================*/

typedef struct {
    char        label[64];          /* Region label */
    uint32_t    start_addr;         /* Start address */
    uint32_t    end_addr;           /* End address */
    int         min_cycles;         /* Minimum cycle count */
    int         max_cycles;         /* Maximum cycle count (with branches) */
    bool        is_open;            /* Currently being measured */
} timing_region_t;

typedef struct {
    timing_region_t regions[64];    /* Max 64 timing regions */
    int             region_count;
    int             current;        /* Current open timing region (-1 if none) */
} timing_info_t;

/*===========================================================================
 * ROM Patch Structures
 *===========================================================================*/

typedef struct {
    uint32_t    address;            /* ROM address to patch */
    uint8_t     data[32];           /* Patch data (up to 32 bytes) */
    uint8_t     mask[32];           /* Patch mask (for partial patches) */
    int         size;               /* Patch size */
    bool        has_mask;           /* Whether mask is specified */
    char        comment[64];        /* Optional comment */
} rom_patch_t;

typedef struct {
    rom_patch_t patches[256];       /* Max 256 patches */
    int         patch_count;
    char        output_file[256];   /* Output IPS patch filename */
} rom_patch_info_t;

/*===========================================================================
 * Peripheral Manifest Structures
 *===========================================================================*/

typedef struct {
    char        name[32];           /* Peripheral type/name */
    char        options[128];       /* Optional qualifiers */
} peripheral_entry_t;

typedef struct {
    peripheral_entry_t entries[64];
    int                entry_count;
} peripheral_info_t;

/*===========================================================================
 * Resource Fork Structures
 *===========================================================================*/

/* Resource attributes */
#define RES_ATTR_LOCKED     0x0001
#define RES_ATTR_PURGEABLE  0x0002
#define RES_ATTR_PRELOAD    0x0004
#define RES_ATTR_PROTECTED  0x0008
#define RES_ATTR_FIXED      0x0010
#define RES_ATTR_CONVERTED  0x0020

typedef struct {
    uint32_t    type;               /* Resource type (4-char code or rXXXX) */
    uint16_t    id;                 /* Resource ID */
    uint16_t    attrs;              /* Resource attributes */
    char        name[64];           /* Resource name */
    uint32_t    data_offset;        /* Offset in data buffer */
    uint32_t    data_size;          /* Size of resource data */
} resource_entry_t;

typedef struct {
    resource_entry_t entries[256];  /* Max 256 resources */
    int             entry_count;
    uint8_t        *data_buffer;    /* Resource data buffer */
    size_t          data_size;      /* Current data size */
    size_t          data_capacity;  /* Buffer capacity */
    char            output_file[256];/* Output resource fork filename */
    bool            active;         /* Currently collecting resource data */
    int             current;        /* Index of current resource being defined */
} resource_info_t;

/*===========================================================================
 * Disk Image Structures
 *===========================================================================*/

typedef enum {
    DISK_FMT_2IMG,      /* 2IMG (Universal Disk Image) */
    DISK_FMT_PO,        /* ProDOS Order */
    DISK_FMT_DO,        /* DOS 3.3 Order */
    DISK_FMT_WOZ,       /* WOZ format (for copy protection) */
    DISK_FMT_DSK,       /* Generic DSK */
    DISK_FMT_HDV        /* Hard Disk Volume */
} disk_format_t;

typedef struct {
    disk_format_t   format;
    char            filename[256];
    char            volume_name[32];
    uint16_t        aux_type;       /* ProDOS aux type */
    uint16_t        file_type;      /* ProDOS file type */
    bool            bootable;       /* Create bootable disk */
    bool            prodos;         /* Initialize with ProDOS */
    uint32_t        size_blocks;    /* Size in 512-byte blocks */
} disk_image_info_t;

/*===========================================================================
 * Emulator Execution Structures
 *===========================================================================*/

typedef struct {
    uint32_t    start_addr;         /* Emulation start address */
    uint32_t    end_addr;           /* Emulation end address */
    bool        verify;             /* Verify register state */
    bool        trace;              /* Enable tracing */
    bool        cycles;             /* Count cycles */
    bool        memory;             /* Track memory access */

    /* Expected register state (for VERIFY) */
    struct {
        uint16_t    a;
        uint16_t    x;
        uint16_t    y;
        uint16_t    sp;
        uint8_t     p;
        bool        check_a;
        bool        check_x;
        bool        check_y;
        bool        check_sp;
        bool        check_p;
    } expected;

    /* Execution results */
    uint64_t    exec_cycles;        /* Cycles executed */
    bool        completed;          /* Hit end address */
    bool        timed_out;          /* Stopped by cycle limit */
    uint32_t    final_pc;           /* Final PC */
    bool        verify_passed;      /* Expected state matched */
    uint8_t     verify_fail_mask;   /* Bitmask of failed registers */
} emulate_block_t;

#define EMU_VERIFY_A  0x01
#define EMU_VERIFY_X  0x02
#define EMU_VERIFY_Y  0x04
#define EMU_VERIFY_SP 0x08
#define EMU_VERIFY_P  0x10

typedef struct {
    emulate_block_t blocks[32];     /* Max 32 emulation blocks */
    int             block_count;
    bool            in_block;       /* Currently inside EMULATE block */
    int             current;        /* Current emulate block index */
} emulate_info_t;

/*===========================================================================
 * Combined Extensions State
 *===========================================================================*/

typedef struct {
    debug_info_t        debug;
    timing_info_t       timing;
    rom_patch_info_t    patches;
    peripheral_info_t   peripherals;
    resource_info_t     resources;
    disk_image_info_t   disk_image;
    bool                disk_image_enabled;
    emulate_info_t      emulate;
} rosetta_extensions_t;

/*===========================================================================
 * Extension Functions
 *===========================================================================*/

/**
 * @brief Initialize extensions state
 */
void rosetta_ext_init(rosetta_extensions_t *ext);

/**
 * @brief Free extensions resources
 */
void rosetta_ext_free(rosetta_extensions_t *ext);

/**
 * @brief Add a breakpoint
 */
int rosetta_ext_add_breakpoint(rosetta_extensions_t *ext, uint32_t addr,
                                const char *condition);

/**
 * @brief Add a watchpoint
 */
int rosetta_ext_add_watchpoint(rosetta_extensions_t *ext, uint32_t addr,
                                uint8_t size, uint8_t flags, const char *name);

/**
 * @brief Add a tracepoint
 */
int rosetta_ext_add_tracepoint(rosetta_extensions_t *ext, uint32_t addr,
                                const char *message);

/**
 * @brief Start a timing region
 */
int rosetta_ext_timing_start(rosetta_extensions_t *ext, uint32_t addr,
                              const char *label);

/**
 * @brief End a timing region
 */
int rosetta_ext_timing_end(rosetta_extensions_t *ext, uint32_t addr);

/**
 * @brief Add a ROM patch
 */
int rosetta_ext_add_patch(rosetta_extensions_t *ext, uint32_t addr,
                           const uint8_t *data, int size,
                           const uint8_t *mask, bool has_mask);

/**
 * @brief Add a peripheral requirement entry
 */
int rosetta_ext_add_peripheral(rosetta_extensions_t *ext, const char *name,
                                const char *options);

/**
 * @brief Begin a resource definition
 */
int rosetta_ext_resource_begin(rosetta_extensions_t *ext, uint32_t type,
                                uint16_t id, uint16_t attrs, const char *name);

/**
 * @brief Add data to current resource
 */
int rosetta_ext_resource_data(rosetta_extensions_t *ext,
                               const uint8_t *data, size_t size);

/**
 * @brief End current resource definition
 */
int rosetta_ext_resource_end(rosetta_extensions_t *ext);

/**
 * @brief Begin an emulate block
 */
int rosetta_ext_emulate_begin(rosetta_extensions_t *ext, uint32_t addr,
                               bool verify, bool trace, bool cycles, bool memory);

/**
 * @brief End an emulate block
 */
int rosetta_ext_emulate_end(rosetta_extensions_t *ext, uint32_t addr);

/*===========================================================================
 * Output Functions
 *===========================================================================*/

/**
 * @brief Write debug symbols to file
 */
int rosetta_ext_write_debug_symbols(rosetta_extensions_t *ext,
                                     void *symbols, /* symbol_table_t* */
                                     const char *filename);

/**
 * @brief Write ROM patches to IPS file
 */
int rosetta_ext_write_ips(rosetta_extensions_t *ext, const char *filename);

/**
 * @brief Write resource fork
 */
int rosetta_ext_write_resources(rosetta_extensions_t *ext, const char *filename);

/**
 * @brief Create disk image
 */
int rosetta_ext_write_disk_image(rosetta_extensions_t *ext,
                                  const uint8_t *code, size_t code_size,
                                  uint32_t load_addr);

/**
 * @brief Look up MLI warning (if any)
 */
const char *mli_get_warning(uint8_t call_num);

/**
 * @brief Look up MLI command name
 */
const char *mli_get_name(uint8_t call_num);

#ifdef __cplusplus
}
#endif

#endif /* ASMIIGS_DEBUG_EXTENSIONS_H */
