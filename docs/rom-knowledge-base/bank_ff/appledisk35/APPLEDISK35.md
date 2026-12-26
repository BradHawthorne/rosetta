# Apple IIGS AppleDisk 3.5 Driver Documentation

Source: `GSFirmware/AD3.5Driver/`
ROM Address: $FF3400 - $FF55FF (~8KB)
Version: $3000

## Overview

The AppleDisk 3.5 driver provides 3.5" floppy disk support for the Apple IIGS, handling both:
- **GCR (Group Coded Recording)** - 400K and 800K formats (Sony mechanism)
- **MFM (Modified Frequency Modulation)** - 1440K HD format (FDHD/SuperDrive)

The driver interfaces with both the **IWM** (Integrated Woz Machine) for GCR operations and the **ISM** (Integrated Sequencer Machine, part of the SWIM chip) for MFM operations.

## Memory Layout

### ROM Code ($FF3400-$FF55FF)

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

## Entry Points

### Main Entry Point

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

### Command Dispatch (VECTOR)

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

## Disk Formats

### GCR Format (400K/800K)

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

### GCR Sector Layout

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

### MFM Format (1440K)

MFM uses constant-speed rotation with 18 sectors per track:

| Parameter | Value |
|-----------|-------|
| Tracks | 80 |
| Sides | 2 |
| Sectors/Track | 18 |
| Bytes/Sector | 512 |
| Total Blocks | 2880 |

### MFM Sector Layout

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

## Read Operations

### Block Read Flow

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

### GCR Read Address (RdAddr~GCR)

1. Wait for drive ready (WaitRdyTO)
2. Set IWM to read mode with proper head select
3. Search for address marks ($D5, $AA, $96)
4. Read and denibblize 5 bytes: checksum, format, side, sector, track
5. Verify checksum (XOR of data bytes = 0)
6. Verify bitslip marks ($DE, $AA)
7. Extract double-sided flag from format byte

### GCR Read Data (ReadData~GCR)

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

### Direct Read (DirectRead)

Optimized path when user buffer is in fast RAM:
1. Skip intermediate buffers
2. Write directly to [cmdbuffl] pointer
3. Requires buffer not span bank boundary
4. Requires buffer not in shadowed slow RAM ($E0-$E1, $00-$01 with shadowing)

### MFM Read Address (mfmRdAddr)

1. Wait for drive ready
2. Select ISM via SelectISM
3. Start read action (IsmMode1W bit 3)
4. Poll IsmHndShR for marks
5. On $A1 mark: verify $A1, $A1, $FE sequence
6. Read cylinder, head, sector, size bytes
7. Read and verify CRC (ISM calculates automatically)
8. Leave ISM selected for subsequent data read

### MFM Read Data (mfmReadData)

1. Clear ISM FIFO, start read action
2. Search for $A1 mark within 50 bytes
3. Verify $A1, $A1, $FB sequence
4. Read 512 bytes directly to user buffer via [cmdbuffl]
5. Read and verify CRC
6. Deselect ISM, return to IWM mode

## Write Operations

### Block Write Flow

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

### Write Preparation (WRITEPREP)

Splits 512-byte user data into three nibble buffers:
1. Read user data via [cmdbuffl]
2. Distribute bytes across BUF1, BUF2, BUF3 with XOR interleaving
3. Generate running checksum (csuma, csumb, csumc)
4. Calculate 4th checksum byte (wcsum)
5. Pre-nibblize first 3 data bytes (prime the write pump)

### GCR Write Data (WriteData~GCR)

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

### MFM Write Data (mfmWriteData)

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

### Data Merge (MERGEIT)

Combines triple buffer data back to contiguous user buffer:
1. Switch to native mode (16-bit index)
2. Read from BUF1, BUF2, BUF3 in rotation
3. Write to [cmdbuffl] in reverse order (511→0)
4. Handles both 512-byte (normal) and 524-byte (Mac) formats

## Format Operations

### Format Volume (FORMATVOL/Format~Vol)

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

### GCR Track Format (WriteTrk~GCR)

1. Build track skeleton in SECTBUF
2. Write self-sync bytes
3. For each sector:
   - Write address field
   - Write data field (initially all $FA)
   - Write gap bytes
4. Interleave sectors according to XLEAVDEF

### MFM Track Format (mfmWriteTrk)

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

## Seek and Motor Control

### Seek

1. Calculate delta from current cylinder (CURCYL)
2. Set direction (DIRINADR or DIROUTADR)
3. Step head (STEP0ADR, STEP1ADR) for each track
4. Wait for head settle
5. Update CURCYL

### Recalibrate (RECAL)

1. Step head outward (toward track 0) up to RECALTRKS times
2. Monitor TK0ADR sense bit for track 0 detection
3. Set CURCYL = 0
4. Build denibblize table if needed

### Motor Control

**MotorOn**: Enables motor via MTRONADR, waits for spin-up
**MotorOff**: Starts motor timeout via DESELECT

## Status Operations

### Basic Status (BASICSTAT)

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

### Device Information Block (STATDIB)

Returns extended device information:
- Device status byte
- Block count (3 bytes)
- Device name string ("DISK 3.5")
- Device type ($01)
- Device subtype ($C0)
- Version ($1020)

## ISM (SWIM) Support

### ISM Selection

**SelectISM**: Switches SWIM chip from IWM mode to ISM mode
**DeSelectISM**: Returns to IWM mode
**EnableISM**: Enables ISM with 16 MHz clock
**SetMFMParms**: Configures timing parameters for MFM

### ISM Mode Bits (IsmMode0W/IsmMode1W)

| Bit | Name | Description |
|-----|------|-------------|
| 3 | ACTION | Start/stop read/write action |
| 4 | WRITE | Enable write mode |
| 0 | FIFO | Toggle to clear FIFO |

### ISM Handshake (IsmHndShR)

| Bit | Meaning |
|-----|---------|
| 7 | Data/mark available |
| 6 | FIFO has room (write mode) |
| 5 | Error condition |

## Copy Protection Hooks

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

### Hook Table Structure

Each hook entry is 8 bytes (2 × JMP long):
- Primary entry: JMP to hook routine
- Secondary entry: JMP to original routine

Default hooks point back to the standard driver routines.

## Raw Read Support

**RAWREAD** command ($0C) provides low-level track access:

### Pattern Match Mode (sector=0)

Searches for byte pattern on track, returns subsequent data:
- Input: Pattern bytes (up to 16), read count
- Output: Bytes following pattern match

### Sector Match Mode (sector≠0)

Finds specific sector, returns raw data:
- Input: Track, sector number, read count
- Output: Raw address field + data

## Error Handling

### Retry Logic

```
Read/Write Block:
   MAXSEEKS (4) seek retries
   MAXRET (150) sector retries
   RCLTHRESH (75) triggers recalibrate
   SKRCLTHRSH (2) triggers recalibrate on seek errors
```

### Error Mapping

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

## Fast Buffer Detection (FastBufr)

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

## References

- GSFirmware/AD3.5Driver/AD35driver.aii - Main assembly
- GSFirmware/AD3.5Driver/equates.aii - Equate definitions
- GSFirmware/AD3.5Driver/mainline.aii - Entry and dispatch
- GSFirmware/AD3.5Driver/read.aii - Read routines
- GSFirmware/AD3.5Driver/write.aii - Write routines
- GSFirmware/AD3.5Driver/subroutines.aii - Support routines
- Apple IIGS Hardware Reference - IWM/SWIM documentation
- Apple IIGS Firmware Reference - 3.5" disk interface
