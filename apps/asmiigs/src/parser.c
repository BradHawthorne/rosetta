/**
 * @file parser.c
 * @brief Assembly Source Parser Implementation
 */

#include <stdbool.h>
#include "asm_charclass.h"
#include "parser.h"
/* Ledger ASM-24: `directive_table_has` -- the dispatcher's own membership
 * test, so this file does not maintain a second copy of the name list. */
bool directive_table_has(const char *name);
#include "lib65816_util.h"
#include "platform_compat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#ifndef _MSC_VER
#include <strings.h>  /* strcasecmp on POSIX */
#endif

/*===========================================================================
 * Iteration 57: Character Class Lookup Tables
 * Replaces ctype.h function calls with single array lookups
 *===========================================================================*/

#define PARSE_CC_SPACE   0x01
#define PARSE_CC_DIGIT   0x02
#define PARSE_CC_ALPHA   0x04
#define PARSE_CC_ALNUM   (PARSE_CC_DIGIT | PARSE_CC_ALPHA)

static const uint8_t g_parse_charclass[256] = {
    /* 0x00-0x0F: control chars (tab, LF, VT, FF, CR are whitespace) */
    0, 0, 0, 0, 0, 0, 0, 0, 0, PARSE_CC_SPACE, PARSE_CC_SPACE, PARSE_CC_SPACE, PARSE_CC_SPACE, PARSE_CC_SPACE, 0, 0,
    /* 0x10-0x1F: control chars */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x20-0x2F: space ! " # $ % & ' ( ) * + , - . / */
    PARSE_CC_SPACE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x30-0x3F: 0-9 : ; < = > ? */
    PARSE_CC_DIGIT, PARSE_CC_DIGIT, PARSE_CC_DIGIT, PARSE_CC_DIGIT, PARSE_CC_DIGIT,
    PARSE_CC_DIGIT, PARSE_CC_DIGIT, PARSE_CC_DIGIT, PARSE_CC_DIGIT, PARSE_CC_DIGIT, 0, 0, 0, 0, 0, 0,
    /* 0x40-0x4F: @ A-O */
    0, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA,
    PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA,
    /* 0x50-0x5F: P-Z [ \ ] ^ _ */
    PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA,
    PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, 0, 0, 0, 0, 0,
    /* 0x60-0x6F: ` a-o */
    0, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA,
    PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA,
    /* 0x70-0x7F: p-z { | } ~ DEL */
    PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA,
    PARSE_CC_ALPHA, PARSE_CC_ALPHA, PARSE_CC_ALPHA, 0, 0, 0, 0, 0,
    /* 0x80-0xFF: high bytes; the letters among them are asm_is_letter's
     * (asm_charclass.h), so the table and every other name test agree */
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0
};

#define PARSE_ISSPACE(c)  (g_parse_charclass[(uint8_t)(c)] & PARSE_CC_SPACE)
#define PARSE_ISDIGIT(c)  (g_parse_charclass[(uint8_t)(c)] & PARSE_CC_DIGIT)
#define PARSE_ISALPHA(c)  ((g_parse_charclass[(uint8_t)(c)] & PARSE_CC_ALPHA) || asm_is_letter(c))
#define PARSE_ISALNUM(c)  ((g_parse_charclass[(uint8_t)(c)] & PARSE_CC_ALNUM) || asm_is_letter(c))

/* Uppercase conversion table */
static const uint8_t g_parse_toupper[256] = {
    0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,
    32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,
    64,'A','B','C','D','E','F','G','H','I','J','K','L','M','N','O',
    'P','Q','R','S','T','U','V','W','X','Y','Z',91,92,93,94,95,
    96,'A','B','C','D','E','F','G','H','I','J','K','L','M','N','O',
    'P','Q','R','S','T','U','V','W','X','Y','Z',123,124,125,126,127,
    128,129,130,131,132,133,134,135,136,137,138,139,140,141,142,143,
    144,145,146,147,148,149,150,151,152,153,154,155,156,157,158,159,
    160,161,162,163,164,165,166,167,168,169,170,171,172,173,174,175,
    176,177,178,179,180,181,182,183,184,185,186,187,188,189,190,191,
    192,193,194,195,196,197,198,199,200,201,202,203,204,205,206,207,
    208,209,210,211,212,213,214,215,216,217,218,219,220,221,222,223,
    224,225,226,227,228,229,230,231,232,233,234,235,236,237,238,239,
    240,241,242,243,244,245,246,247,248,249,250,251,252,253,254,255
};

#define PARSE_TOUPPER(c) (g_parse_toupper[(uint8_t)(c)])

/* Check if instruction only supports implied addressing mode (no operand) */
static bool is_implied_only(mnemonic_t mnemonic) {
    /* These instructions only exist in implied mode */
    switch (mnemonic) {
        case I_PHA: case I_PHX: case I_PHY:
        case I_PLA: case I_PLX: case I_PLY:
        case I_PHB: case I_PHD: case I_PHK: case I_PHP:
        case I_PLB: case I_PLD: case I_PLP:
        case I_CLC: case I_CLD: case I_CLI: case I_CLV:
        case I_SEC: case I_SED: case I_SEI:
        case I_TAX: case I_TAY: case I_TXA: case I_TYA:
        case I_TSX: case I_TXS: case I_TXY: case I_TYX:
        case I_TCD: case I_TDC: case I_TCS: case I_TSC:
        case I_INX: case I_INY: case I_DEX: case I_DEY:
        case I_NOP: case I_STP: case I_WAI: case I_XBA: case I_XCE:
        case I_RTS: case I_RTL: case I_RTI:
            return true;
        default:
            return false;
    }
}


/*===========================================================================
 * Known Directives
 *===========================================================================*/

