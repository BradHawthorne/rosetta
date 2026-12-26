/**
 * @file prodos8.c
 * @brief ProDOS 8 and Apple II Compatibility Support
 *
 * Implementation of ProDOS 8 MLI detection, DOS 3.3 support,
 * Apple II ROM entry points, and 6502 compatibility.
 *
 * Part of the Project Rosetta Toolchain v2.0.0
 * Sprint 8.3 - ProDOS 8 Support
 */

#include "prodos8.h"
#include "symbol_lookup.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>

/* Platform compatibility */
#ifdef _MSC_VER
#define strcasecmp _stricmp
#else
#include <strings.h>  /* strcasecmp on POSIX */
#endif

/*===========================================================================
 * Apple II ROM Entry Database
 *===========================================================================*/

static const apple2_rom_entry_t rom_entries[] = {
    /* Monitor ROM routines */
    {0xF800, "PLOT",        "Plot point", ROM_CAT_MONITOR, true},
    {0xF80E, "PLOT1",       "Plot point (alternate)", ROM_CAT_MONITOR, true},
    {0xF819, "HLINE",       "Draw horizontal line", ROM_CAT_MONITOR, true},
    {0xF828, "VLINE",       "Draw vertical line", ROM_CAT_MONITOR, true},
    {0xF832, "CLRSCR",      "Clear Lo-res screen", ROM_CAT_MONITOR, true},
    {0xF836, "CLRTOP",      "Clear top of screen", ROM_CAT_MONITOR, true},
    {0xF847, "GBASCALC",    "Calculate graphics base", ROM_CAT_MONITOR, true},
    {0xF856, "SETCOL",      "Set color", ROM_CAT_MONITOR, true},
    {0xF85F, "SCRN",        "Read screen color", ROM_CAT_MONITOR, true},
    {0xF871, "INSDS1",      "Disassemble one instruction", ROM_CAT_MONITOR, true},
    {0xF882, "INSDS2",      "Disassemble continuation", ROM_CAT_MONITOR, true},
    {0xF8D0, "INSTDSP",     "Display instruction", ROM_CAT_MONITOR, true},
    {0xF940, "PRNTYX",      "Print Y,X as hex", ROM_CAT_MONITOR, true},
    {0xF941, "PRNTAX",      "Print A,X as hex", ROM_CAT_MONITOR, true},
    {0xF944, "PRNTX",       "Print X as hex", ROM_CAT_MONITOR, true},
    {0xF948, "PRBLNK",      "Print blanks", ROM_CAT_MONITOR, true},
    {0xF94A, "PRBL2",       "Print 3 blanks", ROM_CAT_MONITOR, true},
    {0xF94C, "PCADJ",       "PC adjust", ROM_CAT_MONITOR, true},
    {0xF953, "TEXT2COPY",   "Text screen copy", ROM_CAT_MONITOR, true},
    {0xFA40, "OLDIRQ",      "Old IRQ handler", ROM_CAT_MONITOR, true},
    {0xFA4C, "BREAK",       "BRK handler", ROM_CAT_MONITOR, true},
    {0xFA59, "OLDBRK",      "Old BRK handler", ROM_CAT_MONITOR, true},
    {0xFA62, "RESET",       "Reset entry", ROM_CAT_MONITOR, true},
    {0xFAA6, "PWRUP",       "Power-up byte check", ROM_CAT_MONITOR, true},
    {0xFABA, "SLOOP",       "Scan loop", ROM_CAT_MONITOR, true},
    {0xFAD7, "REGDSP",      "Register display", ROM_CAT_MONITOR, true},
    {0xFB1E, "PREAD",       "Read paddle", ROM_CAT_MONITOR, true},
    {0xFB2F, "INIT",        "Initialize text screen", ROM_CAT_MONITOR, true},
    {0xFB39, "SETTXT",      "Set text mode", ROM_CAT_MONITOR, true},
    {0xFB40, "SETGR",       "Set graphics mode", ROM_CAT_MONITOR, true},
    {0xFB4B, "SETWND",      "Set text window", ROM_CAT_MONITOR, true},
    {0xFB5B, "TABV",        "Tab vertical", ROM_CAT_MONITOR, true},
    {0xFB60, "APPLEII",     "Apple II ID bytes", ROM_CAT_MONITOR, false},
    {0xFBB3, "VERSION",     "ROM version byte", ROM_CAT_MONITOR, false},
    {0xFBC1, "BASCALC",     "Base address calculation", ROM_CAT_MONITOR, true},
    /* Ledger DSM-14: removed -- $FBD0 is not this routine. [O] BELL1 is $FBDD. */
    {0xFBDD, "BELL1",        "Bell subroutine", ROM_CAT_MONITOR, true},   /* DSM-14: was "BELL2". [O] BELL1 = $FBDD */
    {0xFBE2, "STORADV",     "Store and advance", ROM_CAT_MONITOR, true},
    {0xFBE4, "ADVANCE",     "Advance cursor", ROM_CAT_MONITOR, true},
    {0xFBF0, "VIDOUT",      "Video output", ROM_CAT_MONITOR, true},
    {0xFBF4, "BS",          "Backspace", ROM_CAT_MONITOR, true},
    {0xFBFD, "UP",          "Cursor up", ROM_CAT_MONITOR, true},
    {0xFC10, "CLEOLZ",      "Clear to end of line (80-col)", ROM_CAT_MONITOR, true},
    /* Ledger DSM-14: removed -- $FC1A is not this routine. [O] CLEOL is $FC9C. */
    {0xFC22, "VTAB",        "Vertical tab", ROM_CAT_MONITOR, true},
    {0xFC24, "VTABZ",       "Vertical tab (alternate)", ROM_CAT_MONITOR, true},
    {0xFC42, "CLREOP",      "Clear to end of page", ROM_CAT_MONITOR, true},
    {0xFC58, "HOME",        "Clear screen and home cursor", ROM_CAT_MONITOR, true},
    {0xFC62, "CR",          "Carriage return", ROM_CAT_MONITOR, true},
    {0xFC66, "LF",          "Line feed", ROM_CAT_MONITOR, true},
    {0xFC70, "SCROLL",      "Scroll screen up", ROM_CAT_MONITOR, true},
    {0xFC9C, "CLREOL",       "Clear to end of line", ROM_CAT_MONITOR, true},   /* DSM-14: was "CLREOLZ". [O] CLEOL = $FC9C */
    {0xFCA8, "WAIT",        "Delay loop", ROM_CAT_MONITOR, true},
    {0xFCB4, "NXTA4",       "Next A4", ROM_CAT_MONITOR, true},
    {0xFCBA, "NXTA1",       "Next A1", ROM_CAT_MONITOR, true},
    {0xFCC9, "HEADR",       "Cassette header", ROM_CAT_MONITOR, true},
    {0xFCEC, "RD2BIT",      "Read 2 bits from cassette", ROM_CAT_MONITOR, true},
    {0xFCFA, "RDBIT",       "Read bit from cassette", ROM_CAT_MONITOR, true},
    /* Ledger DSM-14: removed -- $FCFD is not this routine. [O] RDKEY is $FD0C. */
    {0xFD0C, "RDKEY",        "Read key from keyboard", ROM_CAT_MONITOR, true},   /* DSM-14: was "RDKEY1". [O] RDKEY = $FD0C */
    {0xFD18, "KEYIN",       "Key input", ROM_CAT_MONITOR, true},
    {0xFD1B, "KEYIN2",      "Key input continuation", ROM_CAT_MONITOR, true},
    {0xFD35, "RDCHAR",      "Read character with ESC", ROM_CAT_MONITOR, true},
    {0xFD3D, "NOTCR",       "Not carriage return", ROM_CAT_MONITOR, true},
    {0xFD5A, "GETLNZ",      "Get line (null)", ROM_CAT_MONITOR, true},
    {0xFD5C, "GETLN",       "Get line of input", ROM_CAT_MONITOR, true},
    {0xFD67, "GETLN1",      "Get line continuation", ROM_CAT_MONITOR, true},
    {0xFD6A, "CROUT1",      "CR output 1", ROM_CAT_MONITOR, true},
    {0xFD6F, "PRA1",        "Print A1", ROM_CAT_MONITOR, true},
    {0xFD75, "XAM8",        "Examine 8 bytes", ROM_CAT_MONITOR, true},
    {0xFD8B, "PRCR",        "Print CR", ROM_CAT_MONITOR, true},
    {0xFD8E, "CROUT",       "Output carriage return", ROM_CAT_MONITOR, true},
    /* Ledger DSM-14: PRBYTE and PRHEX were at $FD92 and $FDA3, which are not
     * their entry points. `stdlib/include/apple2rom.equ` is generated from THIS
     * table, so a hand-written `JSR PRBYTE` assembled to $FD92 and ran whatever
     * happens to live there. luma_equates.c already carried the right values. */
    {0xFDDA, "PRBYTE",      "Print byte in A as two hex digits", ROM_CAT_MONITOR, true},
    {0xFDE3, "PRHEX",       "Print low nibble of A as one hex digit", ROM_CAT_MONITOR, true},
    /* Ledger DSM-14: removed -- $FD92 is not this routine. [L] PRBYTE is $FDDA. */
    /* Ledger DSM-14: removed -- $FDA3 is not this routine. [L] PRHEX is $FDE3. */
    /* Ledger DSM-14: removed -- $FDAD is not this routine. [O] COUT is $FDED. */
    {0xFDB0, "COUT2",       "Character output (alternate)", ROM_CAT_MONITOR, true},
    /* Ledger DSM-14: removed -- $FDBF is not this routine. COUTZ is $FDF6. */
    {0xFDED, "COUT",         "Character output (via CSW)", ROM_CAT_MONITOR, true},   /* DSM-14: was "COUT1". [O] COUT = $FDED */
    {0xFDF0, "COUT1",        "Character output (direct to screen)", ROM_CAT_MONITOR, true},   /* DSM-14: was "IOUTS". [O] COUT1 = $FDF0 */
    {0xFDF6, "COUTZ",        "Character output, bit 7 forced", ROM_CAT_MONITOR, true},   /* DSM-14: was "OUTPORT". OUTPORT is $FE95; COUTZ = $FDF6 */
    {0xFE00, "PLOTFNS",     "Plot functions", ROM_CAT_MONITOR, true},
    {0xFE1F, "IFETEFCH",    "Instruction fetch", ROM_CAT_MONITOR, true},
    {0xFE2C, "LFTEFCH",     "Left fetch", ROM_CAT_MONITOR, true},
    {0xFE80, "SETINV",      "Set inverse mode", ROM_CAT_MONITOR, true},
    {0xFE84, "SETNORM",     "Set normal mode", ROM_CAT_MONITOR, true},
    {0xFE89, "SETKBD",      "Set keyboard input hook", ROM_CAT_MONITOR, true},
    {0xFE8B, "INPORT",      "Input port", ROM_CAT_MONITOR, true},
    {0xFE93, "SETVID",      "Set video output hook", ROM_CAT_MONITOR, true},
    {0xFE95, "OUTPORT",      "Set output port", ROM_CAT_MONITOR, true},   /* DSM-14: was "OUTPORT2". OUTPORT = $FE95 */
    {0xFECD, "WRITE",       "Cassette write", ROM_CAT_MONITOR, true},
    {0xFEFD, "READ",        "Cassette read", ROM_CAT_MONITOR, true},
    {0xFF2D, "PRERR",       "Print error", ROM_CAT_MONITOR, true},
    {0xFF3A, "BELL",        "Ring bell", ROM_CAT_MONITOR, true},
    {0xFF3F, "RESTORE",     "Restore registers", ROM_CAT_MONITOR, true},
    {0xFF4A, "SAVE",        "Save registers", ROM_CAT_MONITOR, true},
    {0xFF58, "IORTS",       "RTS for indirect call", ROM_CAT_MONITOR, true},
    {0xFF59, "OLDRST",      "Old reset vector", ROM_CAT_MONITOR, true},
    {0xFF65, "MON",         "Monitor entry", ROM_CAT_MONITOR, true},
    {0xFF69, "MONZ",        "Monitor entry (cold)", ROM_CAT_MONITOR, true},
    {0xFFFA, "NMI_VEC",     "NMI vector", ROM_CAT_MONITOR, false},
    {0xFFFC, "RESET_VEC",   "Reset vector", ROM_CAT_MONITOR, false},
    {0xFFFE, "IRQ_VEC",     "IRQ/BRK vector", ROM_CAT_MONITOR, false},

    /* Applesoft BASIC routines */
    {0xD000, "TOKEN_TABLE", "Token name table", ROM_CAT_BASIC, false},
    {0xD0B2, "UNFNC",       "Unary function table", ROM_CAT_BASIC, false},
    {0xD3D6, "CHRGET",      "Get next character", ROM_CAT_BASIC, true},
    {0xD3DC, "CHRGOT",      "Get current character", ROM_CAT_BASIC, true},
    /* DSM-14: renamed from TXTPTR -- luma_equates.c uses that name for the
     * zero-page pointer at $00AA. Two objects, one name. */
    {0xD410, "TXTPTR_ROM",      "Text pointer (zp copy)", ROM_CAT_BASIC, false},
    /* Ledger DSM-14: $EED0 below already carries NEGOP, which is the canonical
     * Applesoft negate-FAC entry.  The generator's deleted NAME_CORRECTIONS map
     * asserted NEGOP for this address too and never noticed the collision --
     * a repair map cannot see the table it is repairing. */
    {0xD431, "NEGOP2",      "Negate (secondary entry)", ROM_CAT_BASIC, true},
    {0xD552, "LINPRNT",     "Print line number", ROM_CAT_BASIC, true},
    {0xD566, "PRINT",       "PRINT command", ROM_CAT_BASIC, true},
    {0xD683, "STRNG2",      "Print string", ROM_CAT_BASIC, true},
    {0xD6A5, "INPUT",       "INPUT command", ROM_CAT_BASIC, true},
    {0xD7D2, "NEWSTT",      "New statement", ROM_CAT_BASIC, true},
    {0xD826, "CLEAR",       "Clear variables", ROM_CAT_BASIC, true},
    {0xD858, "RUN",         "RUN command", ROM_CAT_BASIC, true},
    {0xD912, "RUN2",        "RUN continuation", ROM_CAT_BASIC, true},
    {0xD93E, "GOSUB",       "GOSUB command", ROM_CAT_BASIC, true},
    {0xD96B, "GOTO",        "GOTO command", ROM_CAT_BASIC, true},
    {0xD9C9, "RETURN",      "RETURN command", ROM_CAT_BASIC, true},
    {0xDA46, "DATA",        "DATA command", ROM_CAT_BASIC, true},
    {0xDB3A, "STROUT",      "Output string", ROM_CAT_BASIC, true},
    {0xDDCD, "LET",         "LET command", ROM_CAT_BASIC, true},
    {0xDEB8, "CHKCLS",      "Check for close paren", ROM_CAT_BASIC, true},
    {0xDEBB, "CHKOPN",      "Check for open paren", ROM_CAT_BASIC, true},
    {0xDEBE, "CHKCOM",      "Check for comma", ROM_CAT_BASIC, true},
    {0xDEC0, "SYNCHR",      "Syntax check", ROM_CAT_BASIC, true},
    {0xDEC9, "SYNERR",      "Syntax error", ROM_CAT_BASIC, true},
    {0xDD7B, "FRMEVL",      "Evaluate expression", ROM_CAT_BASIC, true},
    {0xDFE3, "PTRGET",      "Get variable pointer", ROM_CAT_BASIC, true},
    {0xE000, "BASIC",       "BASIC cold start", ROM_CAT_BASIC, true},
    {0xE003, "BASIC_WARM",  "BASIC warm start", ROM_CAT_BASIC, true},
    {0xE10C, "AYINT",       "Convert to integer", ROM_CAT_BASIC, true},
    {0xE2F2, "GIVAYF",      "Give A/Y as float", ROM_CAT_BASIC, true},
    {0xE301, "SNGFLT",      "Single to float conversion", ROM_CAT_BASIC, true},
    {0xE6F8, "GETBYT",      "Get byte parameter", ROM_CAT_BASIC, true},
    {0xE752, "GETADR",      "Get address parameter", ROM_CAT_BASIC, true},
    {0xE7A7, "FSUB",        "Float subtract", ROM_CAT_BASIC, true},
    {0xE7BE, "FADD",        "Float add", ROM_CAT_BASIC, true},
    {0xE913, "CON_ONE",     "FP constant 1.0", ROM_CAT_BASIC, false},
    {0xE97F, "FMULT",       "Float multiply", ROM_CAT_BASIC, true},
    {0xE9E3, "CONUPK",      "Unpack FP at (Y,A) to ARG", ROM_CAT_BASIC, true},
    {0xEA39, "MUL10",       "Multiply FAC by 10", ROM_CAT_BASIC, true},
    {0xEA50, "CON_TEN",     "FP constant 10.0", ROM_CAT_BASIC, false},
    {0xEA55, "DIV10",       "Divide FAC by 10", ROM_CAT_BASIC, true},
    {0xEA66, "FDIV",        "Float divide mem/FAC", ROM_CAT_BASIC, true},
    {0xEAF9, "MOVFM",       "Move memory float to FAC", ROM_CAT_BASIC, true},
    {0xEB2B, "MOVMF",       "Store FAC at Y,X rounded", ROM_CAT_BASIC, true},
    {0xEB63, "SGN",         "SGN function", ROM_CAT_BASIC, true},
    {0xEB82, "SIGN",        "Test FAC sign A={-1,0,+1}", ROM_CAT_BASIC, true},
    {0xEB90, "FLOAT",       "Integer to float", ROM_CAT_BASIC, true},
    {0xEB93, "FLOAT1",      "Signed byte in A to float", ROM_CAT_BASIC, true},
    {0xEBA0, "ABS",         "ABS function", ROM_CAT_BASIC, true},
    {0xEBAF, "AYINT2FAC",   "Convert signed A(lo)/Y(hi) to FAC", ROM_CAT_BASIC, true},
    {0xEBB2, "FCMP",        "Float compare Y,A vs FAC", ROM_CAT_BASIC, true},
    {0xEBF2, "QINT",        "Quick integer conversion", ROM_CAT_BASIC, true},
    {0xEC23, "INT",         "INT function (floor)", ROM_CAT_BASIC, true},
    {0xED24, "LINPRT",      "Print integer", ROM_CAT_BASIC, true},
    {0xED2E, "PRTFAC",      "Print FAC as decimal", ROM_CAT_BASIC, true},
    {0xED34, "FOUT",        "Convert FAC to ASCII string", ROM_CAT_BASIC, true},
    {0xEE64, "CON_HALF",    "FP constant 0.5", ROM_CAT_BASIC, false},
    {0xEE8D, "SQR",         "SQR function", ROM_CAT_BASIC, true},
    {0xEED0, "NEGOP",       "Negate FAC", ROM_CAT_BASIC, true},
    {0xEF09, "FPWRT",       "Float power", ROM_CAT_BASIC, true},
    {0xEF72, "EXP",         "EXP function", ROM_CAT_BASIC, true},
    {0xEFAE, "RND",         "Random number generator", ROM_CAT_BASIC, true},
    {0xEFEA, "COS",         "COS function", ROM_CAT_BASIC, true},
    {0xEFF1, "SIN",         "SIN function", ROM_CAT_BASIC, true},
    {0xF03A, "TAN",         "TAN function", ROM_CAT_BASIC, true},
    {0xF066, "CON_PIHLF",   "FP constant PI/2", ROM_CAT_BASIC, false},
    {0xF06B, "CON_PIDBL",   "FP constant 2*PI", ROM_CAT_BASIC, false},
    {0xF070, "CON_QRTR",    "FP constant 0.25", ROM_CAT_BASIC, false},
    {0xF09E, "ATN",         "ATN function", ROM_CAT_BASIC, true},

    /* Apple II HGR graphics routines */
    {0xF3E2, "HGR",         "Set/clear HGR page 1", ROM_CAT_BASIC, true},
    {0xF411, "HPOSN",       "Set HGR cursor position", ROM_CAT_BASIC, true},
    {0xF457, "HPLOT0",      "Plot single HGR dot", ROM_CAT_BASIC, true},
    {0xF53A, "HGLIN",       "Draw HGR line", ROM_CAT_BASIC, true},
    {0xF601, "DRAW1",       "Draw shape table entry", ROM_CAT_BASIC, true},
    {0xF6EC, "SETHCOL",     "Set HGR color from X", ROM_CAT_BASIC, true},

    /* DOS 3.3 entry points */
    {0x9D84, "DOS_WARMST",  "DOS warm start", ROM_CAT_DOS33, true},
    {0xA56E, "DOS_FMGR",    "File manager entry", ROM_CAT_DOS33, true},
    {0xAA5A, "DOS_CLOSE",   "Close file", ROM_CAT_DOS33, true},
    {0xAC01, "DOS_EXEC",    "EXEC file", ROM_CAT_DOS33, true},
    {0xAC06, "DOS_LOAD",    "LOAD/BLOAD", ROM_CAT_DOS33, true},
    {0xB3BC, "DOS_CATALOG", "CATALOG command", ROM_CAT_DOS33, true},
    {0xB3BF, "DOS_RWTS",    "RWTS driver entry", ROM_CAT_DOS33, true},
    {0xB7B5, "RWTS",        "Read/Write Track/Sector", ROM_CAT_DOS33, true},
    {0xB7E8, "RWTS_IOB",    "RWTS I/O block", ROM_CAT_DOS33, false},

    /* ProDOS 8 entry points */
    {0xBF00, "MLI",         "ProDOS MLI entry", ROM_CAT_PRODOS, true},
    {0xBF03, "JSPARE",      "ProDOS spare jump", ROM_CAT_PRODOS, true},
    {0xBF06, "DATETIME",    "Date/time routine", ROM_CAT_PRODOS, true},
    {0xBF09, "SYSERR",      "System error handler", ROM_CAT_PRODOS, true},
    {0xBF98, "MACHID",      "Machine ID byte", ROM_CAT_PRODOS, false},
    {0xBF90, "DATE",        "ProDOS date word", ROM_CAT_PRODOS, false},
    {0xBF92, "TIME",        "ProDOS time word", ROM_CAT_PRODOS, false},
    {0xBFFF, "KVERSION",    "Kernel version", ROM_CAT_PRODOS, false},

    /* Terminator */
    {0, NULL, NULL, 0, false}
};

