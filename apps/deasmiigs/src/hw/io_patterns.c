/**
 * @file io_patterns.c
 * @brief Apple IIgs I/O Register Pattern Database Implementation
 *
 * Contains the comprehensive database of Apple IIgs I/O registers
 * and pattern matching logic for disassembly annotation.
 *
 * Part of Rosetta v2 Phase 1: IIgs Hardware Foundation
 */

#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include "platform_compat.h"
#include "hw/io_patterns.h"
#include "hw/softswitch_regs.h"

/* String comparison - platform_compat.h maps strcasecmp for MSVC */
#ifndef _MSC_VER
#include <strings.h>
#endif

/*===========================================================================
 * Static I/O Register Database
 *===========================================================================*/

static const io_reg_entry_t io_database[] = {
    /* Keyboard ($C000-$C01F) */
    {0xC000, "KBD",       "KEYBOARD",    "Keyboard data / 80STORE off",        IO_ACCESS_READ | IO_ACCESS_WRITE, IIGS_SUBSYS_KEYBOARD},
    {0xC001, "80STOREON", NULL,          "80STORE on",                         IO_ACCESS_WRITE | IO_ACCESS_STROBE, IIGS_SUBSYS_MEMORY},
    {0xC002, "RDMAINRAM", NULL,          "Read from main RAM",                 IO_ACCESS_WRITE | IO_ACCESS_STROBE, IIGS_SUBSYS_MEMORY},
    {0xC003, "RDCARDRAM", NULL,          "Read from auxiliary RAM",            IO_ACCESS_WRITE | IO_ACCESS_STROBE, IIGS_SUBSYS_MEMORY},
    {0xC004, "WRMAINRAM", NULL,          "Write to main RAM",                  IO_ACCESS_WRITE | IO_ACCESS_STROBE, IIGS_SUBSYS_MEMORY},
    {0xC005, "WRCARDRAM", NULL,          "Write to auxiliary RAM",             IO_ACCESS_WRITE | IO_ACCESS_STROBE, IIGS_SUBSYS_MEMORY},
    /* Ledger DSM-15: swapped. $C006 turns INTCXROM OFF, $C007 turns it ON. */
    {0xC006, "SETSLOTCXROM", "SLOTCXROM","Use peripheral slot C ROM",          IO_ACCESS_WRITE | IO_ACCESS_STROBE, IIGS_SUBSYS_ROM},
    {0xC007, "SETINTCXROM", "INTCXROM",  "Use internal slot C ROM",            IO_ACCESS_WRITE | IO_ACCESS_STROBE, IIGS_SUBSYS_ROM},
    {0xC008, "SETSTDZP",  "STDZP",       "Use main zero page/stack",           IO_ACCESS_WRITE | IO_ACCESS_STROBE, IIGS_SUBSYS_MEMORY},
    {0xC009, "SETALTZP",  "ALTZP",       "Use auxiliary zero page/stack",      IO_ACCESS_WRITE | IO_ACCESS_STROBE, IIGS_SUBSYS_MEMORY},
    {0xC00A, "SETINTC3ROM", NULL,        "Use internal slot 3 ROM",            IO_ACCESS_WRITE | IO_ACCESS_STROBE, IIGS_SUBSYS_ROM},
    {0xC00B, "SETSLOTC3ROM", NULL,       "Use peripheral slot 3 ROM",          IO_ACCESS_WRITE | IO_ACCESS_STROBE, IIGS_SUBSYS_ROM},
    {0xC00C, "CLR80VID",  "80VIDOFF",    "Disable 80-column mode",             IO_ACCESS_WRITE | IO_ACCESS_STROBE, IIGS_SUBSYS_VIDEO},
    {0xC00D, "SET80VID",  "80VIDON",     "Enable 80-column mode",              IO_ACCESS_WRITE | IO_ACCESS_STROBE, IIGS_SUBSYS_VIDEO},
    {0xC00E, "CLRALTCHAR", NULL,         "Use primary character set",          IO_ACCESS_WRITE | IO_ACCESS_STROBE, IIGS_SUBSYS_VIDEO},
    {0xC00F, "SETALTCHAR", NULL,         "Use alternate character set",        IO_ACCESS_WRITE | IO_ACCESS_STROBE, IIGS_SUBSYS_VIDEO},

    {0xC010, "KBDSTRB",   "STROBE",      "Clear keyboard strobe",              IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_KEYBOARD},
    {0xC011, "RDLCBNK2",  NULL,          "Read LC bank 2 status",              IO_ACCESS_READ | IO_ACCESS_STATUS, IIGS_SUBSYS_MEMORY},
    {0xC012, "RDLCRAM",   NULL,          "Read LC RAM status",                 IO_ACCESS_READ | IO_ACCESS_STATUS, IIGS_SUBSYS_MEMORY},
    {0xC013, "RDRAMRD",   NULL,          "Read RAMRD status",                  IO_ACCESS_READ | IO_ACCESS_STATUS, IIGS_SUBSYS_MEMORY},
    {0xC014, "RDRAMWRT",  NULL,          "Read RAMWRT status",                 IO_ACCESS_READ | IO_ACCESS_STATUS, IIGS_SUBSYS_MEMORY},
    {0xC015, "RDCXROM",   NULL,          "Read INTCXROM status",               IO_ACCESS_READ | IO_ACCESS_STATUS, IIGS_SUBSYS_ROM},
    {0xC016, "RDALTZP",   NULL,          "Read ALTZP status",                  IO_ACCESS_READ | IO_ACCESS_STATUS, IIGS_SUBSYS_MEMORY},
    {0xC017, "RDC3ROM",   NULL,          "Read SLOTC3ROM status",              IO_ACCESS_READ | IO_ACCESS_STATUS, IIGS_SUBSYS_ROM},
    {0xC018, "RD80STORE", NULL,          "Read 80STORE status",                IO_ACCESS_READ | IO_ACCESS_STATUS, IIGS_SUBSYS_MEMORY},
    {0xC019, "RDVBL",     "VBL",         "Read vertical blank status",         IO_ACCESS_READ | IO_ACCESS_STATUS, IIGS_SUBSYS_VIDEO},
    {0xC01A, "RDTEXT",    NULL,          "Read TEXT mode status",              IO_ACCESS_READ | IO_ACCESS_STATUS, IIGS_SUBSYS_VIDEO},
    {0xC01B, "RDMIXED",   NULL,          "Read MIXED mode status",             IO_ACCESS_READ | IO_ACCESS_STATUS, IIGS_SUBSYS_VIDEO},
    {0xC01C, "RDPAGE2",   NULL,          "Read PAGE2 status",                  IO_ACCESS_READ | IO_ACCESS_STATUS, IIGS_SUBSYS_VIDEO},
    {0xC01D, "RDHIRES",   NULL,          "Read HIRES status",                  IO_ACCESS_READ | IO_ACCESS_STATUS, IIGS_SUBSYS_VIDEO},
    {0xC01E, "RDALTCHAR", NULL,          "Read ALTCHAR status",                IO_ACCESS_READ | IO_ACCESS_STATUS, IIGS_SUBSYS_VIDEO},
    {0xC01F, "RD80VID",   NULL,          "Read 80VID status",                  IO_ACCESS_READ | IO_ACCESS_STATUS, IIGS_SUBSYS_VIDEO},

    /* Tape and Utility Strobes ($C020-$C02F) */
    {0xC020, "TAPEOUT",   NULL,          "Cassette output toggle",             IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_UNKNOWN},
    {0xC021, "MONOCOLOR", NULL,          "Color/mono mode (IIgs)",             IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_VIDEO},
    {0xC022, "TBCOLOR",   "SCREENCOLOR", "Text fg/bg color (IIgs)",            IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_VIDEO},
    {0xC023, "VGCINT",    NULL,          "VGC interrupt status (IIgs)",        IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_INTERRUPT},
    {0xC024, "MOUSEDATA", NULL,          "Mouse data (IIgs)",                  IO_ACCESS_READ | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_ADB},
    {0xC025, "KEYMODREG", NULL,          "Keyboard modifier register (IIgs)", IO_ACCESS_READ | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_ADB},
    {0xC026, "DATAREG",   "ADBDATA",     "ADB data register (IIgs)",           IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_ADB},
    {0xC027, "KMSTATUS",  "ADBSTATUS",   "ADB status register (IIgs)",         IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_ADB},
    {0xC028, "ROMBANK",   NULL,          "ROM bank select (IIgs)",             IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_ROM},
    {0xC029, "NEWVIDEO",  "SHR_NEWVIDEO","New video mode register (IIgs)",     IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_SHR},
    {0xC02B, "LANGSEL",   NULL,          "Language select (IIgs)",             IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_VIDEO},
    {0xC02C, "CHARROM",   NULL,          "Character ROM select (IIgs)",        IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_VIDEO},
    {0xC02D, "SLTROMSEL", NULL,          "Slot ROM select (IIgs)",             IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_SLOT},
    {0xC02E, "VERTCNT",   NULL,          "Vertical counter (IIgs)",            IO_ACCESS_READ | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_VIDEO},
    {0xC02F, "HORIZCNT",  NULL,          "Horizontal counter (IIgs)",          IO_ACCESS_READ | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_VIDEO},

    /* Speaker ($C030) */
    {0xC030, "SPKR",      "SPEAKER",     "Speaker toggle",                     IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_SPEAKER},

    /* Disk and timing ($C031-$C03B) */
    {0xC031, "DISKREG",   NULL,          "Disk motor timing (IIgs)",           IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_IWM},
    {0xC032, "SCANINT",   NULL,          "Scan line interrupt (IIgs)",         IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_INTERRUPT},
    {0xC033, "CLOCKDATA", NULL,          "Clock data register (IIgs)",         IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_CLOCK},
    {0xC034, "CLOCKCTL",  "BORDCOLOR",   "Clock control / border color",       IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_CLOCK},
    {0xC035, "SHADOW",    NULL,          "Shadow register (IIgs)",             IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_SHADOW},
    {0xC036, "CYAREG",    "SPEED",       "Speed register (IIgs)",              IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_MEGA2},
    {0xC038, "SCCBREG",   NULL,          "SCC channel B register",             IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_SERIAL},
    {0xC039, "SCCBDATA",  NULL,          "SCC channel B data",                 IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_SERIAL},
    {0xC03A, "SCCAREG",   NULL,          "SCC channel A register",             IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_SERIAL},
    {0xC03B, "SCCADATA",  NULL,          "SCC channel A data",                 IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_SERIAL},

    /* Ensoniq DOC ($C03C-$C03F) */
    {0xC03C, "SOUNDCTL",  "DOCCTL",      "Sound control register",             IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_DOC},
    {0xC03D, "SOUNDDATA", "DOCDATA",     "Sound data register",                IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_DOC},
    {0xC03E, "SOUNDADRL", "DOCADDRL",    "Sound address low",                  IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_DOC},
    {0xC03F, "SOUNDADRH", "DOCADDRH",    "Sound address high",                 IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_DOC},

    /* Utility strobes ($C040-$C04F) */
    /* Ledger DSM-15: "STROBE" was ALSO the alt-name of $C010, and the by-name
     * lookup scans primaries and alt-names in table order, so it answered $C010
     * for this one. The canonical Apple II name for $C040 is UTRSTROBE. */
    {0xC040, "UTRSTROBE", NULL,          "Utility strobe",                     IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_UNKNOWN},
    /* Ledger DSM-07: $C041 is documented in docs/hardware/iigs/IO_REGISTER_REFERENCE.md:172
     * and was absent, so it fell to the "$C041" fabricated-name path. */
    {0xC041, "INTEN",     NULL,          "Mega II interrupt enable",           IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_INTERRUPT},
    /* Ledger DSM-15: was "RDXYMSK", invented. */
    {0xC044, "MMDELTAX",  NULL,          "Mega II mouse delta X",              IO_ACCESS_READ | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_INTERRUPT},
    {0xC045, "MMDELTAY",  NULL,          "Mega II mouse delta Y",              IO_ACCESS_READ | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_INTERRUPT},
    {0xC046, "RDVBLMSK",  "INTFLAG",     "VBL mask / int flag (IIgs)",         IO_ACCESS_READ | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_INTERRUPT},
    /* Ledger DSM-15: was "RDSLOTMSK"/"CLRROM", both invented; CLRROM is $C04F. */
    {0xC047, "CLRVBLINT", NULL,          "Clear VBL interrupt",                IO_ACCESS_RW | IO_ACCESS_STROBE | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_INTERRUPT},
    {0xC048, "CLRXYINT",  NULL,          "Clear mouse-movement interrupt",     IO_ACCESS_RW | IO_ACCESS_STROBE | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_INTERRUPT},
    {0xC04F, "CLRROM",    NULL,          "Disable slot-ROM shadowing",         IO_ACCESS_WRITE | IO_ACCESS_STROBE | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_ROM},

    /* Video switches ($C050-$C05F) */
    {0xC050, "TXTCLR",    "GRAPHICS",    "Enable graphics mode",               IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_VIDEO},
    {0xC051, "TXTSET",    "TEXT",        "Enable text mode",                   IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_VIDEO},
    {0xC052, "MIXCLR",    "FULLSCR",     "Full screen graphics",               IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_VIDEO},
    {0xC053, "MIXSET",    "MIXED",       "Mixed graphics/text",                IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_VIDEO},
    {0xC054, "LOWSCR",    "PAGE1",       "Display page 1",                     IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_VIDEO},
    {0xC055, "HISCR",     "PAGE2",       "Display page 2",                     IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_VIDEO},
    {0xC056, "LORES",     NULL,          "Lo-res graphics mode",               IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_VIDEO},
    {0xC057, "HIRES",     NULL,          "Hi-res graphics mode",               IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_VIDEO},
    /* Ledger DSM-15: the SETANn/CLRANn primaries were inverted against their own
     * descriptions and alt-names. $C058 CLEARS annunciator 0; $C059 SETS it. */
    {0xC058, "CLRAN0",    "AN0OFF",      "Annunciator 0 off",                  IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_VIDEO},
    {0xC059, "SETAN0",    "AN0ON",       "Annunciator 0 on",                   IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_VIDEO},
    {0xC05A, "CLRAN1",    "AN1OFF",      "Annunciator 1 off",                  IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_VIDEO},
    {0xC05B, "SETAN1",    "AN1ON",       "Annunciator 1 on",                   IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_VIDEO},
    {0xC05C, "CLRAN2",    "AN2OFF",      "Annunciator 2 off",                  IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_VIDEO},
    {0xC05D, "SETAN2",    "AN2ON",       "Annunciator 2 on",                   IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_VIDEO},
    /* Ledger DSM-15: swapped. IO_REGISTER_REFERENCE.md:212 -- $C05E (AN3 clear)
     * ENABLES double hi-res, $C05F (AN3 set) disables it. Inverted relative to
     * $C050-$C057, which is exactly why it was got wrong. */
    {0xC05E, "DHIRESSET", "DHIRES",      "Double hi-res on",                   IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_VIDEO},
    {0xC05F, "DHIRESCLR", NULL,          "Double hi-res off",                  IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_VIDEO},

    /* Joystick/Paddle ($C060-$C06F) */
    {0xC060, "TAPEIN",    "CASSETTE",    "Cassette input",                     IO_ACCESS_READ, IIGS_SUBSYS_UNKNOWN},
    {0xC061, "BUTN0",     "PB0",         "Button 0 / Open Apple",              IO_ACCESS_READ | IO_ACCESS_STATUS, IIGS_SUBSYS_JOYSTICK},
    {0xC062, "BUTN1",     "PB1",         "Button 1 / Closed Apple",            IO_ACCESS_READ | IO_ACCESS_STATUS, IIGS_SUBSYS_JOYSTICK},
    {0xC063, "BUTN2",     "PB2",         "Button 2 / Shift key",               IO_ACCESS_READ | IO_ACCESS_STATUS, IIGS_SUBSYS_JOYSTICK},
    {0xC064, "PADDL0",    "PDL0",        "Paddle 0 value",                     IO_ACCESS_READ, IIGS_SUBSYS_JOYSTICK},
    {0xC065, "PADDL1",    "PDL1",        "Paddle 1 value",                     IO_ACCESS_READ, IIGS_SUBSYS_JOYSTICK},
    {0xC066, "PADDL2",    "PDL2",        "Paddle 2 value",                     IO_ACCESS_READ, IIGS_SUBSYS_JOYSTICK},
    {0xC067, "PADDL3",    "PDL3",        "Paddle 3 value",                     IO_ACCESS_READ, IIGS_SUBSYS_JOYSTICK},
    {0xC068, "STATEREG",  NULL,          "State register (IIgs)",              IO_ACCESS_RW | IO_ACCESS_IIGS_ONLY, IIGS_SUBSYS_MEGA2},

    /* Paddle trigger ($C070) */
    {0xC070, "PTRIG",     "PDLTRIG",     "Paddle trigger",                     IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_JOYSTICK},

    /* Language card ($C080-$C08F) */
    {0xC080, "LCBANK2",   NULL,          "LC Bank 2, read RAM, no write",      IO_ACCESS_RW, IIGS_SUBSYS_LANGUAGE_CARD},
    {0xC081, "LCBANK2RD", NULL,          "LC Bank 2, read ROM, write RAM",     IO_ACCESS_RW, IIGS_SUBSYS_LANGUAGE_CARD},
    {0xC082, "LCBANK2RO", NULL,          "LC Bank 2, read ROM, no write",      IO_ACCESS_RW, IIGS_SUBSYS_LANGUAGE_CARD},
    {0xC083, "LCBANK2RW", NULL,          "LC Bank 2, read/write RAM",          IO_ACCESS_RW, IIGS_SUBSYS_LANGUAGE_CARD},
    {0xC088, "LCBANK1",   NULL,          "LC Bank 1, read RAM, no write",      IO_ACCESS_RW, IIGS_SUBSYS_LANGUAGE_CARD},
    {0xC089, "LCBANK1RD", NULL,          "LC Bank 1, read ROM, write RAM",     IO_ACCESS_RW, IIGS_SUBSYS_LANGUAGE_CARD},
    {0xC08A, "LCBANK1RO", NULL,          "LC Bank 1, read ROM, no write",      IO_ACCESS_RW, IIGS_SUBSYS_LANGUAGE_CARD},
    {0xC08B, "LCBANK1RW", NULL,          "LC Bank 1, read/write RAM",          IO_ACCESS_RW, IIGS_SUBSYS_LANGUAGE_CARD},
    /* Ledger DSM-15.  The language card decodes $C080-$C08F; only 8 of the 16
     * were listed, and the slot-I/O fallback below starts at $C080, so the other
     * 8 -- the $C084-$C087 / $C08C-$C08F mirrors, which real code does use -- were
     * swallowed and reported as SLOT I/O. The fallback now starts at $C090. */
    {0xC084, "LCBANK2M",  "LCBANK2",     "LC Bank 2, read RAM (mirror)",       IO_ACCESS_RW, IIGS_SUBSYS_LANGUAGE_CARD},
    {0xC085, "LCBANK2RDM","LCBANK2RD",   "LC Bank 2, read ROM, write RAM (mirror)", IO_ACCESS_RW, IIGS_SUBSYS_LANGUAGE_CARD},
    {0xC086, "LCBANK2ROM","LCBANK2RO",   "LC Bank 2, read ROM (mirror)",       IO_ACCESS_RW, IIGS_SUBSYS_LANGUAGE_CARD},
    {0xC087, "LCBANK2RWM","LCBANK2RW",   "LC Bank 2, read/write RAM (mirror)", IO_ACCESS_RW, IIGS_SUBSYS_LANGUAGE_CARD},
    {0xC08C, "LCBANK1M",  "LCBANK1",     "LC Bank 1, read RAM (mirror)",       IO_ACCESS_RW, IIGS_SUBSYS_LANGUAGE_CARD},
    {0xC08D, "LCBANK1RDM","LCBANK1RD",   "LC Bank 1, read ROM, write RAM (mirror)", IO_ACCESS_RW, IIGS_SUBSYS_LANGUAGE_CARD},
    {0xC08E, "LCBANK1ROM","LCBANK1RO",   "LC Bank 1, read ROM (mirror)",       IO_ACCESS_RW, IIGS_SUBSYS_LANGUAGE_CARD},
    {0xC08F, "LCBANK1RWM","LCBANK1RW",   "LC Bank 1, read/write RAM (mirror)", IO_ACCESS_RW, IIGS_SUBSYS_LANGUAGE_CARD},

    /* IWM Disk Controller ($C0E0-$C0EF) */
    {0xC0E0, "PH0OFF",    NULL,          "Stepper phase 0 off",                IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_IWM},
    {0xC0E1, "PH0ON",     NULL,          "Stepper phase 0 on",                 IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_IWM},
    {0xC0E2, "PH1OFF",    NULL,          "Stepper phase 1 off",                IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_IWM},
    {0xC0E3, "PH1ON",     NULL,          "Stepper phase 1 on",                 IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_IWM},
    {0xC0E4, "PH2OFF",    NULL,          "Stepper phase 2 off",                IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_IWM},
    {0xC0E5, "PH2ON",     NULL,          "Stepper phase 2 on",                 IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_IWM},
    {0xC0E6, "PH3OFF",    NULL,          "Stepper phase 3 off",                IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_IWM},
    {0xC0E7, "PH3ON",     NULL,          "Stepper phase 3 on",                 IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_IWM},
    {0xC0E8, "MTROFF",    "MOTOROFF",    "Disk motor off",                     IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_IWM},
    {0xC0E9, "MTRON",     "MOTORON",     "Disk motor on",                      IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_IWM},
    {0xC0EA, "DRIVE1",    "DRV1",        "Select drive 1",                     IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_IWM},
    {0xC0EB, "DRIVE2",    "DRV2",        "Select drive 2",                     IO_ACCESS_RW | IO_ACCESS_STROBE, IIGS_SUBSYS_IWM},
    {0xC0EC, "Q6L",       NULL,          "Q6 low - data register",             IO_ACCESS_RW, IIGS_SUBSYS_IWM},
    {0xC0ED, "Q6H",       NULL,          "Q6 high - status/handshake",         IO_ACCESS_RW, IIGS_SUBSYS_IWM},
    {0xC0EE, "Q7L",       NULL,          "Q7 low - read mode",                 IO_ACCESS_RW, IIGS_SUBSYS_IWM},
    {0xC0EF, "Q7H",       NULL,          "Q7 high - write mode",               IO_ACCESS_RW, IIGS_SUBSYS_IWM},
};