static const char *directives[] = {
    /* Data definition */
    "DB", "DW", "DL", "DA", "DS", "DC",
    "DC.B", "DC.W", "DC.L", "DC.A",  /* MPW compound directives */
    "DS.B", "DS.W", "DS.L",          /* MPW compound directives */
    "DCB", "DCB.B", "DCB.W", "DCB.L", /* Define constant block */
    "BYTE", "WORD", "LONG", "ADDR", "DBYTE",
    "HEX", "ASC", "STR", "STRL",
    "PSTR", "CSTR", "GSTR",       /* Pascal, C, and GS/OS strings */
    /* Ledger ASM-13: the aliases were in the directive name table but not
     * in this whitelist, so `ASCIIZ`/`LSTRING` reached the mnemonic path
     * and were reported as unknown instructions. */
    "ASCIIZ", "LSTRING", ".CSTR", ".STRL",

    /* Segment control */
    "ORG", "ALIGN", "EVEN", "ODD",
    "SEG", "SEGMENT", "SECTION", "STACKDP", "ENDS", "ENDSEG",
    "PROC", "FUNC", "PROCNAME", "ENDP", "ENDPROC", "ENDFUNC", "START", "KIND", "SEGATTR", "SEGNAME",

    /* Symbol definition */
    "EQU", "SET", "=",
    "GEQU", "GLOBALEQU", "GEQUATE",  /* Global EQU */
    "ENTRY", "EXPORT", "GLOBAL",
    "EXTERNAL", "EXTERN", "EXTRN", "IMPORT",

    /* CPU mode */
    "LONGA", "LONGI", "MX",
    "M8", "M16", "X8", "X16",

    /* Conditional */
    "IF", "IFDEF", "IFNDEF", "ELSEIF", "ELSE", "ENDIF", "FI",
    "$IF", "$ELSE", "$ENDIF",
    /* Ledger ASM-24.  `IFE`/`IFN`/`IFNE` were whitelisted with no row in
     * the dispatch table, so they reported `Unknown directive` -- the
     * "accepted here, handled nowhere" half of that entry.  They are
     * REMOVED rather than implemented: their semantics differ between
     * assembler families (compare-to-zero in the 6502 tradition, string
     * equality in others) and settling that needs the ORCA/M manual.
     * Guessing would produce a conditional that takes the wrong arm
     * silently, which is worse than a name that is not recognised.
     * `IF`, `IFDEF`, `IFNDEF` are the supported spellings. */

    /* Include/Macro */
    "INCLUDE", "INCBIN", "INCRES", "PUT", "USE",
    "MACRO", "MAC", "ENDM", "ENDMAC", "MEND", "_MACRO_ARGS",
    "MEXIT",

    /* Listing */
    "LIST", "NOLIST", "TITLE", "PAGE", "PAGESIZE", "EJECT", "NAME", "SPACE",

    /* Misc */
    "END", "ERROR", "WARN", "WARNING", "ECHO", "PRINT",

    /* Additional directives from directive_table */
    "CASE", "GEN", "MACHINE", "CPU", "LONGX",
    "CODECHK", "DATACHK", "MSB", "BLANKS", "STRING",
    "RECORD", "REC", "ENDR", "ENDREC",
    "STRUCT", "STRUC", "ENDSTRUCT", "ENDSTRUC", "FIELD", "FLD",
    "DSECT", "DUMMYSECT", "DEND", "ENDD",
    "WITH", "ENDWITH", "USING",
    "PRIVATE", "PRIV", "PRIVDATA", "DATA",
    "REL", "DSK", "DP",
    "COPY", "MCOPY", "MLOAD", "MDROP", "APPEND", "LOAD", "ASSERT", "AERROR",
    "ADR", "ADRL", "DFB", "DFW", "RES", "BLOCK",
    "VERSION", "PROJECT", "BUILD", "DUMP", "MEMMAP",
    "TEST", "ENDTEST", "CHECK", "TESTRUN",
    "PERIPHERAL", "REQUIRE", "HARDWARE",
    "OPTIMIZE", "DEBUG", "ROMPATCH",
    "PALETTE", "DISKIMAGE",
    
    /* Rosetta-specific directives */
    "TIMING", "ENDTIMING", "TIMING_START", "TIMING_END",
    "EMULATE", "EMULATE_END", "EMU_START", "EMU_END",
    "BREAKPOINT", "WATCH", "TRACE",
    "TOOLBOX", "MLIWARN", "SHR_SCREEN",
    /* C-TOOL: _TOOL self-numbering toolbox-call statement. A NEW keyword absent
     * from both the ORCA and MPW dialect namespaces (token-namespace isolation).
     * NB only the UNDERSCORE form is registered: the bare `TOOL` token is NOT
     * free (the GNO corpus ships a `Tool $nnnn` macro), so `.TOOL` is handled by
     * a narrow parser rewrite (.TOOL -> _TOOL) instead of a bare `TOOL` keyword,
     * keeping the GNO `Tool` macro byte-identically unaffected. */
    "_TOOL",
    /* C-GSOSREC: class-1 GS/OS param-block builder + caller with @ptr
     * auto-relocation (master plan). NEW underscore keywords, dialect-isolated;
     * the `.GSOSREC`/`.GSOSCALL` dot-aliases are rewritten to these below. */
    "_GSOSREC", "_GSOSCALL",
    "DEBUG_SYMBOLS", "DBGSYM", "SYMBOLS",
    "RESOURCE", "RSRC", "REZ", "RDEF", "REND",
    "INTERLEAVE",

    /* MPW Macro Preprocessor Directives */
    "LCLA", "LCLC", "LCLB",         /* Declare local variable */
    "GBLA", "GBLC", "GBLB",         /* Declare global variable */
    "SETA", "SETC", "SETB",         /* Set variable value */
    "AIF", "AGO", "ANOP",           /* Conditional assembly */
    "WHILE", "ENDWHILE",            /* Structured loop */

    /* Rosetta v2.1.0 Directives */
    "PHASE", "DEPHASE", "ENDPHASE", /* Code phasing */
    "PSTR2", "DC.P2",               /* 2-byte length Pascal strings */
    "FILL", "FILLTO", "ALIGNFILL",  /* Fill directives */
    "SCOPE", "ENDSCOPE",            /* Label scoping */
    /* Ledger ASM-24: the counted repeat block.  `REPT`, `TIMES` and
     * `ENDREP` were in the dispatch table and rejected here, so
     * `REPT 3 / nop / ENDR` assembled its body ONCE and complained
     * about the wrong construct ("ENDR without matching RECORD"). */
    "REPEAT", "REPT", "TIMES", "ENDREP", "ENDREPEAT",

    /* MPW Structured Assembly */
    "GOTO",                         /* Unconditional branch to label */
    "ENDF",                         /* End of function (RTL or RTS) */

    /* MPW CPU Mode Code-Emitting Pseudo-Instructions */
    "SHORTM", "LONGM",              /* Emit SEP/REP #$20 */
    "SHORTAX", "LONGAX",            /* Emit SEP/REP #$30 */
    "SHORTMX", "LONGMX",            /* ORCA spellings of SHORTAX/LONGAX */

    /* MPW Debug/Listing Directives */
    "WRITELN", "WRITE",             /* Print during assembly (no-op) */

    /* MPW Equate Data Structure Directives */
    "EQUSECT",                      /* Set base address for EQUDS */
    "EQUORG",                       /* Reset equate section address */
    "EQUDS", "EQUDS.B", "EQUDS.W", "EQUDS.L", "EQUDS.A",
    "ENDSECT",                      /* End equate section */
    "ACTR", "ENDW",  /* Define equate symbols */

    /* Compile-time assertions */
    "STATIC_ASSERT", "SASSERT", "_STATIC_ASSERT",
    "ASSERT_RANGE", "ASSERT_ALIGN",
    "ASSERTRANGE", "CHECKRANGE",
    "ASSERTALIGN", "CHECKALIGN",

    /* MPW raw opcode emission */
    "OPCODE", "OPCODE.ZPG",

    /* MPW DSect section size pseudo */
    "DSECTSIZE",

    /* MPW DATA8/DATA16 CPU-mode emit pseudos */
    "DATA8", "DATA16",
    /* MPW IIgs index/memory mode emit pseudos */
    "MEM8", "MEM16", "IND8", "IND16",
    /* ORCA/M "short m/x/mx/a/i" and "long m/x/mx/a/i" mode-change */
    "SHORT", "LONG",
    /* ORCA/M setcom: set comment column (no-op) */
    "SETCOM",
    /* ORCA/M keep: output-file name hint (no-op) */
    "KEEP",
    /* ORCA/M mnote and merr: macro note with an error level, and the maximum
     * level tolerated (ledger ASM-196) */
    "MNOTE", "MERR",
    /* ORCA/M objcase/gen/trace: listing/output hints (no-ops) */
    "OBJCASE", "TRACE",
    /* ORCA/M ph2/ph4/pl2/pl4 — push/pull 2/4 bytes on stack */
    "PH2", "PH4", "PL2", "PL4",
    /* MPW CheckSize assertion */
    "CHECKSIZE",
    /* MPW SETDBR data-bank hint */
    "SETDBR", "DBRREG",

    /* String directives */
    "ASCIZ",

    NULL
};

/*===========================================================================
 * Directive Hash Table (Iteration 46) - O(1) lookup
 *===========================================================================*/
#define DIR_HASH_SIZE 67  /* Prime number for ~50 directives */

typedef struct dir_hash_entry {
    struct dir_hash_entry *next;
    const char *directive;
} dir_hash_entry_t;

static dir_hash_entry_t *dir_hash_table[DIR_HASH_SIZE];
static bool dir_hash_initialized = false;

/* djb2 hash - case insensitive */
static unsigned int dir_hash(const char *str) {
    unsigned int hash = 5381;
    unsigned char c;
    while ((c = (unsigned char)*str++)) {
        hash = ((hash << 5) + hash) + PARSE_TOUPPER(c);  /* Iteration 57 */
    }
    return hash % DIR_HASH_SIZE;
}

/* Initialize directive hash table (called once) */
static void init_dir_hash(void) {
    if (dir_hash_initialized) return;

    for (int i = 0; directives[i]; i++) {
        unsigned int bucket = dir_hash(directives[i]);
        dir_hash_entry_t *entry = (dir_hash_entry_t*)malloc(sizeof(dir_hash_entry_t));
        if (entry) {
            entry->directive = directives[i];
            entry->next = dir_hash_table[bucket];
            dir_hash_table[bucket] = entry;
        }
    }
    dir_hash_initialized = true;
}

bool is_directive(const char *str) {
    if (!str || !*str) return false;

    /* Skip leading period or dollar sign if present (MPW //) */
    if (*str == '.' || *str == '$') str++;

    /* Initialize hash table on first use */
    if (!dir_hash_initialized) init_dir_hash();

    /* O(1) hash lookup */
    unsigned int bucket = dir_hash(str);
    dir_hash_entry_t *entry = dir_hash_table[bucket];

    while (entry) {
        if (strcasecmp_portable(str, entry->directive) == 0) {
            return true;
        }
        entry = entry->next;
    }
    /* Ledger ASM-24, second half.  The list above is one of TWO tables
     * naming directives, and it had drifted 224 names behind the
     * dispatcher's -- every one of them a handler no source could reach.
     * Rather than adjudicate 224 names into a second hand-kept list, ask
     * the dispatch table: if there is a handler, the name is a directive.
     * The list above stays because it is ordered, commented and carries
     * the compound spellings (`DC.B`, `.CSTR`) the dispatcher does not. */
    if (directive_table_has(str)) return true;
    return false;
}

const char* normalize_directive(const char *str) {
    if (!str) return NULL;
    if (*str == '.' || *str == '$') str++;
    return str;
}

/*===========================================================================
 * Error Suggestions (Levenshtein Distance)
 *===========================================================================*/

/* Compute Levenshtein distance between two strings */
static int levenshtein_distance(const char *s1, const char *s2) {
    size_t len1 = strlen(s1);
    size_t len2 = strlen(s2);

    /* Use simple O(n*m) algorithm with stack allocation for small strings */
    if (len1 > 32 || len2 > 32) return 999;  /* Too long, skip */

    int d[33][33];

    for (size_t i = 0; i <= len1; i++) d[i][0] = (int)i;
    for (size_t j = 0; j <= len2; j++) d[0][j] = (int)j;

    for (size_t i = 1; i <= len1; i++) {
        for (size_t j = 1; j <= len2; j++) {
            int cost = (PARSE_TOUPPER(s1[i-1]) ==
                       PARSE_TOUPPER(s2[j-1])) ? 0 : 1;
            int del = d[i-1][j] + 1;
            int ins = d[i][j-1] + 1;
            int sub = d[i-1][j-1] + cost;

            d[i][j] = del < ins ? (del < sub ? del : sub) : (ins < sub ? ins : sub);
        }
    }

    return d[len1][len2];
}

/* Find closest matching directive or mnemonic */
const char* suggest_similar(const char *input, char *suggestion, size_t sugg_size) {
    if (!input || !suggestion) return NULL;

    const char *skip = input;
    if (*skip == '.') skip++;

    int best_dist = 3;  /* Only suggest if distance <= 2 */
    const char *best_match = NULL;

    /* Check directives */
    for (int i = 0; directives[i]; i++) {
        int dist = levenshtein_distance(skip, directives[i]);
        if (dist < best_dist) {
            best_dist = dist;
            best_match = directives[i];
        }
    }

    /* Check mnemonics (common 65816 instructions) */
    static const char *mnemonics[] = {
        "ADC", "AND", "ASL", "BCC", "BCS", "BEQ", "BIT", "BMI", "BNE", "BPL",
        "BRA", "BRK", "BRL", "BVC", "BVS", "CLC", "CLD", "CLI", "CLV", "CMP",
        "COP", "CPX", "CPY", "DEC", "DEX", "DEY", "EOR", "INC", "INX", "INY",
        "JML", "JMP", "JSL", "JSR", "LDA", "LDX", "LDY", "LSR", "MVN", "MVP",
        "NOP", "ORA", "PEA", "PEI", "PER", "PHA", "PHB", "PHD", "PHK", "PHP",
        "PHX", "PHY", "PLA", "PLB", "PLD", "PLP", "PLX", "PLY", "REP", "ROL",
        "ROR", "RTI", "RTL", "RTS", "SBC", "SEC", "SED", "SEI", "SEP", "STA",
        "STP", "STX", "STY", "STZ", "TAX", "TAY", "TCD", "TCS", "TDC", "TRB",
        "TSB", "TSC", "TSX", "TXA", "TXS", "TXY", "TYA", "TYX", "WAI", "WDM",
        "XBA", "XCE", NULL
    };

    for (int i = 0; mnemonics[i]; i++) {
        int dist = levenshtein_distance(skip, mnemonics[i]);
        if (dist < best_dist) {
            best_dist = dist;
            best_match = mnemonics[i];
        }
    }

    if (best_match) {
        snprintf(suggestion, sugg_size, "Did you mean '%s'?", best_match);
        return best_match;
    }

    return NULL;
}

