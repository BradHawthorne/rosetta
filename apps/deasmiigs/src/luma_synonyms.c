/**
 * @file luma_synonyms.c
 * @brief LUMA Synonym Database Implementation
 *
 * Provides alternate names for hardware registers and system symbols.
 *
 * Part of Rosetta v2 Phase 4: LUMA Database Port (Sprint 4.4)
 */

#include "luma_synonyms.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* Platform compatibility */
#ifdef _MSC_VER
#define strcasecmp _stricmp
#else
#include <strings.h>  /* strcasecmp on POSIX */
#endif

/*===========================================================================
 * Constants
 *===========================================================================*/

/* Style index shortcuts */
#define S_DEF   0   /* SYN_STYLE_DEFAULT */
#define S_APPLE 1   /* SYN_STYLE_APPLE */
#define S_ORCA  2   /* SYN_STYLE_ORCA */
#define S_MERL  3   /* SYN_STYLE_MERLIN */
#define S_SHORT 4   /* SYN_STYLE_SHORT */
#define S_LONG  5   /* SYN_STYLE_LONG */

/*===========================================================================
 * Synonym Database - Hardware Registers
 *===========================================================================*/

static const synonym_entry_t hw_synonyms[] = {
    /* Keyboard */
    { 0xC000, SYN_CAT_SOFTSWITCH,
      { "KBD", "KEYBOARD", "KEYBD", "KEY", NULL },
      { 0, 1, 0, 0, 3, 1 } },  /* Default=KBD, Apple=KEYBOARD, Short=KEY, Long=KEYBOARD */

    { 0xC010, SYN_CAT_SOFTSWITCH,
      { "KBDSTRB", "KEYSTROBE", "KBSTROBE", "STROBE", NULL },
      { 0, 1, 0, 0, 3, 1 } },

    /* Video mode switches */
    { 0xC050, SYN_CAT_SOFTSWITCH,
      { "TXTCLR", "TEXTOFF", "GRAPHICS", "GR", NULL },
      { 0, 1, 0, 3, 3, 2 } },

    { 0xC051, SYN_CAT_SOFTSWITCH,
      { "TXTSET", "TEXTON", "TEXT", "TXT", NULL },
      { 0, 1, 0, 3, 3, 1 } },

    { 0xC052, SYN_CAT_SOFTSWITCH,
      { "MIXCLR", "MIXEDOFF", "FULLSCR", "FULL", NULL },
      { 0, 1, 2, 3, 3, 1 } },

    { 0xC053, SYN_CAT_SOFTSWITCH,
      { "MIXSET", "MIXEDON", "MIXED", "MIX", NULL },
      { 0, 1, 2, 3, 3, 1 } },

    { 0xC054, SYN_CAT_SOFTSWITCH,
      { "LOWSCR", "PAGE1", "PG1", "TXTPAGE1", NULL },
      { 0, 1, 0, 2, 2, 3 } },

    { 0xC055, SYN_CAT_SOFTSWITCH,
      { "HISCR", "PAGE2", "PG2", "TXTPAGE2", NULL },
      { 0, 1, 0, 2, 2, 3 } },

    { 0xC056, SYN_CAT_SOFTSWITCH,
      { "LORES", "LORESOFF", "HIRES", "HGR", NULL },
      { 0, 0, 2, 3, 3, 1 } },

    { 0xC057, SYN_CAT_SOFTSWITCH,
      { "HIRES", "HIRESON", "HGRMODE", "HGR", NULL },
      { 0, 1, 0, 3, 3, 2 } },

    /* Speaker */
    { 0xC030, SYN_CAT_SOFTSWITCH,
      { "SPKR", "SPEAKER", "CLICK", "SPK", NULL },
      { 0, 1, 0, 3, 3, 1 } },

    /* IIgs specific video */
    { 0xC029, SYN_CAT_HARDWARE,
      { "NEWVIDEO", "VGC", "VIDEOCTRL", "NEWVID", NULL },
      { 0, 0, 1, 3, 3, 2 } },

    { 0xC034, SYN_CAT_HARDWARE,
      { "BORDERCOLOR", "BORDER", "BORDCLR", "BORD", NULL },
      { 0, 0, 0, 3, 3, 0 } },

    { 0xC035, SYN_CAT_HARDWARE,
      { "SHADOW", "SHADOWREG", "SHAD", NULL },
      { 0, 1, 0, 2, 2, 1 } },

    /* ADB */
    { 0xC026, SYN_CAT_HARDWARE,
      { "ADBDATA", "ADB_DATA", "ADBDAT", NULL },
      { 0, 1, 0, 2, 2, 1 } },

    { 0xC027, SYN_CAT_HARDWARE,
      { "ADBSTAT", "ADB_STAT", "ADBSTATUS", "ADB_STATUS", NULL },
      { 0, 1, 0, 3, 0, 3 } },

    /* Ensoniq DOC */
    { 0xC03C, SYN_CAT_HARDWARE,
      { "SOUNDCTL", "SOUND_CTL", "SNDCTL", "DOC_CTL", NULL },
      { 0, 1, 0, 3, 2, 1 } },

    { 0xC03D, SYN_CAT_HARDWARE,
      { "SOUNDDATA", "SOUND_DATA", "SNDDATA", "DOC_DATA", NULL },
      { 0, 1, 0, 3, 2, 1 } },

    { 0xC03E, SYN_CAT_HARDWARE,
      { "SOUNDADRL", "SOUND_ADDRL", "SNDADRL", "DOC_ADRL", NULL },
      { 0, 1, 0, 3, 2, 1 } },

    { 0xC03F, SYN_CAT_HARDWARE,
      { "SOUNDADRH", "SOUND_ADDRH", "SNDADRH", "DOC_ADRH", NULL },
      { 0, 1, 0, 3, 2, 1 } },

    /* Disk */
    { 0xC0E8, SYN_CAT_HARDWARE,
      { "MOTOROFF", "DRVROFF", "DSKOFF", NULL },
      { 0, 0, 1, 2, 2, 1 } },

    { 0xC0E9, SYN_CAT_HARDWARE,
      { "MOTORON", "DRVRON", "DSKON", NULL },
      { 0, 0, 1, 2, 2, 1 } },

    { 0xC0EA, SYN_CAT_HARDWARE,
      { "DRIVSEL1", "DRV1SEL", "DRIVE1", "DRV1", NULL },
      { 0, 0, 0, 3, 3, 2 } },

    { 0xC0EB, SYN_CAT_HARDWARE,
      { "DRIVSEL2", "DRV2SEL", "DRIVE2", "DRV2", NULL },
      { 0, 0, 0, 3, 3, 2 } },

    /* State register */
    { 0xC068, SYN_CAT_HARDWARE,
      { "STATEREG", "STATE", "SYSSTATE", NULL },
      { 0, 0, 1, 1, 1, 2 } },

    /* Memory management */
    { 0xC073, SYN_CAT_HARDWARE,
      { "BANKSEL", "BANK", "RAMBANK", "BNKSEL", NULL },
      { 0, 0, 2, 3, 1, 2 } },

    /* Interrupts */
    { 0xC023, SYN_CAT_HARDWARE,
      { "VGCINT", "VGC_INT", "VIDEOINT", "VBLINT", NULL },
      { 0, 1, 0, 3, 0, 2 } },

    { 0xC041, SYN_CAT_HARDWARE,
      { "INTEN", "INTENA", "INTENABLE", NULL },
      { 0, 1, 0, 2, 0, 2 } },

    { 0xC046, SYN_CAT_HARDWARE,
      { "INTFLAG", "INTFLAGS", "INTSTAT", NULL },
      { 0, 1, 0, 2, 0, 1 } },

    /* Clock */
    { 0xC033, SYN_CAT_HARDWARE,
      { "CLOCKDATA", "CLOCK_DATA", "CLKDATA", "CLK", NULL },
      { 0, 1, 0, 3, 3, 1 } },

    { 0xC032, SYN_CAT_HARDWARE,
      { "CLOCKCTL", "CLOCK_CTL", "CLKCTL", NULL },
      { 0, 1, 0, 2, 2, 1 } },

    /* 80-column switches */
    { 0xC00C, SYN_CAT_SOFTSWITCH,
      { "80COLOFF", "CLR80COL", "COL40", "40COL", NULL },
      { 0, 1, 0, 3, 3, 1 } },

    { 0xC00D, SYN_CAT_SOFTSWITCH,
      { "80COLON", "SET80COL", "COL80", "80COL", NULL },
      { 0, 1, 0, 3, 3, 1 } },

    /* ROM/RAM switches */
    { 0xC081, SYN_CAT_SOFTSWITCH,
      { "ROMIN", "RDROM", "ROM", NULL },
      { 0, 1, 0, 2, 2, 1 } },

    { 0xC083, SYN_CAT_SOFTSWITCH,
      { "LCBANK2", "RAMWRT", "RAM", "BANK2", NULL },
      { 0, 1, 2, 3, 2, 1 } },

    /* Terminator */
    { 0, 0, { NULL }, { 0 } }
};

