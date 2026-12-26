# AppleDisk 3.5 Driver Function Map

| Property | Value |
|----------|-------|
| Component | AppleDisk 3.5 Driver Function Map |
| Location | Bank $FF |
| Address Range | $FF3400 - $FF55FF |
| Size | 8,704 bytes |
| ROM Versions | 3.0 |
| Source Files | Apple IIGS ROM (bank $FF firmware) |
| Component Version | $3000 |

Source: Apple IIGS ROM (bank $FF firmware)
ROM Base Address: $FF3400
Version: $3000

## Entry Points and Main Functions

### Primary Entry

| Label | Relative | Description |
|-------|----------|-------------|
| DSONY_ENTRY | +$0000 | Main entry point from SmartPort |
| WARMSTART | +$0030 | Warm start (skip initialization) |
| MAINLINE | +$0040 | Main command processing loop |

### Initialization

| Label | Relative | Description |
|-------|----------|-------------|
| INITFORMAT | +$0060 | Initialize format values (interleave, sides) |
| INITHOOKS | +$0070 | Initialize copy protection hooks |
| INITMARKS | +$0080 | Initialize mark tables (address/data marks) |
| NO_DRIVES | +$0090 | Error: no drives detected |
| SET_ERR | +$0095 | Set error code and return |

## Command Dispatch

### Vector and Tables

| Label | Relative | Description |
|-------|----------|-------------|
| VECTOR | +$0200 | Command dispatch routine (via VectorHook) |
| SKIPCLRSB | +$0250 | Skip status byte clear |
| ILLCMDCODE | +$0260 | Illegal command code error |
| CMDOKAY | +$0270 | Command code validated |
| FLAGPCERR | +$0280 | Parameter count error |
| GOFORIT | +$0290 | Execute command handler |
| CLOSERTS | +$02A0 | Close and return |
| FNTABLE | +$02B0 | Function pointer table |
| PARMCTAB | +$02D0 | Parameter count table |

### Command Handlers

| Label | Relative | Description |
|-------|----------|-------------|
| STATUS | +$0300 | Status command handler |
| READBLK | +$0400 | Read block handler |
| WRITEBLK | +$0480 | Write block handler |
| FORMATVOL | (subr) | Format volume handler |
| CONTROL | (subr) | Control command handler |
| INITCMD | (subr) | Init/DefID command handler |
| MACREAD | (subr) | Macintosh 524-byte read |
| MACWRITE | (subr) | Macintosh write handler |
| SETFMTOPT | (subr) | Set format options |
| GETFMTOPT | (subr) | Get format options |
| RAWREAD | (write.aii) | Raw track read |

## Status Routines

| Label | Relative | Description |
|-------|----------|-------------|
| SCTABLE | +$0320 | Status code dispatch table |
| BASICSTAT | +$0340 | Basic device status |
| STATDIB | +$0380 | Device Information Block |
| STATDEV | +$03C0 | Device status table |
| GET_VARS | (subr) | Get variable area dump |
| GET_BUFF_ADDR | (subr) | Get buffer addresses |
| STAT_EXIT | +$03F0 | Status call exit |
| STATMASKS | +$03F8 | Status bit masks |

## Read/Write Block Common

| Label | Relative | Description |
|-------|----------|-------------|
| RDWR | +$0420 | Common read/write entry |
| WRITE_ENTRY | +$0490 | Write data preparation entry |
| MORESEEK | +$0500 | Seek retry loop |
| ARECAL | +$0510 | Recalibrate before seek |
| ASEEK | +$0520 | Seek to cylinder |
| OOPSEEK | +$0530 | Seek error handler |
| TRYMORE | +$0540 | Retry sector operation |
| RDWRERR | +$0550 | Read/write fatal error |
| RWCKRC | +$0560 | Check recal threshold |
| GRABHEADR | +$0570 | Read address field |
| SIDESOKAY | +$0580 | Side verified |
| RIGHTCYL | +$0590 | Cylinder verified |
| RIGHTSIDE | +$05A0 | Side match confirmed |
| DOWRITE | +$05C0 | Execute write operation |
| SBSET | +$05D0 | Set status byte |
| SKIPSTOW | +$05E0 | Skip data store |
| FASTBUFR | +$0600 | Fast buffer detection |
| CHKPGSLOW | +$0640 | Check page for slow memory |

