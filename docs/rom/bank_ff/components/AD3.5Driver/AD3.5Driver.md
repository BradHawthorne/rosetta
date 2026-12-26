# AD3.5Driver — Apple IIGS 3.5" Disk Drive Firmware

| Property | Value |
|----------|-------|
| Component | AD3.5Driver — Apple IIGS 3.5" Disk Drive Firmware |
| Location | Bank $FF |
| Address Range | $FF3400 - $FF55FF |
| Size | 8,704 bytes |
| ROM Versions | 3.0 |
| Source Files | Apple IIGS ROM (bank $FF firmware) |
| Component Version | $3000 |

## Purpose and Role in the System

The AD3.5Driver provides block-level I/O for Apple 3.5" floppy disk drives connected to the Apple IIGS through the IWM (Integrated Woz Machine) and SWIM (SuperWoz Integrated Machine) disk controllers. It supports both GCR (Group Coded Recording) and MFM (Modified Frequency Modulation) disk formats:

- **400K**: Single-sided, 80 tracks, GCR (Mac 400K compatible)
- **800K**: Double-sided, 80 tracks, GCR (4:1 or 2:1 interleave)
- **720K**: Double-sided, 80 tracks, MFM (IBM PC compatible)
- **1440K (HD)**: Double-sided, 80 tracks, 18 sectors/track, MFM (requires FDHD drive)

The driver is called by the SmartPort firmware and communicates with drives via the IWM/SWIM hardware at $C0E0-$C0EF.

## Architecture

### System Integration

```
┌──────────────────────────────────────────────────────────────┐
│              GS/OS Device Dispatcher                         │
│                                                              │
│  ReadBlock ─► Block I/O    Control ─► Drive Commands         │
└────────────────────────────┬─────────────────────────────────┘
                             │
                    ┌────────┴────────┐
                    │   SmartPort     │
                    │   Firmware      │
                    │   (dispatcher)  │
                    └────────┬────────┘
                             │
              ┌──────────────┼──────────────┐
              │              │              │
              ▼              ▼              ▼
     ┌──────────────┐  ┌─────────┐  ┌────────────┐
     │  AD3.5Driver │  │ Bank $E1│  │  Bank $00  │
     │  $FF3400-    │  │ $E10F00 │  │  Buf $0C00 │
     │    $FF55FF   │  │ Persist │  │  R/W Bufs  │
     │  Code (ROM)  │  │ Storage │  │  (Temp)    │
     └──────┬───────┘  └─────────┘  └────────────┘
            │
     ┌──────┴──────────────────────┐
     │                             │
     ▼                             ▼
┌─────────────┐           ┌─────────────────┐
│  IWM Mode   │           │   ISM Mode      │
│  $C0E0-EF   │           │   (SWIM chip)   │
│  GCR format │           │   MFM format    │
│  400K/800K  │           │   720K/1440K    │
└──────┬──────┘           └────────┬────────┘
       │                           │
       └─────────────┬─────────────┘
                     │
                     ▼
          ┌─────────────────────┐
          │  Apple 3.5" Drive   │
          │  (Sony mechanism)   │
          │  via PAL/Gate Array │
          └─────────────────────┘
```

### Memory Map

