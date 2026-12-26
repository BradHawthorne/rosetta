/**
 * @file directives_internal.h
 * @brief Shared infrastructure for directive handler modules
 *
 * This header provides the shared types, macros, lookup tables, and helper
 * functions used by all dir_*.c category handler files.
 */

#ifndef ASMIIGS_DIRECTIVES_INTERNAL_H
#define ASMIIGS_DIRECTIVES_INTERNAL_H

#include "codegen.h"
#include "expression.h"
#include "lib65816_sim.h"
#include "debug_info.h"
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* Platform compatibility */
#ifdef _MSC_VER
#define strdup _strdup
/* Disable warning about mixing enum types (symbol_type_t | symbol_flags_t) */
#pragma warning(disable: 5287)
#else
#include <strings.h>  /* strcasecmp, strncasecmp on POSIX */
#endif

#if defined(__GNUC__) || defined(__clang__)
#define ROSETTA_UNUSED __attribute__((unused))
#else
#define ROSETTA_UNUSED
#endif

/*===========================================================================
 * API Compatibility Layer
 * Maps old-style symbol constants to lib65816_symbols.h types
 *===========================================================================*/

/* Symbol type aliases (cast to int to allow bitwise OR with flags) */
#define SYM_EQU       ((int)SYM_EQUATE)
#define SYM_GLOBAL    ((int)SYMF_EXPORTED << 8)
#define SYM_ABSOLUTE  ((int)SYMF_ABSOLUTE << 8)
#define SYM_CONSTANT  ((int)SYM_EQUATE)   /* Alias for constants */
#define SYM_DATA      ((int)SYM_LABEL)    /* Alias for data symbols */
#define SYM_RECORD    ((int)SYM_LABEL)    /* Alias for record types */
#define SYM_COMMON    ((int)SYM_LABEL)    /* Alias for common blocks */

/* Symbol flag aliases.
 *
 * Ledger ASM-07, fixed 2026-08-28.  Four macros here used to COLLIDE with real
 * enumerators in libs/lib65816/include/lib65816_symbols.h:
 *
 *     macro (old)       value    enumerator that owns that bit
 *     SYMF_CODE         0x0100   SYMF_DEF_WIDTH
 *     SYMF_ENTRY        0x0400   SYMF_DEF_X16
 *     SYMF_WEAK         0x0800   SYMF_MULTIDEF_REAL
 *     SYM_FLAG_COMMON   0x1000   SYMF_DSECT
 *
 * Each was originally commented "not in lib65816", which was true when written
 * and became false.  Because these are preprocessor macros and the enumerators
 * are not, the macro won in every unit including this header -- dir_data.c,
 * dir_structure.c, dir_symbol.c -- while assembler.c, which does not include
 * it, saw the real enum.  One identifier, two different bits, in one program,
 * and the compiler cannot warn about it.
 *
 * Two live consequences, not one:
 *
 *   1. define_record_bare_member() in dir_data.c set SYMF_ABSOLUTE | SYMF_WEAK,
 *      which in that unit meant SYMF_MULTIDEF_REAL -- so every ORCA RECORD
 *      member was tagged a genuine duplicate and the weak-override path in
 *      symbols.c never ran.  --strict-symbols, the flag SHARED_FOUNDATION.md
 *      tells every consumer to use, was therefore unusable on any ORCA source
 *      containing a RECORD, which is most GS/OS source.
 *
 *   2. SYMF_CODE and SYMF_ENTRY are WRITE-ONLY here -- nothing ever tests them
 *      -- so setting them did nothing useful and silently set SYMF_DEF_WIDTH
 *      and SYMF_DEF_X16, which ARE read.  The width-tracking flags were being
 *      corrupted as a side effect of a flag nobody reads.
 *
 * Resolution: SYMF_WEAK is deleted, so all units now see the real enumerator
 * (0x80) and mean the same thing by it.  The three genuinely asmiigs-private
 * flags are renamed ASMDIR_* and moved above the range lib65816 uses, so a
 * future enumerator cannot collide with them silently again.
 */
#define SYMF_EXTERNAL      SYMF_IMPORTED
#define SYM_FLAG_EXTERNAL  SYMF_IMPORTED

/* asmiigs-private symbol flags.  Deliberately above 0xFFFF: every bit
 * lib65816's symbol_flags_t currently defines is at or below 0x8000, so this
 * range is reserved for the assembler's own bookkeeping.  If lib65816 ever
 * grows past 0x8000 the static assertion below fails at compile time rather
 * than producing another silent collision. */
