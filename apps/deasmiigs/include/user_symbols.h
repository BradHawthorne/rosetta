/**
 * @file user_symbols.h
 * @brief User Symbol Database for Apple IIgs Disassembler
 *
 * Provides a user-defined symbol database for custom labels, function names,
 * variables, and comments during disassembly.
 *
 * Part of Rosetta v2 Phase 3: Annotation Engine & User Symbols
 */

#ifndef USER_SYMBOLS_H
#define USER_SYMBOLS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Symbol Types
 *===========================================================================*/

/**
 * User symbol type classification
 */
typedef enum {
    USYM_UNKNOWN = 0,       /* Unknown/unclassified */
    USYM_FUNCTION,          /* Function entry point */
    USYM_LABEL,             /* Code label (jump target) */
    USYM_VARIABLE,          /* Variable (RAM location) */
    USYM_CONSTANT,          /* Named constant */
    USYM_DATA,              /* Data block */
    USYM_STRING,            /* String data */
    USYM_COMMENT            /* Comment only (no symbol) */
} usym_type_t;

/*===========================================================================
 * Symbol Entry
 *===========================================================================*/

/**
 * Maximum lengths for symbol fields
 */
#define USYM_NAME_MAX       64
#define USYM_COMMENT_MAX    256

/**
 * User symbol entry
 */
typedef struct {
    uint32_t address;               /* Symbol address */
    uint8_t bank;                   /* Bank number (for disambiguation) */
    char name[USYM_NAME_MAX];       /* Symbol name */
    char comment[USYM_COMMENT_MAX]; /* Optional comment */
    usym_type_t type;               /* Symbol type */
    uint16_t size;                  /* Size in bytes (for data/string) */
    bool modified;                  /* Modified since load */
    bool auto_generated;            /* Auto-generated vs user-defined */
} user_symbol_t;

/*===========================================================================
 * Symbol Database
 *===========================================================================*/

/**
 * User symbol database
 */
typedef struct {
    user_symbol_t *symbols;         /* Array of symbols */
    size_t count;                   /* Number of symbols */
    size_t capacity;                /* Allocated capacity */
    char filename[256];             /* Source filename */
    bool dirty;                     /* Unsaved changes */
} user_symbol_db_t;

/*===========================================================================
 * Database Lifecycle
 *===========================================================================*/

/**
 * Initialize a user symbol database
 *
 * @param db Database to initialize
 * @return true on success
 */
bool usym_db_init(user_symbol_db_t *db);

/**
 * Free a user symbol database
 *
 * @param db Database to free
 */
void usym_db_free(user_symbol_db_t *db);

/**
 * Clear all symbols from database
 *
 * @param db Database to clear
 */
void usym_db_clear(user_symbol_db_t *db);

/*===========================================================================
 * Symbol Management
 *===========================================================================*/

/**
 * Add or update a symbol
 *
 * If a symbol already exists at the address/bank, it is updated.
 *
 * @param db Database
 * @param addr Symbol address
 * @param bank Bank number
 * @param name Symbol name
 * @param type Symbol type
 * @return Pointer to symbol, or NULL on error
 */
user_symbol_t *usym_add(user_symbol_db_t *db, uint32_t addr, uint8_t bank,
                        const char *name, usym_type_t type);

/**
 * Remove a symbol
 *
 * @param db Database
 * @param addr Symbol address
 * @param bank Bank number
 * @return true if symbol was removed
 */
bool usym_remove(user_symbol_db_t *db, uint32_t addr, uint8_t bank);

/**
 * Find symbol by address
 *
 * @param db Database
 * @param addr Symbol address
 * @param bank Bank number
 * @return Symbol or NULL if not found
 */
user_symbol_t *usym_find_by_addr(user_symbol_db_t *db, uint32_t addr, uint8_t bank);

/**
 * Find symbol by address (const version)
 *
 * @param db Database
 * @param addr Symbol address
 * @param bank Bank number
 * @return Symbol or NULL if not found
 */
const user_symbol_t *usym_find_by_addr_const(const user_symbol_db_t *db,
                                              uint32_t addr, uint8_t bank);

/**
 * Find symbol by name
 *
 * @param db Database
 * @param name Symbol name (case-insensitive)
 * @return Symbol or NULL if not found
 */
user_symbol_t *usym_find_by_name(user_symbol_db_t *db, const char *name);

/**
 * Find symbol by name (const version)
 *
 * @param db Database
 * @param name Symbol name (case-insensitive)
 * @return Symbol or NULL if not found
 */
const user_symbol_t *usym_find_by_name_const(const user_symbol_db_t *db,
                                              const char *name);

/*===========================================================================
 * Convenience Functions
 *===========================================================================*/

/**
 * Get symbol name for address
 *
 * @param db Database
 * @param addr Symbol address
 * @param bank Bank number
 * @return Symbol name or NULL if not found
 */
const char *usym_get_name(const user_symbol_db_t *db, uint32_t addr, uint8_t bank);

/**
 * Check if symbol exists
 *
 * @param db Database
 * @param addr Symbol address
 * @param bank Bank number
 * @return true if symbol exists
 */
