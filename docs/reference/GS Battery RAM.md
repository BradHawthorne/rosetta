# GS Battery RAM

## Overview

The Apple IIgs keeps 256 bytes of battery-backed CMOS RAM (BRAM, also called battery-backed parameter RAM) that survives a power-off. This store holds user preferences, hardware configuration, and small pieces of system state that the machine needs to remember between sessions. This document catalogs the BRAM parameter bytes, with emphasis on the extended locations ($52 and up) that sit beyond the standard control-panel parameter table.

BRAM is where the IIgs remembers, among other things:

- Control-panel choices (display type, RAM-disk size, per-slot firmware configuration)
- Toolbox behavior (menu-blink count, alphabetized desk-accessory lists)
- Networking setup (AppleTalk node numbers, chosen network medium)
- Accessibility state (the CloseView screen magnifier)
- Which operating system to boot (GS/OS versus ProDOS 8)

## Provenance and basis

The facts recorded here — ROM and RAM addresses, tool/type/error/request numbers, version
numbers, release dates, and the names of the Apple engineers who wrote this software — are not
copyrightable, and are set down with honored attribution to their Apple development-era origin
(long-abandoned Apple IIgs system software, ~1986–1993). The wording, structure, and descriptions
throughout are our own.

Numeric addresses and constants that also appear in our own in-tree ROM disassembly tables (under
`docs/rom/bank_*/` and the GS/OS equate tables under `docs/api/gsos/`) are corroborated there and
cited to those tables. Everything else — registry entries, version timelines, engineer rosters, and
descriptive context — is honored historical attribution to Apple's development-era documentation,
re-authored here in our own words rather than recovered from disassembly.

For this page, the clock registers `$C033`/`$C034` and the `$FC`–`$FF` checksum are corroborated by `docs/rom/bank_ff/components/Monitor/BRAM.INTR071.aii.md`; the firmware primitives `fwReadBRAM` (`$03`) and `fwWriteBRAM` (`$04`) by the `misc_tools` `EQUATES.md` firmware-call tables under `docs/rom/bank_fd/` and `docs/rom/bank_fe/`; and the `$E0/0084` Device Dispatcher configuration byte by `docs/api/gsos/OS/DeviceDispatcher/Device.Dispatcher.Src.md`.

## Hardware and Access Path

- **Store**: 256 bytes of battery-backed CMOS RAM, part of the IIgs real-time-clock (RTC) subsystem.
- **Retention**: an on-board 3.6 V lithium cell keeps the RAM alive while the machine is off. This cell is a common failure point on aging IIgs units.
- **Register path**: BRAM is read and written one bit at a time through the clock data register `$C033` (CLOCKDATA — the serial data/address/command latch) and the clock control register `$C034` (CLOCKCTL — transfer control in bits 7-5, border color in bits 3-0). The toolbox calls `ReadBParam` / `WriteBParam` and `ReadBRam` / `WriteBRam` sit on top of this serial protocol, and beneath them the firmware primitives `fwReadBRAM` and `fwWriteBRAM` drive the hardware.
- **Firmware shadow**: at boot the firmware copies the whole 256-byte BRAM image into a shadow buffer at `$E1/02C0` and reads from there for speed. See the [GS Memory Map](<GS Memory Map.md>) for the bank $E1 layout.

> The specific CMOS/clock chip part number is sometimes cited informally in third-party notes (for example, a Dallas SmartWatch-class device). We do not pin down a particular part here — the register-level path through `$C033`/`$C034` is the interface software should target.

## How Parameters Are Numbered