```
ROM Bank $FF:
$FF3400 ┌────────────────────────────────┐
        │ DSONY_ENTRY (from SmartPort)   │  Entry point
        │   regs_setup, power check      │
        │   InitFormat, InitHooks        │
        │   InitMarks, Configure         │
$FF3440 ├────────────────────────────────┤
        │ MAINLINE:                      │
        │   Vector (command dispatch)    │
        │   return status to SmartPort   │
$FF3480 ├────────────────────────────────┤
        │ Nibble/Denibbilize Tables      │  $96-$FF ↔ 6-bit
        │   DNIBTAB (64 entries)         │  Page-aligned
        │   NIBTAB  (64 entries × 4)     │
$FF3600 ├────────────────────────────────┤
        │ Hook & Mark Tables             │  Copy-protection hooks
        │   HOOKTAB (8 vector pairs)     │
        │   MARKTABVALS (init values)    │
$FF3640 ├────────────────────────────────┤
        │ Command Dispatch:              │
        │   VECTOR, FNTABLE, PARMCTAB    │
        │   STATUS, BASICSTAT, STATDIB   │
$FF3800 ├────────────────────────────────┤
        │ Read/Write Block:              │
        │   READBLK, WRITEBLK, RDWR     │
        │   FastBufr, ChkPgSlow         │
$FF3A00 ├────────────────────────────────┤
        │ Subroutines:                   │
        │   Format (GCR + MFM)           │
        │   WriteTrk (GCR + MFM)         │
        │   Control/InitCmd              │
        │   Hooks (set/reset/mark)       │
        │   Hardware (EnblDriv, ReadBit) │
        │   Seek, Recal, Eject           │
        │   BlockMap, BlockChk           │
$FF4C00 ├────────────────────────────────┤
        │ Read Routines:                 │
        │   Shift Tables (A/B/C)         │
        │   RdAddr (GCR), ReadData (GCR)│
        │   DirectRead (fast memory)     │
        │   mfmRdAddr, mfmReadData       │
$FF5000 ├────────────────────────────────┤
        │ Write Routines:                │
        │   WritePrep (split & checksum) │
        │   WriteData (GCR)              │
        │   mfmWriteData (ISM mode)      │
        │   MergeIt (buffer → user)      │
        │   RawRead (pattern/sector)     │
$FF55FF └────────────────────────────────┘
        (Padded to A35LGTH = $2200 bytes)

Bank $E1 Variables:
$E10F00 ┌────────────────────────────────┐
        │ HOOKS: Copy-protection vectors │
        │   8 pairs (default + current)  │
        │   RdAddr, ReadData, WriteData  │
        │   Seek, Format, WriteTrk       │
        │   Verify, Vector               │
$E10F6D ├────────────────────────────────┤
        │ E1_AD35VARS RECORD:            │
        │   XLVTAB (18B interleave)      │
        │   UNITID (drive→SmartPort map) │
        │   UNITFLAGS (mode/type bits)   │
        │   DRIVE, CYL, SECTOR, SIDE     │
        │   CURCYL (2 drives × 2 bytes)  │
        │   VOLSTS (volume status)       │
        │   STATUSTAB (error bytes)      │
        │   MARKTAB (address/data marks) │
$E10FFF └────────────────────────────────┘

Zero Page ($42-$61):
$42     ┌────────────────────────────────┐
        │ CMDTAB (command parameters):   │
        │   Buffer address (3 bytes)     │
        │   Command code, param count    │
        │   Block number (extended)      │
$4E     ├────────────────────────────────┤
        │ Driver work area:              │
        │   CMDUNIT, checksums (A/B/C)   │
        │   CBYTE1-3 (write nibbles)     │
        │   EXINDEX, TEMP, BASESAVE      │
$61     └────────────────────────────────┘
```

### Data Flow: Block Read

```
GS/OS ReadBlock
     │
     ▼
SmartPort dispatch ──► DSONY_ENTRY
     │
     ▼ cmdcode=1
READBLK ──► RDWR
     │
     ├─► SensnChk (DIP/DSW/WRPROT)
     ├─► BlockChk (bounds check)
     ├─► BlkMap (block → cyl/side/sector)
     ├─► FastBufr (fast RAM check)
     ├─► MotorOn
     │
     ▼ (retry loop: MAXRET=150, MAXSEEKS=4)
  ┌──────────────────────────────────────┐
  │  Seek ──► RdAddr ──► sector match?  │
  │     │          │              │      │
  │     │     wrong cyl      right sect  │
  │     └──── reseek ◄──┘        │      │
  │                               ▼      │
  │  ┌─── GCR ────┐    ┌─── MFM ────┐  │
  │  │ ReadData    │    │ mfmReadData│  │
  │  │ (IWM L6CLR)│    │ (ISM FIFO) │  │
  │  └─────┬───────┘    └─────┬──────┘  │
  │        │                   │         │
  │        ▼                   ▼         │
  │  DirectRead ──or── MergeIt           │
  │  (fast path)       (BUF1/2/3→user)  │
  └──────────────────────────────────────┘
```

### GCR Encoding Scheme

The GCR format stores 512 bytes as three interleaved buffers of nibblized data:

```
User data (512 bytes) ──► Split into 3 buffers:
   BUF1[0..175]: bytes 0, 3, 6, ...    (every 3rd byte)
   BUF2[0..175]: bytes 1, 4, 7, ...
   BUF3[0..175]: bytes 2, 5, 8, ...

Each group of 3 data bytes (A, B, C) produces 4 disk nibbles:
   Nibble 0: Extra bits [A7:A6, B7:B6, C7:C6]  (via ASHIFT/BSHIFT/CSHIFT)
   Nibble 1: A[5:0] XOR checksum_C
   Nibble 2: B[5:0] XOR checksum_A
   Nibble 3: C[5:0] XOR checksum_B

6-bit values are encoded to 7-bit disk bytes via NIBTAB (64 entries, $96-$FF)
Decoding uses DNIBTAB (inverse lookup, aligned to page boundary)
```

### MFM Mode (ISM/SWIM)

For 720K/1440K media, the driver switches from IWM to ISM mode:

```
IWM Mode (GCR):                    ISM Mode (MFM):
  - Byte-oriented polling           - Mark-byte detection
  - L6CLR/L6SET registers           - IsmDataR/W, IsmMarkR/W
  - Software checksums              - Hardware CRC-16
  - Custom address marks (D5/AA/96) - IBM-standard marks (A1/FE, A1/FB)
  - Variable sectors/track (8-12)   - Fixed 18 sectors/track (1440K)
```

### Copy Protection Hooks

The driver supports 8 hook vectors for copy-protection schemes:

