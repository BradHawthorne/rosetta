/**
 * @file patterns.c
 * @brief Pattern recognition for disassembly
 *
 * Implements:
 * - Code pattern detection (loops, switches, calls)
 * - IIgs-specific pattern recognition (Toolbox, GS/OS, hardware)
 * - Data structure detection (arrays, strings, pointers)
 *
 * Part of Sprint 1.2 modularization.
 */

#include "disasm_internal.h"
#include "luma_patterns.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/*===========================================================================
 * LUMA Pattern Integration
 *===========================================================================*/

/**
 * Map LUMA pattern category to existing pattern_type_t
 */
static pattern_type_t luma_category_to_pattern_type(luma_pattern_category_t cat) {
    switch (cat) {
        case LPAT_CAT_PROLOGUE:   return PATTERN_PROLOGUE;
        case LPAT_CAT_EPILOGUE:   return PATTERN_EPILOGUE;
        case LPAT_CAT_STACK:      return PATTERN_STACK_FRAME;
        case LPAT_CAT_LOOP:       return PATTERN_LOOP_COUNTER;
        case LPAT_CAT_BRANCH:     return PATTERN_NULL_CHECK;
        case LPAT_CAT_DATA:       return PATTERN_ARRAY_ACCESS;
        case LPAT_CAT_STRING:     return PATTERN_STRING_PRINT;
        case LPAT_CAT_MEMORY:     return PATTERN_MEMORY_MOVE;
        case LPAT_CAT_TOOLBOX:    return PATTERN_TOOLBOX_CALL;
        case LPAT_CAT_GSOS:       return PATTERN_GSOS_CALL;
        case LPAT_CAT_HARDWARE:   return PATTERN_SOFTSWITCH;
        case LPAT_CAT_INTERRUPT:  return PATTERN_INTERRUPT;
        case LPAT_CAT_BANK:       return PATTERN_BANK_SWITCH;
        case LPAT_CAT_DISPATCH:   return PATTERN_DISPATCH_TABLE;
        case LPAT_CAT_OPTIMIZE:   return PATTERN_NONE;  /* No direct mapping */
        default:                  return PATTERN_NONE;
    }
}

/*===========================================================================
 * Pattern Management
 *===========================================================================*/

/**
 * Add a detected pattern to the context
 */
void add_pattern(disasm_context_t *ctx, pattern_type_t type,
                 uint32_t start, uint32_t end, const char *desc) {
    if (!ctx->patterns) {
        ctx->pattern_capacity = 64;
        ctx->patterns = (pattern_match_t*)alloc_zero(
            ctx->pattern_capacity * sizeof(pattern_match_t));
    }

    if (ctx->pattern_count >= ctx->pattern_capacity) {
        size_t new_cap = ctx->pattern_capacity * 2;
        pattern_match_t *new_arr = (pattern_match_t*)realloc_safe(ctx->patterns,
                                       new_cap * sizeof(pattern_match_t));
        if (!new_arr) return;
        ctx->patterns = new_arr;
        ctx->pattern_capacity = new_cap;
    }

    pattern_match_t *p = &ctx->patterns[ctx->pattern_count++];
    p->type = type;
    p->start_addr = start;
    p->end_addr = end;
    safe_strcpy(p->description, desc, sizeof(p->description));
}

/*===========================================================================
 * Hardware Address Names (IIgs Memory-Mapped I/O)
 *===========================================================================*/

/**
 * Get symbolic name for hardware address (returns NULL if not recognized)
 */
