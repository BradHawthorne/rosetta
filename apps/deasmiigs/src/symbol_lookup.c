/**
 * @file symbol_lookup.c
 * @brief Unified Symbol Lookup Implementation
 *
 * Provides unified lookup for IIgs Toolbox calls, GS/OS calls,
 * ProDOS MLI calls, hardware registers, and ROM entry points.
 *
 * Part of Rosetta v2 Phase 2: State Tracking & Symbol Lookup
 */

#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include "symbol_lookup.h"
#include "hw/io_patterns.h"
#include "luma_equates.h"
#include "luma_synonyms.h"

/*===========================================================================
 * External Database Declarations
 *===========================================================================*/

/* From toolbox_db.c */
extern const toolbox_call_t *toolbox_db_get_table(void);
extern size_t toolbox_db_get_count(void);
extern const char *toolbox_db_get_tool_name(uint16_t tool_num);

/* From gsos_db.c */
extern const gsos_call_t *gsos_db_get_table(void);
extern size_t gsos_db_get_count(void);
extern const prodos_call_t *prodos_db_get_table(void);
extern size_t prodos_db_get_count(void);

/*===========================================================================
 * Static State
 *===========================================================================*/

static bool symbol_lookup_initialized = false;

/* Cached symbol info for queries.
 * WARNING: Non-reentrant — returned pointer is invalidated by the next call.
 * Callers must consume the result before calling symbol_lookup() again. */
static symbol_info_t cached_symbol;

/*===========================================================================
 * Symbol Type Names
 *===========================================================================*/

static const char *symbol_type_names[] = {
    "unknown",
    "toolbox",
    "gsos",
    "prodos",
    "hardware",
    "rom",
    "user",
    "luma"
};

/*===========================================================================
 * Initialization
 *===========================================================================*/

void symbol_lookup_init(void) {
    if (!symbol_lookup_initialized) {
        io_patterns_init();
        luma_equates_init();
        luma_synonyms_init();
        symbol_lookup_initialized = true;
    }
}

void symbol_lookup_shutdown(void) {
    if (symbol_lookup_initialized) {
        io_patterns_shutdown();
        luma_equates_shutdown();
        luma_synonyms_shutdown();
        symbol_lookup_initialized = false;
    }
}

/*===========================================================================
 * Helper: Case-insensitive string comparison
 *===========================================================================*/

static int strcasecmp_local(const char *s1, const char *s2) {
    while (*s1 && *s2) {
        int c1 = tolower((unsigned char)*s1);
        int c2 = tolower((unsigned char)*s2);
        if (c1 != c2) return c1 - c2;
        s1++;
        s2++;
    }
    return tolower((unsigned char)*s1) - tolower((unsigned char)*s2);
}

/*===========================================================================
 * Unified Lookup
 *===========================================================================*/

const symbol_info_t *symbol_lookup(uint32_t value, uint32_t context_addr) {
    (void)context_addr;  /* Reserved for future disambiguation */

    /* Try hardware first for I/O addresses */
    if ((value & 0xFFFF) >= 0xC000 && (value & 0xFFFF) <= 0xC0FF) {
        const symbol_info_t *hw = symbol_lookup_hardware((uint16_t)value);
        if (hw) return hw;
    }

    /* Try toolbox (16-bit call numbers) */
    if (value <= 0xFFFF) {
        const toolbox_call_t *tb = symbol_lookup_toolbox((uint16_t)value);
        if (tb) {
            cached_symbol.name = tb->name;
            cached_symbol.description = tb->description;
            cached_symbol.type = SYM_LOOKUP_TOOLBOX;
            cached_symbol.value = value;
            cached_symbol.tool_num = tb->tool_num;
            cached_symbol.func_num = tb->func_num;
            cached_symbol.param_bytes = tb->param_bytes;
            cached_symbol.returns_value = tb->returns_value;
            return &cached_symbol;
        }
    }

    /* Try GS/OS */
    if ((value & 0xFF00) == 0x2000) {
        const gsos_call_t *gs = symbol_lookup_gsos((uint16_t)value);
        if (gs) {
            cached_symbol.name = gs->name;
            cached_symbol.description = gs->description;
            cached_symbol.type = SYM_LOOKUP_GSOS;
            cached_symbol.value = value;
            cached_symbol.tool_num = 0;
            cached_symbol.func_num = gs->call_num;
            cached_symbol.param_bytes = 0;
            cached_symbol.returns_value = false;
            return &cached_symbol;
        }
    }

    /* Try ProDOS */
    if (value <= 0xFF) {
        const prodos_call_t *pd = symbol_lookup_prodos((uint8_t)value);
        if (pd) {
            cached_symbol.name = pd->name;
            cached_symbol.description = pd->description;
            cached_symbol.type = SYM_LOOKUP_PRODOS;
            cached_symbol.value = value;
            cached_symbol.tool_num = 0;
            cached_symbol.func_num = pd->call_num;
            cached_symbol.param_bytes = pd->param_count;
            cached_symbol.returns_value = false;
            return &cached_symbol;
        }
    }

    /* Try ROM entry points */
    const symbol_info_t *rom = symbol_lookup_rom(value);
    if (rom) return rom;

    /* Try system equates (LUMA) */
    const symbol_info_t *eq = symbol_lookup_equate(value);
    if (eq) return eq;

    return NULL;
}

