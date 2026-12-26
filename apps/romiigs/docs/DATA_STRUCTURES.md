# Apple IIGS ROM Data Structures

This document describes key data structures used by Apple IIGS ROM firmware and
the toolbox, provided as annotation context for `romiigs` — the PySide6 ROM
explorer that labels regions of a loaded ROM image. It is a reference aid for
disassembly annotation and reverse engineering, not a normative specification.

Two families of structure appear below:

- **ROM-resident** — static tables baked into the firmware image itself, which a
  ROM disassembly directly walks: the tool dispatch/tool-set tables, the ROM
  header, the 65816 vector table, and the soft-switch map. These are what
  `romiigs` region detection annotates.
- **RAM-resident** — runtime records the ROM code *creates and manipulates* in
  main memory (Memory Manager handles, the QuickDraw `GrafPort`, the
  `EventRecord`, the `WindowRecord`, ADB device entries). They never appear as
  literal bytes in the ROM, but the ROM routines that build them are annotated
  in terms of these layouts.

Where a structure belongs to a toolbox manager, the authoritative field and
bit-level definitions live in the owned toolbox reference under
`docs/api/toolbox/` (for example
[`EVENT_MANAGER.md`](../../../docs/api/toolbox/EVENT_MANAGER.md) and
[`QUICKDRAW.md`](../../../docs/api/toolbox/QUICKDRAW.md)); the summaries here are
kept consistent with that corpus.

## Toolbox Structures

### Tool Dispatch Table Entry

The tool dispatch table maps tool numbers to their entry points.

```
┌─────────────────────────────────────────────────────────────────┐
│                  Tool Dispatch Entry (4 bytes)                   │
├─────────────────────────────────────────────────────────────────┤
│ Offset │ Size │ Field         │ Description                     │
├────────┼──────┼───────────────┼─────────────────────────────────┤
│  +0    │  2   │ address_low   │ Low 16 bits of entry point      │
│  +2    │  1   │ address_bank  │ Bank byte of entry point        │
│  +3    │  1   │ flags         │ Tool flags (see below)          │
└────────┴──────┴───────────────┴─────────────────────────────────┘

Flags byte:
┌───┬───┬───┬───┬───┬───┬───┬───┐
│ 7 │ 6 │ 5 │ 4 │ 3 │ 2 │ 1 │ 0 │
├───┴───┴───┴───┴───┴───┴───┴───┤
│ R │ R │ R │ R │ R │ R │ S │ A │
└───────────────────────────────┘
A = Active (tool loaded and usable)
S = Startup (call StartUp before use)
R = Reserved
```

### Tool Set Table

Located at the start of each tool set in ROM.

```
┌─────────────────────────────────────────────────────────────────┐
│                Tool Set Header (8 bytes)                         │
├─────────────────────────────────────────────────────────────────┤
│ Offset │ Size │ Field         │ Description                     │
├────────┼──────┼───────────────┼─────────────────────────────────┤
│  +0    │  2   │ tool_number   │ Tool set number ($01xx)         │
│  +2    │  2   │ num_calls     │ Number of function calls        │
│  +4    │  4   │ first_entry   │ Pointer to first dispatch entry │
└────────┴──────┴───────────────┴─────────────────────────────────┘

Example: Tool Locator ($0100)
┌────────────────────────────────────────┐
│ $0001 $0000  │ Tool number $0001       │
│ $0020        │ 32 calls available       │
│ $00 $0000 $FE│ Dispatch at $FE0000     │
└────────────────────────────────────────┘
```

### Memory Manager Handle

Handles are pointers to master pointers, which point to relocatable blocks.