/*===========================================================================
 * Utility Functions
 *===========================================================================*/

void skip_whitespace(const char **str) {
    while (**str && PARSE_ISSPACE(**str)) {
        (*str)++;
    }
}

int read_identifier(const char **str, char *out, size_t max_len) {
    return read_identifier_ex(str, out, max_len, NULL);
}

int read_identifier_ex(const char **str, char *out, size_t max_len,
                       bool *truncated) {
    const char *p = *str;
    size_t len = 0;

    /* First char: letter, underscore, @, ?, ~ (ORCA private) or & (MPW macro var) */
    if (!PARSE_ISALPHA(*p) && *p != '_' && *p != '@' && *p != '?' && *p != '~' && *p != '&') {
        out[0] = '\0';
        return 0;
    }

    if (truncated) *truncated = false;

    /* Copy first char (which may be @, ?, _, or letter) */
    if (len < max_len - 1) {
        out[len++] = *p;
    } else if (truncated) {
        *truncated = true;          /* ASM-03 */
    }
    p++;

    /* Subsequent: letter, digit, underscore, $ (MPW allows $ in labels).
     * Also allow @ in subsequent positions so MPW-style scope markers like
     * @@@, @skip, @@loop etc. parse as a single label identifier rather
     * than splitting into @ + @@ (which then parses as "instruction @"). */
    while (*p && (PARSE_ISALNUM(*p) || *p == '_' || *p == '$' || *p == '~' || *p == '@')) {
        if (len < max_len - 1) {
            out[len++] = *p;
        } else if (truncated) {
            /* ASM-03: the character is consumed either way -- that is what
             * makes two long labels collapse into one symbol -- so record that
             * the name we return is NOT the name that was written. */
            *truncated = true;
        }
        p++;
    }

    out[len] = '\0';
    *str = p;
    return (int)len;
}

/* Ledger ASM-53.  The label field must accept every character the EXPRESSION
 * scanner accepts in a reference, or a name can be referenced and never defined.
 * `expressions.c` explicitly permits `RECORD.field` -- ORCA's own `RECORD`
 * construct generates `<name>.RecordSize`, and asmiigs reads exactly such symbols
 * out of OMF objects (`CustomTemplate.RecordSize`, `GrowTemplate.RecordSize`) --
 * while this side stopped at the dot.  A decompile of
 * `ControlMgr/StatTextProc.asm` emits `StatTextTemplate.RecordSize_L20` as both a
 * definition and a reference in the SAME PROC: the reference scanned whole, the
 * definition did not, so the assembler turned it into an import and the LINK failed
 * on a source that assembled with exit 0.
 *
 * Deliberately NOT folded into `read_identifier_ex`: that reads the MNEMONIC field
 * too, where `.` separates the `DC.W` / `LDA.L` size suffix. */
static int read_label_ex(const char **str, char *out, size_t max_len,
                         bool *truncated) {
    int len = read_identifier_ex(str, out, max_len, truncated);
    if (len <= 0) return len;
    const char *p = *str;
    size_t n = (size_t)len;
    while (*p == '.' && (PARSE_ISALPHA(p[1]) || p[1] == '_')) {
        if (n < max_len - 1) out[n++] = *p;
        else if (truncated) *truncated = true;
        p++;
        while (*p && (PARSE_ISALNUM(*p) || *p == '_' || *p == '$' ||
                      *p == '~' || *p == '@')) {
            if (n < max_len - 1) out[n++] = *p;
            else if (truncated) *truncated = true;
            p++;
        }
    }
    out[n] = '\0';
    *str = p;
    return (int)n;
}

bool is_valid_label(const char *str) {
    if (!str || !*str) return false;

    /* First char must be letter, underscore, @, ?, ~ (ORCA private) or & (MPW macro) */
    if (!PARSE_ISALPHA(*str) && *str != '_' && *str != '@' && *str != '?' && *str != '~' && *str != '&') {
        return false;
    }
    str++;

    /* Rest must be alphanumeric or underscore */
    while (*str) {
        if (!PARSE_ISALNUM(*str) && *str != '_') {
            return false;
        }
        str++;
    }

    return true;
}

/*===========================================================================
 * Line Parsing
 *===========================================================================*/

/* Does the text at `s` (already past the blanks) start a binary word operator
 * (AND OR EOR XOR MOD, whole word, any case) that is itself followed by an
 * operand?  `$1234<TAB>and $FF` continues the operand; `1<TAB>and then some`
 * is prose, because the word is not followed by something that starts an
 * operand (a letter does not count: it could equally be the next word). */
/* DC / DC.B / DC.W / DC.L / DC.A ... : a comma-separated operand list whose operand field ends at the
 * first blank after a complete term. */
static bool directive_is_dc_list(const char *m) {
    if (!m || tolower((unsigned char)m[0]) != 'd' || tolower((unsigned char)m[1]) != 'c') return false;
    const char *q = m + 2;
    if (*q == '\0') return true;
    if (*q == '.') q++;
    return isalpha((unsigned char)*q) && q[1] == '\0';
}

static bool operand_continues_with_word_op(const char *s) {
    static const char *const ops[] = { "AND", "OR", "EOR", "XOR", "MOD" };
    for (size_t i = 0; i < sizeof(ops) / sizeof(ops[0]); i++) {
        size_t n = strlen(ops[i]);
        size_t k = 0;
        while (k < n && toupper((unsigned char)s[k]) == ops[i][k]) k++;
        if (k != n) continue;
        unsigned char after = (unsigned char)s[n];
        if (isalnum(after) || after == '_' || after == '.') continue;     /* not a whole word */
        const char *q = s + n;
        while (*q == ' ' || *q == '\t') q++;
        if (*q && strchr("$%(0123456789'\"-+~*<>#", *q)) return true;
    }
    return false;
}

/* Ledger ASM-110.  The operand so far ends with a binary word operator standing
 * alone (`... Host_CA00_code_start and`), so what follows a blank is its right
 * operand, not a comment (NuMustang Host.aii `... and<TAB>$FF`). */
/* Ledger ASM-157.  The operand so far ends, blanks aside, in a binary
 * operator or an opening parenthesis: it is not complete, so what follows a
 * tab is the rest of it.  Apple's hfs.fst.btree continues register masks with
 * a backslash -- `lda #(f_d0+f_d1+f_d3+f_a3+<TAB>\` / `f_a4) << 2` -- and its
 * HFS.FST holds ($180B) << 2 = $602C where the tab-then-name comment rule read
 * `(f_d0+f_d1+f_d3+f_a3+` = $080B.  `*` is left out: it is also the location
 * counter (`bra *<TAB>wait`). */
static bool operand_ends_open(const char *op, size_t len) {
    while (len > 0 && (op[len - 1] == ' ' || op[len - 1] == '\t')) len--;
    return len > 0 && strchr("+-/&|^<>=(", op[len - 1]) != NULL;
}

/* Ledger ASM-168.  After a run of tabs, a `+`/`-` (or MPW's `++` OR and `--`
 * XOR), or a `<<`/`>>` shift, with a blank after it is the next operator of
 * the expression, not a comment.  DOS3.3.FST's parameter tables say
 * `dc.w entry_num<TAB><TAB>- g<TAB>+ dec` and `dc.w @no_copy<TAB><TAB>++ @dec`,
 * and its copy_tbl continues `dc.w 0<TAB><TAB><TAB><TAB>++<TAB>\` /
 * `<TAB><TAB>copy<TAB><TAB><< 3<TAB>++<TAB>\` ...; Apple's DOS3.3.FST holds the
 * offsets from g with the $8000 flag ORed in, and copy_tbl's $E418 / $00FC.
 * A sign run glued to more text -- general.aii's `asl a<TAB><TAB>-----XX-` bit
 * pictures -- is still a comment, and so (in the expression parser, ASM-71) is
 * a sign glued to a name never defined. */
/* ASM-168, too: an operand that ends (blanks aside) in `+`, `-`, `++`, `--`,
 * `<<` or `>>` is not complete, in or out of parentheses, so a name after the
 * tabs that follow is the rest of it -- copy_tbl's `dc.w 0<TAB>...<TAB>++
 * <TAB>\` / `<TAB><TAB>no_copy<TAB><TAB><< 0 ...`.  ASM-157's wider set (`/ & |
 * ^ = (`) still needs an open parenthesis. */
static bool operand_ends_additive_or_shift(const char *op, size_t len) {
    while (len > 0 && (op[len - 1] == ' ' || op[len - 1] == '\t')) len--;
    if (len == 0) return false;
    char c = op[len - 1];
    if (c == '+' || c == '-') return true;
    return len >= 2 && (c == '<' || c == '>') && op[len - 2] == c;
}

static bool tabs_then_spaced_sign(const char *p) {
    while (*p == ' ' || *p == '\t') p++;
    size_t n;
    if (*p == '+' || *p == '-') n = (p[1] == p[0]) ? 2 : 1;
    else if ((*p == '<' || *p == '>') && p[1] == p[0]) n = 2;
    else return false;
    return p[n] == ' ' || p[n] == '\t';
}

static bool operand_ends_with_word_op(const char *op, size_t len) {
    static const char *const ops[] = { "AND", "OR", "EOR", "XOR", "MOD" };
    while (len > 0 && (op[len - 1] == ' ' || op[len - 1] == '\t')) len--;
    size_t start = len;
    while (start > 0 && (isalnum((unsigned char)op[start - 1]) || op[start - 1] == '_' ||
                         op[start - 1] == '.'))
        start--;
    if (start == 0 || (op[start - 1] != ' ' && op[start - 1] != '\t')) return false;
    for (size_t i = 0; i < sizeof(ops) / sizeof(ops[0]); i++) {
        size_t n = strlen(ops[i]);
        if (len - start != n) continue;
        size_t k = 0;
        while (k < n && toupper((unsigned char)op[start + k]) == ops[i][k]) k++;
        if (k == n) return true;
    }
    return false;
}