/*===========================================================================
 * Synonym Database - Zero Page
 *===========================================================================*/

static const synonym_entry_t zp_synonyms[] = {
    { 0x00, SYN_CAT_ZEROPAGE,
      { "WNDLFT", "WINDOWLEFT", "WLEFT", NULL },
      { 0, 1, 0, 2, 2, 1 } },

    { 0x01, SYN_CAT_ZEROPAGE,
      { "WNDWDTH", "WINDOWWIDTH", "WWIDTH", "WWID", NULL },
      { 0, 1, 0, 3, 3, 1 } },

    { 0x20, SYN_CAT_ZEROPAGE,
      { "WNDTOP", "WINDOWTOP", "WTOP", NULL },
      { 0, 1, 0, 2, 2, 1 } },

    { 0x21, SYN_CAT_ZEROPAGE,
      { "WNDBTM", "WINDOWBTM", "WBTM", "WBOT", NULL },
      { 0, 1, 0, 3, 3, 1 } },

    { 0x22, SYN_CAT_ZEROPAGE,
      { "CH", "CURSORH", "CURH", "CURX", NULL },
      { 0, 1, 0, 3, 0, 1 } },

    { 0x25, SYN_CAT_ZEROPAGE,
      { "CV", "CURSORV", "CURV", "CURY", NULL },
      { 0, 1, 0, 3, 0, 1 } },

    { 0x24, SYN_CAT_ZEROPAGE,
      { "BARONE", "BAS", "BASHLO", NULL },
      { 0, 0, 1, 2, 0, 1 } },

    { 0x28, SYN_CAT_ZEROPAGE,
      { "BASL", "BASLO", "BAS", NULL },
      { 0, 1, 0, 2, 2, 1 } },

    { 0x29, SYN_CAT_ZEROPAGE,
      { "BASH", "BASHI", NULL },
      { 0, 1, 0, 1, 0, 1 } },

    { 0x33, SYN_CAT_ZEROPAGE,
      { "PROMPT", "PROMPTCHAR", "PRMPT", NULL },
      { 0, 1, 0, 2, 2, 1 } },

    /* Terminator */
    { 0, 0, { NULL }, { 0 } }
};