```
┌─────────────────────────────────────────────────────────────────┐
│                    Handle Structure                              │
├─────────────────────────────────────────────────────────────────┤
│                                                                  │
│   Handle (in code)          Master Pointer          Data Block  │
│  ┌──────────────┐          ┌──────────────┐       ┌──────────┐ │
│  │ $00/E100     │─────────▶│ $01/2000     │──────▶│ Data...  │ │
│  │ (24-bit ptr) │          │ (24-bit ptr) │       │          │ │
│  └──────────────┘          └──────────────┘       └──────────┘ │
│                                                                  │
│   If block moves, only master pointer updates.                  │
│   Handle value stays constant.                                  │
│                                                                  │
└─────────────────────────────────────────────────────────────────┘

Handle Block Header (preceding data):
┌─────────────────────────────────────────────────────────────────┐
│ Offset │ Size │ Field         │ Description                     │
├────────┼──────┼───────────────┼─────────────────────────────────┤
│  -8    │  4   │ block_size    │ Total size including header     │
│  -4    │  2   │ attributes    │ Handle attributes WORD (below)  │
│  -2    │  2   │ owner_id      │ Memory Manager user ID          │
│  +0    │  n   │ data          │ User data starts here           │
└────────┴──────┴───────────────┴─────────────────────────────────┘

Attributes (16-bit WORD — per MEMORY_MANAGER.md):
  bit 15 ($8000)  Locked   — cannot be moved
  bit 14 ($4000)  Fixed    — allocated at a specific address
  bit 13 ($2000)  System   — system-owned block
  bits 8-9 ($0300) Purge level (0 = unpurgeable … 3 = purge first)
  bit 4  ($0010)  NoCross  — block must not cross a bank boundary
```

## QuickDraw Structures

### GrafPort

The graphics port structure for drawing operations.

```
┌─────────────────────────────────────────────────────────────────┐
│                    GrafPort (170 bytes)                          │
├─────────────────────────────────────────────────────────────────┤
│ Offset │ Size │ Field         │ Description                     │
├────────┼──────┼───────────────┼─────────────────────────────────┤
│  +0    │ 16   │ locInfo       │ Embedded LocInfo (see below)    │
│ +16    │  8   │ portRect      │ Port rectangle                  │
│ +24    │  4   │ clipRgn       │ Clip region handle              │
│ +28    │  4   │ visRgn        │ Visible region handle           │
│ +32    │ 32   │ bkPat         │ Background pattern (embedded)   │
│ +64    │  4   │ pnLoc         │ Pen location (h, v)             │
│ +68    │  4   │ pnSize        │ Pen size (width, height)        │
│ +72    │  2   │ pnMode        │ Pen transfer mode               │
│ +74    │ 32   │ pnPat         │ Pen pattern (embedded)          │
│ +106   │  8   │ pnMask        │ Pen mask                        │
│ +114   │  2   │ pnVis         │ Pen visibility (HidePen count)  │
│ +116   │  4   │ fontHandle    │ Current font handle             │
│ +120   │  4   │ fontID        │ Font ID                         │
│  ...   │ ...  │ ...           │ (text state, colors, save state)│
└────────┴──────┴───────────────┴─────────────────────────────────┘
```

### LocInfo (Screen Location Info)

```
┌─────────────────────────────────────────────────────────────────┐
│                    LocInfo (16 bytes)                            │
├─────────────────────────────────────────────────────────────────┤
│ Offset │ Size │ Field         │ Description                     │
├────────┼──────┼───────────────┼─────────────────────────────────┤
│  +0    │  2   │ portSCB       │ Screen Control Byte             │
│  +2    │  4   │ ptrToPixImage │ Pointer to pixel data           │
│  +6    │  2   │ width         │ Bytes per row (160 for SHR)     │
│  +8    │  8   │ boundsRect    │ Port bounds (y1,x1,y2,x2)       │
└────────┴──────┴───────────────┴─────────────────────────────────┘

Screen Control Byte (SCB):
┌───┬───┬───┬───┬───┬───┬───┬───┐
│ 7 │ 6 │ 5 │ 4 │ 3 │ 2 │ 1 │ 0 │
├───┴───┴───┴───┴───┴───┴───┴───┤
│ I │ M │ F │ R │ P │ P │ P │ P │
└───────────────────────────────┘
I = Interrupt enable
M = Mode (0 = 320, 1 = 640 horizontal resolution)
F = Fill mode
R = Reserved
P = Palette number (0-15)
```

## Event Manager Structures

### EventRecord