/*===========================================================================
 * Zero Page Database
 *===========================================================================*/

typedef struct {
    uint8_t address;
    const char *name;
    const char *description;
} zp_entry_t;

static const zp_entry_t zp_entries[] = {
    /* Text window */
    {0x20, "WNDLFT",  "Window left edge"},
    {0x21, "WNDWDTH", "Window width"},
    {0x22, "WNDTOP",  "Window top edge"},
    {0x23, "WNDBTM",  "Window bottom edge"},
    {0x24, "CH",      "Cursor horizontal"},
    {0x25, "CV",      "Cursor vertical"},

    /* Graphics */
    {0x26, "GBASL",   "Graphics base address low"},
    {0x27, "GH",      "Graphics base high"},
    {0x28, "BASL",    "Text base low"},
    {0x29, "BASH",    "Text base high"},
    {0x2A, "BAS2L",   "Secondary base low"},
    {0x2B, "BAS2H",   "Secondary base high"},
    {0x2C, "H2",      "Horizontal 2"},
    {0x2D, "V2",      "Vertical 2"},
    {0x2E, "MASK",    "Graphics mask"},
    {0x30, "COLOR",   "Lo-res color"},
    {0x32, "INVFLG",  "Inverse flag"},
    {0x33, "PROMPT",  "Prompt character"},

    /* Monitor workspace */
    {0x3A, "A3L",     "A3 low byte"},
    {0x3B, "A3H",     "A3 high byte"},
    {0x3C, "A1L",     "A1 low byte"},
    {0x3D, "A1H",     "A1 high byte"},
    {0x3E, "A2L",     "A2 low byte"},
    {0x3F, "A2H",     "A2 high byte"},
    {0x40, "A4L",     "A4 low byte"},
    {0x41, "A4H",     "A4 high byte"},
    {0x42, "A5L",     "A5 low byte"},
    {0x43, "A5H",     "A5 high byte"},
    {0x44, "ACC",     "Saved accumulator"},
    {0x45, "XREG",    "Saved X register"},
    {0x46, "YREG",    "Saved Y register"},
    {0x47, "STATUS",  "Saved status"},
    {0x48, "SPNT",    "Stack pointer save"},

    /* DOS 3.3 / ProDOS workspace */
    {0x50, "LINNUM",  "Current line number"},
    {0x52, "TEMPPT",  "Temp pointer"},
    {0x54, "LASTPT",  "Last pointer"},
    {0x56, "TEMPST",  "Temp string pointer"},
    {0x5E, "INDEX",   "Index register"},
    {0x60, "DSTTBL",  "Destination pointer"},
    {0x67, "TXTTAB",  "Start of BASIC program"},
    {0x69, "VARTAB",  "Start of variables"},
    {0x6B, "ARYTAB",  "Start of arrays"},
    {0x6D, "STREND",  "End of storage"},
    {0x6F, "FRETOP",  "Top of string space"},
    {0x71, "FRESPC",  "Free space pointer"},
    {0x73, "MEMSIZ",  "Memory size"},
    {0x75, "CURLIN",  "Current line"},
    {0x77, "OLDLIN",  "Old line (for CONT)"},
    {0x79, "OLDTXT",  "Old text pointer"},
    {0x7B, "DATLIN",  "DATA line number"},
    {0x7D, "DATPTR",  "DATA pointer"},
    {0x7F, "INPPTR",  "INPUT pointer"},
    {0x81, "VARNAM",  "Variable name"},
    {0x83, "VARPNT",  "Variable pointer"},
    {0x85, "FORPNT",  "FOR pointer"},

    /* Floating point */
    {0x9D, "FAC",     "Floating accumulator"},
    {0xA5, "ARG",     "Floating argument"},
    {0xAD, "CHRGET",  "CHRGET routine"},
    {0xB8, "TXTPTR",  "Text pointer"},

    /* Terminator */
    {0xFF, NULL, NULL}
};

