# GW28R8128 ROM Replacement Board

## Overview

| Property | Value |
|----------|-------|
| Product | GW28R8128 |
| Designer | Garrett's Workshop |
| Type | Flash ROM replacement board |
| Replaces | Toshiba TC531000-class 1 Mbit (128 KB) 28-pin mask ROM |
| Target | Apple IIGS system ROM socket (and other 1980s Apple systems using the same part) |
| Status | Recommended distribution platform |

## Purpose

The GW28R8128 is a drop-in flash replacement for the 1 Mbit (128 KB) 28-pin mask
ROM (the Toshiba TC531000 and pin-compatible parts) that 1980s Apple systems —
including the Apple IIGS — used for their system ROM. It swaps the original masked
part for a reprogrammable parallel flash, letting you install a rebuilt or modified
ROM image in place of the factory ROM.

Because each board carries a **single 1 Mbit (128 KB) flash**, it is a 1:1 stand-in
for **one** original ROM chip:

- A **128 KB ROM 01** occupies one board (one flash).
- A **256 KB ROM 3** — which shipped as two masked parts on the real machine
  (341-0728 for banks $FC/$FD and 341-0748 for banks $FF/$FE) — uses **two** boards.

It is the most accessible option currently available for getting a custom or rebuilt
IIGS ROM onto real hardware. In this repository, `romiigs-cli deploy` produces the
per-chip 128 KB binaries this board expects (see [Programming](#programming)).

## Hardware Specifications

| Specification | Value |
|---------------|-------|
| Flash device | 1 Mbit (128K × 8) parallel flash, e.g. SST39SF010 (SST / Microchip) |
| Capacity per board | 128 KB (one original mask-ROM equivalent) |
| Footprint | 28-pin mask-ROM footprint (Toshiba TC531000 pinout) |
| Form factor | PCB adapter carrying the flash in the 28-pin ROM footprint |
| Programmable | Yes, with a standard parallel-flash programmer |

> Note: the physical reprogramming procedure (whether the flash is socketed or must
> be desoldered) is board-specific; consult the GW28R8128 documentation. The board's
> capacity is one 128 KB device — it is **not** a single 512 KB flash, and it does
> not hold multiple ROM versions on one board.

## ROM Compatibility

Each board equals one 128 KB flash. Larger IIGS ROMs are cut on 128 KB (`0x20000`)
boundaries into one image per board, matching how the original machine partitioned
its mask ROMs.

| ROM Version | Size | Chips / Boards | Notes |
|-------------|------|----------------|-------|
| ROM 01 | 128 KB | 1 | Original IIGS ROM (banks $FE, $FF) |
| ROM 03 | 256 KB | 2 | ROM 3 machine; two mask ROMs (341-0728 = $FC/$FD, 341-0748 = $FF/$FE) |
| ROM 04 | 256 KB | 2 | Prototype ROM 4; never a production release |
| Custom ROM | N × 128 KB | size / 128 KB | Must be an exact multiple of 128 KB (`0x20000`), cut on `0x20000` boundaries — one board per 128 KB; a non-multiple size is rejected |

> **256 KB chip-2 byte order (open hardware question):** which byte order a given
> two-socket ROM 3 board expects for the upper chip is decode-dependent. `romiigs`
> defaults to `native` (banks $FF then $FE, reproducing the historical 341-0748
> byte-for-byte; the reset vector $FA62 lands at chip-2 offset `0x0FFFC`); a
> `canonical` order (flat $FE,$FF) is available for boards that decode the upper
> banks contiguously. Confirm against the target board before burning.

## Project Integration

### Distribution Path

```
┌─────────────────────────────────────────────────────────────┐
│                    IIGS ROM Source Code                      │
│                 (user-supplied ROM sources)                  │
└─────────────────────────┬───────────────────────────────────┘
                          │
                          ▼
┌─────────────────────────────────────────────────────────────┐
│                    Build / Reassembly                        │
│              asmiigs → linkiigs → ROM binary                 │
└─────────────────────────┬───────────────────────────────────┘
                          │
                          ▼
┌─────────────────────────────────────────────────────────────┐
│              Contiguous ROM Image (FC/FD/FE/FF)              │
│                 (128 KB, 256 KB, or N × 128 KB)             │
└─────────────────────────┬───────────────────────────────────┘
                          │
                          ▼
┌─────────────────────────────────────────────────────────────┐
│                  romiigs-cli deploy (split)                  │
│        per-chip 128 KB .bin images + JSON manifest          │
└─────────────────────────┬───────────────────────────────────┘
                          │
                          ▼
┌─────────────────────────────────────────────────────────────┐
│                    Flash Programmer                          │
│         (TL866II Plus, XGecu T56, or similar)               │
└─────────────────────────┬───────────────────────────────────┘
                          │
                          ▼
┌─────────────────────────────────────────────────────────────┐
│              GW28R8128 Board(s) — one per 128 KB            │
└─────────────────────────┬───────────────────────────────────┘
                          │
                          ▼
┌─────────────────────────────────────────────────────────────┐
│                    Apple IIGS                                │
│                 ROM Socket Installation                      │
└─────────────────────────────────────────────────────────────┘
```

### Source Location

The GW28R8128 design files are published by Garrett's Workshop
([github.com/garrettsworkshop/GW28R8128](https://github.com/garrettsworkshop/GW28R8128)):

```
GW28R8128/
├── GW28R8128.kicad_pcb      # PCB layout
├── GW28R8128.kicad_sch      # Schematic
├── GW28R8128.kicad_pro      # KiCad project
├── Documentation/           # PDFs and manuals
├── gerber/                  # Manufacturing files
├── ROMs/                    # Reference ROM images
├── Makefile                 # Build automation
└── LICENSE                  # CC BY-NC-SA 4.0 / CC BY-SA 4.0
```

## Licensing

The GW28R8128 hardware design is released by Garrett's Workshop under its own dual
license (see the board's `LICENSE` file). These terms apply to the board design, not
to this toolchain repository:

| License Option | Conditions |
|----------------|------------|
| CC BY-NC-SA 4.0 | Non-commercial use, attribution required |
| CC BY-SA 4.0 | Commercial use allowed if all Garrett's Workshop trademarks are removed |

Garrett's Workshop publishes the design as open source and explicitly encourages
others to build, sell, and compete with their own clones.

## Advantages

1. **Accessible** — open source design; can be manufactured, purchased, or cloned.
2. **Faithful** — one 128 KB flash is a 1:1 stand-in for one original mask ROM, so
   rebuilt images map onto the board exactly as the factory ROM was partitioned.
3. **Reprogrammable** — parallel flash allows updates and experimentation.
4. **Drop-in** — direct replacement for the original 28-pin ROM footprint.
5. **Documented** — includes schematics, PCB, gerbers, and manufacturing files.

## Usage Scenarios

### Scenario 1: Stock ROM Replacement
Install a verified copy of ROM 01 (one board) or ROM 03 (two boards) for machines
with failed or missing original ROMs.

### Scenario 2: ROM 0 → ROM 1 Upgrade
Program a ROM 01 image to upgrade an early ROM 0 IIGS to ROM 01 — the board's
original documented use case.

### Scenario 3: Custom ROM Development
Program rebuilt ROMs from source for testing and validation on real hardware.

### Scenario 4: Enhanced ROM Distribution
Distribute community-built ROMs with bug fixes or enhancements as per-chip images.

## Programming

The in-repository path from a finished ROM image to burnable artifacts is
`romiigs-cli deploy` (`romiigs-deploy`): it splits a contiguous FC/FD/FE/FF image into
per-chip 128 KB binaries (`<stem>.chipN.bin`) plus a JSON manifest, running
structural self-asserts on each chip (length `0x20000` and a valid reset vector
`$FA00–$FFFF` on the reset-bearing chip).

### End-to-End Steps

1. Build (or obtain) a contiguous IIGS ROM image (`asmiigs` → `linkiigs`, or a
   verified dump).
2. Run `romiigs-cli deploy <image>` to emit one 128 KB `.bin` per board plus the manifest.
3. Burn each chip image to an SST39SF010-class 1 Mbit flash with a parallel-flash
   programmer; verify after writing.
4. Mount each programmed flash on its GW28R8128 board.
5. Install the board(s) in the IIGS ROM socket(s), noting pin-1 orientation.

### Recommended Programmers

| Programmer | Notes |
|------------|-------|
| TL866II Plus | Common, affordable, well-supported |
| XGecu T56 | Professional grade, wide chip support |
| GQ-4X | High reliability |

### Flash Device Compatibility

The board accepts a standard 1 Mbit (128K × 8) parallel flash:

- SST39SF010 / SST39SF010A (SST / Microchip)
- Am29F010 or a pin-compatible 1 Mbit part

> Note: the original board specifies a 1 Mbit (128 KB) device. Do **not** substitute
> a 4 Mbit part (e.g. SST39SF040) expecting one board to hold multiple ROM versions —
> capacity and the ROM footprint do not support it.

## Installation

### Prerequisites
- Apple IIGS (any revision)
- GW28R8128 board(s) with programmed flash
- Basic electronics tools

### Steps
1. Power off and unplug the Apple IIGS.
2. Open the case and locate the ROM socket(s).
3. Carefully remove the original ROM chip(s), if present.
4. Align each GW28R8128 board with its socket (note pin-1 orientation).
5. Press the board firmly into the socket.
6. Reassemble and test.

### Verification
After installation, the IIGS should:
- Display the correct ROM version at startup.
- Pass self-test diagnostics.
- Boot GS/OS normally.

## Related Documentation

- [ROM Source & Build Reference](../rom/MASTER_INDEX.md) — ROM bank layout, components, and build process
- [Apple IIGS I/O Register Reference](iigs/IO_REGISTER_REFERENCE.md) — soft-switch and I/O register map
- [Apple IIGS Undocumented Features](iigs/UNDOCUMENTED_FEATURES.md) — period-hardware behavior notes

## External Resources

- [Garrett's Workshop](https://www.garrettsworkshop.com/) — original designer
- [GW28R8128 design files (GitHub)](https://github.com/garrettsworkshop/GW28R8128) — KiCad, gerbers, docs
- [KiCad](https://www.kicad.org/) — PCB design software for viewing/modifying

---

*Documentation Version: 1.0*
*Status: Current recommended hardware platform*