```
┌─────────────────────────────────────────────────────────────────┐
│                    EventRecord (16 bytes)                        │
├─────────────────────────────────────────────────────────────────┤
│ Offset │ Size │ Field         │ Description                     │
├────────┼──────┼───────────────┼─────────────────────────────────┤
│  +0    │  2   │ what          │ Event type code                 │
│  +2    │  4   │ message       │ Event-specific message          │
│  +6    │  4   │ when          │ Tick count at event             │
│  +10   │  2   │ where.h       │ Mouse horizontal position       │
│  +12   │  2   │ where.v       │ Mouse vertical position         │
│  +14   │  2   │ modifiers     │ Modifier key flags              │
└────────┴──────┴───────────────┴─────────────────────────────────┘

Event Types (what field). Codes match the owned Event Manager reference
(docs/api/toolbox/EVENT_MANAGER.md); each type's event-mask bit is 1 << code.
┌─────────┬──────────────┬───────────────────────────────────────────┐
│ Value   │ Name         │ Meaning                                   │
├─────────┼──────────────┼───────────────────────────────────────────┤
│ $0000   │ nullEvt      │ No event (queue empty or masked)          │
│ $0001   │ mouseDownEvt │ Mouse button pressed                      │
│ $0002   │ mouseUpEvt   │ Mouse button released                     │
│ $0003   │ keyDownEvt   │ Key pressed                               │
│ $0004   │ keyUpEvt     │ Key released                              │
│ $0005   │ autoKeyEvt   │ Key auto-repeat                           │
│ $0006   │ updateEvt    │ Window needs redraw                       │
│ $0007   │ diskEvt      │ Disk inserted                             │
│ $0008   │ activateEvt  │ Window activated / deactivated            │
│ $000F   │ app4Evt      │ Application-defined event                 │
└─────────┴──────────────┴───────────────────────────────────────────┘

Modifier flags (offset $0E word; only the low byte, bits 0-7, is defined —
bits 8-15 are reserved). Definitions match docs/api/toolbox/EVENT_MANAGER.md.
┌───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┐
│15 │14 │13 │12 │11 │10 │ 9 │ 8 │ 7 │ 6 │ 5 │ 4 │ 3 │ 2 │ 1 │ 0 │
├───┼───┼───┼───┼───┼───┼───┼───┼───┼───┼───┼───┼───┼───┼───┼───┤
│ R │ R │ R │ R │ R │ R │ R │ R │AP │CT │OP │CL │SH │CM │BT │AC │
└───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┘
 Bit  Mask   Name        Meaning
  0   $0001  activeFlag  (AC) Target window is the active window
  1   $0002  btnState    (BT) Mouse button is currently DOWN
  2   $0004  cmdKey      (CM) Open-Apple (Command) key held
  3   $0008  shiftKey    (SH) Shift key held
  4   $0010  capsLock    (CL) Caps Lock is ON
  5   $0020  optionKey   (OP) Option (Closed-Apple) key held
  6   $0040  controlKey  (CT) Control key held
  7   $0080  appleKey    (AP) Either Apple key held
 8-15        reserved    (R)  Reserved for future use
```

## Window Manager Structures

### WindowRecord

```
┌─────────────────────────────────────────────────────────────────┐
│                  WindowRecord (Partial)                          │
├─────────────────────────────────────────────────────────────────┤
│ Offset │ Size │ Field         │ Description                     │
├────────┼──────┼───────────────┼─────────────────────────────────┤
│  +0    │  4   │ wNext         │ Next window in list             │
│  +4    │ 170  │ port          │ GrafPort for this window        │
│ +174   │  4   │ wDefProc      │ Window definition procedure     │
│ +178   │  4   │ wRefCon       │ Application reference constant  │
│ +182   │  4   │ wContDraw     │ Content draw procedure          │
│ +186   │  4   │ wReserved     │ Reserved                        │
│ +190   │  4   │ wStrucRgn     │ Structure region handle         │
│ +194   │  4   │ wContRgn      │ Content region handle           │
│ +198   │  4   │ wUpdateRgn    │ Update region handle            │
│ +202   │  4   │ wControls     │ Control list handle             │
│ +206   │  2   │ wFrameCtl     │ Frame control ID                │
│ +208   │  2   │ wFrame        │ Frame style bits                │
└────────┴──────┴───────────────┴─────────────────────────────────┘
```

