/**
 * @file lib65816_symbols.h
 * @brief Symbol Table Management - Unified for All Tools
 *
 * This is the SINGLE SOURCE OF TRUTH for symbol table handling.
 * Used by:
 * - asmiigs (symbol definition during assembly)
 * - linkiigs (symbol resolution during linking)
 * - deasmiigs (symbol lookup during decompilation)
 *
 * Features:
 * - Hash table with configurable size
 * - Case-sensitive or case-insensitive lookup
 * - Local/global scope support
 * - Forward reference tracking
 * - Symbol type classification
 */

#ifndef LIB65816_SYMBOLS_H
#define LIB65816_SYMBOLS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Symbol Types
 *===========================================================================*/

typedef enum {
    SYM_UNDEFINED = 0,   /* Symbol referenced but not defined */
    SYM_LABEL,           /* Code label */
    SYM_EQUATE,          /* EQU constant */
    SYM_SET,             /* SET variable (can be redefined) */
    SYM_MACRO,           /* Macro name */
    SYM_EXTERNAL,        /* External reference (IMPORT) */
    SYM_ENTRY,           /* Entry point (EXPORT) */
    SYM_PROC,            /* Procedure name */
    SYM_LOCAL,           /* Local label (scope-limited) */
    SYM_PRIVATE,         /* Private label (~prefix) */
    SYM_SEGMENT,         /* Segment name */
} symbol_type_t;

/*===========================================================================
 * Symbol Flags
 *===========================================================================*/

typedef enum {
    SYMF_NONE       = 0x00,
    SYMF_DEFINED    = 0x01,  /* Symbol has been defined */
    SYMF_REFERENCED = 0x02,  /* Symbol has been referenced */
    SYMF_EXPORTED   = 0x04,  /* Symbol is exported (global) */
    SYMF_IMPORTED   = 0x08,  /* Symbol is imported (external) */
    SYMF_ABSOLUTE   = 0x10,  /* Absolute value (not relocatable) */
    SYMF_FORWARD    = 0x20,  /* Forward reference (not yet resolved) */
    SYMF_MULTIDEF   = 0x40,  /* Multiple definitions (error) */
    SYMF_WEAK       = 0x80,  /* Weak definition: a later real definition
                              * REPLACES it silently (MPW record-field
                              * bare equates vs same-named code labels) */

    /* Register width the assembler was tracking when this label was DEFINED.
     * Recorded so a JSR/JSL reaching it from a different width can be flagged:
     * a routine written below a `SEP #$30` assembles its immediates 8-bit even
     * when it is only ever entered 16-bit, which silently emits a short operand
     * and swallows the following opcode. Purely diagnostic -- nothing in code
     * generation reads these. */
    /* A duplicate definition that ACTUALLY CONFLICTS -- a different value, or
     * the same value from a different site. SYMF_MULTIDEF alone is not that
     * signal: a multi-pass assembler re-evaluates every EQU each pass and sets
     * SYMF_MULTIDEF on the benign re-definition too, so scanning for it reports
     * hundreds of false positives on a perfectly correct build. The warning
     * text has always distinguished the two; this makes the distinction
     * available to callers instead of only to stderr. */
    SYMF_MULTIDEF_REAL = 0x800,

    /* Definition produced by an ORCA/M DSECT dummy-layout declaration.
     * A DSECT member is an absolute offset and may intentionally replace a
     * generic EQUATE imported earlier (GS/OS FSTs specialize the common VCR
     * and FCR layouts this way).  The flag makes that otherwise surprising
     * last-definition rule explicit and inspectable. */
    SYMF_DSECT      = 0x1000,
    SYMF_DATA       = 0x2000, /* Real storage/data symbol (not a code label). */
    SYMF_OVERLAY    = 0x4000, /* Intentionally replaced an earlier declaration. */
    SYMF_PROC_LOCAL = 0x8000, /* Plain label whose authoritative identity is PROC-scoped. */
    /* asmiigs ASM-77: an MPW PROC/FUNC module name without EXPORT.  Written
     * as a GLOBAL with the private flag, in a KIND $4000 segment: the name is
     * known to its own object file only (linkiigs LNK-26). */
    SYMF_FILE_PRIVATE = 0x10000,
    /* asmiigs ASM-77: an EXPORT/GLOBAL directive named this symbol, so it is
     * linker-public whatever opened its module. */
    SYMF_EXPORT_DECL  = 0x20000,
    /* asmiigs ASM-151: `name EQU const` inside a RECORD whose operand does
     * not depend on the record's location (`fSetMask equ 7`): a constant,
     * not a field, so an instance of the record does not offset it. */
    SYMF_RECORD_CONST = 0x40000,
    /* asmiigs ASM-152 follow-up: a label defined inside a data record
     * (`Record.name`), as opposed to a typed import's field view of the
     * same name.  Only these are in the record's own scope. */
    SYMF_DATA_MEMBER  = 0x80000,
    /* asmiigs ASM-154: defined inside `PROC temporg ADDR`, at a fixed address.
     * Exported as a constant (GEQU Value), never segment-relative. */
    SYMF_TEMPORG      = 0x100000,

    SYMF_DEF_WIDTH  = 0x100, /* the two flags below are meaningful */
    SYMF_DEF_M16    = 0x200, /* defined with a 16-bit accumulator (M=0) */
    SYMF_DEF_X16    = 0x400, /* defined with 16-bit index registers (X=0) */
} symbol_flags_t;

