# AppleDisk 3.5 Driver Equates

| Property | Value |
|----------|-------|
| Component | AppleDisk 3.5 Driver Equates |
| Location | Bank $FF |
| Address Range | $FF3400 - $FF55FF |
| Size | 8,704 bytes |
| ROM Versions | 3.0 |
| Source Files | Apple IIGS ROM (bank $FF firmware) |

Source: Apple IIGS ROM (bank $FF firmware)

## IWM Registers ($C0E0-$C0EF)

The IWM (Integrated Woz Machine) provides GCR disk encoding/decoding.

| Address | Name | Description |
|---------|------|-------------|
| $C0E0 | CA0CLR | Phase 0 clear (also BSYCLR for SmartPort) |
| $C0E1 | CA0SET | Phase 0 set (also BSYSET for SmartPort) |
| $C0E2 | CA1CLR | Phase 1 clear |
| $C0E3 | CA1SET | Phase 1 set |
| $C0E4 | CA2CLR | Phase 2 clear |
| $C0E5 | CA2SET | Phase 2 set |
| $C0E6 | LSTRBCLR | Latch strobe clear |
| $C0E7 | LSTRBSET | Latch strobe set |
| $C0E8 | DESELECT | Motor off, deselect drive |
| $C0E9 | SELECT | Motor on, select drive |
| $C0EA | ENABLE1 | Enable drive 1 |
| $C0EB | ENABLE2 | Enable drive 2 |
| $C0EC | L6CLR | Q6 clear (data read) |
| $C0ED | L6SET | Q6 set (data write) |
| $C0EE | L7CLR | Q7 clear (read mode) |
| $C0EF | L7SET | Q7 set (write mode) |

## ISM Registers ($C0E0-$C0EF) - SWIM Chip

The ISM (Integrated Sequencer Machine) is part of the SWIM chip, providing MFM disk support.

### Write Registers (when ACTION=0 unless noted)

| Address | Name | Description |
|---------|------|-------------|
| $C0E0 | IsmDataW | Data register write |
| $C0E1 | IsmMarkW | Mark register write |
| $C0E2 | IsmCRCW | CRC write (ACTION=1) |
| $C0E2 | IsmConfigW | Configuration write (ACTION=0) |
| $C0E3 | IsmParmsW | Parameters write |
| $C0E4 | IsmPhaseW | Phase register write |
| $C0E5 | IsmSetupW | Setup register write |
| $C0E6 | IsmMode0W | Mode register 0 write |
| $C0E7 | IsmMode1W | Mode register 1 write |

### Read Registers

| Address | Name | Description |
|---------|------|-------------|
| $C0E8 | IsmDataR | Data register read (ACTION=1) |
| $C0E8 | IsmCorrR | Correction read (ACTION=0) |
| $C0E9 | IsmMarkR | Mark register read |
| $C0EA | IsmErrorR | Error register read |
| $C0EB | IsmParmsR | Parameters read |
| $C0EC | IsmPhaseR | Phase register read |
| $C0ED | IsmSetupR | Setup register read |
| $C0EE | IsmModeR | Mode register read |
| $C0EF | IsmHndShR | Handshake register read |

## System Registers

| Address | Name | Description |
|---------|------|-------------|
| $C031 | DISKREG | Disk control: enable 3.5", head select |
| $C035 | SHADOW | Shadow register (used by FastBufr routine) |

## Disk Format Codes

| Value | Name | Description |
|-------|------|-------------|
| $02 | AD400K | 400K single-sided GCR |
| $04 | AD800K | 800K double-sided GCR 4:1 interleave |
| $06 | AD1440K | 1440K MFM 2:1 interleave |
| $08 | (720K) | 720K MFM (if used) |
| $0A | AD1440K1 | 1440K MFM 1:1 interleave |
| $0C | AD800K2 | 800K GCR 2:1 interleave |

## Driver Constants

### Tuning Constants

