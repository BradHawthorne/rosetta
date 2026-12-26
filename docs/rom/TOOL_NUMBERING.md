# Apple IIGS Tool Numbering & Organization

**Version:** System 6.0.1
**Total ROM Tools:** 35
**Total System Tools:** 48+ (including disk-loaded)

---

## Overview

The Apple IIGS toolbox uses a numbered tool system where each major subsystem is assigned a unique tool number. Tools are accessed via the Tool Locator dispatch mechanism at $E10000.

```
Tool Call Convention:
┌─────────────────────────────────────────────────────────────┐
│                                                             │
│    LDX #$xxyy           ; xx=function, yy=tool number       │
│    JSL $E10000          ; Tool Locator dispatch             │
│                                                             │
│    Example: LDX #$0902  ; Function $09 of Tool $02          │
│            JSL $E10000  ; = NewHandle (Memory Manager)      │
│                                                             │
└─────────────────────────────────────────────────────────────┘
```

---

## Tool Number Assignment

### System Core (Tools $01-$0A)

| Tool # | Hex | Name | Purpose | ROM Bank |
|--------|-----|------|---------|----------|
| 1 | $01 | Tool Locator | Tool dispatch & loading | $FE |
| 2 | $02 | Memory Manager | Handle-based allocation | $FC |
| 3 | $03 | Misc Tools | Queues, interrupts, IDs | $FD |
| 4 | $04 | QuickDraw II | 2D graphics engine | $FD |
| 5 | $05 | Desk Manager | Desk accessories | $FD |
| 6 | $06 | Event Manager | Input event handling | $FD |
| 7 | $07 | Scheduler | Cooperative multitasking | $FC |
| 8 | $08 | Sound Manager | Ensoniq DOC audio | $FC |
| 9 | $09 | ADB Manager | Keyboard/mouse | $FC |
| 10 | $0A | SANE | IEEE floating-point | $FC |

### UI Framework (Tools $0B-$18)

| Tool # | Hex | Name | Purpose | ROM Bank |
|--------|-----|------|---------|----------|
| 11 | $0B | Int Math (1) | Integer math (deprecated) | — |
| 12 | $0C | Text Tools (1) | Text utilities (deprecated) | — |
| 13 | $0D | Reserved | — | — |
| 14 | $0E | Window Manager | Overlapping windows | $FD |
| 15 | $0F | Menu Manager | Pull-down/pop-up menus | $FD |
| 16 | $10 | Control Manager | Buttons, scroll bars | $FD |
| 17 | $11 | Loader | Executable loading | Disk |
| 18 | $12 | QuickDraw Aux | QD extensions | $FD |
| 19 | $13 | Print Manager | Printer abstraction | $FD |
| 20 | $14 | LineEdit | Single-line text input | $FC |
| 21 | $15 | Dialog Manager | Modal/modeless dialogs | $FC |
| 22 | $16 | Scrap Manager | Clipboard operations | $FC |

### Extended Tools (Tools $19-$30)

| Tool # | Hex | Name | Purpose | ROM Bank |
|--------|-----|------|---------|----------|
| 25 | $19 | Note Synthesizer | Polyphonic synthesis | $FD |
| 26 | $1A | Note Sequencer | MIDI sequencing | $FD |
| 27 | $1B | Font Manager | Bitmap font handling | $FC |
| 28 | $1C | List Manager | Scrollable lists | $FC |
| 29 | $1D | Reserved | — | — |
| 30 | $1E | Resource Manager | Typed resource files | $FD |
| 31 | $1F | Reserved | — | — |
| 32 | $20 | MIDI Tools | MIDI I/O | $FD |
| 33 | $21 | Reserved | — | — |
| 34 | $22 | TextEdit | Multi-line editing | $FD |
| 35 | $23 | Text Tools | String/number conversion | $FD |
| 36 | $24 | Integer Math | 16/32-bit math | $FD |
| 37 | $25 | Animation | Sprites, collision | $FD |
| 38 | $26 | MIDI Synth | MIDI-triggered sound | $FD |
| 39 | $27 | ACE | Archival Compression | $FD |
| 40 | $28 | Reserved | — | — |
| 41 | $29 | Media Control | Multimedia control | $FD |

### Disk-Loaded Tools (Tools $2E+)

| Tool # | Hex | Name | Purpose | Location |
|--------|-----|------|---------|----------|
| 46 | $2E | Standard File | Open/Save dialogs | Disk |
| 47 | $2F | Video Overlay | Video mixing | Disk |
| 48 | $30 | GS/OS | Operating system | Disk |

---

## Function Numbering Convention

Each tool has numbered functions starting at $01:

### Standard Functions (All Tools)

| Function | Hex | Name | Purpose |
|----------|-----|------|---------|
| 1 | $01 | BootInit | Cold boot initialization (ROM only) |
| 2 | $02 | StartUp | Application startup |
| 3 | $03 | ShutDown | Application shutdown |
| 4 | $04 | Version | Get version number |
| 5 | $05 | Reset | System reset handler |
| 6 | $06 | Status | Check if active |

### Tool-Specific Functions (Starting at $07 or $09)

Functions $07+ or $09+ are tool-specific. Most tools use $09+ for primary functions:

**Memory Manager ($02) Example:**
| Function | Hex | Name |
|----------|-----|------|
| $09 | $0902 | NewHandle |
| $0A | $0A02 | DisposeHandle |
| $0B | $0B02 | DereferenceHandle |
| $0C | $0C02 | GetHandleSize |
| ...

---

## Tool Pointer Table (TPT)

The ROM contains a pointer table for each tool:

```
ROM_TPT at $FE1000:
┌─────────────────────────────────────────────────────────────┐
│ Tool $01 (Tool Locator)                                     │
│   Pointer to Function Table                                 │
│   Pointer to Work Area                                      │
├─────────────────────────────────────────────────────────────┤
│ Tool $02 (Memory Manager)                                   │
│   Pointer to Function Table                                 │
│   Pointer to Work Area                                      │
├─────────────────────────────────────────────────────────────┤
│ ...                                                         │
└─────────────────────────────────────────────────────────────┘
```

Each tool entry is 8 bytes:
- Bytes 0-3: Pointer to Function Pointer Table (FPT)
- Bytes 4-7: Pointer to Work Area Pointer Table (WAPT) entry

---

## Tool Loading

### ROM Tools

Tools resident in ROM are immediately available:
1. TPT entry contains ROM address
2. No disk loading required
3. Fastest access

### Disk-Loaded Tools

Some tools are loaded from System/Tools folder:
1. TPT entry initially points to loader stub
2. First access triggers disk load
3. Memory allocated for tool code
4. TPT entry updated to RAM address

### Tool File Naming

```
System:Tools:Tool0nn      ; nn = tool number in hex
System:Tools:Tool0nn.aux  ; auxiliary resources

Example:
  System:Tools:Tool02E    ; Standard File (tool $2E)
```

---

## Version Numbers

Tool versions follow a format: $xxyy where:
- xx = major version
- yy = minor version (BCD)

**ROM 04 Version Numbers:**

| Tool | Version | Meaning |
|------|---------|---------|
| $0102 | Memory Manager | 1.02 |
| $0300 | QuickDraw | 3.00 |
| $0300 | Window Manager | 3.00 |
| $0104 | Note Synth | 1.04 |
| $0300 | Tool Locator | 3.00 |

---

## Tool Dependencies

### Initialization Order

Tools have dependencies that dictate initialization order:

```
Boot Initialization Order:
┌────────────────────────────────────────────────────────────┐
│ 1. Tool Locator ($01)     - Must be first                  │
│ 2. Memory Manager ($02)   - Required by all others         │
│ 3. Misc Tools ($03)       - System utilities               │
│ 4. QuickDraw ($04)        - Graphics (needed by UI)        │
│ 5. Event Manager ($06)    - Input handling                 │
│ 6. Window Manager ($0E)   - Requires QD, EM                │
│ 7. Menu Manager ($0F)     - Requires Window, QD            │
│ 8. Control Manager ($10)  - Requires Window, QD            │
│ 9. ...                    - Remaining tools                │
└────────────────────────────────────────────────────────────┘
```

### Runtime Dependencies

| Tool | Required Tools |
|------|----------------|
| Window Manager | Memory, QuickDraw, Event |
| Menu Manager | Memory, QuickDraw, Window |
| Control Manager | Memory, QuickDraw, Window |
| Dialog Manager | Memory, QuickDraw, Window, Control |
| TextEdit | Memory, QuickDraw, Font, Scrap |
| Resource Manager | Memory |
| Print Manager | Memory, QuickDraw |

---

## Common Tool Call Patterns

### Standard Initialization

```asm
; Initialize a tool
    PushWord MyUserID     ; User ID for memory tracking
    PushWord myToolDPage  ; Direct page for tool workspace
    LDX #$0206            ; StartUp function
    JSL $E10000           ; Call Event Manager
    BCS error             ; Handle error

; Shutdown when done
    LDX #$0306            ; ShutDown function
    JSL $E10000           ; Call Event Manager
```

### Checking Tool Status

```asm
    LDX #$0506            ; Status function
    JSL $E10000           ; Call Event Manager
    BCS not_active        ; Tool not started
```

### Getting Version

```asm
    LDX #$0406            ; Version function
    JSL $E10000           ; Call Event Manager
    ; A = version number (e.g., $0300 = 3.00)
```

---

## Tool Categories

### Memory & System
- Memory Manager ($02) - Handle-based allocation
- Misc Tools ($03) - Queues, interrupts, IDs
- Scheduler ($07) - Task management
- SANE ($0A) - Floating-point math
- Integer Math ($24) - Integer operations

### User Interface
- QuickDraw ($04) - Graphics primitives
- QDAux ($12) - Extended graphics
- Window Manager ($0E) - Windows
- Menu Manager ($0F) - Menus
- Control Manager ($10) - Controls
- Dialog Manager ($15) - Dialogs
- List Manager ($1C) - Lists
- TextEdit ($22) - Text editing
- LineEdit ($14) - Text fields

### Input/Output
- Event Manager ($06) - Input events
- ADB Manager ($09) - Keyboard/mouse
- Desk Manager ($05) - Desk accessories
- Scrap Manager ($16) - Clipboard
- Standard File ($2E) - File dialogs

### Sound & MIDI
- Sound Manager ($08) - Audio playback
- Note Synthesizer ($19) - Synthesis
- Note Sequencer ($1A) - Sequencing
- MIDI Tools ($20) - MIDI I/O
- MIDI Synth ($26) - MIDI sound

### Resources & Data
- Resource Manager ($1E) - Resource files
- Font Manager ($1B) - Fonts
- Text Tools ($23) - String conversion
- ACE ($27) - Compression

### Multimedia
- Animation ($25) - Sprites
- Media Control ($29) - Multimedia

---

## See Also

- [TOOL_LOCATOR.md](bank_fe/tool_locator/TOOL_LOCATOR.md) - Dispatch mechanism
- [ROM_MEMORY_MAP.md](ROM_MEMORY_MAP.md) - Tool locations in ROM
- [BOOT_SEQUENCE.md](BOOT_SEQUENCE.md) - Tool initialization order
