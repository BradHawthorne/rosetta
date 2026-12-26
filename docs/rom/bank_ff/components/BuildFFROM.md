# BuildFFROM — Master ROM Build Script

| Property | Value |
|----------|-------|
| Component | BuildFFROM — Master ROM Build Script |
| Location | Bank $FF |
| Address Range | $FF0000 - $FFFFFF |
| Size | 65,536 bytes |


<!-- ROM_EXPLORER_ANNOTATIONS
{
  "file_type": "build_script",
  "component": "Build System",
  "target": "Bank $FF (Firmware)",
  "output_size": 65536,
  "build_tools": [
    {"name": "AsmIIGS", "purpose": "65816 assembler", "input": ".aii", "output": ".obj"},
    {"name": "LinkIIGS", "purpose": "Linker with bank support", "input": ".obj", "output": ".bin"},
    {"name": "filliigs", "purpose": "Create zero-filled ROM image", "output": "rom.ff"},
    {"name": "overlayiigs", "purpose": "Place binary at ROM offset", "params": "-a offset"},
    {"name": "TSCsum", "purpose": "Calculate ROM checksum", "input": "rom.fe.and.ff"}
  ],
  "components_built": [
    {"name": "Serial", "address": "0xFF0000", "slot_pages": ["0xFFC100", "0xFFC200"]},
    {"name": "ATALK", "address": "0xFF1C06", "slot_pages": ["0xFFC700"]},
    {"name": "AD3.5Driver", "address": "0xFF3400", "slot_pages": ["0xFFC500"]},
    {"name": "SmartPort", "address": "0xFF5600", "slot_pages": []},
    {"name": "Diagnostics", "address": "0xFF6400", "slot_pages": []},
    {"name": "Monitor", "address": "0xFF7600", "slot_pages": []},
    {"name": "Applesoft", "address": "0xFFD000", "slot_pages": []}
  ],
  "outputs": [
    {"file": "ROM/rom.ff", "size": 65536, "description": "Bank $FF image"},
    {"file": "ROM/rom.fe.and.ff", "size": 131072, "description": "Combined $FE+$FF banks with checksum"}
  ]
}
-->

## Purpose

This is the top-level build orchestration script for the Apple IIGS prototype firmware (bank $FF only). This was a prototype ROM revision that was never released into production. This script compiles all firmware subsystems, then assembles them into a **64KB bank $FF image**, which is subsequently combined with the toolbox ROM banks ($FC-$FE) to create the full 256KB ROM.

**Important**: This script only builds bank $FF. The toolbox banks ($FC-$FE) are built separately by GSToolbox. The final step combines all banks into the complete ROM image.

## Context: Apple IIGS ROM Architecture

The Apple IIGS uses a Western Design Center 65C816 processor with a 24-bit address bus (16 MB address space). The prototype ROM expanded to 256KB (4 banks), compared to ROM 03's 128KB (2 banks):

```
┌─────────────────────────────────────────────────────────────────────┐
│                    65816 Address Space (16 MB)                       │
├─────────────────────────────────────────────────────────────────────┤
│ Bank $00-$01  │ RAM (main/aux), I/O, Language Card                  │
│ Bank $02-$7F  │ Additional RAM (up to 8 MB)                         │
│ Bank $80-$DF  │ Mirror of $00-$5F (for compatibility)               │
│ Bank $E0-$E1  │ Slow RAM (video, I/O shadows, system variables)     │
│ Bank $F0-$FB  │ Reserved                                            │
│ Bank $FC      │ Toolbox ROM — dispatch tables, tool code            │
│ Bank $FD      │ Toolbox ROM — additional tool code                  │
│ Bank $FE      │ Toolbox ROM — entry point, tool code (GSToolbox/)   │
│ Bank $FF      │ Firmware ROM — drivers, monitor, BASIC (this dir)   │
└─────────────────────────────────────────────────────────────────────┘

ROM File Layout (256KB total):
  Offset $00000-$0FFFF: Bank $FC (Toolbox)
  Offset $10000-$1FFFF: Bank $FD (Toolbox)
  Offset $20000-$2FFFF: Bank $FE (Toolbox)
  Offset $30000-$3FFFF: Bank $FF (Firmware) ← Built by this script
```