/* Ledger ASM-215.  ORCA/M's column of `upto` in `line`: Asm65816 2.1.0
 * expands a TAB outside a "-string to the next stop of the ASM65816 tab line
 * (FAsmb.asm in5/tb1; File.asm GetTabs) -- in ORCA's shipped Shell/SysTabs,
 * language 3, columns 10, 16, 41 and every 8 after (0-based 9, 15, 40, 48...),
 * the stops the User's Manual gives (p. 25). */
static bool orca_tab_stop(int col)
{
    return col == 9 || col == 15 || col == 40 || (col > 40 && (col - 40) % 8 == 0) || col >= 255;
}

static int orca_column(const char *line, const char *upto)
{
    int col = 0;
    bool in_quote = false;
    for (const char *q = line; q < upto && *q; q++) {
        if (*q == '"') in_quote = !in_quote;
        if (*q == '\t' && !in_quote) {
            do col++; while (!orca_tab_stop(col));
        } else {
            col++;
        }
    }
    return col;
}

int parse_line(const char *line, const parser_config_t *config, parsed_line_t *out) {
    (void)config;  /* Reserved for future parsing options */
    if (!line || !out) {
        return -1;
    }

    memset(out, 0, sizeof(parsed_line_t));
    out->type = LINE_EMPTY;

    /* Deferred instruction suffix flags (.L/.W) — applied after parse_operand */
    bool suffix_force_long = false;
    bool suffix_force_abs = false;

    const char *p = line;
    skip_whitespace(&p);

    /* Empty line or comment.  Ledger ASM-198: in an ORCA/M file `!` in column
     * one is a comment too (ORCA/M 2.0 pp. 26, 307); MPW IIGS has no such
     * comment character, so there it stays an error. */
    bool orca_bang = config && config->orca && p == line && *p == '!';
    if (!*p || *p == ';' || *p == '*' || orca_bang) {
        if (*p == ';' || *p == '*' || orca_bang) {
            safe_strcpy(out->comment, p + 1, sizeof(out->comment));
        }
        return 0;
    }

    /* Check for label in column 1 */
    if (p == line && (PARSE_ISALPHA(*p) || *p == '_' || *p == '@' || *p == '?' || *p == '~' || *p == '&')) {
        bool lbl_trunc = false;
        int len = read_label_ex(&p, out->label, sizeof(out->label),
                                     &lbl_trunc);
        if (lbl_trunc) {
            /* ASM-03: refusing is the whole fix.  Truncating here merges two
             * distinct labels that share a long prefix into one symbol, and
             * every later reference then resolves to the first of them. */
            out->type = LINE_ERROR;
            snprintf(out->error, sizeof(out->error),
                     "label longer than %u characters: '%s...' would be "
                     "truncated, and two labels sharing that prefix would "
                     "silently become one symbol",
                     (unsigned)(sizeof(out->label) - 1), out->label);
            return 0;
        }
        if (len > 0) {
            out->has_label = true;
            out->is_local = (out->label[0] == '_' || out->label[0] == '@' || out->label[0] == '~');

            /* Skip optional colon */
            if (*p == ':') p++;
        }
    }
    /* Check for Merlin-style local label starting with period (e.g., .skip:) */
    else if (p == line && *p == '.') {
        const char *label_start = p;
        p++;  /* Skip the period */
        if (PARSE_ISALPHA(*p) || *p == '_') {
            /* Read the rest of the label */
            char temp[64];
            int len = read_identifier(&p, temp, sizeof(temp));
            if (len > 0 && *p == ':') {
                /* It's a local label definition with colon */
                out->label[0] = '.';
                safe_strcpy(out->label + 1, temp, sizeof(out->label) - 1);
                out->has_label = true;
                out->is_local = true;
                p++;  /* Skip colon */
            } else {
                /* Not a label, restore position */
                p = label_start;
            }
        } else {
            p = label_start;
        }
    }

    skip_whitespace(&p);

    /* Check for end of line / comment */
    if (!*p || *p == ';' || *p == '*') {
        if (out->has_label) {
            out->type = LINE_LABEL;
        }
        if (*p == ';' || *p == '*') {
            safe_strcpy(out->comment, p + 1, sizeof(out->comment));
        }
        return 0;
    }

    /* Read mnemonic/directive */
    const char *mnem_start = p;
    int mnem_len = 0;

    /* Check for local label: .name or :name at start of mnemonic field */
    if (*p == '.' || *p == ':') {
        /* char prefix = *p; */ /* Both styles normalize to . internally */
        p++;
        mnem_len = read_identifier(&p, out->mnemonic, sizeof(out->mnemonic));
        /* C-TOOL: `.TOOL` is the dot-alias of the `_TOOL` toolbox-call statement
         * (master-plan item C-TOOL). It must NOT be swallowed by the
         * `.localname instruction` local-label rule below. Scoped NARROWLY to
         * the single new keyword (NOT all directives) so the pre-existing
         * `.end`/`.data`/`.align`/etc. local-label idiom used by the GNO corpus
         * is byte-identically unaffected. We REWRITE `.TOOL` -> the underscore
         * spelling `_TOOL` (the only registered form — the bare `TOOL` token is
         * reserved by the GNO `Tool` macro and is deliberately NOT a keyword).
         * Only the `.` prefix is special-cased; `:`-prefixed locals unchanged. */
        if (mnem_len > 0 && mnem_start[0] == '.' &&
            strcasecmp_portable(out->mnemonic, "TOOL") == 0) {
            safe_strcpy(out->mnemonic, "_TOOL", sizeof(out->mnemonic));
            mnem_len = 5;
            goto process_mnemonic;
        }
        /* C-GSOSREC: `.GSOSREC`/`.GSOSCALL` dot-aliases -> the underscore
         * spelling (the only registered form), mirroring the `.TOOL` rewrite. */
        if (mnem_len > 0 && mnem_start[0] == '.' &&
            strcasecmp_portable(out->mnemonic, "GSOSREC") == 0) {
            safe_strcpy(out->mnemonic, "_GSOSREC", sizeof(out->mnemonic));
            mnem_len = 8;
            goto process_mnemonic;
        }
        if (mnem_len > 0 && mnem_start[0] == '.' &&
            strcasecmp_portable(out->mnemonic, "GSOSCALL") == 0) {
            safe_strcpy(out->mnemonic, "_GSOSCALL", sizeof(out->mnemonic));
            mnem_len = 9;
            goto process_mnemonic;
        }
        if (mnem_len > 0) {
            skip_whitespace(&p);
            /* Check if there's an instruction following - this is a label definition */
            if (*p && *p != ';' && *p != '*') {
                /* This is a local label followed by an instruction */
                /* Store the local label */
                char local_label[64];
                local_label[0] = '.';  /* Normalize to dot prefix */
                safe_strcpy(local_label + 1, out->mnemonic, sizeof(local_label) - 1);
                safe_strcpy(out->label, local_label, sizeof(out->label));
                out->has_label = true;
                out->is_local = true;

                /* Now parse the actual instruction/directive */
                mnem_start = p;
                mnem_len = read_identifier(&p, out->mnemonic, sizeof(out->mnemonic));
                if (mnem_len == 0) {
                    snprintf(out->error, sizeof(out->error), "Expected mnemonic after local label");
                    out->error_column = (int)(mnem_start - line) + 1;
                    out->type = LINE_ERROR;
                    return -1;
                }
                /* Continue with normal processing below */
                goto process_mnemonic;
            } else {
                /* Just a local label on its own */
                char local_label[64];
                local_label[0] = '.';  /* Normalize to dot prefix */
                safe_strcpy(local_label + 1, out->mnemonic, sizeof(local_label) - 1);
                safe_strcpy(out->label, local_label, sizeof(out->label));
                out->has_label = true;
                out->is_local = true;
                out->mnemonic[0] = '\0';
                out->type = LINE_LABEL;
                if (*p == ';' || *p == '*') {
                    safe_strcpy(out->comment, p + 1, sizeof(out->comment));
                }
                return 0;
            }
        } else {
            /* No identifier after . or : */
            /* Check if this is a standalone '.' (MPW comment separator) */
            skip_whitespace(&p);
            if (!*p || *p == ';' || *p == '*') {
                /* Lone '.' or ':' on line - treat as empty/comment line */
                if (*p == ';' || *p == '*') {
                    safe_strcpy(out->comment, p + 1, sizeof(out->comment));
                }
                return 0;
            }
            /* Otherwise restore and try normal parsing */
            p = mnem_start;
        }
    }

    if (*p == '.' || *p == '$') p++;  /* Skip directive prefix (. or $ for MPW) */

    /* ORCA tilde-prefixed tool-call macros: ~FindHandle, ~DisposeHandle.
     * Include the tilde as the first character of the mnemonic so macro
     * lookup matches the stored name. */
    if (*p == '~') {
        if (mnem_len == 0 && sizeof(out->mnemonic) > 1) {
            out->mnemonic[mnem_len++] = '~';
            out->mnemonic[mnem_len] = '\0';
            p++;
        }
    }
    {
        char tail_buf[64];
        int tail_len = read_identifier(&p, tail_buf, sizeof(tail_buf));
        if (tail_len > 0) {
            size_t space = sizeof(out->mnemonic) - mnem_len - 1;
            if ((size_t)tail_len > space) tail_len = (int)space;
            memcpy(out->mnemonic + mnem_len, tail_buf, tail_len);
            mnem_len += tail_len;
            out->mnemonic[mnem_len] = '\0';
        }
    }
    if (mnem_len == 0) {
        snprintf(out->error, sizeof(out->error), "Expected mnemonic or directive");
        out->error_column = (int)(mnem_start - line) + 1;
        out->type = LINE_ERROR;
        return -1;
    }

    /* Check if this is actually a label definition (identifier followed by colon)
     * This handles labels with leading whitespace like " RNDX:" in MPW source */
    if (*p == ':' && !out->has_label) {
        safe_strcpy(out->label, out->mnemonic, sizeof(out->label));
        out->has_label = true;
        out->is_local = (out->label[0] == '_' || out->label[0] == '@' || out->label[0] == '~');
        p++;  /* Skip colon */
        skip_whitespace(&p);
        out->mnemonic[0] = '\0';
        mnem_len = 0;

        /* Check for end of line / comment after label */
        if (!*p || *p == ';' || *p == '*') {
            out->type = LINE_LABEL;
            if (*p == ';' || *p == '*') {
                safe_strcpy(out->comment, p + 1, sizeof(out->comment));
            }
            return 0;
        }

        /* Read the actual mnemonic after the label */
        mnem_start = p;
        if (*p == '.' || *p == '$') p++;  /* Skip directive prefix */
        mnem_len = read_identifier(&p, out->mnemonic, sizeof(out->mnemonic));
        if (mnem_len == 0) {
            snprintf(out->error, sizeof(out->error), "Expected mnemonic or directive");
            out->error_column = (int)(mnem_start - line) + 1;
            out->type = LINE_ERROR;
            return -1;
        }
    }

process_mnemonic:
    /* Ledger ASM-203.  ORCA/M 2.0 p. 335: "The macro name may be any sequence
     * of keyboard characters except blanks or the & character."  So `~LDA.H`
     * is one op code when a macro of that name exists; it used to stop at the
     * dot, call `~LDA`, and hand `.H` to the operand. */
    if (*p == '.' && config && config->is_macro_name) {
        const char *q = p;
        while (*q && *q != ' ' && *q != '\t' && *q != '\r' && *q != '\n') q++;
        size_t sl = (size_t)(q - p);
        if (sl > 1 && mnem_len + sl < sizeof(out->mnemonic)) {
            char full[sizeof(out->mnemonic)];
            memcpy(full, out->mnemonic, (size_t)mnem_len);
            memcpy(full + mnem_len, p, sl);
            full[mnem_len + sl] = '\0';
            if (config->is_macro_name(config->suffix_macro_user, full)) {
                memcpy(out->mnemonic, full, (size_t)mnem_len + sl + 1);
                mnem_len += (int)sl;
                p = q;
            }
        }
    }
    /* Ledger ASM-175.  A macro declared `NAME.&mod` takes a suffix of any
     * length: GSFirmware's `OPCODE.zpg LDA` binds &mod to `zpg`.  The block
     * below keeps only one-letter suffixes, so `.zpg` went to the operand and
     * OPCODE wrote nothing where Apple's ROM has $A5.  One letter still goes
     * through the block below (it upper-cases the suffix, as before). */
    if (*p == '.' && PARSE_ISALNUM(p[1]) && (PARSE_ISALNUM(p[2]) || p[2] == '_') &&
        config && config->is_suffix_macro &&
        config->is_suffix_macro(config->suffix_macro_user, out->mnemonic)) {
        const char *q = p + 1;
        while (PARSE_ISALNUM(*q) || *q == '_') q++;
        size_t sl = (size_t)(q - p);   /* the dot and the suffix */
        if (mnem_len + sl < sizeof(out->mnemonic)) {
            memcpy(out->mnemonic + mnem_len, p, sl);
            mnem_len += (int)sl;
            out->mnemonic[mnem_len] = '\0';
            p = q;
        }
    }
    /* CI Unit Tests job, 32_dc_p2_pstr2 (ASM-210 tool_gap message): DC.P and DC.P2 are the
     * directive table's aliases of PSTR and PSTR2 (directive_table.c:
     * {"DC.P", DIR_PSTR}, {"DC.P2", DIR_PSTR2}).  The suffix block below
     * folds only .B/.W/.L/.A, so `DC.P "Hello"` stayed mnemonic DC with the
     * operand `.P "Hello"` and failed as a malformed DC item (ASM-210
     * tool_gap).  Fold .P and .P2 into the mnemonic when the whole suffix is
     * exactly that. */
    if (*p == '.' && strcasecmp_portable(out->mnemonic, "DC") == 0 &&
        PARSE_TOUPPER(p[1]) == 'P') {
        size_t sl = 0;
        if (!PARSE_ISALNUM(p[2]) && p[2] != '_') sl = 2;             /* .P  */
        else if (p[2] == '2' && !PARSE_ISALNUM(p[3]) && p[3] != '_') sl = 3;  /* .P2 */
        if (sl && mnem_len + sl < sizeof(out->mnemonic)) {
            out->mnemonic[mnem_len++] = '.';
            out->mnemonic[mnem_len++] = 'P';
            if (sl == 3) out->mnemonic[mnem_len++] = '2';
            out->mnemonic[mnem_len] = '\0';
            p += sl;
        }
    }
    /* Handle compound directives like DC.B, DC.W, DC.L, DS.B, DS.W, DS.L, DCB.B, etc.
     * Also handle instruction suffixes: .L = force absolute long, .W = force absolute.
     * Only compound the suffix for known directive bases (DC, DS, DCB, EQUDS).
     * For instructions (STA.L, LDA.L, etc.), set force_long flag instead. */
    if (*p == '.' && mnem_len < (int)sizeof(out->mnemonic) - 3) {
        char suffix = PARSE_TOUPPER(p[1]);
        if (suffix == 'B' || suffix == 'W' || suffix == 'L' || suffix == 'A') {
            /* Check if next char is end of identifier */
            if (!PARSE_ISALNUM(p[2]) && p[2] != '_') {
                /* Check if base mnemonic is a known compound directive (DC, DS, DCB, EQUDS) */
                int is_compound_dir = 0;
                if (strcasecmp_portable(out->mnemonic, "DC") == 0 ||
                    strcasecmp_portable(out->mnemonic, "DS") == 0 ||
                    strcasecmp_portable(out->mnemonic, "DCB") == 0 ||
                    strcasecmp_portable(out->mnemonic, "EQUDS") == 0 ||
                    strcasecmp_portable(out->mnemonic, "DC.P") == 0) {
                    is_compound_dir = 1;
                }
                if (!is_compound_dir && config && config->is_suffix_macro &&
                    config->is_suffix_macro(config->suffix_macro_user,
                                            out->mnemonic)) {
                    is_compound_dir = 1;   /* ledger ASM-28 */
                }
                if (is_compound_dir) {
                    out->mnemonic[mnem_len++] = '.';
                    out->mnemonic[mnem_len++] = suffix;
                    out->mnemonic[mnem_len] = '\0';
                    p += 2;  /* Skip ".X" suffix */
                } else if (suffix == 'L') {
                    /* Instruction.L suffix: force absolute long addressing.
                     * Can't set operand.force_long here because parse_operand()
                     * memsets the struct. Use deferred flag applied after parsing. */
                    suffix_force_long = true;
                    p += 2;  /* Skip ".L" suffix */
                } else if (suffix == 'W') {
                    /* Instruction.W suffix: force absolute addressing */
                    suffix_force_abs = true;
                    p += 2;  /* Skip ".W" suffix */
                } else {
                    /* .B and .A on instructions: default addressing selection.
                     * Ledger Appendix B ASM-29: the suffix must still be
                     * consumed -- left in place, `.B $12` reached the operand
                     * evaluator as an unresolved external and assembled as
                     * `LDA abs` with a zero address. */
                    p += 2;  /* Skip ".B" / ".A" suffix */
                }
            }
        }
    }

    /* Determine line type - use out->mnemonic which is null-terminated */
    if (is_directive(out->mnemonic)) {
        out->type = LINE_DIRECTIVE;
        /* Handle EQU/SET special case: label is required */
        if (strcasecmp_portable(out->mnemonic, "EQU") == 0 ||
            strcasecmp_portable(out->mnemonic, "SET") == 0) {
            if (!out->has_label) {
                snprintf(out->error, sizeof(out->error), "%s requires a label", out->mnemonic);
                out->error_column = (int)(mnem_start - line) + 1;
                out->type = LINE_ERROR;
                return -1;
            }
        }
    } else {
        /* Try to parse as instruction */
        out->instr = lib65816_parse_mnemonic(out->mnemonic);
        if (out->instr != I_INVALID) {
            out->type = LINE_INSTRUCTION;
        } else {
            /* Could be a macro call */
            out->type = LINE_MACRO_CALL;
        }
    }

    /* Skip whitespace after mnemonic, tracking consecutive tabs.
     * In MPW, 2+ consecutive tabs indicate comment field (no operand) */
    int tab_count = 0;
    const char *after_mnemonic = p;
    while (*p == ' ' || *p == '	') {
        if (*p == '	') tab_count++;
        else tab_count = 0;
        p++;
    }

    /* Parse operand - in MPW, 2+ tabs before text means it's a comment,
     * BUT if the text starts with an operand-like character (# $ % etc),
     * OR if it starts with a letter (identifier/label), it's still an operand.
     * Note: '*' is both a comment char AND the current PC symbol - it's an operand
     * when followed by an operator like +/- (e.g., *+3) */
    bool looks_like_operand = (*p == '#' || *p == '$' || *p == '%' || *p == '<' ||
                               *p == '>' || *p == '[' || *p == '(' || *p == '\'' ||
                               *p == '"' || *p == '@' || *p == '!' || *p == '|' ||
                               (*p >= '0' && *p <= '9') || *p == '-' || *p == '+' ||
                               *p == '.' || *p == '&' || *p == '_' || *p == '*' ||
                               asm_is_letter(*p));
    bool has_operand = (*p && *p != ';' && (tab_count < 2 || looks_like_operand));
    /* Ledger ASM-215.  ORCA/M decides by column, not by tab count: Forml.asm
     * SOPRF skips the blanks after the op code, and text that starts at or past
     * the comment column (CMTCOL, 40 = column 41, Asm.asm) with two or more
     * blanks before it is the comment, not the operand ("apply 40 char rule",
     * "apply 1 char rule").  User's Manual p. 25: the operand "can start in any
     * column before column forty"; comments "normally start in column
     * forty-one".  FAsmb.asm `NP1<TAB>PRINT<TAB><TAB>else print 3 blank lines`
     * puts `else` in column 41: PRINT has no operand (Asm65816 2.1.0: DC
     * H'80',H'01 20'), where the tab-count rule passed `else` to the macro. */
    if (config && config->orca_columns && *p && *p != ';') {
        int col = orca_column(line, p);
        int blanks = col - orca_column(line, after_mnemonic);
        has_operand = !(col >= 40 && blanks >= 2);
    }
    if (has_operand) {
        const char *operand_start = p;
        /* Copy operand text until double-tab (comment) or semicolon or end */
        char *op = out->operand.expr_text;
        size_t op_len = 0;
        /* MPW IF/ELSEIF/WHILE permit multi-token operands like
         * "IF cond GOTO .label" or "WHILE cond" where a tab separates
         * the expression from a trailing GOTO target or body keyword.
         * The tab-before-non-expr-char "pseudo comment" heuristic below
         * would wrongly treat the GOTO/body as a comment — disable it
         * for these directives so the full operand survives. */
        bool directive_keeps_tabs = false;
        if (out->type == LINE_DIRECTIVE) {
            if (strcasecmp_portable(out->mnemonic, "IF") == 0 ||
                strcasecmp_portable(out->mnemonic, "IFDEF") == 0 ||
                strcasecmp_portable(out->mnemonic, "IFNDEF") == 0 ||
                strcasecmp_portable(out->mnemonic, "ELSEIF") == 0 ||
                strcasecmp_portable(out->mnemonic, "WHILE") == 0 ||
                strcasecmp_portable(out->mnemonic, "AIF") == 0) {
                directive_keeps_tabs = true;
            }
        }
        /* Segment-defining directives take an ATTRIBUTE operand list
         * (`org <expr>` / `temporg <expr>` / `kind`). MPW/ORCA source often
         * separates the attribute keyword from its value with a TAB, e.g.
         * `lbl proc org<TAB>seg_start-hdr_len`. The generic tab-before-letter
         * "comment" heuristic below would truncate the operand to just "org",
         * dropping the load address (-> seg ORG=0 -> the GS.OS header procs
         * land at offset 0 and get scattered by the placement sort). Detect
         * these so a TAB right after an `org`/`temporg` keyword is kept. */
        bool seg_attr_directive = false;
        if (out->type == LINE_DIRECTIVE) {
            if (strcasecmp_portable(out->mnemonic, "PROC") == 0 ||
                strcasecmp_portable(out->mnemonic, "START") == 0 ||
                strcasecmp_portable(out->mnemonic, "PRIVATE") == 0 ||
                strcasecmp_portable(out->mnemonic, "DATA") == 0 ||
                strcasecmp_portable(out->mnemonic, "PRIVDATA") == 0) {
                seg_attr_directive = true;
            }
        }
        /* Track whether we're inside a quoted character/string literal so
         * that an embedded `;` doesn't prematurely terminate the operand
         * (e.g. `cmp #';'` — the semicolon is the VALUE, not a comment).
         * Also track paren nesting so we can use a balanced-paren
         * heuristic for trailing-tab comments. */
        char operand_quote = 0;
        int operand_paren = 0;
        while (*p && op_len < sizeof(out->operand.expr_text) - 1) {
            if (operand_quote) {
                if (*p == operand_quote) operand_quote = 0;
                op[op_len++] = *p++;
                continue;
            }
            if (*p == '\'' || *p == '"') {
                operand_quote = *p;
                op[op_len++] = *p++;
                continue;
            }
            if (*p == '(') operand_paren++;
            else if (*p == ')' && operand_paren > 0) operand_paren--;
            if (*p == ';') break;
            /* Ledger ASM-198.  ORCA/M 2.0 p. 315: "In-line comments can start
             * in any column past the first space after the operand field", and
             * p. 25: they need no `;`.  So in an ORCA/M file the first
             * unquoted blank ends every operand -- an
             * instruction's, a directive's and a macro call's alike.  ORCA's own
             * Asm.asm: `DO<TAB>AND<TAB>     7 - global label` passes AND to the
             * DO macro, not `AND 7 - global label`.  IF, ELSEIF and WHILE are
             * not ORCA/M directives but MPW's (MPW 3.0 pp. 176-179), so their
             * operand keeps MPW's grammar -- `IF bool-expr GOTO label` -- in
             * whatever file they appear; ORCA's own AIF follows ORCA's rule.
             * Likewise Rosetta's own statements _TOOL, _GSOSREC and _GSOSCALL,
             * which are in neither dialect and keep the blank-separated grammar
             * of ROSETTA_NATIVE_SYNTAX.md (`_GSOSREC FileInfoRecGS pCount:5, ...`). */
            if (config && config->orca && (*p == ' ' || *p == '\t') && op_len > 0 &&
                !(out->type == LINE_DIRECTIVE &&
                  (strcasecmp_portable(out->mnemonic, "IF") == 0 ||
                   strcasecmp_portable(out->mnemonic, "ELSEIF") == 0 ||
                   strcasecmp_portable(out->mnemonic, "WHILE") == 0 ||
                   strcasecmp_portable(out->mnemonic, "_TOOL") == 0 ||
                   strcasecmp_portable(out->mnemonic, "_GSOSREC") == 0 ||
                   strcasecmp_portable(out->mnemonic, "_GSOSCALL") == 0)))
                break;
            /* Ledger ASM-120.  Under MPW `BLANKS OFF` an unquoted blank ends
             * the operand.  NoteSynth's ns.equ (`Blanks off`):
             *     myram_ptr equ cubbyhole   * 3 byte pointer to my ram area
             * is cubbyhole ($E11DC4) in Apple's TOOL025, not cubbyhole*3.
             * Conditional-assembly lines keep their multi-word operands, and a
             * blank after a comma continues the list: StdFile's sf.asm (BLANKS
             * OFF) `dc.l GetDialog640, GetDialog320, ...` is four entries in
             * Apple's TOOL023. */
            if (config && config->blanks_off && (*p == ' ' || *p == '\t') && op_len > 0 &&
                !directive_keeps_tabs && !seg_attr_directive) {
                size_t last = op_len;
                while (last > 0 && (op[last-1] == ' ' || op[last-1] == '\t')) last--;
                if (last > 0 && op[last-1] != ',') break;
            }
            /* Ledger ASM-159.  Blanks right after a segment directive's
             * `org`/`temporg` keyword separate it from its value, however
             * many and whichever kind: the double-TAB, TAB and 4-blank comment
             * rules below each cut the value off and left the segment with
             * ORG 0.  GS.OS Cache.Src `cashseg_header proc org<TAB><TAB>
             * cashseg_org-header_length`, B00segr.s.src `b00segr_header PROC
             * org<5 blanks>b00segr_org-header_length`; Apple's GS.OS places
             * each header $30 below its code. */
            if ((*p == ' ' || *p == '\t') && seg_attr_directive && op_len > 0 &&
                !directive_keeps_tabs) {
                size_t tlen = op_len;
                while (tlen > 0 && (op[tlen-1] == ' ' || op[tlen-1] == '\t')) tlen--;
                size_t tstart = tlen;
                while (tstart > 0 && op[tstart-1] != ' ' && op[tstart-1] != '\t')
                    tstart--;
                size_t toklen = tlen - tstart;
                if ((toklen == 3 && strncasecmp(op + tstart, "org", 3) == 0) ||
                    (toklen == 7 && strncasecmp(op + tstart, "temporg", 7) == 0)) {
                    if (tlen == op_len) op[op_len++] = ' ';
                    while (*p == ' ' || *p == '\t') p++;
                    continue;
                }
            }
            /* Check for double-tab which indicates comment start -- unless the
             * operand so far ends with a comma (Ledger ASM-117): ACE's
             * `DC.W 3,<TAB><TAB>4,<TAB><TAB>5` is one list, every value of it in
             * Apple's TOOL029.  An operand ending in a comma is not complete. */
            bool after_comma = false;
            if (*p == '\t' && op_len > 0) {
                size_t last = op_len;
                while (last > 0 && (op[last-1] == ' ' || op[last-1] == '\t')) last--;
                after_comma = last > 0 && op[last-1] == ',';
            }
            if (*p == '\t' && p[1] == '\t' && !directive_keeps_tabs && !after_comma &&
                !(operand_paren > 0 && operand_ends_open(op, op_len)) &&   /* ASM-157 */
                !(op_len > 0 && tabs_then_spaced_sign(p)) &&               /* ASM-168 */
                !operand_ends_additive_or_shift(op, op_len)) {             /* ASM-168 */
                break;
            }
            /* Tab-separated comment heuristic.  Accept multiple flavors:
             *   1. tab + letter (`pei foo  comment-text`)
             *   2. tab + whitespace + letter (`pei (sptr)<TAB> by ...`)
             *   3. tab + anything, IF parens are balanced and the operand
             *      already has trailing `)` (the operand is syntactically
             *      closed — e.g. `pei (argc)<TAB>2: argc` where `2:` is
             *      prose annotation).  Without this a leading digit in
             *      the comment (our valid-start set) keeps the comment
             *      stuck to the operand. */
            if (*p == '\t' && !directive_keeps_tabs) {
                /* Segment-attribute directive: a TAB right after an `org`/
                 * `temporg` keyword separates the keyword from its value
                 * expression — keep it (normalized to a space) rather than
                 * treating the value as a trailing comment. */
                if (seg_attr_directive && op_len > 0) {
                    size_t tlen = op_len;
                    while (tlen > 0 && (op[tlen-1] == ' ' || op[tlen-1] == '\t')) tlen--;
                    size_t tstart = tlen;
                    while (tstart > 0 && op[tstart-1] != ' ' && op[tstart-1] != '\t')
                        tstart--;
                    size_t toklen = tlen - tstart;
                    if (toklen == 3 || toklen == 7) {
                        char tok[8];
                        for (size_t k = 0; k < toklen; k++)
                            tok[k] = (char)tolower((unsigned char)op[tstart + k]);
                        tok[toklen] = '\0';
                        if (strcmp(tok, "org") == 0 || strcmp(tok, "temporg") == 0) {
                            op[op_len++] = ' ';
                            p++;
                            continue;
                        }
                    }
                }
                const char *look = p + 1;
                while (*look == ' ' || *look == '\t') look++;
                bool is_comment = false;
                if (op_len > 0 && operand_paren == 0 && operand_continues_with_word_op(look)) {
                    /* `(*-Card_code)<TAB>and $FF`: a complete operand followed by a
                     * binary word operator and then an operand is ONE expression,
                     * whichever blank precedes the operator (a space already
                     * worked).  Keep the blank as a space and read on. */
                    op[op_len++] = ' ';
                    p++;
                    continue;
                }
                if (after_comma) {
                    /* Ledger ASM-129.  An operand ending in a comma is not
                     * complete (ASM-117), whatever starts the next item.  The
                     * GS.OS Loader's ExpressLoad.a: `entry alloc_mem,<TAB><TAB>
                     * do_alloc` declares both names (Functions.a imports
                     * do_alloc); a letter after the tabs is the next item. */
                } else if ((operand_paren > 0 && operand_ends_open(op, op_len)) ||
                           operand_ends_additive_or_shift(op, op_len)) {
                    /* ASM-157: inside an open parenthesis, after an operator;
                     * ASM-168: after `+ - ++ -- << >>` anywhere. */
                } else if (op_len > 0 && tabs_then_spaced_sign(p)) {
                    /* ASM-168: `<TAB>- g`, `<TAB><< 3`: the next operator. */
                } else if (*look && !strchr("\t #$%@'\"+-.0123456789(&", *look)) {
                    is_comment = true;
                } else if (operand_paren == 0 && op_len > 0 &&
                           (isdigit((unsigned char)*look) || *look == '$' || *look == '(') &&
                           directive_is_dc_list(out->mnemonic) &&
                           !operand_ends_with_word_op(op, op_len)) {   /* ASM-110 */
                    /* Ledger ASM-109: a `$`-number or `(` starts a comment the same way
                     * (ControlMgr's FPT: `dc.L CMUnloadSegments-1<TAB>$38  (added May 15,
                     * 1989)` made `1989)` a second DC.L, and TOOL016's table one long
                     * too long).  A term after a complete term with no operator between
                     * cannot continue the expression. */
                    /* `DC.W do_x<TAB>19 ctlWind, tells us ...` (popupproc.asm): a number
                     * right after a complete term is not an expression continuation, it
                     * is the message number of a trailing comment.  Without this the
                     * comment's commas became more DC operands (blocker register A7). */
                    size_t last = op_len;
                    while (last > 0 && (op[last-1] == ' ' || op[last-1] == '\t')) last--;
                    if (last > 0 && (isalnum((unsigned char)op[last-1]) || op[last-1] == '_' ||
                                     op[last-1] == ')'))
                        is_comment = true;
                } else if (operand_paren == 0 && op_len > 0 && *look) {
                    /* Operand syntactically complete (balanced parens,
                     * last non-space char is `)`) — anything after tab
                     * is prose annotation, not operand continuation. */
                    size_t last = op_len;
                    while (last > 0 && (op[last-1] == ' ' ||
                                         op[last-1] == '\t')) last--;
                    if (last > 0 && op[last-1] == ')') {
                        is_comment = true;
                    }
                }
                if (is_comment) break;
            }
            /* Multi-space comment heuristic.  ORCA/MPW macro files often
             * use column-aligned trailing comments separated only by
             * spaces (no tab):
             *   &p equ &totallen+&PClen+&work             {name} equ ...
             * A run of 4+ spaces followed by an alphabetic/brace/digit
             * character that couldn't plausibly continue an expression
             * marks the start of the comment. */
            if (*p == ' ' && p[1] == ' ' && p[2] == ' ' && p[3] == ' ' &&
                !directive_keeps_tabs && operand_paren == 0) {
                const char *look = p;
                while (*look == ' ') look++;
                /* Continuation of an expression would be an operator or
                 * an atom-starting char.  Prose comments start with a
                 * letter or brace.  Leading `{` (ORCA documentation
                 * convention) is a strong comment signal. */
                if (*look && (isalpha((unsigned char)*look) || *look == '{' ||
                              *look == '}')) {
                    break;
                }
                /* A `*` comment after the blank run (NoteSynth: `lda inst_ptr<17 blanks>* A wave is easy`).
                 * Measured over the corpus, a product written with blanks around the `*` uses ONE blank
                 * (`equ $100 * 16`); every `*` after a longer run is a comment (blocker register A3). */
                if (*look == '*' && (look[1] == ' ' || look[1] == '\t' || look[1] == '\0' || look[1] == '*')) {
                    break;
                }
            }
            /* Ledger ASM-116.  Blanks, then a `*` glued to a word, after a complete
             * term start a comment: Epson/IW/LW's `DC.W -36,-20,752,660 *rPaper equ 16`
             * is 660 in Apple's EPSON, not 660*rPaper.  Measured over the GS/OS
             * sources every such `*` is a comment; a product written with blanks puts
             * one on both sides (`$100 * 2`), which this leaves alone. */
            if (*p == ' ' && !directive_keeps_tabs && operand_paren == 0 && op_len > 0) {
                const char *look = p;
                while (*look == ' ') look++;
                size_t last = op_len;
                while (last > 0 && (op[last-1] == ' ' || op[last-1] == '\t')) last--;
                if (*look == '*' && look[1] && look[1] != ' ' && look[1] != '\t' &&
                    look[1] != '*' && last > 0 &&
                    (isalnum((unsigned char)op[last-1]) || op[last-1] == '_' ||
                     op[last-1] == ')' || op[last-1] == '\'' || op[last-1] == '"')) {
                    break;
                }
            }
            op[op_len++] = *p++;
        }
        /* Trim trailing whitespace (tabs and spaces) from operand */
        while (op_len > 0 && (op[op_len - 1] == ' ' || op[op_len - 1] == '\t')) {
            op_len--;
        }
        op[op_len] = '\0';

        /* Parse operand for instructions (if we actually got one) */
        if (out->type == LINE_INSTRUCTION && op_len > 0) {
            /* For implied-only instructions, treat any "operand" as comment.
             * Also check for DEA/INA which map to DEC/INC but are accumulator-only */
            bool is_implied = is_implied_only(out->instr);
            if (!is_implied) {
                /* DEA and INA are accumulator-only variants of DEC/INC */
                if (strcasecmp(out->mnemonic, "DEA") == 0 ||
                    strcasecmp(out->mnemonic, "INA") == 0) {
                    is_implied = true;
                }
            }
            if (is_implied) {
                /* Move operand text to comment */
                safe_strcpy(out->comment, out->operand.expr_text, sizeof(out->comment));
                out->operand.expr_text[0] = '\0';
                op_len = 0;
                parse_operand(NULL, out->instr, &out->operand);
            } else {
                /* Make local copy since parse_operand clears the operand struct */
                char operand_copy[256];
                safe_strcpy(operand_copy, out->operand.expr_text, sizeof(operand_copy));
                if (parse_operand(operand_copy, out->instr, &out->operand) < 0) {
                    {
                        const char *prefix = "Invalid operand: ";
                        size_t prefix_len = strlen(prefix);
                        size_t error_cap = sizeof(out->error);
                        int avail = (error_cap > prefix_len + 1)
                            ? (int)(error_cap - prefix_len - 1)
                            : 0;
                        snprintf(out->error, error_cap, "Invalid operand: %.*s",
                                 avail, operand_copy);
                    }
                    out->error_column = (int)(operand_start - line) + 1;
                    out->type = LINE_ERROR;
                    return -1;
                }
            }
        } else if (out->type == LINE_INSTRUCTION && op_len == 0) {
            /* No operand - call parse_operand with NULL to set implied mode */
            parse_operand(NULL, out->instr, &out->operand);
        }
    } else if (out->type == LINE_INSTRUCTION) {
        /* No operand - call parse_operand with empty string to set correct mode */
        parse_operand(NULL, out->instr, &out->operand);
    }

    /* Apply deferred instruction suffix flags (.L/.W) after operand parsing */
    if (out->type == LINE_INSTRUCTION) {
        if (suffix_force_long) out->operand.force_long = true;
        if (suffix_force_abs) out->operand.force_abs = true;
    }

    /* Get comment - starts with ; or * */
    if (*p == ';' || *p == '*') {
        p++;
        skip_whitespace(&p);
        safe_strcpy(out->comment, p, sizeof(out->comment));
    } else if (*p == '\t' || tab_count >= 2) {
        /* Tab-separated comment (MPW style) */
        while (*p == '\t') p++;  /* Skip leading tabs */
        safe_strcpy(out->comment, p, sizeof(out->comment));
    }

    return 0;
}