/*===========================================================================
 * Synonym Database - Toolbox Calls
 *===========================================================================*/

static const synonym_entry_t toolbox_synonyms[] = {
    /* Memory Manager */
    { 0x0202, SYN_CAT_TOOLBOX,
      { "NewHandle", "_NewHandle", "NewHand", NULL },
      { 0, 1, 0, 2, 2, 1 } },

    { 0x0203, SYN_CAT_TOOLBOX,
      { "DisposeHandle", "_DisposeHandle", "DispHand", "FreeHandle", NULL },
      { 0, 1, 0, 3, 2, 1 } },

    { 0x0209, SYN_CAT_TOOLBOX,
      { "GetHandleSize", "_GetHandleSize", "HandSize", NULL },
      { 0, 1, 0, 2, 2, 1 } },

    { 0x020A, SYN_CAT_TOOLBOX,
      { "SetHandleSize", "_SetHandleSize", "ResizeHandle", NULL },
      { 0, 1, 0, 2, 2, 1 } },

    { 0x020E, SYN_CAT_TOOLBOX,
      { "HLock", "_HLock", "LockHandle", "Lock", NULL },
      { 0, 1, 2, 3, 3, 2 } },

    { 0x0210, SYN_CAT_TOOLBOX,
      { "HUnlock", "_HUnlock", "UnlockHandle", "Unlock", NULL },
      { 0, 1, 2, 3, 3, 2 } },

    /* QuickDraw */
    { 0x042C, SYN_CAT_TOOLBOX,
      { "MoveTo", "_MoveTo", "Move2", NULL },
      { 0, 1, 0, 2, 2, 1 } },

    { 0x042E, SYN_CAT_TOOLBOX,
      { "LineTo", "_LineTo", "Line2", "DrawLine", NULL },
      { 0, 1, 0, 3, 2, 3 } },

    { 0x0434, SYN_CAT_TOOLBOX,
      { "FrameRect", "_FrameRect", "DrawRect", NULL },
      { 0, 1, 0, 2, 0, 2 } },

    { 0x0435, SYN_CAT_TOOLBOX,
      { "PaintRect", "_PaintRect", "FillRect", NULL },
      { 0, 1, 0, 2, 0, 2 } },

    { 0x044D, SYN_CAT_TOOLBOX,
      { "DrawString", "_DrawString", "DrawStr", "PrintStr", NULL },
      { 0, 1, 0, 3, 2, 0 } },

    /* Event Manager */
    { 0x060A, SYN_CAT_TOOLBOX,
      { "GetNextEvent", "_GetNextEvent", "GetEvent", "NextEvent", NULL },
      { 0, 1, 0, 3, 2, 1 } },

    { 0x060C, SYN_CAT_TOOLBOX,
      { "GetMouse", "_GetMouse", "MouseLoc", NULL },
      { 0, 1, 0, 2, 2, 1 } },

    { 0x060D, SYN_CAT_TOOLBOX,
      { "Button", "_Button", "MouseBtn", "Btn", NULL },
      { 0, 1, 0, 3, 3, 2 } },

    /* Window Manager */
    { 0x0E09, SYN_CAT_TOOLBOX,
      { "NewWindow", "_NewWindow", "NewWind", "CreateWindow", NULL },
      { 0, 1, 0, 3, 2, 3 } },

    { 0x0E0B, SYN_CAT_TOOLBOX,
      { "CloseWindow", "_CloseWindow", "CloseWind", "DisposeWindow", NULL },
      { 0, 1, 0, 3, 2, 3 } },

    { 0x0E17, SYN_CAT_TOOLBOX,
      { "FrontWindow", "_FrontWindow", "FrontWind", "TopWindow", NULL },
      { 0, 1, 0, 3, 2, 3 } },

    /* Terminator */
    { 0, 0, { NULL }, { 0 } }
};

