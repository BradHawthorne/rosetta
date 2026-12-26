/**
 * @file luma_idioms.h
 * @brief LUMA Idiom Recognition for High-Level Code Analysis
 *
 * Provides idiom recognition that combines:
 * - LUMA pattern matching (low-level opcode patterns)
 * - Loop analysis (structure and variable detection)
 * - Stack frame analysis (parameters and locals)
 * - Semantic annotation generation
 *
 * Part of Rosetta v2 Phase 4: LUMA Database Port (Sprint 4.3)
 */

#ifndef LUMA_IDIOMS_H
#define LUMA_IDIOMS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Idiom Categories
 *===========================================================================*/

/**
 * High-level idiom classification
 */
typedef enum {
    IDIOM_NONE = 0,

    /* Function structure idioms */
    IDIOM_FUNC_ENTRY,           /* Function entry point */
    IDIOM_FUNC_EXIT,            /* Function exit (return) */
    IDIOM_FUNC_LEAF,            /* Leaf function (no calls) */
    IDIOM_FUNC_RECURSIVE,       /* Recursive function */

    /* Stack frame idioms */
    IDIOM_FRAME_SETUP,          /* Stack frame allocation */
    IDIOM_FRAME_TEARDOWN,       /* Stack frame deallocation */
    IDIOM_LOCAL_ACCESS,         /* Local variable access */
    IDIOM_PARAM_ACCESS,         /* Parameter access */

    /* Loop idioms */
    IDIOM_LOOP_FOR,             /* for (i=n; i>0; i--) */
    IDIOM_LOOP_WHILE,           /* while (cond) */
    IDIOM_LOOP_DO_WHILE,        /* do { } while (cond) */
    IDIOM_LOOP_MEMCPY,          /* Memory copy loop */
    IDIOM_LOOP_MEMSET,          /* Memory fill loop */
    IDIOM_LOOP_STRLEN,          /* String length calculation */

    /* Control flow idioms */
    IDIOM_IF_THEN,              /* if (cond) { } */
    IDIOM_IF_ELSE,              /* if (cond) { } else { } */
    IDIOM_SWITCH,               /* switch/case dispatch */
    IDIOM_TERNARY,              /* a ? b : c */

    /* Data access idioms */
    IDIOM_ARRAY_INDEX,          /* array[i] access */
    IDIOM_STRUCT_FIELD,         /* struct.field access */
    IDIOM_POINTER_DEREF,        /* *ptr dereference */
    IDIOM_STRING_OP,            /* String operation */

    /* System call idioms */
    IDIOM_TOOLBOX_CALL,         /* IIgs Toolbox call */
    IDIOM_GSOS_CALL,            /* GS/OS call */
    IDIOM_PRODOS_CALL,          /* ProDOS MLI call */

    /* Hardware idioms */
    IDIOM_IO_READ,              /* Hardware register read */
    IDIOM_IO_WRITE,             /* Hardware register write */
    IDIOM_SOFTSWITCH,           /* Soft switch toggle */
    IDIOM_WAIT_LOOP,            /* Hardware wait loop */

    /* Optimization idioms */
    IDIOM_MULTIPLY,             /* Multiplication by shift/add */
    IDIOM_DIVIDE,               /* Division by shift/subtract */
    IDIOM_SIGN_EXTEND,          /* Sign extension */
    IDIOM_ZERO_EXTEND,          /* Zero extension */

    IDIOM_COUNT                 /* Number of idiom types */
} idiom_type_t;

/*===========================================================================
 * Idiom Detection Structures
 *===========================================================================*/

/**
 * Detected idiom with context
 */
typedef struct {
    idiom_type_t type;          /* Idiom type */
    uint32_t start_addr;        /* Start address */
    uint32_t end_addr;          /* End address */
    uint8_t confidence;         /* Confidence 0-100 */

    /* C-like representation */
    char c_code[128];           /* Generated C code snippet */
    char description[64];       /* Human-readable description */

    /* Context-specific data */
    union {
        /* Function idioms */
        struct {
            uint16_t frame_size;
            uint8_t param_count;
            bool is_interrupt;
        } func;

        /* Loop idioms */
        struct {
            char index_var;         /* 'X', 'Y', or 'A' */
            int32_t init_value;
            int32_t final_value;
            int32_t step;
            uint32_t body_addr;
        } loop;

        /* System call idioms */
        struct {
            uint16_t call_number;
            const char *call_name;
        } syscall;

        /* Data access idioms */
        struct {
            uint32_t base_addr;
            uint16_t offset;
            uint8_t element_size;
        } data;

        /* Hardware idioms */
        struct {
            uint16_t io_addr;
            const char *reg_name;
            bool is_write;
        } hardware;
    } detail;
} idiom_match_t;