## Bank $FF ROM Memory Map

The script overlays each compiled firmware component at a specific address within the 64KB bank:

```
$0000 ┌──────────────────────────────────────────┐
      │ Serial Driver Code                       │
$0009 ├──────────────────────────────────────────┤
      │ (gap)                                    │
$1C06 ├──────────────────────────────────────────┤
      │ AppleTalk Patch Code                     │
      ├──────────────────────────────────────────┤
      │ (gap)                                    │
$3400 ├──────────────────────────────────────────┤
      │ AD 3.5" Disk Driver                      │
      │                                          │
$5600 ├──────────────────────────────────────────┤
      │ SmartPort Protocol Converter             │
      │                                          │
$6400 ├──────────────────────────────────────────┤
      │ Diagnostics (Power-On Self Test)         │
      │                                          │
$7600 ├──────────────────────────────────────────┤
      │ Monitor (ROM Monitor / Debugger)         │
      │                                          │
$C100 ├──────────────────────────────────────────┤
      │ Serial Port 1 Slot ID Page (256 bytes)   │
$C200 ├──────────────────────────────────────────┤
      │ Serial Port 2 Slot ID Page (256 bytes)   │
$C500 ├──────────────────────────────────────────┤
      │ SmartPort Slot 5 ID Page (256 bytes)     │
$C700 ├──────────────────────────────────────────┤
      │ AppleTalk Slot 7 ID Page (256 bytes)     │
      ├──────────────────────────────────────────┤
      │ (gap - other slot pages)                 │
$D000 ├──────────────────────────────────────────┤
      │ Applesoft BASIC Interpreter (12 KB)      │
      │                                          │
$FFFA ├──────────────────────────────────────────┤
      │ NMI/RESET/IRQ Vectors (6 bytes)          │
$FFFF └──────────────────────────────────────────┘
```

## Slot ROM Pages ($CnXX)

The Apple II architecture assigns each expansion slot a 256-byte "identification page" in the I/O space at `$Cn00-$CnFF` (where n = slot number 1-7). When the CPU accesses these addresses, the hardware can route to either:
- **External**: A physical card in the slot
- **Internal**: Built-in firmware in the ROM

The IIGS has built-in firmware for "virtual" slots:
| Address | Slot | Internal Firmware |
|---------|------|-------------------|
| `$C100` | 1 | Serial Port 1 |
| `$C200` | 2 | Serial Port 2 |
| `$C300` | 3 | 80-column text display |
| `$C500` | 5 | SmartPort (disk I/O) |
| `$C700` | 7 | AppleTalk |

## Build Process Flow

```
┌─────────────┐     ┌──────────────┐     ┌──────────────┐
│ Source Files │────►│  AsmIIGS     │────►│  .obj files  │
│ (.aii)       │     │  (Assembler) │     │              │
└─────────────┘     └──────────────┘     └──────┬───────┘
                                                  │
                                                  ▼
                                          ┌──────────────┐
                                          │  LinkIIGS    │
                                          │  (Linker)    │
                                          └──────┬───────┘
                                                  │
                                                  ▼
                                          ┌──────────────┐
                                          │  .bin files  │
                                          │  (raw binary)│
                                          └──────┬───────┘
                                                  │
                    ┌─────────────────────────────┘
                    ▼
┌──────────────────────────────────────────────────────────┐
│                    filliigs                                │
│            (Create zeroed 64KB image)                     │
└────────────────────────┬─────────────────────────────────┘
                         ▼
┌──────────────────────────────────────────────────────────┐
│                   overlayiigs                              │
│         (Place each .bin at its ROM address)              │
│                                                           │
│  diag.bin ──────────► offset $6400                        │
│  monitor.bin ───────► offset $7600                        │
│  C1xx.bin ──────────► offset $C100                        │
│  C2xx.bin ──────────► offset $C200                        │
│  serial.bin ────────► offset $0000                        │
│  atpatch.bin ───────► offset $1C06                        │
│  c7xx.bin ──────────► offset $C700                        │
│  C5xx.bin ──────────► offset $C500                        │
│  Smartport.bin ─────► offset $5600                        │
│  AD35drvr.bin ──────► offset $3400                        │
│  Applesoft.bin ─────► offset $D000                        │
└────────────────────────┬─────────────────────────────────┘
                         ▼
┌──────────────────────────────────────────────────────────┐
│              Combine $FE + $FF banks                      │
│   (128KB total, $FF at offset 0, $FE at offset $10000)   │
│   NOTE: Bank order is REVERSED due to hardware design    │
└────────────────────────┬─────────────────────────────────┘
                         ▼
┌──────────────────────────────────────────────────────────┐
│                      TSCsum                               │
│        (Calculate and insert ROM checksum)                │
└────────────────────────┬─────────────────────────────────┘
                         ▼
                  ┌──────────────┐
                  │ rom.fe.and.ff│
                  │ (Final 128KB │
                  │  ROM image)  │
                  └──────────────┘
```

