# Memory Manager Equates (Tool #02)

| Property | Value |
|----------|-------|
| Component | Memory Manager Equates (Tool #02) |
| ROM Versions | 3.0 ($0300) |
| Source Files | `GSToolbox/MM/mm.equates.asm`, `GSToolbox/MM/mm.asm` |


Source: `GSToolbox/MM/mm.equates.asm`, `GSToolbox/MM/mm.asm`
Version: 3.0 ($0300)

## Version and Constants

| Name | Value | Description |
|------|-------|-------------|
| Version | $0300 | Version 3.0 |
| nil | $0000 | Nil pointer value |
| true | $FFFF | Boolean true |
| false | $0000 | Boolean false |

## Owner IDs

| Name | Value | Description |
|------|-------|-------------|
| BusyID | $0000 | Non-existent/busy RAM |
| RDiskID | $0001 | RAM disk memory |
| SaveID | $00FF | Saved through hard reset |
| HandleID | $F0FF | ID for creating handles |

## Bank $E1 Memory Layout

### Memory Manager RAM ($E115FE-$E11AFF)

| Address | Name | Description |
|---------|------|-------------|
| $E115FE | MMRam | Beginning of MM RAM |
| $E115FE | PowerFlag | Power-up flag (high byte set to 0 by monitor) |
| $E11AFF | MMRamEnd | Last byte of MM RAM |

### Segment List Pointers ($E11600-$E1161F)

| Address | Name | Description |
|---------|------|-------------|
| $E11600 | MemList | Head of used segments list |
| $E11604 | PurgeList | Head of purged (empty) handles list |
| $E11608 | FreeList | Head of free memory list |
| $E1160C | Mem01 | Beginning of bank 1 |
| $E11610 | Mem02 | Beginning of bank 2 |
| $E11614 | MemE0 | Beginning of bank E0 |
| $E11618 | MemE1 | Beginning of bank E1 |
| $E1161C | MemFF | Last segment |
| $E11620 | GHSize | Handle size global |
| $E11624 | NumBanks | Number of 64K banks in machine |

### Search Optimization ($E11628-$E1163F)

| Address | Name | Description |
|---------|------|-------------|
| $E11628 | LastLowHandle | Last handle found searching upward |
| $E1162C | LastHighHandle | Last handle found searching downward |
| $E11630 | NewHandleCount | Count of NewHandle calls |
| $E11634 | ShortCutCount | Count of shortcut successes |
| $E11638 | FirstOOMPtr | First out-of-memory routine pointer |

### RAM Disk Equates ($E11640-$E1167F)

| Address | Name | Description |
|---------|------|-------------|
| $E11640 | BlockSize | Maximum size in blocks (word) |
| $E11642 | CurDiskSize | Current disk size in bytes (long) |
| $E11646 | DiskHandles | Pointer to disk handles (ROM 01) |
| $E1164A | FormatFlag | Format flag ($FFFF = formatted) |
| $E1167E | PendingSysBeep2 | SysBeep2/GetNextEvent flag |

### Patchable Vectors ($E11680-$E116BF)

| Address | Name | Description |
|---------|------|-------------|
| $E11680 | MMPatcher | Relink RAM-based MM |
| $E11684 | WarmStart | Warm start vector |
| $E11688 | Link | Link vector |
| $E1168C | CleanUp | Cleanup vector |
| $E11690 | Search | Search vector |
| $E11694 | CheckFit | Check fit vector |
| $E11698 | Realloc | Realloc vector |
| $E1169C | GetFree | Get free memory vector |
| $E116A0 | CreateHandles | Create handles vector |
| $E116A4 | MoveData | Move data vector |
| $E116A8 | SearchFail | Search fail vector |
| $E116AC | Compact | Compact vector |
| $E116B0 | Purge | Purge vector |
| $E116B4 | UserPurge | User purge callback vector |
| $E116B8 | Restart | Restart vector |

Vector table size: `VLen = 4*15-2 = 58 bytes`

### Handle Buffer ($E11700-$E11AFF)

| Address | Name | Description |
|---------|------|-------------|
| $E11700 | HandleBuf | Handle table (up to ~48 handles) |

## Other Bank $E1 Equates

| Address | Name | Description |
|---------|------|-------------|
| $E10064 | IncBusyFlg | Increment busy flag (scheduler semaphore) |
| $E10068 | DecBusyFlg | Decrement busy flag |
| $E100CB | IrqActive | Byte != 0 if in interrupt |

## Battery RAM Equates

| Address | Name | Description |
|---------|------|-------------|
| $E102F6 | MinDiskParm | Minimum RAM disk parameter |
| $E102F7 | MaxDiskParm | Maximum RAM disk parameter ($0-$10) |

## Debug Locations (Bank $FE)

| Address | Name | Description |
|---------|------|-------------|
| $FEFFFC | NewDebugLoc | Debug location for NewHandle |
| $FEFFF8 | DisposeDebugLoc | Debug location for DisposeHandle |

## Handle Data Structure (20 bytes)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | Hndl_Addr | 4 | Pointer to actual memory block |
| $04 | Hndl_Attr | 2 | Handle attributes |
| $06 | Hndl_Owner | 2 | Segment owner ID |
| $08 | Hndl_Size | 4 | Size of allocated block |
| $0C | Hndl_Prev | 4 | Previous handle in chain |
| $10 | Hndl_Next | 4 | Next handle in chain |

`HSize = 20 bytes per handle`

## Handle Attributes

| Bit | Name | Value | Description |
|-----|------|-------|-------------|
| 15 | Attr_Locked | $8000 | Handle cannot be moved |
| 14 | Attr_Fixed | $4000 | Allocate at specific location (not movable) |
| 13 | Attr_System | $2000 | System handle |
| 12 | Attr_Handle | $1000 | Block contains handles |
| 9-8 | Attr_Purge | $0300 | Purge level (0-3) |
| 4 | Attr_NoCross | $0010 | May not cross bank boundary |
| 3 | Attr_NoSpec | $0008 | May not use special memory |
| 2 | Attr_Page | $0004 | Page-aligned allocation |
| 1 | Attr_Addr | $0002 | Fixed address |
| 0 | Attr_Bank | $0001 | Fixed bank |

### Purge Levels

| Level | Description |
|-------|-------------|
| 0 | Unpurgeable (cannot be released) |
| 1 | Low priority purgeable |
| 2 | Medium priority purgeable |
| 3 | High priority purgeable (first to be purged) |

## Error Codes ($02xx)

| Name | Value | Description |
|------|-------|-------------|
| MFullErr | $0201 | Memory full error |
| NilErr | $0202 | Operation on a nil handle |
| NotNilErr | $0203 | Operation on a non-nil handle |
| LockErr | $0204 | Operation on a locked block |
| PurgeErr | $0205 | Attempt to purge unpurgeable block |
| HandleErr | $0206 | Invalid handle inputted |
| IDErr | $0207 | Invalid owner ID |
| AttrErr | $0208 | Invalid attributes |
| OOMQueueDamaged | $0209 | Out-of-memory queue is damaged |

## Out-of-Memory Queue

| Name | Value | Description |
|------|-------|-------------|
| QueueSignature | $A55A | Signature for OOM queue entries |

## Zero Page Layout

| Offset | Name | Description |
|--------|------|-------------|
| +1 | error | Error code |
| +3 | addr | Source address |
| +3 | Source | (alias for addr) |
| +7 | attr | Attributes |
| +7 | Dest | Block move destination (alias) |
| +9 | owner | Owner ID |
| +11 | size | Size |
| +11 | Count | (alias for size) |
| +15 | hndl1 | Handle 1 |
| +19 | hndl2 | Handle 2 |
| +19 | TempCount | Temp counter (can't be hndl1 for compact) |
| +23 | hndl | Working handle |
| +27 | addr1 | Address 1 |
| +31 | addr2 | Address 2 |
| +35 | Retry | Retry counter |
| +37 | ZPSize | Size of zero page usage |
| +37 | numparms | Number of parameters |
| +39 | return | User's 2 return addresses (6 bytes) |
| +45 | parms | Parameters start here |

### Parameter Locations

| Offset | Name | Description |
|--------|------|-------------|
| parms | ParmHndl | Input handle for most calls |
| parms+12 | ResHndl | Handle returned by NewHandle / input for ReallocHandle |

## Protocol Converter Equates (RAM Disk)

### Zero Page (Real Zero Page)

| Address | Name | Description |
|---------|------|-------------|
| $42 | PCBuffer | 3 bytes of buffer pointer |
| $45 | PCCommand | Protocol converter command |
| $47 | PCBufferH | 4th byte of buffer pointer |
| $48 | PCBlockNum | Block number |
| $48 | PCStatCode | Status/control code |
| $50 | PCStatByte | Error code |
| $51 | PCXferCount | Bytes transferred count |

### ProDOS Flag

| Address | Name | Description |
|---------|------|-------------|
| $00BF00 | ProFlag | != 0 for ProDOS |

### Protocol Converter Error Codes

| Name | Value | Description |
|------|-------|-------------|
| PCBadCmd | $01 | Bad command number |
| PCBadCtl | $21 | Bad control or status code |
| PCIOErr | $27 | I/O error |
| PCNoDrive | $28 | No device error |
| PCBadBlk | $2D | Bad block number |

### DIB Length

| Name | Value | Description |
|------|-------|-------------|
| DIBLen | 21 | Length of Device Information Block |

## References

- GSToolbox/MM/mm.asm
- GSToolbox/MM/mm.equates.asm
- Apple IIGS Toolbox Reference Volume 1