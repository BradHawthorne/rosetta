# Apple IIGS Memory Architecture

**Version:** System 6.0.1
**Total Addressable:** 16MB (24-bit addressing)
**RAM Supported:** 1MB - 8MB (expansion)

---

## Overview

The Apple IIGS uses the 65816 processor's 24-bit addressing to access up to 16MB of memory. The architecture provides:
- Handle-based memory management
- Bank-switched auxiliary memory
- Shadowed RAM for video
- ROM overlay at top of address space

```
Memory Map Overview (24-bit space):
┌─────────────────────────────────────────────────────────────┐
│ $FF/FFFF ─────────────────────────────────────────────────  │
│                                                             │
│   ROM Banks ($FC-$FF)                    256KB              │
│   - Toolbox, Firmware, Vectors                              │
│                                                             │
│ $FC/0000 ─────────────────────────────────────────────────  │
│ $FB/FFFF ─────────────────────────────────────────────────  │
│                                                             │
│   Expansion Memory ($02-$7F)             Varies             │
│   - User applications                                       │
│   - GS/OS, Finder, etc.                                     │
│                                                             │
│ $02/0000 ─────────────────────────────────────────────────  │
│ $E1/FFFF ─────────────────────────────────────────────────  │
│                                                             │
│   Bank $E1: Auxiliary Bank 1             64KB               │
│   - Super Hi-Res graphics                                   │
│   - Toolbox work areas                                      │
│   - Interrupt variables                                     │
│                                                             │
│ $E1/0000 ─────────────────────────────────────────────────  │
│ $E0/FFFF ─────────────────────────────────────────────────  │
│                                                             │
│   Bank $E0: Auxiliary Bank 0             64KB               │
│   - Super Hi-Res text                                       │
│   - Toolbox data areas                                      │
│                                                             │
│ $E0/0000 ─────────────────────────────────────────────────  │
│ $01/FFFF ─────────────────────────────────────────────────  │
│                                                             │
│   Bank $01: Main Bank 1                  64KB               │
│   - Shadowed graphics (optional)                            │
│   - Application RAM                                         │
│                                                             │
│ $01/0000 ─────────────────────────────────────────────────  │
│ $00/FFFF ─────────────────────────────────────────────────  │
│                                                             │
│   Bank $00: Main Bank 0                  64KB               │
│   - Zero page, stack                                        │
│   - Text screen, I/O space                                  │
│   - ProDOS system pages                                     │
│                                                             │
│ $00/0000 ─────────────────────────────────────────────────  │
└─────────────────────────────────────────────────────────────┘
```

---

## Bank $00 - Main Bank

The primary 64KB bank for system and application use.

### Memory Map

| Address Range | Size | Description |
|---------------|------|-------------|
| $0000-$00FF | 256B | Zero Page (Direct Page) |
| $0100-$01FF | 256B | Stack |
| $0200-$02FF | 256B | System input buffer |
| $0300-$03FF | 256B | System vectors, DOS 3.3 |
| $0400-$07FF | 1KB | Text Page 1 (40/80 column) |
| $0800-$0BFF | 1KB | Text Page 2 / Graphics |
| $0C00-$1FFF | 5KB | ProDOS global page / Free |
| $2000-$3FFF | 8KB | Hi-Res Page 1 |
| $4000-$5FFF | 8KB | Hi-Res Page 2 |
| $6000-$9FFF | 16KB | Free RAM |
| $A000-$BFFF | 8KB | Free / Applesoft vars |
| $C000-$C0FF | 256B | I/O Space (soft switches) |
| $C100-$C7FF | 1.75KB | Slot ROM space |
| $C800-$CFFF | 2KB | Shared slot ROM |
| $D000-$DFFF | 4KB | Bank 1 Language Card |
| $E000-$FFFF | 8KB | Bank 2 Language Card / ROM |

### Zero Page Usage

| Address | Description |
|---------|-------------|
| $00-$0F | Monitor scratch |
| $10-$1F | ProDOS scratch |
| $20-$2F | DOS 3.3 scratch |
| $30-$3F | Free |
| $40-$4F | ProDOS / I/O |
| $50-$7F | Applesoft variables |
| $80-$9F | Applesoft pointers |
| $A0-$AF | Applesoft scratch |
| $B0-$FF | Free for applications |

---

## Banks $E0-$E1 - Auxiliary Memory

Special 128KB region for graphics and toolbox.

### Bank $E0 Layout

| Address Range | Size | Description |
|---------------|------|-------------|
| $E00000-$E003FF | 1KB | Alternate zero page |
| $E00400-$E007FF | 1KB | Alternate text page |
| $E00800-$E01DFF | 5.5KB | Toolbox data |
| $E01DDE | 1B | schActive (Scheduler) |
| $E01DDF-$E01DEF | 17B | Task queue |
| $E01E00-$E01FFF | 512B | Sound work area |
| $E02000-$E03FFF | 8KB | Alternate hi-res 1 |
| $E04000-$E05FFF | 8KB | Alternate hi-res 2 |
| $E06000-$E0FFFF | 40KB | Toolbox / Application |