## Hardware Note: Reversed Bank Order

The final ROM image has bank `$FF` at byte offset 0 and bank `$FE` at byte offset `$10000`. This counter-intuitive ordering exists because the Apple IIGS hardware inverts the high address line (A16) when accessing the ROM chip. This was a hardware design decision that simplified the address decoding logic on the motherboard.

## MPW Shell Syntax Notes

This script uses MPW (Macintosh Programmer's Workshop) shell, not Unix sh:

| MPW Syntax | Unix Equivalent | Meaning |
|------------|-----------------|---------|
| `{varname}` | `$varname` | Variable reference |
| `set var value` | `var=value` | Variable assignment |
| `` `command` `` | `` `command` `` | Command substitution |
| `directory path` | `cd path` | Change directory |
| `IF ... END` | `if ... fi` | Conditional |
| `Dev:Null` | `/dev/null` | Null device |
| `:` in paths | `/` in paths | Path separator |
| `{Parameters}` | `$@` | Script arguments |
| `{Command}` | `$0` | Script path |

## Tools Used

| Tool | Purpose |
|------|---------|
| `BuildProgram` | MPW tool that reads a `.make` file and builds a target |
| `filliigs` | Creates a file filled with zeros of specified size |
| `overlayiigs` | Copies binary data onto a file at a specified offset |
| `duplicate` | Copies a file (like Unix `cp`) |
| `TSCsum` | Calculates and inserts the ROM checksum |

## Authors and Timeline

This unreleased Apple IIGS prototype dates from circa 1991-1992. This source represents the final state of Apple IIGS firmware development. ROM 03 (1992) was the last production ROM shipped with System 6.0; this prototype represented further development that was abandoned as Apple shifted resources away from the IIGS platform. The designation "ROM 04" is a retroactive classification used by the community to refer to this unreleased revision.

## Complete Build Outputs

### Intermediate Files (bin/ directory)

| File | Size | Source | Description |
|------|------|--------|-------------|
| `serial.bin` | ~9 bytes | Serial/SERIAL.aii | Serial driver main entry vectors |
| `C1xx.bin` | 256 bytes | Serial/port1.aii | Slot 1 ROM page (serial port 1) |
| `C2xx.bin` | 256 bytes | Serial/port2.aii | Slot 2 ROM page (serial port 2) |
| `atpatch.bin` | ~2KB | ATALK/PORT7.aii | AppleTalk patch/extension code |
| `c7xx.bin` | 256 bytes | ATALK/PORT7.aii | Slot 7 ROM page (AppleTalk) |
| `AD35drvr.bin` | ~8KB | AD3.5Driver/*.aii | 3.5" disk driver body |
| `C5xx.bin` | 256 bytes | SmartPort/C5XXcode.aii | Slot 5 ROM page (SmartPort) |
| `Smartport.bin` | ~3.5KB | SmartPort/*.aii | SmartPort protocol handler |
| `diag.bin` | ~4.5KB | Diagnostics/*.aii | Power-on self-test code |
| `monitor.bin` | ~22KB | Monitor/*.aii | Monitor, Control Panel, debugger |
| `Applesoft.bin` | ~12KB | Applesoft/*.aii | BASIC interpreter |

### Final Outputs (ROM/ directory)

| File | Size | Description |
|------|------|-------------|
| `rom.ff` | 65,536 bytes | Complete Bank $FF image |
| `rom.fe` | 65,536 bytes | Bank $FE (from GSToolbox build) |
| `rom.fe.and.ff` | 131,072 bytes | Combined banks with checksum |

## Build Dependencies

```mermaid
graph TD
    subgraph "Component Assembly"
        SER[Serial/*.aii] --> |AsmIIGS| SEROBJ[Serial.obj]
        SEROBJ --> |LinkIIGS| SERBIN[serial.bin, C1xx.bin, C2xx.bin]

        ATK[ATALK/*.aii] --> |AsmIIGS| ATKOBJ[ATALK.obj]
        ATKOBJ --> |LinkIIGS| ATKBIN[atpatch.bin, c7xx.bin]

        AD35[AD3.5Driver/*.aii] --> |AsmIIGS| AD35OBJ[AD35.obj]
        AD35OBJ --> |LinkIIGS| AD35BIN[AD35drvr.bin, C5xx.bin]

        SP[SmartPort/*.aii] --> |AsmIIGS| SPOBJ[SmartPort.obj]
        SPOBJ --> |LinkIIGS| SPBIN[Smartport.bin]

        DIAG[Diagnostics/*.aii] --> |AsmIIGS| DIAGOBJ[Diag.obj]
        DIAGOBJ --> |LinkIIGS| DIAGBIN[diag.bin]

        MON[Monitor/*.aii] --> |AsmIIGS| MONOBJ[Monitor.obj]
        MONOBJ --> |LinkIIGS| MONBIN[monitor.bin]

        BAS[Applesoft/*.aii] --> |AsmIIGS| BASOBJ[Applesoft.obj]
        BASOBJ --> |LinkIIGS| BASBIN[Applesoft.bin]
    end

    subgraph "ROM Assembly"
        FILL[filliigs] --> |64KB zeros| ROMFF[rom.ff]
        SERBIN --> |overlay $0000| ROMFF
        ATKBIN --> |overlay $1C06, $C700| ROMFF
        AD35BIN --> |overlay $3400, $C500| ROMFF
        SPBIN --> |overlay $5600| ROMFF
        DIAGBIN --> |overlay $6400| ROMFF
        MONBIN --> |overlay $7600| ROMFF
        BASBIN --> |overlay $D000| ROMFF
    end

    subgraph "Final Combination"
        ROMFF --> COMBINE[rom.fe.and.ff]
        ROMFE[rom.fe] --> COMBINE
        COMBINE --> |TSCsum| FINAL[Final ROM with checksum]
    end
```

## Verification Steps

After building, verify the ROM image:

1. **Size Check**: `rom.ff` must be exactly 65,536 bytes
2. **Checksum Verification**: TSCsum calculates and embeds the checksum at a known location
3. **Component Presence**: Verify signatures at expected offsets:
   - `$0000`: JMP instruction (Serial entry)
   - `$6400`: Diagnostics signature
   - `$7600`: Monitor signature
   - `$D000`: Applesoft BASIC cold start
   - `$FFFC`: Reset vector pointing to valid code

## Error Handling

The script will fail if:
- Any component's `.make` file is missing or invalid
- `BuildProgram` returns a non-zero exit code
- Any `overlayiigs` command fails (missing .bin file)
- `TSCsum` cannot calculate a valid checksum

Common issues:
- **Missing source files**: Ensure all `.aii` files are present
- **Assembler errors**: Check component build output for syntax errors
- **Path issues**: The script auto-detects its location via `{Command}`

## Recreating the Build with Modern Tools

The Rosetta toolchain provides modern equivalents:

```bash
# Using Rosetta (asmiigs/linkiigs)
asmiigs -o serial.obj Serial/SERIAL.aii
linkiigs -org $FF0000 -o serial.bin serial.obj

# The filliigs/overlayiigs steps can be done with:
# 1. dd to create zeroed image
# 2. dd with seek= to overlay components
# Or use a custom Python script for ROM assembly
```

See the romiigs ROM utilities for Python tools that replicate this build process.