Each entry below is keyed by its **logical** BRAM byte number — the value you pass to `ReadBParam` / `WriteBParam`. On ROM 03 the logical number is not always the physical CMOS address; the firmware remaps it (see [ROM 03 Logical-to-Physical Remapping](#rom-03-logical-to-physical-remapping)). Bit-level fields are given as `bit N = meaning`, counting bit 0 as the least-significant bit.

## Extended Parameter Catalog ($52 and up)

The standard control-panel parameters occupy roughly $00-$51 and are the widely documented base table. The locations catalogued here begin above that range.

### System settings ($54-$5A)

| Logical byte | Name | Meaning |
|---|---|---|
| $54 | Reset RAM | When set, the next Reset performs a full RAM clear / cold boot instead of a warm restart. |
| $55 | Delay To Start | Boot delay, in seconds, before the OS load begins (gives peripherals such as SCSI devices time to become ready). |
| $56 | Acceleration | CPU-speed setting (the 65816 runs at ~2.8 MHz fast or ~1.02 MHz slow; also relevant to accelerator-card behavior). |
| $57 | Maximum Speed | Upper CPU-speed limit, used to cap accelerated systems for timing-sensitive software. |
| $5A | Key Translation | Selects the Event Manager keyboard-translation table (national keyboard layout). Set by the General control panel. |

### $59 — ROM 03 debug desk-accessory autoload

On ROM 03 machines, bit 7 of $59 controls whether two built-in debugging Classic Desk Accessories are installed automatically at boot: the machine-language monitor entry ("Visit Monitor") and a memory inspector ("Memory Peeker"). ROM 01 does not provide this feature.

### $5B — CloseView (screen magnifier)

CloseView is the IIgs accessibility feature that magnifies part of the display into a zoomed viewport for low-vision users (a port of the Macintosh feature). $5B packs its state into one byte:

| Bit(s) | Equate | Meaning |
|---|---|---|
| 0-3 | `cvPowerMask` (`%00001111`) | Magnification power (zoom level); 4 bits allow 0-15, though practical zoom on the 320/640 x 200 screen is modest. |
| 4 | `cvUseKeys` (`%00010000`) | Enable keyboard shortcuts for controlling CloseView (toggle zoom, move the viewport). |
| 5 | `cvMagnify` (`%00100000`) | Magnification is currently active (set) versus normal full-screen view (clear). |
| 6 | `cvInvert` (`%01000000`) | Show the magnified view with inverted colors. |
| 7 | `cvEnabled` (`%10000000`) | Master enable; when clear, CloseView is off regardless of the other bits. |

### $5C, $5D — Unassigned

Both bytes were unallocated as of the last note in the source history. They may have been held in reserve without ever being assigned a purpose.

### $5E — AUG_Param (miscellaneous preferences)

A grab-bag byte for system preferences that did not warrant their own location:

| Bit(s) | Meaning |
|---|---|
| 0 | Set = suppress closed-captioning display (Video Overlay Card). |
| 1 | Standard-time flag: set = standard time; cleared = daylight saving time currently applied. |
| 2 | Auto-DST inhibit: set = do not auto-adjust for daylight saving; cleared = automatic DST adjustment enabled. |
| 3-4 | Menu-item blink count (0-3): how many times a selected menu item flashes. Set by the General control panel. |

### $5F — Toolbox miscellaneous flags (System 6.0)

Introduced with System 6.0 to hold assorted toolbox flags. The top two bits act as an initialization signature.

| Bit(s) | Meaning |
|---|---|
| 7-6 | Initialization signature: must read `10` (binary) if the byte has been initialized; otherwise the system reinitializes it to defaults. |
| 5 | Unassigned / reserved. |
| 4 | Unassigned / reserved. |
| 3 | Suppress AppleTalk configuration-change warning dialogs (allocated for this use as of System 6.0.1). |
| 2 | Set = have `QDStartUp` call `SetIntUse(0)`, disabling interrupt-driven cursor updates (a compatibility lever that can also cause cursor flicker). |
| 1 | Set = suppress the `ShowBootInfo` boot-progress icons drawn during startup. |
| 0 | Set = alphabetize the desk-accessory lists in the Apple menu; clear = leave them in load order. |

**Default value: `$81`** — binary `10000001`, meaning the byte is marked initialized (bits 7-6 = `10`) and DA lists are alphabetized (bit 0 = 1).

### $60 — WaitUntil scaling

A scaling value for the toolbox `WaitUntil` timing call, adjusting timed pauses across different CPU speeds (stock versus accelerated).

### Network and boot configuration

| Logical byte | Name | Meaning |
|---|---|---|
| $61 | Network Medium | Chosen AppleTalk transport: 1 = LocalTalk (SCC serial), 2 = EtherTalk (Ethernet). Set by the Network control panel. |
| $62 | Boot OS | Which OS to boot: 1 = GS/OS, 2 = ProDOS 8. (Attributed to Apple engineer **Mark Day**.) |
| $63-$64 | EtherTalk / network hint (unused) | Allocated 6 Apr 1992 in the note history for EtherTalk; the body note records these as never actually used — originally requested by Mark Day for AppleTalk network-number hints that were not implemented here. The Ethernet hint role later landed at $67-$69. |
| $65 | Hierarchical drag delay | Grace period, in 1/60 s ticks, that the pointer may stray from a hierarchical (sub)menu while moving diagonally before the menu system concludes the pointer has left it. Higher = more forgiving. |
| $66 | Hierarchical pop-up delay | Ticks the pointer must dwell on a hierarchical menu item before its submenu appears, so quick pass-throughs do not trigger it. |
| $67-$68 | Ethernet network hint | 16-bit AppleTalk network-number hint for the Ethernet interface, remembered to speed up network bring-up (avoids a full probe). (Attributed to Apple engineer **Wes Johnson**.) |
| $69 | Ethernet node hint | 8-bit AppleTalk node-number hint for the Ethernet interface; lets the system request its previous node number and usually get it back immediately. (Attributed to **Wes Johnson**.) |
| $80 | AppleTalk Node | The current AppleTalk node number for LocalTalk (SCC port), independent of the Ethernet node hint at $69. |

### $81 — GS/OS disk-cache size

The size GS/OS should allocate for its disk block cache at boot. A larger cache trades application RAM for faster disk access; interpreted by the GS/OS Cache Manager.

### $84 — Device Dispatcher configuration

Read by the GS/OS Device Dispatcher during boot (`dd_boot`): while building its device list the dispatcher reads a ProDOS configuration value from `$E0/0084` (which `docs/api/gsos/OS/DeviceDispatcher/Device.Dispatcher.Src.md` reads as `$E0:$84`). The exact purpose of this byte is undetermined.

### $A1-$B6 — Third-party misuse (treat as unsafe)

At least one third-party application is known to write into this range, which lies outside the normally allocated user-parameter space. Writing arbitrary BRAM locations can corrupt system settings; well-behaved software should confine itself to documented locations reached through the toolbox calls. The offending application was never publicly identified.

### $FC-$FF — Checksum

The final four bytes hold a checksum computed over the rest of BRAM. The firmware validates it at boot; if the check fails (for example, after a dead battery), BRAM is treated as corrupt, reset to factory defaults, and the initial setup screen (display type, RAM-disk size, and so on) is shown. This is why a failed battery makes the IIgs forget every setting and present the setup screen on each power-on.

## ROM 03 Logical-to-Physical Remapping

ROM 03 reorganized the physical CMOS layout relative to ROM 01's simpler direct mapping, so it translates logical byte numbers (used by `ReadBParam` / `WriteBParam`) to physical addresses through a remapping table. The relevant portion:

| Logical | Physical | Parameter |
|---|---|---|
| $52 | $32 | Disk Eject 1 (auto-eject behavior, drive 1) |
| $53 | $33 | Disk Eject 2 (auto-eject behavior, drive 2) |
| $54 | $38 | Reset RAM at next Reset |
| $55 | $3B | Delay To Start |
| $56 | $3C | Acceleration |
| $57 | $3D | Maximum Speed |
| $58 | $58 | New Slot 1 (ROM 03 slot-1 configuration; no remapping) |

Because ROM 01 and ROM 03 differ here, software should always use the toolbox parameter calls rather than assuming a fixed physical layout.

## Toolbox and Firmware Calls

All four access calls belong to the Miscellaneous Tool Set (tool set `$03`):

| Call | Selector | Access | Notes |
|---|---|---|---|
| `ReadBParam` | `$0C03` | Parameter-level (checksum-safe) | Reads one logical parameter, honoring ROM 03 remapping. |
| `WriteBParam` | `$0B03` | Parameter-level (checksum-safe) | Writes one logical parameter and updates the checksum. |
| `ReadBRam` | `$0A03` | Raw byte range | Reads a range of raw BRAM bytes. |
| `WriteBRam` | `$0903` | Raw byte range | Writes a range of raw BRAM bytes. |

Underneath the toolbox layer, the ROM exposes the battery-RAM firmware primitives `fwReadBRAM` (`$03`) and `fwWriteBRAM` (`$04`), listed in the `misc_tools` `EQUATES.md` "Firmware Call Numbers" tables (bank $FD and bank $FE). The parameter-level calls are preferred because they update the checksum and apply the ROM 03 remapping automatically.

## Usage Notes and Cautions

1. **Prefer `ReadBParam` / `WriteBParam`.** Poking the `$E1/02C0` shadow buffer directly skips the checksum update and can corrupt BRAM at the next power-off. Use the parameter-level calls for anything checksum-relevant.
2. **Detect initialization via $5F.** If bits 7-6 of $5F do not read `10` (binary), treat the byte as uninitialized and set it to its default ($81).
3. **Dead-battery signature.** A failing battery makes the checksum fail at every boot, so the machine keeps resetting BRAM to defaults and showing the initial setup screen.
4. **Watch for third-party misbehavior.** The $A1-$B6 range is known to be clobbered by non-conforming software; treat those bytes as unsafe and keep your own writes to documented locations.
5. **ROM version differences.** ROM 01 maps logical bytes directly; ROM 03 uses the remapping table above. Going through the toolbox calls keeps code correct on both.

## Version History (development-era notes)

The extended-location catalog descends from Apple II Developer Technical Support notes kept by **Dave Lyons**. The dated milestones:

| Date | Author | Change |
|---|---|---|
| 7 Feb 1991 | Dave Lyons | Initial release. |
| 22 Feb 1992 | Dave Lyons | Documented $5F bits 1 and 2. |
| 6 Apr 1992 | Dave Lyons | Allocated $63-$64 for EtherTalk. |
| 4 Jun 1992 | Dave Lyons | Allocated $65 for hierarchical-menu drag delay. |
| 8 Jun 1992 | Dave Lyons | Allocated $66 for delay-until-hierarchical-pop-up. |
| 17 Sep 1992 | Dave Lyons | Added the note on location $84. |
| 21 Oct 1992 | Dave Lyons | Corrected $61; reserved bit 3 in $5F. |
| 12 Feb 1993 | Dave Lyons | Final documented update. |

Additional engineer attributions: **Mark Day** ($62 boot-OS selection), **Wes Johnson** ($67-$69 Ethernet network/node hints).

## Background References

Published Apple manuals covering the surrounding material:

- **Apple IIGS Toolbox Reference, Volume 1** — Chapter 14, "Miscellaneous Tool Set": the four battery-RAM calls and the base parameter table for $00-$51 (page 14-12).
- **Apple IIGS Hardware Reference** — the real-time-clock / battery-RAM subsystem.
- **Apple IIGS GS/OS Reference** — the GS/OS-interpreted parameters (boot OS at $62, disk-cache size at $81).

## Related Documentation

- [GS Memory Map](<GS Memory Map.md>) — bank $E1 layout, the `$E1/02C0` BRAM shadow, and the `$C033`/`$C034` clock registers.
- [GSInfo](GSInfo.md) / [GSInfo Reference](GSINFO_REFERENCE.md) — the GSInfo technical-reference set this table belongs to.