/*===========================================================================
 * Global State
 *===========================================================================*/

static synonym_style_t g_current_style = SYN_STYLE_DEFAULT;
static bool g_initialized = false;

/* Custom preferences (simple linear array for now) */
#define MAX_CUSTOM_PREFS 64
static struct {
    uint32_t value;
    const char *name;
} g_custom_prefs[MAX_CUSTOM_PREFS];
static size_t g_custom_pref_count = 0;

/*===========================================================================
 * Style Names
 *===========================================================================*/

static const char *style_names[] = {
    [SYN_STYLE_DEFAULT] = "default",
    [SYN_STYLE_APPLE]   = "apple",
    [SYN_STYLE_ORCA]    = "orca",
    [SYN_STYLE_MERLIN]  = "merlin",
    [SYN_STYLE_SHORT]   = "short",
    [SYN_STYLE_LONG]    = "long",
    [SYN_STYLE_CUSTOM]  = "custom"
};

static const char *category_names[] = {
    [SYN_CAT_HARDWARE]   = "hardware",
    [SYN_CAT_SOFTSWITCH] = "softswitch",
    [SYN_CAT_TOOLBOX]    = "toolbox",
    [SYN_CAT_GSOS]       = "gsos",
    [SYN_CAT_PRODOS]     = "prodos",
    [SYN_CAT_ZEROPAGE]   = "zeropage",
    [SYN_CAT_ROM]        = "rom"
};

/*===========================================================================
 * Initialization
 *===========================================================================*/

void luma_synonyms_init(void) {
    if (g_initialized) return;
    g_current_style = SYN_STYLE_DEFAULT;
    g_custom_pref_count = 0;
    g_initialized = true;
}

void luma_synonyms_shutdown(void) {
    g_custom_pref_count = 0;
    g_initialized = false;
}

/*===========================================================================
 * Style Configuration
 *===========================================================================*/

void luma_synonyms_set_style(synonym_style_t style) {
    if (style >= 0 && style < SYN_STYLE_COUNT) {
        g_current_style = style;
    }
}

synonym_style_t luma_synonyms_get_style(void) {
    return g_current_style;
}

