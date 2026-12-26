# CPU Vector Equates

| Property | Value |
|----------|-------|
| Component | CPU Vector Equates |
| Location | Bank $FF |
| Address Range | $FFFFE0 - $FFFFFF |
| Size | 32 bytes |


**Sources:** `GSFirmware/Monitor/autostart.aii`, `GSFirmware/Monitor/BRAM.INTR071.aii`
**ROM Location:** Bank $FF ($FFFFE4-$FFFFFF)

---

## Native Mode Vectors ($FFFFE4-$FFFFEF)

| Equate | Address | Vector Target | Description |
|--------|---------|---------------|-------------|
| NCOP | $FFE4 | TONCOP | Native mode COP instruction vector |
| NBREAK | $FFE6 | TONBREAK | Native mode BRK instruction vector |
| NABORT | $FFE8 | TONABORT | Native mode ABORT signal vector |
| NNMI | $FFEA | NMI | Native mode non-maskable interrupt |
| (reserved) | $FFEC | $E6E2 | Required filler bytes |
| NIRQ | $FFEE | TONIRQ | Native mode IRQ vector |

---

## Emulation Mode Vectors ($FFFFF4-$FFFFFF)

| Equate | Address | Vector Target | Description |
|--------|---------|---------------|-------------|
| ECOP | $FFF4 | TOECOP | Emulation mode COP instruction vector |
| CHKSUMTWEAK | $FFF6 | $0000 | ROM checksum adjustment |
| EABORT | $FFF8 | TOEABORT | Emulation mode ABORT signal vector |
| ENMI | $FFFA | NMI | Emulation mode non-maskable interrupt |
| ERESET | $FFFC | RESET | System reset vector (cold/warm boot) |
| EBRKIRQ | $FFFE | TOEBRKIRQ | Emulation mode IRQ/BRK (shared) |

---

## Handler Entry Points (Bank $FF)

### Primary Handlers

| Equate | Address | Description |
|--------|---------|-------------|
| TONBREAK | $C070 | Native mode BRK entry, sets V flag |
| TONIRQ | $C074 | Native/Emulation IRQ entry, clears V |
| TOEBRKIRQ | $C074 | Emulation IRQ/BRK (same as TONIRQ) |
| TONABORT | $C07E | Native ABORT entry, sets C flag |
| TOEABORT | $C080 | Emulation ABORT entry, sets C flag |
| TONCOP | $C082 | Native COP entry, clears C flag |
| TOECOP | $C084 | Emulation COP entry, clears C flag |

### Dispatcher Targets

| Equate | Address | Description |
|--------|---------|-------------|
| CPABRTDISP | (Bank $FF) | COP/ABORT dispatcher routine |
| INTMGRV | (RAM $E1) | Interrupt manager vector in RAM |
| COPMGRV | (RAM $E1) | COP manager vector in RAM |
| ABORTMGRV | (RAM $E1) | ABORT manager vector in RAM |

---

## RESET Sequence Entry Points

| Equate | Address | Description |
|--------|---------|-------------|
| RESET | $FA62 | Main reset entry point |
| FBBYTE | $FA68 | Compatibility byte ($FB) location |
| PWRUP | $FAA6 | Cold start (power-up) entry |
| NEWRESET | $FE36 | 65816-specific reset initialization |
| NEWRESET2 | $F8F9 | Memory clear and Apple II message |

---

## Interrupt Manager Entry Points

| Equate | Address | Description |
|--------|---------|-------------|
| INTHNDLR | (Bank $FF) | Main interrupt handler entry |
| IRQDONE1 | (Bank $FF) | Interrupt exit with user handler return |
| IRQDONE2 | (Bank $FF) | Internal interrupt exit |
| IRQDONE4 | (Bank $FF) | Quick exit path |
| IRQBRK0 | (Bank $FF) | Break/IRQ to user handler |
| IRQBRK1 | (Bank $FF) | Break handler with state save |

---

## Interrupt Source Handlers (JSL Vectors)

| Equate | Description |
|--------|-------------|
| IRQ_APTLK | AppleTalk interrupt handler |
| IRQ_MIDI | MIDI polling handler |
| IRQ_SERIAL | Serial port interrupt handler |
| IRQ_SCAN | VGC scan line interrupt |
| IRQ_SOUND | Ensoniq DOC interrupt |
| IRQ_VBL | Vertical blank interrupt |
| IRQ_MOUSE | ADB mouse interrupt |
| IRQ_QTR | Quarter-second timer |
| IRQ_1SEC | One-second timer |
| IRQ_KBD | Keyboard interrupt |
| IRQ_RESPONSE | ADB response handler |
| IRQ_SRQ | ADB service request |
| IRQ_DSKACC | Desk accessory interrupt |
| IRQ_FLUSH | Keyboard buffer flush |
| IRQ_MICRO | Keyboard microcontroller |
| IRQ_EXT | External VGC interrupt |
| IRQ_OTHER | Catchall for other sources |

