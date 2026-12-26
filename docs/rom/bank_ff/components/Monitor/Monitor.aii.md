# Monitor.aii -- Top-Level Orchestrator for Apple IIGS Monitor ROM

| Property | Value |
|----------|-------|
| Component | Monitor.aii -- Top-Level Orchestrator for Apple IIGS Monitor ROM |
| Location | Bank $FF |
| Address Range | $FF7600 - $FFBFFF |
| Size | 18,944 bytes |


## Purpose

`Monitor.aii` is the master assembly source file for the Apple IIGS Monitor firmware
module. It defines the `MONITOR PROC` at `ORG $FF7600`, assembles the complete Monitor
ROM image by INCLUDEing 18 component source files in the correct order, and uses `FillTo`
directives to position each component at its required ROM address. The final two bytes
at `$FF/FFFE-FFFF` are assembled as a separate `LASTWORD PROC` due to an AsmIIGS
limitation with the 24-bit program counter wrapping.

## Key Routines

| Symbol | Address/Role | Description |
|--------|-------------|-------------|
| `MONITOR` | `PROC ORG $FF7600` | Main ROM procedure block spanning $FF7600-$FFF7FF |
| `Rel~Org` | label at $FF7600 | Relative origin label used by included files for offset calculations |
| `Bnk~Org` | `EQU $7600` | Base origin for relative address computations within the module |
| `LASTWORD` | `PROC ORG 0` | Separate 2-byte PROC holding the BRK/IRQ vector ($C074) |

## Data Structures

| Name | Value | Description |
|------|-------|-------------|
| `IS512` | 0 | Conditional: 0 = 128K ROM layout, 1 = 64K ROM layout |
| `OPTION4` | 0 | Conditional: 0 = Rev.D ROM, 1 = Option4 ROM variant |
| `SETPASSWD` | 0 | Conditional: 0/1 = without/with password-setting in Control Panel |
| `$FFFFFE-FFFF` | `DC.W $C074` | 65816 BRK/IRQ vector pointing to interrupt ROM entry |

## ROM Memory Map (INCLUDE Order and FillTo Layout)

| Address Range | Component | Source File |
|---------------|-----------|-------------|
| $FF7600+ | Monitor dispatcher, mouse, slot arbiter | MON.DISPATCHER, MOUSE.MISC, SLOT.ARBITER |
| $FF7B70 | Copyright strings and ID vectors | COPYRIGHT.VCTRS |
| $FF7B70+ | Control Panel, misc monitor, disassembler | KEYMICRO.CP.RESET, CP.TABLES, CP.MAIN, MISC.MON, DISASM.MINIASM |
| $FF7B70+ | 80-col wrappers, debug, battery RAM | BFUNC.80COL, DEBUG, BRAM.INTR071 |
| $FFC300 | Slot 3 firmware (80-column card) | C3XXCODE |
| $FFC400 | Slot 4 firmware (mouse card) | C4XXCODE |
| $FFC800-$CFFF | Shared expansion ROM (slot 3) | SLOT3.C8.CF |
| $FFCFFE | Two zero bytes (firmware protocol) | inline DC.W 0 |
| $FFF800 | AUTOSTART ROM (reset, I/O, monitor entry) | AUTOSTART |
| $FFFFFE | BRK/IRQ vector | LASTWORD PROC |

## Architecture Notes

### Assembler Configuration
- The `MACHINE M65816` directive sets 65816 processor mode; `LONGA OFF` / `LONGI OFF`
  configure 8-bit accumulator and index register widths (emulation-compatible).
- `MSB ON` causes string literals to have high bit set, which is required for Apple II
  text display (bit 7 = normal character attribute).
- `PRINT NOGEN` suppresses macro expansion in listings; `PRINT push/pop` saves and
  restores the print state around equate file includes (which set their own PRINT modes).

### ROM Structure
- The `WITH CP_MsgEquates` directive activates the Control Panel message equates scope
  for all included files within the MONITOR PROC.
- The `FillTo` macro pads the output with fill bytes to align each component at its
  required ROM address. Key alignment points: $7B70 (copyright), $C300 (slot 3),
  $C800 (shared ROM), $CFFE (end marker), $F800 (AUTOSTART).
- The gap from $D000-$F7FF represents the space reserved for AppleSoft BASIC's 10K ROM
  (assembled in a separate firmware segment by BuildFFROM).
- The two zero bytes at $FFCFFE are required by the Apple II peripheral card firmware
  protocol to mark the end of the shared $C800 expansion ROM space.

### LASTWORD Workaround
- `LASTWORD` must be a separate PROC at `ORG 0` because AsmIIGS cannot generate output
  at addresses $FFFFFE-$FFFFFF within the same PROC without wrapping the 24-bit program
  counter and corrupting the output file. The linker places this 2-byte segment at
  $FFFFFE independently of the main MONITOR segment.
- The $C074 vector points to the interrupt ROM's BRK/IRQ entry point. In emulation mode,
  the 65816 reads the IRQ vector from $FFFE in the current program bank.

## Build Process Integration

1. `AsmIIgs` assembles this file (which INCLUDEs all 18 sources) into `monitor.obj`
   containing two named PROCs: MONITOR and LASTWORD.
2. `LinkIIgs` links MONITOR at `$FF7600` and LASTWORD at `$FFFFFE`.
3. `MakeBinIIgs` converts the linked output to a flat binary ROM image.
4. The binary is copied to `::bin:Monitor.bin` for use by `BuildFFROM`, which
   concatenates all ROM segments into the full Apple IIGS ROM image.

See `Monitor.make` for the complete build recipe.

## Cross-References

- **Firmware.MACROS.aii** (parent dir) -- Shared macro definitions (FillTo, etc.)
- **Firmware.Equates.aii** (parent dir) -- Hardware registers, zero-page locations, bank $E1 variables
- **CP.EQUATES.aii** -- Control Panel message equates and constants
- **MOUSE.VAR.aii** -- Mouse screen hole addresses, mode byte definitions
- **Monitor.make** -- MPW build script that drives the assemble/link/convert pipeline
- **BuildFFROM** (parent dir) -- Master ROM image builder that consumes Monitor.bin