| Name | Value | Description |
|------|-------|-------------|
| MAXDRIVS | $02 | Maximum drives supported |
| DEVTYPE | $01 | Device type (first device) |
| DEVSUBTYPE | $C0 | Supports extended calls + swap error checking |
| TK0WAIT | 7 | Wait per track seeked for /TK0 in recal |
| MOTCNTLO | 255 | Motor timeout low byte |
| MOTCNTHI | 255 | Motor timeout high byte |
| INMUPWAIT | 250 | 500ms first access new disk (÷2) |
| STDMUPWAIT | 50 | 100ms normal motor up wait (÷2) |
| RECALTRKS | 80 | 80 track seek max on recal |
| MAXSEEKS | 4 | Maximum of 3 reseeks |
| SKRCLTHRSH | 2 | Point in reseeks where recal occurs |
| MAXRET | 150 | Maximum sector retries |
| RCLTHRESH | 75 | Point in retries when recal occurs |
| TOTCYLS | 80 | 80 cylinders total |

### Disk Geometry

| Name | Value | Description |
|------|-------|-------------|
| SINGSIZE | 800 | 800 blocks on single-sided disk |
| DOUBSIZE | 1600 | 1600 blocks on double-sided disk |
| AD1440KSectors | 18 | 18 sectors per track on 1440K |
| XLEAVDEF | 4 | Default format interleave 4:1 |
| MAXXLV | $08 | Maximum interleave 8:1 |

### Field Timing

| Name | Value | Description |
|------|-------|-------------|
| AMTOUT | 1950 | Byte timeout for rdaddr |
| READTO | 25 | 25 bytes timeout for read data marks |
| FMTRETRY | 10 | 10 try track format |
| MOTORTIMEOUT | $78E6 | ~1 sec delay on motor off |
| DUMMYTO | 200 | One spin at 300 RPM (approx) |
| SONYPWRUP | 230 | Sony powerup=300ms, Liron=70ms |

### MFM Field Sizes

| Name | Value | Description |
|------|-------|-------------|
| gapByte | $4E | Inter/intra sector gap byte |
| theSync | $00 | Sync byte preceding each mark |
| fmtFillByte | $FA | Format byte to fill sectors |
| SpliceCnt | 16 | Splice timing constant |
| gap4aSize | 80 | Gap between index and index mark |
| gap1Size | 50 | Gap between index mark and sector 1 |
| gap2Size | 22 | Gap between address and data fields |
| gap3Sz1440K | 101 | Gap between adjacent sectors (1440K) |
| gap4bSize | 1000 | Gap from last sector to index (max) |
| syncSize | 12 | Sync field size |

## Error Codes

### ProDOS-Compatible Error Codes

| Value | Name | Description |
|-------|------|-------------|
| $01 | CMDERROR | Illegal command type |
| $04 | PCOUNTERR | Wrong number of parameters |
| $21 | CODERROR | Control/status code error (wrong media) |
| $22 | BCPARMCNT | Invalid control parameter count |
| $27 | IOERROR | I/O error |
| $28 | NODRVERR | No device connected |
| $2B | WPERROR | Write protected |
| $2D | IBNERROR | Illegal block number |
| $2E | DSWERROR | Disk switched error |
| $2F | OFFLINE | Disk is offline |
| $40 | LASTERROR | Returned on DEFID call |
| $67 | SOFTERROR | Soft I/O error ($27 + $40) |

### Hook/Mark Error Codes

| Value | Name | Description |
|-------|------|-------------|
| $30 | BHOOK_ERR | Invalid hook number |
| $31 | BMARK_ERR | Mark table range error |
| $32 | XLV_ERR | Invalid interleave |
| $33 | SIDE_ERR | Invalid side value error |
| $34 | UNDERUN_ERR | Format underrun error |
| $35 | NOINDEX_ERR | MFM format no index error |

### ERROR2 Byte Masks (Soft Error Detail)

| Value | Name | Description |
|-------|------|-------------|
| $40 | S1ERROR | Spare |
| $20 | ADRERROR | Address field error |
| $10 | DCSERROR | Data field checksum error |
| $08 | DBSERROR | Data field bitslip error |
| $04 | SFTSKERROR | Apparent mis-seek |
| $02 | SEEKERROR | Seeking error |