| Hook | Default Target | Purpose |
|------|----------------|---------|
| 0 | RdAddr~GCR | Address field reading |
| 1 | ReadData~GCR | Data field reading |
| 2 | WriteData~GCR | Data field writing |
| 3 | Seek+4 | Head positioning |
| 4 | Format~Vol | Volume formatting |
| 5 | WriteTrk~GCR | Track writing |
| 6 | Verify~GCR | Track verification |
| 7 | Vector+4 | Command dispatch |

Each hook has a pair of JMP instructions (current + reset value) stored in bank $E1.

## Source Files

| File | Lines | Description |
|------|-------|-------------|
| AD35driver.aii | 60 | Top-level orchestrator: ORG, INCLUDE, fill |
| AD35Driver.make | — | MPW build script |
| AD35.REV.HIST.aii | 52 | Revision history (v1.0 Jan-86 through v3.0 Aug-88) |
| equates.aii | 436 | Hardware equates (IWM/ISM), E1 bank variables, zero page |
| mainline.aii | 954 | Entry, init, nibble tables, command dispatch, status, R/W block |
| read.aii | 797 | Shift tables, GCR/MFM read address & data, DirectRead |
| write.aii | 643 | WritePrep, GCR/MFM write data, MergeIt, RawRead |
| subroutines.aii | 3083 | Format, control, hooks, hardware, seek/recal/eject, block map |

## Command Interface

The driver supports the following SmartPort commands:

| Code | Command | Params | Description |
|------|---------|--------|-------------|
| $00 | Status | 3 | Device status, DIB, error bytes |
| $01 | ReadBlk | 3 | Read 512-byte block |
| $02 | WriteBlk | 3 | Write 512-byte block |
| $03 | FormatVol | 1 | Format entire volume |
| $04 | Control | 3 | Eject, set hooks/marks/interleave |
| $05 | InitCmd | 2 | Assign drive IDs |
| $08 | MacRead | 4 | Macintosh 524-byte block read |
| $09 | MacWrite | 4 | Macintosh 524-byte block write |
| $0A | SetFmtOpt | 3 | Set format options (interleave, sides) |
| $0B | GetFmtOpt | 3 | Get current format options |
| $0C | RawRead | 4 | Raw track read (pattern or sector mode) |

## Key Constants

| Constant | Value | Meaning |
|----------|-------|---------|
| A35DRIVER | $3400 | Code base address in bank $FF |
| A35LGTH | $2200 | Code allocation (8704 bytes) |
| OPEN_WNDW | $5603 | Interrupt window (in SmartPort) |
| DATA_BANK | $E1 | Persistent variable storage bank |
| MAXDRIVS | 2 | Maximum connected drives |
| MAXSEEKS | 4 | Reseek limit before failure |
| MAXRET | 150 | Maximum read retries per sector |
| TOTCYLS | 80 | Cylinders per disk |
| IWM | $C0E0 | IWM/SWIM base I/O address |
| DISKREG | $C031 | 3.5" enable and head select |

## Revision History

- **v1.0** (Jan 1986): Alpha release, unified firmware for Apple IIGS
- **v1.1** (Apr 1986): Fixed status DIB bugs, implemented disk-swap error checking
- **v2.0** (Oct-Nov 1986): Mac read/write fixes, Get.vars/Get.buff.addr status calls, swap bit in general status
- **v3.0** (Aug 1988): Rev D IIgs — Direct Read, FastBufr, MFM format support, RawRead/TrkRead, volume status/eject handling, ISM support for FDHD drives

## Build Process

```
AsmIIgs AD35driver.aii → AD35driver.aii.o
  (includes: equates, mainline, subroutines, read, write)
  (dependencies: Firmware.macros.aii, Firmware.Equates.aii)
LinkIIgs020 → AD35driver
MakeBinIIgs → AD35Driver.bin
  (copied to bin/ for ROM integration)
```

The output binary is incorporated into the final ROM image by BuildFFROM.

---

