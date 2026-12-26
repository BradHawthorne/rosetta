# 65816 CPU Vector Table

| Property | Value |
|----------|-------|
| Component | 65816 CPU Vector Table |
| Location | Bank $FF |
| Address Range | $FFFFE0 - $FFFFFF |
| Size | 32 bytes |


**Sources:** Apple IIGS Monitor ROM (autostart and interrupt / Battery RAM code)
**ROM Location:** Bank $FF ($FFFFE4-$FFFFFF)
**Authors:** S. Wozniak (1977), R. Auricchio (1981), F. Bachman (1985-1987), Joe Bo (1987-1989)

---

## Overview

The 65816 CPU requires a vector table at the top of memory ($FFFFE0-$FFFFFF) to locate interrupt and exception handlers. The Apple IIGS ROM implements both **native mode** vectors ($FFFFE4-$FFFEFF) and **emulation mode** vectors ($FFFFF4-$FFFFFF), enabling the processor to correctly dispatch interrupts regardless of operating mode.

Unlike the earlier 6502 (which had only 3 vectors: NMI, RESET, IRQ/BRK), the 65816 provides separate vectors for:
- Native vs emulation mode operation
- COP (co-processor) instruction traps
- ABORT signal handling
- BRK instruction (separated from IRQ in native mode)

---

## Historical Context

### Evolution from Apple II Monitor

The Apple IIGS Monitor ROM evolved directly from Steve Wozniak's original Apple II Monitor (1977). The vector table and interrupt handling code carries forward this lineage:

| Year | Author | Contribution |
|------|--------|-------------|
| 1977 | S. Wozniak | Original Apple II Monitor design |
| 1977 | A. Baum | Early contributions |
| 1978 | John A | November updates |
| 1981 | R. Auricchio | Apple //e enhancements |
| 1984 | E. Beernink, E.K. Lai | Early IIGS work |
| 1985-1987 | F. Bachman | Interrupt manager, BATTERYRAM |
| 1987-1989 | Joe Bo | Final ROM 03 refinements |

### 65816 vs 6502 Vector Architecture

The 6502 family used a simple 6-byte vector table at $FFFA-$FFFF:

```
6502 Vectors:
$FFFA: NMI
$FFFC: RESET
$FFFE: IRQ/BRK (shared!)
```

The 65816 expanded this significantly:

```
65816 Vectors:
$FFE4-$FFEF: Native mode (COP, BRK, ABORT, NMI, reserved, IRQ)
$FFF4-$FFFF: Emulation mode (COP, reserved, ABORT, NMI, RESET, IRQ/BRK)
```

The separation of BRK from IRQ in native mode was a critical enhancement for debuggers.

---

## Vector Table Layout

### Memory Map

```
$FFFFE0: (Reserved by 65816 - not used by Apple IIGS)
$FFFFE2: (Reserved by 65816 - not used by Apple IIGS)
$FFFFE4: NCOP      - Native COP vector
$FFFFE6: NBREAK    - Native BRK vector
$FFFFE8: NABORT    - Native ABORT vector
$FFFFEA: NNMI      - Native NMI vector
$FFFFEC: (Required bytes $E6,$E2)
$FFFFEE: NIRQ      - Native IRQ vector
$FFFFF0: TOGETLENGTH (code, not vector)
$FFFFF2: (continuation)
$FFFFF4: ECOP      - Emulation COP vector
$FFFFF6: CHKSUMTWEAK - Checksum adjustment
$FFFFF8: EABORT    - Emulation ABORT vector
$FFFFFA: ENMI      - Emulation NMI vector
$FFFFFC: ERESET    - Reset vector (CRITICAL)
$FFFFFE: EBRKIRQ   - Emulation IRQ/BRK vector
```

### Vector Contents

| Address | Label | Vector Value | Target | Description |
|---------|-------|--------------|--------|-------------|
| $FFE4 | NCOP | → TONCOP | $C082 | Native mode COP trap |
| $FFE6 | NBREAK | → TONBREAK | $C070 | Native mode BRK instruction |
| $FFE8 | NABORT | → TONABORT | $C07E | Native mode ABORT signal |
| $FFEA | NNMI | → NMI | (RAM) | Native mode non-maskable interrupt |
| $FFEE | NIRQ | → TONIRQ | $C074 | Native mode maskable interrupt |
| $FFF4 | ECOP | → TOECOP | $C084 | Emulation mode COP trap |
| $FFF8 | EABORT | → TOEABORT | $C080 | Emulation mode ABORT signal |
| $FFFA | ENMI | → NMI | (RAM) | Emulation mode non-maskable interrupt |
| $FFFC | ERESET | → RESET | $FA62 | System reset (cold/warm boot) |
| $FFFE | EBRKIRQ | → TOEBRKIRQ | $C074 | Emulation mode IRQ/BRK (shared) |

