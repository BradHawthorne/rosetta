# equates.aii - Hardware and Software Equates

| Property | Value |
|----------|-------|
| Component | equates.aii - Hardware and Software Equates |
| Location | Bank $FF |
| Address Range | $FF3400 - $FF55FF |
| Size | 8,704 bytes |


## Purpose

This file defines all constants, hardware register addresses, timing values, error codes, and memory layouts used by the AD3.5 driver firmware. It is the single source of truth for the driver's interface to hardware and its internal data structures. Included by `AD35driver.aii` before any code files.

## File Organization

```
  equates.aii
  +---------------------------------------------------------------+
  |  1. Device Configuration Constants (MAXDRIVS, DEVTYPE, etc.)  |
  |  2. Tuning Constants (timing, retries, thresholds)            |
  |  3. MFM Format Parameters (gap sizes, sync, field sizes)      |
  |  4. Disk Geometry (TOTCYLS, SINGSIZE, DOUBSIZE)               |
  |  5. Buffer/Memory Map Addresses ($0C00-$0FFF)                 |
  |  6. IWM Register Addresses ($C0E0-$C0EF)                     |
  |  7. ISM Register Addresses ($C0E0-$C0EF, ISM mode)           |
  |  8. System Hardware Registers (DISKREG, SHADOW)               |
  |  9. SmartPort Protocol (packet markers, framing)              |
  | 10. Command Codes (CMDREAD, CMDWRITE, etc.)                   |
  | 11. Drive PAL Control/Sense Addresses                         |
  | 12. Error Codes                                               |
  | 13. Bank $E1 Variable Storage (E1_AD35VARS RECORD)            |
  | 14. Hook Table (copy-protection vectors at $E10F6D)           |
  | 15. Zero Page Work Area (AD35_ZPAGE RECORD, $42-$61)          |
  +---------------------------------------------------------------+
```

## IWM Register Map ($C0E0-$C0EF)

The IWM (Integrated Wozniak Machine) registers are memory-mapped soft-switches. Each address activates a control function when read or written.

```
  Address   Symbol       Function
  -------   ----------   ------------------------------------------
  $C0E0     CA0CLR       Control Address 0 - CLEAR (deassert)
  $C0E1     CA0SET       Control Address 0 - SET (assert) / BUSY
  $C0E2     CA1CLR       Control Address 1 - CLEAR
  $C0E3     CA1SET       Control Address 1 - SET
  $C0E4     CA2CLR       Control Address 2 - CLEAR
  $C0E5     CA2SET       Control Address 2 - SET
  $C0E6     LSTRBCLR     Latch Strobe - CLEAR (end command)
  $C0E7     LSTRBSET     Latch Strobe - SET (execute command)
  $C0E8     DESELECT     Deselect all drives
  $C0E9     SELECT       Select current drive
  $C0EA     ENABLE1      Enable drive 1 (internal)
  $C0EB     ENABLE2      Enable drive 2 (external)
  $C0EC     L6CLR        Q6=0: select data register for read
  $C0ED     L6SET        Q6=1: select status/write register
  $C0EE     L7CLR        Q7=0: read/sense mode
  $C0EF     L7SET        Q7=1: write mode

  L6/L7 Mode Matrix:
  +-------+-------+----------------------------------+
  | L6    | L7    | Function                         |
  +-------+-------+----------------------------------+
  | 0     | 0     | Read data register (disk bytes)  |
  | 1     | 0     | Read status (sense/write-prot)   |
  | 0     | 1     | (not commonly used)              |
  | 1     | 1     | Write data register              |
  +-------+-------+----------------------------------+
```

## ISM Register Map ($C0E0-$C0EF, ISM Mode)

When the SWIM chip is in ISM mode (vs IWM-compatibility mode), the same addresses provide direct access to MFM hardware, CRC generator, and enhanced control. Write and read accesses at the same address reach different physical registers.