<!-- ROM_EXPLORER_ANNOTATIONS
{
  "component": "AD3.5Driver",
  "version": "v3.0",
  "quality_rating": "documented",
  "entry_points": [
    {
      "address": "0xFF3400",
      "name": "DSONY_ENTRY",
      "convention": "smartport_call",
      "purpose": "Main entry point from SmartPort dispatcher",
      "inputs": {"CMDTAB": "ZP $42-$4D command parameters", "A": "Command code"},
      "outputs": {"A": "Error code (0=success)", "C": "Set if error"}
    },
    {
      "address": "0xFF3440",
      "name": "MAINLINE",
      "convention": "internal",
      "purpose": "Command dispatch and return to SmartPort",
      "inputs": {},
      "outputs": {}
    },
    {
      "address": "0xFF3480",
      "name": "DNIBTAB",
      "convention": "lookup_table",
      "purpose": "Denibblize table - 7-bit disk byte to 6-bit value (64 entries)",
      "inputs": {},
      "outputs": {}
    },
    {
      "address": "0xFF3640",
      "name": "FNTABLE",
      "convention": "dispatch_table",
      "purpose": "Command function dispatch table (13 entries)",
      "inputs": {},
      "outputs": {}
    },
    {
      "address": "0xFF3800",
      "name": "READBLK",
      "convention": "internal",
      "purpose": "Block read command handler",
      "inputs": {"CMDTAB": "Block number, buffer address"},
      "outputs": {"C": "Set if error"}
    },
    {
      "address": "0xFF4C00",
      "name": "ReadRoutines",
      "convention": "internal",
      "purpose": "GCR/MFM read address and data routines",
      "inputs": {},
      "outputs": {}
    },
    {
      "address": "0xFF5000",
      "name": "WriteRoutines",
      "convention": "internal",
      "purpose": "GCR/MFM write data routines",
      "inputs": {},
      "outputs": {}
    }
  ],
  "data_structures": [
    {
      "address": "0x0042",
      "name": "CMDTAB",
      "size": 12,
      "fields": {
        "buffer_addr": "+0-2: 3-byte buffer address",
        "command": "+3: Command code",
        "param_count": "+4: Parameter count",
        "block_num": "+5-8: Extended block number"
      }
    },
    {
      "address": "0x004E",
      "name": "DriverWorkArea",
      "size": 19,
      "fields": {
        "CMDUNIT": "Current drive unit",
        "checksums": "A/B/C running checksums",
        "CBYTE1-3": "Write nibble buffers",
        "EXINDEX": "Extended buffer index",
        "TEMP": "General work byte",
        "BASESAVE": "Base page save"
      }
    },
    {
      "address": "0xE10F00",
      "name": "HOOKS",
      "size": 109,
      "fields": {
        "RdAddrHook": "+0: Address field read vector",
        "ReadDataHook": "+6: Data field read vector",
        "WriteDataHook": "+12: Data field write vector",
        "SeekHook": "+18: Head positioning vector",
        "FormatHook": "+24: Volume format vector",
        "WriteTrkHook": "+30: Track write vector",
        "VerifyHook": "+36: Track verify vector",
        "VectorHook": "+42: Command dispatch vector"
      }
    },
    {
      "address": "0xE10F6D",
      "name": "E1_AD35VARS",
      "size": 146,
      "fields": {
        "XLVTAB": "+0: 18-byte interleave table",
        "UNITID": "+18: Drive to SmartPort unit map",
        "UNITFLAGS": "+20: Mode/type flags per drive",
        "DRIVE": "+22: Current drive (0/1)",
        "CYL": "+23: Current cylinder",
        "SECTOR": "+24: Current sector",
        "SIDE": "+25: Current side (0/1)",
        "CURCYL": "+26: Cylinder cache (2 drives × 2 bytes)",
        "VOLSTS": "+30: Volume status flags",
        "STATUSTAB": "+31: Error status bytes",
        "MARKTAB": "+40: Address/data mark values"
      }
    },
    {
      "address": "0x0C00",
      "name": "TempBuffers",
      "size": 1024,
      "fields": {
        "BUF1": "+0: First nibble buffer (176 bytes)",
        "BUF2": "+176: Second nibble buffer (176 bytes)",
        "BUF3": "+352: Third nibble buffer (176 bytes)"
      }
    }
  ],
  "hardware_registers": [
    {"address": "0xC0E0", "name": "IWM_PH0OFF", "purpose": "IWM Phase 0 off"},
    {"address": "0xC0E1", "name": "IWM_PH0ON", "purpose": "IWM Phase 0 on"},
    {"address": "0xC0E8", "name": "IWM_MOTOFF", "purpose": "Motor off"},
    {"address": "0xC0E9", "name": "IWM_MOTON", "purpose": "Motor on"},
    {"address": "0xC0EA", "name": "IWM_SEL35", "purpose": "Select 3.5 drive"},
    {"address": "0xC0EB", "name": "IWM_SEL525", "purpose": "Select 5.25 drive"},
    {"address": "0xC0EC", "name": "IWM_Q6OFF", "purpose": "Q6 off (shift mode)"},
    {"address": "0xC0ED", "name": "IWM_Q6ON", "purpose": "Q6 on (load mode)"},
    {"address": "0xC0EE", "name": "IWM_Q7OFF", "purpose": "Q7 off (read)"},
    {"address": "0xC0EF", "name": "IWM_Q7ON", "purpose": "Q7 on (write)"},
    {"address": "0xC031", "name": "DISKREG", "purpose": "3.5 enable and head select"}
  ],
  "command_table": [
    {"code": "0x00", "name": "Status", "params": 3, "description": "Device status, DIB, error bytes"},
    {"code": "0x01", "name": "ReadBlk", "params": 3, "description": "Read 512-byte block"},
    {"code": "0x02", "name": "WriteBlk", "params": 3, "description": "Write 512-byte block"},
    {"code": "0x03", "name": "FormatVol", "params": 1, "description": "Format entire volume"},
    {"code": "0x04", "name": "Control", "params": 3, "description": "Eject, set hooks/marks/interleave"},
    {"code": "0x05", "name": "InitCmd", "params": 2, "description": "Assign drive IDs"},
    {"code": "0x08", "name": "MacRead", "params": 4, "description": "Macintosh 524-byte block read"},
    {"code": "0x09", "name": "MacWrite", "params": 4, "description": "Macintosh 524-byte block write"},
    {"code": "0x0A", "name": "SetFmtOpt", "params": 3, "description": "Set format options"},
    {"code": "0x0B", "name": "GetFmtOpt", "params": 3, "description": "Get current format options"},
    {"code": "0x0C", "name": "RawRead", "params": 4, "description": "Raw track read"}
  ],
  "disk_formats": [
    {"name": "400K", "sides": 1, "tracks": 80, "encoding": "GCR", "sectors_per_track": "8-12 (variable)"},
    {"name": "800K", "sides": 2, "tracks": 80, "encoding": "GCR", "sectors_per_track": "8-12 (variable)"},
    {"name": "720K", "sides": 2, "tracks": 80, "encoding": "MFM", "sectors_per_track": 9},
    {"name": "1440K", "sides": 2, "tracks": 80, "encoding": "MFM", "sectors_per_track": 18}
  ],
  "hook_table": [
    {"index": 0, "name": "RdAddr", "default": "RdAddr~GCR"},
    {"index": 1, "name": "ReadData", "default": "ReadData~GCR"},
    {"index": 2, "name": "WriteData", "default": "WriteData~GCR"},
    {"index": 3, "name": "Seek", "default": "Seek+4"},
    {"index": 4, "name": "Format", "default": "Format~Vol"},
    {"index": 5, "name": "WriteTrk", "default": "WriteTrk~GCR"},
    {"index": 6, "name": "Verify", "default": "Verify~GCR"},
    {"index": 7, "name": "Vector", "default": "Vector+4"}
  ],
  "constants": {
    "A35DRIVER": "0x3400",
    "A35LGTH": "0x2200 (8704 bytes)",
    "DATA_BANK": "0xE1",
    "MAXDRIVS": 2,
    "MAXSEEKS": 4,
    "MAXRET": 150,
    "TOTCYLS": 80
  },
  "call_graph": "mermaid:Data Flow: Block Read",
  "memory_range": {"start": "0xFF3400", "end": "0xFF55FF", "size": "8704 bytes"},
  "validation_signature": "5A 8E FC C0 D4 A9 E1"
}
-->