uint32_t symbol_lookup_by_name(const char *name, sym_lookup_type_t *type) {
    if (!name) return 0;

    /* Try toolbox */
    uint16_t tb = symbol_lookup_toolbox_by_name(name);
    if (tb != 0) {
        if (type) *type = SYM_LOOKUP_TOOLBOX;
        return tb;
    }

    /* Try GS/OS */
    uint16_t gs = symbol_lookup_gsos_by_name(name);
    if (gs != 0) {
        if (type) *type = SYM_LOOKUP_GSOS;
        return gs;
    }

    /* Try ProDOS */
    uint8_t pd = symbol_lookup_prodos_by_name(name);
    if (pd != 0) {
        if (type) *type = SYM_LOOKUP_PRODOS;
        return pd;
    }

    /* Try hardware via io_patterns */
    const io_reg_entry_t *hw = io_patterns_lookup_by_name(name);
    if (hw) {
        if (type) *type = SYM_LOOKUP_HARDWARE;
        return hw->addr;
    }

    /* Try system equates (LUMA) */
    uint32_t eq_addr = symbol_lookup_equate_by_name(name);
    if (eq_addr != 0xFFFFFFFF) {
        if (type) *type = SYM_LOOKUP_LUMA;
        return eq_addr;
    }

    if (type) *type = SYM_LOOKUP_UNKNOWN;
    return 0;
}

/*===========================================================================
 * Toolbox Lookup
 *===========================================================================*/

const toolbox_call_t *symbol_lookup_toolbox(uint16_t call_num) {
    /* Internal format: call_num = (tool_set_num << 8) | func_num */
    uint16_t tool = (call_num >> 8) & 0xFF;
    uint16_t func = call_num & 0xFF;
    return symbol_lookup_toolbox_func(tool, func);
}

const toolbox_call_t *symbol_lookup_toolbox_func(uint16_t tool_num, uint16_t func_num) {
    const toolbox_call_t *table = toolbox_db_get_table();

    for (size_t i = 0; table[i].name != NULL; i++) {
        if (table[i].tool_num == tool_num && table[i].func_num == func_num) {
            return &table[i];
        }
    }
    return NULL;
}

const char *symbol_toolbox_name(uint16_t call_num) {
    const toolbox_call_t *tb = symbol_lookup_toolbox(call_num);
    return tb ? tb->name : NULL;
}

const char *symbol_tool_name(uint16_t tool_num) {
    return toolbox_db_get_tool_name(tool_num);
}

uint16_t symbol_lookup_toolbox_by_name(const char *name) {
    if (!name) return 0;

    const toolbox_call_t *table = toolbox_db_get_table();

    for (size_t i = 0; table[i].name != NULL; i++) {
        if (strcasecmp_local(table[i].name, name) == 0) {
            return (table[i].tool_num << 8) | table[i].func_num;
        }
    }
    return 0;
}

/*===========================================================================
 * GS/OS Lookup
 *===========================================================================*/

const gsos_call_t *symbol_lookup_gsos(uint16_t call_num) {
    const gsos_call_t *table = gsos_db_get_table();

    for (size_t i = 0; table[i].name != NULL; i++) {
        if (table[i].call_num == call_num) {
            return &table[i];
        }
    }
    return NULL;
}