const char* get_hardware_name(uint32_t addr) {
    /* IIgs I/O range $C000-$C0FF */
    if ((addr & 0xFFFF00) == 0x00C000 || (addr & 0xFFFF00) == 0xE0C000) {
        uint8_t reg = addr & 0xFF;
        switch (reg) {
            /* Keyboard */
            case 0x00: return "KBD";
            case 0x10: return "KBDSTRB";
            /* Video */
            case 0x21: return "MONOCOLOR";
            case 0x22: return "TBCOLOR";
            case 0x29: return "NEWVIDEO";
            case 0x34: return "BORDERCOLOR";
            case 0x35: return "SHADOW";
            /* ADB */
            case 0x26: return "ADBDATA";
            case 0x27: return "ADBSTAT";
            /* Speaker */
            case 0x30: return "SPKR";
            /* Ensoniq DOC */
            case 0x3C: return "SOUNDCTL";
            case 0x3D: return "SOUNDDATA";
            case 0x3E: return "SOUNDADRL";
            case 0x3F: return "SOUNDADRH";
            /* Graphics */
            case 0x50: return "TXTCLR";
            case 0x51: return "TXTSET";
            case 0x52: return "MIXCLR";
            case 0x53: return "MIXSET";
            case 0x54: return "LOWSCR";
            case 0x55: return "HISCR";
            case 0x56: return "LORES";
            case 0x57: return "HIRES";
            /* State */
            case 0x68: return "STATEREG";
            /* Disk */
            case 0x60: return "CYAREG";
            case 0x61: return "DISK2PH0OFF";
            case 0x62: return "DISK2PH0ON";
            case 0x63: return "DISK2PH1OFF";
            case 0x64: return "DISK2PH1ON";
            case 0x65: return "DISK2PH2OFF";
            case 0x66: return "DISK2PH2ON";
            case 0x67: return "DISK2PH3OFF";
            case 0x6C: return "MOTOROFF";
            case 0x6D: return "MOTORON";
            case 0x6E: return "DRIVSEL1";
            case 0x6F: return "DRIVSEL2";
            /* Slot control */
            case 0x73: return "BANKSEL";
            case 0x7E: return "IOUDISOFF";
            case 0x7F: return "IOUDISON";
            /* Interrupt */
            case 0x23: return "VGCINT";
            case 0x32: return "CLOCKCTL";
            case 0x33: return "CLOCKDATA";
            case 0x41: return "INTEN";
            case 0x46: return "INTFLAG";
            case 0x47: return "INTFLGCLR";
        }
    }

    /* ProDOS MLI */
    if (addr == 0xBF00) return "_MLI";

    /* Toolbox dispatch */
    if (addr == 0xE10000) return "_TOOLBOX";
    if (addr == 0xE100A8) return "_GSOS";
    if (addr == 0xE100B0) return "_GSOSSTACK";

    /* ROM vectors */
    if (addr == 0xFFFC) return "RESET_VEC";
    if (addr == 0xFFFE) return "IRQ_VEC";
    if (addr == 0xFFFA) return "NMI_VEC";

    return NULL;
}

/*===========================================================================
 * Toolbox Names
 *===========================================================================*/

/**
 * Toolbox set names (tool set number -> name)
 */
const char* get_toolset_name(uint8_t toolset) {
    static const char* toolset_names[] = {
        [0x01] = "Tool Locator",
        [0x02] = "Memory Manager",
        [0x03] = "Misc Tool",
        [0x04] = "QuickDraw II",
        [0x05] = "Desk Manager",
        [0x06] = "Event Manager",
        [0x07] = "Scheduler",
        [0x08] = "Sound Manager",
        [0x09] = "ADB Manager",
        [0x0A] = "SANE",
        [0x0B] = "Integer Math",
        [0x0C] = "Text Tool",
        [0x0D] = "Reserved",
        [0x0E] = "Window Manager",
        [0x0F] = "Menu Manager",
        [0x10] = "Control Manager",
        [0x11] = "Loader",
        [0x12] = "QuickDraw Aux",
        [0x13] = "Print Manager",
        [0x14] = "LineEdit",
        [0x15] = "Dialog Manager",
        [0x16] = "Scrap Manager",
        [0x17] = "Std File",
        [0x18] = "Disk Manager",
        [0x19] = "Note Synth",
        [0x1A] = "Note Seq",
        [0x1B] = "Font Manager",
        [0x1C] = "List Manager",
        [0x1D] = "ACE",
        [0x1E] = "Resource Manager",
        [0x22] = "MIDI Tool",
        [0x23] = "Video Overlay",
        [0x24] = "MIDI Synth",
        [0x25] = "TextEdit",
        [0x34] = "HyperCard XCMD",
        [0x36] = "Media Control",
    };

    if (toolset < sizeof(toolset_names)/sizeof(toolset_names[0]) &&
        toolset_names[toolset]) {
        return toolset_names[toolset];
    }
    return NULL;
}