/**
 * Idiom recognition context
 */
typedef struct {
    idiom_match_t *idioms;      /* Detected idioms array */
    size_t idiom_count;         /* Number of idioms */
    size_t idiom_capacity;      /* Array capacity */

    /* Statistics by category */
    size_t func_idioms;
    size_t loop_idioms;
    size_t control_idioms;
    size_t data_idioms;
    size_t syscall_idioms;
    size_t hw_idioms;
} idiom_context_t;

/*===========================================================================
 * Initialization
 *===========================================================================*/

/**
 * Create idiom recognition context
 */
idiom_context_t *idiom_create(void);

/**
 * Destroy idiom recognition context
 */
void idiom_destroy(idiom_context_t *ctx);

/**
 * Reset context for reuse
 */
void idiom_reset(idiom_context_t *ctx);

/*===========================================================================
 * Idiom Detection
 *===========================================================================*/

/**
 * Detect idioms in a code region
 *
 * @param ctx Idiom context
 * @param data Code bytes
 * @param size Size of code buffer
 * @param base_addr Base address of code
 * @return Number of idioms detected
 */
size_t idiom_detect(idiom_context_t *ctx, const uint8_t *data, size_t size,
                    uint32_t base_addr);

/**
 * Detect function entry idiom at address
 *
 * @param data Code bytes at address
 * @param size Size of code buffer
 * @param addr Address for logging
 * @param match Output match result
 * @return true if function entry detected
 */
bool idiom_detect_func_entry(const uint8_t *data, size_t size,
                              uint32_t addr, idiom_match_t *match);

/**
 * Detect function exit idiom at address
 */
bool idiom_detect_func_exit(const uint8_t *data, size_t size,
                             uint32_t addr, idiom_match_t *match);

/**
 * Detect loop idiom at address
 */
bool idiom_detect_loop(const uint8_t *data, size_t size,
                        uint32_t addr, idiom_match_t *match);

/**
 * Detect stack frame idiom at address
 */
bool idiom_detect_frame(const uint8_t *data, size_t size,
                         uint32_t addr, idiom_match_t *match);

/**
 * Detect system call idiom at address
 */
bool idiom_detect_syscall(const uint8_t *data, size_t size,
                           uint32_t addr, idiom_match_t *match);

/**
 * Detect data access idiom at address
 */
bool idiom_detect_data_access(const uint8_t *data, size_t size,
                               uint32_t addr, idiom_match_t *match);

/*===========================================================================
 * Idiom Lookup
 *===========================================================================*/

/**
 * Get idiom at specific address
 *
 * @param ctx Idiom context
 * @param addr Address to query
 * @return Idiom match or NULL if none
 */
const idiom_match_t *idiom_at_addr(const idiom_context_t *ctx, uint32_t addr);

/**
 * Get all idioms of a specific type
 *
 * @param ctx Idiom context
 * @param type Idiom type to find
 * @param matches Output array
 * @param max_matches Maximum results
 * @return Number of matches found
 */
size_t idiom_find_by_type(const idiom_context_t *ctx, idiom_type_t type,
                          const idiom_match_t **matches, size_t max_matches);

/*===========================================================================
 * C Code Generation
 *===========================================================================*/

/**
 * Generate C-like representation of idiom
 *
 * @param match Idiom match
 * @param buf Output buffer
 * @param buf_size Buffer size
 * @return Number of characters written
 */
int idiom_to_c_code(const idiom_match_t *match, char *buf, size_t buf_size);

/**
 * Generate description of idiom
 *
 * @param match Idiom match
 * @param buf Output buffer
 * @param buf_size Buffer size
 * @return Number of characters written
 */
int idiom_to_description(const idiom_match_t *match, char *buf, size_t buf_size);

/*===========================================================================
 * Utility Functions
 *===========================================================================*/

/**
 * Get idiom type name
 */
const char *idiom_type_name(idiom_type_t type);

/**
 * Get statistics from context
 */
void idiom_get_stats(const idiom_context_t *ctx,
                     size_t *total, size_t *by_category[6]);

/**
 * Print idiom analysis to file
 */
void idiom_print(const idiom_context_t *ctx, FILE *fp);

/**
 * Print verbose idiom details
 */
void idiom_print_verbose(const idiom_context_t *ctx, FILE *fp);

#ifdef __cplusplus
}
#endif

#endif /* LUMA_IDIOMS_H */