const char *symbol_gsos_name(uint16_t call_num) {
    const gsos_call_t *gs = symbol_lookup_gsos(call_num);
    return gs ? gs->name : NULL;
}

uint16_t symbol_lookup_gsos_by_name(const char *name) {
    if (!name) return 0;

    const gsos_call_t *table = gsos_db_get_table();

    for (size_t i = 0; table[i].name != NULL; i++) {
        if (strcasecmp_local(table[i].name, name) == 0) {
            return table[i].call_num;
        }
    }

    /* Ledger DSM-12.  The table now carries the canonical class-1 spellings from
     * data/sigdb.tsv -- `OpenGS`, `CreateGS` -- where it used to carry the
     * ProDOS-16 style `Open`, `Create`.  Both name the same call, and a caller
     * that has one spelling should not have to know which one this table holds,
     * so try again with the suffix added or removed.  Matching one way only
     * would have made this fix a silent API break for anyone passing `Open`. */
    size_t len = strlen(name);
    char alt[80];
    if (len >= 2 && (name[len-2] == 'G' || name[len-2] == 'g') &&
                    (name[len-1] == 'S' || name[len-1] == 's')) {
        if (len - 2 < sizeof(alt)) {
            memcpy(alt, name, len - 2);
            alt[len - 2] = '\0';
        } else {
            return 0;
        }
    } else if (len + 3 <= sizeof(alt)) {
        memcpy(alt, name, len);
        alt[len] = 'G'; alt[len+1] = 'S'; alt[len+2] = '\0';
    } else {
        return 0;
    }
    for (size_t i = 0; table[i].name != NULL; i++) {
        if (strcasecmp_local(table[i].name, alt) == 0) {
            return table[i].call_num;
        }
    }
    return 0;
}

/*===========================================================================
 * ProDOS Lookup
 *===========================================================================*/

const prodos_call_t *symbol_lookup_prodos(uint8_t call_num) {
    const prodos_call_t *table = prodos_db_get_table();

    for (size_t i = 0; table[i].name != NULL; i++) {
        if (table[i].call_num == call_num) {
            return &table[i];
        }
    }
    return NULL;
}

const char *symbol_prodos_name(uint8_t call_num) {
    const prodos_call_t *pd = symbol_lookup_prodos(call_num);
    return pd ? pd->name : NULL;
}

uint8_t symbol_lookup_prodos_by_name(const char *name) {
    if (!name) return 0;

    const prodos_call_t *table = prodos_db_get_table();

    for (size_t i = 0; table[i].name != NULL; i++) {
        if (strcasecmp_local(table[i].name, name) == 0) {
            return table[i].call_num;
        }
    }
    return 0;
}

/*===========================================================================
 * Hardware Lookup
 *===========================================================================*/

const symbol_info_t *symbol_lookup_hardware(uint16_t addr) {
    const io_reg_entry_t *entry = io_patterns_lookup(addr);
    if (!entry) return NULL;

    cached_symbol.name = entry->name;
    cached_symbol.description = entry->description;
    cached_symbol.type = SYM_LOOKUP_HARDWARE;
    cached_symbol.value = addr;
    cached_symbol.tool_num = 0;
    cached_symbol.func_num = 0;
    cached_symbol.param_bytes = 0;
    cached_symbol.returns_value = false;

    return &cached_symbol;
}

const char *symbol_hardware_name(uint16_t addr) {
    return io_patterns_get_name(addr);
}

/**
 * Sprint 2.2: Read/write differentiated register names
 * Apple II softswitches often have different meanings for read vs write
 */
static const struct {
    uint16_t addr;
    const char *read_name;
    const char *write_name;
} rw_diff_registers[] = {
    /* $C000: Read = keyboard data, Write = 80STORE off */
    {0xC000, "KBD",        "80STORECLR"},
    /* $C002-$C005: Memory banking - typically write-only but can be read */
    {0xC002, "RDMAINRAM",  "SETMAINRAM"},
    {0xC003, "RDCARDRAM",  "SETCARDRAM"},
    {0xC004, "WRMAINRAM",  "SETWRMAIN"},
    {0xC005, "WRCARDRAM",  "SETWRCARD"},
    /* $C010: Keyboard strobe - same for both but different purpose */
    {0xC010, "KBDSTRB",    "CLRKBD"},
    /* End marker */
    {0, NULL, NULL}
};