---

## Bank $E1 Interrupt Variables

| Equate | Address | Size | Description |
|--------|---------|------|-------------|
| irq_A | $E10008 | 2 | Saved accumulator |
| irq_X | $E1000A | 2 | Saved X register |
| irq_Y | $E1000C | 2 | Saved Y register |
| irq_D | $E1000E | 2 | Saved direct page register |
| irq_DB | $E10010 | 2 | Saved data bank + E bit |
| irq_S | $E10012 | 2 | Saved stack pointer |
| irq_P | $E10014 | 1 | Saved processor status |
| irq_K | $E10015 | 1 | Saved program bank (BRK) |
| irq_PC | $E10016 | 2 | Saved program counter (BRK) |
| irq_shadow | $E10018 | 2 | Saved SHADOW register |
| irq_state | $E1001A | 1 | Saved STATEREG |
| irq_mslot | $E1001B | 1 | Saved MSLOT value |
| IRQ_EMULSTKPTR | $E1001C | 1 | Saved emulation stack pointer |

---

## Bank $E1 Interrupt Status Variables

| Equate | Address | Size | Description |
|--------|---------|------|-------------|
| IRQ_ACTIVE | $E10020 | 1 | Non-zero when IRQs active |
| IRQ_SECFLAG | $E10021 | 1 | Secondary interrupt flag |
| IRQ_INTFLAG | $E10022 | 2 | INTFLAG copy |
| IRQ_KMSTATUS | $E10024 | 2 | KMSTATUS copy |
| IRQ_DATAREG | $E10026 | 1 | DATAREG copy |
| IRQ_SOUNDDATA | $E10027 | 1 | Ensoniq OIR copy |
| IRQ_VOLUME | $E10028 | 1 | System volume setting |
| IRQ_MOUSVBL | $E10029 | 1 | Mouse VBL enable flag |
| SCCSTAT | $E1002A | 1 | SCC status for user |
| SCCFLAG2 | $E1002B | 1 | SCC interrupt mask |
| SERFLAG | $E1002C | 1 | Serial interrupt mask |

---

## SCC Interrupt Data

| Equate | Address | Size | Description |
|--------|---------|------|-------------|
| SCC1 | $E10030 | 1 | First SCC data byte |
| SCC2 | $E10031 | 1 | Second SCC data byte |

---

## Hardware Registers

### Video/Graphics Control

| Equate | Address | Description |
|--------|---------|-------------|
| VGCINT | $C041 | VGC interrupt status/enable |
| INTFLAG | $C046 | Interrupt flag register |
| INTEN | $C047 | Interrupt enable register |
| NEWVIDEO | $C029 | IIGS video mode control |

### Interrupt Clearing

| Equate | Address | Description |
|--------|---------|-------------|
| CLRVBLINT | $C070 | Clear VBL interrupt |

### Sound

| Equate | Address | Description |
|--------|---------|-------------|
| SOUNDCTL | $C03C | Sound control register |
| SOUNDADRL | $C03E | Sound address low |
| SOUNDDATA | $C03D | Sound data register |

### ADB/Keyboard

| Equate | Address | Description |
|--------|---------|-------------|
| KMSTATUS | $C025 | Keyboard/mouse status |
| DATAREG | $C026 | ADB data register |
| KEYMODREG | $C027 | Key modifier register |
| KBD | $C000 | Keyboard data |
| KBDSTRB | $C010 | Keyboard strobe clear |

### Serial (SCC)

| Equate | Address | Description |
|--------|---------|-------------|
| SCCAREG | $C039 | SCC Channel A command |
| SCCADATA | $C038 | SCC Channel A data |
| SCCBDATA | $C03A | SCC Channel B data |

### Memory State

| Equate | Address | Description |
|--------|---------|-------------|
| STATEREG | $C068 | Memory state register |
| SHADOW | $C035 | Shadow register |
| CYAREG | $C036 | Configuration register |
| LCBANK1 | $C08B | Language card bank 1 |

### Stack Pointers

| Equate | Address | Description |
|--------|---------|-------------|
| MNEMSTKPTR | $0100 | Main emulation stack pointer |
| ALEMSTKPTR | $0101 | Alternate emulation stack pointer |
| rdaltzp | $C016 | Read alternate zero page status |
| rd80col | $C018 | Read 80STORE status |

