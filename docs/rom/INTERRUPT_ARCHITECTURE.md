# Apple IIGS Interrupt Architecture

**Sources:** `GSFirmware/Monitor/BRAM.INTR071.aii`, `GSToolbox/MISC.TOOLS/`
**ROM Location:** Bank $FF ($C070-$C085), Bank $E1 (handlers)

---

## Overview

The Apple IIGS interrupt system handles both 65816 hardware interrupts and Apple-specific peripheral events. The architecture supports:
- Native and emulation mode operation
- Multiple interrupt sources with priority
- User-installable interrupt handlers
- Cooperative interrupt sharing

```
Interrupt Flow Overview:
┌─────────────────────────────────────────────────────────────┐
│                    Hardware Event                           │
│                         │                                   │
│                         ▼                                   │
│              ┌──────────────────┐                          │
│              │ CPU Vector Table │ ($FFFFE4-$FFFFFF)        │
│              │   IRQ, NMI, etc. │                          │
│              └────────┬─────────┘                          │
│                       │                                     │
│                       ▼                                     │
│              ┌──────────────────┐                          │
│              │ Trampoline Code  │ ($C070-$C085)            │
│              │ Set flags (V, C) │                          │
│              └────────┬─────────┘                          │
│                       │                                     │
│                       ▼                                     │
│              ┌──────────────────┐                          │
│              │ Interrupt Manager│ (INTMGRV in $E1)         │
│              │ - Save state     │                          │
│              │ - Identify source│                          │
│              │ - Dispatch       │                          │
│              └────────┬─────────┘                          │
│                       │                                     │
│           ┌───────────┼───────────┐                        │
│           ▼           ▼           ▼                        │
│     ┌─────────┐ ┌─────────┐ ┌─────────┐                   │
│     │ VBL     │ │ ADB     │ │ Sound   │ ...               │
│     │ Handler │ │ Handler │ │ Handler │                   │
│     └─────────┘ └─────────┘ └─────────┘                   │
│                       │                                     │
│                       ▼                                     │
│              ┌──────────────────┐                          │
│              │ User Handlers    │ (if installed)           │
│              └────────┬─────────┘                          │
│                       │                                     │
│                       ▼                                     │
│              ┌──────────────────┐                          │
│              │ IRQDONE          │ (restore & RTI)          │
│              └──────────────────┘                          │
└─────────────────────────────────────────────────────────────┘
```

---

## CPU Vector Table

### Native Mode Vectors ($FFFFE4-$FFFFEF)

| Address | Name | Target | Description |
|---------|------|--------|-------------|
| $FFFFE4 | NCOP | TONCOP | COP instruction |
| $FFFFE6 | NBREAK | TONBREAK | BRK instruction |
| $FFFFE8 | NABORT | TONABORT | ABORT signal |
| $FFFFEA | NNMI | NMI | Non-maskable interrupt |
| $FFFFEC | (reserved) | $E6E2 | Filler bytes |
| $FFFFEE | NIRQ | TONIRQ | Maskable interrupt |

### Emulation Mode Vectors ($FFFFF4-$FFFFFF)

| Address | Name | Target | Description |
|---------|------|--------|-------------|
| $FFFFF4 | ECOP | TOECOP | COP instruction |
| $FFFFF6 | CHKSUMTWEAK | $0000 | ROM checksum adjust |
| $FFFFF8 | EABORT | TOEABORT | ABORT signal |
| $FFFFFA | ENMI | NMI | Non-maskable interrupt |
| $FFFFFC | ERESET | RESET | System reset |
| $FFFFFE | EBRKIRQ | TOEBRKIRQ | IRQ or BRK |

---

## Trampoline Code ($C070-$C085)

Small handlers at $C070 set flags to distinguish interrupt types:

### TONBREAK - Native BRK ($C070)

```asm
$C070  TONBREAK:
       SEP #$40        ; Set V flag (indicates BRK)
       OPCODE BVC      ; Fall through (never taken)
       ; Falls to TONIRQ
```

