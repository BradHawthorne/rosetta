/**
 * @file directive_table.c
 * @brief The directive NAME table and its lookup, in one translation unit.
 *
 * Ledger ASM-24.  This lived inside `directives.c` beside the handlers, and
 * `parser.c` kept a SECOND list of the same names -- 224 of which had drifted
 * out of step, so their handlers could not be reached from source at all.
 * `is_directive` now asks this table directly, which removes the second list
 * as a thing that can drift.
 *
 * It is split out rather than left in `directives.c` because `lspiigs`
 * compiles `parser.c` WITHOUT the dispatcher: linking the whole handler tree
 * into the language server to answer "is this word a directive" would be the
 * wrong trade.  This file has no dependencies beyond the id enum.
 */
#include "directives_internal.h"
#include "platform_compat.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define DIR_HASH_SIZE 251  /* Prime for ~260 directives */

typedef struct dir_hash_entry {
    struct dir_hash_entry *next;
    const char            *name;
    int                    table_index;
} dir_hash_entry_t;

static dir_hash_entry_t* dir_hash_table[DIR_HASH_SIZE];
static dir_hash_entry_t* dir_hash_entries = NULL;
static size_t dir_hash_entry_count = 0;
static bool dir_hash_initialized = false;

/* djb2 hash - case insensitive, skip leading period */
static unsigned int dir_hash(const char *name) {
    unsigned int hash = 5381;
    if (*name == '.') name++;  /* Skip leading period */
    unsigned char c;
    while ((c = (unsigned char)*name++)) {
        hash = ((hash << 5) + hash) + DIR_TOLOWER(c);
    }
    return hash % DIR_HASH_SIZE;
}

/*===========================================================================
 * Directive Name-to-ID Mapping Table
 *===========================================================================*/

typedef struct {
    const char   *name;
    directive_id_t id;
} directive_entry_t;