```
  WRITE Registers (store to address):
  Address   Symbol       Function
  -------   ----------   ------------------------------------------
  $C0E0     IsmDataW     Write data byte to disk (MFM-encoded)
  $C0E1     IsmMarkW     Write mark byte ($A1 with missing clock)
  $C0E2     IsmCRCW      Write CRC to stream (action=1)
  $C0E2     IsmConfigW   Configuration register (action=0)
  $C0E3     IsmParmsW    Parameters (timer preloads, thresholds)
  $C0E4     IsmPhaseW    Phase: atomic CA0-CA2+LSTRB control
  $C0E5     IsmSetupW    Setup: GCR/MFM, clock, PLL select
  $C0E6     IsmMode0W    Mode 0: motor, head, drive select
  $C0E7     IsmMode1W    Mode 1: additional mode bits

  READ Registers (load from address):
  Address   Symbol       Function
  -------   ----------   ------------------------------------------
  $C0E8     IsmDataR     Read decoded data byte (action=1)
  $C0E8     IsmCorrR     Bit-slip correction status (action=0)
  $C0E9     IsmMarkR     Last detected mark info ($FE/$FB/$F8)
  $C0EA     IsmErrorR    Error flags (CRC, overrun, underrun)
  $C0EB     IsmParmsR    Parameters readback
  $C0EC     IsmPhaseR    Phase readback (CA0-CA2 state)
  $C0ED     IsmSetupR    Setup readback
  $C0EE     IsmModeR     Mode readback
  $C0EF     IsmHndShR    Handshake: DAT2BYTE, DAT1BYTE, SENSE
```

### ISM Handshake Register Bits ($C0EF)

```
  Bit 7: DAT2BYTE  - Data register has a byte ready (for reads)
  Bit 6: DAT1BYTE  - First data byte available
  Bit 5: SENSE     - Current state of selected sense line
  Bits 4-0: Additional handshake/status
```

## Drive PAL Address Table

The drive PAL decodes IWM control lines (CA0-CA2 + LSTRB + SELECT) into drive commands and sense queries.

### Command (Write) Addresses

```
  Address   Symbol        Function             Signal
  -------   -----------   ------------------   --------
     0      DIRINADR      Step direction IN     /DIRTN low
     1      DIROUTADR     Step direction OUT    /DIRTN high
     1      READ0ADR      Read head 0 data     (context)
     3      READ1ADR      Read head 1 data     (context)
     3      EJCT_RESET    Reset eject latch    (context)
     4      STEP0ADR      Step one track       /STEP low
     5      STEP1ADR      Step complement      /STEP
     6      DRIVMFMADR    Set MFM mode         (FDHD only)
     7      DRIVGCRADR    Set GCR mode         (default)
     8      MTRONADR      Motor ON             /MOTORON
     9      MTROFFADR     Motor OFF            /MOTORON
    13      EJECT1ADR     Eject disk           /EJECT
```

### Sense (Read) Addresses

```
  Address   Symbol        Function             Active State
  -------   -----------   ------------------   ---------------
     2      DIPADR        Disk in place        0 = disk present
     5      FDHDADR       FDHD drive type      1 = SuperDrive
     6      WPROTADR      Write protect        0 = protected
     7      MFMMODEADR    MFM mode active      1 = MFM mode
     9      SIDESADR      Double-sided         1 = two heads
    10      TK0ADR        Track zero           0 = at track 0
    11      READYADR      Drive ready          0 = ready
    12      EJCTADR       Ejected latch        0 = was ejected
    13      DRVXSTADR     Drive exists         0 = connected
    14      TACHADR       Tachometer           (speed pulses)
    15      MEDIAADR      HD media type        0 = HD capable
```

## Zero Page Layout ($42-$61)

The `AD35_ZPAGE` RECORD occupies 32 bytes of direct page, shared with SmartPort.