### Bank $E1 Layout

| Address Range | Size | Description |
|---------------|------|-------------|
| $E10000-$E10067 | 104B | Toolbox vectors |
| $E10068 | 4B | DecBusyFlg vector |
| $E100FD-$E100FE | 2B | BusyFlag |
| $E10180 | 4B | ToBusyStrip vector |
| $E12000-$E19FFF | 32KB | Super Hi-Res screen |
| $E19D00-$E19DC7 | 200B | Scan Line Control Bytes |
| $E19E00-$E19FFF | 512B | Color palettes |
| $E1A000-$E1FFFF | 24KB | Toolbox / Free |

### Toolbox Dispatch Vector ($E10000)

```
Tool Call Entry:
┌─────────────────────────────────────────────────────────────┐
│ $E10000: JML $FE/xxxx    ; Jump to Tool Locator            │
│                                                             │
│ Application does:                                           │
│   LDX #$0902             ; Function $09, Tool $02          │
│   JSL $E10000            ; Call NewHandle                  │
│                                                             │
│ Tool Locator:                                               │
│   1. Extract tool number (Y reg low byte)                  │
│   2. Look up in FPT (Function Pointer Table)               │
│   3. Dispatch to ROM function                              │
│   4. Return via strip routine                              │
└─────────────────────────────────────────────────────────────┘
```

---

## Super Hi-Res Graphics ($E12000)

The IIGS super hi-res screen occupies 32KB in bank $E1.

### Screen Layout

```
Super Hi-Res Memory Map:
┌─────────────────────────────────────────────────────────────┐
│ $E12000-$E19CFF: Pixel Data (32,000 bytes)                 │
│   200 scan lines × 160 bytes each                          │
│                                                             │
│   320 mode: 4 bits/pixel = 2 pixels per byte               │
│   640 mode: 2 bits/pixel = 4 pixels per byte               │
├─────────────────────────────────────────────────────────────┤
│ $E19D00-$E19DC7: Scan Line Control Bytes (200 bytes)       │
│   One byte per scan line:                                  │
│     Bit 7: 640 mode (1) / 320 mode (0)                     │
│     Bit 6: Interrupt enable                                │
│     Bit 5: Fill mode                                       │
│     Bits 0-3: Palette number (0-15)                        │
├─────────────────────────────────────────────────────────────┤
│ $E19E00-$E19FFF: Color Tables (512 bytes)                  │
│   16 palettes × 16 colors × 2 bytes                        │
│   Color format: $0RGB (4 bits each)                        │
└─────────────────────────────────────────────────────────────┘
```

### Shadow Mode

Bank $01 can shadow bank $E1:
- Writes to $01/2000-$01/9FFF copy to $E1/2000-$E1/9FFF
- Enables faster screen access from bank $00 code
- Controlled by SHADOW register ($C035)

---

## Handle-Based Memory

The Memory Manager uses handles for dynamic allocation.

### Handle Architecture

```
Handle → Master Pointer → Data Block
┌─────────────────────────────────────────────────────────────┐
│                                                             │
│  Handle              Master Pointer         Memory Block    │
│  ┌────────┐         ┌────────────┐         ┌────────────┐  │
│  │ $xxxx  │────────►│  $yyyyyy   │────────►│ User Data  │  │
│  └────────┘         └────────────┘         │            │  │
│   4 bytes            4 bytes                │            │  │
│   (in heap)          (in heap)              └────────────┘  │
│                                                             │
│  Why double indirection?                                    │
│  - Memory Manager can move blocks during compaction         │
│  - Only master pointer is updated                           │
│  - Handle (user's reference) never changes                  │
│                                                             │
└─────────────────────────────────────────────────────────────┘
```

### Handle Attributes

| Bit | Mask | Name | Description |
|-----|------|------|-------------|
| 0-3 | $000F | purgeLevel | 0=unpurgeable, 1-3=purgeable |
| 4 | $0010 | locked | Block cannot be moved |
| 5 | $0020 | fixed | Block at fixed address |
| 6 | $0040 | fixedBank | Block in specific bank |
| 7 | $0080 | fixedAddr | Block at specific address |
| 8 | $0100 | resource | Resource Manager handle |
| 15 | $8000 | noSpec | No special memory |

### Memory Operations

```asm
; Allocate a handle
    PushLong #size      ; Size in bytes
    PushWord myID       ; User ID
    PushWord #attrLocked ; Attributes
    PushLong #0         ; Location (0 = anywhere)
    LDX #$0902          ; NewHandle
    JSL $E10000
    ; Stack now has handle

; Dereference to get pointer
    PushLong handle
    LDX #$1002          ; DereferenceHandle
    JSL $E10000
    ; A = low word of pointer
    ; X = high word (bank)

; Dispose when done
    PushLong handle
    LDX #$1102          ; DisposeHandle
    JSL $E10000
```

---

## Memory IDs

User IDs track memory ownership for cleanup:

### ID Format

