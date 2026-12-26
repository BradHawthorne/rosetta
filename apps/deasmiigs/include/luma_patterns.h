/**
 * @file luma_patterns.h
 * @brief LUMA Pattern Database for Code Idiom Recognition
 *
 * Provides a comprehensive database of code patterns for:
 * - Function prologue/epilogue variations
 * - Stack frame allocation patterns
 * - Loop idioms (counted, while, do-while)
 * - Data structure access patterns
 * - Apple IIgs-specific code patterns
 * - Common library call sequences
 *
 * Part of Rosetta v2 Phase 4: LUMA Database Port (Sprint 4.2)
 */

#ifndef LUMA_PATTERNS_H
#define LUMA_PATTERNS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Pattern Categories
 *===========================================================================*/

/**
 * Pattern category classification
 */
typedef enum {
    LPAT_CAT_PROLOGUE = 0,  /* Function prologue patterns */
    LPAT_CAT_EPILOGUE,      /* Function epilogue patterns */
    LPAT_CAT_STACK,         /* Stack manipulation patterns */
    LPAT_CAT_LOOP,          /* Loop idiom patterns */
    LPAT_CAT_BRANCH,        /* Branch/comparison patterns */
    LPAT_CAT_DATA,          /* Data access patterns */
    LPAT_CAT_STRING,        /* String operation patterns */
    LPAT_CAT_MEMORY,        /* Memory copy/fill patterns */
    LPAT_CAT_TOOLBOX,       /* Toolbox call patterns */
    LPAT_CAT_GSOS,          /* GS/OS call patterns */
    LPAT_CAT_HARDWARE,      /* Hardware access patterns */
    LPAT_CAT_INTERRUPT,     /* Interrupt handling patterns */
    LPAT_CAT_BANK,          /* Bank switching patterns */
    LPAT_CAT_DISPATCH,      /* Dispatch/jump table patterns */
    LPAT_CAT_OPTIMIZE,      /* Optimization opportunity patterns */
    LPAT_CAT_COUNT          /* Number of categories */
} luma_pattern_category_t;

/*===========================================================================
 * Pattern Definition Structures
 *===========================================================================*/

/**
 * Opcode match specification
 * Supports exact match, wildcard, and mask matching
 */
typedef struct {
    uint8_t opcode;         /* Opcode to match (or 0x00 for wildcard) */
    uint8_t mask;           /* Mask for partial matching (0xFF = exact) */
    bool any_operand;       /* True if operand value doesn't matter */
    uint8_t operand_size;   /* Expected operand size (1, 2, 3, or 0 for none) */
} luma_opcode_match_t;

/**
 * Maximum opcodes in a pattern sequence
 */
#define LUMA_MAX_PATTERN_LEN 12

/**
 * Pattern definition entry
 */
typedef struct {
    const char *name;                           /* Pattern name */
    const char *description;                    /* What this pattern represents */
    luma_pattern_category_t category;           /* Pattern category */
    size_t length;                              /* Number of opcodes in pattern */
    luma_opcode_match_t opcodes[LUMA_MAX_PATTERN_LEN]; /* Opcode sequence */
    uint8_t confidence;                         /* Match confidence (0-100) */
    const char *c_equivalent;                   /* C language equivalent (optional) */
} luma_pattern_def_t;

/**
 * Pattern match result
 */
typedef struct {
    const luma_pattern_def_t *pattern;  /* Matched pattern definition */
    uint32_t address;                   /* Address where pattern starts */
    size_t byte_length;                 /* Total byte length of match */
    uint8_t confidence;                 /* Match confidence (0-100) */
    uint32_t operand_values[LUMA_MAX_PATTERN_LEN]; /* Captured operand values */
} luma_pattern_match_t;

/*===========================================================================
 * Initialization
 *===========================================================================*/

/**
 * Initialize LUMA pattern database
 */
void luma_patterns_init(void);

/**
 * Shutdown LUMA pattern database
 */
void luma_patterns_shutdown(void);

/*===========================================================================
 * Pattern Matching
 *===========================================================================*/

/**
 * Try to match a pattern at the given address
 *
 * @param data Code bytes to match against
 * @param size Size of data buffer
 * @param address Address of first byte (for logging)
 * @param result Output: match result if successful
 * @return true if a pattern matched, false otherwise
 */
