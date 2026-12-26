/**
 * @file luma_equates.h
 * @brief LUMA System Equates Database for Apple IIgs
 *
 * Provides comprehensive system equates including:
 * - Zero page locations
 * - Text/graphics screen addresses
 * - ROM vectors and entry points
 * - GS/OS system page equates
 * - Hardware registers beyond I/O page
 * - DOC sound chip registers
 * - Firmware ROM equates
 *
 * Part of Rosetta v2 Phase 4: LUMA Database Port (Sprint 4.1)
 */

#ifndef LUMA_EQUATES_H
#define LUMA_EQUATES_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Equate Categories
 *===========================================================================*/

/**
 * Equate category classification
 */
typedef enum {
    EQ_CAT_ZEROPAGE = 0,    /* Zero page locations ($00-$FF) */
    EQ_CAT_STACK,           /* Stack page ($100-$1FF) */
    EQ_CAT_TEXT,            /* Text screen memory */
    EQ_CAT_LORES,           /* Lo-res graphics memory */
    EQ_CAT_HIRES,           /* Hi-res graphics memory */
    EQ_CAT_SHR,             /* Super hi-res graphics */
    EQ_CAT_HARDWARE,        /* Hardware registers (beyond I/O page) */
    EQ_CAT_DOC,             /* DOC (Ensoniq) sound chip */
    EQ_CAT_ROM,             /* ROM entry points and vectors */
    EQ_CAT_GSOS,            /* GS/OS system page equates */
    EQ_CAT_PRODOS,          /* ProDOS system areas */
    EQ_CAT_FIRMWARE,        /* Firmware ROM equates */
    EQ_CAT_VECTORS,         /* System vectors (NMI, IRQ, etc.) */
    EQ_CAT_BANKS,           /* Memory bank addresses */
    EQ_CAT_SLOTS,           /* Slot ROM addresses */
    EQ_CAT_MISC,            /* Miscellaneous equates */
    EQ_CAT_COUNT            /* Number of categories */
} equate_category_t;

/*===========================================================================
 * Equate Entry Structure
 *===========================================================================*/

/**
 * System equate entry
 */
typedef struct {
    uint32_t address;           /* Address value */
    const char *name;           /* Equate name */
    const char *description;    /* Description/purpose */
    equate_category_t category; /* Category classification */
    uint8_t size;               /* Size in bytes (1, 2, or 4) */
    bool is_pointer;            /* True if this is a pointer location */
} luma_equate_t;

/*===========================================================================
 * Initialization
 *===========================================================================*/

/**
 * Initialize LUMA equates database
 */
void luma_equates_init(void);

/**
 * Shutdown LUMA equates database
 */
void luma_equates_shutdown(void);

/*===========================================================================
 * Lookup Functions
 *===========================================================================*/

/**
 * Look up equate by address
 *
 * @param address Address to look up
 * @return Equate entry or NULL if not found
 */
const luma_equate_t *luma_equate_lookup(uint32_t address);

/**
 * Look up equate by name
 *
 * @param name Equate name (case-insensitive)
 * @return Address or 0xFFFFFFFF if not found
 */
uint32_t luma_equate_lookup_by_name(const char *name);

/**
 * Get equate name for address
 *
 * @param address Address to look up
 * @return Name or NULL if not found
 */
const char *luma_equate_name(uint32_t address);

/**
 * Get equate description for address
 *
 * @param address Address to look up
 * @return Description or NULL if not found
 */
const char *luma_equate_description(uint32_t address);

/*===========================================================================
 * Category Functions
 *===========================================================================*/

/**
 * Get category name as string
 *
 * @param category Category enum value
 * @return Category name string
 */
const char *luma_category_name(equate_category_t category);

/**
 * Get all equates in a category
 *
 * @param category Category to query
 * @param count Output: number of equates in category
 * @return Pointer to first equate in category (read-only array)
 */
const luma_equate_t *luma_equates_by_category(equate_category_t category,
                                               size_t *count);

/*===========================================================================
 * Iteration Functions
 *===========================================================================*/

/**
 * Callback for iterating over equates
 */
typedef void (*luma_equate_callback_t)(const luma_equate_t *eq, void *context);

/**
 * Iterate over all equates
 *
 * @param callback Function to call for each equate
 * @param context User context passed to callback
 */
void luma_equates_foreach(luma_equate_callback_t callback, void *context);

/**
 * Iterate over equates in a category
 *
 * @param category Category to iterate
 * @param callback Function to call for each equate
 * @param context User context passed to callback
 */
void luma_equates_foreach_category(equate_category_t category,
                                    luma_equate_callback_t callback,
                                    void *context);

/*===========================================================================
 * Statistics
 *===========================================================================*/

/**
 * Get total number of equates
 */
size_t luma_equates_count(void);

/**
 * Get number of equates in each category
 *
 * @param counts Array of EQ_CAT_COUNT elements to fill
 */
void luma_equates_category_counts(size_t counts[EQ_CAT_COUNT]);

/*===========================================================================
 * Address Range Queries
 *===========================================================================*/

/**
 * Find all equates in an address range
 *
 * @param start Start address (inclusive)
 * @param end End address (inclusive)
 * @param results Array to fill with matching equates
 * @param max_results Maximum number of results
 * @return Number of equates found
 */
size_t luma_equates_in_range(uint32_t start, uint32_t end,
                              const luma_equate_t **results,
                              size_t max_results);

#ifdef __cplusplus
}
#endif

#endif /* LUMA_EQUATES_H */
