# SmartPort.make — SmartPort Firmware Build Script

| Property | Value |
|----------|-------|
| Component | SmartPort.make — SmartPort Firmware Build Script |
| Location | Bank $FF |
| Address Range | $FF5600 - $FF63FF |
| Size | 3,584 bytes |


<!-- ROM_EXPLORER_ANNOTATIONS
{
  "file_type": "build_script",
  "component": "SmartPort",
  "build_tool": "MPW Make",
  "assembler": "AsmIIGS",
  "linker": "LinkIIGS",
  "created": "1991-06-13",
  "author": "JOA",
  "source_files": [
    {"file": "SmartPort.aii", "role": "orchestrator"},
    {"file": "SP.REV.HIST.aii", "role": "revision history"},
    {"file": "equates.aii", "role": "constants"},
    {"file": "C5XXcode.aii", "role": "slot 5 boot"},
    {"file": "C6XXcode.aii", "role": "Disk II boot"},
    {"file": "smartdrvr.aii", "role": "main driver"}
  ],
  "segments": [
    {"name": "C5C6SEG", "org": "0xFFC500", "size": 512, "output": "C5xx.bin"},
    {"name": "SPSEG", "org": "0xFF5600", "size": 3584, "output": "SmartPort.bin"}
  ],
  "outputs": [
    {"file": "bin/C5xx.bin", "description": "Slot 5+6 ROM pages"},
    {"file": "bin/SmartPort.bin", "description": "SmartPort driver body"}
  ]
}
-->

## Purpose

MPW makefile that assembles all SmartPort source files into a multi-segment ROM binary. The build produces two output files for inclusion in the system ROM via BuildFFROM.

## Build Pipeline

```
Source Files                         Tools              Output
────────────                         ─────              ──────
SmartPort.aii ─┐
  SP.REV.HIST.aii ─┤
  equates.aii ─────┤
  C5XXcode.aii ────┼──► AsmIIGS ──► SmartPort.obj
  C6XXcode.aii ────┤                      │
  smartdrvr.aii ───┘                 LinkIIGS ──► SmartPort.rel
::Firmware.macros.aii                                    │
                                                   MakeBinIIgs
                                                         │
                                                    SmartPort
                                                   (multi-seg)
                                                         │
                                              ┌──────────┴──────────┐
                                              ▼                     ▼
                                        SmartPort              SmartPort.2
                                        (C5C6SEG)              (SPSEG)
                                              │                     │
                                           dup                   dup
                                              │                     │
                                              ▼                     ▼
                                    ::bin/C5xx.bin         ::bin/SmartPort.bin
```

## Output Files

| File | Segment | Address Range | Size | Contents |
|------|---------|---------------|------|----------|
| C5xx.bin | C5C6SEG | $C500-$C6FF | 512 bytes | Slot 5+6 peripheral ROM |
| SmartPort.bin | SPSEG | $FF5600-$FF63FF | ~3.5KB | Main driver code |

## Dependencies

All 7 source files plus the shared firmware macros:
1. `SmartPort.make` — this build script
2. `SmartPort.aii` — top-level orchestrator
3. `::Firmware.macros.aii` — DATA8, DATA16, IND8, IND16, etc.
4. `SP.REV.HIST.aii` — revision history (comments only)
5. `equates.aii` — hardware constants, zero-page layout
6. `C5XXcode.aii` — slot 5 boot/entry code
7. `C6XXcode.aii` — slot 6 Disk II boot code
8. `Smartdrvr.aii` — main driver implementation

## Assembler Options

| Flag | Meaning |
|------|---------|
| `{userAOptions}` | User-configurable flags from MPW environment |
| `-h` | Include header/debug info in object file |
| `-wt` | Suppress truncation warnings (long addresses) |
| `-o` | Specify output filename |

## Historical Notes

- Created June 13, 1991 by JOA during the EdAsm-to-AsmIIGS conversion
- The `dup` command is MPW's file copy utility (not Unix `cp`)
- `::bin:` path notation means "sibling directory named bin" in MPW
- Copyright Apple Computer, Inc. 1991

## Verification

```bash
# Check file sizes
ls -la ../bin/C5xx.bin        # Should be 512 bytes (2 slot pages)
ls -la ../bin/SmartPort.bin   # Should be ~3.5KB

# Verify slot page structure
hexdump -C ../bin/C5xx.bin | head -4
# Should show slot 5 identification bytes
```

## ROM Integration

The binaries are placed by `BuildFFROM`:

```
overlayiigs bin:C5xx.bin ROM:rom.ff -a $C500
overlayiigs bin:Smartport.bin ROM:rom.ff -a $5600
```