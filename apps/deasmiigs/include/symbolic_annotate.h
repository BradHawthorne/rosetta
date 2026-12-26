/**
 * @file symbolic_annotate.h
 * @brief Symbolic Annotation Engine for Apple IIgs
 *
 * Generates rich annotations for disassembled instructions including
 * I/O access descriptions, API call identification, and side effects.
 *
 * Part of Rosetta v2 Phase 3: Annotation Engine & User Symbols
 */

#ifndef SYMBOLIC_ANNOTATE_H
#define SYMBOLIC_ANNOTATE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "hw/io_patterns.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Access Type Classification
 *===========================================================================*/

/**
 * Instruction access type for I/O operations
 */
typedef enum {
    INST_ACCESS_NONE = 0,       /* No memory access */
    INST_ACCESS_READ,           /* Read from memory/I/O */
    INST_ACCESS_WRITE,          /* Write to memory/I/O */
    INST_ACCESS_RMW,            /* Read-modify-write */
    INST_ACCESS_EXECUTE         /* Jump/call target */
} inst_access_type_t;

/*===========================================================================
 * Instruction Context
 *===========================================================================*/

/**
 * Context for instruction annotation
 */
typedef struct {
    uint32_t pc;                /* Program counter */
    uint8_t opcode;             /* Instruction opcode */
    uint32_t effective_addr;    /* Computed effective address */
    inst_access_type_t access;  /* Access type */
    bool data_known;            /* Is data value known? */
    uint8_t data_value;         /* Data value if known */
    bool m_flag;                /* 65816 M flag (8/16-bit A) */
    bool x_flag;                /* 65816 X flag (8/16-bit X/Y) */
    /* Sprint 2.4: API call parameters */
    uint16_t call_num;          /* Toolbox/GS/OS call number (0 = unknown) */
    uint32_t param_block;       /* GS/OS parameter block address (0 = unknown) */
} inst_context_t;

/*===========================================================================
 * Annotation Result
 *===========================================================================*/

/**
 * Result of annotation generation
 */
typedef struct {
    bool is_io;                     /* Is I/O access */
    char symbol[32];                /* Symbolic name */
    char description[128];          /* Description */
    char side_effects[128];         /* Side effects description */
    char params[128];               /* Sprint 2.4: Parameter info (stack bytes, etc.) */
    iigs_subsystem_t subsystem;     /* Subsystem */
    int confidence;                 /* Confidence 0-100 */
} annot_result_t;

/*===========================================================================
 * Annotation Configuration
 *===========================================================================*/

/**
 * Annotation verbosity level
 */
typedef enum {
    ANNOT_MINIMAL,              /* Symbol only */
    ANNOT_NORMAL,               /* Symbol + description */
    ANNOT_VERBOSE               /* Full details including side effects */
} annot_verbosity_t;

/**
 * Annotation comment format
 */
typedef enum {
    ANNOT_FMT_ASM,              /* ; comment */
    ANNOT_FMT_C,                /* C-style comment */
    ANNOT_FMT_CPP               /* // comment */
} annot_format_t;

/**
 * Annotation configuration
 */
typedef struct {
    annot_verbosity_t verbosity;    /* Verbosity level */
    annot_format_t format;          /* Comment format */
    bool show_subsystem;            /* Show subsystem name */
    bool show_side_effects;         /* Show side effects */
    bool show_confidence;           /* Show confidence level */
    bool show_address;              /* Show address in annotation */
} annot_config_t;

/**
 * Default annotation configuration
 */
#define ANNOT_CONFIG_DEFAULT { \
    ANNOT_NORMAL,              \
    ANNOT_FMT_ASM,             \
    true,                      \
    false,                     \
    false,                     \
    false                      \
}

/*===========================================================================
 * Initialization
 *===========================================================================*/

/**
 * Initialize annotation engine
 */
void annot_init(void);

/**
 * Shutdown annotation engine
 */
void annot_shutdown(void);

/*===========================================================================
 * Access Type Detection
 *===========================================================================*/

/**
 * Get access type for an opcode
 *
 * @param opcode 65816 opcode
 * @return Access type for memory operations
 */
inst_access_type_t annot_get_access_type(uint8_t opcode);

/**
 * Get string representation of access type
 *
 * @param type Access type
 * @return String name
 */
const char *annot_access_type_str(inst_access_type_t type);

/**
 * Check if opcode accesses I/O range
 *
 * @param opcode 65816 opcode
 * @param addr Operand address
 * @return true if this could be an I/O access
 */