#define IO_DATABASE_SIZE (sizeof(io_database) / sizeof(io_database[0]))

/*===========================================================================
 * Pattern Type Names
 *===========================================================================*/

static const char *pattern_names[] = {
    "none",
    "keyboard_read",
    "keyboard_strobe",
    "speaker_toggle",
    "video_mode_set",
    "video_mode_read",
    "page_switch",
    "memory_bank",
    "language_card",
    "disk_access",
    "disk_motor",
    "disk_phase",
    "joystick_read",
    "joystick_trigger",
    "doc_access",
    "adb_access",
    "shadow_control",
    "speed_control",
    "vbl_wait",
    "irq_control",
    "shr_control",
    "slot_io",
    "smartport"
};

/*===========================================================================
 * Initialization State
 *===========================================================================*/

static bool io_patterns_initialized = false;

/*===========================================================================
 * Implementation
 *===========================================================================*/

void io_patterns_init(void) {
    io_patterns_initialized = true;
}

void io_patterns_shutdown(void) {
    io_patterns_initialized = false;
}

const io_reg_entry_t *io_patterns_lookup(uint16_t addr) {
    /* Linear search - could optimize with hash table for larger databases */
    for (size_t i = 0; i < IO_DATABASE_SIZE; i++) {
        if (io_database[i].addr == addr) {
            return &io_database[i];
        }
    }
    return NULL;
}