/*===========================================================================
 * Operand Parsing
 *===========================================================================*/

int parse_operand(const char *operand_text, mnemonic_t mnemonic, operand_t *out) {
    if (!out) return -1;

    memset(out, 0, sizeof(operand_t));
    out->mode = AM_IMPLIED;

    if (!operand_text || !*operand_text) {
        /* No-operand accumulator forms: INA/DEA (INC/DEC) AND the shift/rotate
         * group ASL/LSR/ROL/ROR — `asl` is the standard implied-accumulator
         * spelling of `asl A` (opcode $0A). Without these here they fall through
         * as AM_IMPLIED, for which the shift/rotate opcodes don't exist, and the
         * assembler wrongly rejects valid `asl`/`lsr`/`rol`/`ror`. */
        if (mnemonic == I_INC || mnemonic == I_DEC ||
            mnemonic == I_ASL || mnemonic == I_LSR ||
            mnemonic == I_ROL || mnemonic == I_ROR) {
            out->mode = AM_ACCUMULATOR;
        }
        /* BRK/COP with no operand default to #$00 signature */
        else if (mnemonic == I_BRK || mnemonic == I_COP) {
            out->mode = AM_IMMEDIATE;
            safe_strcpy(out->expr_text, "0", sizeof(out->expr_text));
        }
        return 0;
    }

    /* Reject an operand made of nothing but prefix operators: `LDA #<`, `LDA #!`,
     * `LDA #|`, `LDA #-`.
     *
     * This has to happen HERE, while operand_text still carries the prefixes.
     * Downstream they are stripped, so codegen receives an empty expression string
     * and expr_evaluate takes its `if (!expr || !*expr) return 0` early exit -- a
     * resolved zero, reported as success. That is the same silent-miscompile class
     * as `LDA #$$$` (fixed in expressions.c) arriving by a different route, and a
     * check in codegen cannot catch it because by then the operators are gone.
     *
     * `*` is deliberately NOT in the set: it is the current-PC symbol, so `LDA *`
     * and `LDA #*` are legitimate. `$` is not in it either -- a bare `$` is caught
     * by the malformed-expression test instead.
     *
     * An operand must eventually name a value, so operators alone are never valid.
     * Implied-addressing instructions return above and never reach this. */
    {
        const char *q = operand_text;
        int ops = 0, other = 0;
        while (*q) {
            if (PARSE_ISSPACE(*q)) { q++; continue; }
            if (strchr("#<>^|!~+-", *q)) ops++;
            else { other++; break; }
            q++;
        }
        if (ops > 0 && other == 0) return -1;
    }

    safe_strcpy(out->expr_text, operand_text, sizeof(out->expr_text));

    const char *p = operand_text;
    skip_whitespace(&p);

    /* Handle block move instructions MVN/MVP: syntax is src,dest */
    if (mnemonic == I_MVN || mnemonic == I_MVP) {
        /* Ledger ASM-88.  The separating comma is the first one outside
         * parentheses and quotes: `mvn &SEGREF(seg,off),$00` (DSM-32) was
         * split inside the &SEGREF and refused as undefined. */
        const char *comma = NULL;
        {
            int depth = 0;
            char quote = 0;
            for (const char *c = p; *c; c++) {
                if (quote) { if (*c == quote) quote = 0; continue; }
                if (*c == '\'' || *c == '"') quote = *c;
                else if (*c == '(') depth++;
                else if (*c == ')') { if (depth > 0) depth--; }
                else if (*c == ',' && depth == 0) { comma = c; break; }
            }
        }
        if (comma) {
            /* Copy first expression (source bank) */
            size_t len1 = comma - p;
            if (len1 >= sizeof(out->expr_text)) len1 = sizeof(out->expr_text) - 1;
            strncpy(out->expr_text, p, len1);
            out->expr_text[len1] = '\0';
            /* Trim trailing whitespace */
            while (len1 > 0 && PARSE_ISSPACE(out->expr_text[len1-1])) {
                out->expr_text[--len1] = '\0';
            }

            /* Copy second expression (dest bank) */
            comma++;
            while (*comma && PARSE_ISSPACE(*comma)) comma++;
            safe_strcpy(out->expr_text2, comma, sizeof(out->expr_text2));
            /* Trim trailing whitespace */
            size_t len2 = strlen(out->expr_text2);
            while (len2 > 0 && PARSE_ISSPACE(out->expr_text2[len2-1])) {
                out->expr_text2[--len2] = '\0';
            }

            out->mode = AM_BLOCK_MOVE;
            return 0;
        }
    }

    /* Check for accumulator mode - only for instructions that support it:
     * ASL, LSR, ROL, ROR, INC, DEC.  Other instructions (STA, LDA, etc.)
     * should treat 'A' as a label reference, not the accumulator register. */
    if ((PARSE_TOUPPER(*p) == 'A') &&
        (p[1] == '\0' || PARSE_ISSPACE(p[1])) &&
        (mnemonic == I_ASL || mnemonic == I_LSR ||
         mnemonic == I_ROL || mnemonic == I_ROR ||
         mnemonic == I_INC || mnemonic == I_DEC)) {
        out->mode = AM_ACCUMULATOR;
        return 0;
    }

    /* Check for immediate mode */
    if (*p == '#') {
        /* PEA with # is MPW syntax - treat as absolute since PEA pushes 16-bit value */
        if (mnemonic == I_PEA) {
            out->mode = AM_ABSOLUTE;
        } else {
            out->mode = AM_IMMEDIATE;
        }
        p++;
        skip_whitespace(&p);

        /* Keep immediate selectors for codegen, which evaluates the unshifted
         * expression and preserves its relocation. ORCA/M SOPND/LB3--LB6 uses
         * <, >, ^ to select shifts 0, 8, 16; LONGA/LONGI still determine width.
         * These are distinct from byte-valued unary operators in data expressions.
         * PEA #<symbol already means an unshifted word and uses absolute mode. */
        if (*p == '<' && mnemonic == I_PEA) {
            out->force_dp = true;
            p++;
        } else if (*p == '|' || *p == '!') {
            out->force_abs = true;
            if (mnemonic != I_PEA) out->mode = AM_IMMEDIATE;  /* 16-bit immediate */
            p++;
        }

        /* Expression is rest of operand */
        safe_strcpy(out->expr_text, p, sizeof(out->expr_text));
        return 0;
    }

    /* Check for long indirect [ */
    if (*p == '[') {
        out->indirect_long = true;
        out->indirect = true;
        p++;
        skip_whitespace(&p);

        /* Find closing ] */
        const char *close = strchr(p, ']');
        if (!close) {
            return -1;  /* Missing ] */
        }

        /* Copy expression inside brackets */
        size_t len = close - p;
        if (len >= sizeof(out->expr_text)) len = sizeof(out->expr_text) - 1;
        strncpy(out->expr_text, p, len);
        out->expr_text[len] = '\0';

        p = close + 1;
        skip_whitespace(&p);

        /* Check for ,Y index */
        if (*p == ',' && PARSE_TOUPPER(p[1]) == 'Y') {
            out->index_reg = 'Y';
            out->mode = AM_DP_INDIRECT_LONG_Y;
        } else {
            out->mode = AM_DP_INDIRECT_LONG;
        }
        return 0;
    }

    /* Check for indirect ( */
    if (*p == '(') {
        out->indirect = true;
        p++;
        skip_whitespace(&p);

        /* Find closing ) at nesting depth 0 so `&SEGREF(seg,off),X`
         * is not truncated at the SEGREF close-paren (DSM-33). */
        const char *close = NULL;
        {
            int nest = 0;
            for (const char *q = p; *q; q++) {
                if (*q == '(' || *q == '[') nest++;
                else if (*q == ')' || *q == ']') {
                    if (nest == 0) { close = q; break; }
                    nest--;
                }
            }
        }
        if (!close) {
            return -1;  /* Missing ) */
        }

        /* Check for ,X inside parens: (expr,X).
         * Comma must be at nesting depth 0 so `&SEGREF(seg,off),X` is not
         * split on the SEGREF argument comma (DSM-33 WindMgr jsr (abs,X)). */
        const char *comma = NULL;
        {
            int nest = 0;
            for (const char *q = p; q < close; q++) {
                if (*q == '(' || *q == '[') nest++;
                else if (*q == ')' || *q == ']') { if (nest > 0) nest--; }
                else if (*q == ',' && nest == 0) { comma = q; break; }
            }
        }
        if (comma && comma < close) {
            size_t expr_len = comma - p;
            if (expr_len >= sizeof(out->expr_text)) expr_len = sizeof(out->expr_text) - 1;
            strncpy(out->expr_text, p, expr_len);
            out->expr_text[expr_len] = '\0';

            comma++;
            skip_whitespace(&comma);

            if (PARSE_TOUPPER(*comma) == 'X') {
                out->index_reg = 'X';
                out->mode = AM_DP_INDIRECT_X;
            } else if (PARSE_TOUPPER(*comma) == 'S') {
                out->index_reg = 'S';
                out->mode = AM_STACK_RELATIVE;
                /* Check for ),Y after (d,S) */
                p = close + 1;
                skip_whitespace(&p);
                if (*p == ',' && PARSE_TOUPPER(p[1]) == 'Y') {
                    out->mode = AM_SR_INDIRECT_Y;
                }
            }
        } else {
            /* Copy expression inside parens */
            size_t len = close - p;
            if (len >= sizeof(out->expr_text)) len = sizeof(out->expr_text) - 1;
            strncpy(out->expr_text, p, len);
            out->expr_text[len] = '\0';

            p = close + 1;
            skip_whitespace(&p);

            /* Check for ,Y after parens: (expr),Y */
            if (*p == ',' && PARSE_TOUPPER(p[1]) == 'Y') {
                out->index_reg = 'Y';
                out->mode = AM_DP_INDIRECT_Y;
            } else if (*p == '\0' || *p == ';') {
                /* Plain indirect - could be JMP ($xxxx) or LDA ($dp) */
                out->mode = AM_DP_INDIRECT;  /* Will be adjusted based on value */
            }
        }
        return 0;
    }

    /* Check for size forcing prefix */
    if (*p == '<') {
        out->force_dp = true;
        p++;
    } else if (*p == '|' || *p == '!') {
        out->force_abs = true;
        p++;
    } else if (*p == '>') {
        out->force_long = true;
        p++;
    }

    skip_whitespace(&p);

    /* Find index register suffix */
    const char *comma = strrchr(p, ',');
    if (comma) {
        const char *idx = comma + 1;
        while (*idx && PARSE_ISSPACE(*idx)) idx++;

        char reg = PARSE_TOUPPER(*idx);
        if (reg == 'X' || reg == 'Y' || reg == 'S') {
            out->index_reg = reg;

            /* Copy expression before comma */
            size_t len = comma - p;
            if (len >= sizeof(out->expr_text)) len = sizeof(out->expr_text) - 1;
            strncpy(out->expr_text, p, len);
            out->expr_text[len] = '\0';

            /* Tentative mode based on index */
            if (reg == 'X') {
                out->mode = AM_ABSOLUTE_X;  /* Could be DP,X - will adjust */
            } else if (reg == 'Y') {
                out->mode = AM_ABSOLUTE_Y;  /* Could be DP,Y - will adjust */
            } else if (reg == 'S') {
                out->mode = AM_STACK_RELATIVE;
            }
            return 0;
        }
    }

    /* Plain expression - absolute or direct page depending on value */
    safe_strcpy(out->expr_text, p, sizeof(out->expr_text));

    /* BRK and COP with an operand use immediate mode (signature byte) */
    if (mnemonic == I_BRK || mnemonic == I_COP) {
        out->mode = AM_IMMEDIATE;
    } else if (mnemonic == I_PEI) {
        /* PEI without parentheses is MPW syntax - always DP indirect */
        out->mode = AM_DP_INDIRECT;
    } else {
        out->mode = AM_ABSOLUTE;  /* Default, may be optimized to DP */
    }

    return 0;
}