/*===========================================================================
 * 6502 Instruction Validity
 *
 * Invalid opcodes on 6502 (valid on 65C02/65816):
 * - $04, $0C, $14, $1A, $1C, $34, $3A, $3C (new ZP/ABS addressing)
 * - $52, $64, $72, $74, $7C, $80 (STZ, BRA, etc.)
 * - $89, $92, $9C, $9E (BIT, STA variants)
 * - $B2, $D2, $DA, $F2, $FA (65C02 instructions)
 *===========================================================================*/

static const uint8_t invalid_6502_opcodes[] = {
    0x04, 0x0C, 0x12, 0x14, 0x1A, 0x1C,
    0x32, 0x34, 0x3A, 0x3C,
    0x52, 0x5A, 0x64, 0x72, 0x74, 0x7A, 0x7C,
    0x80, 0x89, 0x92, 0x9C, 0x9E,
    0xB2, 0xD2, 0xDA, 0xF2, 0xFA,
    0x00  /* Terminator (BRK is valid, so 0x00 list ends here) */
};

static const char *invalid_6502_warnings[] = {
    "TSB dp - 65C02+ only",
    "TSB abs - 65C02+ only",
    "ORA (dp) - 65C02+ only",
    "TRB dp - 65C02+ only",
    "INC A - 65C02+ only",
    "TRB abs - 65C02+ only",
    "AND (dp) - 65C02+ only",
    "BIT dp,X - 65C02+ only",
    "DEC A - 65C02+ only",
    "BIT abs,X - 65C02+ only",
    "EOR (dp) - 65C02+ only",
    "PHY - 65C02+ only",
    "STZ dp - 65C02+ only",
    "ADC (dp) - 65C02+ only",
    "STZ dp,X - 65C02+ only",
    "PLY - 65C02+ only",
    "JMP (abs,X) - 65C02+ only",
    "BRA rel - 65C02+ only",
    "BIT #imm - 65C02+ only",
    "STA (dp) - 65C02+ only",
    "STZ abs - 65C02+ only",
    "STZ abs,X - 65C02+ only",
    "LDA (dp) - 65C02+ only",
    "CMP (dp) - 65C02+ only",
    "PHX - 65C02+ only",
    "SBC (dp) - 65C02+ only",
    "PLX - 65C02+ only"
};