const io_reg_entry_t *io_patterns_lookup_by_name(const char *name) {
    if (!name) return NULL;

    for (size_t i = 0; i < IO_DATABASE_SIZE; i++) {
        /* Check primary name (case-insensitive) */
        if (io_database[i].name) {
            if (strcasecmp(io_database[i].name, name) == 0) {
                return &io_database[i];
            }
        }
        /* Check alternate name */
        if (io_database[i].alt_name) {
            if (strcasecmp(io_database[i].alt_name, name) == 0) {
                return &io_database[i];
            }
        }
    }
    return NULL;
}

const char *io_patterns_get_name(uint16_t addr) {
    const io_reg_entry_t *entry = io_patterns_lookup(addr);
    return entry ? entry->name : NULL;
}

const char *io_patterns_get_description(uint16_t addr) {
    const io_reg_entry_t *entry = io_patterns_lookup(addr);
    return entry ? entry->description : NULL;
}

iigs_subsystem_t io_patterns_get_subsystem(uint16_t addr) {
    const io_reg_entry_t *entry = io_patterns_lookup(addr);
    if (entry) {
        return entry->subsystem;
    }
    /* Fall back to fast classification */
    return iigs_classify_io_addr_fast(addr);
}

const io_reg_extended_t *io_patterns_get_extended(uint16_t addr) {
    /* Extended bit field info - not yet implemented */
    (void)addr;
    return NULL;
}

