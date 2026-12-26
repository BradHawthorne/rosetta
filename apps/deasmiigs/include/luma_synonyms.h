/**
 * @file luma_synonyms.h
 * @brief LUMA Synonym Database for Alternate Symbol Names
 *
 * Provides alternate names for hardware registers and system symbols:
 * - Hardware register synonyms (SPKR/SPEAKER, KBD/KEYBOARD)
 * - Toolbox call aliases (common abbreviations)
 * - User-configurable name preferences
 * - Style-based name selection (Apple, ORCA, Merlin, custom)
 *
 * Part of Rosetta v2 Phase 4: LUMA Database Port (Sprint 4.4)
 */

#ifndef LUMA_SYNONYMS_H
#define LUMA_SYNONYMS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Naming Styles
 *===========================================================================*/

/**
 * Naming style preferences
 * Different assemblers and documentation use different naming conventions
 */
typedef enum {
    SYN_STYLE_DEFAULT = 0,  /* Use canonical LUMA names */
    SYN_STYLE_APPLE,        /* Apple IIgs Technical Reference names */
    SYN_STYLE_ORCA,         /* ORCA/M assembler conventions */
    SYN_STYLE_MERLIN,       /* Merlin assembler conventions */
    SYN_STYLE_SHORT,        /* Shortest available names */
    SYN_STYLE_LONG,         /* Longest/most descriptive names */
    SYN_STYLE_CUSTOM,       /* User-defined preferences */
    SYN_STYLE_COUNT
} synonym_style_t;

/*===========================================================================
 * Synonym Categories
 *===========================================================================*/

/**
 * Synonym category for grouping
 */
typedef enum {
    SYN_CAT_HARDWARE = 0,   /* Hardware registers */
    SYN_CAT_SOFTSWITCH,     /* Apple II soft switches */
    SYN_CAT_TOOLBOX,        /* Toolbox call names */
    SYN_CAT_GSOS,           /* GS/OS call names */
    SYN_CAT_PRODOS,         /* ProDOS call names */
    SYN_CAT_ZEROPAGE,       /* Zero page locations */
    SYN_CAT_ROM,            /* ROM entry points */
    SYN_CAT_COUNT
} synonym_category_t;

/*===========================================================================
 * Synonym Entry Structure
 *===========================================================================*/

/**
 * Maximum synonyms per entry
 */
#define SYN_MAX_NAMES 6

/**
 * Synonym entry - groups related names
 */
typedef struct {
    uint32_t value;                     /* Address or call number */
    synonym_category_t category;        /* Category */
    const char *names[SYN_MAX_NAMES];   /* Synonyms (NULL-terminated list) */
    uint8_t preferred[SYN_STYLE_COUNT]; /* Index of preferred name per style */
} synonym_entry_t;

/**
 * Synonym match result
 */
typedef struct {
    const synonym_entry_t *entry;   /* Matched entry */
    const char *canonical;          /* Canonical (primary) name */
    const char *preferred;          /* Preferred name for current style */
    int match_index;                /* Index of matched name in entry */
} synonym_match_t;

/*===========================================================================
 * Initialization
 *===========================================================================*/

/**
 * Initialize synonym database
 */
void luma_synonyms_init(void);

/**
 * Shutdown synonym database
 */
void luma_synonyms_shutdown(void);

/*===========================================================================
 * Style Configuration
 *===========================================================================*/

/**
 * Set current naming style
 *
 * @param style Naming style to use
 */
void luma_synonyms_set_style(synonym_style_t style);

/**
 * Get current naming style
 */
synonym_style_t luma_synonyms_get_style(void);

/**
 * Get style name as string
 */
const char *luma_synonym_style_name(synonym_style_t style);

/*===========================================================================
 * Lookup Functions
 *===========================================================================*/

/**
 * Look up synonyms by value
 *
 * @param value Address or call number
 * @param category Category to search (or -1 for all)
 * @return Synonym entry or NULL
 */
const synonym_entry_t *luma_synonym_lookup(uint32_t value, int category);

/**
 * Look up synonyms by name
 *
 * @param name Name to search for (case-insensitive)
 * @param match Output: match result
 * @return true if found
 */
bool luma_synonym_lookup_name(const char *name, synonym_match_t *match);

/**
 * Get preferred name for value
 *
 * @param value Address or call number
 * @param category Category (-1 for auto)
 * @return Preferred name or NULL
 */
const char *luma_synonym_preferred(uint32_t value, int category);

/**
 * Get canonical (primary) name for value
 *
 * @param value Address or call number
 * @param category Category (-1 for auto)
 * @return Canonical name or NULL
 */
const char *luma_synonym_canonical(uint32_t value, int category);

/**
 * Check if a name is a synonym of another
 *
 * @param name1 First name
 * @param name2 Second name
 * @return true if they are synonyms
 */
bool luma_synonyms_are_equivalent(const char *name1, const char *name2);

/*===========================================================================
 * Name Conversion
 *===========================================================================*/

/**
 * Convert name to preferred style
 *
 * @param name Input name (any valid synonym)
 * @param buf Output buffer
 * @param buflen Buffer size
 * @return Pointer to buf with preferred name, or original if not found
 */
const char *luma_synonym_convert(const char *name, char *buf, size_t buflen);

/**
 * Get all synonyms for a name
 *
 * @param name Input name
 * @param names Output array of name pointers
 * @param max_names Maximum names to return
 * @return Number of synonyms found
 */
size_t luma_synonym_get_all(const char *name, const char **names, size_t max_names);

/*===========================================================================
 * Custom Preferences
 *===========================================================================*/

/**
 * Set custom preference for a value
 *
 * @param value Address or call number
 * @param preferred_name Name to use for this value
 * @return true if set successfully
 */
bool luma_synonym_set_preference(uint32_t value, const char *preferred_name);

/**
 * Clear custom preference for a value
 *
 * @param value Address or call number
 */
void luma_synonym_clear_preference(uint32_t value);

/**
 * Clear all custom preferences
 */
void luma_synonym_clear_all_preferences(void);

/*===========================================================================
 * Iteration
 *===========================================================================*/

/**
 * Callback for iterating synonyms
 */
typedef void (*synonym_callback_t)(const synonym_entry_t *entry, void *context);

/**
 * Iterate over all synonym entries
 */
void luma_synonyms_foreach(synonym_callback_t callback, void *context);

/**
 * Iterate over synonyms in a category
 */
void luma_synonyms_foreach_category(synonym_category_t cat,
                                     synonym_callback_t callback, void *context);

/*===========================================================================
 * Statistics
 *===========================================================================*/

/**
 * Get total number of synonym entries
 */
size_t luma_synonyms_count(void);

/**
 * Get number of entries per category
 *
 * @param counts Array of SYN_CAT_COUNT elements
 */
void luma_synonyms_category_counts(size_t counts[SYN_CAT_COUNT]);

/**
 * Get category name
 */
const char *luma_synonym_category_name(synonym_category_t cat);

#ifdef __cplusplus
}
#endif

#endif /* LUMA_SYNONYMS_H */