/*===========================================================================
 * Machine Name Table
 *===========================================================================*/

static const char *machine_names[] = {
    [MACHINE_UNKNOWN]   = "Unknown",
    [MACHINE_II]        = "Apple II",
    [MACHINE_IIPLUS]    = "Apple II+",
    [MACHINE_IIE]       = "Apple IIe",
    [MACHINE_IIE_ENH]   = "Apple IIe Enhanced",
    [MACHINE_IIC]       = "Apple IIc",
    [MACHINE_IIC_PLUS]  = "Apple IIc+",
    [MACHINE_IIGS]      = "Apple IIgs"
};

/*===========================================================================
 * Initialization
 *===========================================================================*/

void prodos8_init(void) {
    /* No initialization needed currently */
}

void prodos8_shutdown(void) {
    /* No cleanup needed currently */
}

prodos8_context_t *prodos8_context_create(void) {
    prodos8_context_t *ctx = calloc(1, sizeof(prodos8_context_t));
    if (ctx) {
        ctx->machine = MACHINE_UNKNOWN;
        ctx->is_6502_mode = false;
    }
    return ctx;
}

void prodos8_context_free(prodos8_context_t *ctx) {
    free(ctx);
}

/*===========================================================================
 * ROM Lookup Functions
 *===========================================================================*/