## Legacy AppleDisk 3.5 Driver Documentation (Merged)

Source: Apple IIGS ROM (bank $FF firmware)
ROM Address: $FF3400 - $FF55FF (~8KB)
Version: $3000

### Overview

The AppleDisk 3.5 driver provides 3.5" floppy disk support for the Apple IIGS, handling both:
- **GCR (Group Coded Recording)** - 400K and 800K formats (Sony mechanism)
- **MFM (Modified Frequency Modulation)** - 1440K HD format (FDHD/SuperDrive)

The driver interfaces with both the **IWM** (Integrated Woz Machine) for GCR operations and the **ISM** (Integrated Sequencer Machine, part of the SWIM chip) for MFM operations.

### Memory Layout

#### ROM Code ($FF3400-$FF55FF)

| Address Range | Size | Function | Description |
|---------------|------|----------|-------------|
| $FF3400-$FF34FF | 256 | Entry/Init | DSONY_ENTRY, initialization code |
| $FF3500-$FF36FF | 512 | Tables | Nibblize/denibblize tables, hook/mark tables |
| $FF3700-$FF38FF | 512 | Command Dispatch | VECTOR, function table, status handlers |
| $FF3900-$FF3CFF | 1024 | Block I/O | READBLK, WRITEBLK, FastBufr, block mapping |
| $FF3D00-$FF40FF | 1024 | Read Routines | RDADDR, READDATA, DirectRead, MFM read |
| $FF4100-$FF44FF | 1024 | Write Routines | WRITEPREP, WRITEDATA, MFM write, MERGEIT |
| $FF4500-$FF4DFF | 2304 | Subroutines | Format, seek, motor control, utilities |
| $FF4E00-$FF55FF | 2048 | Format/Misc | Track format, raw read, ISM support |

### Entry Points

#### Main Entry Point

**DSONY_ENTRY** - Called from SmartPort driver
```
Input:  X-reg = unit number from SmartPort firmware
        Zero page $42-$62 = command parameters
Output: Carry clear = success
        Carry set = error, A = error code
```

The entry point:
1. Sets up DBR, CYA, enables 3.5" drive
2. Checks for cold start (power1 flag)
3. On cold start: initializes format values, hooks, marks, configures drives
4. Routes to command handler via VECTOR

#### Command Dispatch (VECTOR)

The VECTOR routine examines CMDCODE and routes to the appropriate handler:

| Command | Code | Handler | Description |
|---------|------|---------|-------------|
| Status | $00 | STATUS | Get device status |
| Read | $01 | READBLK | Read 512-byte block |
| Write | $02 | WRITEBLK | Write 512-byte block |
| Format | $03 | FORMATVOL | Format disk |
| Control | $04 | CONTROL | Device control |
| Init | $05 | INITCMD | Initialize/enumerate |
| MacRead | $08 | MACREAD | Macintosh 524-byte read |
| MacWrite | $09 | MACWRITE | Macintosh 512-byte write |
| SetFmtOpt | $0A | SETFMTOPT | Set format options |
| GetFmtOpt | $0B | GETFMTOPT | Get format options |
| RawRead | $0C | RAWREAD | Raw track read |

### Disk Formats

#### GCR Format (400K/800K)

GCR uses variable-speed rotation zones with different sectors per track:

| Zone | Tracks | Sectors/Track | Total Sectors |
|------|--------|---------------|---------------|
| 0 | 0-15 | 12 | 192 (×2 for DS) |
| 1 | 16-31 | 11 | 176 (×2 for DS) |
| 2 | 32-47 | 10 | 160 (×2 for DS) |
| 3 | 48-63 | 9 | 144 (×2 for DS) |
| 4 | 64-79 | 8 | 128 (×2 for DS) |

**400K**: Single-sided, 800 blocks total
**800K**: Double-sided, 1600 blocks total

#### GCR Sector Layout

```
┌──────────────┬──────────────┬──────────────┬──────────────┐
│ Address Mark │ Address Data │  Data Mark   │  Data Field  │
│  D5 AA 96    │ Vol,Trk,Sect │  D5 AA AD    │ 512 bytes    │
│              │ Side,Cksum   │              │ + checksum   │
└──────────────┴──────────────┴──────────────┴──────────────┘
```

**Address Field** (GCR):
- Marks: $D5, $AA, $96
- Data: Checksum, Format, Side, Sector, Track (nibblized)
- Bitslip: $DE, $AA

**Data Field** (GCR):
- Marks: $D5, $AA, $AD
- Sector nibble (verify)
- 699 nibbles (524 bytes × 4/3 encoding)
- 4 checksum nibbles
- Bitslip marks

#### MFM Format (1440K)

MFM uses constant-speed rotation with 18 sectors per track:

| Parameter | Value |
|-----------|-------|
| Tracks | 80 |
| Sides | 2 |
| Sectors/Track | 18 |
| Bytes/Sector | 512 |
| Total Blocks | 2880 |

#### MFM Sector Layout

```
┌───────┬──────────┬─────────────┬───────┬──────────┬─────────────┐
│ Sync  │ Addr Mark│ Address Data│  Gap  │Data Mark │ Data Field  │
│ 12×00 │ A1 A1 A1 │ Cyl,Head,   │ 22×4E │ A1 A1 A1 │ 512 bytes   │
│       │ FE       │ Sect,Size   │       │ FB       │ + CRC       │
└───────┴──────────┴─────────────┴───────┴──────────┴─────────────┘
```

**Index Mark**: $C2, $C2, $C2, $FC
**Address Mark**: $A1, $A1, $A1, $FE + Cyl, Head, Sector, Size, CRC(2)
**Data Mark**: $A1, $A1, $A1, $FB + 512 data bytes, CRC(2)

### Read Operations

#### Block Read Flow

```
READBLK
   │
   ├─► SensnChk ──► Check DIP, DSW, WP
   │
   ├─► MountVol ──► Mount if needed (detect format)
   │
   ├─► BlockChk ──► Validate block number
   │
   ├─► BlkMap ───► Convert block to Cyl/Side/Sector
   │
   ├─► FastBufr ─► Check if direct read possible
   │
   ├─► MotorOn ──► Enable drive motor
   │
   ├─► Seek ─────► Position head
   │
   └─► Read Loop:
       │
       ├─► RdAddr ───► Read address field
       │   ├─► RdAddr~GCR (GCR mode)
       │   └─► mfmRdAddr (MFM mode)
       │
       ├─► Verify ───► Check Cyl/Side/Sector match
       │
       └─► ReadData ─► Read data field
           ├─► ReadData~GCR (GCR mode)
           │   ├─► Standard read to buffers
           │   └─► DirectRead (fast path)
           └─► mfmReadData (MFM mode)
```

#### GCR Read Address (RdAddr~GCR)

1. Wait for drive ready (WaitRdyTO)
2. Set IWM to read mode with proper head select
3. Search for address marks ($D5, $AA, $96)
4. Read and denibblize 5 bytes: checksum, format, side, sector, track
5. Verify checksum (XOR of data bytes = 0)
6. Verify bitslip marks ($DE, $AA)
7. Extract double-sided flag from format byte

#### GCR Read Data (ReadData~GCR)

Standard read (to triple buffers):
1. Search for data marks ($D5, $AA, $AD)
2. Verify sector number matches
3. Read 175 groups of 4 nibbles:
   - Extra bits nibble (contains high bits of next 3 bytes)
   - Three data nibbles