bool annot_is_io_access(uint8_t opcode, uint32_t addr);

/*===========================================================================
 * Annotation Generation
 *===========================================================================*/

/**
 * Generate annotation for I/O access
 *
 * @param ctx Instruction context
 * @param config Annotation configuration
 * @param result Output: annotation result
 * @return true if annotation generated
 */
bool annot_generate_io(const inst_context_t *ctx, const annot_config_t *config,
                       annot_result_t *result);

/**
 * Generate annotation for API call (Toolbox, GS/OS, etc.)
 *
 * @param ctx Instruction context
 * @param config Annotation configuration
 * @param result Output: annotation result
 * @return true if annotation generated
 */
bool annot_generate_call(const inst_context_t *ctx, const annot_config_t *config,
                         annot_result_t *result);

/**
 * Generate annotation for any instruction
 *
 * @param ctx Instruction context
 * @param config Annotation configuration
 * @param result Output: annotation result
 * @return true if annotation generated
 */
bool annot_generate(const inst_context_t *ctx, const annot_config_t *config,
                    annot_result_t *result);

/*===========================================================================
 * Formatting Functions
 *===========================================================================*/

/**
 * Format annotation result as string
 *
 * @param result Annotation result
 * @param ctx Instruction context (for additional info)
 * @param config Annotation configuration
 * @param buf Output buffer
 * @param buflen Buffer size
 * @return Characters written (excluding null terminator)
 */
int annot_format(const annot_result_t *result, const inst_context_t *ctx,
                 const annot_config_t *config, char *buf, size_t buflen);

/**
 * Format I/O instruction with mnemonic and annotation
 *
 * @param ctx Instruction context
 * @param mnemonic Instruction mnemonic (e.g., "LDA")
 * @param buf Output buffer
 * @param buflen Buffer size
 * @return Characters written
 */
int annot_mnemonic_io(const inst_context_t *ctx, const char *mnemonic,
                      char *buf, size_t buflen);

/**
 * Get symbolic operand for address
 *
 * @param addr Address to look up
 * @param buf Output buffer
 * @param buflen Buffer size
 * @return Characters written
 */
int annot_symbolic_operand(uint32_t addr, char *buf, size_t buflen);

/**
 * Format complete I/O instruction annotation
 *
 * @param pc Program counter
 * @param opcode Instruction opcode
 * @param addr Effective address
 * @param buf Output buffer
 * @param buflen Buffer size
 * @return Characters written
 */
int annot_io_instruction(uint32_t pc, uint8_t opcode, uint32_t addr,
                         char *buf, size_t buflen);

/*===========================================================================
 * Side Effect Detection
 *===========================================================================*/

/**
 * Get side effects description for I/O access
 *
 * @param addr I/O address
 * @param is_write true if write operation
 * @param buf Output buffer
 * @param buflen Buffer size
 * @return Characters written
 */
int annot_get_side_effects(uint16_t addr, bool is_write, char *buf, size_t buflen);

/**
 * Check if I/O access has side effects
 *
 * @param addr I/O address
 * @param is_write true if write operation
 * @return true if access has side effects
 */
bool annot_has_side_effects(uint16_t addr, bool is_write);

/*===========================================================================
 * Subsystem Information
 *===========================================================================*/

/**
 * Get subsystem description
 *
 * @param subsys Subsystem type
 * @return Description string
 */
const char *annot_subsystem_description(iigs_subsystem_t subsys);

/**
 * Get subsystem short name
 *
 * @param subsys Subsystem type
 * @return Short name (e.g., "KBD", "SPKR")
 */
const char *annot_subsystem_short_name(iigs_subsystem_t subsys);

/*===========================================================================
 * Confidence Levels
 *===========================================================================*/

/**
 * Confidence level for annotations
 */
typedef enum {
    ANNOT_CONF_NONE = 0,        /* Unknown/no confidence */
    ANNOT_CONF_LOW = 25,        /* Possible match */
    ANNOT_CONF_MEDIUM = 50,     /* Likely match */
    ANNOT_CONF_HIGH = 75,       /* Very likely */
    ANNOT_CONF_CERTAIN = 100    /* Definite match */
} annot_confidence_t;

/**
 * Get confidence string
 *
 * @param confidence Confidence value 0-100
 * @return String description
 */
const char *annot_confidence_str(int confidence);

#ifdef __cplusplus
}
#endif

#endif /* SYMBOLIC_ANNOTATE_H */
