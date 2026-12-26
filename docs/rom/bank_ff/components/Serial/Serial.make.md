# Serial.make -- MPW Build Script

| Property | Value |
|----------|-------|
| Component | Serial.make -- MPW Build Script |
| Location | Bank $FF |
| Address Range | $FF0000 - $FF1C05 |
| Size | 7,174 bytes |


<!-- ROM_EXPLORER_ANNOTATIONS
{
  "file_type": "build_script",
  "component": "Serial Driver",
  "build_tool": "MPW Make",
  "assembler": "AsmIIGS",
  "linker": "LinkIIGS",
  "source_files": [
    {"file": "SERIAL.aii", "role": "orchestrator"},
    {"file": "equates.aii", "role": "hardware constants"},
    {"file": "port1.aii", "role": "slot 1 ROM page"},
    {"file": "port2.aii", "role": "slot 2 ROM page"},
    {"file": "serialdrvr.aii", "role": "main driver"}
  ],
  "segments": [
    {"name": "C1SEG", "org": "0xFFC100", "size": 256, "output": "C1xx.bin"},
    {"name": "C2SEG", "org": "0xFFC200", "size": 256, "output": "C2xx.bin"},
    {"name": "SERIAL", "org": "0xFF0000", "size": 4096, "output": "Serial.bin"}
  ],
  "outputs": [
    {"file": "bin/C1xx.bin", "description": "Slot 1 ROM page (modem port)"},
    {"file": "bin/C2xx.bin", "description": "Slot 2 ROM page (printer port)"},
    {"file": "bin/Serial.bin", "description": "Main serial driver body"}
  ]
}
-->

## Purpose