#define ASMDIR_SYMF_CODE    0x010000  /* directive said this label is code   */
#define ASMDIR_SYMF_ENTRY   0x020000  /* directive marked it an entry point  */
#define ASMDIR_SYM_COMMON   0x040000  /* FORTRAN-style COMMON block          */

/* Ledger ASM-07 acceptance (b): prove no asmiigs-private flag can overlap a
 * lib65816 enumerator.  SYMF_PROC_LOCAL is the highest bit lib65816 defines;
 * if a new one is added above it, this stops the build. */
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(SYMF_PROC_LOCAL < ASMDIR_SYMF_CODE,
               "ASM-07: a lib65816 symbol flag has grown into the range "
               "reserved for asmiigs-private ASMDIR_* flags -- move the "
               "ASMDIR_* values up, do not let them overlap");
_Static_assert((ASMDIR_SYMF_CODE & ASMDIR_SYMF_ENTRY) == 0 &&
               (ASMDIR_SYMF_CODE & ASMDIR_SYM_COMMON) == 0 &&
               (ASMDIR_SYMF_ENTRY & ASMDIR_SYM_COMMON) == 0,
               "ASM-07: asmiigs-private flags must not overlap each other");
#endif

/* Case-insensitive string compare for Windows */
#ifdef _MSC_VER
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
#define strtok_r strtok_s
#endif

/* Helper macros to access symbol fields via flags (for old-style code) */
#define sym_is_exported(sym) ((sym)->flags & SYMF_EXPORTED)
#define sym_is_local(sym)    ((sym)->type == SYM_LOCAL)
#define sym_is_weak(sym)     ((sym)->flags & SYMF_WEAK)
#define sym_get_size(sym)    (0)  /* Size not tracked in symbol_t */

/* Helper macro to get logical PC (accounting for PHASE mode)
 * Prefer codegen_logical_pc() inline function from codegen.h */
#define GET_LOGICAL_PC(gen) codegen_logical_pc(gen)

/*===========================================================================
 * Character Class Lookup Table
 * Bits: 0x01=space, 0x02=digit, 0x04=alpha, 0x08=alnum, 0x10=hexdigit
 *===========================================================================*/

#define DIR_CC_SPACE   0x01
#define DIR_CC_DIGIT   0x02
#define DIR_CC_ALPHA   0x04
#define DIR_CC_ALNUM   (DIR_CC_DIGIT | DIR_CC_ALPHA)
#define DIR_CC_XDIGIT  0x10

static const uint8_t g_dir_charclass[256] = {
    /* 0x00-0x0F: control chars (tab, LF, VT, FF, CR are whitespace) */
    0, 0, 0, 0, 0, 0, 0, 0, 0, DIR_CC_SPACE, DIR_CC_SPACE, DIR_CC_SPACE, DIR_CC_SPACE, DIR_CC_SPACE, 0, 0,
    /* 0x10-0x1F: control chars */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x20-0x2F: space ! " # $ % & ' ( ) * + , - . / */
    DIR_CC_SPACE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x30-0x3F: 0-9 : ; < = > ? */
    DIR_CC_DIGIT|DIR_CC_XDIGIT, DIR_CC_DIGIT|DIR_CC_XDIGIT, DIR_CC_DIGIT|DIR_CC_XDIGIT, DIR_CC_DIGIT|DIR_CC_XDIGIT,
    DIR_CC_DIGIT|DIR_CC_XDIGIT, DIR_CC_DIGIT|DIR_CC_XDIGIT, DIR_CC_DIGIT|DIR_CC_XDIGIT, DIR_CC_DIGIT|DIR_CC_XDIGIT,
    DIR_CC_DIGIT|DIR_CC_XDIGIT, DIR_CC_DIGIT|DIR_CC_XDIGIT, 0, 0, 0, 0, 0, 0,
    /* 0x40-0x4F: @ A-O */
    0, DIR_CC_ALPHA|DIR_CC_XDIGIT, DIR_CC_ALPHA|DIR_CC_XDIGIT, DIR_CC_ALPHA|DIR_CC_XDIGIT, DIR_CC_ALPHA|DIR_CC_XDIGIT,
    DIR_CC_ALPHA|DIR_CC_XDIGIT, DIR_CC_ALPHA|DIR_CC_XDIGIT, DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA,
    DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA,
    /* 0x50-0x5F: P-Z [ \ ] ^ _ */
    DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA,
    DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA, 0, 0, 0, 0, 0,
    /* 0x60-0x6F: ` a-o */
    0, DIR_CC_ALPHA|DIR_CC_XDIGIT, DIR_CC_ALPHA|DIR_CC_XDIGIT, DIR_CC_ALPHA|DIR_CC_XDIGIT, DIR_CC_ALPHA|DIR_CC_XDIGIT,
    DIR_CC_ALPHA|DIR_CC_XDIGIT, DIR_CC_ALPHA|DIR_CC_XDIGIT, DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA,
    DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA,
    /* 0x70-0x7F: p-z { | } ~ DEL */
    DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA,
    DIR_CC_ALPHA, DIR_CC_ALPHA, DIR_CC_ALPHA, 0, 0, 0, 0, 0,
    /* 0x80-0xFF: high bytes (all zero) */
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0
};

