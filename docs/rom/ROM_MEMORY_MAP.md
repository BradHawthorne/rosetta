# Apple IIGS ROM Memory Map

**Version:** ROM 01, ROM 03, ROM 04
**Total ROM Size:** 256KB (ROM 01: 128KB)
**Banks:** $FC, $FD, $FE, $FF

---

## Overview

The Apple IIGS ROM occupies the top 256KB of the 24-bit address space, providing:
- System firmware (boot, monitor, diagnostics)
- Toolbox libraries (UI, graphics, sound, resources)
- Device drivers (storage, serial, video)
- Legacy Apple II compatibility code

```
24-bit Address Space (16MB total):
┌─────────────────────────────────────────────────────────────┐
│ $FF/FFFF  ───────────────────────────────────────────────── │
│                                                             │
│           Bank $FF: Firmware & Vectors                      │
│           - CPU Vectors ($FFE4-$FFFF)                       │
│           - Monitor/Autostart ($F800-$FFFF)                 │
│           - SmartPort, Serial, AppleTalk                    │
│                                                             │
│ $FF/0000  ───────────────────────────────────────────────── │
│ $FE/FFFF  ───────────────────────────────────────────────── │
│                                                             │
│           Bank $FE: Tool Locator & Strip Routines           │
│           - Tool Locator dispatch                           │
│           - Common strip routines ($FEFF49-$FEFFEE)         │
│           - Tool implementations (overflow)                 │
│                                                             │
│ $FE/0000  ───────────────────────────────────────────────── │
│ $FD/FFFF  ───────────────────────────────────────────────── │
│                                                             │
│           Bank $FD: Primary Toolbox                         │
│           - QuickDraw, Window, Menu, Control                │
│           - Event, Resource, TextEdit                       │
│           - Sound/MIDI (overflow from $FC)                  │
│                                                             │
│ $FD/0000  ───────────────────────────────────────────────── │
│ $FC/FFFF  ───────────────────────────────────────────────── │
│                                                             │
│           Bank $FC: Toolbox & Core Managers                 │
│           - Memory Manager, ADB, Scheduler                  │
│           - SANE, Font, Scrap, List, LineEdit               │
│           - Dialog, Sound base                              │
│                                                             │
│ $FC/0000  ───────────────────────────────────────────────── │
```

---

## Bank $FC - Core Toolbox (64KB)

Primary location for core system tools and managers.

### Memory Layout

| Address Range | Size | Component | Tool # | Description |
|---------------|------|-----------|--------|-------------|
| $FC0000-$FC1FFF | 8KB | Memory Manager | $02 | Handle-based memory allocation |
| $FC2000-$FC3FFF | 8KB | ADB Manager | $09 | Apple Desktop Bus (keyboard/mouse) |
| $FC4000-$FC5FFF | 8KB | SANE | $0A | IEEE 754 floating-point |
| $FC6000-$FC6FFF | 4KB | LineEdit | $14 | Single-line text input |
| $FC7000-$FC7FFF | 4KB | Scrap Manager | $16 | Clipboard operations |
| $FC8000-$FC8FFF | 4KB | Scheduler | $07 | Cooperative multitasking |
| $FC9000-$FC9FFF | 4KB | Dialog Manager | $15 | Modal/modeless dialogs |
| $FCA000-$FCAFFF | 4KB | Font Manager | $1B | Bitmap font management |
| $FCB000-$FCBFFF | 4KB | List Manager | $1C | Scrollable list controls |
| $FCC000-$FCFFFF | 16KB | Sound Manager | $08 | Ensoniq DOC audio |

### Components