const char *luma_synonym_style_name(synonym_style_t style) {
    if (style >= 0 && style < SYN_STYLE_COUNT) {
        return style_names[style];
    }
    return "unknown";
}

const char *luma_synonym_category_name(synonym_category_t cat) {
    if (cat >= 0 && cat < SYN_CAT_COUNT) {
        return category_names[cat];
    }
    return "unknown";
}

/*===========================================================================
 * Internal: Search Functions
 *===========================================================================*/

static const synonym_entry_t *search_table(const synonym_entry_t *table,
                                            uint32_t value) {
    for (const synonym_entry_t *e = table; e->names[0] != NULL; e++) {
        if (e->value == value) {
            return e;
        }
    }
    return NULL;
}

static const synonym_entry_t *search_table_name(const synonym_entry_t *table,
                                                 const char *name, int *index) {
    for (const synonym_entry_t *e = table; e->names[0] != NULL; e++) {
        for (int i = 0; i < SYN_MAX_NAMES && e->names[i] != NULL; i++) {
            if (strcasecmp(e->names[i], name) == 0) {
                if (index) *index = i;
                return e;
            }
        }
    }
    return NULL;
}

/*===========================================================================
 * Lookup Functions
 *===========================================================================*/

const synonym_entry_t *luma_synonym_lookup(uint32_t value, int category) {
    const synonym_entry_t *result = NULL;

    /* Search hardware/softswitch */
    if (category < 0 || category == SYN_CAT_HARDWARE ||
        category == SYN_CAT_SOFTSWITCH) {
        result = search_table(hw_synonyms, value);
        if (result) return result;
    }

    /* Search zero page */
    if (category < 0 || category == SYN_CAT_ZEROPAGE) {
        result = search_table(zp_synonyms, value);
        if (result) return result;
    }

    /* Search toolbox */
    if (category < 0 || category == SYN_CAT_TOOLBOX) {
        result = search_table(toolbox_synonyms, value);
        if (result) return result;
    }

    return NULL;
}

bool luma_synonym_lookup_name(const char *name, synonym_match_t *match) {
    if (!name || !match) return false;

    memset(match, 0, sizeof(*match));
    int index;

    /* Search hardware/softswitch */
    const synonym_entry_t *e = search_table_name(hw_synonyms, name, &index);
    if (e) {
        match->entry = e;
        match->canonical = e->names[0];
        match->preferred = e->names[e->preferred[g_current_style]];
        match->match_index = index;
        return true;
    }

    /* Search zero page */
    e = search_table_name(zp_synonyms, name, &index);
    if (e) {
        match->entry = e;
        match->canonical = e->names[0];
        match->preferred = e->names[e->preferred[g_current_style]];
        match->match_index = index;
        return true;
    }

    /* Search toolbox */
    e = search_table_name(toolbox_synonyms, name, &index);
    if (e) {
        match->entry = e;
        match->canonical = e->names[0];
        match->preferred = e->names[e->preferred[g_current_style]];
        match->match_index = index;
        return true;
    }

    return false;
}

const char *luma_synonym_preferred(uint32_t value, int category) {
    /* Check custom preferences first */
    for (size_t i = 0; i < g_custom_pref_count; i++) {
        if (g_custom_prefs[i].value == value) {
            return g_custom_prefs[i].name;
        }
    }

    const synonym_entry_t *e = luma_synonym_lookup(value, category);
    if (e) {
        return e->names[e->preferred[g_current_style]];
    }
    return NULL;
}

const char *luma_synonym_canonical(uint32_t value, int category) {
    const synonym_entry_t *e = luma_synonym_lookup(value, category);
    if (e) {
        return e->names[0];
    }
    return NULL;
}

bool luma_synonyms_are_equivalent(const char *name1, const char *name2) {
    if (!name1 || !name2) return false;
    if (strcasecmp(name1, name2) == 0) return true;

    synonym_match_t match1, match2;
    if (luma_synonym_lookup_name(name1, &match1) &&
        luma_synonym_lookup_name(name2, &match2)) {
        return match1.entry == match2.entry;
    }
    return false;
}

/*===========================================================================
 * Name Conversion
 *===========================================================================*/

