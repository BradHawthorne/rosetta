# AD35Driver.make - MPW Makefile

| Property | Value |
|----------|-------|
| Component | AD35Driver.make - MPW Makefile |
| Location | Bank $FF |
| Address Range | $FF3400 - $FF55FF |
| Size | 8,704 bytes |


<!-- ROM_EXPLORER_ANNOTATIONS
{
  "file_type": "build_script",
  "component": "AD 3.5\" Disk Driver",
  "build_tool": "MPW Make",
  "assembler": "AsmIIGS",
  "linker": "LinkIIGS020",
  "created": "1991-06-13",
  "author": "JOA (Joe Abram)",
  "source_files": [
    {"file": "AD35Driver.aii", "role": "master orchestrator"},
    {"file": "equates.aii", "role": "driver constants"},
    {"file": "mainline.aii", "role": "entry point, dispatch"},
    {"file": "subroutines.aii", "role": "utility routines"},
    {"file": "read.aii", "role": "GCR/MFM read"},
    {"file": "write.aii", "role": "GCR/MFM write"},
    {"file": "AD35.REV.HIST.aii", "role": "revision history"}
  ],
  "segment": {
    "name": "AD35DRIVER",
    "org": "0xFF3400",
    "size": 8704
  },
  "output": {
    "file": "bin/AD35Driver.bin",
    "size": 8704,
    "rom_offset": "0x3400"
  }
}
-->

## Purpose

This is the MPW (Macintosh Programmer's Workshop) makefile that builds the Apple IIGS 3.5" floppy disk driver from source into a flat ROM binary image. The output is a raw 8,704-byte binary suitable for burning into the ROM at offset `$3400`.

Created June 13, 1991 by JOA (Joe Abram).

## Build Pipeline

```
 Source Files (.aii)          Tools              Intermediate         Output
 ====================    ===============    ==================    ============

 AD35Driver.aii ------+
 equates.aii ---------+
 mainline.aii --------+---> AsmIIgs ------> AD35Driver.obj
 subroutines.aii -----+                     (OMF relocatable)
 read.aii ------------+                            |
 write.aii -----------+                            |
 AD35.REV.HIST.aii ---+                            v
 ::Firmware.macros.aii                       LinkIIgs020 -------> AD35Driver.rel
 ::Firmware.Equates.aii                      (link/validate)      (OMF linked)
                                                                       |
                                                                       v
                                                                 MakeBinIIgs --> AD35Driver
                                                                 (strip OMF)    (flat binary)
                                                                                     |
                                                                                     v
                                                                 dup ------------> ::bin:
                                                                 (copy)        AD35Driver.bin
                                                                                     |
                                                                                     v
                                                                              +-------------+
                                                                              | BuildFFROM  |
                                                                              | (full ROM   |
                                                                              |  at $3400)  |
                                                                              +-------------+
```

## Build Steps

### Step 1: Assemble

```
AsmIIgs {userAOptions} -h AD35Driver.aii -wt -o AD35Driver.obj
```

| Flag | Meaning |
|------|---------|
| `{userAOptions}` | User-configurable extra options (defines, listing) |
| `-h` | Generate listing header |
| `-wt` | Warning level for type checking on label references |
| `-o` | Output object file (OMF format) |

The assembler processes `AD35Driver.aii` as one translation unit. All `INCLUDE` directives pull in the other `.aii` files, producing a single object with all driver code resolved.

### Step 2: Link

```
LinkIIgs020 AD35Driver.obj -o AD35Driver.rel
```

`LinkIIgs020` is the linker version for 68020-based Macs. Since the driver uses absolute `ORG` (`$FF3400`), the linker primarily validates OMF segment structure. No library resolution is needed -- the driver is entirely self-contained.

### Step 3: Convert to Raw Binary

```
MakeBinIIgs AD35Driver.rel -o AD35Driver
```

Strips OMF headers and segment metadata, producing a flat binary of exactly 8,704 bytes (`$2200`). This is the raw ROM content from `$FF3400` to `$FF55FF`.

### Step 4: Copy to Build Output

```
dup AD35Driver ::bin:AD35Driver.bin
```

Copies the binary to the `::bin:` directory where `BuildFFROM` expects it. The `.bin` extension distinguishes the final image from intermediate files.

## Dependency List

All source files are listed as dependencies. Any change triggers a full rebuild since the master file `INCLUDE`s all others.

| Dependency | Role |
|------------|------|
| `AD35Driver.make` | This makefile (rebuild on flag changes) |
| `AD35Driver.aii` | Master assembly file |
| `::Firmware.macros.aii` | Shared firmware macros |
| `::Firmware.Equates.aii` | System-wide constants |
| `AD35.REV.HIST.aii` | Revision history |
| `equates.aii` | Driver-specific equates |
| `mainline.aii` | Command dispatch, init, seek, format |
| `subroutines.aii` | Utility routines |
| `read.aii` | GCR/MFM read + nibble tables |
| `write.aii` | GCR/MFM write + encode |

## MPW Syntax Notes

- The `option-f` character (ligature) means "depends on"
- The `option-d` character means "continuation of dependency list"
- `dup` is MPW's file copy command (equivalent to Unix `cp`)
- `{userAOptions}` is an MPW shell variable for user-specified assembler flags

## Cross-References

- **AD35driver.aii** - The master source file this makefile builds
- **../BuildFFROM** - ROM image builder that consumes the output binary
- **../bin/** - Output directory for final ROM segment binaries
- **../Firmware.macros.aii** - Shared macro definitions (parent directory)
- **../Firmware.Equates.aii** - Shared firmware equates (parent directory)

## Verification

After building, verify the output:

```bash
# Check file size (should be exactly 8704 bytes = $2200)
ls -la ../bin/AD35Driver.bin

# Verify entry point signature
hexdump -C ../bin/AD35Driver.bin | head -2
# First bytes should be a JMP instruction (4C xx xx)

# Verify driver fits in allocated space
# ROM space: $FF3400-$FF55FF = 8704 bytes
# Output must be <= 8704 bytes
```

## Troubleshooting

| Error | Cause | Solution |
|-------|-------|----------|
| "Segment overflow" | Driver exceeds 8704 bytes | Optimize code or verify ORG address |
| "Missing include" | Can't find Firmware.macros.aii | Check parent directory path (::) |
| "Symbol undefined" | Forward reference issue | Check INCLUDE order in AD35Driver.aii |
| "Invalid timing" | Assembly conditionals wrong | Verify IWM_OR_SWIM define |

## ROM Integration

The driver binary is placed at ROM offset `$3400` by `BuildFFROM`:

```
overlayiigs bin:AD35Driver.bin ROM:rom.ff -a $3400
```

This maps to CPU address `$FF3400` when the ROM is addressed.