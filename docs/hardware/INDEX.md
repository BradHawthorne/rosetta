# Hardware Documentation Index

## Overview

This directory collects hardware reference material for the Apple IIGS. It covers two
distinct concerns:

1. **Apple IIGS hardware reference** (`iigs/`) — the machine's I/O register map, soft
   switches, and undocumented hardware behaviors. This is the substrate an assembler,
   disassembler, or emulator needs in order to reason about IIGS code correctly.
2. **ROM distribution hardware** — third-party flash ROM replacement boards that carry a
   custom ROM image produced by this toolchain (`asmiigs` + `linkiigs`) into a real Apple
   IIGS.

The Rosetta toolchain itself is software; the boards documented below are independent
third-party products, described here only to explain the build-to-hardware deployment path.
None of this material requires custom or accelerator hardware — every board and register
below concerns a stock Apple IIGS.

## Contents

| Document | Scope | Status |
|----------|-------|--------|
| [iigs/INDEX.md](iigs/INDEX.md) | Apple IIGS hardware reference (I/O registers, undocumented features) | Core registers corroborated against published Apple hardware references |
| [GW28R8128_ROM_BOARD.md](GW28R8128_ROM_BOARD.md) | Garrett's Workshop flash ROM replacement board | Third-party product; recommended distribution platform |

## Apple IIGS Hardware Reference

The [`iigs/`](iigs/INDEX.md) subdirectory documents the machine itself:

- [IO_REGISTER_REFERENCE.md](iigs/IO_REGISTER_REFERENCE.md) — I/O register map
  ($C000–$CFFF), soft-switch pairs, and control registers. The core ranges ($C020–$C03F,
  the $C000–$C00F soft switches, and STATEREG at $C068) are **corroborated** against the
  published *Apple IIGS Hardware Reference* (Addison-Wesley, 1987) and *Understanding the
  Apple IIe* (Sather); timing specifications and some edge-case behaviors are flagged as
  **needing hardware confirmation**.
- [UNDOCUMENTED_FEATURES.md](iigs/UNDOCUMENTED_FEATURES.md) — hardware quirks and edge
  cases, several of which are still pending validation on real silicon.

These are period-hardware facts about the stock Apple IIGS and apply to any unmodified
machine.

## ROM Distribution Hardware

To deploy a custom ROM image onto a real IIGS, the flash-ROM replacement board below is the
recommended path.

### GW28R8128 — Flash ROM Replacement Board

The **Garrett's Workshop GW28R8128** is a widely available, open-source flash board that
drops into the original IIGS ROM socket.

| Property | Value |
|----------|-------|
| Flash size | 128 KB (1 Mbit) per board (SST39SF010-class parallel flash) |
| Package | SST39SF010-class 1 Mbit (128K × 8) parallel flash on a PCB adapter in the 28-pin mask-ROM footprint |
| ROM support | ROM 01, 03, and custom images |
| Design license | CC BY-NC-SA 4.0 (board design, Garrett's Workshop) |

- **128 KB per board** — one original mask-ROM equivalent; ROM 03 and larger custom images span multiple boards (one per 128 KB).
- **Open-source design** — KiCad sources and gerbers are published for self-manufacture.
- **Drop-in replacement** — fits the original IIGS ROM socket.
- **Reprogrammable** — works with standard parallel-flash programmers.

Full board details, programming steps, and installation notes are in
[GW28R8128_ROM_BOARD.md](GW28R8128_ROM_BOARD.md).

## Distribution Workflow

```
ROM source → asmiigs / linkiigs → ROM binary → flash programmer → GW28R8128 → Apple IIGS
```

The toolchain's ability to reassemble and link a ROM/OS image byte-faithfully is validated
by the project's acceptance tests; the board is simply the carrier that gets the resulting
binary onto real hardware.

## Future Platforms

Space is reserved here for additional deployment options as they are evaluated. These are
**planned/aspirational**, not documented or verified:

- Alternative ROM replacement boards
- FPGA-based IIGS implementations
- Emulator ROM-loading paths

## Related Documentation

- [Apple IIGS ROM Reference](../rom/README.md) — ROM bank layout ($FC–$FF), boot sequence,
  and toolbox/firmware component documentation.
- [Apple IIGS hardware reference](iigs/INDEX.md) — I/O registers and undocumented features.

---

*Documentation Version: 1.1*