const char *luma_synonym_convert(const char *name, char *buf, size_t buflen) {
    if (!name) return NULL;

    synonym_match_t match;
    if (luma_synonym_lookup_name(name, &match)) {
        if (buf && buflen > 0) {
            strncpy(buf, match.preferred, buflen - 1);
            buf[buflen - 1] = '\0';
            return buf;
        }
        return match.preferred;
    }

    /* Not found - return original */
    if (buf && buflen > 0) {
        strncpy(buf, name, buflen - 1);
        buf[buflen - 1] = '\0';
        return buf;
    }
    return name;
}

size_t luma_synonym_get_all(const char *name, const char **names, size_t max_names) {
    if (!name || !names || max_names == 0) return 0;

    synonym_match_t match;
    if (!luma_synonym_lookup_name(name, &match)) return 0;

    size_t count = 0;
    for (int i = 0; i < SYN_MAX_NAMES && match.entry->names[i] && count < max_names; i++) {
        names[count++] = match.entry->names[i];
    }
    return count;
}

/*===========================================================================
 * Custom Preferences
 *===========================================================================*/

bool luma_synonym_set_preference(uint32_t value, const char *preferred_name) {
    if (!preferred_name) return false;

    /* Check if already exists */
    for (size_t i = 0; i < g_custom_pref_count; i++) {
        if (g_custom_prefs[i].value == value) {
            g_custom_prefs[i].name = preferred_name;
            return true;
        }
    }

    /* Add new */
    if (g_custom_pref_count < MAX_CUSTOM_PREFS) {
        g_custom_prefs[g_custom_pref_count].value = value;
        g_custom_prefs[g_custom_pref_count].name = preferred_name;
        g_custom_pref_count++;
        return true;
    }

    return false;
}

void luma_synonym_clear_preference(uint32_t value) {
    for (size_t i = 0; i < g_custom_pref_count; i++) {
        if (g_custom_prefs[i].value == value) {
            /* Shift remaining entries */
            for (size_t j = i; j < g_custom_pref_count - 1; j++) {
                g_custom_prefs[j] = g_custom_prefs[j + 1];
            }
            g_custom_pref_count--;
            return;
        }
    }
}

void luma_synonym_clear_all_preferences(void) {
    g_custom_pref_count = 0;
}

/*===========================================================================
 * Iteration
 *===========================================================================*/

static void iterate_table(const synonym_entry_t *table,
                          synonym_callback_t callback, void *context) {
    for (const synonym_entry_t *e = table; e->names[0] != NULL; e++) {
        callback(e, context);
    }
}

void luma_synonyms_foreach(synonym_callback_t callback, void *context) {
    if (!callback) return;
    iterate_table(hw_synonyms, callback, context);
    iterate_table(zp_synonyms, callback, context);
    iterate_table(toolbox_synonyms, callback, context);
}

void luma_synonyms_foreach_category(synonym_category_t cat,
                                     synonym_callback_t callback, void *context) {
    if (!callback) return;

    switch (cat) {
        case SYN_CAT_HARDWARE:
        case SYN_CAT_SOFTSWITCH:
            for (const synonym_entry_t *e = hw_synonyms; e->names[0] != NULL; e++) {
                if (e->category == cat) {
                    callback(e, context);
                }
            }
            break;
        case SYN_CAT_ZEROPAGE:
            iterate_table(zp_synonyms, callback, context);
            break;
        case SYN_CAT_TOOLBOX:
            iterate_table(toolbox_synonyms, callback, context);
            break;
        default:
            break;
    }
}

/*===========================================================================
 * Statistics
 *===========================================================================*/

static size_t count_table(const synonym_entry_t *table) {
    size_t count = 0;
    for (const synonym_entry_t *e = table; e->names[0] != NULL; e++) {
        count++;
    }
    return count;
}

size_t luma_synonyms_count(void) {
    return count_table(hw_synonyms) +
           count_table(zp_synonyms) +
           count_table(toolbox_synonyms);
}

void luma_synonyms_category_counts(size_t counts[SYN_CAT_COUNT]) {
    if (!counts) return;

    memset(counts, 0, SYN_CAT_COUNT * sizeof(size_t));

    for (const synonym_entry_t *e = hw_synonyms; e->names[0] != NULL; e++) {
        counts[e->category]++;
    }
    counts[SYN_CAT_ZEROPAGE] = count_table(zp_synonyms);
    counts[SYN_CAT_TOOLBOX] = count_table(toolbox_synonyms);
}