## ADB Manager Structures

### ADB Data Block

```
┌─────────────────────────────────────────────────────────────────┐
│                  ADB Device Entry (8 bytes)                      │
├─────────────────────────────────────────────────────────────────┤
│ Offset │ Size │ Field         │ Description                     │
├────────┼──────┼───────────────┼─────────────────────────────────┤
│  +0    │  1   │ devType       │ Device type (handler ID)        │
│  +1    │  1   │ origAddr      │ Original ADB address            │
│  +2    │  4   │ compRout      │ Completion routine address      │
│  +6    │  2   │ dataPtr       │ Device data pointer (low)       │
└────────┴──────┴───────────────┴─────────────────────────────────┘

Device Types:
┌─────────┬───────────────────────────────────────────────────────┐
│ Handler │ Device                                                │
├─────────┼───────────────────────────────────────────────────────┤
│ $01     │ Standard keyboard                                     │
│ $02     │ Extended keyboard                                     │
│ $03     │ Standard mouse                                        │
│ $04     │ Extended mouse                                        │
│ $20-$3F │ Tablet devices                                        │
│ $48     │ AppleTouch device                                     │
└─────────┴───────────────────────────────────────────────────────┘
```

## Sound Manager Structures

### DOC Register Map

```
┌─────────────────────────────────────────────────────────────────┐
│              Ensoniq DOC Sound Registers ($C03C-$C03F)           │
├─────────────────────────────────────────────────────────────────┤
│ Address │ Read                  │ Write                         │
├─────────┼───────────────────────┼───────────────────────────────┤
│ $C03C   │ Sound control         │ Sound control                 │
│ $C03D   │ Sound data            │ Sound data                    │
│ $C03E   │ Address pointer low   │ Address pointer low           │
│ $C03F   │ Address pointer high  │ Address pointer high          │
└─────────┴───────────────────────┴───────────────────────────────┘

Sound Control Register ($C03C):
┌───┬───┬───┬───┬───┬───┬───┬───┐
│ 7 │ 6 │ 5 │ 4 │ 3 │ 2 │ 1 │ 0 │
├───┴───┴───┴───┴───┴───┴───┴───┤
│ B │ D │ A │ R │ V │ V │ V │ V │
└───────────────────────────────┘
B = Busy (read-only; 1 = DOC/RAM access in progress)
D = DOC/RAM select (0 = DOC registers, 1 = sound RAM)
A = Auto-increment address after each access
R = Reserved
V = Master volume (0-15)

DOC RAM Layout (64KB at $E10000):
┌─────────────────────────────────────────────────────────────────┐
│ $E10000-$E1FFFF: 64KB Waveform/Sample RAM                       │
│                                                                  │
│ ┌────────────────┐                                              │
│ │ Page 0         │ $E10000-$E100FF (256 bytes)                  │
│ │ Oscillator 0   │                                              │
│ ├────────────────┤                                              │
│ │ Page 1         │ $E10100-$E101FF (256 bytes)                  │
│ │ Oscillator 1   │                                              │
│ ├────────────────┤                                              │
│ │ ...            │                                              │
│ ├────────────────┤                                              │
│ │ Page 255       │ $E1FF00-$E1FFFF (256 bytes)                  │
│ │ Oscillator 31  │ or free sample space                        │
│ └────────────────┘                                              │
└─────────────────────────────────────────────────────────────────┘
```

## ROM Structures

### ROM Header (ROM 04)

```
┌─────────────────────────────────────────────────────────────────┐
│              ROM Header at $FFF800                               │
├─────────────────────────────────────────────────────────────────┤
│ Offset │ Size │ Field         │ Description                     │
├────────┼──────┼───────────────┼─────────────────────────────────┤
│ $F800  │  2   │ signature     │ ROM signature word              │
│ $F802  │  1   │ rom_version   │ ROM version ($00,$01,$03,$04)   │
│ $F803  │  1   │ reserved      │ Reserved                        │
│ $F804  │  4   │ rom_date      │ Build date (packed BCD)         │
│ $F808  │  16  │ copyright     │ "Apple Computer Inc"            │
│ ...    │ ...  │ ...           │                                 │
└────────┴──────┴───────────────┴─────────────────────────────────┘
```