/*===========================================================================
 * Symbol Structure
 *===========================================================================*/

typedef struct symbol {
    char            *name;       /* Symbol name (heap allocated) */
    uint32_t         value;      /* Symbol value */
    symbol_type_t    type;       /* Symbol type */
    symbol_flags_t   flags;      /* Symbol flags */
    uint16_t         segment;    /* Segment number (0 = current) */
    uint32_t         line;       /* Line number where defined */
    const char      *file;       /* File where defined */
    struct symbol   *next;       /* Hash chain link */
    void            *user_data;  /* User-defined data */
    char            *ext_base;   /* Owned.  asmiigs ASM-70: the import this
                                  * name is an offset from (`Y equ X+2`, a typed
                                  * IMPORT's fields); NULL otherwise. */
    int8_t           net_bases;  /* asmiigs ASM-74: how many relocatable bases
                                  * a relocatable EQU's operand nets to
                                  * (`K equ A3-A1-A2` is -1); 0 = one, as a
                                  * label. */
} symbol_t;

/*===========================================================================
 * Symbol Table Structure
 *===========================================================================*/

/* Iteration 53: L1 cache for recent symbol lookups */
#define SYMTAB_L1_CACHE_SIZE 8

typedef struct {
    symbol_t      **buckets;       /* Hash buckets */
    size_t          bucket_count;  /* Number of buckets */
    size_t          symbol_count;  /* Total symbols */
    bool            case_sensitive;/* Case-sensitive lookup */
    char           *current_scope; /* Current local scope */
    size_t          scope_id;      /* Unique scope identifier */
    /* Iteration 53: L1 cache for hot symbol lookups */
    symbol_t       *l1_cache[SYMTAB_L1_CACHE_SIZE];  /* Recent lookups */
    uint32_t        l1_hash[SYMTAB_L1_CACHE_SIZE];   /* Hash of cached names */
    /* Ledger ASM-194: told when an EQU is redefined by an EQU from a different
     * source site, so the caller can apply its dialect's rule. */
    void          (*redef_hook)(void *user, const symbol_t *first, const char *name,
                                const char *file, uint32_t line, uint32_t value,
                                int kind);
    void           *redef_user;
} symbol_table_t;

/* Ledger ASM-194: kinds passed to the redefinition hook. */
#define SYMTAB_REDEF_EQU_CONFLICT 0  /* an EQU redefined by an EQU of another value (first kept) */
#define SYMTAB_REDEF_SAME_EQU     1  /* a second EQU of the same absolute value (merged)        */

/**
 * @brief Install a redefinition hook (ledger ASM-194).  When set, the table
 *        calls it when an EQU is redefined by an EQU from a different source
 *        site (instead of printing its own MULTIDEF warning); the first
 *        definition is still the one kept.  Other redefinitions still warn.
 */
void symtab_set_redef_hook(symbol_table_t *table,
                           void (*hook)(void *user, const symbol_t *first, const char *name,
                                        const char *file, uint32_t line, uint32_t value,
                                        int kind),
                           void *user);

/*===========================================================================
 * Symbol Table Functions
 *===========================================================================*/

/**
 * @brief Create a new symbol table
 * @param bucket_count Number of hash buckets (0 for default 1024)
 * @param case_sensitive True for case-sensitive names
 * @return New symbol table, or NULL on error
 */
symbol_table_t* symtab_create(size_t bucket_count, bool case_sensitive);

/**
 * @brief Free a symbol table
 * @param table The symbol table to free
 */
void symtab_free(symbol_table_t *table);

/**
 * @brief Clear all symbols from a table
 * @param table The symbol table
 */
void symtab_clear(symbol_table_t *table);

/* Ledger ASM-28: remove every symbol of one type, returning how many went.
 * Used to drop SYM_SET (assembly-time `SETA`/`SETC` variables) at the start of
 * each source walk -- they are per-pass state, and one that a macro advances
 * otherwise keeps counting across the layout-settle walks and the layout can
 * never converge. */