### TONIRQ - Native/Emulation IRQ ($C074)

```asm
$C074  TONIRQ:
$C074  TOEBRKIRQ:      ; Same entry for both
       CLV             ; Clear V flag (not BRK)
       JMP >INTMGRV    ; Jump to interrupt manager
```

**Flag Convention:**
- V=1: BRK instruction (native mode)
- V=0: IRQ signal or emulation mode interrupt

### TONABORT/TOEABORT - ABORT Signal ($C07E)

```asm
$C07E  TONABORT:
$C080  TOEABORT:
       SEC             ; Set C flag (ABORT)
       OPCODE BCC      ; Fall through
       ; Falls to TONCOP
```

### TONCOP/TOECOP - COP Instruction ($C082)

```asm
$C082  TONCOP:
$C084  TOECOP:
       CLC             ; Clear C flag (COP)
       JMP >CPABRTDISP ; Jump to COP/ABORT dispatcher
```

**Flag Convention:**
- C=1: ABORT signal
- C=0: COP instruction

---

## Interrupt Manager (INTHNDLR)

The main interrupt handler at Bank $FF:

### Entry Processing

```asm
INTHNDLR:
    ; Switch to native mode
    CLC
    XCE                 ; Native mode
    REP #$30            ; 16-bit A and X/Y

    ; Save state
    PHP                 ; Save emulation status
    PHB                 ; Save data bank
    PEA $E1E1
    PLB
    PLB                 ; DBR = $E1

    ; Save registers
    STA |irq_A          ; Save A
    LDA SHADOW
    STA |irq_shadow     ; Save shadow register
    ORA #$8000          ; Force fast speed
    AND #$9F3E          ; Force I/O and text shadow
    STA SHADOW          ; Apply settings
    STX |irq_X          ; Save X
    STY |irq_Y          ; Save Y
    TDC
    STA |irq_D          ; Save direct page
    LDA #$0000
    TCD                 ; Zero direct page
```

### Source Detection Order

The interrupt manager checks sources in priority order:

| Priority | Source | Check Method | Handler |
|----------|--------|--------------|---------|
| 1 | BRK | V flag | IRQBRK |
| 2 | SCC (AppleTalk) | SCCREG | IRQ_APTLK |
| 3 | MIDI | MIDI poll | IRQ_MIDI |
| 4 | VGC Scan Line | VGCINT | IRQ_SCAN |
| 5 | Ensoniq DOC | SOUNDCTL | IRQ_SOUND |
| 6 | VBL | INTFLAG | IRQ_VBL |
| 7 | Mouse | KMSTATUS | IRQ_MOUSE |
| 8 | Quarter-second | INTFLAG | IRQ_QTR |
| 9 | ADB Data | DATAREG | IRQ_RESPONSE |
| 10 | One-second | INTFLAG | IRQ_1SEC |
| 11 | External VGC | INTFLAG | IRQ_EXT |
| 12 | Other | Default | IRQ_OTHER |

---

## Interrupt Sources

### VBL (Vertical Blank)

Occurs 60 times per second when video completes a frame.

**Uses:**
- Screen refresh synchronization
- Cursor blinking
- Animation timing
- Mouse tracking

**Hardware:**
- VGC generates interrupt
- INTFLAG bit 3 indicates VBL pending
- Clear by reading CLRVBLINT ($C070)

### ADB (Apple Desktop Bus)

Keyboard and mouse events.

**Sub-sources:**
- Key down/up events
- Mouse movement
- Mouse button changes
- Service request from device

**Hardware:**
- KMSTATUS ($C025) indicates pending data
- DATAREG ($C026) contains event data
- KEYMODREG ($C027) has modifier key state

### Sound (Ensoniq DOC)

Wavetable oscillator completion.

**Uses:**
- Envelope advancement
- Note completion notification
- Audio buffer management

**Hardware:**
- SOUNDCTL ($C03C) status
- DOC OIR (Oscillator Interrupt Register)

### SCC (Z8530 Serial)

Serial port and AppleTalk events.