const apple2_rom_entry_t *prodos8_lookup_rom(uint16_t address) {
    for (const apple2_rom_entry_t *e = rom_entries; e->name != NULL; e++) {
        if (e->address == address) {
            return e;
        }
    }
    return NULL;
}

const char *prodos8_rom_name(uint16_t address) {
    const apple2_rom_entry_t *e = prodos8_lookup_rom(address);
    return e ? e->name : NULL;
}

uint16_t prodos8_lookup_rom_by_name(const char *name) {
    if (!name) return 0;

    for (const apple2_rom_entry_t *e = rom_entries; e->name != NULL; e++) {
        if (strcasecmp(e->name, name) == 0) {
            return e->address;
        }
    }
    return 0;
}

const apple2_rom_entry_t *prodos8_get_rom_table(void) {
    return rom_entries;
}

size_t prodos8_get_rom_count(void) {
    size_t count = 0;
    for (const apple2_rom_entry_t *e = rom_entries; e->name != NULL; e++) {
        count++;
    }
    return count;
}

/*===========================================================================
 * MLI Analysis
 *===========================================================================*/

bool prodos8_analyze_mli_call(const uint8_t *code, size_t offset,
                               size_t size, uint8_t *call_num,
                               uint16_t *param_addr) {
    if (!code || offset + 6 > size) return false;

    /* Check for JSR $BF00 pattern */
    if (code[offset] == 0x20 &&          /* JSR */
        code[offset + 1] == 0x00 &&      /* $00 */
        code[offset + 2] == 0xBF) {      /* $BF */

        /* Next byte is MLI call number */
        if (call_num) {
            *call_num = code[offset + 3];
        }

        /* Following two bytes are parameter block address */
        if (param_addr) {
            *param_addr = code[offset + 4] | (code[offset + 5] << 8);
        }

        return true;
    }

    return false;
}