/**
 * Common tool function names (toolset:function -> name)
 */
const char* get_tool_function_name(uint16_t tool_num) {
    uint8_t toolset = (tool_num >> 8) & 0xFF;
    uint8_t func = tool_num & 0xFF;

    /* Memory Manager ($02xx) */
    if (toolset == 0x02) {
        switch (func) {
            case 0x02: return "NewHandle";
            case 0x03: return "DisposeHandle";
            case 0x04: return "DisposeAll";
            case 0x09: return "GetHandleSize";
            case 0x0A: return "SetHandleSize";
            case 0x0E: return "HLock";
            case 0x0F: return "HLockAll";
            case 0x10: return "HUnlock";
            case 0x11: return "HUnlockAll";
            case 0x18: return "PtrToHand";
            case 0x19: return "HandToPtr";
        }
    }
    /* Misc Tool ($03xx) */
    else if (toolset == 0x03) {
        switch (func) {
            case 0x03: return "WriteBRam";
            case 0x04: return "ReadBRam";
            case 0x0A: return "WriteBParam";
            case 0x0B: return "ReadBParam";
            case 0x10: return "SysBeep";
            case 0x25: return "GetTick";
            case 0x27: return "PackBytes";
            case 0x28: return "UnpackBytes";
        }
    }
    /* QuickDraw II ($04xx) */
    else if (toolset == 0x04) {
        switch (func) {
            case 0x02: return "QDStartUp";
            case 0x03: return "QDShutDown";
            case 0x04: return "QDVersion";
            case 0x0E: return "SetPort";
            case 0x0F: return "GetPort";
            case 0x17: return "OpenPort";
            case 0x18: return "InitPort";
            case 0x19: return "ClosePort";
            case 0x24: return "SetPenSize";
            case 0x2C: return "MoveTo";
            case 0x2D: return "Move";
            case 0x2E: return "LineTo";
            case 0x2F: return "Line";
            case 0x34: return "FrameRect";
            case 0x35: return "PaintRect";
            case 0x36: return "EraseRect";
            case 0x3C: return "FrameOval";
            case 0x4C: return "DrawChar";
            case 0x4D: return "DrawString";
            case 0x4E: return "DrawCString";
        }
    }
    /* Event Manager ($06xx) */
    else if (toolset == 0x06) {
        switch (func) {
            case 0x0A: return "GetNextEvent";
            case 0x0B: return "EventAvail";
            case 0x0C: return "GetMouse";
            case 0x0D: return "Button";
            case 0x0E: return "StillDown";
            case 0x0F: return "WaitMouseUp";
            case 0x11: return "GetCaretTime";
            case 0x12: return "SetEventMask";
            case 0x17: return "PostEvent";
            case 0x18: return "FlushEvents";
        }
    }
    /* Window Manager ($0Exx) */
    else if (toolset == 0x0E) {
        switch (func) {
            case 0x09: return "NewWindow";
            case 0x0A: return "CheckUpdate";
            case 0x0B: return "CloseWindow";
            case 0x0E: return "GetWRefCon";
            case 0x0F: return "SetWRefCon";
            case 0x12: return "BeginUpdate";
            case 0x13: return "EndUpdate";
            case 0x16: return "FindWindow";
            case 0x17: return "FrontWindow";
            case 0x1A: return "SelectWindow";
            case 0x1B: return "ShowWindow";
            case 0x1C: return "HideWindow";
            case 0x1D: return "MoveWindow";
            case 0x1E: return "SizeWindow";
            case 0x47: return "TaskMaster";
        }
    }
    /* Menu Manager ($0Fxx) */
    else if (toolset == 0x0F) {
        switch (func) {
            case 0x0A: return "MenuSelect";
            case 0x0E: return "NewMenu";
            case 0x0F: return "DisposeMenu";
            case 0x10: return "InsertMenu";
            case 0x11: return "DeleteMenu";
            case 0x16: return "SetMItem";
            case 0x17: return "GetMItem";
            case 0x1A: return "HiliteMenu";
            case 0x22: return "DrawMenuBar";
            case 0x37: return "MenuKey";
        }
    }
    /* Dialog Manager ($15xx) */
    else if (toolset == 0x15) {
        switch (func) {
            case 0x09: return "NewModalDialog";
            case 0x0B: return "NewModelessDialog";
            case 0x0C: return "CloseDialog";
            case 0x0F: return "ModalDialog";
            case 0x10: return "IsDialogEvent";
            case 0x11: return "DialogSelect";
            case 0x15: return "Alert";
            case 0x16: return "StopAlert";
            case 0x17: return "NoteAlert";
            case 0x18: return "CautionAlert";
        }
    }
    return NULL;
}