bool io_patterns_detect(const uint16_t *addrs, size_t count,
                        io_pattern_result_t *result) {
    if (!addrs || count == 0 || !result) {
        return false;
    }

    /* For now, just detect the first address */
    return io_patterns_detect_single(addrs[0], false, result);
}

bool io_patterns_detect_single(uint16_t addr, bool is_write,
                               io_pattern_result_t *result) {
    if (!result) return false;

    /* Initialize result */
    result->type = IO_PATTERN_NONE;
    result->primary_addr = addr;
    result->secondary_addr = 0;
    result->description = NULL;
    result->subsystem = IIGS_SUBSYS_UNKNOWN;

    const io_reg_entry_t *entry = io_patterns_lookup(addr);
    if (!entry) {
        /* Check slot I/O */
        /* Ledger DSM-15: was $C080, which overlapped the language card. */
        if (addr >= 0xC090 && addr <= 0xC0FF) {
            result->type = IO_PATTERN_SLOT_IO;
            result->subsystem = IIGS_SUBSYS_SLOT;
            result->description = "Slot I/O access";
            return true;
        }
        return false;
    }

    result->subsystem = entry->subsystem;
    result->description = entry->description;

    /* Classify by subsystem and address */
    switch (entry->subsystem) {
        case IIGS_SUBSYS_KEYBOARD:
            if (addr == 0xC000) {
                result->type = IO_PATTERN_KEYBOARD_READ;
            } else if (addr == 0xC010) {
                result->type = IO_PATTERN_KEYBOARD_STROBE;
            }
            break;

        case IIGS_SUBSYS_SPEAKER:
            result->type = IO_PATTERN_SPEAKER_TOGGLE;
            break;

        case IIGS_SUBSYS_VIDEO:
            if (addr >= 0xC050 && addr <= 0xC05F) {
                if (addr == 0xC054 || addr == 0xC055) {
                    result->type = IO_PATTERN_PAGE_SWITCH;
                } else {
                    /* Ledger DSM-15.  $C050-$C05F are STROBES -- this same file
                     * marks every one of them IO_ACCESS_STROBE -- so an access
                     * takes effect however it is spelled, and the read/write
                     * distinction the CPU makes is not a distinction the switch
                     * makes.  `LDA $C050` is the DOMINANT idiom for entering
                     * graphics mode and it was classified as a mode READ, so the
                     * one form real code actually uses was the one form reported
                     * backwards.  The mirrored soft switches at $C000-$C00F are
                     * genuinely write-only and keep the is_write test below. */
                    result->type = IO_PATTERN_VIDEO_MODE_SET;
                }
            } else if (addr == 0xC019) {
                result->type = IO_PATTERN_VBL_WAIT;
            } else {
                result->type = is_write ? IO_PATTERN_VIDEO_MODE_SET
                                       : IO_PATTERN_VIDEO_MODE_READ;
            }
            break;

        case IIGS_SUBSYS_MEMORY:
            result->type = IO_PATTERN_MEMORY_BANK;
            break;

        case IIGS_SUBSYS_LANGUAGE_CARD:
            result->type = IO_PATTERN_LANGUAGE_CARD;
            break;

        case IIGS_SUBSYS_IWM:
            if (addr == 0xC0E8 || addr == 0xC0E9) {
                result->type = IO_PATTERN_DISK_MOTOR;
            } else if (addr >= 0xC0E0 && addr <= 0xC0E7) {
                result->type = IO_PATTERN_DISK_PHASE;
            } else {
                result->type = IO_PATTERN_DISK_ACCESS;
            }
            break;

        case IIGS_SUBSYS_JOYSTICK:
            if (addr == 0xC070) {
                result->type = IO_PATTERN_JOYSTICK_TRIGGER;
            } else {
                result->type = IO_PATTERN_JOYSTICK_READ;
            }
            break;

        case IIGS_SUBSYS_DOC:
            result->type = IO_PATTERN_DOC_ACCESS;
            break;

        case IIGS_SUBSYS_ADB:
            result->type = IO_PATTERN_ADB_ACCESS;
            break;

        case IIGS_SUBSYS_SHADOW:
            result->type = IO_PATTERN_SHADOW_CONTROL;
            break;

        case IIGS_SUBSYS_MEGA2:
            if (addr == 0xC036) {
                result->type = IO_PATTERN_SPEED_CONTROL;
            }
            break;

        case IIGS_SUBSYS_SHR:
            result->type = IO_PATTERN_SHR_CONTROL;
            break;

        case IIGS_SUBSYS_INTERRUPT:
            result->type = IO_PATTERN_IRQ_CONTROL;
            break;

        default:
            break;
    }

    return result->type != IO_PATTERN_NONE;
}

