/**
 * @file symbol_lookup.h
 * @brief Unified Symbol Lookup for Apple IIgs
 *
 * Provides a unified interface for looking up IIgs Toolbox calls,
 * GS/OS calls, ProDOS MLI calls, hardware registers, and ROM entry points.
 *
 * Part of Rosetta v2 Phase 2: State Tracking & Symbol Lookup
 */

#ifndef SYMBOL_LOOKUP_H
#define SYMBOL_LOOKUP_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Symbol Types
 *===========================================================================*/

/**
 * Symbol lookup type classification (renamed to avoid conflict with lib65816)
 */
typedef enum {
    SYM_LOOKUP_UNKNOWN = 0,     /* Unknown/unclassified */
    SYM_LOOKUP_TOOLBOX,         /* IIgs Toolbox call */
    SYM_LOOKUP_GSOS,            /* GS/OS call */
    SYM_LOOKUP_PRODOS,          /* ProDOS MLI call */
    SYM_LOOKUP_HARDWARE,        /* Hardware register */
    SYM_LOOKUP_ROM,             /* ROM entry point */
    SYM_LOOKUP_USER,            /* User-defined symbol */
    SYM_LOOKUP_LUMA             /* System equate (LUMA) */
} sym_lookup_type_t;

/*===========================================================================
 * Symbol Information
 *===========================================================================*/

/**
 * Symbol information structure
 */
typedef struct {
    const char *name;           /* Symbol name (e.g., "NewHandle") */
    const char *description;    /* What it does */
    sym_lookup_type_t type;         /* Symbol type */
    uint32_t value;             /* Address or call number */
    uint16_t tool_num;          /* Tool number (for toolbox, 1-255) */
    uint16_t func_num;          /* Function number (for toolbox) */
    uint8_t param_bytes;        /* Stack parameter bytes */
    bool returns_value;         /* Returns value on stack */
} symbol_info_t;

/*===========================================================================
 * Toolbox Call Entry
 *===========================================================================*/

/**
 * IIgs Toolbox call database entry
 */
typedef struct {
    uint16_t tool_num;          /* Tool number (1-255) */
    uint16_t func_num;          /* Function number (0-255) */
    const char *name;           /* Function name */
    const char *tool_name;      /* Tool name (e.g., "Memory Manager") */
    const char *description;    /* What it does */
    uint8_t param_bytes;        /* Stack parameter bytes pushed */
    uint8_t result_bytes;       /* Stack result bytes returned */
    bool returns_value;         /* Has return value */
} toolbox_call_t;

/*===========================================================================
 * GS/OS Call Entry
 *===========================================================================*/

/**
 * GS/OS system call database entry
 */
typedef struct {
    uint16_t call_num;          /* GS/OS call number ($20xx) */
    const char *name;           /* Call name (e.g., "Open") */
    const char *description;    /* What it does */
    uint8_t min_pcount;         /* Minimum parameter count */
    bool class1;                /* Class 1 call (uses inline pBlock) */
} gsos_call_t;

/*===========================================================================
 * ProDOS Call Entry
 *===========================================================================*/

/**
 * ProDOS MLI call database entry
 */
typedef struct {
    uint8_t call_num;           /* ProDOS call number */
    const char *name;           /* Call name (e.g., "OPEN") */
    const char *description;    /* What it does */
    uint8_t param_count;        /* Number of parameters in block */
} prodos_call_t;

/*===========================================================================
 * Initialization
 *===========================================================================*/

/**
 * Initialize symbol lookup system
 */
void symbol_lookup_init(void);

/**
 * Shutdown symbol lookup system
 */
void symbol_lookup_shutdown(void);

/*===========================================================================
 * Unified Lookup Functions
 *===========================================================================*/

/**
 * Look up any symbol by value
 *
 * @param value The value to look up (address or call number)
 * @param context_addr Context address for disambiguation
 * @return Symbol info or NULL if not found
 */
const symbol_info_t *symbol_lookup(uint32_t value, uint32_t context_addr);

/**
 * Look up symbol by name
 *
 * @param name Symbol name (case-insensitive)
 * @param type Output: symbol type if found
 * @return Value/address or 0 if not found
 */
uint32_t symbol_lookup_by_name(const char *name, sym_lookup_type_t *type);

/*===========================================================================
 * Toolbox Lookup Functions
 *===========================================================================*/

/**
 * Look up toolbox call by combined number
 *
 * @param call_num Combined tool/function number ((tool << 8) | func)
 * @return Toolbox call info or NULL
 */
const toolbox_call_t *symbol_lookup_toolbox(uint16_t call_num);

/**
 * Look up toolbox call by tool and function numbers
 *
 * @param tool_num Tool number (1-255)
 * @param func_num Function number
 * @return Toolbox call info or NULL
 */
const toolbox_call_t *symbol_lookup_toolbox_func(uint16_t tool_num, uint16_t func_num);

/**
 * Get toolbox call name
 *
 * @param call_num Combined tool/function number
 * @return Call name or NULL
 */
const char *symbol_toolbox_name(uint16_t call_num);

/**
 * Get tool name for tool number
 *
 * @param tool_num Tool number (1-255)
 * @return Tool name or NULL
 */
const char *symbol_tool_name(uint16_t tool_num);

/**
 * Look up toolbox call by name
 *
 * @param name Function name (case-insensitive)
 * @return Combined call number or 0 if not found
 */
uint16_t symbol_lookup_toolbox_by_name(const char *name);

/*===========================================================================
 * GS/OS Lookup Functions
 *===========================================================================*/