| Component | Files | Quality | Key Features |
|-----------|-------|---------|--------------|
| Memory Manager | 3 | 5/5 | Handle architecture, purging, heap zones |
| ADB Manager | 3 | 5/5 | Keyboard/mouse, async polling |
| SANE | 3 | 5/5 | IEEE 754, transcendentals |
| LineEdit | 3 | 5/5 | Text fields, selection, clipboard |
| Scrap Manager | 3 | 5/5 | Multi-format clipboard |
| Scheduler | 3 | 5/5 | Task queue, heartbeat |
| Dialog Manager | 3 | 5/5 | Modal dialogs, controls |
| Font Manager | 3 | 5/5 | Bitmap fonts, metrics |
| List Manager | 3 | 5/5 | Scrollable lists |
| Sound Manager | 3 | 5/5 | Ensoniq DOC, wavetables |

---

## Bank $FD - Primary Toolbox (64KB)

Largest toolbox bank containing UI managers and graphics.

### Memory Layout

| Address Range | Size | Component | Tool # | Description |
|---------------|------|-----------|--------|-------------|
| $FD0000-$FD3FFF | 16KB | QuickDraw | $04 | 2D graphics engine |
| $FD4000-$FD5FFF | 8KB | QDAux | $12 | QuickDraw auxiliary |
| $FD6000-$FD7FFF | 8KB | Window Manager | $0E | Overlapping windows |
| $FD8000-$FD9FFF | 8KB | Menu Manager | $0F | Pull-down/pop-up menus |
| $FDA000-$FDAFFF | 4KB | Control Manager | $10 | Buttons, scroll bars |
| $FDB000-$FDBFFF | 4KB | Event Manager | $06 | Event queue, input |
| $FDC000-$FDCFFF | 4KB | Desk Manager | $05 | Desk accessories |
| $FDD000-$FDDFFF | 4KB | Resource Manager | $1E | Typed resource files |
| $FDE000-$FDEFFF | 4KB | TextEdit | $22 | Multi-line text editing |
| $FDF000-$FDFBFF | 3KB | Print Manager | $13 | Printer abstraction |
| $FDFBFF-$FDFFFF | 1KB | Misc | — | Overflow, padding |

### Additional Components (30 total)

| Category | Components |
|----------|------------|
| Graphics | QuickDraw, QDAux |
| Windows | Window Manager, Desk Manager |
| Menus | Menu Manager |
| Controls | Control Manager, Dialog (overflow) |
| Events | Event Manager |
| Text | TextEdit, Text Tools |
| Sound/MIDI | Note Synth, Note Seq, MIDI Synth, MIDI Tools |
| Animation | Animation, Media Control |
| Resources | Resource Manager |
| Printing | Print Manager |
| Math | Integer Math |
| Files | Standard File |
| Misc | Misc Tools, ACE |

---

## Bank $FE - Tool Locator & Infrastructure (64KB)

System infrastructure and tool dispatch mechanism.

### Memory Layout

| Address Range | Size | Component | Description |
|---------------|------|-----------|-------------|
| $FE0000-$FE0FFF | 4KB | Tool Locator | Tool dispatch, FPT management |
| $FE1000-$FE1FFF | 4KB | Tool Tables | TPT, WAPT pointers |
| $FE2000-$FEDCFF | 47KB | Tool Overflow | Tools too large for $FC/$FD |
| $FEDD00-$FEFF48 | 8.5KB | AppleTalk | Network protocol stack |
| $FEFF49-$FEFFEE | 166B | Strip Routines | Common return/error code |

### Key Addresses

| Address | Name | Purpose |
|---------|------|---------|
| $FE0000 | TLBootInit | Tool Locator cold boot |
| $FE0100 | TLStartUp | Application startup |
| $FE1000 | ROM_TPT | ROM Tool Pointer Table |
| $FEFF49 | OBUSYEC10 | First strip routine |
| $FEFFEE | OERROUT16 | Last strip routine |

### Strip Routine Organization

Strip routines remove stack parameters after tool calls:

