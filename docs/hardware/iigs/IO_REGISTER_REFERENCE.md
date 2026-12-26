# Apple IIgs I/O Register Reference

> **Source**: Imported from an external Apple II FPGA/emulator ROM-documentation project
> **Verification Status**: PARTIALLY VERIFIED against published Apple IIgs hardware references
> **Notes**: Register definitions at $C020-$C03F are cross-checked against the Apple IIGS
> Hardware Reference. The keyboard data/strobe registers ($C000 / $C010), the soft-switch
> pairs at $C000-$C00F, and STATEREG ($C068) match standard Apple II / IIgs documentation —
> these are the registers that carry the per-register VERIFIED stamps below. Use with
> caution - always confirm critical values against the published Apple IIGS Hardware
> Reference before relying on them.

## Document Information
- **Revision**: 1.0 (imported 2026-02-01) — revision of this hardware-behavior reference; not the Rosetta toolchain release version
- **Scope**: Complete I/O register map for FPGA/emulator implementation
- **Original Target**: ROM3, but largely applicable to ROM4

---

## Table of Contents
1. [I/O Address Space Overview](#1-io-address-space-overview)
2. [Keyboard and Strobe ($C000-$C01F)](#2-keyboard-and-strobe-c000-c01f)
3. [Display and ADB ($C020-$C02F)](#3-display-and-adb-c020-c02f)
4. [Sound and System Control ($C030-$C03F)](#4-sound-and-system-control-c030-c03f)
5. [Interrupt Control ($C040-$C04F)](#5-interrupt-control-c040-c04f)
6. [Video Mode Switches ($C050-$C05F)](#6-video-mode-switches-c050-c05f)
7. [Input Devices ($C060-$C06F)](#7-input-devices-c060-c06f)
8. [Quick Reference Tables](#8-quick-reference-tables)

---

## 1. I/O Address Space Overview

### Memory Map

```
I/O Space: $C000-$CFFF (4KB)

$C000-$C07F: Soft Switches and Registers (128 bytes)
$C080-$C0FF: Device Select / Slot I/O (128 bytes)
$C100-$C7FF: Slot ROM (7 x 256 bytes)
$C800-$CFFF: Expansion ROM (2KB, banked)
```

---

## 2. Keyboard and Strobe ($C000-$C01F)

### $C000 - KEYBOARD / KBD
**VERIFIED** against Apple IIGS Hardware Reference

```
Read: Keyboard Data
Bit 7: 1 = Key has been pressed (needs clearing)
Bits 0-6: ASCII code of last key pressed
```

### $C000-$C00F - Soft Switch Pairs

| Address | Write Effect |
|---------|--------------|
| $C000 | 80STORE off |
| $C001 | 80STORE on |
| $C002 | RAMRD main |
| $C003 | RAMRD aux |
| $C004 | RAMWRT main |
| $C005 | RAMWRT aux |
| $C006 | INTCXROM off (slot ROM) |
| $C007 | INTCXROM on (internal ROM) |
| $C008 | ALTZP off (main ZP) |
| $C009 | ALTZP on (aux ZP) |
| $C00A | SLOTC3ROM off (internal) |
| $C00B | SLOTC3ROM on (slot) |
| $C00C | 80COL off (40 columns) |
| $C00D | 80COL on (80 columns) |
| $C00E | ALTCHAR off (primary) |
| $C00F | ALTCHAR on (alternate) |

### $C010 - KBDSTRB
**VERIFIED** against Apple IIGS Hardware Reference

Any access clears keyboard strobe (bit 7 of $C000).

### $C011-$C01F - Status Reads

| Address | Name | Bit 7 = 1 means |
|---------|------|-----------------|
| $C019 | RDVBL | 1 = in VBL (IIgs polarity). Note: this is the opposite sense from the Apple IIe, whose $C019 (RDVBLBAR) reads bit 7 = 0 during VBL. |

---

## 3. Display and ADB ($C020-$C02F)

### $C022 - TBCOLOR (Text Colors)
**VERIFIED** against Apple IIGS Hardware Reference

```
Read/Write: Text Foreground/Background Colors
Bits 7-4: Text/Foreground color (0-15)
Bits 3-0: Background color (0-15)

Default: $F0 (White on Black)
IIgs classic: $F6 (White on Blue)
```

### $C029 - NEWVIDEO
**VERIFIED** against Apple IIGS Hardware Reference

```
Read/Write: IIgs Video Mode Register
Bit 7: Super Hi-Res enable (1=SHR, 0=Apple II modes)
Bit 6: Linearize Super Hi-Res screen memory
Bit 5: Double Hi-Res color mode (0=color, 1=B/W)
Bits 4-1: Reserved (MUST be written as 0)
Bit 0: Bank latch inhibit
```

---

## 4. Sound and System Control ($C030-$C03F)

### $C030 - SPKR (Speaker Toggle)
**VERIFIED** against Apple IIGS Hardware Reference

Any access toggles speaker output.

### $C035 - SHADOW
**VERIFIED** against Apple IIGS Hardware Reference

```
Read/Write: Shadow Register (Memory Shadowing Control)
Bit 7: Must write 0
Bit 6: 1 = Inhibit I/O and language card shadow
Bit 5: 1 = Inhibit text page 2 shadow (CYA chip only)
Bit 4: 1 = Inhibit aux hi-res page shadow
Bit 3: 1 = Inhibit Super Hi-Res (32KB) shadow
Bit 2: 1 = Inhibit hi-res page 2 shadow
Bit 1: 1 = Inhibit hi-res page 1 shadow
Bit 0: 1 = Inhibit text pages shadow

Bit = 1: Shadowing DISABLED
Bit = 0: Shadowing ENABLED
```

### $C036 - CYAREG / SPEED
**VERIFIED** against Apple IIGS Hardware Reference

```
Read/Write: Speed and System Configuration
Bit 7: CPU Speed (1=fast 2.8MHz, 0=slow 1MHz)
Bit 6: Power-on/reset detect (read-only)
Bit 5: Must be 0
Bit 4: Shadow in all RAM banks enable
Bits 3-0: Slot 4-7 disk motor detect (read-only)
```

### $C03C - SOUNDCTL
**VERIFIED** against Apple IIGS Hardware Reference

```
Read/Write: Sound GLU Control Register
Bit 7: Busy flag (read-only)
Bit 6: DOC/RAM access (0=DOC, 1=RAM)
Bit 5: Auto-increment address pointer
Bit 4: Must be 0
Bits 3-0: Volume DAC ($0=OFF, $F=full)
```

---

## 5. Interrupt Control ($C040-$C04F)

### $C041 - INTEN (Mega II Interrupt Enable)

```
Read/Write: Mega II Interrupt Enable Register
Bit 4: Enable 1/4 second interrupts
Bit 3: Enable VBL interrupts
Bit 2: Enable mouse switch interrupts
Bit 1: Enable mouse movement interrupts
Bit 0: Enable Mega II mouse operation
```

### $C046 - INTFLAG

```
Read: Mega II Interrupt Status Flags
Bit 7: Mouse button current state
Bit 6: Mouse button last read state
Bit 5: AN3 status
Bit 4: Quarter-second int pending
Bit 3: VBL int pending
Bit 2: Mouse switch int pending
Bit 1: Mouse movement int pending
Bit 0: System IRQ line asserted
```

---

## 6. Video Mode Switches ($C050-$C05F)

Paired soft switches - any access activates:

| Off | On | Function |
|-----|-----|----------|
| $C050 | $C051 | Graphics / Text |
| $C052 | $C053 | Full / Mixed |
| $C054 | $C055 | Page 1 / Page 2 |
| $C056 | $C057 | Lo-Res / Hi-Res |
| $C05F | $C05E | Double Hi-Res Off / On |

> **Note — inverted sense:** The double-hi-res pair runs opposite to the
> $C050-$C057 switches. Accessing **$C05E** (AN3 clear) *enables* double hi-res;
> **$C05F** (AN3 set) *disables* it. This requires IOUDIS active (the IIgs default);
> with IOUDIS off, $C05E/$C05F instead control Annunciator 3.

---

## 7. Input Devices ($C060-$C06F)

### $C068 - STATEREG
**VERIFIED** against Apple IIGS Hardware Reference

```
Read/Write: State Register (IIgs)
Bit 7: ALTZP status
Bit 6: PAGE2 status
Bit 5: RAMRD status
Bit 4: RAMWRT status
Bit 3: RDROM status (0=RAM, 1=ROM)
Bit 2: LCBNK2 status (0=bank 0, 1=bank 1)
Bit 1: ROMBANK status
Bit 0: INTCXROM status
```

---

## 8. Quick Reference Tables

### Verified Read/Write Registers

| Address | Name | Verified |
|---------|------|----------|
| $C022 | TBCOLOR | YES |
| $C029 | NEWVIDEO | YES |
| $C035 | SHADOW | YES |
| $C036 | CYAREG | YES |
| $C03C | SOUNDCTL | YES |
| $C068 | STATEREG | YES |

### Soft Switch Summary

```
$C000-$C00F: Memory soft switches
$C010-$C01F: Strobe clears and status
$C020-$C02F: Display and ADB registers
$C030-$C03F: Sound and system control
$C040-$C04F: Interrupt control
$C050-$C05F: Video mode switches
$C060-$C06F: Input device status
$C070-$C07F: Paddle and misc
$C080-$C08F: Language Card banking
$C090-$C0FF: Slot device I/O
```

---

## Related Documentation

- [INDEX.md](INDEX.md) — IIgs hardware-reference index and verification status
- [UNDOCUMENTED_FEATURES.md](UNDOCUMENTED_FEATURES.md) — hardware quirks, 65816 CPU edge cases, and video timing
- [GS Memory Map](../../reference/GS%20Memory%20Map.md) — system memory layout

---

## References

- Apple IIGS Hardware Reference (Addison-Wesley, 1987) — authoritative register / soft-switch definitions
- Apple IIgs Firmware Reference (Addison-Wesley, 1987)
- Understanding the Apple IIe, Jim Sather (Quality Software, 1985) — soft-switch and video-timing detail