/*===========================================================================
 * GS/OS Call Names
 *===========================================================================*/

/**
 * GS/OS call names by call number
 */
const char* get_gsos_call_name(uint16_t call_num) {
    switch (call_num) {
        /* Class 0 calls (ProDOS 16) */
        case 0x0001: return "Create";
        case 0x0002: return "Destroy";
        case 0x0004: return "ChangePath";
        case 0x0005: return "SetFileInfo";
        case 0x0006: return "GetFileInfo";
        case 0x0008: return "Volume";
        case 0x0010: return "Open";
        case 0x0012: return "NewLine";
        case 0x0013: return "Read";
        case 0x0014: return "Close";
        case 0x0015: return "Flush";
        case 0x0016: return "SetMark";
        case 0x0017: return "GetMark";
        case 0x0018: return "SetEOF";
        case 0x0019: return "GetEOF";
        case 0x001A: return "SetLevel";
        case 0x001B: return "GetLevel";
        case 0x001C: return "GetDirEntry";
        case 0x0020: return "GetDevNumber";
        case 0x0021: return "GetLastDev";
        case 0x0022: return "ReadBlock";
        case 0x0023: return "WriteBlock";
        case 0x0024: return "Format";
        case 0x0025: return "EraseDisk";
        case 0x0027: return "GetName";
        case 0x0028: return "GetBootVol";
        case 0x0029: return "Quit";
        case 0x002C: return "DInfo";

        /* Class 1 calls (GS/OS) */
        case 0x2001: return "CreateGS";
        case 0x2002: return "DestroyGS";
        case 0x2003: return "OSSHUTDOWN";
        case 0x2004: return "ChangePathGS";
        case 0x2005: return "SetFileInfoGS";
        case 0x2006: return "GetFileInfoGS";
        case 0x2007: return "JudgeName";
        case 0x2008: return "VolumeGS";
        case 0x2009: return "SetPrefixGS";
        case 0x200A: return "GetPrefixGS";
        case 0x200B: return "ClearBackupBit";
        case 0x200C: return "SetSysPrefs";
        case 0x200D: return "NullGS";
        case 0x200E: return "ExpandPath";
        case 0x200F: return "GetSysPrefs";
        case 0x2010: return "OpenGS";
        case 0x2011: return "NewLineGS";
        case 0x2012: return "ReadGS";
        case 0x2013: return "WriteGS";
        case 0x2014: return "CloseGS";
        case 0x2015: return "FlushGS";
        case 0x2016: return "SetMarkGS";
        case 0x2017: return "GetMarkGS";
        case 0x2018: return "SetEOFGS";
        case 0x2019: return "GetEOFGS";
        case 0x201A: return "SetLevelGS";
        case 0x201B: return "GetLevelGS";
        case 0x201C: return "GetDirEntryGS";
        case 0x201D: return "BeginSession";
        case 0x201E: return "EndSession";
        case 0x201F: return "SessionStatus";
        case 0x2020: return "GetDevNumberGS";
        case 0x2024: return "FormatGS";
        case 0x2025: return "EraseDiskGS";
        case 0x2026: return "ResetCache";
        case 0x2027: return "GetNameGS";
        case 0x2028: return "GetBootVolGS";
        case 0x2029: return "QuitGS";
        case 0x202A: return "GetVersion";
        case 0x202B: return "GetFSTInfo";
        case 0x202C: return "DInfoGS";
        case 0x202D: return "DStatus";
        case 0x202E: return "DControl";
        case 0x202F: return "DRead";
        case 0x2030: return "DWrite";
        case 0x2031: return "BindInt";
        case 0x2032: return "UnbindInt";
        case 0x2033: return "FSTSpecific";
        case 0x2034: return "AddNotifyProc";
        case 0x2035: return "DelNotifyProc";
        case 0x2036: return "DRename";
        case 0x2037: return "GetStdRefNum";
        case 0x2038: return "GetRefNum";
        case 0x2039: return "GetRefInfoGS";
        case 0x203A: return "SetStdRefNum";

        default: return NULL;
    }
}