```
Strip Routine Families:
┌─────────────────────────────────────────────────────────────┐
│ BusyEC Family (decrement busy, no error)                    │
│   OBUSYEC2, OBUSYEC4, ..., OBUSYEC12  (without PLD)        │
│   BUSYEC2, BUSYEC4, ..., BUSYEC12     (with PLD)           │
├─────────────────────────────────────────────────────────────┤
│ BusyErr Family (decrement busy, return error in X)          │
│   OBUSYERR2, OBUSYERR4, ..., OBUSYERR12  (without PLD)     │
│   BUSYERR2, BUSYERR4, ..., BUSYERR12     (with PLD)        │
├─────────────────────────────────────────────────────────────┤
│ EndCall Family (no busy change, X=0 success)                │
│   OENDCALL2, OENDCALL4, ..., OENDCALL16  (without PLD)     │
│   ENDCALL2, ENDCALL4, ..., ENDCALL16     (with PLD)        │
├─────────────────────────────────────────────────────────────┤
│ ErrOut Family (no busy change, error in X)                  │
│   OERROUT2, OERROUT4, ..., OERROUT16  (without PLD)        │
│   ERROUT2, ERROUT4, ..., ERROUT16     (with PLD)           │
└─────────────────────────────────────────────────────────────┘
```

---

## Bank $FF - Firmware Layer (64KB)

System firmware, device drivers, and CPU vectors.

### Memory Layout

| Address Range | Size | Component | Description |
|---------------|------|-----------|-------------|
| $FF0000-$FF0FFF | 4KB | Serial Driver | Z8530 SCC ports 1 & 2 |
| $FF1000-$FF1FFF | 4KB | AppleTalk Stub | Network hooks |
| $FF2000-$FF33FF | 5KB | Diagnostics | POST, memory test |
| $FF3400-$FF55FF | 8.5KB | AppleDisk 3.5 | GCR/MFM floppy driver |
| $FF5600-$FF63FF | 3.5KB | SmartPort | Block device I/O |
| $FF6400-$FF75FF | 4.5KB | Applesoft | BASIC interpreter |
| $FF7600-$FF8FFF | 6.5KB | Monitor Dispatch | Extended monitor |
| $FF9000-$FFBFFF | 12KB | Reserved | Expansion space |
| $FFC000-$FFC0FF | 256B | Slot 0 ROM | (internal) |
| $FFC100-$FFC1FF | 256B | Slot 1 ROM | Serial Port 1 |
| $FFC200-$FFC2FF | 256B | Slot 2 ROM | Serial Port 2 |
| $FFC300-$FFC3FF | 256B | Slot 3 ROM | 80-column video |
| $FFC400-$FFC4FF | 256B | Slot 4 ROM | Mouse |
| $FFC500-$FFC5FF | 256B | Slot 5 ROM | SmartPort |
| $FFC600-$FFC6FF | 256B | Slot 6 ROM | Disk II |
| $FFC700-$FFC7FF | 256B | Slot 7 ROM | AppleTalk |
| $FFC800-$FFCFFF | 2KB | $C8 Expansion | Shared slot ROM |
| $FFD000-$FFD7FF | 2KB | Reserved | |
| $FFD800-$FFE3FF | 3KB | Reserved | |
| $FFE400-$FFEFFF | 3KB | Reserved | |
| $FFF000-$FFF7FF | 2KB | Autostart | Monitor entry |
| $FFF800-$FFFFE3 | 1.5KB | Monitor | Main monitor code |
| $FFFFE4-$FFFFFF | 28B | CPU Vectors | 65816 vectors |

### CPU Vectors ($FFFFE4-$FFFFFF)

```
Native Mode Vectors ($FFFFE4-$FFFFEF):
  $FFFFE4  NCOP     → TONCOP    (COP instruction)
  $FFFFE6  NBREAK   → TONBREAK  (BRK instruction)
  $FFFFE8  NABORT   → TONABORT  (ABORT signal)
  $FFFFEA  NNMI     → NMI       (Non-maskable interrupt)
  $FFFFEC  (filler)             (Reserved)
  $FFFFEE  NIRQ     → TONIRQ    (Maskable interrupt)

Emulation Mode Vectors ($FFFFF4-$FFFFFF):
  $FFFFF4  ECOP     → TOECOP    (COP instruction)
  $FFFFF6  CHKSUMTWEAK          (ROM checksum adjust)
  $FFFFF8  EABORT   → TOEABORT  (ABORT signal)
  $FFFFFA  ENMI     → NMI       (Non-maskable interrupt)
  $FFFFFC  ERESET   → RESET     (System reset)
  $FFFFFE  EBRKIRQ  → TOEBRKIRQ (IRQ or BRK)
```