const char *symbol_hardware_name_ex(uint16_t addr, bool is_write,
                                     char *buf, size_t buflen) {
    /* Check for slot I/O ($C080-$C0FF) - format as Sn_$xx */
    if (addr >= 0xC080 && addr <= 0xC0FF) {
        int slot = (addr >> 4) & 0x07;
        uint8_t offset = addr & 0x0F;

        /* Language card has special names, don't use slot format */
        if (slot == 0 && addr <= 0xC08F) {
            /* Use normal lookup for language card */
            const char *name = io_patterns_get_name(addr);
            if (name) return name;
        }

        /* Check if we have a known name for this slot address */
        const io_reg_entry_t *entry = io_patterns_lookup(addr);
        if (entry && entry->name) {
            /* Has specific name - check read/write differentiation */
            io_access_t access = entry->access;

            /* If register is read-only and we're writing, or vice versa */
            if ((access & IO_ACCESS_RW) != IO_ACCESS_RW) {
                if (is_write && !(access & IO_ACCESS_WRITE)) {
                    /* Writing to read-only register - indicate with suffix */
                    if (buf && buflen > 0) {
                        snprintf(buf, buflen, "%s_WR", entry->name);
                        return buf;
                    }
                }
                if (!is_write && !(access & IO_ACCESS_READ)) {
                    /* Reading from write-only register - indicate with suffix */
                    if (buf && buflen > 0) {
                        snprintf(buf, buflen, "%s_RD", entry->name);
                        return buf;
                    }
                }
            }
            return entry->name;
        }

        /* Unknown slot address - format as Sn_xx (no $ to avoid assembler confusion) */
        if (buf && buflen > 0) {
            snprintf(buf, buflen, "S%d_x%02X", slot, offset);
            return buf;
        }
        return NULL;
    }

    /* Check read/write differentiated registers */
    for (int i = 0; rw_diff_registers[i].addr != 0; i++) {
        if (rw_diff_registers[i].addr == addr) {
            return is_write ? rw_diff_registers[i].write_name
                           : rw_diff_registers[i].read_name;
        }
    }

    /* Check if register has different access semantics */
    const io_reg_entry_t *entry = io_patterns_lookup(addr);
    if (entry) {
        /* If register is marked as having different read/write behavior,
         * prefix with RD/WR for clarity */
        if ((entry->access & IO_ACCESS_RW) == IO_ACCESS_RW &&
            (entry->access & IO_ACCESS_STROBE)) {
            /* Strobe registers typically toggle on any access */
            return entry->name;
        }

        if ((entry->access & IO_ACCESS_READ) && !(entry->access & IO_ACCESS_WRITE)) {
            /* Read-only register */
            if (is_write && buf && buflen > 0) {
                snprintf(buf, buflen, "WR_%s", entry->name);
                return buf;
            }
        }

        if ((entry->access & IO_ACCESS_WRITE) && !(entry->access & IO_ACCESS_READ)) {
            /* Write-only register */
            if (!is_write && buf && buflen > 0) {
                snprintf(buf, buflen, "RD_%s", entry->name);
                return buf;
            }
        }

        return entry->name;
    }

    /* Ledger DSM-07.  This used to format the address as "$C02A" and return it
     * AS A NAME.  Every caller treats the return value as a symbol: the operand
     * path substitutes it (harmless -- "$C02A" is a valid hex literal) but
     * `lookup_equate_name` also calls `track_equate()` with it, so the emitted
     * source acquired a definition line reading
     *
     *     $C02A    EQU  $C02A
     *
     * which does not assemble.  33 addresses in $C000-$C07F are still absent
     * from hw/io_patterns.c -- $C041, $C078-$C07F and others are real IIgs
     * registers -- so this is not a rare path.
     *
     * Returning NULL is what the callers already expect for "no name": each
     * one tests the result and falls through to a plain `$%02X` / `$%04X`
     * operand.  A hex literal in the operand is correct AND round-trips; a
     * fabricated symbol is neither. */
    (void)buf; (void)buflen;
    return NULL;
}

/*===========================================================================
 * ROM Lookup
 *===========================================================================*/

