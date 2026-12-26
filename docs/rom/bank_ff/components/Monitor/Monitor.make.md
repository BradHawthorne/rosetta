# Monitor.make -- MPW Build Script for Apple IIGS Monitor ROM

| Property | Value |
|----------|-------|
| Component | Monitor.make -- MPW Build Script for Apple IIGS Monitor ROM |
| Location | Bank $FF |
| Address Range | $FF7600 - $FFBFFF |
| Size | 18,944 bytes |


<!-- ROM_EXPLORER_ANNOTATIONS
{
  "file_type": "build_script",
  "component": "Monitor ROM",
  "build_tool": "MPW Make",
  "assembler": "AsmIIGS",
  "linker": "LinkIIGS",
  "created": "1991-06-13",
  "author": "JOA",
  "source_files": [
    {"file": "Monitor.aii", "role": "orchestrator"},
    {"file": "autostart.aii", "role": "reset/IRQ vectors"},
    {"file": "BFUNC.80COL.aii", "role": "80-column wrappers"},
    {"file": "BRAM.INTR071.aii", "role": "battery RAM"},
    {"file": "C3XXCODE.aii", "role": "slot 3 firmware"},
    {"file": "C4XXCODE.aii", "role": "slot 4 firmware"},
    {"file": "COPYRIGHT.VCTRS.aii", "role": "copyright/ID"},
    {"file": "CP.EQUATES.aii", "role": "control panel equates"},
    {"file": "CP.MAIN.aii", "role": "control panel main"},
    {"file": "CP.TABLES.aii", "role": "control panel tables"},
    {"file": "DEBUG.aii", "role": "debug/trace support"},
    {"file": "DISASM.MINIASM.aii", "role": "disassembler"},
    {"file": "KEYMICRO.CP.RESET.aii", "role": "keyboard micro"},
    {"file": "MISC.MON.aii", "role": "misc utilities"},
    {"file": "MON.DISPATCHER.aii", "role": "function dispatcher"},
    {"file": "MOUSE.MISC.aii", "role": "mouse routines"},
    {"file": "MOUSE.VAR.aii", "role": "mouse variables"},
    {"file": "SLOT.ARBITER.aii", "role": "slot arbitration"},
    {"file": "SLOT3.C8.CF.aii", "role": "expansion ROM"}
  ],
  "segments": [
    {"name": "MONITOR", "org": "0xFF7600", "size": 34304, "output": "Monitor.bin"},
    {"name": "LASTWORD", "org": "0xFFFFFE", "size": 2, "output": "included in Monitor.bin"}
  ],
  "outputs": [
    {"file": "bin/Monitor.bin", "description": "Monitor ROM (~34KB)"}
  ]
}
-->

## Purpose

