# Apple IIGS ROM Data Structures

This document describes key data structures found in Apple IIGS ROM firmware, useful for disassembly annotation and reverse engineering.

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
│  -4    │  2   │ owner_id      │ Memory Manager user ID          │
│  -2    │  1   │ attributes    │ Handle attributes (see below)   │
│  -1    │  1   │ reserved      │ Reserved for alignment          │
│  +0    │  n   │ data          │ User data starts here           │
└────────┴──────┴───────────────┴─────────────────────────────────┘

Attributes byte:
┌───┬───┬───┬───┬───┬───┬───┬───┐
│ 7 │ 6 │ 5 │ 4 │ 3 │ 2 │ 1 │ 0 │
├───┴───┴───┴───┴───┴───┴───┴───┤
│ L │ P │ R │ R │ F │ R │ R │ R │
└───────────────────────────────┘
L = Locked (cannot be moved)
P = Purgeable (can be discarded when memory low)
F = Fixed (allocated at specific address)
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
│  +0    │  4   │ portSCB       │ LocInfo structure pointer       │
│  +4    │  4   │ portRect      │ Port rectangle                  │
│  +8    │  4   │ clipRgn       │ Clip region handle              │
│  +12   │  4   │ visRgn        │ Visible region handle           │
│  +16   │  4   │ bkPat         │ Background pattern handle       │
│  +20   │  2   │ pnLoc.h       │ Pen location horizontal         │
│  +22   │  2   │ pnLoc.v       │ Pen location vertical           │
│  +24   │  2   │ pnSize.h      │ Pen size horizontal             │
│  +26   │  2   │ pnSize.v      │ Pen size vertical               │
│  +28   │  2   │ pnMode        │ Pen transfer mode               │
│  +30   │  4   │ pnPat         │ Pen pattern handle              │
│  +34   │  4   │ pnMask        │ Pen mask handle                 │
│  +38   │  2   │ fgColor       │ Foreground color                │
│  +40   │  2   │ bgColor       │ Background color                │
│  +42   │  4   │ picSave       │ Picture save state              │
│  +46   │  4   │ rgnSave       │ Region save state               │
│  +50   │  4   │ polySave      │ Polygon save state              │
│  +54   │  4   │ grafProcs     │ Custom procedures pointer       │
│  +58   │  4   │ fontHandle    │ Current font handle             │
│  +62   │  2   │ fontID        │ Font resource ID                │
│  +64   │  2   │ fontFlags     │ Font style flags                │
│  +66   │  2   │ txSize        │ Text size in points             │
│  +68   │  2   │ txFace        │ Text face (style)               │
│  +70   │  2   │ txMode        │ Text transfer mode              │
│  +72   │  2   │ spExtra       │ Space extra                     │
│  +74   │  2   │ chExtra       │ Character extra                 │
│  ...   │ ...  │ ...           │ (additional fields)             │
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
│  +2    │  2   │ ptrToPixImage │ Pointer to pixel data (low)     │
│  +4    │  2   │ width         │ Width in bytes                  │
│  +6    │  2   │ boundsRect.y1 │ Bounds top                      │
│  +8    │  2   │ boundsRect.x1 │ Bounds left                     │
│  +10   │  2   │ boundsRect.y2 │ Bounds bottom                   │
│  +12   │  2   │ boundsRect.x2 │ Bounds right                    │
│  +14   │  2   │ ptrToPixImage │ Pointer to pixel data (high)    │
└────────┴──────┴───────────────┴─────────────────────────────────┘

Screen Control Byte (SCB):
┌───┬───┬───┬───┬───┬───┬───┬───┐
│ 7 │ 6 │ 5 │ 4 │ 3 │ 2 │ 1 │ 0 │
├───┴───┴───┴───┴───┴───┴───┴───┤
│ I │ F │ C │ R │ P │ P │ P │ P │
└───────────────────────────────┘
I = Interrupt enable
F = Fill mode
C = Color table (0=standard, 1=alternate)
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

Event Types (what field):
┌─────────┬───────────────────────────────────────────────────────┐
│ Value   │ Event Type                                            │
├─────────┼───────────────────────────────────────────────────────┤
│ $0000   │ Null event (no event pending)                         │
│ $0001   │ Mouse down                                            │
│ $0002   │ Mouse up                                              │
│ $0003   │ Key down                                              │
│ $0004   │ Key up                                                │
│ $0005   │ Auto-key (key repeat)                                 │
│ $0006   │ Update (window needs redraw)                          │
│ $0008   │ Activate (window activated)                           │
│ $000A   │ Abort key (Open-Apple + Period)                       │
│ $000F   │ Desk accessory event                                  │
│ $8000+  │ Application-defined events                            │
└─────────┴───────────────────────────────────────────────────────┘

Modifier flags:
┌───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┐
│15 │14 │13 │12 │11 │10 │ 9 │ 8 │ 7 │ 6 │ 5 │ 4 │ 3 │ 2 │ 1 │ 0 │
├───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┤
│ R │ R │ R │ R │ R │ R │ R │ M │ OA│ CK│ SH│ CP│ OP│ CO│ R │ AK │
└───────────────────────────────────────────────────────────────────┘
M  = Mouse button down
OA = Open-Apple key
CK = Caps Lock
SH = Shift key
CP = Control key (Pascal mode)
OP = Option key
CO = Control key
AK = Apple key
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
│ +190   │  2   │ wStrucRgn     │ Structure region handle         │
│ +194   │  2   │ wContRgn      │ Content region handle           │
│ +198   │  2   │ wUpdateRgn    │ Update region handle            │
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
│ $C03C   │ Sound data            │ Sound data                    │
│ $C03D   │ Sound pointer low     │ Sound pointer low             │
│ $C03E   │ Sound pointer high    │ Sound pointer high            │
│ $C03F   │ Sound control         │ Sound control                 │
└─────────┴───────────────────────┴───────────────────────────────┘

Sound Control Register ($C03F):
┌───┬───┬───┬───┬───┬───┬───┬───┐
│ 7 │ 6 │ 5 │ 4 │ 3 │ 2 │ 1 │ 0 │
├───┴───┴───┴───┴───┴───┴───┴───┤
│ B │ R │ V │ V │ V │ V │ V │ V │
└───────────────────────────────┘
B = Busy (read-only)
R = Register select (0=oscillator, 1=volume)
V = Voice/oscillator number (0-31)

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

- [Toolbox Documentation](../../api/toolbox/INDEX.md) - Detailed tool call signatures
- [Region Detection](REGION_DETECTION.md) - Identifying data structures in ROMs
- [AI Setup Guide](../../guides/AI_SETUP_GUIDE.md) - Using AI to annotate structures