bool usym_has_symbol(const user_symbol_db_t *db, uint32_t addr, uint8_t bank);

/**
 * Set symbol comment
 *
 * @param sym Symbol to update
 * @param comment Comment text
 * @return true on success
 */
bool usym_set_comment(user_symbol_t *sym, const char *comment);

/**
 * Set symbol size
 *
 * @param sym Symbol to update
 * @param size Size in bytes
 * @return true on success
 */
bool usym_set_size(user_symbol_t *sym, uint16_t size);

/**
 * Get symbol count
 *
 * @param db Database
 * @return Number of symbols
 */
size_t usym_count(const user_symbol_db_t *db);

/*===========================================================================
 * Persistence
 *===========================================================================*/

/**
 * Load symbols from file
 *
 * File format is a simple text format:
 * ; comment lines start with semicolon
 * address bank name type [size] [; comment]
 *
 * @param db Database to load into
 * @param filename File to load
 * @return true on success
 */
bool usym_load(user_symbol_db_t *db, const char *filename);

/**
 * Save symbols to file
 *
 * @param db Database to save
 * @param filename File to save to (NULL uses db->filename)
 * @return true on success
 */
bool usym_save(const user_symbol_db_t *db, const char *filename);

/**
 * Export symbols as assembly equates
 *
 * @param db Database to export
 * @param fp File to write to
 * @return true on success
 */
bool usym_export_asm(const user_symbol_db_t *db, FILE *fp);

/**
 * Load symbols from JSON file
 *
 * JSON format:
 * {
 *   "symbols": [
 *     {"address": "0x4001", "name": "DrawSprite", "type": "function",
 *      "bank": 0, "size": 32, "comment": "Draws a sprite at (X,Y)"}
 *   ]
 * }
 *
 * @param db Database to load into
 * @param filename JSON file to load
 * @return true on success
 */
bool usym_load_json(user_symbol_db_t *db, const char *filename);

/**
 * Save symbols to JSON file
 *
 * @param db Database to save
 * @param filename JSON file to write
 * @return true on success
 */
bool usym_save_json(const user_symbol_db_t *db, const char *filename);

/**
 * Import symbols from assembly file
 *
 * Parses lines of the form:
 * SYMBOL = $ADDR
 * SYMBOL EQU $ADDR
 *
 * @param db Database to import into
 * @param fp File to read
 * @return Number of symbols imported
 */
int usym_import_asm(user_symbol_db_t *db, FILE *fp);

/*===========================================================================
 * Validation
 *===========================================================================*/

/**
 * Check if name is a valid symbol name
 *
 * Valid names:
 * - Start with letter or underscore
 * - Contain letters, digits, underscores
 * - Not empty, not too long
 *
 * @param name Name to validate
 * @return true if valid
 */
bool usym_is_valid_name(const char *name);

/**
 * Sanitize a name for use as a symbol
 *
 * Invalid characters are replaced with underscores.
 *
 * @param input Input name
 * @param output Output buffer
 * @param outlen Output buffer size
 */
void usym_sanitize_name(const char *input, char *output, size_t outlen);

/**
 * Generate a unique symbol name
 *
 * Creates a name like "LOC_1234" or "FN_1234" based on type and address.
 *
 * @param addr Address
 * @param type Symbol type
 * @param buf Output buffer
 * @param buflen Buffer size
 * @return Characters written
 */
int usym_generate_name(uint32_t addr, usym_type_t type, char *buf, size_t buflen);

/*===========================================================================
 * Type Names
 *===========================================================================*/

/**
 * Get string name for symbol type
 *
 * @param type Symbol type
 * @return Type name string
 */
const char *usym_type_name(usym_type_t type);

/**
 * Parse type name to enum
 *
 * @param name Type name string
 * @return Symbol type or USYM_UNKNOWN
 */
usym_type_t usym_type_parse(const char *name);

/*===========================================================================
 * Iteration
 *===========================================================================*/

/**
 * Callback for symbol iteration
 */
typedef void (*usym_callback_t)(const user_symbol_t *sym, void *context);

/**
 * Iterate over all symbols
 *
 * @param db Database
 * @param callback Callback function
 * @param context User context
 */
void usym_foreach(const user_symbol_db_t *db, usym_callback_t callback, void *context);

/**
 * Iterate over symbols of a specific type
 *
 * @param db Database
 * @param type Symbol type to filter
 * @param callback Callback function
 * @param context User context
 */
void usym_foreach_type(const user_symbol_db_t *db, usym_type_t type,
                       usym_callback_t callback, void *context);

/**
 * Iterate over symbols in address range
 *
 * @param db Database
 * @param start_addr Start address (inclusive)
 * @param end_addr End address (inclusive)
 * @param callback Callback function
 * @param context User context
 */
void usym_foreach_range(const user_symbol_db_t *db, uint32_t start_addr,
                        uint32_t end_addr, usym_callback_t callback, void *context);

#ifdef __cplusplus
}
#endif

#endif /* USER_SYMBOLS_H */