static const directive_entry_t directive_table[] = {
    /* Data directives */
    {"DC", DIR_DC},  /* ORCA-style DC I1/I2/I4/C/H - must be before DC.B etc */
    {"DB", DIR_DB}, {"BYTE", DIR_DB}, {"DFB", DIR_DB}, {"DC.B", DIR_DB},
    {"DW", DIR_DW}, {"WORD", DIR_DW}, {"DFW", DIR_DW}, {"DC.W", DIR_DW}, {"DA", DIR_DA}, {"DC.A", DIR_DA},
    /* ADR = 3-byte (24-bit) address -> DIR_DL (u24). DL/LONG/ADRL/DC.L = 4-byte
     * long -> DIR_DL4 (u32 + reloc for a lone symbol). Splitting them fixes the
     * FST dispatch-header DC.L pointers (were 3-byte + un-relocated). */
    {"DL", DIR_DL4}, {"LONG", DIR_DL4}, {"ADR", DIR_DL}, {"ADRL", DIR_DL4}, {"DC.L", DIR_DL4},
    {"DS", DIR_DS}, {"RES", DIR_DS}, {"DS.B", DIR_DS}, {"BLOCK", DIR_DS},
    {"DS.W", DIR_DSW},
    {"DS.L", DIR_DSL},
    {"HEX", DIR_HEX},
    {"ASC", DIR_ASC}, {"STR", DIR_STR},
    {"ASCIZ", DIR_ASCIZ}, {".ASCIZ", DIR_ASCIZ},
    {"DCB", DIR_DCB}, {"DCB.B", DIR_DCB},
    {"DCB.W", DIR_DCBW},
    {"DCB.L", DIR_DCBL},

    /* Segment/procedure directives */
    {"ORG", DIR_ORG}, {"ALIGN", DIR_ALIGN},
    {"SEG", DIR_SEG}, {"SEGMENT", DIR_SEG}, {"SECTION", DIR_SEG}, {"STACKDP", DIR_SEG},
    {"ENDS", DIR_ENDS}, {"ENDSEG", DIR_ENDS},
    {"PROC", DIR_PROC}, {"FUNC", DIR_PROC}, {"PROCNAME", DIR_PROC},
    {"ENDP", DIR_ENDP}, {"ENDPROC", DIR_ENDP}, {"ENDFUNC", DIR_ENDP}, {"ENDF", DIR_ENDP},
    {"START", DIR_START},
    {"KIND", DIR_KIND}, {"SEGATTR", DIR_KIND},
    {"SEGNAME", DIR_SEGNAME},

    /* Symbol directives */
    {"EQU", DIR_EQU}, {"=", DIR_EQU},
    {"SET", DIR_SET},
    {"ENTRY", DIR_ENTRY}, {"EXPORT", DIR_ENTRY}, {"GLOBAL", DIR_ENTRY},
    {"EXTERN", DIR_EXTERN}, {"EXTERNAL", DIR_EXTERN}, {"IMPORT", DIR_EXTERN},

    /* CPU mode */
    {"LONGA", DIR_LONGA}, {"LONGI", DIR_LONGI}, {"MX", DIR_MX},
    {"LONGX", DIR_LONGX},

    /* Conditional */
    {"IF", DIR_IF}, {"$IF", DIR_IF}, {"IFDEF", DIR_IFDEF}, {"IFNDEF", DIR_IFNDEF},
    {"ELSE", DIR_ELSE}, {"$ELSE", DIR_ELSE},
    {"ENDIF", DIR_ENDIF}, {"$ENDIF", DIR_ENDIF}, {"FI", DIR_ENDIF},

    /* Include */
    {"INCLUDE", DIR_INCLUDE}, {"PUT", DIR_INCLUDE}, {"USE", DIR_INCLUDE},
    {"INCBIN", DIR_INCBIN},
    {"LOAD", DIR_LOAD},
    {"COPY", DIR_COPY}, {"MCOPY", DIR_COPY},
    {"APPEND", DIR_COPY},   /* ASM-200: ORCA/M p. 319; handled with COPY in assembler.c */
    {"MLOAD", DIR_COPY}, {"MDROP", DIR_COPY},   /* ASM-202: ORCA/M p. 352; handled in assembler.c */

    /* Macro */
    {"MACRO", DIR_MACRO}, {"MAC", DIR_MACRO},
    {"_MACRO_ARGS", DIR_MACRO_ARGS},
    {"ENDM", DIR_ENDM}, {"ENDMAC", DIR_ENDM}, {"MEND", DIR_ENDM},
    {"MEXIT", DIR_MEXIT},
    /* Macro Local Variables (MPW) */
    {"LCLA", DIR_LCLA}, {"LCLC", DIR_LCLC}, {"LCLB", DIR_LCLB},
    {"GBLA", DIR_GBLA}, {"GBLC", DIR_GBLC}, {"GBLB", DIR_GBLB},
    {"SETA", DIR_SETA}, {"SETC", DIR_SETC}, {"SETB", DIR_SETB},
    {"AIF", DIR_AIF}, {"AGO", DIR_AGO}, {"ANOP", DIR_ANOP}, {"GOTO", DIR_AGO},

    /* Listing control */
    {"LIST", DIR_LIST}, {"NOLIST", DIR_NOLIST}, {"PRINT", DIR_PRINT},
    {"TITLE", DIR_TITLE}, {"TTL", DIR_TITLE},
    {"PAGE", DIR_PAGE}, {"PAGESIZE", DIR_PAGESIZE}, {"NAME", DIR_NAME}, {"EJECT", DIR_PAGE},
    /* ASM-170: MPW listing SPACE [n] (blank lines); BASIC.SYSTEM Main uses it 236 times. */
    {"SPACE", DIR_PAGESIZE},
    {"GEN", DIR_GEN},

    /* Data format */
    {"STRING", DIR_STRING},
    {"MSB", DIR_MSB},
    {"BLANKS", DIR_BLANKS},

    /* Case control */
    {"CASE", DIR_CASE},

    /* Data structures */
    {"RECORD", DIR_RECORD}, {"REC", DIR_RECORD},
    {"ENDR", DIR_ENDR}, {"ENDREC", DIR_ENDR},
    {"WITH", DIR_WITH}, {"ENDWITH", DIR_ENDWITH},
    {"DSECT", DIR_DSECT}, {"DUMMYSECT", DIR_DSECT},
    {"DEND", DIR_DEND}, {"ENDD", DIR_DEND},

    /* Processor mode */
    {"MACHINE", DIR_MACHINE}, {"CPU", DIR_MACHINE},
    {"CODECHK", DIR_CODECHK},
    {"DATACHK", DIR_DATACHK},
    {"DYNCHK", DIR_DYNCHK},    /* ASM-220: Asm65816 2.1.0 DOP DYNCHK */

    /* Control */
    {"END", DIR_END},
    {"ERROR", DIR_ERROR}, {"AERROR", DIR_ERROR},
    {"ASSERT", DIR_ASSERT},

    /* Project Metadata */
    {"VERSION", DIR_VERSION},
    {"PROJECT", DIR_PROJECT},
    {"BUILD", DIR_BUILD},

    /* Symbol Export */
    {"DUMP", DIR_DUMP},

    /* Visualization */
    {"MEMMAP", DIR_MEMMAP},

    /* Testing Framework */
    {"TEST", DIR_TEST},
    {"ENDTEST", DIR_ENDTEST},
    {"CHECK", DIR_CHECK},
    {"TESTRUN", DIR_TESTRUN},

    /* Hardware Requirements */
    {"PERIPHERAL", DIR_PERIPHERAL}, {"REQUIRE", DIR_PERIPHERAL}, {"HARDWARE", DIR_PERIPHERAL},

    /* Optimization */
    {"OPTIMIZE", DIR_OPTIMIZE}, {"OPT", DIR_OPTIMIZE},

    /* Debug Support */
    {"DEBUG_BREAKPOINT", DIR_DEBUG_BP}, {"BREAKPOINT", DIR_DEBUG_BP}, {"BRK_HERE", DIR_DEBUG_BP},
    {"DEBUG_WATCH", DIR_DEBUG_WATCH}, {"WATCHPOINT", DIR_DEBUG_WATCH},
    {"WATCH", DIR_DEBUG_WATCH},
    {"DEBUG_TRACE", DIR_DEBUG_TRACE}, {"TRACEPOINT", DIR_DEBUG_TRACE},
    {"TRACE", DIR_DEBUG_TRACE},

    /* Emulator Integration */
    {"EMULATE", DIR_EMULATE}, {"EMU_START", DIR_EMULATE},
    {"EMULATE_END", DIR_EMULATE_END}, {"EMU_END", DIR_EMULATE_END},
    {"TIMING_START", DIR_TIMING_START}, {"CYCLES_START", DIR_TIMING_START},
    {"TIMING", DIR_TIMING_START},
    {"TIMING_END", DIR_TIMING_END}, {"CYCLES_END", DIR_TIMING_END},
    {"ENDTIMING", DIR_TIMING_END},

    /* ROM Patching */
    {"ROMPATCH", DIR_ROMPATCH}, {"PATCH", DIR_ROMPATCH},

    /* Toolbox Integration */
    {"TOOLBOX_VALIDATE", DIR_TOOLBOX_VALIDATE}, {"TBVALIDATE", DIR_TOOLBOX_VALIDATE},
    {"TOOLBOX", DIR_TOOLBOX_VALIDATE},
    {"MLIWARN", DIR_MLIWARN}, {"MLI_WARN", DIR_MLIWARN},

    /* C-TOOL: _TOOL self-numbering typed error-checked toolbox-call statement
     * (master-plan item C-TOOL). A NEW keyword absent from the ORCA and MPW
     * dialect namespaces (token-namespace isolation). Only the UNDERSCORE form
     * is a keyword; the `.TOOL` dot-alias is rewritten to `_TOOL` in the parser
     * (the bare `TOOL` token is reserved by the GNO `Tool` macro). Default-OFF
     * emit gate -> the 20 boot files (none use it) stay byte-identical. */
    {"_TOOL", DIR_TOOL},

    /* C-GSOSREC: class-1 GS/OS param-block builder (_GSOSREC) + caller
     * (_GSOSCALL) with per-field auto-relocation of @ptr pointer fields
     * (master-plan item C-GSOSREC, pain-8: the `dc i4'Label'` bug). NEW
     * underscore keywords absent from the ORCA/MPW namespaces; default-OFF
     * behind the same emit gate as _TOOL -> the 20 boot files stay
     * byte-identical. The `.GSOSREC`/`.GSOSCALL` dot-aliases are rewritten
     * to the underscore form in the parser (mirrors `.TOOL`). */
    {"_GSOSREC", DIR_GSOSREC},
    {"_GSOSCALL", DIR_GSOSCALL},

    /* Graphics */
    {"PALETTE", DIR_PALETTE}, {"PAL", DIR_PALETTE},
    {"SHR_SCREEN", DIR_SHR_SCREEN}, {"SHRSCREEN", DIR_SHR_SCREEN},
    {"SCREEN", DIR_SHR_SCREEN},
    {"INTERLEAVE", DIR_INTERLEAVE}, {"INTLV", DIR_INTERLEAVE},

    /* Disk Image */
    {"DISKIMAGE", DIR_DISKIMAGE}, {"DISK", DIR_DISKIMAGE},

    /* Debug Symbols */
    {"DEBUG_SYMBOLS", DIR_DEBUG_SYMBOLS}, {"DBGSYM", DIR_DEBUG_SYMBOLS},
    {"DEBUG", DIR_DEBUG_SYMBOLS},
    {"SYMBOLS", DIR_DEBUG_SYMBOLS},

    /* Resource Fork */
    {"RESOURCE", DIR_RESOURCE}, {"RSRC", DIR_RESOURCE}, {"REZ", DIR_RESOURCE},
    {"INCRES", DIR_INCRES},

    /* Symbol Visibility (explicit) */
    {"IMPORTAS", DIR_IMPORT_SYM}, {"EXTERNAS", DIR_IMPORT_SYM},
    {"EXPORTAS", DIR_EXPORT_SYM}, {"PUBLICAS", DIR_EXPORT_SYM},

    /* Enhanced Alignment */
    {"ALIGNFILL", DIR_ALIGNFILL}, {"ALIGN.B", DIR_ALIGNFILL},

    /* Bank/Address Byte Extraction */
    {"BANKBYTES", DIR_BANKBYTES}, {"PUTBANK", DIR_BANKBYTES},
    {"HIBYTES", DIR_HIBYTES}, {"PUTHI", DIR_HIBYTES},
    {"LOBYTES", DIR_LOBYTES}, {"PUTLO", DIR_LOBYTES},

    /* Output Control */
    {"OBJFILE", DIR_OBJFILE}, {"OUTPUT", DIR_OBJFILE}, {"OUTFILE", DIR_OBJFILE},
    {"OBJEND", DIR_OBJEND}, {"ENDOBJ", DIR_OBJEND},

    /* Checksum Directives */
    {"DATACHK", DIR_DATACHK}, {"DCHK", DIR_DATACHK}, {"CHECKSUM", DIR_DATACHK},
    {"CODECHK", DIR_CODECHK}, {"CCHK", DIR_CODECHK},
    {"CRC16", DIR_CRC16}, {"CRC", DIR_CRC16},

    /* Addressing Mode Control */
    {"ABSADDR", DIR_ABSADDR}, {"ABSOLUTE", DIR_ABSADDR}, {"ABS", DIR_ABSADDR},
    {"RELADDR", DIR_RELADDR}, {"RELATIVE", DIR_RELADDR}, {"REL", DIR_RELADDR},
    {"DPADDR", DIR_DPADDR}, {"DIRECT", DIR_DPADDR}, {"ZEROPAGE", DIR_DPADDR},

    /* Symbol Introspection */
    /* NB: "LEN" is intentionally NOT aliased to DIR_SIZEOF here — it is
     * registered as DIR_STRLEN below (~line 463).  init_dir_hash inserts at
     * the bucket head, so a duplicate "LEN" here would be shadowed anyway;
     * dropping it keeps the mapping deterministic (LEN == STRLEN). */
    {"SIZEOF", DIR_SIZEOF}, {"SIZE", DIR_SIZEOF},
    {"TYPEOF", DIR_TYPEOF}, {"TYPE", DIR_TYPEOF}, {"SYMTYPE", DIR_TYPEOF},

    /* User Messages */
    {"WARN", DIR_WARN}, {"WARNING", DIR_WARN},
    {"INFO", DIR_INFO}, {"NOTE", DIR_INFO}, {"MESSAGE", DIR_INFO},

    /* Build Output */
    {"ECHO", DIR_ECHO}, {"DISPLAY", DIR_ECHO},
    {"PUTS", DIR_PUTS}, {"PUTSTR", DIR_PUTS},

    /* Direct Page Control */
    {"SETDP", DIR_SETDP}, {"DPREG", DIR_SETDP},
    {"DPAGE", DIR_DPAGE}, {"DIRECTPAGE", DIR_DPAGE}, {"DP", DIR_DPAGE},

    /* Scope Control */
    {"SCOPE", DIR_SCOPE}, {".SCOPE", DIR_SCOPE}, {"BEGINSCOPE", DIR_SCOPE},
    {"ENDSCOPE", DIR_ENDSCOPE}, {".ENDSCOPE", DIR_ENDSCOPE}, {"SCEND", DIR_ENDSCOPE},
    {"LOCAL", DIR_LOCAL}, {".LOCAL", DIR_LOCAL}, {"LOCALDEF", DIR_LOCAL},

    /* Register Assumptions */
    {"ASSUME", DIR_ASSUME}, {"ASUME", DIR_ASSUME}, {"REG", DIR_ASSUME},

    /* MPW-Style Segment Control.
     * NB: "SEGMENT" is deliberately NOT aliased to DIR_SEGMENT — it maps to
     * the working DIR_SEG handler (~line 79).  The richer MPW DIR_SEGMENT
     * handler lives in dir_disabled.c, which is NOT in the build, so aliasing
     * "SEGMENT"->DIR_SEGMENT here would (via bucket-head insertion) shadow the
     * live DIR_SEG with an unimplemented directive.  Only the "SEGM" spelling
     * routes to DIR_SEGMENT. */
    {"SEGM", DIR_SEGMENT},
    {"ENDSEGMENT", DIR_ENDSEGMENT}, {"ENDSEGM", DIR_ENDSEGMENT}, {"SEGEND", DIR_ENDSEGMENT},

    /* Resource Definition */
    {"RDEF", DIR_RDEF}, {"RESDEF", DIR_RDEF}, {"RES_DEF", DIR_RDEF},
    {"REND", DIR_REND}, {"RESEND", DIR_REND}, {"RES_END", DIR_REND},

    /* Enhanced Symbol Visibility */
    {"IMPORTWEAK", DIR_IMPORT_WEAK}, {"IMPORT_WEAK", DIR_IMPORT_WEAK}, {"WEAKIMPORT", DIR_IMPORT_WEAK},
    {"EXPORTWEAK", DIR_EXPORT_WEAK}, {"EXPORT_WEAK", DIR_EXPORT_WEAK}, {"WEAKEXPORT", DIR_EXPORT_WEAK},

    /* Enhanced Alignment */
    {"ALIGNFILL", DIR_ALIGNFILL}, {"ALIGN_FILL", DIR_ALIGNFILL}, {"ALIGNF", DIR_ALIGNFILL},

    /* Local References */
    {"LREF", DIR_LREF}, {"LOCALREF", DIR_LREF}, {"LOCAL_REF", DIR_LREF},

    /* Code/Data Repetition */
    {"REPEAT", DIR_REPEAT}, {"REPT", DIR_REPEAT}, {".REPT", DIR_REPEAT},
    /* NB: bare "ENDR" (and ".ENDR") belong to RECORD (DIR_ENDR, above) — the ORCA/MPW
     * record terminator. They must NOT be aliased to DIR_ENDREP here: the dir-hash inserts
     * at the bucket head so a later duplicate shadows the earlier DIR_ENDR, and lookup strips
     * a leading '.', so ".ENDR" would match "ENDR" too. That shadowing left in_record stuck
     * true after every RECORD..ENDR, silently dropping all subsequent DS reservations
     * (e.g. the Finder BUFFERS segment, 8783->262 bytes). REPEAT blocks use ENDREP/ENDREPEAT. */
    {"ENDREP", DIR_ENDREP}, {"ENDREPEAT", DIR_ENDREP},

    /* External Segment References */
    {"USING", DIR_USING}, {"USE", DIR_USING}, {"EXTERN_SEG", DIR_USING},
    {"STRONG", DIR_STRONG}, {"STRONG_EXTERN", DIR_STRONG}, {"REQUIRE", DIR_STRONG},

    /* Processor State (explicit size modes) */
    {"LONGA_ON", DIR_LONGA_ON},
    {"SHORTA", DIR_LONGA_OFF}, {"LONGA_OFF", DIR_LONGA_OFF},
    {"LONGI_ON", DIR_LONGI_ON},
    {"SHORTI", DIR_LONGI_OFF}, {"LONGI_OFF", DIR_LONGI_OFF},
    /* Ledger ASM-24: ORCA/MPW spell the same four states M8/M16/X8/X16, and
     * those names were in the parser whitelist with no dispatch row, so they
     * reported `Unknown directive`.  M = accumulator, X = index. */
    {"M8", DIR_LONGA_OFF}, {"M16", DIR_LONGA_ON},
    {"X8", DIR_LONGI_OFF}, {"X16", DIR_LONGI_ON},

    /* Typed Import/Export */
    {"IMP", DIR_IMPORT_TYPED}, {"EXTRN", DIR_IMPORT_TYPED},
    /* EXPORT is already handled as DIR_ENTRY at line 87 */
    {"EXP", DIR_EXPORT_TYPED}, {"PUBLIC", DIR_EXPORT_TYPED},

    /* Common Blocks */
    {"SETCOM", DIR_SETCOM}, {"SETCOMMON", DIR_SETCOM}, {"COMSIZE", DIR_SETCOM},
    {"COMMON", DIR_COMMON}, {"COM", DIR_COMMON}, {"COMM", DIR_COMMON},

    /* Global Equates */
    {"GEQU", DIR_GEQU}, {"GLOBALEQU", DIR_GEQU}, {"GEQUATE", DIR_GEQU},

    /* Function/Segment Attributes */
    {"KINDRTN", DIR_KINDRTN}, {"RETURNTYPE", DIR_KINDRTN}, {"RTNTYPE", DIR_KINDRTN},
    {"PRIVATE", DIR_PRIVATE}, {"PRIV", DIR_PRIVATE}, {"LOCAL_SEG", DIR_PRIVATE},
    {"DATA", DIR_DATA}, {"PRIVDATA", DIR_PRIVDATA},
    {"DSK", DIR_DSK}, {"DP", DIR_DP},
    {"DYNAMIC", DIR_DYNAMIC}, {"DYN", DIR_DYNAMIC}, {"LOADABLE", DIR_DYNAMIC},

    /* Bank Configuration */
    {"BANKSIZE", DIR_BANKSIZE}, {"BANK_SIZE", DIR_BANKSIZE}, {"BSIZE", DIR_BANKSIZE},
    {"ENTRYPOINT", DIR_ENTRYPOINT}, {"ENTRY_POINT", DIR_ENTRYPOINT}, {"MAIN", DIR_ENTRYPOINT},

    /* Enhanced Alignment */
    {"ALIGN256", DIR_ALIGN256}, {"ALIGN_256", DIR_ALIGN256}, {"ALIGNPAGE", DIR_ALIGN256},
    {"ALIGNBANK", DIR_ALIGNBANK}, {"ALIGN_BANK", DIR_ALIGNBANK}, {"ALIGN64K", DIR_ALIGNBANK},

    /* Long/Extended Constants */
    {"LCONST", DIR_LCONST}, {"LONGCONST", DIR_LCONST}, {"CONST24", DIR_LCONST},
    {"DCONST", DIR_DCONST}, {"DWORDCONST", DIR_DCONST}, {"CONST32", DIR_DCONST},

    /* Character Mapping */
    {"CHARMAP", DIR_CHARMAP}, {"CHAR_MAP", DIR_CHARMAP}, {"CHRMAP", DIR_CHARMAP},
    {"CHARMAP_RESET", DIR_CHARMAP_RESET}, {"CHRRESET", DIR_CHARMAP_RESET}, {"RESETCHARMAP", DIR_CHARMAP_RESET},

    /* Structure Definitions */
    {"STRUCT", DIR_STRUCT}, {"STRUC", DIR_STRUCT}, {".STRUCT", DIR_STRUCT},
    {"ENDSTRUCT", DIR_ENDSTRUCT}, {".ENDSTRUCT", DIR_ENDSTRUCT}, {"ENDSTRUC", DIR_ENDSTRUCT},
    {"FIELD", DIR_FIELD}, {"FLD", DIR_FIELD}, {".FIELD", DIR_FIELD},

    /* Union Definitions */
    {"UNION", DIR_UNION}, {".UNION", DIR_UNION}, {"UNIO", DIR_UNION},
    {"ENDUNION", DIR_ENDUNION}, {".ENDUNION", DIR_ENDUNION}, {"ENDU", DIR_ENDUNION},

    /* Enumeration Definitions */
    {"ENUM", DIR_ENUM}, {".ENUM", DIR_ENUM}, {"ENUMDEF", DIR_ENUM},
    {"ENDENUM", DIR_ENDENUM}, {".ENDENUM", DIR_ENDENUM}, {"ENDE", DIR_ENDENUM},
    {"ENUMVAL", DIR_ENUMVAL}, {"EVAL", DIR_ENUMVAL}, {".ENUMVAL", DIR_ENUMVAL},

    /* Namespace Control */
    {"NAMESPACE", DIR_NAMESPACE}, {".NAMESPACE", DIR_NAMESPACE}, {"NS", DIR_NAMESPACE},
    {"ENDNAMESPACE", DIR_ENDNAMESPACE}, {".ENDNAMESPACE", DIR_ENDNAMESPACE},
    {"ENDNS", DIR_ENDNAMESPACE}, {"NSEND", DIR_ENDNAMESPACE},

    /* Structure Introspection */
    {"OFFSETOF", DIR_OFFSETOF}, {".OFFSETOF", DIR_OFFSETOF}, {"OFFSET", DIR_OFFSETOF},
    {"FIELDOFF", DIR_OFFSETOF},

    /* Bit-Level Structures */
    {"BITFIELD", DIR_BITFIELD}, {".BITFIELD", DIR_BITFIELD}, {"BITS", DIR_BITFIELD},
    {"BF", DIR_BITFIELD}, {"BITDEF", DIR_BITFIELD},
    {"ENDBITS", DIR_ENDBITS}, {".ENDBITS", DIR_ENDBITS}, {"ENDBITFIELD", DIR_ENDBITS},
    {"ENDBF", DIR_ENDBITS},

    /* Symbol Aliasing */
    {"ALIAS", DIR_ALIAS}, {".ALIAS", DIR_ALIAS}, {"EQUIV", DIR_ALIAS},
    {"SYNONYM", DIR_ALIAS}, {"SYMALIAS", DIR_ALIAS},

    /* Optimizer Hints */
    {"VOLATILE", DIR_VOLATILE}, {".VOLATILE", DIR_VOLATILE}, {"VOL", DIR_VOLATILE},
    {"NOVOLATILE", DIR_NOVOLATILE}, {".NOVOLATILE", DIR_NOVOLATILE}, {"NOVOL", DIR_NOVOLATILE},

    /* Library Requirements */
    {"LIBRARY", DIR_LIBRARY}, {".LIBRARY", DIR_LIBRARY}, {"LIB", DIR_LIBRARY},
    {"NEEDS", DIR_LIBRARY},
    {"LIBPATH", DIR_LIBPATH}, {".LIBPATH", DIR_LIBPATH}, {"LIBDIR", DIR_LIBPATH},
    {"SEARCHPATH", DIR_LIBPATH},

    /* Validation Directives */
    {"ASSERT_RANGE", DIR_ASSERT_RANGE}, {".ASSERT_RANGE", DIR_ASSERT_RANGE},
    {"ASSERTRANGE", DIR_ASSERT_RANGE}, {"CHECKRANGE", DIR_ASSERT_RANGE},
    {"ASSERT_ALIGN", DIR_ASSERT_ALIGN}, {".ASSERT_ALIGN", DIR_ASSERT_ALIGN},
    {"ASSERTALIGN", DIR_ASSERT_ALIGN}, {"CHECKALIGN", DIR_ASSERT_ALIGN},

    /* Memory Fill */
    {"FILL", DIR_FILL}, {".FILL", DIR_FILL}, {"BLKFILL", DIR_FILL},
    {"MEMFILL", DIR_FILL},
    {"FILLTO", DIR_FILLTO}, {".FILLTO", DIR_FILLTO}, {"FILLUNTIL", DIR_FILLTO},
    {"PADTO", DIR_FILLTO},

    /* Message Directives */
    {"MESSAGE", DIR_ECHO}, {"MSG", DIR_ECHO},
    {".WARNING", DIR_WARN},
    {"INFO", DIR_INFO}, {".INFO", DIR_INFO},

    /* Number Base */
    {"RADIX", DIR_RADIX}, {".RADIX", DIR_RADIX}, {"BASE", DIR_RADIX},

    /* String/Comment Control */
    /* Ledger ASM-13 */
    {"EVEN", DIR_EVEN}, {".EVEN", DIR_EVEN},
    {"ODD", DIR_ODD}, {".ODD", DIR_ODD},
    {"ADDR", DIR_ADDR}, {".ADDR", DIR_ADDR},
    {"DBYTE", DIR_DBYTE}, {".DBYTE", DIR_DBYTE},

    {"STRL", DIR_STRL}, {".STRL", DIR_STRL}, {"LSTRING", DIR_STRL},
    {"CSTR", DIR_CSTR}, {".CSTR", DIR_CSTR}, {"ASCIIZ", DIR_CSTR},
    {"PSTR", DIR_PSTR}, {".PSTR", DIR_PSTR}, {"PSTRING", DIR_PSTR}, {"DC.P", DIR_PSTR},
    {"PSTR2", DIR_PSTR2}, {".PSTR2", DIR_PSTR2}, {"DC.P2", DIR_PSTR2}, {"PSTRING2", DIR_PSTR2},
    {"GSTR", DIR_GSTR}, {".GSTR", DIR_GSTR}, {"GSSTRING", DIR_GSTR},
    {"SETDELIM", DIR_SETDELIM}, {".SETDELIM", DIR_SETDELIM}, {"DELIM", DIR_SETDELIM},

    /* Character Encoding */
    {"CHARSET", DIR_CHARSET}, {".CHARSET", DIR_CHARSET}, {"ENCODING", DIR_CHARSET},
    {"HIGHBIT", DIR_HIGHBIT}, {".HIGHBIT", DIR_HIGHBIT}, {"HIBIT", DIR_HIGHBIT},

    /* Code Repetition */
    {"REPT", DIR_REPT}, {".REPT", DIR_REPT},
    {"TIMES", DIR_TIMES}, {".TIMES", DIR_TIMES},

    /* Local Scoping */
    {"PUSHS", DIR_PUSHS}, {".PUSHS", DIR_PUSHS}, {"PUSHSCOPE", DIR_PUSHS},
    {"POPS", DIR_POPS}, {".POPS", DIR_POPS}, {"POPSCOPE", DIR_POPS},

    /* Warning Control */
    {"NOWARN", DIR_NOWARN}, {".NOWARN", DIR_NOWARN}, {"WARNOFF", DIR_NOWARN},

    /* Structure Definitions (extended) */
    {"SIZEOFSTRUCT", DIR_SIZEOF_STRUCT}, {".SIZEOFSTRUCT", DIR_SIZEOF_STRUCT},

    /* Union Definitions (extended) */
    {"ENDU", DIR_ENDU}, {".ENDU", DIR_ENDU},
    {"ALIGNFIELD", DIR_ALIGNFIELD}, {".ALIGNFIELD", DIR_ALIGNFIELD}, {"ALIGNF", DIR_ALIGNFIELD},

    /* Enhanced Expressions */
    {"ALIGNOF", DIR_ALIGNOF}, {".ALIGNOF", DIR_ALIGNOF},

    /* Compile-Time Assertions */
    {"STATIC_ASSERT", DIR_STATIC_ASSERT}, {".STATIC_ASSERT", DIR_STATIC_ASSERT},
    {"_STATIC_ASSERT", DIR_STATIC_ASSERT}, {"SASSERT", DIR_STATIC_ASSERT},
    {"COMPILE_IF", DIR_COMPILE_IF}, {".COMPILE_IF", DIR_COMPILE_IF},
    {"COMPILE_ERROR", DIR_COMPILE_ERROR}, {".COMPILE_ERROR", DIR_COMPILE_ERROR},
    {"COMPILE_WARN", DIR_COMPILE_WARN}, {".COMPILE_WARN", DIR_COMPILE_WARN},

    /* Repeat Blocks */
    {"IRP", DIR_IRP}, {".IRP", DIR_IRP}, {"IRPARG", DIR_IRP},
    {"IRPC", DIR_IRPC}, {".IRPC", DIR_IRPC}, {"IRPCHAR", DIR_IRPC},
    {"EXITM", DIR_EXITM}, {".EXITM", DIR_EXITM}, {"EXITMACRO", DIR_EXITM},

    /* String Functions */
    {"STRLEN", DIR_STRLEN}, {".STRLEN", DIR_STRLEN}, {"LEN", DIR_STRLEN},
    {"SUBSTR", DIR_SUBSTR}, {".SUBSTR", DIR_SUBSTR}, {"MID", DIR_SUBSTR},
    {"CATSTR", DIR_CATSTR}, {".CATSTR", DIR_CATSTR}, {"CONCAT", DIR_CATSTR},
    {"INSTR", DIR_INSTR}, {".INSTR", DIR_INSTR}, {"FIND", DIR_INSTR},
    {"PURGE", DIR_PURGE}, {".PURGE", DIR_PURGE}, {"UNDEF", DIR_PURGE},

    /* Code Phasing */
    {"PHASE", DIR_PHASE}, {".PHASE", DIR_PHASE},
    {"DEPHASE", DIR_DEPHASE}, {".DEPHASE", DIR_DEPHASE}, {"ENDPHASE", DIR_DEPHASE},

    /* MPW Structured Assembly */
    {".GOTO", DIR_GOTO},
    {"ENDF", DIR_ENDF}, {".ENDF", DIR_ENDF},

    /* MPW CPU Mode Code-Emitting Pseudo-Instructions */
    {"SHORTM", DIR_SHORTM_EMIT},
    {"LONGM", DIR_LONGM_EMIT},
    {"SHORTAX", DIR_SHORTAX_EMIT},
    {"LONGAX", DIR_LONGAX_EMIT},
    {"SHORTMX", DIR_SHORTAX_EMIT},
    {"LONGMX", DIR_LONGAX_EMIT},
    /* MPW IIgs DATA8/DATA16/MEM8/MEM16/IND8/IND16 are emit pseudos
     * that switch the M/X flags and emit the corresponding SEP/REP.
     *   DATA8/DATA16  both M and X   (SEP/REP #$30)
     *   MEM8/MEM16    M only          (SEP/REP #$20)
     *   IND8/IND16    X only          (SEP/REP #$10) */
    {"DATA8", DIR_SHORTAX_EMIT},
    {"DATA16", DIR_LONGAX_EMIT},
    {"MEM8", DIR_SHORTM_EMIT},
    {"MEM16", DIR_LONGM_EMIT},
    {"IND8", DIR_SHORTX_EMIT},
    {"IND16", DIR_LONGX_EMIT},
    /* ORCA/M "short"/"long" with mode-flag operand (m/x/mx/a/i/...) */
    {"SHORT", DIR_ORCA_SHORT},
    {"LONG",  DIR_ORCA_LONG},
    /* ORCA/M setcom: set comment column (no-op for codegen) */
    {"SETCOM", DIR_ORCA_SETCOM},
    /* ORCA/M keep: output filename hint (no-op — output name comes from -o) */
    {"KEEP", DIR_ORCA_KEEP},
    /* ORCA/M and APW mnote (message, optional error level) and merr (the
     * maximum level tolerated): ORCA/M 2.0 pp. 353, 330; ledger ASM-196. */
    {"MNOTE", DIR_MNOTE}, {"MERR", DIR_MERR},
    /* ORCA/M objcase: output-symbol case sensitivity hint (no-op for us) */
    {"OBJCASE", DIR_ORCA_SETCOM},
    /* ORCA/M trace: trace macro generation on/off (no-op for us) */
    {"TRACE", DIR_ORCA_SETCOM},
    /* ORCA/M ph2/ph4/pl2/pl4 — push/pull 2/4 bytes on stack */
    {"PH2", DIR_ORCA_PH2}, {"PH4", DIR_ORCA_PH4},
    {"PL2", DIR_ORCA_PL2}, {"PL4", DIR_ORCA_PL4},

    /* MPW Debug/Listing Directives */
    {"WRITELN", DIR_WRITELN}, {"WRITE", DIR_WRITE},

    /* MPW Equate Data Structure Directives */
    {"EQUSECT", DIR_EQUSECT},
    {"EQUORG", DIR_EQUORG},
    {"EQUDS", DIR_EQUDS},
    {"EQUDS.B", DIR_EQUDS_B},
    {"EQUDS.W", DIR_EQUDS_W},
    {"EQUDS.L", DIR_EQUDS_L},
    {"EQUDS.A", DIR_EQUDS_A},
    {"ENDSECT", DIR_ENDSECT},
    /* MPW Macro Loop Directives */
    {"ACTR", DIR_ACTR},
    {"ENDW", DIR_ENDW},
    /* MPW raw opcode emission: "OPCODE mnemonic" emits just the opcode byte
     * for that mnemonic (GSFirmware uses "OPCODE BCC" / "OPCODE BVC" tricks
     * to create branch-into-middle-of-next-instruction skip sequences). */
    {"OPCODE", DIR_OPCODE},
    {"OPCODE.ZPG", DIR_OPCODE},
    /* MPW DSect section-size pseudo: "size_label DSectSize" is shorthand
     * for "size_label EQU *" within an open DSect — captures the current
     * offset (= total size so far) as a named constant. */
    {"DSECTSIZE", DIR_DSECTSIZE},
    /* MPW CheckSize symbol,max — asserts symbol <= max, emits no code */
    {"CHECKSIZE", DIR_CHECKSIZE},
    /* MPW SETDBR — declare assumed data-bank register (addressing hint).
     * Silently accepted; asmiigs does not yet use DBR for encoding choices. */
    {"SETDBR", DIR_SETDBR}, {"DBRREG", DIR_SETDBR},

    {NULL, DIR_UNKNOWN}
};