size_t symtab_remove_by_type(symbol_table_t *table, symbol_type_t type);

/**
 * @brief Set case sensitivity mode
 * @param table The symbol table
 * @param case_sensitive True for case-sensitive lookups
 */
void symtab_set_case_sensitive(symbol_table_t *table, bool case_sensitive);

/*===========================================================================
 * Symbol Definition Functions
 *===========================================================================*/

/**
 * @brief Define a symbol
 * @param table The symbol table
 * @param name Symbol name
 * @param value Symbol value
 * @param type Symbol type
 * @param flags Symbol flags
 * @return Pointer to symbol, or NULL on error
 *
 * If symbol already exists:
 * - If type is SYM_SET, updates value
 * - If SYMF_FORWARD is set, resolves forward reference
 * - Otherwise, sets SYMF_MULTIDEF flag and returns existing symbol
 */
symbol_t* symtab_define(symbol_table_t *table, const char *name,
                        uint32_t value, symbol_type_t type, symbol_flags_t flags);

/**
 * @brief Define a symbol with file/line info
 * @param table The symbol table
 * @param name Symbol name
 * @param value Symbol value
 * @param type Symbol type
 * @param flags Symbol flags
 * @param file Source file name
 * @param line Source line number
 * @return Pointer to symbol, or NULL on error
 */
symbol_t* symtab_define_at(symbol_table_t *table, const char *name,
                           uint32_t value, symbol_type_t type, symbol_flags_t flags,
                           const char *file, uint32_t line);

/**
 * @brief Add a forward reference (undefined symbol)
 * @param table The symbol table
 * @param name Symbol name
 * @return Pointer to symbol (with SYMF_FORWARD set)
 */
symbol_t* symtab_forward_ref(symbol_table_t *table, const char *name);

/*===========================================================================
 * Symbol Lookup Functions
 *===========================================================================*/

/**
 * @brief Look up a symbol by name
 * @param table The symbol table
 * @param name Symbol name
 * @return Pointer to symbol, or NULL if not found
 */
symbol_t* symtab_lookup(symbol_table_t *table, const char *name);

/**
 * @brief Check if a symbol is defined
 * @param table The symbol table
 * @param name Symbol name
 * @return true if symbol exists and is defined
 */
bool symtab_is_defined(symbol_table_t *table, const char *name);

/**
 * @brief Get symbol value (with forward reference handling)
 * @param table The symbol table
 * @param name Symbol name
 * @param out_value Receives the value
 * @return true if symbol is defined, false if undefined/forward
 */
bool symtab_get_value(symbol_table_t *table, const char *name, uint32_t *out_value);

/*===========================================================================
 * Reverse Lookup (by value/address)
 *===========================================================================*/

/**
 * @brief Find a symbol by its value (reverse lookup)
 * @param table The symbol table
 * @param value The value to search for
 * @return Symbol if found, NULL otherwise
 *
 * Note: This is O(n) as it scans all symbols. For frequent lookups,
 * consider building a separate address-to-symbol index.
 */
symbol_t* symtab_find_by_value(symbol_table_t *table, uint32_t value);

/**
 * @brief Get symbol name by value (convenience wrapper)
 * @param table The symbol table
 * @param value The value to search for
 * @return Symbol name if found, NULL otherwise
 */
const char* symtab_name_for_value(symbol_table_t *table, uint32_t value);

/*===========================================================================
 * Iteration and Export
 *===========================================================================*/

/**
 * @brief Callback for symbol iteration
 * @param sym The symbol
 * @param user_data User-provided context
 * @return true to continue, false to stop
 */
typedef bool (*symtab_callback_t)(symbol_t *sym, void *user_data);

/**
 * @brief Iterate over all symbols
 * @param table The symbol table
 * @param callback Callback function
 * @param user_data User-provided context
 */
void symtab_iterate(symbol_table_t *table, symtab_callback_t callback, void *user_data);

/**
 * @brief Get all undefined (forward reference) symbols
 * @param table The symbol table
 * @param out_symbols Array to fill
 * @param max_count Maximum symbols to return
 * @return Number of undefined symbols
 */
size_t symtab_get_undefined(symbol_table_t *table, symbol_t **out_symbols, size_t max_count);

/**
 * @brief Get all exported symbols
 * @param table The symbol table
 * @param out_symbols Array to fill
 * @param max_count Maximum symbols to return
 * @return Number of exported symbols
 */
size_t symtab_get_exports(symbol_table_t *table, symbol_t **out_symbols, size_t max_count);

#ifdef __cplusplus
}
#endif

#endif /* LIB65816_SYMBOLS_H */