```
  $42  +------------------+
       | CMDBUFFL (3)     |  Buffer address (24-bit)
  $45  +------------------+
       | CMDCODE (1)      |  Command number
  $46  +------------------+
       | CMDPCOUNT (1)    |  Parameter count
  $47  +------------------+
       | (1) upper buf    |  Buffer addr bits 24-31
  $48  +------------------+
       | CMDBLOCKL (1)    |  Block number low / CMDSCODE
  $49  +------------------+
       | CMDBLOCKH (1)    |  Block number high
  $4A  +------------------+
       | CMDBLKEXTL (1)   |  Extended block bits / CMDADRS
  $4B  +------------------+
       | CMDBLKEXTH (1)   |  Extended block high
  $4C  +------------------+
       | (2) addr parms   |  3rd/4th address bytes
  $4E  +------------------+
       | CMDUNIT (1)      |  SmartPort unit number
  $4F  +------------------+
       | CSUM (1)         |  Running checksum
  $50  | CSUMC (1)        |  Partial checksum C
  $51  | CSUMB (1)        |  Partial checksum B
  $52  | CSUMA (1)        |  Partial checksum A
  $53  | WCSUM (1)        |  Write checksum
  $54  +------------------+
       | BASEPAGE (1)     |  TrkRead base page
  $55  +------------------+
       | CBYTE1 (1)       |  GCR carry byte 1 / FMTSECT
  $56  | CBYTE2 (1)       |  GCR carry byte 2
  $57  | CBYTE3 (1)       |  GCR carry byte 3
  $58  +------------------+
       | EXINDEX (1)      |  Nibble index extension
  $59  | EXINDEX2 (1)     |  Nibble index extension 2
  $5A  +------------------+
       | TEMP (1)         |  WAITMS loop counter
  $5B  | TEMP2 (1)        |  WAITMS loop counter 2
  $5C  +------------------+
       | fmtTrkretry (1)  |  Format retry counter
  $5D  +------------------+
       | BASESAVE (2)     |  TrkRead base save
  $5F  +------------------+
       | STSMOTOR (1)     |  Status motor state
  $60  +------------------+
       | (guard: must     |
  $62  | not exceed $62)  |  Compile-time overflow check
       +------------------+
```

## Bank $E1 Variable Layout ($E10F00-$E10FFF)

The `E1_AD35VARS` RECORD defines persistent storage that survives across calls.

```
  $E10F00  +---------------------------+
           | XLVTAB (18)               |  Interleave translation table
  $E10F12  +---------------------------+
           | STSSAV (12)               |  Status save (spare)
  $E10F1E  +---------------------------+
           | EXT_FLAG (1)              |  Extended command flag
  $E10F1F  | UNITCNT (1)              |  Number of attached drives
  $E10F20  +---------------------------+
           | UNITID: UNITA (1)        |  Unit number for drive 1
           |         UNITB (1)        |  Unit number for drive 2
           |         (2 spare)        |
  $E10F24  +---------------------------+
           | UNITFLAGS (4)            |  Per-drive mode flags
           |   b7=UFDBLSIDED ($80)   |    Double-sided volume
           |   b6=UFMFM ($40)        |    MFM mode active
           |   b5=UFFDHD ($20)       |    SuperDrive type
           |   b4=UFCHUKWAIT ($10)   |    Skip chuck-wait
  $E10F28  +---------------------------+
           | DRIVE (1)                |  Current drive (0/1)
           | CYL (1)                  |  Target cylinder (0-79)
           | SECTOR/TRACK (1)        |  Target sector / track count
           | SIDE (1)                 |  Target side (0/1)
           | CURNSECT (1)            |  Sectors on current track
           | CLASS (1)               |  Command class
           | SENSBITS (1)            |  Cached sense readings
           | DBLSIDED (1)            |  Double-sided flag
  $E10F30  +---------------------------+
           | SECTINFO:                |
           |   CSFND (1)             |  Address checksum found
           |   FMTFND (1)            |  Format byte found
           |   SIDEFND (1)           |  Side found
           |   SECTFND (1)           |  Sector found
           |   TRKFND (1)            |  Track found
  $E10F35  +---------------------------+
           | SEEKRET (1)             |  Last seek result
           | ADRSRET (1)             |  Last ReadAddress result
           | READRET (1)             |  Last ReadData result
           | MFMFLAG (1)             |  Current MFM mode
           | DRVTOASSIGN (1)         |  Drives pending init
  $E10F3A  +---------------------------+
           | CURCYL (4)              |  Current cyl (2 words packed)
  $E10F3E  +---------------------------+
           | VOLSTS (4)              |  Volume status (2 words)
           |   b7=VSEJCTED ($80)    |    Ejected latch set
           |   b6=VSOFFLINE ($40)   |    Volume offline
           |   b5=VSWRPROT ($20)    |    Write-protected
           |   b4-b0=volume type    |    AD400K/800K/1440K/etc.
  $E10F42  +---------------------------+
           | DRSWTCH (1)             |  Direct Read mode switch
  $E10F43  +---------------------------+
           | STATUSTAB:              |
           |   ERROR1 (1)            |  Unused (reserved)
           |   ERROR2 (1)            |  Error classification byte
           |   RETRY/ERROR3-8 (6)    |  Retry tracking
  $E10F4A  +---------------------------+
           | STATBYTE (1)            |  PC status code (b7 set)
           | PRIORSTS (1)            |  Prior status save
           | FAKEBIT (1)             |  Bank verify constant
           | TRKCNT (1)              |  TrkRead track counter
           | INTERLEAVE (1)          |  Format interleave setting
           | FORMSIDES (1)           |  Format side count
           | MAC_FLAG (1)            |  Mac 524-byte mode flag
           | FMTOPTION (4)           |  Format option data
           | MIDEJECT (1)            |  Mid-operation eject flag
  $E10F56  +---------------------------+
           | MARKTAB:                |  Address/data mark table
           |   AFDMTAB (1)           |  Data sector nibble
           |   DATAMARKS (4)         |  Data field marks
           |   SYNCTAB (5)           |  Sync pattern
           |   BSMARKS (1)           |  Bit-slip mark 0
           |   BSLIP2 (1)            |  Bit-slip mark 2
           |   BSLIP1 (1)            |  Bit-slip mark 1
           |   (5) adrguts           |  ck, fmt, side, sect, trk
           |   ADRMARKS (4)          |  Address field marks
  $E10F6D  +---------------------------+
           | HOOKS:                  |  Hook table (vectors)
           |   Length word (2)       |
           |   RDADDRHOOK (8)        |  ReadAddress hook pair
           |   READDATAHOOK (8)      |  ReadData hook pair
           |   WRITEDATAHOOK (8)     |  WriteData hook pair
           |   SEEKHOOK (8)          |  Seek hook pair
           |   FORMATHOOK (8)        |  Format hook pair
           |   WRITETRKHOOK (8)      |  WriteTrack hook pair
           |   VERIFYHOOK (8)        |  Verify hook pair
           |   VECTORHOOK (8)        |  General vector hook pair
           +---------------------------+
```

