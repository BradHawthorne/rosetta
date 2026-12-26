# Apple IIgs Hardware Reference Documentation

> **Scope**: Stock Apple IIgs I/O hardware — soft switches; video, sound, and interrupt
> registers; and documented 65816 CPU / memory edge cases. These are public, period-hardware
> facts consumed by the toolchain's assembler, emulator, and disassembler. They describe
> real IIgs silicon only; no custom-hardware or accelerator behavior is documented here.
> **Provenance**: The I/O register map is adapted from an external Apple II FPGA/emulator
> ROM-documentation project; the undocumented-features notes are compiled from published
> 65816 and Apple II hardware references. Both are cross-checked against published period
> references.

## Documents

| Document | Description | Verification |
|----------|-------------|--------------|
| [IO_REGISTER_REFERENCE.md](IO_REGISTER_REFERENCE.md) | I/O register map ($C000-$C0FF soft switches and IIgs registers) | Core registers corroborated; some timing unverified |
| [UNDOCUMENTED_FEATURES.md](UNDOCUMENTED_FEATURES.md) | 65816 CPU quirks and memory/video/sound edge cases | Documented behaviors; several still need hardware confirmation |

## Verification Status

The register and soft-switch definitions are corroborated against the published *Apple IIgs
Hardware Reference* (Addison-Wesley, 1987) and *Understanding the Apple IIe* (Jim Sather).
CPU-behavior notes follow the WDC 65816 datasheet and *Programming the 65816* (Eyes &
Lichty). Some timing figures and undocumented-behavior claims are asserted from those
references but not yet confirmed on real hardware — treat them as documented-not-proven.

### Corroborated against period references
- IIgs display / sound / system registers $C020-$C03F (TBCOLOR $C022, NEWVIDEO $C029,
  SHADOW $C035, CYAREG/SPEED $C036, SOUNDCTL $C03C)
- Apple II soft-switch pairs $C000-$C00F
- STATEREG ($C068) bit definitions

### Still needs hardware confirmation
- Exact cycle / timing specifications
- Undocumented edge-case behaviors
- FPGA / emulator-specific implementation notes

## Usage Notes

1. **Cross-reference** the published Apple IIgs hardware references when precision matters.
2. **Confirm timing-critical behavior** on real hardware or a known-good emulator before
   relying on it.
3. These documents cover stock IIgs hardware only — no custom-hardware, card, or
   accelerator features.

## Related Documentation

- [../../reference/GS Memory Map.md](../../reference/GS%20Memory%20Map.md) — IIgs memory layout
- [../../reference/GS Battery RAM.md](../../reference/GS%20Battery%20RAM.md) — Battery-backed RAM (BRAM) format
- [../GW28R8128_ROM_BOARD.md](../GW28R8128_ROM_BOARD.md) — Flash ROM board for deploying custom IIgs ROMs
