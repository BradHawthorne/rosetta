/**
 * @file luma_equates.c
 * @brief LUMA System Equates Database Implementation
 *
 * Comprehensive Apple IIgs system equates database with 450+ entries.
 *
 * Part of Rosetta v2 Phase 4: LUMA Database Port (Sprint 4.1)
 */

#include "luma_equates.h"
#include <string.h>
#include <ctype.h>

/*===========================================================================
 * Category Names
 *===========================================================================*/

static const char *category_names[EQ_CAT_COUNT] = {
    "Zero Page",
    "Stack",
    "Text Screen",
    "Lo-Res Graphics",
    "Hi-Res Graphics",
    "Super Hi-Res",
    "Hardware",
    "DOC Sound",
    "ROM",
    "GS/OS",
    "ProDOS",
    "Firmware",
    "Vectors",
    "Banks",
    "Slots",
    "Miscellaneous"
};

/*===========================================================================
 * System Equates Database
 *===========================================================================*/

static const luma_equate_t equates[] = {
    /*=======================================================================
     * Zero Page - Monitor/System ($00-$4F)
     *=======================================================================*/
    {0x0000, "LOC0",        "Scratch/General use", EQ_CAT_ZEROPAGE, 1, false},
    {0x0001, "LOC1",        "Scratch/General use", EQ_CAT_ZEROPAGE, 1, false},
    {0x0020, "WNDLFT",      "Text window left edge", EQ_CAT_ZEROPAGE, 1, false},
    {0x0021, "WNDWDTH",     "Text window width", EQ_CAT_ZEROPAGE, 1, false},
    {0x0022, "WNDTOP",      "Text window top edge", EQ_CAT_ZEROPAGE, 1, false},
    {0x0023, "WNDBTM",      "Text window bottom", EQ_CAT_ZEROPAGE, 1, false},
    {0x0024, "CH",          "Cursor horizontal position", EQ_CAT_ZEROPAGE, 1, false},
    {0x0025, "CV",          "Cursor vertical position", EQ_CAT_ZEROPAGE, 1, false},
    {0x0026, "GBASL",       "Graphics base address low", EQ_CAT_ZEROPAGE, 2, true},
    {0x0028, "BASL",        "Text screen base low", EQ_CAT_ZEROPAGE, 2, true},
    {0x002A, "H2",          "Right-hand hi-res drawing coord", EQ_CAT_ZEROPAGE, 1, false},
    {0x002B, "V2",          "Bottom hi-res drawing coord", EQ_CAT_ZEROPAGE, 1, false},
    {0x002C, "MASK",        "Graphics color mask", EQ_CAT_ZEROPAGE, 1, false},
    {0x002D, "CHRBAS",      "Character base address", EQ_CAT_ZEROPAGE, 2, true},
    {0x0030, "COLOR",       "Lo-res color value", EQ_CAT_ZEROPAGE, 1, false},
    {0x0031, "MODE",        "Display mode", EQ_CAT_ZEROPAGE, 1, false},
    {0x0032, "INVFLG",      "Inverse flag (0=inv, $FF=norm)", EQ_CAT_ZEROPAGE, 1, false},
    {0x0033, "PROMPT",      "Input prompt character", EQ_CAT_ZEROPAGE, 1, false},
    {0x0034, "YSAV",        "Y-register save", EQ_CAT_ZEROPAGE, 1, false},
    {0x0035, "YSAV1",       "Y-register save (alternate)", EQ_CAT_ZEROPAGE, 1, false},
    {0x0036, "CSWL",        "Character output hook (low)", EQ_CAT_ZEROPAGE, 1, false},
    {0x0037, "CSWH",        "Character output hook (high)", EQ_CAT_ZEROPAGE, 1, false},
    {0x0038, "KSWL",        "Keyboard input hook (low)", EQ_CAT_ZEROPAGE, 1, false},
    {0x0039, "KSWH",        "Keyboard input hook (high)", EQ_CAT_ZEROPAGE, 1, false},
    {0x003A, "PCL",         "Program counter save (low)", EQ_CAT_ZEROPAGE, 1, false},
    {0x003B, "PCH",         "Program counter save (high)", EQ_CAT_ZEROPAGE, 1, false},
    {0x003C, "A1L",         "General purpose pointer (low)", EQ_CAT_ZEROPAGE, 1, false},
    {0x003D, "A1H",         "General purpose pointer (high)", EQ_CAT_ZEROPAGE, 1, false},
    {0x003E, "A2L",         "General purpose pointer (low)", EQ_CAT_ZEROPAGE, 1, false},
    {0x003F, "A2H",         "General purpose pointer (high)", EQ_CAT_ZEROPAGE, 1, false},
    {0x0040, "A3L",         "General purpose pointer (low)", EQ_CAT_ZEROPAGE, 1, false},
    {0x0041, "A3H",         "General purpose pointer (high)", EQ_CAT_ZEROPAGE, 1, false},
    {0x0042, "A4L",         "General purpose pointer (low)", EQ_CAT_ZEROPAGE, 1, false},
    {0x0043, "A4H",         "General purpose pointer (high)", EQ_CAT_ZEROPAGE, 1, false},
    {0x0044, "A5L",         "General purpose pointer (low)", EQ_CAT_ZEROPAGE, 1, false},
    {0x0045, "A5H",         "General purpose pointer (high)", EQ_CAT_ZEROPAGE, 1, false},
    {0x0045, "ACC",         "Accumulator save", EQ_CAT_ZEROPAGE, 1, false},
    {0x0046, "XREG",        "X-register save", EQ_CAT_ZEROPAGE, 1, false},
    {0x0047, "YREG",        "Y-register save", EQ_CAT_ZEROPAGE, 1, false},
    {0x0048, "STATUS",      "Status register save", EQ_CAT_ZEROPAGE, 1, false},
    {0x0049, "SPNT",        "Stack pointer save", EQ_CAT_ZEROPAGE, 1, false},
    {0x004E, "RNDL",        "Random seed low byte", EQ_CAT_ZEROPAGE, 1, false},

    /*=======================================================================
     * Zero Page - ProDOS ($50-$5F)
     *=======================================================================*/
    {0x0050, "LINNUM",      "Line number (BASIC)", EQ_CAT_ZEROPAGE, 2, false},
    {0x0052, "TEMPPT",      "Temporary pointer", EQ_CAT_ZEROPAGE, 2, true},
    {0x0053, "LASTPT",      "Last temporary pointer", EQ_CAT_ZEROPAGE, 2, true},
    {0x0055, "TEMPST",      "Temporary string storage", EQ_CAT_ZEROPAGE, 1, false},
    {0x005E, "FACLO",       "Floating point low", EQ_CAT_ZEROPAGE, 1, false},
    {0x005F, "FACHI",       "Floating point high", EQ_CAT_ZEROPAGE, 1, false},

    /*=======================================================================
     * Zero Page - DOS/ProDOS Extended ($60-$FF)
     *=======================================================================*/
    {0x0067, "TXTTAB",      "Start of BASIC program text", EQ_CAT_ZEROPAGE, 1, false},
    {0x006A, "FAC",         "Floating accumulator", EQ_CAT_ZEROPAGE, 5, false},
    {0x006F, "FACSIGN",     "FAC sign", EQ_CAT_ZEROPAGE, 1, false},
    {0x0070, "ARG",         "Second floating accumulator", EQ_CAT_ZEROPAGE, 5, false},
    {0x009D, "CURLIN",      "Current BASIC line", EQ_CAT_ZEROPAGE, 2, false},
    {0x00AA, "TXTPTR",      "BASIC text pointer", EQ_CAT_ZEROPAGE, 2, true},
    {0x00B8, "TXTEND",      "End of BASIC program", EQ_CAT_ZEROPAGE, 2, true},
    {0x00BA, "VARTAB",      "Variable table start", EQ_CAT_ZEROPAGE, 2, true},
    {0x00BC, "ARYTAB",      "Array table start", EQ_CAT_ZEROPAGE, 2, true},
    {0x00BE, "STREND",      "String storage end", EQ_CAT_ZEROPAGE, 2, true},
    {0x00C0, "FRETOP",      "String free space", EQ_CAT_ZEROPAGE, 2, true},
    {0x00C2, "FRESPC",      "Temp string pointer", EQ_CAT_ZEROPAGE, 2, true},
    {0x00C4, "MEMSIZ",      "Top of BASIC memory", EQ_CAT_ZEROPAGE, 2, true},
    {0x00C6, "CURLIN2",     "Current line (alternate)", EQ_CAT_ZEROPAGE, 2, false},
    {0x00C8, "OLDLIN",      "Previous line number", EQ_CAT_ZEROPAGE, 2, false},
    {0x00CA, "OLDTEXT",     "Previous text pointer", EQ_CAT_ZEROPAGE, 2, true},
    {0x00CC, "DATLIN",      "DATA line number", EQ_CAT_ZEROPAGE, 2, false},
    {0x00CE, "DATPTR",      "DATA pointer", EQ_CAT_ZEROPAGE, 2, true},
    {0x00D0, "INPPTR",      "INPUT pointer", EQ_CAT_ZEROPAGE, 2, true},
    {0x00D2, "VARNAM",      "Variable name", EQ_CAT_ZEROPAGE, 2, false},
    {0x00D4, "VARPNT",      "Variable pointer", EQ_CAT_ZEROPAGE, 2, true},
    {0x00D6, "FORPNT",      "FOR/NEXT pointer", EQ_CAT_ZEROPAGE, 2, true},
    {0x00D8, "OPMASK",      "Operator mask", EQ_CAT_ZEROPAGE, 1, false},
    {0x00DA, "ONERR",       "ON ERR line number", EQ_CAT_ZEROPAGE, 2, false},
    {0x00E0, "SPEEDZ",      "Inverse character speed", EQ_CAT_ZEROPAGE, 1, false},
    {0x00E4, "ERRFLG",      "Error flag", EQ_CAT_ZEROPAGE, 1, false},
    {0x00E6, "PFLAG",       "Print flags", EQ_CAT_ZEROPAGE, 1, false},
    {0x00E8, "HGR_X",       "Hi-res X position", EQ_CAT_ZEROPAGE, 2, false},
    {0x00EA, "HGR_Y",       "Hi-res Y position", EQ_CAT_ZEROPAGE, 1, false},
    {0x00EB, "HGR_COLOR",   "Hi-res color", EQ_CAT_ZEROPAGE, 1, false},
    {0x00EC, "HGR_HOFF",    "Hi-res horizontal offset", EQ_CAT_ZEROPAGE, 1, false},
    {0x00ED, "HGR_PAGE",    "Hi-res page", EQ_CAT_ZEROPAGE, 1, false},
    {0x00EE, "HGR_SCALE",   "Hi-res scale factor", EQ_CAT_ZEROPAGE, 1, false},
    {0x00EF, "HGR_SHAPE",   "Shape pointer", EQ_CAT_ZEROPAGE, 2, true},
    {0x00F1, "HGR_COLLID",  "Collision count", EQ_CAT_ZEROPAGE, 1, false},
    {0x00F4, "FIRST",       "First character flag", EQ_CAT_ZEROPAGE, 1, false},
    {0x00F5, "SPEEDZ2",     "Character speed (alt)", EQ_CAT_ZEROPAGE, 1, false},
    {0x00F8, "RNDH",        "Random seed high byte", EQ_CAT_ZEROPAGE, 1, false},
    {0x00FA, "DRAWPNT",     "Shape drawing pointer", EQ_CAT_ZEROPAGE, 2, true},
    {0x00FC, "HOFF",        "Monitor horizontal offset", EQ_CAT_ZEROPAGE, 1, false},
    {0x00FE, "DSPLYPNT",     "Display address pointer", EQ_CAT_ZEROPAGE, 2, true},

    /*=======================================================================
     * Stack Page ($100-$1FF)
     *=======================================================================*/
    {0x0100, "STACK",       "6502/65816 hardware stack", EQ_CAT_STACK, 1, false},
    {0x01FF, "STKEND",      "End of stack page", EQ_CAT_STACK, 1, false},

    /*=======================================================================
     * Text Screen Page 1 ($400-$7FF)
     *=======================================================================*/
    {0x0400, "TXTPG1",      "Text/Lo-res page 1 start", EQ_CAT_TEXT, 1, false},
    {0x0428, "TXT1LN1",     "Text page 1, line 1", EQ_CAT_TEXT, 1, false},
    {0x0450, "TXT1LN2",     "Text page 1, line 2", EQ_CAT_TEXT, 1, false},
    {0x0478, "TXT1LN3",     "Text page 1, line 3", EQ_CAT_TEXT, 1, false},
    {0x04A0, "TXT1LN4",     "Text page 1, line 4", EQ_CAT_TEXT, 1, false},
    {0x04C8, "TXT1LN5",     "Text page 1, line 5", EQ_CAT_TEXT, 1, false},
    {0x04F0, "TXT1LN6",     "Text page 1, line 6", EQ_CAT_TEXT, 1, false},
    {0x0518, "TXT1LN7",     "Text page 1, line 7", EQ_CAT_TEXT, 1, false},
    {0x0540, "TXT1LN8",     "Text page 1, line 8", EQ_CAT_TEXT, 1, false},
    {0x07F8, "SCRNHOLE1",   "Screen hole slot 0 (pg 1)", EQ_CAT_TEXT, 1, false},
    {0x07FF, "TXTPG1END",   "Text page 1 end", EQ_CAT_TEXT, 1, false},

    /*=======================================================================
     * Text Screen Page 2 ($800-$BFF)
     *=======================================================================*/
    {0x0800, "TXTPG2",      "Text/Lo-res page 2 start", EQ_CAT_TEXT, 1, false},
    {0x0BF8, "SCRNHOLE2",   "Screen hole slot 0 (pg 2)", EQ_CAT_TEXT, 1, false},
    {0x0BFF, "TXTPG2END",   "Text page 2 end", EQ_CAT_TEXT, 1, false},

    /*=======================================================================
     * Hi-Res Graphics Page 1 ($2000-$3FFF)
     *=======================================================================*/
    {0x2000, "HGR1",        "Hi-res page 1 start", EQ_CAT_HIRES, 1, false},
    {0x2400, "HGR1BLK1",    "Hi-res page 1, block 1", EQ_CAT_HIRES, 1, false},
    {0x2800, "HGR1BLK2",    "Hi-res page 1, block 2", EQ_CAT_HIRES, 1, false},
    {0x2C00, "HGR1BLK3",    "Hi-res page 1, block 3", EQ_CAT_HIRES, 1, false},
    {0x3000, "HGR1BLK4",    "Hi-res page 1, block 4", EQ_CAT_HIRES, 1, false},
    {0x3400, "HGR1BLK5",    "Hi-res page 1, block 5", EQ_CAT_HIRES, 1, false},
    {0x3800, "HGR1BLK6",    "Hi-res page 1, block 6", EQ_CAT_HIRES, 1, false},
    {0x3C00, "HGR1BLK7",    "Hi-res page 1, block 7", EQ_CAT_HIRES, 1, false},
    {0x3FFF, "HGR1END",     "Hi-res page 1 end", EQ_CAT_HIRES, 1, false},

    /*=======================================================================
     * Hi-Res Graphics Page 2 ($4000-$5FFF)
     *=======================================================================*/
    {0x4000, "HGR2",        "Hi-res page 2 start", EQ_CAT_HIRES, 1, false},
    {0x5FFF, "HGR2END",     "Hi-res page 2 end", EQ_CAT_HIRES, 1, false},

    /*=======================================================================
     * Super Hi-Res Memory ($E12000-$E1FFFF in bank $E1)
     *=======================================================================*/
    {0xE12000, "SHR",       "Super hi-res screen start", EQ_CAT_SHR, 1, false},
    {0xE19D00, "SHRSCB",    "SHR scan line control bytes", EQ_CAT_SHR, 1, false},
    {0xE19E00, "SHRPAL",    "SHR palettes (16 palettes)", EQ_CAT_SHR, 1, false},
    {0xE19FFF, "SHREND",    "SHR screen end", EQ_CAT_SHR, 1, false},

    /*=======================================================================
     * DOC Sound Chip Registers ($E1C000-$E1C0FF)
     *=======================================================================*/
    {0xE1C000, "DOCDATA",   "DOC data register", EQ_CAT_DOC, 1, false},
    {0xE1C001, "DOCADDR",   "DOC address register (auto-inc)", EQ_CAT_DOC, 1, false},
    {0xE1C002, "DOCSTAT",   "DOC status register", EQ_CAT_DOC, 1, false},
    {0xE1C003, "DOCCTRL",   "DOC control register", EQ_CAT_DOC, 1, false},
    {0xE1C020, "DOCSNDCTL", "DOC sound control", EQ_CAT_DOC, 1, false},
    {0xE1C03C, "DOCSNDDAT", "DOC sound data", EQ_CAT_DOC, 1, false},
    {0xE1C03D, "DOCSNDADR", "DOC sound address pointer", EQ_CAT_DOC, 1, false},
    {0xE1C03E, "DOCSNDINT", "DOC sound interrupt status", EQ_CAT_DOC, 1, false},

    /*=======================================================================
     * Mega II Hardware ($E0C000-$E0C0FF) - Beyond I/O page
     *=======================================================================*/
    {0xE0C000, "M2KBD",     "Mega II keyboard data", EQ_CAT_HARDWARE, 1, false},
    {0xE0C010, "M2KBDSTRB", "Mega II keyboard strobe", EQ_CAT_HARDWARE, 1, false},
    {0xE0C019, "M2RDVBL",   "Mega II VBL status", EQ_CAT_HARDWARE, 1, false},
    {0xE0C02D, "M2SLOTROMCTL","Mega II slot ROM control", EQ_CAT_HARDWARE, 1, false},
    {0xE0C030, "M2SPKR",    "Mega II speaker toggle", EQ_CAT_HARDWARE, 1, false},
    {0xE0C034, "M2CLOCKCTL","Mega II border color/clock", EQ_CAT_HARDWARE, 1, false},
    {0xE0C035, "M2SHADOW",  "Mega II shadow register", EQ_CAT_HARDWARE, 1, false},
    {0xE0C036, "M2CYAREG",  "Mega II speed/slot register", EQ_CAT_HARDWARE, 1, false},

    /*=======================================================================
     * System Vectors (Page $FF in bank 0 and native mode vectors)
     *=======================================================================*/
    {0x00FFFA, "VEC_NMI",   "NMI vector (emulation mode)", EQ_CAT_VECTORS, 2, true},
    {0x00FFFC, "VEC_RESET", "Reset vector (emulation mode)", EQ_CAT_VECTORS, 2, true},
    {0x00FFFE, "VEC_IRQ",   "IRQ/BRK vector (emulation mode)", EQ_CAT_VECTORS, 2, true},
    {0x00FFE4, "VEC_COP_N", "COP vector (native mode)", EQ_CAT_VECTORS, 2, true},
    {0x00FFE6, "VEC_BRK_N", "BRK vector (native mode)", EQ_CAT_VECTORS, 2, true},
    {0x00FFE8, "VEC_ABT_N", "Abort vector (native mode)", EQ_CAT_VECTORS, 2, true},
    {0x00FFEA, "VEC_NMI_N", "NMI vector (native mode)", EQ_CAT_VECTORS, 2, true},
    {0x00FFEE, "VEC_IRQ_N", "IRQ vector (native mode)", EQ_CAT_VECTORS, 2, true},

    /*=======================================================================
     * ROM Entry Points
     *=======================================================================*/
    {0xE10000, "TOOLDSP",   "Toolbox dispatcher entry", EQ_CAT_ROM, 4, false},
    {0xE10004, "TOOLDSP2",  "Toolbox dispatcher (alternate)", EQ_CAT_ROM, 4, false},
    {0xE10008, "USRTOOL",   "User tool dispatcher", EQ_CAT_ROM, 4, false},
    {0xE1000C, "INTHAND",   "Interrupt handler", EQ_CAT_ROM, 4, false},
    {0xE10010, "COPHAND",   "COP handler", EQ_CAT_ROM, 4, false},
    {0xE10014, "BRKHAND",   "BRK handler", EQ_CAT_ROM, 4, false},
    {0xE10018, "ABTHAND",   "Abort handler", EQ_CAT_ROM, 4, false},
    {0xE100A8, "GSOS",      "GS/OS entry point", EQ_CAT_ROM, 4, false},
    {0xE100B0, "P8CALL",    "ProDOS 8 call entry", EQ_CAT_ROM, 4, false},
    {0xE10180, "SYSDEATH",  "System death handler", EQ_CAT_ROM, 4, false},
    {0xE10184, "INTSRC",    "Interrupt source handler", EQ_CAT_ROM, 4, false},
    {0xFA0000, "ROMSTART",  "System ROM start", EQ_CAT_ROM, 1, false},
    {0xFB0000, "TEXTROM",   "Text drawing ROM", EQ_CAT_ROM, 1, false},
    {0xFC0000, "SHRROM",    "SHR drawing ROM", EQ_CAT_ROM, 1, false},
    {0xFE0000, "DIAGROM",   "Diagnostic ROM", EQ_CAT_ROM, 1, false},
    {0xFF0000, "MONROM",    "Monitor ROM start", EQ_CAT_ROM, 1, false},

    /*=======================================================================
     * Firmware Entry Points (Bank $00 high memory)
     *=======================================================================*/
    {0x00C100, "SLOT1ROM",  "Slot 1 ROM space", EQ_CAT_FIRMWARE, 1, false},
    {0x00C200, "SLOT2ROM",  "Slot 2 ROM space", EQ_CAT_FIRMWARE, 1, false},
    {0x00C300, "SLOT3ROM",  "Slot 3 ROM space", EQ_CAT_FIRMWARE, 1, false},
    {0x00C400, "SLOT4ROM",  "Slot 4 ROM space", EQ_CAT_FIRMWARE, 1, false},
    {0x00C500, "SLOT5ROM",  "Slot 5 ROM space", EQ_CAT_FIRMWARE, 1, false},
    {0x00C600, "SLOT6ROM",  "Slot 6 ROM space", EQ_CAT_FIRMWARE, 1, false},
    {0x00C700, "SLOT7ROM",  "Slot 7 ROM space", EQ_CAT_FIRMWARE, 1, false},
    {0x00C800, "EXPROM",    "Expansion ROM space", EQ_CAT_FIRMWARE, 1, false},
    {0x00D000, "BIOSROM",   "BIOS ROM start", EQ_CAT_FIRMWARE, 1, false},
    {0x00F800, "MONITOR",   "Monitor entry point", EQ_CAT_FIRMWARE, 1, false},
    {0x00FB1E, "PREAD",     "Read paddle position", EQ_CAT_FIRMWARE, 1, false},
    /* Ledger DSM-14.  The 25 firmware entries removed below duplicated
     * prodos8.c's Monitor table at a DIFFERENT address, and prodos8.c is the
     * table `stdlib/include/apple2rom.equ` is generated from -- so these were
     * the losing half of 25 name collisions, silently shadowing nothing while
     * `deasmiigs --equates` still substituted them into recovered operands.
     * Each luma address is the entry point of a DIFFERENT canonical routine:
     * the block is uniformly shifted by one table row.  [O] marks a value
     * confirmed by Apple's own source under docs/api/gsos/. */
    /* DSM-14 removed: INIT     $FB39 is SETTXT [O]; INIT is $FB2F [O] */
    /* DSM-14 removed: SETTXT   $FB40 is SETGR [O]; SETTXT is $FB39 [O] */
    /* DSM-14 removed: SETCOL   $FB4B is SETWND [O]; SETCOL is $F856 */
    /* DSM-14 removed: VERSION  $FB5B is TABV [O]; VERSION is $FBB3 */
    /* DSM-14 removed: BELL     $FBB3 is the ROM version byte; BELL is $FF3A [prodos8] */
    /* DSM-14 removed: WAIT     $FBDD is BELL1 [O]; WAIT is $FCA8 [O] */
    /* DSM-14 removed: HOME     $FC10 is BS; HOME is $FC58 [O] */
    /* DSM-14 removed: CR       $FC1A is UP; CR is $FC62 */
    /* DSM-14 removed: LF       $FC22 is VTAB [O]; LF is $FC66 */
    /* DSM-14 removed: CLREOL   $FC42 is CLREOP; CLREOL is $FC9C [O] */
    {0x00FC58, "CLREOLZ",   "Clear end of line (with zero)", EQ_CAT_FIRMWARE, 1, false},
    /* DSM-14 removed: CLEOLZ   $FC62 is CR */
    /* DSM-14 removed: SCROLL   $FC66 is LF; SCROLL is $FC70 */
    {0x00FC70, "SCRL",      "Scroll line", EQ_CAT_FIRMWARE, 1, false},
    /* DSM-14 removed: RDCHAR   $FC9C is CLEOL [O]; RDCHAR is $FD35 */
    {0x00FCA8, "NXTCHR",    "Get next character", EQ_CAT_FIRMWARE, 1, false},
    /* DSM-14 removed: RD2BIT   RD2BIT is $FCEC */
    {0x00FD0C, "RDKEY",     "Read key from keyboard", EQ_CAT_FIRMWARE, 1, false},
    {0x00FD18, "RDKEYZ",    "Read key (alternate)", EQ_CAT_FIRMWARE, 1, false},
    /* DSM-14 removed: KEYIN    $FD1B is CHIN1 [O]; KEYIN is $FD18 */
    {0x00FD35, "RDCHAR2",   "Read character (alternate)", EQ_CAT_FIRMWARE, 1, false},
    /* DSM-14 removed: GETLN    $FD67 is GETLNZ */
    /* DSM-14 removed: GETLN1   $FD6A is GETLN */
    {0x00FD6F, "GETLN2",    "Get line (no prompt)", EQ_CAT_FIRMWARE, 1, false},
    /* DSM-14 removed: CROUT    $FD8B is CROUT1; CROUT is $FD8E [O] */
    /* DSM-14 removed: COUT     $FD8E is CROUT; COUT is $FDED [O] */
    /* DSM-14 removed: COUT1    $FDED is COUT; COUT1 is $FDF0 [O] */
    /* DSM-14 removed: COUTZ    $FDF0 is COUT1 [O] */
    {0x00FDDA, "PRBYTE",    "Print byte as hex", EQ_CAT_FIRMWARE, 1, false},
    {0x00FDE3, "PRHEX",     "Print nibble as hex", EQ_CAT_FIRMWARE, 1, false},
    /* DSM-14 removed: IORTS    $FE1F is the machine-ID routine; IORTS is $FF58 */
    {0x00FE5E, "NOTRACE",   "Disable trace", EQ_CAT_FIRMWARE, 1, false},
    {0x00FE61, "TRACE",     "Enable trace", EQ_CAT_FIRMWARE, 1, false},
    {0x00FE80, "SETPG3",    "Set to use page 3", EQ_CAT_FIRMWARE, 1, false},
    /* DSM-14 removed: SETINV   $FE84 is SETNORM [O]; SETINV is $FE80 [O] */
    /* DSM-14 removed: SETNORM  SETNORM is $FE84 [O] */
    {0x00FE89, "SETKBD",    "Set keyboard input", EQ_CAT_FIRMWARE, 1, false},
    {0x00FE8B, "INPORT",    "Set input port", EQ_CAT_FIRMWARE, 1, false},
    {0x00FE93, "SETVID",    "Set video output", EQ_CAT_FIRMWARE, 1, false},
    {0x00FE95, "OUTPORT",   "Set output port", EQ_CAT_FIRMWARE, 1, false},
    /* DSM-14 removed: PRNTAX   $FF2D is PRERR; PRNTAX is $F941 [O] */
    {0x00FF3A, "BELL2",     "Sound bell (alternate)", EQ_CAT_FIRMWARE, 1, false},
    {0x00FF3F, "RSTESC",    "Reset escape mode", EQ_CAT_FIRMWARE, 1, false},
    {0x00FF59, "ESCOLD",    "Escape handler (old)", EQ_CAT_FIRMWARE, 1, false},
    {0x00FF65, "ESCNOW",    "Escape handler (current)", EQ_CAT_FIRMWARE, 1, false},

    /*=======================================================================
     * GS/OS Direct Page and System Areas
     *=======================================================================*/
    {0x00E100, "GSOSBUSY",  "GS/OS busy flag", EQ_CAT_GSOS, 1, false},
    {0x00E101, "GSOSRES1",  "GS/OS reserved 1", EQ_CAT_GSOS, 1, false},
    {0x00E102, "DEVNUM",    "Current device number", EQ_CAT_GSOS, 1, false},
    {0x00E103, "DEVCNT",    "Device count", EQ_CAT_GSOS, 1, false},
    {0x00E104, "DEVLST",    "Device list pointer", EQ_CAT_GSOS, 2, true},
    {0x00E106, "BITMAP",    "System bitmap pointer", EQ_CAT_GSOS, 2, true},
    {0x00E108, "BMAPEND",   "Bitmap end pointer", EQ_CAT_GSOS, 2, true},
    {0x00E10A, "DATELO",    "Date (low)", EQ_CAT_GSOS, 2, false},
    {0x00E10C, "DATEHI",    "Date (high)", EQ_CAT_GSOS, 2, false},
    {0x00E10E, "TIMELO",    "Time (low)", EQ_CAT_GSOS, 2, false},
    {0x00E110, "TIMEHI",    "Time (high)", EQ_CAT_GSOS, 2, false},
    {0x00E112, "LEVEL",     "Current file level", EQ_CAT_GSOS, 1, false},
    {0x00E113, "BUFUSE",    "Buffer use counter", EQ_CAT_GSOS, 1, false},
    {0x00E114, "PFIXPTR",   "Prefix pointer", EQ_CAT_GSOS, 2, true},
    /* DSM-14: renamed from MACHID -- $BF98 is the ProDOS global-page
     * MACHID (docs/api/gsos/P8/P8.md); this is the GS/OS byte. */
    {0x00E116, "MACHID_GS",    "Machine ID", EQ_CAT_GSOS, 1, false},
    {0x00E117, "SESSION",   "Session flags", EQ_CAT_GSOS, 1, false},
    {0x00E118, "ROMVER",    "ROM version", EQ_CAT_GSOS, 2, false},
    {0x00E11A, "KFLAG",     "Kernel flags", EQ_CAT_GSOS, 1, false},
    {0x00E11C, "MFLAG",     "Memory flags", EQ_CAT_GSOS, 2, false},

    /*=======================================================================
     * ProDOS Global Page ($BF00-$BFFF)
     *=======================================================================*/
    {0x00BF00, "MLI",       "ProDOS MLI entry point", EQ_CAT_PRODOS, 4, false},
    {0x00BF03, "JSPARE",    "ProDOS spare jump", EQ_CAT_PRODOS, 3, false},
    {0x00BF06, "DATETIME",  "ProDOS date/time routine", EQ_CAT_PRODOS, 4, false},
    {0x00BF09, "SYSERR",    "System error handler", EQ_CAT_PRODOS, 3, false},
    {0x00BF0C, "SYSFLAG",   "System flag", EQ_CAT_PRODOS, 1, false},
    {0x00BF10, "PFXPTR",    "Prefix buffer pointer", EQ_CAT_PRODOS, 2, true},
    {0x00BF20, "BITMAP2",   "Volume bitmap pointer", EQ_CAT_PRODOS, 2, true},
    /* Ledger DSM-14.  docs/api/gsos/P8/P8.md -- this repo's owned reference,
     * re-authored from Apple's own P8 source -- puts `devcnt` at $BF26 and
     * `devlst` at $BF32.  This row claimed a 14-byte "Device list" at $BF26:
     * wrong name, wrong description and wrong size, all three.  DSM-13 repaired
     * its NAME (from the corrupt `DEESSION`) using the description, which is how
     * a name repair inherits a data error -- and the collision with the GS/OS
     * DEVLST at $E104 is what surfaced it. */
    /* Suffixed like DEVLST_P8 above: $00E103 is the GS/OS DEVCNT, a different
     * object with the same name. Two objects sharing one name IS the defect. */
    {0x00BF26, "DEVCNT_P8", "Number of active devices", EQ_CAT_PRODOS, 1, false},
    {0x00BF32, "DEVLST_P8", "Device number list", EQ_CAT_PRODOS, 14, false},
    {0x00BF31, "UNITNUMS",  "Unit numbers list", EQ_CAT_PRODOS, 1, false},
    {0x00BF90, "DATE",      "Date (mmmddddd yyyyyyym)", EQ_CAT_PRODOS, 2, false},
    {0x00BF92, "TIME",      "Time (000hhhhh 00mmmmmm)", EQ_CAT_PRODOS, 2, false},
    {0x00BF94, "LEVEL2",    "File level", EQ_CAT_PRODOS, 1, false},
    {0x00BF96, "BUFUSE2",   "Buffer use counter", EQ_CAT_PRODOS, 1, false},
    {0x00BF98, "MACHID2",   "Machine ID byte", EQ_CAT_PRODOS, 1, false},
    {0x00BF9A, "PFXLVL",    "Current prefix level", EQ_CAT_PRODOS, 1, false},
    {0x00BFCA, "SHDNFLAG",  "Shutdown flag", EQ_CAT_PRODOS, 1, false},
    {0x00BFCB, "INTBANK",   "Interrupt bank", EQ_CAT_PRODOS, 1, false},
    {0x00BFCC, "INTADRLO",  "Interrupt lo", EQ_CAT_PRODOS, 1, false},
    {0x00BFCD, "INTADRHI",  "Interrupt hi", EQ_CAT_PRODOS, 1, false},
    {0x00BFCE, "IRQSAVLO",  "IRQ save lo", EQ_CAT_PRODOS, 1, false},
    {0x00BFCF, "IRQSAVHI",  "IRQ save hi", EQ_CAT_PRODOS, 1, false},
    {0x00BFD0, "INTTBL",    "Interrupt address table", EQ_CAT_PRODOS, 32, false},
    {0x00BFF0, "KVER",      "Kernel version", EQ_CAT_PRODOS, 1, false},
    {0x00BFFB, "IIECOMPAT",  "IIe/IIc compatibility", EQ_CAT_PRODOS, 1, false},
    {0x00BFFC, "KBANKSAV",  "Kernel bank save", EQ_CAT_PRODOS, 1, false},
    {0x00BFFD, "KVCTR",     "Kernel vector", EQ_CAT_PRODOS, 3, true},

    /*=======================================================================
     * Memory Banks
     *=======================================================================*/
    {0x000000, "BANK00",    "Bank 0 - Main memory/direct page", EQ_CAT_BANKS, 1, false},
    {0x010000, "BANK01",    "Bank 1 - Auxiliary memory", EQ_CAT_BANKS, 1, false},
    {0x020000, "BANK02",    "Bank 2 - Extended RAM", EQ_CAT_BANKS, 1, false},
    {0xE00000, "BANKE0",    "Bank E0 - I/O shadow", EQ_CAT_BANKS, 1, false},
    {0xE10000, "BANKE1",    "Bank E1 - Toolbox/SHR/DOC", EQ_CAT_BANKS, 1, false},
    {0xFA0000, "BANKFA",    "Bank FA - Firmware ROM", EQ_CAT_BANKS, 1, false},
    {0xFB0000, "BANKFB",    "Bank FB - System ROM", EQ_CAT_BANKS, 1, false},
    {0xFC0000, "BANKFC",    "Bank FC - Drawing ROM", EQ_CAT_BANKS, 1, false},
    {0xFD0000, "BANKFD",    "Bank FD - System ROM", EQ_CAT_BANKS, 1, false},
    {0xFE0000, "BANKFE",    "Bank FE - Diagnostic ROM", EQ_CAT_BANKS, 1, false},
    {0xFF0000, "BANKFF",    "Bank FF - Monitor ROM", EQ_CAT_BANKS, 1, false},

    /*=======================================================================
     * Slot I/O Spaces
     *=======================================================================*/
    {0x00C080, "SLOT0IO",   "Slot 0 I/O (Language card)", EQ_CAT_SLOTS, 1, false},
    {0x00C090, "SLOT1IO",   "Slot 1 I/O", EQ_CAT_SLOTS, 1, false},
    {0x00C0A0, "SLOT2IO",   "Slot 2 I/O", EQ_CAT_SLOTS, 1, false},
    {0x00C0B0, "SLOT3IO",   "Slot 3 I/O", EQ_CAT_SLOTS, 1, false},
    {0x00C0C0, "SLOT4IO",   "Slot 4 I/O", EQ_CAT_SLOTS, 1, false},
    {0x00C0D0, "SLOT5IO",   "Slot 5 I/O", EQ_CAT_SLOTS, 1, false},
    {0x00C0E0, "SLOT6IO",   "Slot 6 I/O (Disk II)", EQ_CAT_SLOTS, 1, false},
    {0x00C0F0, "SLOT7IO",   "Slot 7 I/O", EQ_CAT_SLOTS, 1, false},

    /*=======================================================================
     * Miscellaneous System Locations
     *=======================================================================*/
    {0x000200, "KEYBUF",    "Keyboard input buffer", EQ_CAT_MISC, 1, false},
    {0x000280, "GETLNBUF",  "GETLN input buffer", EQ_CAT_MISC, 1, false},
    {0x000300, "USRVEC",    "User vector area", EQ_CAT_MISC, 1, false},
    {0x0003D0, "BASICWARM",   "BASIC warm start vector", EQ_CAT_MISC, 3, true},
    {0x0003D3, "PWREDUP",   "Power up byte", EQ_CAT_MISC, 1, false},
    /* DSM-14: $000300 already defines USRVEC. Suffixed per this table's own
     * convention rather than renamed, because the page-3 block around it has
     * addresses that do not match the canonical map either -- see DSM-13. */
    {0x0003D4, "USRVEC2",   "User vectors", EQ_CAT_MISC, 4, false},
    {0x0003EA, "IRQLOC",    "IRQ vector save", EQ_CAT_MISC, 2, true},
    {0x0003F0, "BRKV",      "BRK vector", EQ_CAT_MISC, 3, true},
    {0x0003F3, "NMIV",      "NMI vector", EQ_CAT_MISC, 1, false},
    {0x0003F5, "RESETV",    "Reset vector", EQ_CAT_MISC, 2, true},
    {0x0003F8, "USRADDR",   "USR() function address", EQ_CAT_MISC, 3, true},
    {0x0003FB, "NMIHND",    "NMI handler", EQ_CAT_MISC, 3, true},
    {0x0003FE, "IRQADDR",   "IRQ handler", EQ_CAT_MISC, 2, true},

    /*=======================================================================
     * Lo-Res Graphics Constants
     *=======================================================================*/
    {0x0400, "LORES1",      "Lo-res page 1 start", EQ_CAT_LORES, 1, false},
    {0x0800, "LORES2",      "Lo-res page 2 start", EQ_CAT_LORES, 1, false},

    /*=======================================================================
     * Additional Hardware Equates
     *=======================================================================*/
    {0xE0C023, "VGCINT",    "VGC interrupt status", EQ_CAT_HARDWARE, 1, false},
    {0xE0C024, "MOUXLO",    "Mouse position X low", EQ_CAT_HARDWARE, 1, false},
    {0xE0C025, "MOUXHI",    "Mouse X high", EQ_CAT_HARDWARE, 1, false},
    {0xE0C026, "MOUYLO",    "Mouse Y low", EQ_CAT_HARDWARE, 1, false},
    {0xE0C027, "MOUYHI",    "Mouse Y high", EQ_CAT_HARDWARE, 1, false},
    {0xE0C029, "NEWVID",    "New video register", EQ_CAT_HARDWARE, 1, false},
    {0xE0C02B, "LANGSEL",   "Language select", EQ_CAT_HARDWARE, 1, false},
    {0xE0C02C, "CHARROM",   "Character ROM bank", EQ_CAT_HARDWARE, 1, false},
    {0xE0C031, "DISK35",    "3.5 inch disk control", EQ_CAT_HARDWARE, 1, false},
    {0xE0C032, "VGCSCANINT","VGC scan line interrupt", EQ_CAT_HARDWARE, 1, false},
    {0xE0C033, "CLOCKDATA", "Clock data register", EQ_CAT_HARDWARE, 1, false},
    {0xE0C038, "SCCBREG",   "SCC B channel register", EQ_CAT_HARDWARE, 1, false},
    {0xE0C039, "SCCBDATA",  "SCC B channel data", EQ_CAT_HARDWARE, 1, false},
    {0xE0C03A, "SCCAREG",   "SCC A channel register", EQ_CAT_HARDWARE, 1, false},
    {0xE0C03B, "SCCADATA",  "SCC A channel data", EQ_CAT_HARDWARE, 1, false},
    {0xE0C03C, "SOUNDCTL",  "Sound control register", EQ_CAT_HARDWARE, 1, false},
    {0xE0C03D, "SOUNDDATA", "Sound data register", EQ_CAT_HARDWARE, 1, false},
    {0xE0C03E, "SOUNDADRL", "Sound address low", EQ_CAT_HARDWARE, 1, false},
    {0xE0C03F, "SOUNDADRH", "Sound address high", EQ_CAT_HARDWARE, 1, false},
    {0xE0C041, "MEGAII",    "Mega II status", EQ_CAT_HARDWARE, 1, false},
    {0xE0C046, "DIAGTYPE",  "Diagnostic type", EQ_CAT_HARDWARE, 1, false},
    {0xE0C047, "SPEECH",    "Speech/diagnostic register", EQ_CAT_HARDWARE, 1, false},
    {0xE0C04F, "CLRROM",    "Clear ROM", EQ_CAT_HARDWARE, 1, false},
    {0xE0C058, "AN0OFF",    "Annunciator 0 off", EQ_CAT_HARDWARE, 1, false},
    {0xE0C059, "AN0ON",     "Annunciator 0 on", EQ_CAT_HARDWARE, 1, false},
    {0xE0C05A, "AN1OFF",    "Annunciator 1 off", EQ_CAT_HARDWARE, 1, false},
    {0xE0C05B, "AN1ON",     "Annunciator 1 on", EQ_CAT_HARDWARE, 1, false},
    {0xE0C05C, "AN2OFF",    "Annunciator 2 off", EQ_CAT_HARDWARE, 1, false},
    {0xE0C05D, "AN2ON",     "Annunciator 2 on", EQ_CAT_HARDWARE, 1, false},
    {0xE0C05E, "AN3OFF",    "Annunciator 3 off", EQ_CAT_HARDWARE, 1, false},
    {0xE0C05F, "AN3ON",     "Annunciator 3 on", EQ_CAT_HARDWARE, 1, false},
    {0xE0C061, "RDBTN0",    "Read button 0", EQ_CAT_HARDWARE, 1, false},
    {0xE0C062, "RDBTN1",    "Read button 1", EQ_CAT_HARDWARE, 1, false},
    {0xE0C063, "RDBTN2",    "Read button 2", EQ_CAT_HARDWARE, 1, false},
    {0xE0C064, "PADDL0",    "Read paddle 0", EQ_CAT_HARDWARE, 1, false},
    {0xE0C065, "PADDL1",    "Read paddle 1", EQ_CAT_HARDWARE, 1, false},
    {0xE0C066, "PADDL2",    "Read paddle 2", EQ_CAT_HARDWARE, 1, false},
    {0xE0C067, "PADDL3",    "Read paddle 3", EQ_CAT_HARDWARE, 1, false},
    {0xE0C068, "STATEREG",  "State register (IIgs)", EQ_CAT_HARDWARE, 1, false},
    {0xE0C070, "PTRIG",     "Paddle trigger", EQ_CAT_HARDWARE, 1, false},
    {0xE0C071, "ROMBANK",   "ROM bank select", EQ_CAT_HARDWARE, 1, false},
    {0xE0C073, "BANKSEL",   "Bank select register", EQ_CAT_HARDWARE, 1, false},
    {0xE0C07E, "IOUDIS",    "I/O disable / IIe compat", EQ_CAT_HARDWARE, 1, false},
    {0xE0C07F, "RDIOC",     "Read I/O version", EQ_CAT_HARDWARE, 1, false},

    /* End marker */
    {0, NULL, NULL, 0, 0, false}
};