int prodos8_format_mli_call(uint8_t call_num, uint16_t param_addr,
                            char *buf, size_t buflen) {
    if (!buf || buflen == 0) return 0;

    const prodos_call_t *call = symbol_lookup_prodos(call_num);
    if (call) {
        return snprintf(buf, buflen, "ProDOS %s ($%02X) params=$%04X",
                        call->name, call_num, param_addr);
    } else {
        return snprintf(buf, buflen, "ProDOS $%02X params=$%04X",
                        call_num, param_addr);
    }
}

/*===========================================================================
 * DOS 3.3 Analysis
 *===========================================================================*/

bool dos33_analyze_rwts(const uint8_t *code, size_t offset,
                        size_t size, uint16_t *iob_addr) {
    if (!code || offset + 3 > size) return false;

    /* Check for JSR $B7B5 pattern (RWTS entry) */
    if (code[offset] == 0x20 &&          /* JSR */
        code[offset + 1] == 0xB5 &&      /* $B5 */
        code[offset + 2] == 0xB7) {      /* $B7 */

        /* The IOB address is typically loaded before the call */
        /* This is a simplified detection */
        if (iob_addr) {
            *iob_addr = 0xB7E8;  /* Default IOB location */
        }
        return true;
    }

    return false;
}

int dos33_format_call(const char *name, uint16_t iob_addr,
                      char *buf, size_t buflen) {
    if (!buf || buflen == 0) return 0;

    return snprintf(buf, buflen, "DOS 3.3 %s IOB=$%04X",
                    name ? name : "RWTS", iob_addr);
}

