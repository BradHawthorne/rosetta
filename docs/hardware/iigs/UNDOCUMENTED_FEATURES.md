# Apple IIgs Undocumented Features and Edge Cases

> **Scope**: Period Apple IIgs hardware quirks, undocumented behaviors, and edge cases —
> a behavior reference for cycle-accurate emulator/FPGA implementations.
> **Provenance**: Compiled from published 65816 and Apple II hardware references
> (see [References](#references)); no Apple source is reproduced here.
> **Verification tiers** (claims are labeled by tier throughout):
> - **Datasheet-proven** — 65816 CPU behaviors (WDM/STP/WAI/stack) match the published
>   WDC W65C816S datasheet and Eyes & Lichty; treat as authoritative.
> - **Silicon-unverified** — soft-switch/video/sound/interrupt timing edge cases are
>   marked *UNVERIFIED* and must be confirmed on real hardware before being relied upon.

## Document Information
- **Document version**: 1.0 (hardware-behavior reference; not the toolchain release version)
- **Scope**: Hardware quirks, undocumented behaviors, edge cases
- **Audience**: Cycle-accurate emulator/FPGA implementations requiring bus/timing fidelity

---

## Key Undocumented Behaviors

### 1. 65816 CPU Behaviors *(datasheet-proven)*

#### WDM Instruction ($42)
```
Opcode: $42
Bytes: 2 (opcode + signature byte)
Cycles: 2
Behavior: Reads and discards the following byte, advances PC by 2

Uses:
- Software breakpoints (WDM $00)
- Custom trap handlers
- Copy protection triggers
```

#### STP ($DB) - Stop Processor
```
WAKE CONDITIONS (hardware tested):
- RESET: YES - Only RESET restores operation
- NMI: NO - Does NOT wake STP
- IRQ: NO - Does NOT wake STP

Note: STP is essentially "halt forever" until hardware reset
```

#### WAI ($CB) - Wait for Interrupt
```
CRITICAL EDGE CASE - WAI with interrupts disabled (I=1):
1. CPU enters wait state
2. IRQ line asserts
3. CPU WAKES (even though I=1)
4. BUT: IRQ handler is NOT called (I flag prevents it)
5. Execution continues at instruction AFTER WAI

Useful for polling interrupts without vectoring to handler.
```

#### Stack Wrapping
```
Native mode (E=0):
- 16-bit stack pointer, stack anywhere in bank $00
- No wrapping

Emulation mode (E=1):
- 8-bit stack pointer, high byte forced to $01
- Wraps: push at $0100 goes to $01FF

XCE quirk: Entering emulation mode (E: 0->1 via XCE) immediately forces the S high
byte to $01. Leaving emulation (E: 1->0) does NOT alter the stack pointer high byte.
```

### 2. Memory System Edge Cases *(timing claims UNVERIFIED — confirm on silicon)*

#### Language Card Write Enable
```
REQUIRES TWO CONSECUTIVE READS:

Read $C08B once:  RAM read, write-protect still ON
Read $C08B twice: RAM read, write-enable ON

Intervening read of OTHER address resets sequence:
$C08B, $C000, $C08B = write still disabled
$C08B, $C08B = write enabled
```

#### Auxiliary Memory Switching Delay  *(UNVERIFIED — likely oversimplified)*

> Caution: documented Apple II/IIgs behavior is that a soft switch takes effect for the
> next memory access after the store completes. The one-cycle "current instruction still
> reads main" delay claimed below has not been confirmed on silicon — verify before use.

```
Write to $C003 (RAMRD aux):
- Takes effect on NEXT memory cycle
- Current instruction still reads from main

STA $C003     ; Enable aux read
LDA $0800     ; Reads from MAIN (switch not yet active)
LDA $0800     ; Reads from AUX
```

#### 80STORE and PAGE2 Interaction
```
With 80STORE ON:
- PAGE2 no longer selects display page
- PAGE2 selects main/aux for $0400-$07FF (text page 1) ALWAYS
- PAGE2 selects main/aux for $2000-$3FFF (hires page 1) ONLY when HIRES ($C057) is also ON
- Affects BOTH reads and writes
```

### 3. Video Timing *(timing claims UNVERIFIED — confirm on silicon)*

#### VBL Timing (NTSC)
```
Lines 0-191: Active display
Line 192: First VBL line (VBL flag set here)
Lines 193-261: VBL (counter wraps at 256)

Horizontal: 65 cycles per line at 1.023 MHz
```

#### Mixed Mode Boundaries
```
Lines 0-159: Graphics
Lines 160-191: Text (in mixed mode)

Switching MIXED off during lines 160-191:
- Immediate switch to all-graphics
- No wait for VBL
```

### 4. Sound System *(timing claims UNVERIFIED — confirm on silicon)*

#### DOC Access Timing
```
Sound GLU register map (Ensoniq DOC access):
- $C03C  SOUNDCTL  — control (autoincrement, DOC/RAM select, volume)
- $C03D  SOUNDDAT  — data
- $C03E  SOUNDADRL — address pointer low
- $C03F  SOUNDADRH — address pointer high

Sequence:
1. Write control to $C03C (SOUNDCTL): set DOC/RAM select + autoincrement
2. Write address low to $C03E (SOUNDADRL)
3. Write address high to $C03F (SOUNDADRH)
4. Read/write data at $C03D (SOUNDDAT)

Minimum 2 cycles between address write and data access.
Faster access returns incorrect data.
```

#### Sound GLU FIFO
```
First read after address change returns STALE data
Second read returns correct data
```

### 5. Interrupt System

#### VBL Interrupt Timing
```
Triggers at cycle 0 of scan line 192, NOT end of line 191

Clear by:
- Reading $C019 (IIe)
- Writing $C047 (IIgs)
```

#### ROM Interrupt Dispatch / Polling Order (IIgs) *(UNVERIFIED — simplified)*

> This is the order in which the ROM interrupt handler polls interrupt sources,
> not a hardware priority-encoder ranking (IIgs IRQ sources share one level-sensitive
> line into the CPU, so the firmware decides who is serviced first). The list is
> simplified — see the Apple IIgs Hardware Reference (1987) for the authoritative
> interrupt source/mask register layout — and has not been verified against ROM
> disassembly here.

```
1. VBL interrupt (first polled)
2. Scan line interrupt
3. 1-second interrupt
4. Quarter-second interrupt
5. Keyboard interrupt
6. ADB interrupt
7. Slot interrupts (1-7, last polled)
```

---

## Cycle-Accurate Implementation Checklist (emulator/FPGA)

### Essential for Compatibility
- [ ] Exact CPU cycle counts
- [ ] VBL timing (line 192, cycle 0)
- [ ] Language card double-read sequence
- [ ] Soft switch timing delays
- [ ] ADB 100µs bit timing

### Important for Most Software
- [ ] Floating bus behavior
- [ ] Stack wrap in emulation mode
- [ ] Block move interrupt handling
- [ ] Mixed mode line boundaries

---

## Known Problematic Software

*Illustrative, compatibility-sensitive titles; the specific timing figures are approximate
and UNVERIFIED — treat as a starting point for test-case selection, not as measured facts.*

| Title | Dependency | Notes |
|-------|------------|-------|
| Prince of Persia | Exact VBL timing | Frame-perfect animation |
| Arkanoid | Paddle timing | 558 µs timing loop |
| Wolfenstein 3D | Fast memory | Needs full-speed RAM |

---

## References

- WDC W65C816S datasheet (Western Design Center) — CPU opcode / edge-case behavior (WDM, STP, WAI, stack)
- Apple IIgs Hardware Reference (1987)
- Programming the 65816 (Eyes & Lichty)
- Understanding the Apple IIe (Sather)