---

## Native Mode vs Emulation Mode

### Mode Detection at Interrupt Time

When an interrupt occurs, the 65816 automatically:

1. Pushes different stack frames based on mode:
   - **Native mode:** PBR, PCH, PCL, P (4 bytes)
   - **Emulation mode:** PCH, PCL, P (3 bytes, like 6502)

2. Selects the appropriate vector bank:
   - **Native mode:** $00FFE4-$00FFEF
   - **Emulation mode:** $00FFF4-$00FFFF

3. Forces certain processor states:
   - **Native mode:** Clears D flag, sets I flag
   - **Emulation mode:** Sets I flag, B flag indicates BRK vs IRQ

### BRK vs IRQ Differentiation

**Native Mode (separate vectors):**
```
BRK instruction → $FFE6 (NBREAK) → TONBREAK
IRQ signal      → $FFEE (NIRQ)   → TONIRQ
```

**Emulation Mode (shared vector, B flag differentiation):**
```
BRK instruction → $FFFE (EBRKIRQ) with B=1 in pushed P
IRQ signal      → $FFFE (EBRKIRQ) with B=0 in pushed P
```

The Apple IIGS handler code at TOEBRKIRQ/TONIRQ tests the V flag set by entry code to differentiate:

```asm
TONBREAK:       SEP #$40        ; Set V flag (indicates BRK)
                OPCODE BVC      ; Fall through (BVC never taken since V=1)
TONIRQ:
TOEBRKIRQ:      CLV             ; Clear V flag (indicates IRQ)
                JMP >INTMGRV    ; Enter interrupt manager
```

---

## Vector Handlers

### RESET Vector ($FFFC → $FA62)

The RESET vector is the most critical—it's where execution begins on power-up or hardware reset.

**Entry conditions:**
- Processor in emulation mode
- Interrupts disabled (I=1)
- Decimal mode cleared (D=0)
- Stack pointer initialized to $01FF

**RESET routine at $FA62:**
```asm
RESET:          LDA #$01        ; Enable read alt mem with long inst
                TSB NEWVIDEO    ; Set NEWVIDEO bit 0
                ...             ; (padding to $FA67)
FBBYTE:         LDA #$FB        ; FBBYTE must be $FB for compatibility
                SEI             ; Disable interrupts
                CLD             ; Clear decimal mode
                TCS             ; Reset stack to $01FF
                JSR NEWRESET    ; New reset initialization
                LDA #$0C        ; Set up //e memory state
                STA STATEREG    ; Enable ROM, standard state
                ...
```

**Boot sequence:**
1. Initialize memory state registers
2. Call NEWRESET for 65816-specific setup
3. Set STATEREG to standard state
4. Initialize keyboard and video
5. Check for warm/cold start
6. Execute Control Panel if Solid-Apple held
7. Boot from configured startup device

### IRQ/BRK Handler (TONIRQ/TOEBRKIRQ → $C074)

Both IRQ and BRK share initial entry through the interrupt manager:

```asm
TONIRQ:
TOEBRKIRQ:      CLV             ; V=0 indicates not a BRK
                JMP >INTMGRV    ; Jump to interrupt manager vector
```

The interrupt manager (INTHNDLR) then:
1. Saves all registers (A, X, Y, DB, D)
2. Saves shadow registers (SHADOW, CYAREG)
3. Switches to native mode and fast speed
4. Sets data bank to $E1 for system variables
5. Tests for internal interrupts (SCC, VGC, sound, ADB)
6. Dispatches to appropriate handler
7. Calls user interrupt handler if needed
8. Restores all state and returns via RTI

### NMI Handler (NNMI/ENMI → NMI)

Both native and emulation mode NMI vectors point to the same NMI handler in RAM. The NMI (Non-Maskable Interrupt) cannot be disabled and is typically used for:

- Power failure warning
- Debugger break-in
- Critical system events