/*===========================================================================
 * Detection Functions
 *===========================================================================*/

bool prodos8_detect(const uint8_t *code, size_t size, prodos8_context_t *ctx) {
    if (!code || size == 0) return false;

    int mli_calls = 0;

    /* Scan for JSR $BF00 patterns */
    for (size_t i = 0; i + 3 <= size; i++) {
        if (code[i] == 0x20 &&           /* JSR */
            code[i + 1] == 0x00 &&       /* $00 */
            code[i + 2] == 0xBF) {       /* $BF */
            mli_calls++;
        }
    }

    if (ctx) {
        ctx->mli_calls = mli_calls;
        ctx->is_prodos8 = (mli_calls > 0);
    }

    return mli_calls > 0;
}

bool dos33_detect(const uint8_t *code, size_t size, prodos8_context_t *ctx) {
    if (!code || size == 0) return false;

    int dos_calls = 0;

    /* Scan for JSR $B7B5 (RWTS) patterns */
    for (size_t i = 0; i + 3 <= size; i++) {
        if (code[i] == 0x20 &&           /* JSR */
            code[i + 1] == 0xB5 &&       /* $B5 */
            code[i + 2] == 0xB7) {       /* $B7 */
            dos_calls++;
        }
    }

    if (ctx) {
        ctx->dos33_calls = dos_calls;
        ctx->is_dos33 = (dos_calls > 0);
    }

    return dos_calls > 0;
}