## Error Code Table

### I/O and Device Errors

| Code | Symbol | Description |
|------|--------|-------------|
| `$27` | `IOERROR` | General I/O error (retries exhausted) |
| `$28` | `NODRVERR` | No device connected |
| `$2B` | `WPERROR` | Write protect error |
| `$2D` | `IBNERROR` | Illegal block number |
| `$2E` | `DSWERROR` | Disk switched error |
| `$2F` | `OFFLINE` | Disk is offline |

### Command and Parameter Errors

| Code | Symbol | Description |
|------|--------|-------------|
| `$01` | `CMDERROR` | Illegal command type |
| `$04` | `PCOUNTERR` | Wrong parameter count |
| `$21` | `CODERROR` | Control/status code error |
| `$22` | `BCPARMCNT` | Bad control parameter count |
| `$40` | `LASTERROR` | Returned on DEFID (init) call |
| `$67` | `SOFTERROR` | Soft I/O error (retries needed) |

### Hook/Format Errors

| Code | Symbol | Description |
|------|--------|-------------|
| `$30` | `BHOOK_ERR` | Invalid hook number |
| `$31` | `BMARK_ERR` | Mark table range error |
| `$32` | `XLV_ERR` | Invalid interleave value |
| `$33` | `SIDE_ERR` | Invalid side value |
| `$34` | `UNDERRUN_ERR` | Format underrun (CPU too slow) |
| `$35` | `NOINDEX_ERR` | MFM format: no index pulse |

### ERROR2 Detail Bits

| Bit | Symbol | Meaning |
|-----|--------|---------|
| `$40` | `S1ERROR` | Spare (reserved) |
| `$20` | `ADRERROR` | Address field error |
| `$10` | `DCSERROR` | Data checksum error |
| `$08` | `DBSERROR` | Data bitslip error |
| `$04` | `SFTSKERROR` | Soft seek error (wrong track) |
| `$02` | `SEEKERROR` | Hard seek error |