### Slot Firmware Summary

| Slot | Address | Size | Function |
|------|---------|------|----------|
| 0 | $C000 | — | Language card control |
| 1 | $C100 | 256B | Serial Port 1 (modem) |
| 2 | $C200 | 256B | Serial Port 2 (printer) |
| 3 | $C300 | 256B + 2KB | 80-column video |
| 4 | $C400 | 256B + 2KB | Mouse firmware |
| 5 | $C500 | 256B | SmartPort boot |
| 6 | $C600 | 256B | Disk II boot |
| 7 | $C700 | 256B | AppleTalk |

---

## Bank $E1 - Toolbox Work Area (RAM)

While not ROM, Bank $E1 holds critical toolbox runtime data.

### Key Addresses

| Address | Name | Purpose |
|---------|------|---------|
| $E10000 | Toolbox Dispatch | JSL entry point for tool calls |
| $E10064 | IncBusyFlg | Increment busy flag vector |
| $E10068 | DecBusyFlg | Decrement busy flag vector |
| $E100FD | BusyFlag | System busy counter |
| $E10180 | ToBusyStrip | Strip routine vector |

---

## Cross-Reference: Component by Tool Number

| Tool # | Name | Bank | Size |
|--------|------|------|------|
| $01 | Tool Locator | $FE | 4KB |
| $02 | Memory Manager | $FC | 8KB |
| $03 | Misc Tools | $FD | 4KB |
| $04 | QuickDraw | $FD | 16KB |
| $05 | Desk Manager | $FD | 4KB |
| $06 | Event Manager | $FD | 4KB |
| $07 | Scheduler | $FC | 4KB |
| $08 | Sound Manager | $FC | 16KB |
| $09 | ADB Manager | $FC | 8KB |
| $0A | SANE | $FC | 8KB |
| $0E | Window Manager | $FD | 8KB |
| $0F | Menu Manager | $FD | 8KB |
| $10 | Control Manager | $FD | 4KB |
| $12 | QDAux | $FD | 8KB |
| $13 | Print Manager | $FD | 3KB |
| $14 | LineEdit | $FC | 4KB |
| $15 | Dialog Manager | $FC | 4KB |
| $16 | Scrap Manager | $FC | 4KB |
| $19 | Note Synthesizer | $FD | 4KB |
| $1A | Note Sequencer | $FD | 4KB |
| $1B | Font Manager | $FC | 4KB |
| $1C | List Manager | $FC | 4KB |
| $1E | Resource Manager | $FD | 4KB |
| $20 | MIDI Tools | $FD | 4KB |
| $22 | TextEdit | $FD | 4KB |
| $23 | Text Tools | $FD | 4KB |
| $24 | Integer Math | $FD | 2KB |
| $25 | Animation | $FD | 4KB |
| $26 | MIDI Synth | $FD | 4KB |
| $27 | ACE | $FD | 2KB |
| $29 | Media Control | $FD | 2KB |
| $2E | Standard File | $FD | 4KB |

---

## See Also

- [BOOT_SEQUENCE.md](BOOT_SEQUENCE.md) - System initialization
- [CPU_VECTORS.md](bank_ff/components/cpu_vectors/CPU_VECTORS.md) - Interrupt vectors
- [TOOL_LOCATOR.md](bank_fe/tool_locator/TOOL_LOCATOR.md) - Tool dispatch
- [MEMORY_MANAGER.md](bank_fc/memory_manager/MEMORY_MANAGER.md) - Heap management