/*===========================================================================
 * Hash Table Init and Lookup
 *===========================================================================*/

static size_t get_directive_count(void) {
    size_t count = 0;
    while (directive_table[count].name) count++;
    return count;
}

static void init_dir_hash(void) {
    if (dir_hash_initialized) return;

    size_t count = get_directive_count();
    dir_hash_entries = (dir_hash_entry_t*)calloc(count, sizeof(dir_hash_entry_t));
    if (!dir_hash_entries) return;

    memset(dir_hash_table, 0, sizeof(dir_hash_table));

    for (size_t i = 0; i < count; i++) {
        const char *name = directive_table[i].name;
        unsigned int bucket = dir_hash(name);

        /* Ledger ASM-24.  FIRST entry wins, not last.
         *
         * This used to insert at the bucket head, so for a name that appears
         * twice the LAST row silently won.  Twelve names map to two different
         * ids, and last-wins was the wrong answer for almost all of them --
         * most visibly `TRACE`, whose second row `{"TRACE", DIR_ORCA_SETCOM}`
         * is a copy-paste of the line above it, so `TRACE` did SETCOM's job;
         * and `ENDF`, which real ORCA source writes to close a FUNC
         * (`{"ENDF", DIR_ENDP}`, the first row) and which last-wins routed to
         * the unrelated DIR_ENDF.  Reading top-down is also what the table's
         * own comments already assume.
         *
         * ASM_DIR_TABLE_DBG=1 prints every shadowed pair, which is how the
         * twelve were enumerated. */
        bool shadowed = false;
        for (dir_hash_entry_t *e = dir_hash_table[bucket]; e; e = e->next) {
            const char *en = (*e->name == '.') ? e->name + 1 : e->name;
            const char *nn = (*name == '.') ? name + 1 : name;
            if (strcasecmp_portable(en, nn) == 0) {
                shadowed = true;
                if (getenv("ASM_DIR_TABLE_DBG"))
                    fprintf(stderr, "[DIR-DUP] %s: keeping row %d, ignoring row %zu\n",
                            name, e->table_index, i);
                break;
            }
        }
        if (shadowed) continue;

        dir_hash_entry_t *entry = &dir_hash_entries[dir_hash_entry_count++];
        entry->name = name;
        entry->table_index = (int)i;
        entry->next = dir_hash_table[bucket];
        dir_hash_table[bucket] = entry;
    }

    dir_hash_initialized = true;
}