bool luma_pattern_match(const uint8_t *data, size_t size, uint32_t address,
                        luma_pattern_match_t *result);

/**
 * Try to match patterns in a specific category
 *
 * @param category Category to search
 * @param data Code bytes to match against
 * @param size Size of data buffer
 * @param address Address of first byte
 * @param result Output: match result if successful
 * @return true if a pattern matched, false otherwise
 */
bool luma_pattern_match_category(luma_pattern_category_t category,
                                  const uint8_t *data, size_t size,
                                  uint32_t address,
                                  luma_pattern_match_t *result);

/**
 * Find all pattern matches in a code region
 *
 * @param data Code bytes to search
 * @param size Size of data buffer
 * @param base_address Base address of data
 * @param results Array to fill with matches
 * @param max_results Maximum number of results
 * @return Number of matches found
 */
size_t luma_pattern_find_all(const uint8_t *data, size_t size,
                              uint32_t base_address,
                              luma_pattern_match_t *results,
                              size_t max_results);

/*===========================================================================
 * Pattern Lookup
 *===========================================================================*/

/**
 * Get pattern by name
 *
 * @param name Pattern name (case-insensitive)
 * @return Pattern definition or NULL if not found
 */
const luma_pattern_def_t *luma_pattern_by_name(const char *name);

/**
 * Get all patterns in a category
 *
 * @param category Category to query
 * @param count Output: number of patterns in category
 * @return Pointer to first pattern in category
 */
const luma_pattern_def_t *luma_patterns_by_category(luma_pattern_category_t category,
                                                     size_t *count);

/*===========================================================================
 * Category Functions
 *===========================================================================*/

/**
 * Get category name as string
 *
 * @param category Category enum value
 * @return Category name string
 */
const char *luma_pattern_category_name(luma_pattern_category_t category);

/*===========================================================================
 * Iteration Functions
 *===========================================================================*/

/**
 * Callback for iterating over patterns
 */
typedef void (*luma_pattern_callback_t)(const luma_pattern_def_t *pattern,
                                         void *context);

/**
 * Iterate over all patterns
 *
 * @param callback Function to call for each pattern
 * @param context User context passed to callback
 */
void luma_patterns_foreach(luma_pattern_callback_t callback, void *context);

/**
 * Iterate over patterns in a category
 *
 * @param category Category to iterate
 * @param callback Function to call for each pattern
 * @param context User context passed to callback
 */
void luma_patterns_foreach_category(luma_pattern_category_t category,
                                     luma_pattern_callback_t callback,
                                     void *context);

/*===========================================================================
 * Statistics
 *===========================================================================*/

/**
 * Get total number of patterns
 */
size_t luma_patterns_count(void);

/**
 * Get number of patterns in each category
 *
 * @param counts Array of LPAT_CAT_COUNT elements to fill
 */
void luma_patterns_category_counts(size_t counts[LPAT_CAT_COUNT]);

/*===========================================================================
 * Pattern Analysis Helpers
 *===========================================================================*/

/**
 * Check if address is likely a function entry
 * Uses prologue pattern matching
 *
 * @param data Code bytes at address
 * @param size Size of data buffer
 * @return Confidence level 0-100 (0 = unlikely, 100 = definite)
 */
int luma_is_function_entry(const uint8_t *data, size_t size);

/**
 * Check if address is likely a function exit
 * Uses epilogue pattern matching
 *
 * @param data Code bytes at address
 * @param size Size of data buffer
 * @return Confidence level 0-100
 */
int luma_is_function_exit(const uint8_t *data, size_t size);

/**
 * Check if code represents a loop structure
 *
 * @param data Code bytes at address
 * @param size Size of data buffer
 * @param loop_type Output: detected loop type (optional)
 * @return Confidence level 0-100
 */
int luma_is_loop_pattern(const uint8_t *data, size_t size, const char **loop_type);

/**
 * Estimate stack frame size from prologue pattern
 *
 * @param data Code bytes at prologue
 * @param size Size of data buffer
 * @return Estimated stack frame size, or 0 if not determinable
 */
uint16_t luma_estimate_frame_size(const uint8_t *data, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* LUMA_PATTERNS_H */