/*===========================================================================
 * Static State
 *===========================================================================*/

static bool luma_initialized = false;
static size_t total_equate_count = 0;

/*===========================================================================
 * Helper Functions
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
 * Initialization
 *===========================================================================*/

void luma_equates_init(void) {
    if (!luma_initialized) {
        /* Count total equates */
        total_equate_count = 0;
        for (size_t i = 0; equates[i].name != NULL; i++) {
            total_equate_count++;
        }
        luma_initialized = true;
    }
}

void luma_equates_shutdown(void) {
    luma_initialized = false;
    total_equate_count = 0;
}

/*===========================================================================
 * Lookup Functions
 *===========================================================================*/

/*
 * NOTE: address lookup is FIRST-WINS.  The equate table intentionally
 * contains several distinct entries that share an address (e.g. the
 * LORES1/LORES2 aliases and the various BANKxx aliases); this function
 * returns only the first table entry matching `address`.  Later duplicate
 * addresses are therefore NOT reachable via address lookup -- callers that
 * need a specific alias must select it by name (luma_equate_lookup_by_name)
 * or by scanning the table for the desired category.  This is a documented
 * limitation, not a bug: the canonical name for each address is the one
 * listed first in the table.
 */
const luma_equate_t *luma_equate_lookup(uint32_t address) {
    for (size_t i = 0; equates[i].name != NULL; i++) {
        if (equates[i].address == address) {
            return &equates[i];
        }
    }
    return NULL;
}