## Command Codes

### SmartPort Command Codes

| Value | Name | Description |
|-------|------|-------------|
| $00 | CMDSTATUS | Status command |
| $01 | CMDREAD | Read block command |
| $02 | CMDWRITE | Write block command |
| $03 | CMDFORMAT | Format command |
| $04 | CMDCONTROL | Control command |
| $05 | CMDDEFID | Init/DefID command |
| $08 | MAC_READ | Macintosh 524 block read |
| $09 | MAC_WRITE | Macintosh write call 512 bytes |
| $0A | CMDSETFMT | Set format options |
| $0B | CMDGETFMT | Get format options |
| $0C | CMDRAWRD | Raw track read |
| $0D | CMDTRFLG | (unused) |
| $40 | EXT_CMD | Extended command bit (bit 6) |

### Packet Types

| Value | Name | Description |
|-------|------|-------------|
| $80 | CMDMARK | Command packet type |
| $81 | STATMARK | Status packet type |
| $82 | DATAMARK | Data packet type |
| $C3 | PACKETBEG | Packet begin marker |
| $C8 | PACKETEND | Packet end marker |
| $80 | HOSTID | Host ID |

## Drive Sense/Control Addresses

### Command (Write) Addresses

| Value | Name | Description |
|-------|------|-------------|
| 0 | DIRINADR | Set direction in (/DIRTN=0) |
| 1 | DIROUTADR | Set direction out (/DIRTN=1) |
| 1 | READ0ADR | Read data head 0 |
| 3 | READ1ADR | Read data head 1 |
| 3 | EJCT_RESET | Reset disk ejected bit |
| 4 | STEP0ADR | Step track (/STEP=0) |
| 5 | STEP1ADR | Step track (/STEP=1) |
| 6 | DRIVMFMADR | Set drive mode to MFM |
| 7 | DRIVGCRADR | Set drive mode to GCR |
| 8 | MTRONADR | Motor on |
| 9 | MTROFFADR | Motor off |
| 13 | EJECT1ADR | Eject disk (/EJECT=1) |

### Sense (Read) Addresses

| Value | Name | Description |
|-------|------|-------------|
| 2 | DIPADR | Sense disk in place (/CSTIN) |
| 5 | FDHDADR | Read drive type bit (FDHD) |
| 6 | WPROTADR | Sense write protect (/WRTPRT) |
| 7 | MFMMODEADR | Sense drive mode (GCR/MFM) |
| 9 | SIDESADR | Sense single/dual head |
| 10 | TK0ADR | Sense recal position (/TK0) |
| 11 | READYADR | Ready to read or write |
| 12 | EJCTADR | Read disk ejected latch |
| 13 | DRVXSTADR | Sense if drive present (/DRVIN) |
| 14 | TACHADR | Sense motor speed (/TACH) |
| 15 | MEDIAADR | Sense media type (/HDMEDIA, FDHD only) |

## Zero Page Layout ($42-$62)

The command table resides at $42-$62 in Direct Page.

### Command Table (AD35_ZPAGE)

| Offset | Name | Description |
|--------|------|-------------|
| $42 | CMDTAB | Start of command table |
| $42 | CMDBUFFL | Buffer address low (3 bytes) |
| $45 | CMDCODE | Command number |
| $46 | CMDPCOUNT | Number of parameters |
| $47 | (unused) | Upper byte of buffer (bits 24-31) |
| $48 | CMDBLOCKL | Block number low (bits 0-7) |
| $49 | CMDBLOCKH | Block number (bits 8-15) |
| $48 | CMDSCODE | Status/control code (if control call) |
| $48 | CMDCOUNT | Count (if GetFmtOpts call) |
| $4A | CMDBLKEXTL | Block number extended low |
| $4B | CMDBLKEXTH | Block number extended high |
| $4A | CMDADRS | Address for ReadBytes/WriteBytes |
| $4D | CMDUNIT | Unit number |

### Driver Zero Page Work Area