## Address Field Read

### GCR Address Read (read.aii)

| Label | Relative | Description |
|-------|----------|-------------|
| RDADDR | +$0800 | Read address field dispatch |
| RdAddr~GCR | +$0810 | GCR read address (hook entry) |
| RMB | +$0830 | Search for address marks |
| RMC | +$0835 | Mark check loop |
| RMA | +$0840 | Wait for byte ready |
| RMD | +$0860 | Read sector info bytes |
| RME | +$0880 | Read bitslip mark 1 |
| RMF | +$0890 | Read bitslip mark 2 |
| RMERR | +$08A0 | Address read error |
| NEVERRDY | +$08B0 | Drive not ready error |
| RDMODE | +$08C0 | Set IWM read mode |

### MFM Address Read (read.aii)

| Label | Relative | Description |
|-------|----------|-------------|
| mfmRdAddr | +$0A00 | MFM read address field |
| @nowRdy | +$0A20 | Drive ready, start read |
| @IndexMark | +$0A40 | Index mark detected |
| @reAction | +$0A60 | Restart read action |
| @neveraMark | +$0A10 | Timeout, no marks found |
| mfmIndexMarks | +$0AF0 | Index mark sequence ($C2,$C2,$FC) |
| mfmAddrMarks | +$0AF4 | Address mark sequence ($FE,$A1,$A1) |
| mfmDataMarks | +$0AF8 | Data mark sequence ($FB,$A1,$A1,$A1) |

## Data Field Read

### GCR Data Read (read.aii)

| Label | Relative | Description |
|-------|----------|-------------|
| READDATA | +$0900 | Read data field dispatch |
| ReadData~GCR | +$0910 | GCR read data (hook entry) |
| RMXB | +$0920 | Search for data marks |
| RMXC | +$0925 | Mark check loop |
| RMXA | +$0930 | Wait for byte |
| RDA | +$0940 | Verify sector mark |
| RDAAA | +$0950 | Data marks found |
| RDE | +$0960 | Read nibble group (C byte) |
| RDB | +$0970 | Read extra bits nibble |
| RDC | +$0980 | Read A nibble |
| RDD | +$0990 | Read B nibble |
| RDF | +$09A0 | Read checksum extras |
| RDG | +$09B0 | Read checksum bytes |
| RDH | +$09C0 | Read bitslip marks |
| DCSUMERR | +$09D0 | Data checksum error |
| DBSERR | +$09E0 | Data bitslip error |
| READERR | +$09F0 | Read error exit |

### Direct Read (read.aii)

| Label | Relative | Description |
|-------|----------|-------------|
| DIRECTREAD | +$0B00 | Direct read to user buffer |
| @PG1LOOP | +$0B40 | First 256 bytes loop |
| @GO | +$0B80 | Extra bits nibble |
| @PG2LOOP | +$0BC0 | Second 256 bytes loop |

### MFM Data Read (read.aii)

| Label | Relative | Description |
|-------|----------|-------------|
| mfmReadData | +$0C00 | MFM read data field |
| @err | +$0C20 | MFM read error |
| @errxit | +$0CF0 | MFM read error exit |

## Write Routines

### Write Preparation (write.aii)

| Label | Relative | Description |
|-------|----------|-------------|
| WRITEPREP | +$0D00 | Prepare data for write |
| WPTOP | +$0D10 | Main write prep loop |
| WP4 | +$0D20 | Shift checksum C |
| WP1 | +$0D30 | Process byte A |
| WP2 | +$0D40 | Process byte B |
| WP3 | +$0D50 | Loop control |