/**
 * Look up GS/OS call by number
 *
 * @param call_num GS/OS call number (e.g., $2010 for Open)
 * @return GS/OS call info or NULL
 */
const gsos_call_t *symbol_lookup_gsos(uint16_t call_num);

/**
 * Get GS/OS call name
 *
 * @param call_num GS/OS call number
 * @return Call name or NULL
 */
const char *symbol_gsos_name(uint16_t call_num);

/**
 * Look up GS/OS call by name
 *
 * @param name Call name (case-insensitive)
 * @return Call number or 0 if not found
 */
uint16_t symbol_lookup_gsos_by_name(const char *name);

/*===========================================================================
 * ProDOS Lookup Functions
 *===========================================================================*/

/**
 * Look up ProDOS MLI call by number
 *
 * @param call_num ProDOS call number
 * @return ProDOS call info or NULL
 */
const prodos_call_t *symbol_lookup_prodos(uint8_t call_num);

/**
 * Get ProDOS call name
 *
 * @param call_num ProDOS call number
 * @return Call name or NULL
 */
const char *symbol_prodos_name(uint8_t call_num);

/**
 * Look up ProDOS call by name
 *
 * @param name Call name (case-insensitive)
 * @return Call number or 0 if not found
 */
uint8_t symbol_lookup_prodos_by_name(const char *name);

/*===========================================================================
 * Hardware Lookup Functions
 *===========================================================================*/

/**
 * Look up hardware register symbol
 *
 * @param addr Hardware register address
 * @return Symbol info or NULL
 */
const symbol_info_t *symbol_lookup_hardware(uint16_t addr);

/**
 * Get hardware register name
 *
 * @param addr Hardware register address
 * @return Register name or NULL
 */
const char *symbol_hardware_name(uint16_t addr);

/**
 * Get hardware register name with read/write context (Sprint 2.2)
 *
 * Many Apple II softswitches have different meanings for read vs write.
 * This function returns context-appropriate names:
 * - $C000: Read = "KBD", Write = "80STORECLR"
 * - $C010: Read = "KBDSTRB", Write = "KBDSTRB"
 * - Slot I/O: Returns "Sn_$xx" format for slot-specific addresses
 *
 * @param addr Hardware register address
 * @param is_write true for write access, false for read
 * @param buf Output buffer for formatted name (optional, can be NULL)
 * @param buflen Buffer size
 * @return Static string or formatted buffer content
 */
const char *symbol_hardware_name_ex(uint16_t addr, bool is_write,
                                     char *buf, size_t buflen);

/*===========================================================================
 * ROM Lookup Functions
 *===========================================================================*/

/**
 * Look up ROM entry point
 *
 * @param addr ROM address
 * @return Symbol info or NULL
 */
const symbol_info_t *symbol_lookup_rom(uint32_t addr);

/*===========================================================================
 * Equate Lookup Functions (Sprint 4.1)
 *===========================================================================*/

/**
 * Look up system equate by address
 *
 * @param addr Address to look up
 * @return Symbol info or NULL
 */
const symbol_info_t *symbol_lookup_equate(uint32_t addr);

/**
 * Get equate name for address
 *
 * @param addr Address to look up
 * @return Equate name or NULL
 */
const char *symbol_equate_name(uint32_t addr);

/**
 * Look up equate by name
 *
 * @param name Equate name (case-insensitive)
 * @return Address or 0xFFFFFFFF if not found
 */
uint32_t symbol_lookup_equate_by_name(const char *name);

/*===========================================================================
 * Statistics
 *===========================================================================*/

/**
 * Get database statistics
 *
 * @param toolbox Output: number of toolbox entries
 * @param gsos Output: number of GS/OS entries
 * @param prodos Output: number of ProDOS entries
 * @param hardware Output: number of hardware entries
 * @param equates Output: number of equate entries (can be NULL)
 */
void symbol_get_stats(int *toolbox, int *gsos, int *prodos, int *hardware, int *equates);

/**
 * Get total number of symbols
 */
size_t symbol_get_total_count(void);

/*===========================================================================
 * Formatting Functions
 *===========================================================================*/

/**
 * Format toolbox call for display
 *
 * @param call_num Combined call number
 * @param buf Output buffer
 * @param buflen Buffer size
 * @param verbose Include description
 * @return Characters written
 */
int symbol_format_toolbox(uint16_t call_num, char *buf, size_t buflen, bool verbose);

/**
 * Format GS/OS call for display
 *
 * @param call_num GS/OS call number
 * @param buf Output buffer
 * @param buflen Buffer size
 * @param verbose Include description
 * @return Characters written
 */
int symbol_format_gsos(uint16_t call_num, char *buf, size_t buflen, bool verbose);

/**
 * Format symbol type as string
 */
const char *symbol_type_name(sym_lookup_type_t type);

/*===========================================================================
 * Iteration Functions
 *===========================================================================*/

/**
 * Callback for iterating over symbols
 */
typedef void (*symbol_callback_t)(const symbol_info_t *sym, void *context);

/**
 * Iterate over all toolbox calls
 */
void symbol_foreach_toolbox(symbol_callback_t callback, void *context);

/**
 * Iterate over all GS/OS calls
 */
void symbol_foreach_gsos(symbol_callback_t callback, void *context);

/**
 * Iterate over all symbols of a type
 */
void symbol_foreach_type(sym_lookup_type_t type, symbol_callback_t callback, void *context);

#ifdef __cplusplus
}
#endif

#endif /* SYMBOL_LOOKUP_H */