4. Denibblize using 8-to-6 conversion
5. Store to BUF1, BUF2, BUF3 ($0C00-$0EFF)
6. Read and verify 4 checksum nibbles
7. Verify bitslip marks
8. Call MERGEIT to combine buffers to user buffer

#### Direct Read (DirectRead)

Optimized path when user buffer is in fast RAM:
1. Skip intermediate buffers
2. Write directly to [cmdbuffl] pointer
3. Requires buffer not span bank boundary
4. Requires buffer not in shadowed slow RAM ($E0-$E1, $00-$01 with shadowing)

#### MFM Read Address (mfmRdAddr)

1. Wait for drive ready
2. Select ISM via SelectISM
3. Start read action (IsmMode1W bit 3)
4. Poll IsmHndShR for marks
5. On $A1 mark: verify $A1, $A1, $FE sequence
6. Read cylinder, head, sector, size bytes
7. Read and verify CRC (ISM calculates automatically)
8. Leave ISM selected for subsequent data read

#### MFM Read Data (mfmReadData)

1. Clear ISM FIFO, start read action
2. Search for $A1 mark within 50 bytes
3. Verify $A1, $A1, $FB sequence
4. Read 512 bytes directly to user buffer via [cmdbuffl]
5. Read and verify CRC
6. Deselect ISM, return to IWM mode

### Write Operations

#### Block Write Flow

```
WRITEBLK
   │
   ├─► WritePrep ─► Split data into triple buffers
   │               Generate checksum
   │
   ├─► SensnChk ──► Check DIP, DSW, WP (must not be protected)
   │
   ├─► BlockChk ──► Validate block number
   │
   ├─► BlkMap ───► Convert block to Cyl/Side/Sector
   │
   ├─► MotorOn ──► Enable drive motor
   │
   ├─► Seek ─────► Position head
   │
   └─► Write Loop:
       │
       ├─► RdAddr ───► Read address field (find sector)
       │
       ├─► Verify ───► Check Cyl/Side/Sector match
       │
       └─► WriteData ─► Write data field
           ├─► WriteData~GCR (GCR mode)
           └─► mfmWriteData (MFM mode)
```

#### Write Preparation (WRITEPREP)

Splits 512-byte user data into three nibble buffers:
1. Read user data via [cmdbuffl]
2. Distribute bytes across BUF1, BUF2, BUF3 with XOR interleaving
3. Generate running checksum (csuma, csumb, csumc)
4. Calculate 4th checksum byte (wcsum)
5. Pre-nibblize first 3 data bytes (prime the write pump)

#### GCR Write Data (WriteData~GCR)

1. Set IWM to write mode (L6SET, L7SET)
2. Write sync byte ($FF)
3. Write data marks (from datamarks table)
4. Write sector number (nibblized)
5. Write 174 groups:
   - Extra bits (high bits of 3 data bytes)
   - Three nibblized data bytes
6. Write 4 checksum nibbles
7. Write bitslip marks
8. Wait for write underrun
9. Return to read mode (L7CLR)

#### MFM Write Data (mfmWriteData)

1. Set ISM phase lines to avoid index pulse crosstalk
2. Enable ISM write mode
3. Write sync bytes (12 × $00)
4. Write mark bytes ($A1, $A1, $A1) using IsmMarkW
5. Write data byte ($FB) using IsmDataW
6. Write 512 data bytes from [cmdbuffl]
7. Write CRC (IsmCRCW triggers automatic CRC generation)
8. Write gap bytes
9. Verify no underrun error
10. Disable write mode

#### Data Merge (MERGEIT)

Combines triple buffer data back to contiguous user buffer:
1. Switch to native mode (16-bit index)
2. Read from BUF1, BUF2, BUF3 in rotation
3. Write to [cmdbuffl] in reverse order (511→0)
4. Handles both 512-byte (normal) and 524-byte (Mac) formats

### Format Operations

#### Format Volume (FORMATVOL/Format~Vol)

1. Reset ejected bit, check drive status
2. Detect media type via MEDIAADR sense bit
3. For FDHD with HD media: configure for MFM 1440K
4. For DD media: configure for GCR 800K
5. Turn on motor, recalibrate head
6. Format track loop:
   - Write track (WriteTrk~GCR or mfmWriteTrk)
   - Verify track
   - Advance to next track/side
7. Update volume status

#### GCR Track Format (WriteTrk~GCR)

1. Build track skeleton in SECTBUF
2. Write self-sync bytes
3. For each sector:
   - Write address field
   - Write data field (initially all $FA)
   - Write gap bytes
4. Interleave sectors according to XLEAVDEF

#### MFM Track Format (mfmWriteTrk)

1. Write gap4a (80 × $4E)
2. Write index mark ($C2 × 3, $FC)
3. Write gap1 (50 × $4E)
4. For each of 18 sectors:
   - Write sync field (12 × $00)
   - Write address mark ($A1 × 3, $FE)
   - Write address data (Cyl, Head, Sector, Size)
   - Write CRC
   - Write gap2 (22 × $4E)
   - Write data mark ($A1 × 3, $FB)
   - Write data field (512 × $FA)
   - Write CRC
   - Write gap3 (101 × $4E)