/* Known ROM entry points and vectors */
static const struct {
    uint32_t addr;
    const char *name;
    const char *description;
} rom_entries[] = {
    /* IIgs Toolbox and OS dispatchers */
    {0xE10000, "_ToolDispatch", "Toolbox dispatcher entry point"},
    {0xE100A8, "_GSOSDispatch", "GS/OS dispatcher entry point"},
    {0xE100B0, "_GSOSStack", "GS/OS stack-based call entry"},
    {0xE10184, "_IntSource", "Interrupt source handler"},
    {0xE10180, "_BreakVector", "Break vector handler"},
    {0xE10100, "_UserTool", "User tool dispatcher"},
    {0xE10004, "_ToolBootInit", "Tool bootstrap initialization"},
    {0xE10008, "_ToolStartUp", "Tool startup entry"},
    {0xE1000C, "_ToolShutDown", "Tool shutdown entry"},
    {0xE10010, "_ToolVersion", "Tool version query"},
    {0xE10014, "_ToolReset", "Tool reset entry"},
    {0xE10018, "_ToolStatus", "Tool status query"},

    /* IIgs ROM routines */
    {0xFB0000, "_TextDraw", "Text drawing ROM"},
    {0xFC0000, "_SHRDraw", "SHR drawing ROM"},
    {0xFE0000, "_QuickDraw", "QuickDraw ROM entry"},
    {0xFA0000, "_MessageCenter", "Message center ROM"},

    /* ProDOS entry points */
    {0x00BF00, "_MLIEntry", "ProDOS MLI entry point"},
    {0x00BF03, "_MLIParam", "ProDOS MLI parameter area"},
    {0x00BF30, "_DateTime", "ProDOS date/time location"},

    /* 65816 native mode vectors (bank $00) */
    {0x00FFE4, "COP_VEC_N", "COP vector (native mode)"},
    {0x00FFE6, "BRK_VEC_N", "BRK vector (native mode)"},
    {0x00FFE8, "ABORT_VEC_N", "ABORT vector (native mode)"},
    {0x00FFEA, "NMI_VEC_N", "NMI vector (native mode)"},
    {0x00FFEE, "IRQ_VEC_N", "IRQ vector (native mode)"},

    /* 65816 emulation mode vectors (bank $00) */
    {0x00FFF4, "COP_VEC_E", "COP vector (emulation mode)"},
    {0x00FFF8, "ABORT_VEC_E", "ABORT vector (emulation mode)"},
    {0x00FFFA, "NMI_VEC", "NMI vector (emulation mode)"},
    {0x00FFFC, "RESET_VEC", "RESET vector"},
    {0x00FFFE, "IRQ_VEC", "IRQ/BRK vector (emulation mode)"},

    /* IIgs-specific vectors */
    {0xE10010, "TOOL_VEC", "Tool dispatch vector"},
    {0xE1009C, "GSOS_VEC", "GS/OS dispatch vector"},

    /* Apple II ROM routines */
    {0x00FCA8, "WAIT", "Apple II delay routine"},
    {0x00FDED, "COUT", "Character output routine"},
    {0x00FD0C, "RDKEY", "Read keyboard routine"},
    {0x00FC58, "HOME", "Clear screen and home cursor"},
    {0x00FE89, "SETKBD", "Set keyboard input"},
    {0x00FE93, "SETVID", "Set video output"},
    {0x00F800, "PLOT", "Lo-res plot routine"},
    {0x00F864, "HLINE", "Horizontal line routine"},
    {0x00F828, "VLINE", "Vertical line routine"},
    {0x00F871, "CLRSCR", "Clear lo-res screen"},
    {0x00FA62, "SETCOL", "Set lo-res color"},

    /* Monitor entry points */
    {0x00FF65, "MON_ENTRY", "Monitor entry point"},
    {0x00FF69, "MONZ", "Monitor entry (Z flag set)"},
    {0x00FF70, "GETLNZ", "Get line with zero-length check"},
    {0x00FACD, "BELL", "Bell character output"},

    {0, NULL, NULL}
};

const symbol_info_t *symbol_lookup_rom(uint32_t addr) {
    for (size_t i = 0; rom_entries[i].name != NULL; i++) {
        if (rom_entries[i].addr == addr) {
            cached_symbol.name = rom_entries[i].name;
            cached_symbol.description = rom_entries[i].description;
            cached_symbol.type = SYM_LOOKUP_ROM;
            cached_symbol.value = addr;
            cached_symbol.tool_num = 0;
            cached_symbol.func_num = 0;
            cached_symbol.param_bytes = 0;
            cached_symbol.returns_value = false;
            return &cached_symbol;
        }
    }
    return NULL;
}