---

## Warm/Cold Boot Detection

| Equate | Address | Description |
|--------|---------|-------------|
| SOFTEV | $03F2 | Soft entry vector (2 bytes) |
| PWREDUP | $03F4 | Power-up validation byte |

**Detection algorithm:**
```asm
; Cold boot if: (SOFTEV+1 XOR $A5) != PWREDUP
LDA  SOFTEV+1
EOR  #$A5
CMP  PWREDUP
BNE  COLD_BOOT
; Warm boot if equal
```

---

## Old Monitor Entry Points (Compatibility)

| Equate | Address | Description |
|--------|---------|-------------|
| OLDIRQ | $FA40 | Old IRQ handler entry |
| OLDBRK | $FA59 | Old BRK handler entry |
| OLDBRK2 | $FA43 | Old BRK continuation |
| BREAK | $FA4C | BRK register save entry |

---

## Processor Mode Constants

| Equate | Value | Description |
|--------|-------|-------------|
| M8 | $20 | Mask for 8-bit accumulator mode |
| X8 | $10 | Mask for 8-bit index mode |

**Mode switching patterns:**
```asm
; Enter native mode
CLC
XCE

; Enter emulation mode
SEC
XCE

; 16-bit A and X/Y
REP #$30

; 8-bit A and X/Y
SEP #$30
```

---

## Vector Flag Conventions

| Flag | State | Meaning |
|------|-------|---------|
| V | 1 | BRK instruction occurred |
| V | 0 | IRQ signal or other interrupt |
| C | 1 | ABORT signal |
| C | 0 | COP instruction |

---

## Checksum Constants

| Equate | Value | Description |
|--------|-------|-------------|
| ROM_CHECKSUM | $1234 | Expected checksum for banks $FE/$FF |
| CHKSUMTWEAK | $FFF6 | Location of checksum adjustment bytes |

---

## Address Map Summary

```
Vector Table ($FFFFE0-$FFFFFF):
┌─────────────────────────────────────────────────────────┐
│ $FFFFE0-E3  Reserved (65816 uses for future expansion)  │
├─────────────────────────────────────────────────────────┤
│ $FFFFE4     NCOP     → TONCOP    (Native COP)          │
│ $FFFFE6     NBREAK   → TONBREAK  (Native BRK)          │
│ $FFFFE8     NABORT   → TONABORT  (Native ABORT)        │
│ $FFFFEA     NNMI     → NMI       (Native NMI)          │
│ $FFFFEC     (filler: $E6, $E2)                         │
│ $FFFFEE     NIRQ     → TONIRQ    (Native IRQ)          │
├─────────────────────────────────────────────────────────┤
│ $FFFFF0-F3  TOGETLENGTH code (not a vector)            │
├─────────────────────────────────────────────────────────┤
│ $FFFFF4     ECOP     → TOECOP    (Emulation COP)       │
│ $FFFFF6     CHKSUMTWEAK = $0000  (checksum adjust)     │
│ $FFFFF8     EABORT   → TOEABORT  (Emulation ABORT)     │
│ $FFFFFA     ENMI     → NMI       (Emulation NMI)       │
│ $FFFFFC     ERESET   → RESET     (System Reset)        │
│ $FFFFFE     EBRKIRQ  → TOEBRKIRQ (Emulation IRQ/BRK)   │
└─────────────────────────────────────────────────────────┘

Handler Trampolines ($C070-$C085):
┌─────────────────────────────────────────────────────────┐
│ $C070  TONBREAK  SEP #$40; OPCODE BVC                  │
│ $C074  TONIRQ    CLV; JMP INTMGRV                      │
│ $C074  TOEBRKIRQ (same as TONIRQ)                      │
│ $C07E  TONABORT  SEC; OPCODE BCC                       │
│ $C080  TOEABORT  SEC; OPCODE BCC                       │
│ $C082  TONCOP    CLC; JMP CPABRTDISP                   │
│ $C084  TOECOP    CLC; JMP CPABRTDISP                   │
└─────────────────────────────────────────────────────────┘

RESET Routine ($FA62-$FAA5):
┌─────────────────────────────────────────────────────────┐
│ $FA62  RESET     Main entry point                      │
│ $FA68  FBBYTE    LDA #$FB (compatibility byte)         │
│ ...    Cold/warm boot detection and dispatch           │
│ $FAA6  PWRUP     Cold start entry                      │
└─────────────────────────────────────────────────────────┘
```