/*===========================================================================
 * Helper Functions
 *===========================================================================*/

/**
 * Look for tool number before JSL $E10000
 */
static uint16_t find_preceding_tool_number(disasm_context_t *ctx, uint32_t jsl_offset) {
    /* Tool number is loaded with LDX #imm16 before JSL */
    /* LDX #imm16 = A2 xx xx (when X is 16-bit) */
    /* or PEA #imm16 = F4 xx xx */
    if (jsl_offset >= 3) {
        uint8_t op = ctx->data[jsl_offset - 3];
        if (op == 0xA2 || op == 0xF4) {  /* LDX #imm or PEA */
            return ctx->data[jsl_offset - 2] |
                   (ctx->data[jsl_offset - 1] << 8);
        }
    }
    return 0;
}

/*===========================================================================
 * Pattern Detection - Main Entry Point
 *===========================================================================*/

/**
 * Detect patterns in the binary
 *
 * This is a large function that scans through the binary looking for
 * recognizable patterns like:
 * - Toolbox calls (JSL $E10000)
 * - GS/OS calls (JSL $E100A8)
 * - Function prologues/epilogues
 * - Loop patterns
 * - Switch/dispatch tables
 * - Hardware access patterns
 * - And many more...
 */
void detect_patterns(disasm_context_t *ctx) {
    uint32_t offset = 0;

    while (offset + 4 <= ctx->data_size) {
        uint32_t addr = ctx->base_address + offset;
        uint8_t opcode = ctx->data[offset];

        /* Pattern: Toolbox call (JSL $E10000) */
        if (opcode == 0x22 && offset + 4 <= ctx->data_size) {
            uint32_t target = ctx->data[offset + 1] |
                             (ctx->data[offset + 2] << 8) |
                             (ctx->data[offset + 3] << 16);
            if (target == 0xE10000) {
                /* Try to identify the tool number */
                uint16_t tool_num = find_preceding_tool_number(ctx, offset);
                char desc[64];

                if (tool_num != 0) {
                    /* Ledger DSM-22.  These were transposed.  The IIgs tool call
                     * number held in X is `func << 8 | toolset` -- the LOW byte
                     * is the tool set and the HIGH byte is the function -- so
                     * $A504 is set $04 (QuickDraw II), function $A5 (DrawString).
                     *
                     * Reading it the other way round meant `get_toolset_name()`
                     * was handed a FUNCTION number, and the fallback annotation
                     * printed "Toolbox call $A504 (set 165, func 4)".  The
                     * primary lookup uses the whole 16-bit value and was
                     * unaffected, which is why this survived: it only shows on
                     * the two paths taken when the call is NOT in the table --
                     * exactly the calls a reader most needs described. */
                    uint8_t toolset = tool_num & 0xFF;
                    uint8_t func = (tool_num >> 8) & 0xFF;
                    const char *toolset_name = get_toolset_name(toolset);
                    const char *func_name = get_tool_function_name(tool_num);

                    if (func_name) {
                        snprintf(desc, sizeof(desc), "Toolbox: %s ($%04X)",
                                func_name, tool_num);
                    } else if (toolset_name) {
                        snprintf(desc, sizeof(desc), "Toolbox: %s ($%02X%02X)",
                                toolset_name, func, toolset);
                    } else {
                        snprintf(desc, sizeof(desc), "Toolbox call $%04X (set %d, func %d)",
                                tool_num, toolset, func);
                    }
                } else {
                    snprintf(desc, sizeof(desc), "IIgs Toolbox call");
                }

                add_pattern(ctx, PATTERN_TOOLBOX_CALL, addr, addr + 4, desc);
                offset += 4;
                continue;
            }
        }

        /* Pattern: GS/OS inline call */
        if (opcode == 0x22 && offset + 4 <= ctx->data_size) {
            uint32_t target = ctx->data[offset + 1] |
                             (ctx->data[offset + 2] << 8) |
                             (ctx->data[offset + 3] << 16);
            if (target == 0xE100A8) {  /* _GSOS */
                char desc[80];
                if (offset + 8 <= ctx->data_size) {
                    uint16_t call_num = ctx->data[offset + 4] |
                                       (ctx->data[offset + 5] << 8);
                    const char *call_name = get_gsos_call_name(call_num);
                    if (call_name) {
                        snprintf(desc, sizeof(desc), "GS/OS: %s ($%04X)",
                                call_name, call_num);
                    } else {
                        snprintf(desc, sizeof(desc), "GS/OS call $%04X", call_num);
                    }
                    add_pattern(ctx, PATTERN_GSOS_CALL, addr, addr + 8, desc);
                } else {
                    snprintf(desc, sizeof(desc), "GS/OS call (incomplete)");
                    add_pattern(ctx, PATTERN_GSOS_CALL, addr, addr + 4, desc);
                }
                offset += 4;
                continue;
            }
        }

        /* Pattern: Function prologue (PHD; TSC; ...) */
        if (opcode == 0x0B && offset + 3 <= ctx->data_size) {  /* PHD */
            if (ctx->data[offset + 1] == 0x3B) {  /* TSC */
                add_pattern(ctx, PATTERN_PROLOGUE, addr, addr + 3,
                           "Function prologue (PHD; TSC)");
            }
        }

        /* Pattern: Function epilogue (TCS; PLD; RTL) */
        if (opcode == 0x1B && offset + 2 <= ctx->data_size) {  /* TCS */
            if (ctx->data[offset + 1] == 0x2B) {  /* PLD */
                add_pattern(ctx, PATTERN_EPILOGUE, addr, addr + 2,
                           "Function epilogue (TCS; PLD)");
            }
        }

        /* Pattern: Memory move (MVP/MVN) */
        if ((opcode == 0x44 || opcode == 0x54) && offset + 3 <= ctx->data_size) {
            add_pattern(ctx, PATTERN_MEMORY_MOVE, addr, addr + 3,
                       opcode == 0x44 ? "Block move (MVP)" : "Block move (MVN)");
        }

        /* Pattern: Counted loop (LDX/LDY #n; DEX/DEY; BNE) */
        if ((opcode == 0xA2 || opcode == 0xA0) && offset + 3 <= ctx->data_size) {
            uint8_t next = ctx->data[offset + 2];
            if ((opcode == 0xA2 && next == 0xCA) || (opcode == 0xA0 && next == 0x88)) {
                char desc[64];
                snprintf(desc, sizeof(desc), "Loop counter: %c=#$%02X",
                        opcode == 0xA2 ? 'X' : 'Y', ctx->data[offset + 1]);
                add_pattern(ctx, PATTERN_LOOP_COUNTER, addr, addr + 3, desc);
            }
        }

        /* Pattern: ProDOS MLI call (JSR $BF00) */
        if (opcode == 0x20 && offset + 6 <= ctx->data_size) {
            uint16_t target = ctx->data[offset + 1] | (ctx->data[offset + 2] << 8);
            if (target == 0xBF00) {
                uint8_t cmd = ctx->data[offset + 3];
                char desc[64];
                snprintf(desc, sizeof(desc), "ProDOS MLI call $%02X", cmd);
                add_pattern(ctx, PATTERN_PRODOS_MLI, addr, addr + 6, desc);
            }
        }

        /* Pattern: Stack frame setup (TSC; SEC; SBC #n; TCS) */
        if (opcode == 0x3B && offset + 7 <= ctx->data_size) {  /* TSC */
            if (ctx->data[offset + 1] == 0x38 &&   /* SEC */
                ctx->data[offset + 2] == 0xE9) {   /* SBC #imm */
                uint16_t frame_size = ctx->data[offset + 3] |
                                     (ctx->data[offset + 4] << 8);
                if (ctx->data[offset + 5] == 0x1B) {  /* TCS */
                    char desc[64];
                    snprintf(desc, sizeof(desc), "Stack frame: %d bytes", frame_size);
                    add_pattern(ctx, PATTERN_STACK_FRAME, addr, addr + 6, desc);
                } else if (ctx->data[offset + 5] == 0x5B) {  /* TCD */
                    char desc[64];
                    snprintf(desc, sizeof(desc), "Direct page frame: %d bytes", frame_size);
                    add_pattern(ctx, PATTERN_STACK_FRAME, addr, addr + 5, desc);
                }
            }
        }

        /* Pattern: Stack frame with TCD (TSC; TCD) - sets direct page to stack */
        if (opcode == 0x3B && offset + 7 <= ctx->data_size) {  /* TSC */
            if (ctx->data[offset + 1] == 0x38 &&   /* SEC */
                ctx->data[offset + 2] == 0xE9 &&   /* SBC #imm */
                ctx->data[offset + 5] == 0x1B &&   /* TCS */
                ctx->data[offset + 6] == 0x5B) {   /* TCD */
                uint16_t frame_size = ctx->data[offset + 3] |
                                     (ctx->data[offset + 4] << 8);
                char desc[64];
                snprintf(desc, sizeof(desc), "Stack frame with DP: %d bytes", frame_size);
                add_pattern(ctx, PATTERN_STACK_FRAME, addr, addr + 7, desc);
            }
        }

        /* Pattern: RTI instruction (interrupt return) */
        if (opcode == 0x40) {
            add_pattern(ctx, PATTERN_INTERRUPT, addr, addr + 1,
                       "Interrupt return (RTI)");
        }

        /* Pattern: Interrupt prologue (PHB; PHK; PLB) */
        if (opcode == 0x8B && offset + 4 <= ctx->data_size) {  /* PHB */
            if (ctx->data[offset + 1] == 0x4B &&  /* PHK */
                ctx->data[offset + 2] == 0xAB) {  /* PLB */
                add_pattern(ctx, PATTERN_INTERRUPT, addr, addr + 3,
                           "Interrupt prologue (PHB; PHK; PLB)");
            }
        }

        offset++;
    }

    /*
     * LUMA Pattern Database scanning
     * Find additional patterns using the comprehensive LUMA database
     */
    luma_pattern_match_t *luma_matches;
    size_t luma_capacity = 256;
    luma_matches = (luma_pattern_match_t*)malloc(luma_capacity * sizeof(luma_pattern_match_t));
    if (luma_matches) {
        size_t luma_count = luma_pattern_find_all(ctx->data, ctx->data_size,
                                                   ctx->base_address,
                                                   luma_matches, luma_capacity);

        /* Convert LUMA matches to standard patterns */
        for (size_t i = 0; i < luma_count; i++) {
            const luma_pattern_match_t *m = &luma_matches[i];
            if (m->pattern && m->confidence >= 70) {  /* Only high-confidence matches */
                pattern_type_t type = luma_category_to_pattern_type(m->pattern->category);
                if (type != PATTERN_NONE) {
                    char desc[64];
                    snprintf(desc, sizeof(desc), "LUMA: %s", m->pattern->name);
                    add_pattern(ctx, type, m->address,
                               m->address + (uint32_t)m->byte_length, desc);
                }
            }
        }
        free(luma_matches);
    }
}