### GCR Data Write (write.aii)

| Label | Relative | Description |
|-------|----------|-------------|
| WRITEDATA | +$0E00 | Write data field dispatch |
| WriteData~GCR | +$0E10 | GCR write data (hook entry) |
| WD00 | +$0E20 | Write data marks loop |
| WD0 | +$0E25 | Wait for IWM ready |
| SNDB1 | +$0E30 | Send sector number |
| WDC | +$0E40 | Write C nibble |
| WDL | +$0E45 | Wait for IWM ready |
| WDB | +$0E50 | Write extra bits nibble |
| WDA | +$0E55 | Wait for IWM ready |
| WDM | +$0E60 | Write A nibble, wait |
| WDK | +$0E70 | Write B nibble, wait |
| WDG | +$0E80 | Write checksum nibbles |
| WDD | +$0E85 | Wait for IWM ready |
| WDF | +$0E90 | Write bitslip marks |
| WDE | +$0E95 | Wait for IWM ready |
| WDH | +$0EA0 | Wait for write underrun |

### MFM Data Write (write.aii)

| Label | Relative | Description |
|-------|----------|-------------|
| mfmWriteData | +$0F00 | MFM write data field |

### Data Merge (write.aii)

| Label | Relative | Description |
|-------|----------|-------------|
| MERGEIT | +$1000 | Merge triple buffers to user |
| @512 | +$1030 | 512-byte merge loop |
| @50 | +$1040 | Main merge loop entry |
| @524 | +$1020 | 524-byte Mac format loop |
| @10 | +$1025 | Mac format loop entry |
| @90 | +$1080 | Exit and restore state |

## Raw Read (write.aii)

| Label | Relative | Description |
|-------|----------|-------------|
| RAWREAD | +$1100 | Raw track read entry |
| PATRNRAWRD | +$1180 | Pattern match raw read |
| SECTRAWRD | +$1200 | Sector match raw read |

## Subroutines (subroutines.aii)

### Format Routines

| Label | Relative | Description |
|-------|----------|-------------|
| FORMATVOL | (subr) | Format volume entry |
| Format~Vol | (subr) | Format volume (hook entry) |
| WriteTrk~GCR | (subr) | Write GCR track |
| mfmWriteTrk | (subr) | Write MFM track |
| Verify~GCR | (subr) | Verify GCR track |

### Seek and Motor

| Label | Relative | Description |
|-------|----------|-------------|
| SEEK | (subr) | Seek to cylinder |
| RECAL | (subr) | Recalibrate to track 0 |
| MOTORON | (subr) | Turn motor on |
| MOTOROFF | (subr) | Turn motor off |
| WAITMS | (subr) | Wait milliseconds |
| WAITRDYTO | (subr) | Wait ready with timeout |

### Sense and Enable

| Label | Relative | Description |
|-------|----------|-------------|
| ENBLDRIVX | (subr) | Enable drive X |
| ENBLNSENS | (subr) | Enable and sense status |
| SENSNDCHK | (subr) | Sense and check status |
| READBIT | (subr) | Read sense bit |
| WRITEBIT | (subr) | Write control bit |

### Volume Management

| Label | Relative | Description |
|-------|----------|-------------|
| MOUNTVOL | (subr) | Mount volume (detect format) |
| BLOCKCHK | (subr) | Check block number valid |
| BLKMAP | (subr) | Map block to cyl/side/sector |
| UNKVOLX | (subr) | Mark volume type unknown |
| OFFLINEX | (subr) | Mark volume offline |
| CLEARDWS | (subr) | Clear disk switch flag |

### ISM/SWIM Support

| Label | Relative | Description |
|-------|----------|-------------|
| SELECTISM | (subr) | Select ISM mode |
| DESELECTISM | (subr) | Deselect ISM (return to IWM) |
| ENABLEISM | (subr) | Enable ISM with 16MHz clock |
| SETMFMPARMS | (subr) | Set MFM timing parameters |
| SELECTIWM | (subr) | Select IWM mode |

