# ATALK.make — AppleTalk Firmware Build Script

| Property | Value |
|----------|-------|
| Component | ATALK.make — AppleTalk Firmware Build Script |
| Location | Bank $FF |
| Address Range | $FF1C06 - $FF1C08 |
| Size | 3 bytes |


<!-- ROM_EXPLORER_ANNOTATIONS
{
  "file_type": "build_script",
  "component": "AppleTalk",
  "build_tool": "MPW Make",
  "assembler": "AsmIIGS",
  "linker": "LinkIIGS",
  "created": "1991-06-13",
  "author": "JOA",
  "source_files": [
    {"file": "Port7.aii", "role": "slot 7 and patch code"}
  ],
  "segments": [
    {"name": "C7SEG", "org": "0xFFC700", "size": 256, "output": "C7xx.bin"},
    {"name": "ATSEG", "org": "0xFF1C06", "size": 3, "output": "ATpatch.bin"}
  ],
  "outputs": [
    {"file": "bin/C7xx.bin", "description": "Slot 7 ROM page"},
    {"file": "bin/ATpatch.bin", "description": "Legacy compatibility patch"}
  ]
}
-->

## Purpose

MPW (Macintosh Programmer's Workshop) makefile that assembles the AppleTalk slot 7 firmware from source and produces two binary segments for inclusion in the system ROM.

## Build Pipeline

```
Source                    Tools              Intermediate         Final
──────                    ─────              ────────────         ─────
Port7.aii ──────────► AsmIIGS ──────► Port7.obj
                          │
::Firmware.macros.aii ────┘                      │
                                            LinkIIGS ──────► Port7.rel
                                                                  │
                                                            MakeBinIIgs
                                                                  │
                                                               ATALK
                                                            (multi-seg)
                                                                  │
                                                    ┌─────────────┼─────────────┐
                                                    ▼                           ▼
                                              ATALK (seg 1)              ATALK.2 (seg 2)
                                                    │                           │
                                                 dup                         dup
                                                    │                           │
                                                    ▼                           ▼
                                          ::bin/C7xx.bin              ::bin/ATpatch.bin
```

## Tool Options

| Option | Meaning |
|--------|---------|
| `{userAOptions}` | User-configurable assembler flags (passed from environment) |
| `-h` | Include header information in object |
| `-wt` | Suppress "long" warnings about truncation |
| `-o` | Specify output filename |

## Output Segments

| File | Segment | ORG | Size | Contents |
|------|---------|-----|------|----------|
| C7xx.bin | C7SEG | $C700 | 256 bytes | Slot 7 peripheral ROM |
| ATpatch.bin | ATSEG | $FF1C06 | 3 bytes | Legacy compatibility JMP |

## Dependencies

The makefile declares three dependencies:
1. `ATALK.make` — itself (rebuild if makefile changes)
2. `::Firmware.macros.aii` — shared macros from parent directory
3. `Port7.aii` — the actual source code

## How Segments Work

The source file contains two `SEG` directives creating two named segments:
- `'C7SEG'` — the slot 7 ROM code
- `'ATSEG'` — the ROM patch

LinkIIGS preserves these as separate segments in the relocatable file. MakeBinIIgs then outputs them as sequential binary chunks. The `dup` command (MPW file copy) extracts each segment file by appending the segment number suffix (`.2`, `.3`, etc.) to the base filename.

## MPW Syntax Reference

| Symbol | Meaning |
|--------|---------|
| `ƒ` (option-f) | Dependency operator — target depends on prerequisites |
| `∂` (option-d) | Line continuation — command continues on next line |
| `{varname}` | Variable expansion — substitutes value of named variable |
| `::` | Parent directory reference (like `../` in Unix) |
| `>` | Output redirection |
| `≈` | Equivalence (alias) operator |

## Key Design Decisions

1. **Two-segment output**: The single source file produces two separate ROM segments because the slot 7 ROM ($C700) and the legacy patch ($FF1C06) are at non-contiguous addresses in the final ROM image.

2. **Segment extraction via suffix**: MakeBinIIgs outputs multi-segment files as `base`, `base.2`, `base.3`, etc. The `dup` command copies each segment to its final destination with a meaningful name.

3. **External macro dependency**: The build explicitly depends on `::Firmware.macros.aii` to ensure rebuild when shared macros change.

4. **Warning suppression**: The `-wt` flag suppresses address truncation warnings that occur when absolute addresses like `$E11022` are used in 16-bit contexts (the linker handles the bank byte separately).

## Historical Notes

- Created June 13, 1991 by JOA (John Arkley) during the EdAsm-to-AsmIIGS conversion
- The `::bin:` path indicates outputs go to a sibling `bin` directory used by BuildFFROM
- Copyright Apple Computer, Inc. 1991

## Verification

After building, verify outputs:

```bash
# Check file sizes
ls -la ../bin/C7xx.bin      # Should be 256 bytes
ls -la ../bin/ATpatch.bin   # Should be 3 bytes (JMP instruction)

# Verify C7xx.bin contains slot identification
hexdump -C ../bin/C7xx.bin | head -1

# ATpatch.bin should be a JMP ($4C) instruction
hexdump -C ../bin/ATpatch.bin
# Expected: 4C xx xx (JMP to AppleTalk init)
```

## ROM Integration

The binaries are placed by `BuildFFROM`:

```
overlayiigs bin:c7xx.bin ROM:rom.ff -a $C700
overlayiigs bin:atpatch.bin ROM:rom.ff -a $1C06
```