/*===========================================================================
 * 6502 Compatibility
 *===========================================================================*/

bool prodos8_is_6502_valid(uint8_t opcode) {
    for (int i = 0; invalid_6502_opcodes[i] != 0 || i == 0; i++) {
        if (invalid_6502_opcodes[i] == opcode) {
            return false;
        }
        if (invalid_6502_opcodes[i] == 0 && i > 0) break;
    }
    return true;
}

const char *prodos8_6502_warning(uint8_t opcode) {
    for (int i = 0; invalid_6502_opcodes[i] != 0 || i == 0; i++) {
        if (invalid_6502_opcodes[i] == opcode && i < (int)(sizeof(invalid_6502_warnings) / sizeof(invalid_6502_warnings[0]))) {
            return invalid_6502_warnings[i];
        }
        if (invalid_6502_opcodes[i] == 0 && i > 0) break;
    }
    return NULL;
}

/*===========================================================================
 * Zero Page Lookup
 *===========================================================================*/

const char *prodos8_zp_name(uint8_t address) {
    for (const zp_entry_t *e = zp_entries; e->name != NULL; e++) {
        if (e->address == address) {
            return e->name;
        }
    }
    return NULL;
}

const char *prodos8_zp_description(uint8_t address) {
    for (const zp_entry_t *e = zp_entries; e->name != NULL; e++) {
        if (e->address == address) {
            return e->description;
        }
    }
    return NULL;
}

/*===========================================================================
 * Machine Identification
 *===========================================================================*/

apple2_machine_t prodos8_parse_machid(uint8_t machid) {
    /* Decode MACHID byte according to ProDOS TRM */
    uint8_t machine_bits = machid & MACHID_MACHINE_MASK;

    switch (machine_bits) {
        case 0x00: return MACHINE_II;
        case 0x08: return MACHINE_IIPLUS;
        case 0x80: return MACHINE_IIE;
        case 0x88: return MACHINE_IIE_ENH;
        case 0x00 | 0x10: return MACHINE_IIC;  /* IIc has bit 4 set differently */
        default:
            /* Check for IIgs */
            if ((machid & 0xCF) == 0x00) {
                return MACHINE_IIGS;
            }
            return MACHINE_UNKNOWN;
    }
}

const char *prodos8_machine_name(apple2_machine_t machine) {
    if (machine >= 0 && machine <= MACHINE_IIGS) {
        return machine_names[machine];
    }
    return "Unknown";
}

bool prodos8_machine_has_65c02(apple2_machine_t machine) {
    /* 65C02 is in IIe Enhanced, IIc, IIc+, and IIgs */
    return machine == MACHINE_IIE_ENH ||
           machine == MACHINE_IIC ||
           machine == MACHINE_IIC_PLUS ||
           machine == MACHINE_IIGS;
}