### Control and Init

| Label | Relative | Description |
|-------|----------|-------------|
| CONTROL | (subr) | Control command handler |
| INITCMD | (subr) | Init command handler |
| CONFIGURE | (subr) | Configure drives |
| EJECT | (subr) | Eject disk |
| SETHOOK | (subr) | Set copy protection hook |
| RESETHOOK | (subr) | Reset hook to default |
| SETMARK | (subr) | Set mark table entry |
| RESETMARK | (subr) | Reset mark to default |

## Tables (mainline.aii)

### Nibble Conversion Tables

| Label | Relative | Description |
|-------|----------|-------------|
| DNIBTAB | +$0100 | Denibblize table ($96-$FF → $00-$3F) |
| NIBTAB | +$0160 | Nibblize table ($00-$3F → $96-$FF) |

### Shift Tables (read.aii)

| Label | Relative | Description |
|-------|----------|-------------|
| ASHIFT | +$0700 | A-byte extra bits shift table |
| BSHIFT | +$0740 | B-byte extra bits shift table |
| CSHIFT | +$0780 | C-byte extra bits shift table |

### Wait and Size Tables

| Label | Relative | Description |
|-------|----------|-------------|
| FMTWTAB | +$00A0 | Format wait table |
| VOLSIZETBL | +$00B0 | Volume size table |
| DIBSTRING | +$03E0 | Device name "DISK 3.5" |

### Hook and Mark Tables

| Label | Relative | Description |
|-------|----------|-------------|
| HOOKTAB | +$01A0 | Default hook table values |
| MARKTABVALS | +$01E0 | Default mark table values |

## Memory Map Summary

```
$FF3400 ┌─────────────────────────────────────┐
        │ Entry & Initialization              │
$FF3500 ├─────────────────────────────────────┤
        │ Tables (nibble, hook, mark)         │
$FF3700 ├─────────────────────────────────────┤
        │ Command Dispatch (VECTOR)           │
$FF3900 ├─────────────────────────────────────┤
        │ Block I/O (READBLK, WRITEBLK)       │
$FF3D00 ├─────────────────────────────────────┤
        │ Read Routines (GCR & MFM)           │
$FF4100 ├─────────────────────────────────────┤
        │ Write Routines (GCR & MFM)          │
$FF4500 ├─────────────────────────────────────┤
        │ Subroutines (Format, Seek, etc.)    │
$FF5600 └─────────────────────────────────────┘
        │ SmartPort Driver starts             │
```

## Hook Entry Points

The following labels are hook targets that can be redirected via the hook table at $E10F6D:

| Hook | Default Target | Description |
|------|----------------|-------------|
| RdAddrHook | RdAddr~GCR | Read address field |
| ReadDataHook | ReadData~GCR | Read data field |
| WriteDataHook | WriteData~GCR | Write data field |
| SeekHook | Seek+4 | Seek operation |
| FormatHook | Format~Vol | Format track |
| WriteTrkHook | WriteTrk~GCR | Write track |
| VerifyHook | Verify~GCR | Verify track |
| VectorHook | Vector+4 | Command dispatch |

## Notes

1. **Relative addresses** are offsets from the ROM base ($FF3400). Exact addresses may vary between ROM versions.

2. **Subroutine labels** marked "(subr)" are in `subroutines.aii` and their exact offsets depend on assembly order.

3. The **hook mechanism** allows copy protection software to intercept disk operations by modifying the JMP instructions in the hook table at $E10F6D.

4. **MFM routines** require the SWIM chip (ISM mode) and are only used on FDHD drives with HD media.

5. **Direct read** optimization bypasses the triple-buffer mechanism for improved performance with fast memory targets.

## References

- AD35driver.aii
- mainline.aii
- read.aii
- write.aii
- subroutines.aii