```
User ID Format (16 bits):
  Bits 15-8: ID type
    $00-$0F: Reserved
    $10:     Desktop Bus Tool
    $11:     AppleTalk
    $12-$FF: Application IDs
  Bits 7-0: Sub-ID (usually 0)
```

### ID Management

```asm
; Get a user ID
    PushWord #$1000     ; Request type $10xx
    LDX #$1003          ; GetUserID
    JSL $E10000
    PLA
    STA myID            ; Save for later

; Dispose all memory with this ID
    PushWord myID
    LDX #$1103          ; DisposeAll
    JSL $E10000
```

---

## I/O Space ($C000-$C0FF)

The soft switch region controls hardware:

### Key Soft Switches

| Address | Name | Description |
|---------|------|-------------|
| $C000 | KEYBOARD | Read keyboard data |
| $C010 | KBDSTRB | Clear keyboard strobe |
| $C025 | KMSTATUS | ADB status |
| $C026 | DATAREG | ADB data register |
| $C029 | NEWVIDEO | Video mode control |
| $C030 | SPKR | Speaker toggle |
| $C034 | BORDERCOLOR | Border color |
| $C035 | SHADOW | Shadow register |
| $C036 | CYAREG | Speed/config register |
| $C068 | STATEREG | Memory state control |

### Memory State Register ($C068)

| Bit | Description |
|-----|-------------|
| 7 | ALTZP - Alternate zero page |
| 6 | PAGE2 - Display page 2 |
| 5 | RAMRD - Read from auxiliary |
| 4 | RAMWRT - Write to auxiliary |
| 3 | RDROM - Read ROM not RAM |
| 2 | LCBANK2 - Language card bank 2 |
| 1 | ROMBANK - ROM bank select |
| 0 | INTCXROM - Internal C1-CF ROM |

---

## Language Card Area ($D000-$FFFF)

The 12KB at top of bank $00 is switchable:

### Bank Switching

```
Language Card Banks:
┌─────────────────────────────────────────────────────────────┐
│                                                             │
│  Normal (ROM):           Language Card (RAM):               │
│  $D000-$DFFF = ROM       $D000-$DFFF = Bank 1 or Bank 2    │
│  $E000-$FFFF = ROM       $E000-$FFFF = RAM                 │
│                                                             │
│  Soft Switches:                                             │
│  $C080 - Read RAM, write-protect, bank 2                   │
│  $C081 - Read ROM, write RAM, bank 2                       │
│  $C082 - Read ROM, write-protect, bank 2                   │
│  $C083 - Read RAM, write RAM, bank 2                       │
│  $C088-$C08B - Same but bank 1                             │
│                                                             │
└─────────────────────────────────────────────────────────────┘
```

---

## Expansion Memory ($020000+)

Memory beyond 256KB is expansion RAM:

### Memory Detection

```asm
; Check total memory
    LDX #$1B02          ; TotalMem
    JSL $E10000
    ; Y:A = total bytes available

; Check free memory
    LDX #$1C02          ; MaxBlock
    JSL $E10000
    ; Y:A = largest free block
```

### Bank Usage

| Bank Range | Usage |
|------------|-------|
| $00-$01 | Main/Aux (always present) |
| $02-$7F | Application memory |
| $80-$DF | Expansion (up to 8MB) |
| $E0-$E1 | Aux banks (always present) |
| $FC-$FF | ROM (not RAM) |

---

## Memory Allocation Strategies

### Application Startup

```asm
StartUp:
    ; Get user ID
    PushWord #$1000
    LDX #$1003          ; GetUserID
    JSL $E10000
    PLA
    STA myID

    ; Allocate workspace
    PushLong #WorkSize
    PushWord myID
    PushWord #attrLocked
    PushLong #0
    LDX #$0902          ; NewHandle
    JSL $E10000
    PLA
    STA workHandle
    PLA
    STA workHandle+2
```

### Shutdown Cleanup

```asm
ShutDown:
    ; Dispose all handles at once
    PushWord myID
    LDX #$1103          ; DisposeAll
    JSL $E10000

    ; Release user ID
    PushWord myID
    LDX #$1203          ; DeleteID
    JSL $E10000
```

---

## Common Memory Errors

| Error | Code | Cause |
|-------|------|-------|
| $0201 | memErr | General memory error |
| $0202 | emptyErr | Handle is empty |
| $0203 | notEmptyErr | Handle not empty |
| $0204 | lockErr | Handle is locked |
| $0205 | purgeErr | Handle is purged |
| $0206 | handleErr | Invalid handle |
| $0207 | idErr | Invalid user ID |
| $0208 | attrErr | Invalid attributes |

---

## See Also

- [MEMORY_MANAGER.md](bank_fc/memory_manager/MEMORY_MANAGER.md) - Handle operations
- [QUICKDRAW.md](bank_fd/quickdraw/QUICKDRAW.md) - Graphics memory
- [ROM_MEMORY_MAP.md](ROM_MEMORY_MAP.md) - ROM layout
- [TOOL_LOCATOR.md](bank_fe/tool_locator/TOOL_LOCATOR.md) - Tool dispatch