const char *io_pattern_type_name(io_pattern_type_t type) {
    if (type >= 0 && type < (int)(sizeof(pattern_names) / sizeof(pattern_names[0]))) {
        return pattern_names[type];
    }
    return "unknown";
}

size_t io_patterns_count(void) {
    return IO_DATABASE_SIZE;
}

const io_reg_entry_t *io_patterns_get_by_index(size_t index) {
    if (index < IO_DATABASE_SIZE) {
        return &io_database[index];
    }
    return NULL;
}

void io_patterns_foreach_subsystem(iigs_subsystem_t subsys,
                                   io_entry_callback_t callback,
                                   void *context) {
    if (!callback) return;

    for (size_t i = 0; i < IO_DATABASE_SIZE; i++) {
        if (io_database[i].subsystem == subsys) {
            callback(&io_database[i], context);
        }
    }
}

int io_patterns_format_operand(uint16_t addr, char *buf, size_t buf_size,
                               bool include_comment) {
    if (!buf || buf_size == 0) return 0;

    const io_reg_entry_t *entry = io_patterns_lookup(addr);

    if (!entry) {
        return snprintf(buf, buf_size, "$%04X", addr);
    }

    if (include_comment && entry->description) {
        return snprintf(buf, buf_size, "%s    ; %s",
                       entry->name, entry->description);
    }

    return snprintf(buf, buf_size, "%s", entry->name);
}