5. Write gap4b to fill track

### Seek and Motor Control

#### Seek

1. Calculate delta from current cylinder (CURCYL)
2. Set direction (DIRINADR or DIROUTADR)
3. Step head (STEP0ADR, STEP1ADR) for each track
4. Wait for head settle
5. Update CURCYL

#### Recalibrate (RECAL)

1. Step head outward (toward track 0) up to RECALTRKS times
2. Monitor TK0ADR sense bit for track 0 detection
3. Set CURCYL = 0
4. Build denibblize table if needed

#### Motor Control

**MotorOn**: Enables motor via MTRONADR, waits for spin-up
**MotorOff**: Starts motor timeout via DESELECT

### Status Operations

#### Basic Status (BASICSTAT)

Returns device status byte:
```
Bit 7: Online (1=online)
Bit 6: (reserved)
Bit 5: Write protected (1=protected)
Bit 4: DIP (disk in place)
Bit 3-0: (reserved)
```

Plus block count for volume:
- 400K: 800 blocks
- 800K: 1600 blocks
- 1440K: 2880 blocks

#### Device Information Block (STATDIB)

Returns extended device information:
- Device status byte
- Block count (3 bytes)
- Device name string ("DISK 3.5")
- Device type ($01)
- Device subtype ($C0)
- Version ($1020)

### ISM (SWIM) Support

#### ISM Selection

**SelectISM**: Switches SWIM chip from IWM mode to ISM mode
**DeSelectISM**: Returns to IWM mode
**EnableISM**: Enables ISM with 16 MHz clock
**SetMFMParms**: Configures timing parameters for MFM

#### ISM Mode Bits (IsmMode0W/IsmMode1W)

| Bit | Name | Description |
|-----|------|-------------|
| 3 | ACTION | Start/stop read/write action |
| 4 | WRITE | Enable write mode |
| 0 | FIFO | Toggle to clear FIFO |

#### ISM Handshake (IsmHndShR)

| Bit | Meaning |
|-----|---------|
| 7 | Data/mark available |
| 6 | FIFO has room (write mode) |
| 5 | Error condition |

### Copy Protection Hooks

The driver provides hooks at $E10F6D allowing copy protection software to intercept operations:

| Hook | Purpose |
|------|---------|
| RDADDRHOOK | Intercept address field reads |
| READDATAHOOK | Intercept data field reads |
| WRITEDATAHOOK | Intercept data field writes |
| SEEKHOOK | Intercept seek operations |
| FORMATHOOK | Intercept format operations |
| WRITETRKHOOK | Intercept track writes |
| VERIFYHOOK | Intercept verify operations |
| VECTORHOOK | Intercept command dispatch |

#### Hook Table Structure

Each hook entry is 8 bytes (2 × JMP long):
- Primary entry: JMP to hook routine
- Secondary entry: JMP to original routine

Default hooks point back to the standard driver routines.

### Raw Read Support

**RAWREAD** command ($0C) provides low-level track access:

#### Pattern Match Mode (sector=0)

Searches for byte pattern on track, returns subsequent data:
- Input: Pattern bytes (up to 16), read count
- Output: Bytes following pattern match

#### Sector Match Mode (sector≠0)

Finds specific sector, returns raw data:
- Input: Track, sector number, read count
- Output: Raw address field + data

### Error Handling

#### Retry Logic

```
Read/Write Block:
   MAXSEEKS (4) seek retries
   MAXRET (150) sector retries
   RCLTHRESH (75) triggers recalibrate
   SKRCLTHRSH (2) triggers recalibrate on seek errors
```

#### Error Mapping

| Internal Error | ProDOS Code | Description |
|----------------|-------------|-------------|
| Address timeout | $27 | I/O error |
| Data checksum | $27 | I/O error |
| Bitslip error | $27 | I/O error |
| Seek error | $27 | I/O error |
| Write protected | $2B | Write protected |
| No drive | $28 | No device |
| Disk offline | $2F | Offline |
| Bad block number | $2D | Bad block |
| Disk switched | $2E | Media changed |

### Fast Buffer Detection (FastBufr)

Determines if user buffer qualifies for DirectRead optimization:

**Fast (DirectRead allowed)**:
- Bank $02+ (not $00, $01, $E0, $E1)
- No bank boundary crossing
- Not in shadowed memory regions

**Slow (standard triple-buffer)**:
- Bank $00/$01 with shadowing enabled
- Bank $E0/$E1 (I/O space)
- Buffer spans bank boundary
- Macintosh 524-byte mode

### References

- AD35driver.aii - Main assembly
- equates.aii - Equate definitions
- mainline.aii - Entry and dispatch
- read.aii - Read routines
- write.aii - Write routines
- subroutines.aii - Support routines
- Apple IIGS Hardware Reference - IWM/SWIM documentation
- Apple IIGS Firmware Reference - 3.5" disk interface