/*===========================================================================
 * ROM Vector Lookup (for disasm_internal.h compatibility)
 *===========================================================================*/

const char* lookup_rom_vector(uint32_t addr) {
    for (size_t i = 0; rom_entries[i].name != NULL; i++) {
        if (rom_entries[i].addr == addr) {
            return rom_entries[i].name;
        }
    }
    return NULL;
}

const char* lookup_rom_description(uint32_t addr) {
    for (size_t i = 0; rom_entries[i].name != NULL; i++) {
        if (rom_entries[i].addr == addr) {
            return rom_entries[i].description;
        }
    }
    return NULL;
}

/*===========================================================================
 * Equate Lookup (Sprint 4.1)
 *===========================================================================*/

const symbol_info_t *symbol_lookup_equate(uint32_t addr) {
    const luma_equate_t *eq = luma_equate_lookup(addr);
    if (!eq) return NULL;

    cached_symbol.name = eq->name;
    cached_symbol.description = eq->description;
    cached_symbol.type = SYM_LOOKUP_LUMA;
    cached_symbol.value = eq->address;
    cached_symbol.tool_num = 0;
    cached_symbol.func_num = 0;
    cached_symbol.param_bytes = eq->size;
    cached_symbol.returns_value = eq->is_pointer;

    return &cached_symbol;
}

const char *symbol_equate_name(uint32_t addr) {
    return luma_equate_name(addr);
}

uint32_t symbol_lookup_equate_by_name(const char *name) {
    return luma_equate_lookup_by_name(name);
}

/*===========================================================================
 * Statistics
 *===========================================================================*/

void symbol_get_stats(int *toolbox, int *gsos, int *prodos, int *hardware, int *equates) {
    if (toolbox) *toolbox = (int)toolbox_db_get_count();
    if (gsos) *gsos = (int)gsos_db_get_count();
    if (prodos) *prodos = (int)prodos_db_get_count();
    if (hardware) *hardware = (int)io_patterns_count();
    if (equates) *equates = (int)luma_equates_count();
}

size_t symbol_get_total_count(void) {
    return toolbox_db_get_count() +
           gsos_db_get_count() +
           prodos_db_get_count() +
           io_patterns_count() +
           luma_equates_count();
}

/*===========================================================================
 * Formatting Functions
 *===========================================================================*/

int symbol_format_toolbox(uint16_t call_num, char *buf, size_t buflen, bool verbose) {
    if (!buf || buflen == 0) return 0;

    const toolbox_call_t *tb = symbol_lookup_toolbox(call_num);
    if (!tb) {
        return snprintf(buf, buflen, "_Tool_%04X", call_num);
    }

    if (verbose && tb->description) {
        return snprintf(buf, buflen, "%s  ; %s (%s)",
                       tb->name, tb->description, tb->tool_name);
    }

    return snprintf(buf, buflen, "%s", tb->name);
}

int symbol_format_gsos(uint16_t call_num, char *buf, size_t buflen, bool verbose) {
    if (!buf || buflen == 0) return 0;

    const gsos_call_t *gs = symbol_lookup_gsos(call_num);
    if (!gs) {
        return snprintf(buf, buflen, "_GS_%04X", call_num);
    }

    if (verbose && gs->description) {
        return snprintf(buf, buflen, "%s  ; %s", gs->name, gs->description);
    }

    return snprintf(buf, buflen, "%s", gs->name);
}

const char *symbol_type_name(sym_lookup_type_t type) {
    if (type >= 0 && type < sizeof(symbol_type_names) / sizeof(symbol_type_names[0])) {
        return symbol_type_names[type];
    }
    return "unknown";
}

/*===========================================================================
 * Iteration Functions
 *===========================================================================*/

void symbol_foreach_toolbox(symbol_callback_t callback, void *context) {
    if (!callback) return;

    const toolbox_call_t *table = toolbox_db_get_table();

    for (size_t i = 0; table[i].name != NULL; i++) {
        cached_symbol.name = table[i].name;
        cached_symbol.description = table[i].description;
        cached_symbol.type = SYM_LOOKUP_TOOLBOX;
        cached_symbol.value = (table[i].tool_num << 8) | table[i].func_num;
        cached_symbol.tool_num = table[i].tool_num;
        cached_symbol.func_num = table[i].func_num;
        cached_symbol.param_bytes = table[i].param_bytes;
        cached_symbol.returns_value = table[i].returns_value;

        callback(&cached_symbol, context);
    }
}