/* Fast character class macros */
#define DIR_ISSPACE(c)  (g_dir_charclass[(uint8_t)(c)] & DIR_CC_SPACE)
#define DIR_ISDIGIT(c)  (g_dir_charclass[(uint8_t)(c)] & DIR_CC_DIGIT)
#define DIR_ISALPHA(c)  (g_dir_charclass[(uint8_t)(c)] & DIR_CC_ALPHA)
#define DIR_ISALNUM(c)  (g_dir_charclass[(uint8_t)(c)] & DIR_CC_ALNUM)
#define DIR_ISXDIGIT(c) (g_dir_charclass[(uint8_t)(c)] & DIR_CC_XDIGIT)

/* Hex digit value lookup (0xFF = invalid) */
static const uint8_t g_dir_hexval[256] = {
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
      0,  1,  2,  3,  4,  5,  6,  7,  8,  9,255,255,255,255,255,255,
    255, 10, 11, 12, 13, 14, 15,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255, 10, 11, 12, 13, 14, 15,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255
};

#define DIR_HEXVAL(c) (g_dir_hexval[(uint8_t)(c)])

/* Lowercase lookup table */
static const uint8_t g_dir_tolower[256] = {
    0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,
    32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,
    64,'a','b','c','d','e','f','g','h','i','j','k','l','m','n','o',
    'p','q','r','s','t','u','v','w','x','y','z',91,92,93,94,95,
    96,'a','b','c','d','e','f','g','h','i','j','k','l','m','n','o',
    'p','q','r','s','t','u','v','w','x','y','z',123,124,125,126,127,
    128,129,130,131,132,133,134,135,136,137,138,139,140,141,142,143,
    144,145,146,147,148,149,150,151,152,153,154,155,156,157,158,159,
    160,161,162,163,164,165,166,167,168,169,170,171,172,173,174,175,
    176,177,178,179,180,181,182,183,184,185,186,187,188,189,190,191,
    192,193,194,195,196,197,198,199,200,201,202,203,204,205,206,207,
    208,209,210,211,212,213,214,215,216,217,218,219,220,221,222,223,
    224,225,226,227,228,229,230,231,232,233,234,235,236,237,238,239,
    240,241,242,243,244,245,246,247,248,249,250,251,252,253,254,255
};

#define DIR_TOLOWER(c) (g_dir_tolower[(uint8_t)(c)])