## Volume Type Enumeration

| Value | Symbol | Format Description |
|-------|--------|--------------------|
| `$02` | `AD400K` | GCR 400K single-sided (Mac 400K) |
| `$04` | `AD800K` | GCR 800K double-sided (any interleave) |
| `$06` | `AD1440K` | MFM 1440K double-sided, 2:1 interleave |
| `$0A` | `AD1440K1` | MFM 1440K, 1:1 interleave (sequential) |
| `$0C` | `AD800K2` | GCR 800K, forced 2:1 interleave |

## Key Tuning Constants

| Symbol | Value | Purpose |
|--------|-------|---------|
| `TK0WAIT` | 7 | Delay per track during recalibration (~12ms/step) |
| `MOTCNTLO/HI` | 255/255 | Motor-off timeout (~2 min idle) |
| `INMUPWAIT` | 250 | Initial motor-up: 500ms for new disk |
| `STDMUPWAIT` | 50 | Standard motor-up: 100ms |
| `RECALTRKS` | 80 | Max steps during recalibration |
| `AMTOUT` | 1950 | Address mark timeout (~50ms) |
| `READTO` | 25 | Read data byte timeout |
| `FMTRETRY` | 10 | Track format retry limit |
| `EJECTRETRIES` | 3 | Eject mechanism retry limit |
| `EJECTTIMEOUT` | 195 | Eject completion wait (~1.5s) |
| `MOTORTIMEOUT` | `$78E6` | Motor-off delay (~1s grace period) |
| `MAXSEEKS` | 4 | Maximum reseek attempts |
| `MAXRET` | 150 | Maximum sector read retries |
| `RCLTHRESH` | 75 | Retry count triggering recalibration |
| `XLEAVEDEF` | 4 | Default format interleave (4:1) |
| `MAXXLV` | 8 | Maximum allowed interleave |
| `TCONSTANT` | 100 | Timing loops per ms at 2 MHz |
| `SONYPWRUP` | 230 | Drive power-up delay (~300ms) |

## MFM Track Format (1440K)

```
  +--------+------+-----------+------+
  | GAP4a  | Sync | Index     | GAP1 |
  | 80x$4E | 12x0 | Mark $FC  | 50x$4E|
  +--------+------+-----------+------+
       |
       v  (repeat 18 times for 18 sectors)
  +------+-----------+-----+------+------+-----------+----------+------+
  | Sync | Addr Mark | ID  | CRC  | GAP2 | Sync      | Data Mark| Data |
  | 12x0 | $A1x3 $FE | 4B  | 2B   |22x$4E| 12x0      |$A1x3 $FB| 512B |
  +------+-----------+-----+------+------+-----------+----------+------+
       |
       +---> CRC (2B) ---> GAP3 (101x$4E) ---> next sector...
       |
       v  (after last sector)
  +-------------------+
  | GAP4b (fill to    |
  | index, max 1000B) |
  +-------------------+
```

| Symbol | Value | Field |
|--------|-------|-------|
| `gapByte` | `$4E` | Gap fill byte |
| `theSync` | `$00` | Sync byte |
| `fmtFillByte` | `$FA` | Data area fill during format |
| `SpliceCnt` | 16 | Write splice timing (empirically tuned) |
| `AD1440KSectors` | 18 | Sectors per track (HD) |
| `gap4aSize` | 80 | Pre-index gap |
| `gap1Size` | 50 | Post-index gap |
| `gap2Size` | 22 | Intra-sector gap (addr-to-data) |
| `gap3Sz1440K` | 101 | Inter-sector gap (1440K) |
| `gap4bSize` | 1000 | Post-data gap (max) |
| `syncSize` | 12 | Sync field size |

## Cross-References

- **AD35driver.aii** - Includes this file; uses all symbols defined here
- **mainline.aii** - References command codes, error codes, buffer addresses
- **subroutines.aii** - References IWM/ISM registers, PAL addresses, timing constants
- **read.aii** - References buffer addresses, error codes, tuning constants
- **write.aii** - References MFM parameters, buffer addresses, mark table