directive_id_t lookup_directive(const char *name) {
    if (!name) return DIR_UNKNOWN;

    if (!dir_hash_initialized) {
        init_dir_hash();
    }

    /* Skip leading period if present */
    const char *lookup_name = (*name == '.') ? name + 1 : name;

    /* O(1) hash lookup */
    unsigned int bucket = dir_hash(lookup_name);
    dir_hash_entry_t *entry = dir_hash_table[bucket];

    while (entry) {
        const char *entry_name = entry->name;
        if (*entry_name == '.') entry_name++;

        if (strcasecmp_portable(lookup_name, entry_name) == 0) {
            return directive_table[entry->table_index].id;
        }
        entry = entry->next;
    }
    return DIR_UNKNOWN;
}

/* Ledger ASM-24, second half.  `parser.c` kept its own `directives[]`
 * whitelist, and 224 names in THIS table were absent from it -- so the
 * dispatcher had a handler the parser would never route to, and the
 * mnemonic path reported `Unknown instruction or macro`.  The parity test
 * blessed all 224 in a baseline, which reads as "known and accepted" when
 * it means "never tried": `REPT 3 / nop / ENDR` sat there while it
 * assembled its body ONCE.
 *
 * A second hand-maintained list cannot be kept in step with this one, so
 * the parser now asks the dispatch table directly.  Measured before making
 * the change: of the 260 names present here and not there, **zero** collide
 * with a 65816 mnemonic, so nothing that was an instruction becomes a
 * directive.  Macros still take precedence (ASM-25).
 */
bool directive_table_has(const char *name) {
    return lookup_directive(name) != DIR_UNKNOWN;
}