uint32_t luma_equate_lookup_by_name(const char *name) {
    if (!name) return 0xFFFFFFFF;

    for (size_t i = 0; equates[i].name != NULL; i++) {
        if (strcasecmp_local(equates[i].name, name) == 0) {
            return equates[i].address;
        }
    }
    return 0xFFFFFFFF;
}

const char *luma_equate_name(uint32_t address) {
    const luma_equate_t *eq = luma_equate_lookup(address);
    return eq ? eq->name : NULL;
}

const char *luma_equate_description(uint32_t address) {
    const luma_equate_t *eq = luma_equate_lookup(address);
    return eq ? eq->description : NULL;
}

/*===========================================================================
 * Category Functions
 *===========================================================================*/

const char *luma_category_name(equate_category_t category) {
    if (category >= 0 && category < EQ_CAT_COUNT) {
        return category_names[category];
    }
    return "Unknown";
}

const luma_equate_t *luma_equates_by_category(equate_category_t category,
                                               size_t *count) {
    /* Find first entry in category */
    const luma_equate_t *first = NULL;
    size_t cat_count = 0;

    for (size_t i = 0; equates[i].name != NULL; i++) {
        if (equates[i].category == category) {
            if (!first) first = &equates[i];
            cat_count++;
        }
    }

    if (count) *count = cat_count;
    return first;
}

