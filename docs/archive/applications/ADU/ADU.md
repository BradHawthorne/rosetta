# ADU - Advanced Disk Utility

## Overview

The Advanced Disk Utility (ADU) is a comprehensive disk management application for Apple IIGS. Written by Darryl Lovato, it provides formatting, partitioning, initialization, verification, and information display for all types of storage devices.

Key Features:
1. **Disk formatting** - Initialize new disks
2. **Partitioning** - Create disk partitions (SCSI)
3. **Erase** - Quick erase volumes
4. **Zero** - Secure wipe disk data
5. **Info** - Display device information
6. **Multi-format** - Support for multiple file systems

## Version History

```
Development Timeline:
  12/7/87  - v.1 created (erase & init only)
  1/29/88  - Complete rewrite, size halved
  5/9/88   - Partition support added
  5/12/88  - Zero and Info operations added
  5/20/88  - Pre-alpha release
  6/1/88   - Alpha release
  6/13/88  - Alpha 2
  6/24/88  - Alpha 3
  7/1/88   - Beta 1
  7/13/88  - Beta 2
  7/20/88  - Beta 3
  7/27/88  - Beta 4
  8/1/88   - Beta 5
  8/8/88   - Beta 6
  8/15/88  - Final release

Author: Darryl Lovato
Copyright: Apple Computer Inc. 1987-1988
```

## Screen Configuration

```
Display Settings:
  ScreenMode = $80     - 640 mode
  MaxX       = 640     - Maximum X coordinate
  MaxScan    = 160     - Maximum scan line size
```

## Menu Structure

```
Menu IDs:
  AppleMenuID = 300
    AboutItem = 301
  FileMenuID  = 400
    InitItem  = 401
    QuitItem  = 409
```

## Main Dialog Controls

```
Dialog Control IDs:
  mainDlog    = $1001 - Main window
  MEraseBut   = $0002 - Erase button
  MTitleTxt   = $0003 - Title text
  MDiskBut    = $0005 - Disk button
  MStatTxt    = $0008 - Status text
  MPartBut    = $0009 - Partition button
  MCancelBut  = $000A - Cancel button
  MInitBut    = $000B - Initialize button
  MZeroBut    = $000C - Zero button
  MInfoBut    = $000D - Info button
```

## Partition Map Structure

```
Partition Record (512 bytes):
┌─────────────────────────────────────────────────────────────────────────┐
│ Offset │ Name            │ Size │ Description                          │
├────────┼─────────────────┼──────┼──────────────────────────────────────┤
│ $00    │ pmSig           │ 2    │ Signature ($504D)                    │
│ $02    │ pmSigPad        │ 2    │ Reserved                             │
│ $04    │ pmMapBlkCount   │ 4    │ Blocks in partition map              │
│ $08    │ pmPyPartStart   │ 4    │ First physical block                 │
│ $0C    │ pmPartBlkCount  │ 4    │ Blocks in partition                  │
│ $10    │ pmPartName      │ 32   │ Partition name                       │
│ $30    │ pmPartType      │ 32   │ Partition type string                │
│ $50    │ pmLgDataStart   │ 4    │ First logical data block             │
│ $54    │ pmDataCnt       │ 4    │ Data area block count                │
│ $58    │ pmPartStatus    │ 4    │ Partition status                     │
│ $5C    │ pmLgBootStart   │ 4    │ First logical boot block             │
│ $60    │ pmBootSize      │ 4    │ Boot code size (bytes)               │
│ $64    │ pmBootLoad      │ 4    │ Boot load address                    │
│ $68    │ pmBootLoad2     │ 4    │ Additional load info                 │
│ $6C    │ pmBootEntry     │ 4    │ Boot entry point                     │
│ $70    │ pmBootEntry2    │ 4    │ Additional entry info                │
│ $74    │ pmBootCkSum     │ 4    │ Boot checksum                        │
│ $78    │ pmProcessor     │ 16   │ Processor type string                │
│ $88    │ pmBootSpecific  │ 376  │ Boot-specific data                   │
└─────────────────────────────────────────────────────────────────────────┘

Partition Constants:
  pMapSizeBlks = 64  - Partition map blocks
  drvrSizeBlks = 32  - Driver partition blocks
  sysPartCount = 5   - System partition count
```

## Driver Descriptor Map (DDM)

```
DDM Record (512 bytes):
┌─────────────────────────────────────────────────────────────────────────┐
│ Offset │ Name         │ Size │ Description                             │
├────────┼──────────────┼──────┼─────────────────────────────────────────┤
│ $00    │ sbSig        │ 2    │ Signature ($4552 Mac order)             │
│ $02    │ sbBlockSize  │ 2    │ Device block size                       │
│ $04    │ sbBlkCount   │ 4    │ Total blocks on device                  │
│ $08    │ sbDevType    │ 2    │ Device type (internal)                  │
│ $0A    │ sbDevID      │ 2    │ Device ID (internal)                    │
│ $0C    │ sbData       │ 4    │ Data (internal)                         │
│ $10    │ sbDrvrCount  │ 2    │ Number of driver descriptors            │
│ $12    │ sbDDs        │ 488  │ Driver descriptors (61 x 8)             │
└─────────────────────────────────────────────────────────────────────────┘

Driver Descriptor (8 bytes):
  ddBlock (4) - First block of driver
  ddSize  (2) - Driver size in blocks
  ddType  (2) - System type (1=Mac, $F=IIGS)
```

## Device Information

```
D_Info Parameter Block:
  pCount          - Parameter count
  devNumber       - Device number
  devname         - Device name pointer
  characteristics - Device characteristics
  totalBlocks     - Total block count
  slotNum         - Slot number
  unitNum         - Unit number
  version         - Driver version
  devID           - Device ID
  headlink        - Head link
  forwardlink     - Forward link

Device Characteristics:
  ReadAllowed    = $0020
  WriteAllowed   = $0040
  BlockDevice    = $0080
```

## GS/OS Error Codes

```
Volume Errors:
  IOError       = $27 - I/O error
  NoDevice      = $28 - Device not found
  OtherOS       = $52 - Non-ProDOS disk
  NoDiskInDrive = $2F - No media
  NoError       = $00 - Success
```

## File System Support

```
Format Options:
  proDOSfsID    = $0001 - ProDOS format
  fFormatEdit   = $8000 - Name is editable
  fFormatSelect = $4000 - FS selectable
```

## Resource Types

```
Resource IDs:
  rSCSIDrvr     = $4D61 - SCSI driver
  rSCSIDescDrvr = $5E72 - SCSI descriptor driver
  rWindParam1   = $800E - Window parameters
```

## Device Types

```
Device Icon Types:
  Floppy    - 5.25" floppy disk
  Three     - 3.5" disk
  harddisk  - Hard disk
  ramdisk   - RAM disk
  cd        - CD-ROM
  tape      - Tape drive
  appletalk - Network volume
  partition - Disk partition
  cdPartition - CD partition
  other     - Unknown device
  lockicon  - Locked indicator
  unlockicon - Unlocked indicator
```

## Files

| File | Description |
|------|-------------|
| Globals.pii | Global variables and types |
| Init.pii | Initialization |
| Event.pii | Event handling |
| Dialog.pii | Dialog management |
| Menu.pii | Menu handling |
| Guts.pii | Core operations |
| ListMgr.pii | List management |
| Utils.pii | Utility routines |
| Data.aii | Assembly data |
| OS.aii | GS/OS interface |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| GS/OS | Disk I/O |
| SCSI Manager | SCSI operations |
| Window Manager | UI windows |
| Dialog Manager | Dialogs |
| List Manager | Device lists |