int io_patterns_format_value(uint16_t addr, uint8_t value,
                             char *buf, size_t buf_size) {
    if (!buf || buf_size == 0) return 0;

    /* Basic formatting - extended bit field formatting not yet implemented */
    (void)addr;
    return snprintf(buf, buf_size, "$%02X", value);
}

/*===========================================================================
 * Subsystem Name Lookup (from iigs_hardware.h)
 *===========================================================================*/

const char *iigs_subsystem_name(iigs_subsystem_t subsys) {
    static const char *names[] = {
        "Unknown",
        "Keyboard",
        "Speaker",
        "Ensoniq DOC",
        "VGC",
        "Super Hi-Res",
        "Memory",
        "IWM Disk",
        "SmartPort",
        "ADB",
        "Joystick",
        "Serial",
        "Clock",
        "Interrupt",
        "Shadow",
        "Mega II",
        "Slot",
        "ROM",
        "Video",
        "Language Card"
    };

    if (subsys >= 0 && subsys < IIGS_SUBSYS_COUNT) {
        return names[subsys];
    }
    return "Unknown";
}

iigs_subsystem_t iigs_classify_io_addr(uint16_t addr) {
    /* Try database lookup first */
    const io_reg_entry_t *entry = io_patterns_lookup(addr);
    if (entry) {
        return entry->subsystem;
    }

    /* Fall back to fast inline classification */
    return iigs_classify_io_addr_fast(addr);
}