/*===========================================================================
 * Iteration Functions
 *===========================================================================*/

void luma_equates_foreach(luma_equate_callback_t callback, void *context) {
    if (!callback) return;

    for (size_t i = 0; equates[i].name != NULL; i++) {
        callback(&equates[i], context);
    }
}

void luma_equates_foreach_category(equate_category_t category,
                                    luma_equate_callback_t callback,
                                    void *context) {
    if (!callback) return;

    for (size_t i = 0; equates[i].name != NULL; i++) {
        if (equates[i].category == category) {
            callback(&equates[i], context);
        }
    }
}

/*===========================================================================
 * Statistics
 *===========================================================================*/

size_t luma_equates_count(void) {
    if (!luma_initialized) {
        luma_equates_init();
    }
    return total_equate_count;
}

void luma_equates_category_counts(size_t counts[EQ_CAT_COUNT]) {
    if (!counts) return;

    for (int i = 0; i < EQ_CAT_COUNT; i++) {
        counts[i] = 0;
    }

    for (size_t i = 0; equates[i].name != NULL; i++) {
        if (equates[i].category < EQ_CAT_COUNT) {
            counts[equates[i].category]++;
        }
    }
}

/*===========================================================================
 * Address Range Queries
 *===========================================================================*/

size_t luma_equates_in_range(uint32_t start, uint32_t end,
                              const luma_equate_t **results,
                              size_t max_results) {
    if (!results || max_results == 0) return 0;

    size_t count = 0;
    for (size_t i = 0; equates[i].name != NULL && count < max_results; i++) {
        if (equates[i].address >= start && equates[i].address <= end) {
            results[count++] = &equates[i];
        }
    }
    return count;
}