`Monitor.make` is the MPW (Macintosh Programmer's Workshop) makefile that drives the
complete build pipeline for the Apple IIGS Monitor ROM firmware. It orchestrates three
Apple IIGS-specific tools -- AsmIIGS, LinkIIGS, and MakeBinIIGS -- to transform the
18+ assembly source files into a flat binary ROM image (`Monitor.bin`) suitable for
ROM burning or incorporation into the full Apple IIGS ROM via `BuildFFROM`.

Created June 13, 1991 by JOA. Copyright Apple Computer, Inc. 1991.

## Key Routines

| Build Step | Tool | Input | Output | Description |
|-----------|------|-------|--------|-------------|
| Step 1: Assemble | `AsmIIgs` | Monitor.aii | monitor.obj | Assembles all 18+ INCLUDEd source files into a single object file with two PROCs |
| Step 2: Link | `LinkIIgs` | monitor.obj | monitor.rel | Links MONITOR at $FF7600 and LASTWORD at $FFFFFE |
| Step 3: Convert | `MakeBinIIgs` | monitor.rel | Monitor | Strips OMF headers, produces flat binary image |
| Step 4: Copy | `dup` | Monitor | ::bin:Monitor.bin | Copies binary to build output directory for BuildFFROM |

## Data Structures

### AsmIIGS Flags

| Flag | Purpose |
|------|---------|
| `-font monaco,9` | Set listing font for printed listings |
| `-l` | Generate listing file |
| `-pagesize 74` | Listing page length (74 lines per page) |
| `-h` | Include high-level source in listing |
| `-wt` | Warn on text/string encoding issues |
| `-o monitor.obj` | Output object file name |

### LinkIIGS Segment Addresses

| Segment | Address | Size | Content |
|---------|---------|------|---------|
| `MONITOR` | `$FF7600` | ~34KB | Main ROM code ($FF7600-$FFF7FF+) |
| `LASTWORD` | `$FFFFFE` | 2 bytes | BRK/IRQ vector word ($C074) |

### Dependency List (22 files)

| File | Role |
|------|------|
| monitor.make | This makefile |
| Monitor.aii | Top-level orchestrator |
| ::Firmware.macros.aii | Shared macro definitions (parent directory) |
| ::Firmware.Equates.aii | Shared hardware/system equates (parent directory) |
| autostart.aii | AUTOSTART ROM ($F800+): reset, I/O, monitor entry |
| BFUNC.80COL.aii | 80-column function wrappers |
| BRAM.INTR071.aii | Battery RAM and interrupt $71 handler |
| C3XXCODE.aii | Slot 3 firmware ($C300-$C3FF, 80-col card) |
| C4XXCODE.aii | Slot 4 firmware ($C400-$C4FF, mouse card) |
| COPYRIGHT.VCTRS.aii | Copyright strings and ID vectors |
| CP.EQUATES.aii | Control Panel equates/constants |
| CP.MAIN.aii | Control Panel main logic |
| CP.TABLES.aii | Control Panel data tables |
| DEBUG.aii | Debug/trace/step/breakpoint support |
| DISASM.MINIASM.aii | Disassembler and mini-assembler |
| KEYMICRO.CP.RESET.aii | Keyboard micro interface, CP reset handler |
| MISC.MON.aii | Miscellaneous monitor utilities |
| MON.DISPATCHER.aii | Monitor function dispatcher (40/80-col routing) |
| MOUSE.MISC.aii | Mouse firmware routines |
| MOUSE.VAR.aii | Mouse variable/screen-hole definitions |
| SLOT.ARBITER.aii | Slot arbitration logic |
| SLOT3.C8.CF.aii | Shared expansion ROM ($C800-$CFFF) |

## Architecture Notes

- The makefile uses MPW shell syntax. The `~` character (option-d in MPW) is the line
  continuation character, allowing the dependency list to span multiple lines.
- Any change to ANY listed dependency triggers a full rebuild of the entire Monitor ROM.
  There is no incremental compilation -- the single `AsmIIgs` invocation processes all
  source files via INCLUDEs from `Monitor.aii`.
- The link step places two non-contiguous segments: the main MONITOR block at $FF7600
  and the tiny LASTWORD block at $FFFFFE. LinkIIGS handles the gap between them.
- `MakeBinIIgs` strips the OMF (Object Module Format) headers from the linked output,
  producing a raw binary suitable for direct ROM programming or concatenation.
- The final `dup` command copies the binary to the `::bin:` directory (two levels up),
  where `BuildFFROM` expects to find it when assembling the complete Apple IIGS ROM
  image from all firmware segments.

## Build Pipeline Diagram

```
Monitor.aii ──[AsmIIgs]──> monitor.obj ──[LinkIIgs]──> monitor.rel
                                                           |
                                                    [MakeBinIIgs]
                                                           |
                                                        Monitor
                                                           |
                                                        [dup]
                                                           |
                                                  ::bin:Monitor.bin
                                                           |
                                                     [BuildFFROM]
                                                           |
                                                   Full ROM Image
```

## Cross-References

- **Monitor.aii** -- Top-level orchestrator that INCLUDEs all source files
- **BuildFFROM** (parent dir) -- Concatenates Monitor.bin with other ROM segments
  (Diagnostics, Serial, AppleTalk, SmartPort, 3.5" Driver, Applesoft)
- **Firmware.MACROS.aii** (parent dir) -- Shared macros used during assembly
- **Firmware.Equates.aii** (parent dir) -- System-wide equates consumed during assembly

## Verification

After building, verify outputs:

```bash
# Check file size (should be ~34KB, from $FF7600 to $FFFFFE)
ls -la ../bin/Monitor.bin

# Verify entry point structure
hexdump -C ../bin/Monitor.bin | head -4
# Should contain valid 65816 instructions

# Verify LASTWORD segment (reset/IRQ vector at end)
hexdump -C ../bin/Monitor.bin | tail -1
# Last 2 bytes should be $C0 $74 (points to $74C0)
```

## Troubleshooting

| Error | Cause | Solution |
|-------|-------|----------|
| "Segment overflow" | Code exceeds Monitor space | Optimize code, verify ORG addresses |
| "Symbol undefined" | Missing ENTRY in source | Check MON.DISPATCHER exports |
| "Missing include" | Can't find shared files | Verify Firmware.macros.aii exists |
| "LASTWORD conflict" | Vector collision | Ensure only one LASTWORD segment |

## ROM Integration

The Monitor binary is placed by `BuildFFROM`:

```
overlayiigs bin:Monitor.bin ROM:rom.ff -a $7600
```

This maps to CPU address `$FF7600` through `$FFFFFE` when the ROM is addressed.