### CPU Vector Table (Bank $FF)

```
┌─────────────────────────────────────────────────────────────────┐
│              65816 Vector Table at $FFFFE0-$FFFFFF              │
├─────────────────────────────────────────────────────────────────┤
│ Address │ Vector        │ Mode     │ Description                │
├─────────┼───────────────┼──────────┼────────────────────────────┤
│ $FFE4   │ COP           │ Native   │ Co-processor interrupt     │
│ $FFE6   │ BRK           │ Native   │ Software break             │
│ $FFE8   │ ABORT         │ Native   │ Abort (not used)           │
│ $FFEA   │ NMI           │ Native   │ Non-maskable interrupt     │
│ $FFEC   │ (reserved)    │ Native   │                            │
│ $FFEE   │ IRQ           │ Native   │ Interrupt request          │
│ $FFF4   │ COP           │ Emul     │ Co-processor (emulation)   │
│ $FFF6   │ (reserved)    │ Emul     │                            │
│ $FFF8   │ ABORT         │ Emul     │ Abort (emulation)          │
│ $FFFA   │ NMI           │ Emul     │ NMI (emulation)            │
│ $FFFC   │ RESET         │ Emul     │ Reset vector               │
│ $FFFE   │ IRQ/BRK       │ Emul     │ IRQ/BRK (emulation)        │
└─────────┴───────────────┴──────────┴────────────────────────────┘
```

## I/O Structures

### Soft Switches ($C000-$C0FF)

```
┌─────────────────────────────────────────────────────────────────┐
│              Key Soft Switches                                   │
├─────────────────────────────────────────────────────────────────┤
│ Address │ Read                  │ Write                         │
├─────────┼───────────────────────┼───────────────────────────────┤
│ $C000   │ Keyboard data         │ (80STORE off)                 │
│ $C010   │ Clear keyboard strobe │ (clear ANYKEY)                │
│ $C019   │ VBL status            │ -                             │
│ $C025   │ Character set status  │ -                             │
│ $C029   │ New video mode        │ New video mode                │
│ $C034   │ Border color          │ Border color                  │
│ $C035   │ Shadow register       │ Shadow register               │
│ $C036   │ Speed register        │ Speed register                │
│ $C041   │ VGC interrupt flags   │ VGC interrupt flags           │
│ $C046   │ VGC interrupt enable  │ VGC interrupt enable          │
└─────────┴───────────────────────┴───────────────────────────────┘

New Video Register ($C029):
┌───┬───┬───┬───┬───┬───┬───┬───┐
│ 7 │ 6 │ 5 │ 4 │ 3 │ 2 │ 1 │ 0 │
├───┴───┴───┴───┴───┴───┴───┴───┤
│ SU│ R │LIN│ R │ R │ R │ R │ R │
└───────────────────────────────┘
SU  = Super hi-res enable
LIN = Linear addressing enable

Speed Register ($C036):
┌───┬───┬───┬───┬───┬───┬───┬───┐
│ 7 │ 6 │ 5 │ 4 │ 3 │ 2 │ 1 │ 0 │
├───┴───┴───┴───┴───┴───┴───┴───┤
│ FS│ R │ R │ R │ R │ R │ R │SL │
└───────────────────────────────┘
FS = Fast mode (2.8 MHz when 1, 1 MHz when 0)
SL = Slot timing disable
```

## See Also

- [Toolbox Documentation](../../../docs/api/toolbox/INDEX.md) - Detailed tool call signatures (owned toolbox reference corpus)
- [Region Detection](REGION_DETECTION.md) - How romiigs identifies these structures in ROM images
- [AI Setup Guide](AI_SETUP_GUIDE.md) - Opt-in Ollama annotation assist