| Offset | Name | Description |
|--------|------|-------------|
| $4E | CSUM | Checksum accumulator |
| $4F | CSUMC | Checksum C component |
| $50 | CSUMB | Checksum B component |
| $51 | CSUMA | Checksum A component |
| $52 | WCSUM | Write checksum |
| $53 | BASEPAGE | Used by TrkRead |
| $53 | FMTSECT | Used by mfmWriteTrk |
| $53 | CBYTE1 | Used by WritePrep, Write |
| $54 | CBYTE2 | Used by WritePrep, Write |
| $55 | CBYTE3 | Used by WritePrep, Write |
| $56 | EXINDEX | Extra bits index |
| $57 | EXINDEX2 | Extra bits index 2 |
| $58 | TEMP | Used by WAITMS |
| $59 | TEMP2 | Used by WAITMS |
| $5A | fmtTrkretry | Format track retry count |
| $5B | BASESAVE | TrkRead basepage save temp |
| $5D | STSMOTOR | Status call motorOn state at entry |

## Bank $E1 Variable Storage

The driver uses VARS_AREA in bank $E1 for persistent storage.

### E1_AD35VARS (at SECTBUF+798 = $0C00+798)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| -30 | XLVTAB | 18 | Interleave table (for MFM formatting) |
| -12 | STSSAV | 12 | Spare for now |
| +0 | EXT_FLAG | 1 | Extended command flag |
| +1 | UNITCNT | 1 | Number of units attached |
| +2 | UNITID | 4 | SmartPort UnitNo for each drive |
| +2 | UNITA | 1 | Unit A (via ENABLE1) |
| +3 | UNITB | 1 | Unit B (via ENABLE2) |
| +6 | UNITFLAGS | 4 | Flags for each drive unit mode |
| +10 | DRIVE | 1 | Current drive (0 or 1) |
| +11 | CYL | 1 | Current cylinder |
| +12 | SECTOR | 1 | Current sector |
| +12 | TRACK | 1 | Track (alias for SECTOR, used by TrkRead) |
| +13 | SIDE | 1 | Current side (0 or $80) |
| +14 | CURNSECT | 1 | Current sectors per track |
| +15 | CLASS | 1 | Disk class |
| +16 | SENSBITS | 1 | Sense bits |
| +17 | DBLSIDED | 1 | Double-sided flag |

### SECTINFO - Found Sector Information

| Offset | Name | Description |
|--------|------|-------------|
| +18 | CSFND | Checksum found |
| +19 | FMTFND | Format found |
| +20 | SIDEFND | Side found |
| +21 | SECTFND | Sector found |
| +22 | TRKFND | Track found |

### Status and Retry Counters

| Offset | Name | Description |
|--------|------|-------------|
| +23 | SEEKRET | Seek retry counter |
| +24 | ADRSRET | Address retry counter |
| +25 | READRET | Read retry counter |
| +26 | MFMFLAG | MFM mode flag (b7=MFM, b6=ISM enabled) |
| +27 | DRVTOASSIGN | Drives to assign by InitCmd |
| +28 | CURCYL | Current cylinder (long) |
| +32 | VOLSTS | Volume status (4 bytes, one per drive) |

### VOLSTS Flags

| Bit | Name | Description |
|-----|------|-------------|
| $80 | VSEJCTED | Ejected latch set |
| $40 | VSOFFLINE | Offline volume |
| $20 | VSWRPROT | Write protected volume |
| 0-4 | (type) | Volume type (400/800/720/1440K) |

### UNITFLAGS Bit Definitions

| Bit | Name | Description |
|-----|------|-------------|
| $80 | UFDBLSIDED | Double-sided volume flag |
| $40 | UFMFM | MFM mode as of last access |
| $20 | UFFDHD | FDHD drive type (MFM & GCR capable) |
| $10 | UFCHUKWAIT | No chuckwait before next access |
| 0-3 | (reserved) | Reserved for future expansion |

### Error Status Tables