void symbol_foreach_gsos(symbol_callback_t callback, void *context) {
    if (!callback) return;

    const gsos_call_t *table = gsos_db_get_table();

    for (size_t i = 0; table[i].name != NULL; i++) {
        cached_symbol.name = table[i].name;
        cached_symbol.description = table[i].description;
        cached_symbol.type = SYM_LOOKUP_GSOS;
        cached_symbol.value = table[i].call_num;
        cached_symbol.tool_num = 0;
        cached_symbol.func_num = table[i].call_num;
        cached_symbol.param_bytes = 0;
        cached_symbol.returns_value = false;

        callback(&cached_symbol, context);
    }
}

/* Helper for iterating over equates */
static void symbol_equate_foreach_adapter(const luma_equate_t *eq, void *ctx) {
    struct { symbol_callback_t cb; void *user_ctx; } *adapter = ctx;

    cached_symbol.name = eq->name;
    cached_symbol.description = eq->description;
    cached_symbol.type = SYM_LOOKUP_LUMA;
    cached_symbol.value = eq->address;
    cached_symbol.tool_num = 0;
    cached_symbol.func_num = 0;
    cached_symbol.param_bytes = eq->size;
    cached_symbol.returns_value = eq->is_pointer;

    adapter->cb(&cached_symbol, adapter->user_ctx);
}

void symbol_foreach_type(sym_lookup_type_t type, symbol_callback_t callback, void *context) {
    if (!callback) return;

    switch (type) {
        case SYM_LOOKUP_TOOLBOX:
            symbol_foreach_toolbox(callback, context);
            break;

        case SYM_LOOKUP_GSOS:
            symbol_foreach_gsos(callback, context);
            break;

        case SYM_LOOKUP_PRODOS: {
            const prodos_call_t *table = prodos_db_get_table();
            for (size_t i = 0; table[i].name != NULL; i++) {
                cached_symbol.name = table[i].name;
                cached_symbol.description = table[i].description;
                cached_symbol.type = SYM_LOOKUP_PRODOS;
                cached_symbol.value = table[i].call_num;
                cached_symbol.tool_num = 0;
                cached_symbol.func_num = table[i].call_num;
                cached_symbol.param_bytes = table[i].param_count;
                cached_symbol.returns_value = false;
                callback(&cached_symbol, context);
            }
            break;
        }

        case SYM_LOOKUP_HARDWARE: {
            size_t count = io_patterns_count();
            for (size_t i = 0; i < count; i++) {
                const io_reg_entry_t *entry = io_patterns_get_by_index(i);
                if (entry) {
                    cached_symbol.name = entry->name;
                    cached_symbol.description = entry->description;
                    cached_symbol.type = SYM_LOOKUP_HARDWARE;
                    cached_symbol.value = entry->addr;
                    cached_symbol.tool_num = 0;
                    cached_symbol.func_num = 0;
                    cached_symbol.param_bytes = 0;
                    cached_symbol.returns_value = false;
                    callback(&cached_symbol, context);
                }
            }
            break;
        }

        case SYM_LOOKUP_ROM: {
            for (size_t i = 0; rom_entries[i].name != NULL; i++) {
                cached_symbol.name = rom_entries[i].name;
                cached_symbol.description = rom_entries[i].description;
                cached_symbol.type = SYM_LOOKUP_ROM;
                cached_symbol.value = rom_entries[i].addr;
                cached_symbol.tool_num = 0;
                cached_symbol.func_num = 0;
                cached_symbol.param_bytes = 0;
                cached_symbol.returns_value = false;
                callback(&cached_symbol, context);
            }
            break;
        }

        case SYM_LOOKUP_LUMA: {
            /* Iterate over LUMA equates using the foreach function */
            struct { symbol_callback_t cb; void *user_ctx; } adapter = { callback, context };
            luma_equates_foreach(symbol_equate_foreach_adapter, &adapter);
            break;
        }

        default:
            break;
    }
}