**Sub-sources:**
- Character received (port 1 or 2)
- Transmit buffer empty
- AppleTalk packet arrival

**Hardware:**
- SCCAREG ($C039) for Channel A
- Read status register 0 for interrupt type

### Timer Interrupts

**Quarter-second ($E1:IRQ_QTR):**
- 4 times per second
- Used by Scheduler for heartbeat tasks

**One-second ($E1:IRQ_1SEC):**
- Once per second
- Used for timeout tracking

---

## User Interrupt Handlers

### Installation via Misc Tools

```asm
; Install interrupt handler
    PushLong #MyHandler     ; Handler address
    PushWord #refCon        ; User data
    LDX #$0703              ; IntSource
    JSL $E10000
```

### Handler Format

User handlers receive control with:
- A = interrupt data (source-specific)
- X = reference constant
- Carry = set to chain, clear to claim

```asm
MyHandler:
    ; Check if this is our interrupt
    LDA |myFlag
    BEQ notOurs

    ; Handle it
    ...

    ; Claim the interrupt (don't chain)
    CLC
    RTL

notOurs:
    ; Chain to next handler
    SEC
    RTL
```

### Handler Chaining

```
Interrupt Handler Chain:
┌─────────────────────────────────────────────────────────────┐
│                                                             │
│  System Handler                                             │
│       │                                                     │
│       ▼                                                     │
│  User Handler 1                                             │
│       │ (SEC = chain)                                       │
│       ▼                                                     │
│  User Handler 2                                             │
│       │ (SEC = chain)                                       │
│       ▼                                                     │
│  User Handler 3                                             │
│       │ (CLC = claim, stop chain)                           │
│       ▼                                                     │
│  (processing stops)                                         │
│                                                             │
└─────────────────────────────────────────────────────────────┘
```

---

## Heartbeat Tasks

The Scheduler provides periodic task execution via heartbeat tasks:

### Heartbeat Task Record

```
Offset  Size  Name
------  ----  -----------
$00     4     hbLink      - Next task in queue
$04     2     hbReserved  - Reserved
$06     2     hbSignature - $A55A (validation)
$08     4     hbRoutine   - Task address
$0C     2     hbCount     - Current countdown
$0E     2     hbReload    - Reset value (ticks)
```

### Installation

```asm
; Install heartbeat task
    PushLong #TaskRecord
    LDX #$0A03              ; SetHeartBeat
    JSL $E10000
```

### Execution

Heartbeat tasks are called from the VBL interrupt handler when:
1. BusyFlag = 0 (not in tool call)
2. Task's hbCount decrements to 0

Task receives:
- 16-bit native mode
- DBR = $E1
- Direct page = 0
- Interrupts enabled

---

## Bank $E1 Interrupt Variables

### Saved Register State

| Address | Name | Size | Description |
|---------|------|------|-------------|
| $E10008 | irq_A | 2 | Saved accumulator |
| $E1000A | irq_X | 2 | Saved X register |
| $E1000C | irq_Y | 2 | Saved Y register |
| $E1000E | irq_D | 2 | Saved direct page |
| $E10010 | irq_DB | 2 | Saved DBR + E bit |
| $E10012 | irq_S | 2 | Saved stack pointer |
| $E10014 | irq_P | 1 | Saved processor status |
| $E10016 | irq_PC | 2 | Saved PC (for BRK) |
| $E10018 | irq_shadow | 2 | Saved SHADOW register |
| $E1001A | irq_state | 1 | Saved STATEREG |

### Interrupt Status

| Address | Name | Size | Description |
|---------|------|------|-------------|
| $E10020 | IRQ_ACTIVE | 1 | Non-zero when in IRQ |
| $E10021 | IRQ_SECFLAG | 1 | Secondary interrupt |
| $E10022 | IRQ_INTFLAG | 2 | Copy of INTFLAG |
| $E10024 | IRQ_KMSTATUS | 2 | Copy of KMSTATUS |
| $E10026 | IRQ_DATAREG | 1 | Copy of DATAREG |
| $E10027 | IRQ_SOUNDDATA | 1 | Ensoniq OIR copy |