**Important:** The NMI vector target (NMI label) is typically patched by system software to point to the appropriate handler in RAM.

### COP Handler (TONCOP/TOECOP → $C082/$C084)

The COP (Co-Processor) instruction provides software interrupts for system calls:

```asm
TONCOP:
TOECOP:         CLC             ; C=0 indicates COP (not ABORT)
                JMP >CPABRTDISP ; Jump to COP/ABORT dispatcher
```

The dispatcher (CPABRTDISP) then routes:
- C=0: COP instruction → COPMGRV (COP manager vector)
- C=1: ABORT signal → ABORTMGRV (abort manager vector)

**COP usage on Apple IIGS:**
- System tool calls (via Tool Locator)
- Debugger breakpoints
- Software traps

### ABORT Handler (TONABORT/TOEABORT → $C07E/$C080)

The ABORT signal is used for memory management and protection:

```asm
TONABORT:
TOEABORT:       SEC             ; C=1 indicates ABORT (not COP)
                OPCODE BCC      ; Fall through (BCC never taken since C=1)
TONCOP:
TOECOP:         CLC             ; C=0 indicates COP
                JMP >CPABRTDISP
```

**ABORT uses:**
- Memory protection violations
- Invalid address detection
- Debugging support

---

## Interrupt Manager Architecture

### Entry Flow Diagram

```
┌─────────────────────────────────────────────────────────────────┐
│                    Hardware Interrupt                            │
├─────────────────────────────────────────────────────────────────┤
│                                                                  │
│  ┌──────────┐   ┌──────────┐   ┌──────────┐   ┌──────────┐     │
│  │   IRQ    │   │   NMI    │   │   BRK    │   │  RESET   │     │
│  └────┬─────┘   └────┬─────┘   └────┬─────┘   └────┬─────┘     │
│       │              │              │              │             │
│       ▼              ▼              ▼              ▼             │
│  ┌─────────────────────────────────────────────────────────┐    │
│  │              65816 Vector Fetch                          │    │
│  │  Native:  $FFE4-$FFEF    Emulation: $FFF4-$FFFF         │    │
│  └─────────────────────────────────────────────────────────┘    │
│       │              │              │              │             │
│       ▼              ▼              ▼              ▼             │
│  ┌──────────┐   ┌──────────┐   ┌──────────┐   ┌──────────┐     │
│  │ TONIRQ   │   │   NMI    │   │ TONBREAK │   │  RESET   │     │
│  │ ($C074)  │   │  (RAM)   │   │ ($C070)  │   │ ($FA62)  │     │
│  └────┬─────┘   └────┬─────┘   └────┬─────┘   └────┬─────┘     │
│       │              │              │              │             │
│       ▼              │              ▼              ▼             │
│  ┌────────────────────────────────────────┐   ┌──────────┐     │
│  │            INTHNDLR                     │   │   Boot   │     │
│  │       Interrupt Manager                 │   │ Sequence │     │
│  └─────────────────┬──────────────────────┘   └──────────┘     │
│                    │                                             │
│       ┌────────────┴────────────────────┐                       │
│       ▼            ▼            ▼       ▼                       │
│  ┌────────┐  ┌────────┐  ┌────────┐  ┌────────┐                │
│  │  SCC   │  │  VGC   │  │ Sound  │  │  ADB   │                │
│  │(serial)│  │(video) │  │(DOC)   │  │(keybd) │                │
│  └────────┘  └────────┘  └────────┘  └────────┘                │
│                    │                                             │
│                    ▼                                             │
│  ┌─────────────────────────────────────────────────────────┐    │
│  │              User Interrupt Handler                      │    │
│  │                 JMP (IRQLOC)                             │    │
│  └─────────────────────────────────────────────────────────┘    │
│                    │                                             │
│                    ▼                                             │
│  ┌─────────────────────────────────────────────────────────┐    │
│  │               IRQDONE - Exit Handler                     │    │
│  │         Restore state, RTI to interrupted code          │    │
│  └─────────────────────────────────────────────────────────┘    │
└─────────────────────────────────────────────────────────────────┘
```

### Interrupt Priority

The interrupt manager checks sources in this order:

1. **SCC (Serial Communication Controller)** - Highest priority for AppleTalk
2. **MIDI** - Polled during SCC handling
3. **VGC Scan Line** - Video timing critical
4. **Ensoniq DOC** - Sound synthesis interrupts
5. **VBL (Vertical Blank)** - Screen refresh timing
6. **Mouse** - ADB mouse movement
7. **Quarter Second** - System timer
8. **ADB Data Register** - Keyboard and device responses
9. **1 Second** - Low-priority timer
10. **External VGC** - Slot-based video interrupts
11. **Other** - Catchall for remaining sources

---

## Special Considerations

### Checksum Tweak ($FFF6)

The two bytes at $FFF6 (CHKSUMTWEAK) are specifically allocated to adjust the ROM checksum:

```asm
CHKSUMTWEAK:    DC.W $0000      ; Modify to make bank FE/FF checksum=$1234
```

By carefully choosing these bytes, Apple engineers ensured that the combined checksum of banks $FE and $FF equals $1234, enabling quick ROM verification.

### Assembler Bug Workaround

The source code contains a notable comment about an AsmIIGS assembler bug:

```asm
; AsmIIgs generates an ERROR if you assemble the last byte of the
; address space and thus "wrap" the address space from $FF/FFFF to
; $00/0000 and this error prevents the generation of the output
; object file!!!! THIS IS A BUG!!!!!!
```

For this reason, the EBRKIRQ vector at $FFFE was handled specially—the actual `DC.W TOEBRKIRQ` directive couldn't be directly assembled and required workaround linking.

### Maintained Entry Points

Many addresses in this region are marked "Maintained entry point" indicating they must remain at fixed locations for backward compatibility:

| Address | Purpose |
|---------|---------|
| $FFE4 | Native COP vector |
| $FFE6 | Native BRK vector |
| $FFE8 | Native ABORT vector |
| $FFEA | Native NMI vector |
| $FFEE | Native IRQ vector |
| $FFF4 | Emulation COP vector |
| $FFF8 | Emulation ABORT vector |
| $FFFA | Emulation NMI vector |
| $FFFC | RESET vector |
| $FFFE | Emulation IRQ/BRK vector |

---

## FBBYTE Compatibility

At $FA68, there's a critical compatibility byte:

```asm
FBBYTE:         EQU *+1         ; Maintained entry point $FF68
                LDA #$FB        ; FBBYTE must be $FB for compatibility
```

Some Apple II software checks for `$FB` at this location to verify it's running on Apple II-family hardware. The IIGS maintains this byte for backward compatibility with such software.

---

## Cold vs Warm Boot Detection

The RESET handler distinguishes cold from warm boot using a "funny complement" scheme:

```asm
; Check power-up validation
LDA  SOFTEV+1       ; Get soft entry vector high byte
EOR  #$A5           ; XOR with magic value
CMP  PWREDUP        ; Compare with power-up byte
BNE  PWRUP          ; Not equal = cold start
```

**Cold boot:** PWREDUP doesn't match complement of SOFTEV+1
- Initialize all system state
- Clear RAM (SETMEMORY00)
- Display "Apple IIgs" message
- Set up default BATTERYRAM

**Warm boot:** PWREDUP matches
- Skip memory initialization
- Warm-start Tool Locator
- Jump through SOFTEV

---

## Programming Notes

### Interrupt Handler Requirements

When writing custom interrupt handlers:

1. **Preserve V flag meaning:** V=1 indicates BRK, V=0 indicates IRQ
2. **Return correctly:** Use RTI, not RTS
3. **Restore state:** Shadow registers, data bank, direct page
4. **Honor interrupt priority:** Don't block higher-priority sources
5. **Clear interrupt source:** Acknowledge hardware before returning

### Installing Custom Handlers

To install a custom interrupt handler:

```asm
; Install custom IRQ handler
PHP                     ; Save interrupt state
SEI                     ; Disable interrupts
LDA IRQLOC             ; Save old vector
STA OldIRQ
LDA IRQLOC+1
STA OldIRQ+1
LDA #<MyHandler        ; Install new vector
STA IRQLOC
LDA #>MyHandler
STA IRQLOC+1
PLP                     ; Restore interrupts
```

**Important:** Always chain to the previous handler if you don't fully service the interrupt.

---

## Related Documentation

- Interrupt Manager - Full interrupt handling system
- BATTERYRAM - System configuration storage
- [Monitor ROM](../Monitor/Monitor.aii.md) - Built-in debugger and utilities