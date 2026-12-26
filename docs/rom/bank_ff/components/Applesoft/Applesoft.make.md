# Applesoft Build Script Documentation

| Property | Value |
|----------|-------|
| Component | Applesoft Build Script Documentation |
| Location | Bank $FF |
| Address Range | $FFD000 - $FFFFFF |
| Size | 12,288 bytes |


<!-- ROM_EXPLORER_ANNOTATIONS
{
  "file_type": "build_script",
  "component": "Applesoft BASIC Interpreter",
  "build_tool": "MPW Make",
  "assembler": "AsmIIGS",
  "linker": "LinkIIGS",
  "created": "1991-06-13",
  "author": "JOA",
  "source_files": [
    {"file": "Applesoft.aii", "role": "monolithic interpreter source"}
  ],
  "segments": [
    {"name": "APPLESOFT", "org": "0xFFD000", "size": 12288, "output": "Applesoft.bin"}
  ],
  "outputs": [
    {"file": "bin/Applesoft.bin", "description": "Applesoft BASIC interpreter (12KB)"}
  ]
}
-->

## Purpose

The `Applesoft.make` script builds the **Applesoft BASIC interpreter ROM binary** for the Apple IIGS. Applesoft is the integer BASIC language interpreter that runs in the language card ROM space ($D000–$FFFF) on the Apple IIGS, providing a compatibility mode for running classic Apple II BASIC programs.

This build script is part of the larger firmware build system and produces a relocatable binary that is later assembled into the complete ROM image by the master `BuildFFROM` script.

## Build Pipeline

The script follows a standard 65816 assembly-to-binary compilation pipeline:

```
Applesoft.aii → AsmIIgs → Applesoft.obj → LinkIIgs → Applesoft.rel → MakeBinIIgs → Applesoft → dup → ::bin:Applesoft.bin
```

### Step 1: Assembly (AsmIIgs)
- **Input:** `Applesoft.aii` (single monolithic 65816 source file)
- **Output:** `Applesoft.obj` (assembled object code)
- **Command:** `AsmIIgs {userAOptions} -h Applesoft.aii -wt -o Applesoft.obj`
- **Flags:**
  - `-h`: Include header/equate files (allows referencing external definitions)
  - `-wt`: Suppress warnings about wide (long) addressing in short mode (65816 addressing quirks)
  - `-o`: Specify output object file name

### Step 2: Linking (LinkIIgs)
- **Input:** `Applesoft.obj` (assembled object)
- **Output:** `Applesoft.rel` (relocatable executable)
- **Command:** `LinkIIgs Applesoft.obj -o Applesoft.rel`
- **Purpose:** Link object file into a relocatable module; preserves symbol information for subsequent stages

### Step 3: Binary Conversion (MakeBinIIgs)
- **Input:** `Applesoft.rel` (relocatable module)
- **Output:** `Applesoft` (raw binary image)
- **Command:** `MakeBinIIgs Applesoft.rel -o Applesoft`
- **Purpose:** Convert relocatable format to absolute ROM-ready binary image

### Step 4: Installation (dup)
- **Input:** `Applesoft` (binary image)
- **Output:** `::bin:Applesoft.bin` (binary directory)
- **Command:** `dup Applesoft ::bin:Applesoft.bin`
- **Purpose:** Copy final binary to the output bin/ directory for incorporation into ROM

## Dependencies

The build script declares dependencies on three files. If any is modified, the build is automatically triggered:

| File | Purpose | Location |
|------|---------|----------|
| `Applesoft.make` | This build script itself | Same directory |
| `Applesoft.aii` | Main Applesoft BASIC interpreter source code (65816 assembly) | Same directory |
| `::Firmware.macros.aii` | Shared firmware macro definitions (parent directory) | `GSFirmware/` |
| `::Firmware.Equates.aii` | Shared firmware equate/constant definitions (parent directory) | `GSFirmware/` |

The `::` prefix is MPW path syntax meaning "parent directory."

## Output

**Final Output File:** `::bin:Applesoft.bin`

The produced binary is a raw ROM image intended for placement in the Apple IIGS language card ROM address space ($D000–$FFFF). This 12KB binary is later incorporated into the complete ROM image by the master `BuildFFROM` script, which concatenates firmware segments in the correct order.

## Build Flags and Configuration

### AsmIIgs Flags
- `-h`: Enables header file inclusion, allowing the Applesoft source to reference macro and equate definitions
- `-wt`: Suppresses warnings about wide-mode addressing (65816 supports both 16-bit and 24-bit address modes; this flag prevents spurious warnings)
- `-o`: Specifies the output object filename

### LinkIIgs Configuration
- Default linking parameters; no special flags required
- Produces relocatable output for subsequent binary conversion

### MakeBinIIgs Configuration
- No flags; converts relocatable module to absolute binary
- Output is a direct ROM image (no headers or metadata)

## Architecture Notes

### Monolithic Source File
Unlike many firmware components that are split across multiple source files, Applesoft is a single, monolithic 65816 assembly source file (`Applesoft.aii`). This design:
- Simplifies compilation and linking
- Ensures all interpreter code resides in contiguous ROM space
- Matches the classic Apple II architecture where BASIC is a single ROM bank

### Firmware Integration
The Applesoft binary is one of several firmware components assembled by `BuildFFROM`. Others include:
- Diagnostics ROM
- Monitor ROM
- Serial ROM
- AppleTalk ROM
- SmartPort ROM
- 3.5" Disk Driver ROM

These are linked together in a specific order to form the complete 64KB ROM image.

### Symbol Sharing
By including `-h` flag and depending on `Firmware.macros.aii` and `Firmware.Equates.aii`, Applesoft can reference:
- Shared macro definitions (instruction sequences, common patterns)
- Global firmware equates (addresses, constants, system values)
- This enables consistency across all firmware components

## Build Invocation

This script is typically not invoked directly. Instead, it is called by the master firmware build script:

```
BuildFFROM  (master script in GSFirmware/)
  ↓ invokes
Applesoft.make
  ↓ produces
::bin:Applesoft.bin
  ↓ incorporated into
Complete ROM image
```

Individual developers can build Applesoft alone by running:
```
make -f Applesoft.make
```

## Historical Context

- **Created:** June 13, 1991 by JOA (Apple engineer)
- **Copyright:** Apple Computer, Inc. 1991
- **Technology:** 65816 assembly, MPW build system, Apple IIGS-specific tools
- **Language:** Applesoft BASIC is a descendant of the original Apple II BASIC, maintaining backward compatibility while adding new 65816-specific extensions for the IIGS platform

## Verification

After building, verify outputs:

```bash
# Check file size (should be ~12KB for language card space)
ls -la ../bin/Applesoft.bin

# Verify BASIC entry point signature
hexdump -C ../bin/Applesoft.bin | head -4
# First bytes should contain valid 65816 instruction sequence

# Verify known strings exist
strings ../bin/Applesoft.bin | grep -i "SYNTAX ERROR"
# Should find standard BASIC error messages
```

## Troubleshooting

| Error | Cause | Solution |
|-------|-------|----------|
| "Segment overflow" | Interpreter exceeds 12KB | Optimize code or verify ORG |
| "Missing include" | Can't find Firmware.macros.aii | Check parent directory path (::) |
| "Undefined symbol" | Missing equate definition | Verify Firmware.Equates.aii dependency |

## ROM Integration

The Applesoft binary is placed by `BuildFFROM`:

```
overlayiigs bin:Applesoft.bin ROM:rom.ff -a $D000
```

This maps to CPU address `$FFD000` through `$FFFFFF` in the language card ROM space.