This is the MPW (Macintosh Programmer's Workshop) makefile that drives the assembly, linking, and binary extraction of the Apple IIGS serial firmware. It transforms the multi-segment assembly source into three ROM-ready binary images.

## Build Pipeline

```
                    AsmIIgs
SERIAL.aii  ─────────────────►  Serial.obj
(+ all INCLUDEs)                (relocatable object)
                                      │
                    LinkIIgs          │
                  ◄───────────────────┘
                                      │
                                      ▼
                               Serial.rel
                               (linked, segmented OMF)
                                      │
                    MakeBinIIgs       │
                  ◄───────────────────┘
                  │
                  ├──► Serial      (segment 1: C1SEG)
                  ├──► Serial.2    (segment 2: C2SEG)
                  └──► Serial.3    (segment 3: SERIAL)
                         │
                    dup   │
                  ◄───────┘
                  │
                  ├──► ::bin/C1xx.bin    (Slot 1 ROM page)
                  ├──► ::bin/C2xx.bin    (Slot 2 ROM page)
                  └──► ::bin/Serial.bin  (Main driver)
```

## Dependency List

The makefile declares that `Serial` depends on:

| File | Role |
|------|------|
| `Serial.make` | This makefile itself (rebuild if script changes) |
| `Serial.aii` | Top-level orchestrator |
| `::Firmware.macros.aii` | Shared macro definitions (parent directory) |
| `equates.aii` | Hardware/software constants |
| `port1.aii` | Slot 1 ROM page source |
| `port2.aii` | Slot 2 ROM page source |
| `serialdrvr.aii` | Main driver body |

If any dependency is newer than the target, MPW re-runs the entire build.

## Tool Invocations

### 1. AsmIIgs (Assembly)

```
AsmIIgs {userAOptions} -h Serial.aii -wt -o Serial.obj
```

| Flag | Meaning |
|------|---------|
| `{userAOptions}` | User-supplied options (e.g., `-d DEBUG=1` for conditional assembly) |
| `-h` | List file suppression (no listing output to disk) |
| `-wt` | Suppress "trailing text" warnings (common with converted sources) |
| `-o Serial.obj` | Output object file name |

The assembler processes `SERIAL.aii`, which `INCLUDE`s all other `.aii` files. A single invocation produces one object file containing all three named segments (`C1SEG`, `C2SEG`, `SERIAL`).

### 2. LinkIIgs (Linking)

```
LinkIIgs Serial.obj -o Serial.rel
```

Resolves cross-segment `IMPORT`/`ENTRY` references (e.g., slot pages calling into the SERIAL segment via `JSL >NewBasVec`). Produces an OMF (Object Module Format) relocatable file with all segments.

### 3. MakeBinIIgs (Binary Extraction)

```
MakeBinIIgs Serial.rel -o Serial
```

Converts each OMF segment into a flat binary image at its `ORG` address. Produces numbered output files:
- `Serial` -- segment 1 (C1SEG, 256 bytes at $FFC100)
- `Serial.2` -- segment 2 (C2SEG, 256 bytes at $FFC200)
- `Serial.3` -- segment 3 (SERIAL, 4096 bytes at $FF0000)

### 4. dup (File Copy)

```
dup Serial   ::bin:C1xx.bin
dup Serial.2 ::bin:C2xx.bin
dup Serial.3 ::bin:Serial.bin
```

Copies the extracted binaries into the `bin/` directory (two levels up from `Serial/`), where `BuildFFROM` expects to find them for final ROM image assembly.

## Output Files and ROM Addresses

| Output | Segment | ORG | Size | ROM Role |
|--------|---------|-----|------|----------|
| `C1xx.bin` | C1SEG | $FFC100 | 256 B | Slot 1 peripheral card ROM (modem) |
| `C2xx.bin` | C2SEG | $FFC200 | 256 B | Slot 2 peripheral card ROM (printer) |
| `Serial.bin` | SERIAL | $FF0000 | 4096 B | Main serial driver in bank $FF |

## Integration with BuildFFROM

The `BuildFFROM` script in the parent firmware directory concatenates all `bin/*.bin` files into the final ROM image. The serial firmware occupies three non-contiguous regions:
- Two 256-byte slot pages within the $C000-$CFFF I/O space
- One 4 KB block at the start of bank $FF

## Notes

- There is no separate link step for individual segments; the linker handles all three in one pass because they originate from a single object file.
- The `-h` flag to AsmIIgs means no `.lst` listing file is generated, keeping builds fast. Remove this flag during debugging to get a full listing.
- The `{userAOptions}` variable allows the top-level `BuildFFROM` to inject global defines without modifying this makefile.

## Segment Memory Layout

```
Bank $FF Memory Map (Serial Driver portions):

$FF0000 ┌─────────────────────────────────────┐
        │ SERIAL Segment (4KB max)            │
        │ ├─ Entry vectors ($0000-$0008)      │
        │ ├─ Main driver code                 │
        │ └─ SCC interrupt handlers           │
$FF1000 ├─────────────────────────────────────┤
        │ (Other firmware components)         │
        └─────────────────────────────────────┘

$FFC100 ┌─────────────────────────────────────┐
        │ C1SEG - Slot 1 ROM Page (256 bytes) │
        │ ├─ Identification bytes             │
        │ ├─ Pascal entry point               │
        │ └─ Status routines                  │
$FFC200 ├─────────────────────────────────────┤
        │ C2SEG - Slot 2 ROM Page (256 bytes) │
        │ (Same structure as C1SEG)           │
$FFC300 └─────────────────────────────────────┘
```

## Troubleshooting

### Common Build Errors

| Error | Cause | Solution |
|-------|-------|----------|
| "Undefined symbol" | Missing ENTRY/IMPORT | Check that serialdrvr.aii exports required symbols |
| "Segment too large" | Code exceeds ORG boundary | Optimize code or verify ORG addresses |
| "File not found" | Missing include | Verify Firmware.macros.aii exists in parent |
| "Invalid ORG" | Bad segment address | Segments must be at $FFC1xx, $FFC2xx, $FF0000 |

### Debugging Tips

1. **Enable Listings**: Remove `-h` flag to generate `.lst` files
2. **Conditional Assembly**: Use `-d DEBUG=1` to enable debug code paths
3. **Verify Segments**: Use `DumpOBJ Serial.rel` to inspect segment structure
4. **Check Cross-References**: Ensure all `IMPORT` symbols have matching `ENTRY`

## Verification

After building, verify outputs:

```bash
# Check file sizes
ls -la ../bin/C1xx.bin    # Should be 256 bytes
ls -la ../bin/C2xx.bin    # Should be 256 bytes
ls -la ../bin/Serial.bin  # Should be <= 4096 bytes

# Verify signatures (first bytes)
hexdump -C ../bin/Serial.bin | head -1
# Expected: 4C xx xx (JMP instruction at entry)

hexdump -C ../bin/C1xx.bin | head -1
# Should contain slot identification bytes
```

## Modern Build Alternative

Using Rosetta toolchain:

```bash
# Assemble
asmiigs -I .. -o Serial.obj SERIAL.aii

# Link with segment origins
linkiigs \
  -lseg C1SEG -org $FFC100 \
  -lseg C2SEG -org $FFC200 \
  -lseg SERIAL -org $FF0000 \
  -o Serial.rel Serial.obj

# Extract binaries (custom tool needed)
# See the accompanying ROM build tools for Python equivalents
```