/* Uppercase lookup table */
static const uint8_t g_dir_toupper[256] = {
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

#define DIR_TOUPPER(c) (g_dir_toupper[(uint8_t)(c)])

/*===========================================================================
 * Parsing Helper Functions
 *===========================================================================*/

static inline ROSETTA_UNUSED void dir_skip_space(const char **p) {
    while (**p && DIR_ISSPACE(**p)) (*p)++;
}

static inline ROSETTA_UNUSED size_t dir_parse_until(const char **p, char delim, char *buf, size_t max) {
    size_t len = 0;
    while (**p && **p != delim && len < max - 1) {
        buf[len++] = *(*p)++;
    }
    buf[len] = '\0';
    return len;
}

static inline ROSETTA_UNUSED void dir_skip_until(const char **p, char delim) {
    while (**p && **p != delim) (*p)++;
}

/* Simple djb2 hash for short strings (case-insensitive) */
static inline ROSETTA_UNUSED uint32_t dir_strhash(const char *s) {
    uint32_t h = 5381;
    while (*s) h = ((h << 5) + h) + DIR_TOLOWER(*s++);
    return h;
}

/*===========================================================================
 * Directive Types
 *===========================================================================*/

typedef enum {
    DIR_UNKNOWN,
    /* Data */
    DIR_DB, DIR_DW, DIR_DL, DIR_DL4, DIR_DA, DIR_DS, DIR_HEX, DIR_ASC, DIR_STR,
    DIR_DC, DIR_DCB, DIR_DSW, DIR_DSL, DIR_DCBW, DIR_DCBL, DIR_ASCIZ,
    /* Segment */
    DIR_ORG, DIR_ALIGN, DIR_SEG, DIR_ENDS,
    DIR_PROC, DIR_ENDP, DIR_START, DIR_KIND, DIR_SEGNAME,
    /* Symbol */
    DIR_EQU, DIR_SET, DIR_ENTRY, DIR_EXTERN,
    /* CPU Mode */
    DIR_LONGA, DIR_LONGI, DIR_MX, DIR_LONGX,
    /* Conditional */
    DIR_IF, DIR_IFDEF, DIR_IFNDEF, DIR_ELSE, DIR_ENDIF,
    /* Include */
    DIR_INCLUDE, DIR_INCBIN, DIR_COPY, DIR_LOAD,
    /* Macro */
    DIR_MACRO, DIR_ENDM, DIR_MEXIT, DIR_MACRO_ARGS,
    /* Macro Local Variables (MPW) */
    DIR_LCLA, DIR_LCLC, DIR_LCLB,
    DIR_GBLA, DIR_GBLC, DIR_GBLB,
    DIR_SETA, DIR_SETC, DIR_SETB,
    DIR_AIF, DIR_AGO, DIR_ANOP,
    /* Listing Control */
    DIR_LIST, DIR_NOLIST, DIR_PRINT, DIR_TITLE, DIR_PAGE, DIR_PAGESIZE, DIR_NAME, DIR_GEN,
    /* Data Format */
    DIR_STRING, DIR_MSB, DIR_BLANKS,
    /* Case Control */
    DIR_CASE,
    /* Data Structures */
    DIR_RECORD, DIR_ENDR, DIR_DSECT, DIR_DEND, DIR_WITH, DIR_ENDWITH,
    /* Processor Mode */
    DIR_MACHINE,
    /* Validation */
    DIR_CODECHK, DIR_DATACHK, DIR_DYNCHK,
    /* Control */
    DIR_END, DIR_ERROR, DIR_ASSERT,
    /* Project Metadata */
    DIR_VERSION, DIR_PROJECT, DIR_BUILD,
    /* Symbol Export */
    DIR_DUMP,
    /* Visualization */
    DIR_MEMMAP,
    /* Testing Framework */
    DIR_TEST, DIR_ENDTEST, DIR_CHECK, DIR_TESTRUN,
    /* Hardware Requirements */
    DIR_PERIPHERAL,
    /* Optimization */
    DIR_OPTIMIZE,
    /* Debug Support */
    DIR_DEBUG_BP, DIR_DEBUG_WATCH, DIR_DEBUG_TRACE,
    /* Emulator Integration */
    DIR_EMULATE, DIR_EMULATE_END, DIR_TIMING_START, DIR_TIMING_END,
    /* ROM Patching */
    DIR_ROMPATCH,
    /* Toolbox Integration */
    DIR_TOOLBOX_VALIDATE, DIR_MLIWARN,
    /* C-TOOL: _TOOL self-numbering typed toolbox-call statement (master plan) */
    DIR_TOOL,
    /* C-GSOSREC: class-1 GS/OS param-block builder + caller with auto-reloc
     * @ptr pointer fields (master plan item C-GSOSREC, pain-8). */
    DIR_GSOSREC, DIR_GSOSCALL,
    /* Graphics */
    DIR_PALETTE, DIR_SHR_SCREEN, DIR_INTERLEAVE,
    /* Disk Image */
    DIR_DISKIMAGE,
    /* Debug Symbols */
    DIR_DEBUG_SYMBOLS,
    /* Resource Fork */
    DIR_RESOURCE, DIR_INCRES,
    /* Symbol Visibility (explicit) */
    DIR_IMPORT_SYM, DIR_EXPORT_SYM,
    /* Alignment */
    DIR_ALIGNFILL,
    /* Bank/Address Manipulation */
    DIR_BANKBYTES, DIR_HIBYTES, DIR_LOBYTES,
    /* Output Control */
    DIR_OBJFILE, DIR_OBJEND,
    /* Checksum Directives */
    DIR_CRC16,
    /* Addressing Mode Control */
    DIR_ABSADDR, DIR_RELADDR, DIR_DPADDR,
    /* Symbol Introspection */
    DIR_SIZEOF, DIR_TYPEOF,
    /* User Messages */
    DIR_WARN, DIR_INFO,
    /* Build Output */
    DIR_ECHO, DIR_PUTS,
    /* Direct Page Control */
    DIR_SETDP, DIR_DPAGE,
    /* Scope Control */
    DIR_SCOPE, DIR_ENDSCOPE, DIR_LOCAL,
    /* Register Assumptions */
    DIR_ASSUME,
    /* MPW-Style Segment Control */
    DIR_SEGMENT, DIR_ENDSEGMENT,
    /* Resource Definition */
    DIR_RDEF, DIR_REND,
    /* Enhanced Symbol Visibility */
    DIR_IMPORT_WEAK, DIR_EXPORT_WEAK,
    /* Local References */
    DIR_LREF,
    /* Code/Data Repetition */
    DIR_REPEAT, DIR_ENDREP,
    /* External Segment References */
    DIR_USING, DIR_STRONG,
    /* Processor State */
    DIR_LONGA_ON, DIR_LONGA_OFF, DIR_LONGI_ON, DIR_LONGI_OFF,
    /* Typed Import/Export */
    DIR_IMPORT_TYPED, DIR_EXPORT_TYPED,
    /* Common Blocks */
    DIR_SETCOM, DIR_COMMON,
    /* Global Equates */
    DIR_GEQU,
    /* Function/Segment Attributes */
    DIR_KINDRTN, DIR_PRIVATE, DIR_DYNAMIC, DIR_DATA, DIR_PRIVDATA, DIR_DSK, DIR_DP,
    /* Bank Configuration */
    DIR_BANKSIZE, DIR_ENTRYPOINT,
    /* Enhanced Alignment */
    DIR_ALIGN256, DIR_ALIGNBANK,
    /* Long/Extended Constants */
    DIR_LCONST, DIR_DCONST,
    /* Character Mapping */
    DIR_CHARMAP, DIR_CHARMAP_RESET,
    /* Structure Definitions */
    DIR_STRUCT, DIR_ENDSTRUCT, DIR_FIELD,
    /* Union Definitions */
    DIR_UNION, DIR_ENDUNION,
    /* Enumeration Definitions */
    DIR_ENUM, DIR_ENDENUM, DIR_ENUMVAL,
    /* Namespace Control */
    DIR_NAMESPACE, DIR_ENDNAMESPACE,
    /* Structure Introspection */
    DIR_OFFSETOF,
    /* Bit-Level Structures */
    DIR_BITFIELD, DIR_ENDBITS,
    /* Symbol Aliasing */
    DIR_ALIAS,
    /* Optimizer Hints */
    DIR_VOLATILE, DIR_NOVOLATILE,
    /* Library Requirements */
    DIR_LIBRARY, DIR_LIBPATH,
    /* Validation Directives */
    DIR_ASSERT_RANGE, DIR_ASSERT_ALIGN,
    /* Memory Fill */
    DIR_FILL, DIR_FILLTO,
    /* Message Directives */
    DIR_WARNING, DIR_MESSAGE,
    /* Number Base */
    DIR_RADIX,
    /* String/Comment Control */
    DIR_STRL, DIR_CSTR, DIR_PSTR, DIR_PSTR2, DIR_GSTR, DIR_SETDELIM,
    /* Ledger ASM-13: EVEN, ODD, ADDR and DBYTE were in the parser's whitelist
     * with NO directive-table entry at all, so they parsed as directives and
     * then matched nothing -- emitting zero bytes with rc=0.  `DB $01 / EVEN /
     * lbl DB $02` left `lbl` at an ODD address. */
    DIR_EVEN, DIR_ODD, DIR_ADDR, DIR_DBYTE,
    /* Character Encoding */
    DIR_CHARSET, DIR_HIGHBIT,
    /* Code Repetition */
    DIR_REPT, DIR_TIMES,
    /* Local Scoping */
    DIR_PUSHS, DIR_POPS,
    /* Warning Control */
    DIR_NOWARN,
    /* Structure Definitions (extended) */
    DIR_SIZEOF_STRUCT, DIR_ENDU, DIR_ALIGNFIELD,
    /* Enhanced Expressions */
    DIR_ALIGNOF,
    /* Compile-Time Assertions */
    DIR_STATIC_ASSERT, DIR_COMPILE_IF, DIR_COMPILE_ERROR, DIR_COMPILE_WARN,
    /* Repeat Blocks and String Functions */
    DIR_IRP, DIR_IRPC, DIR_EXITM,
    DIR_STRLEN, DIR_SUBSTR, DIR_CATSTR, DIR_INSTR, DIR_PURGE,
    /* Code Phasing */
    DIR_PHASE, DIR_DEPHASE,
    /* MPW Structured Assembly */
    DIR_GOTO, DIR_ENDF,
    /* MPW CPU Mode Code-Emitting Pseudo-Instructions */
    DIR_SHORTM_EMIT, DIR_LONGM_EMIT, DIR_SHORTAX_EMIT, DIR_LONGAX_EMIT,
    /* MPW Debug/Listing Directives */
    DIR_WRITELN, DIR_WRITE,
    /* ORCA/M and APW: macro note with an error level, maximum tolerated level (ASM-196) */
    DIR_MNOTE, DIR_MERR,
    /* MPW Equate Data Structure Directives */
    DIR_EQUSECT, DIR_EQUORG, DIR_EQUDS, DIR_EQUDS_B, DIR_EQUDS_W, DIR_EQUDS_L, DIR_EQUDS_A, DIR_ENDSECT,
    /* MPW Macro Loop Directives */
    DIR_ACTR, DIR_ENDW,
    /* MPW raw opcode emission: OPCODE[.size] mnemonic */
    DIR_OPCODE,
    /* MPW IIgs GSFirmware-style mode-change emit pseudos:
     * IND8 emits SEP #$10 (8-bit index), IND16 emits REP #$10 (16-bit). */
    DIR_SHORTX_EMIT,
    DIR_LONGX_EMIT,
    /* ORCA/M mode-change directives: "short m" = SHORTM, "long x" = LONGX,
     * "short mx"/"short m,x" = SHORTAX, "long a" = LONGM (A == M alias),
     * "long i" = LONGX (I == X alias).  The directive handler parses the
     * operand text and dispatches to the correct SHORTM/etc variant. */
    DIR_ORCA_SHORT,
    DIR_ORCA_LONG,
    /* ORCA/M setcom: set comment column.  Purely cosmetic — accepted and
     * ignored so gno-master sources parse cleanly. */
    DIR_ORCA_SETCOM,
    /* ORCA/M keep: output-file name hint (no-op for our linker flow) */
    DIR_ORCA_KEEP,
    /* ORCA/M ph2/ph4/pl2/pl4 — push/pull 2 or 4 bytes on the stack.
     *   ph2 #val   -> pea val
     *   ph2 addr   -> lda addr; pha
     *   ph4 #val   -> pea >val; pea <val
     *   ph4 addr   -> pei? or lda addr+2/pha/lda addr/pha
     *   pl2 addr   -> pla; sta addr
     *   pl4 addr   -> pla; sta addr; pla; sta addr+2
     * Operand parsing happens in the handler. */
    DIR_ORCA_PH2,
    DIR_ORCA_PH4,
    DIR_ORCA_PL2,
    DIR_ORCA_PL4,
    /* MPW DSect section-size pseudo: "label DSectSize" sets label to current PC */
    DIR_DSECTSIZE,
    /* MPW CheckSize: "CheckSize symbol,max" — asserts symbol <= max */
    DIR_CHECKSIZE,
    /* MPW SETDBR: sets assumed data-bank register (addressing-mode hint) */
    DIR_SETDBR
} directive_id_t;

/*===========================================================================
 * Stub Functions for Missing APIs
 *===========================================================================*/

/* Ledger ASM-12.  These were no-op stubs: `{ (void)gen; (void)msg; }`.  Code in
 * the directive layer that LOOKS like validation did nothing at all -- `WITH`
 * with no operand, `ENDWITH` without a matching `WITH`, and ten `WITH`s against
 * an 8-slot table all produced no output and rc=0.
 *
 * They route to the real reporters now.  Note the shadowing: `assembler.c` has
 * its own `report_error(asm_context_t *, const char *)` -- a different signature
 * on a different type -- so a reader who greps the name finds a working function
 * and a stub with the same spelling.  That is how this survived. */
static inline ROSETTA_UNUSED void report_error(codegen_t *gen, const char *msg, ...) {
    if (!gen) return;
    char buf[512];
    va_list ap;
    va_start(ap, msg);
    vsnprintf(buf, sizeof(buf), msg ? msg : "error", ap);
    va_end(ap);
    codegen_error(gen, gen->current_line, "%s", buf);
    /* Ledger ASM-12 acceptance: the diagnostic must also reach the EXIT CODE.
     * `codegen_error` alone only counted into `gen->errors`, which could once be
     * kept out of the exit (removed, ASM-199) -- then the message appeared and
     * the assembly still succeeded (ASM-05, LNK-02). A
     * directive that reports an error has, by definition, no correct output. */
    gen->fatal_errors++;
}
static inline ROSETTA_UNUSED void report_warning(codegen_t *gen, const char *msg, ...) {
    if (!gen) return;
    char buf[512];
    va_list ap;
    va_start(ap, msg);
    vsnprintf(buf, sizeof(buf), msg ? msg : "warning", ap);
    va_end(ap);
    codegen_warning(gen, gen->current_line, "%s", buf);
}
static inline ROSETTA_UNUSED int symtab_count(symbol_table_t *t) { return t ? (int)t->symbol_count : 0; }
static inline ROSETTA_UNUSED symbol_t* symtab_get_by_index(symbol_table_t *t, int idx) { (void)t; (void)idx; return NULL; }
static inline ROSETTA_UNUSED void emit_byte(codegen_t *gen, uint8_t b) { uint8_t buf[1] = {b}; codegen_emit(gen, buf, 1); }

/* symbol_table_add takes combined type|flags in 4th argument */
static inline ROSETTA_UNUSED symbol_t* symbol_table_add(symbol_table_t *t, const char *name, uint32_t val, int type_flags) {
    symbol_type_t type = (symbol_type_t)(type_flags & 0xFF);
    symbol_flags_t flags = (symbol_flags_t)(type_flags >> 8);
    return symtab_define(t, name, val, type, flags);
}

static inline ROSETTA_UNUSED symbol_t* dir_define_symbol(codegen_t *gen, const char *name,
                                                         uint32_t value, symbol_type_t type,
                                                         symbol_flags_t flags) {
    if (!gen || !gen->symbols || !name || !*name) return NULL;

    if (gen->current_file && gen->current_line > 0) {
        return symtab_define_at(gen->symbols, name, value, type, flags,
                                gen->current_file, (uint32_t)gen->current_line);
    }

    return symtab_define(gen->symbols, name, value, type, flags);
}

/*===========================================================================
 * Helper Functions
 *===========================================================================*/

static inline ROSETTA_UNUSED int dir_parse_string_operand(const char *operand, uint8_t *buf, size_t max_len,
                                                           size_t *out_len, bool high_bit) {
    if (!operand || !buf || !out_len) return -1;
    *out_len = 0;
    const char *p = operand;
    while (*p && DIR_ISSPACE(*p)) p++;
    char delim = *p;
    if (delim != '"' && delim != '\'') return -1;
    p++;
    while (*p && *p != delim && *out_len < max_len) {
        uint8_t c = (uint8_t)*p;
        if (high_bit) c |= 0x80;
        buf[(*out_len)++] = c;
        p++;
    }
    return 0;
}

static inline ROSETTA_UNUSED int dir_parse_hex_operand(const char *operand, uint8_t *buf, size_t max_len,
                                                        size_t *out_len) {
    if (!operand || !buf || !out_len) return -1;
    *out_len = 0;
    const char *p = operand;
    while (*p && *out_len < max_len) {
        while (*p && DIR_ISSPACE(*p)) p++;
        if (!*p) break;
        if (!DIR_ISXDIGIT(p[0]) || !DIR_ISXDIGIT(p[1])) break;
        buf[(*out_len)++] = (uint8_t)((DIR_HEXVAL(p[0]) << 4) | DIR_HEXVAL(p[1]));
        p += 2;
    }
    return 0;
}

static inline ROSETTA_UNUSED func_return_kind_t dir_return_kind_from_mnemonic(const char *mnemonic) {
    if (!mnemonic) return FUNC_RETURN_UNKNOWN;
    if (strcasecmp_portable(mnemonic, "FUNC") == 0) return FUNC_RETURN_SHORT;
    if (strcasecmp_portable(mnemonic, "PROC") == 0 ||
        strcasecmp_portable(mnemonic, "PROCNAME") == 0 ||
        strcasecmp_portable(mnemonic, "START") == 0) return FUNC_RETURN_LONG;
    return FUNC_RETURN_UNKNOWN;
}

/*===========================================================================
 * Handler Function Prototypes
 *===========================================================================*/

/* Ledger ASM-04.  `codegen_emit()` gates on `in_dsect` / `in_record`, so
 * `DC`/`DB`/`DW` correctly emit nothing inside a dummy section.  Every
 * RESERVATION and FILL directive -- `DS`, `DCB`, `FILL`, `ALIGN` and the DS
 * width variants -- instead called `omf_segment_append_byte()` directly and
 * advanced the PC by hand, bypassing that gate.  `DS` is the directive one
 * actually uses inside a DSECT, so a template emitted real bytes:
 *
 *     NOP / DSECT 0 / f1 DS 4 / f2 DS 2 / DEND / LDA #$01
 *       ->  ea 00 00 00 00 00 00 a9 01      (six phantom bytes)
 *
 * `DEND` then restores the PC, so the symbol table and the file offsets
 * disagree for everything that follows -- silently.
 *
 * One gate, not thirteen: every fill site goes through this.  It deliberately
 * does NOT add a `layout_only` or `pass` condition -- those are already handled
 * at each call site, and folding them in here would change emitted bytes on
 * sources that have no DSECT at all. */
/* Ledger ASM-09. A RECORD/DSECT member is an assembly-time OFFSET. It has no
 * address, no storage and nothing for a linker to resolve, but both member
 * definers -- `define_record_member` (dir_data.c) and `define_record_meta`
 * (dir_structure.c) -- marked it SYMF_EXPORTED, so every template field became
 * an `$E6` GLOBAL in `~MAIN`.
 *
 * Measured: `AD35driver`'s `~MAIN` grew from 61 to 2,699 bytes and from 1 to 104
 * globals; a six-byte program produced a 251-byte object, roughly 174 bytes of
 * it record globals. Two objects sharing a header emit the whole set twice, and
 * when the two definitions disagree the linker silently keeps one value with
 * rc=0 and no message (LNK-06).
 *
 * The flag lives here, in one place, because the two definers drifting apart is
 * the shape of half this ledger. A build that imports a template offset across
 * modules fails loudly at link time.  The opt-in back to exporting,
 * ROSETTA_EXPORT_RECORD_MEMBERS, was removed by ledger ASM-186: nothing used it,
 * and MPW keeps template names in the assembler. */
/* Defined in dir_structure.c so the bare-label path in assembler.c uses
 * the same switch.  A second copy is how GSOS61-38 stayed exported after
 * the DS path stopped. */
symbol_flags_t asmdir_record_member_flags(void);

static inline void dir_fill_byte(codegen_t *gen, uint8_t value)
{
    if (!gen || !gen->out_seg) return;
    if (gen->in_dsect || gen->in_record) return;   /* template: reserve, emit nothing */
    codegen_put_byte(gen, value);
}

/* A fill run's length is only trustworthy once its expression resolves.  Pass 1
 * and every layout-settle walk evaluate `DCB.B $96-XB,0` against a symbol table
 * that is still moving, so the count can be a negative value wrapped into
 * uint32 (`DCB.B -1` arrives as 4,294,967,295).  The location counter takes the
 * wrapped count as a (negative) displacement, which is the estimate the next
 * walk needs; but writing 4 GB of fill for it is not -- `DCB.B -1,0` cost 7 s
 * per walk, and NuMustang.aii (whose card-code pad goes negative in a walk)
 * ran for minutes.  dir_count_is_bad() reports the same runs as errors on the
 * final emit pass; this bound is its emit-side twin, so a run past it is never
 * written. */
#define DIR_FILL_RUN_MAX 0x1000000u
static inline void dir_fill_run(codegen_t *gen, uint32_t count, uint8_t value)
{
    if (count > DIR_FILL_RUN_MAX) return;
    for (uint32_t i = 0; i < count; i++) dir_fill_byte(gen, value);
}

int dir_process_data(codegen_t *gen, const parsed_line_t *line,
                     directive_id_t dir, const char *label,
                     const char *operand, expr_context_t *expr_ctx);

int dir_process_segment(codegen_t *gen, const parsed_line_t *line,
                        directive_id_t dir, const char *label,
                        const char *operand, expr_context_t *expr_ctx);

int dir_process_symbol(codegen_t *gen, const parsed_line_t *line,
                       directive_id_t dir, const char *label,
                       const char *operand, expr_context_t *expr_ctx);

int dir_process_structure(codegen_t *gen, const parsed_line_t *line,
                          directive_id_t dir, const char *label,
                          const char *operand, expr_context_t *expr_ctx);

int dir_process_control(codegen_t *gen, const parsed_line_t *line,
                        directive_id_t dir, const char *label,
                        const char *operand, expr_context_t *expr_ctx);

int dir_process_rosetta(codegen_t *gen, const parsed_line_t *line,
                        directive_id_t dir, const char *label,
                        const char *operand, expr_context_t *expr_ctx);

/* Ledger ASM-24: parser.c's `is_directive` defers to the dispatch table.
 * See the comment on the definition in directives.c. */
bool directive_table_has(const char *name);

#endif /* ASMIIGS_DIRECTIVES_INTERNAL_H */