| Offset | Name | Description |
|--------|------|-------------|
| +36 | STATUSTAB | Start of status table |
| +36 | ERROR1 | Error byte 1 (unused) |
| +37 | ERROR2 | Error byte 2 (soft error flags) |
| +38 | RETRY/ERROR3 | Retry counter |
| +39-43 | ERROR4-8 | Additional error bytes |
| +44 | STATBYTE | PC status code (high bit set on error) |
| +45 | PRIORSTS | Saved by EnblnSens |
| +46 | FAKEBIT | Constant in E1 used by EnblnChk |
| +47 | TRKCNT | Used by TrkRead |
| +48 | INTERLEAVE | Formatter interleave input |
| +49 | FORMSIDES | Formatter number of sides input |
| +50 | MAC_FLAG | Macintosh read/write flag |
| +51 | FMTOPTION | Format options (4 bytes) |
| +55 | MIDEJECT | Mid-eject flag |

### Mark Tables

| Offset | Name | Description |
|--------|------|-------------|
| +56 | MARKTAB | Address/data mark table start |
| +56 | AFDMTAB | Data sector nibble |
| +57 | DATAMARKS | Data field marks (4 bytes) |
| +61 | SYNCTAB | Sync table (5 bytes) |
| +66 | BSMARKS | Bitslip marks |
| +67 | BSLIP2 | Bitslip mark 2 |
| +68 | BSLIP1 | Bitslip mark 1 |
| +69 | (adrguts) | Address guts: ck, fmt, side, sect, trk |
| +74 | ADRMARKS | Address field marks (4 bytes) |

## Copy Protection Hooks ($E10F6D)

The driver provides hooks for copy protection software.

| Offset | Name | Description |
|--------|------|-------------|
| $E10F6D | HOOKS | Hook table start |
| +0 | (length) | Table length (word) |
| +2 | RDADDRHOOK | Read address hook (2 × long) |
| +10 | READDATAHOOK | Read data hook (2 × long) |
| +18 | WRITEDATAHOOK | Write data hook (2 × long) |
| +26 | SEEKHOOK | Seek hook (2 × long) |
| +34 | FORMATHOOK | Format hook (2 × long) |
| +42 | WRITETRKHOOK | Write track hook (2 × long) |
| +50 | VERIFYHOOK | Verify hook (2 × long) |
| +58 | VECTORHOOK | Command vector hook (2 × long) |

**MAXHOOK = 8** (number of hooks in table)

Each hook entry consists of two JMP long instructions (8 bytes):
- First JMP: primary hook target
- Second JMP: secondary/original target

## Buffer Addresses

| Address | Name | Size | Description |
|---------|------|------|-------------|
| $0C00 | SECTBUF | 798 | Formatter sector skeleton buffer |
| $0C00 | CTRLLIST | - | Control lists put here |
| $0C00 | STATBUF | - | Status lists built here |
| $0C00 | BUF1 | 176 | Read/write nibble buffer 1 |
| $0D00 | BUF2 | 176 | Read/write nibble buffer 2 |
| $0E00 | BUF3 | 176 | Read/write nibble buffer 3 |
| $00B0 | BUF_SIZ | - | Nibble buffer size (176 bytes) |

## GCR Nibble Tables

### Denibblize Table (DNIBTAB at DNIBTAB-$96)

Converts 7-bit GCR nibbles ($96-$FF) to 6-bit data values ($00-$3F).
Valid codes have no more than one pair of adjacent zeros and at least one adjacent one (except bit 7).

### Nibblize Table (NIBTAB)

Converts 6-bit data values ($00-$3F) to 7-bit GCR nibbles ($96-$FF).
Table is duplicated 4 times for fast indexed access.

## MFM Mark Bytes

| Sequence | Name | Description |
|----------|------|-------------|
| $C2,$C2,$C2,$FC | mfmIndexMarks | Index mark sequence |
| $A1,$A1,$A1,$FE | mfmAddrMarks | Address mark sequence |
| $A1,$A1,$A1,$FB | mfmDataMarks | Data mark sequence |

## Version

ROM driver version stored at $C5FE: `$20,$10` = Version $1020

## References

- equates.aii
- AD35driver.aii
- Apple IIGS Hardware Reference (IWM/SWIM chapters)