---

## Interrupt Exit (IRQDONE)

### IRQDONE2 - Standard Exit

```asm
IRQDONE2:
    LDA #$E1
    PHA
    PLB                     ; DBR = $E1

    LDA LCBANK1             ; Write-enable language card
    LDA LCBANK1

    LDA |irq_state
    STA STATEREG            ; Restore state register

    DEC |IRQ_ACTIVE         ; Mark IRQs done

    REP #$30                ; 16-bit mode
    STZ |IRQ_INTFLAG        ; Clear interrupt flags

    LDA |irq_S
    TCS                     ; Restore stack

    ; Continue to IRQDONE4...
```

### IRQDONE4 - Final Restore

```asm
IRQDONE4:
    LDA |irq_D
    TCD                     ; Restore direct page
    LDY |irq_Y              ; Restore Y
    LDX |irq_X              ; Restore X
    LDA |irq_shadow
    STA SHADOW              ; Restore shadow

    SEP #$20                ; 8-bit A
    LDA |irq_emulstkptr
    STA >alemstkptr         ; Restore emu stack

    REP #$20                ; Back to 16-bit
    LDA |irq_A              ; Restore A
    PLB                     ; Restore DBR
    PLP                     ; C = E bit
    BCS @1                  ; Branch if emulation
    RTI                     ; Native mode return

@1: XCE                     ; Switch to emulation
    JMP >RTI~Bnk00          ; RTI from bank 0
```

---

## COP Instruction

COP (Co-Processor) is used for system calls:

### COP Handler Flow

```asm
CPABRTDISP:
    BCC @1          ; Branch if COP (C=0)
    JMP >ABORTMGRV  ; ABORT handler
@1: JMP >COPMGRV    ; COP handler
```

### COP Usage

COP is currently used for:
- AppleTalk protocol
- Future expansion

```asm
; COP signature byte follows instruction
COP $xx         ; xx = operation code
```

---

## BRK Instruction

BRK is used for debugging:

### BRK Handler

```asm
IRQBRK:
    ; Save PC (pointing after BRK + signature)
    LDA 2,S         ; Get PC from stack
    STA |irq_PC     ; Save for monitor

    ; Display BRK message
    LDY #$93        ; "BRK" message index
    JSR GOTOBANKFF  ; Print message

    ; Enter monitor
    JMP OLDBRK2
```

### Monitor Register Display

On BRK, the monitor displays:
```
A=xxxx X=xxxx Y=xxxx S=xxxx D=xxxx P=xxxx PC=xx:xxxx
```

---

## NMI (Non-Maskable Interrupt)

NMI is unused on standard Apple IIGS systems:

```asm
NMI:
    RTI             ; Simply return
```

NMI is available for expansion cards requiring guaranteed response.

---

## Best Practices

### Writing Interrupt Handlers

1. **Keep it short** - Minimize time in interrupt context
2. **Don't block** - Never wait for I/O in handlers
3. **Set a flag** - Signal main loop for complex work
4. **Preserve state** - Save/restore any modified registers
5. **Chain properly** - Return SEC if not your interrupt

### Timing Considerations

| Source | Frequency | Max Handler Time |
|--------|-----------|------------------|
| VBL | 60 Hz | ~16ms |
| Sound | Variable | ~1ms |
| ADB | ~60-90 Hz | ~1ms |
| Timer | 4 Hz | ~250ms |

---

## See Also

- [CPU_VECTORS.md](bank_ff/components/cpu_vectors/CPU_VECTORS.md) - Vector table details
- [ADB_MANAGER.md](bank_fc/adb_manager/ADB_MANAGER.md) - ADB interrupt handling
- [SOUND_MANAGER.md](bank_fc/sound_manager/SOUND_MANAGER.md) - Sound interrupts
- [SCHEDULER.md](bank_fc/scheduler/SCHEDULER.md) - Heartbeat tasks
