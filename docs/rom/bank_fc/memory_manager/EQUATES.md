# Memory Manager Equates

| Property | Value |
|----------|-------|
| Component | Memory Manager Equates |
| Address Range | $FC0000 - $FC1FFF |
| Size | 8,192 bytes |


ROM Banks: $FC (Tool #02)
Verified against: Apple IIGS ROM

## Tool Information

| Equate | Value | Description |
|--------|-------|-------------|
| MemoryTool | $02 | Memory Manager tool number |
| MM_DISPATCH | $E10200 | Toolbox dispatch entry for Memory Manager |

## Function Numbers

All function calls use: `LDX #$xxYY` where `xx` = function, `YY` = tool ($02).

| Equate | Value | Function |
|--------|-------|----------|
| _MMBootInit | $0102 | Boot initialization (ROM only) |
| _MMStartUp | $0202 | Get User ID |
| _MMShutDown | $0302 | Dispose all for User ID |
| _MMVersion | $0402 | Get MM version |
| _MMReset | $0502 | Reset (not implemented) |
| _MMStatus | $0602 | Get MM status |
| _NewHandle | $0902 | Allocate relocatable block |
| _HLock | $0A02 | Lock handle |
| _HUnlock | $0B02 | Unlock handle |
| _SetPurge | $0F02 | Set purge level |
| _DisposeHandle | $1002 | Free handle |
| _GetHandleSize | $1802 | Get block size |
| _SetHandleSize | $1902 | Resize block |
| _DereferenceHandle | $1A02 | Validate and get master pointer |
| _FreeMem | $1B02 | Get free memory |
| _MaxBlock | $1C02 | Get largest free block |
| _TotalMem | $1D02 | Get total managed memory |
| _NewPointer | $1E02 | Allocate fixed block |
| _DisposePointer | $1F02 | Free fixed block |
| _PtrToHand | $2802 | Copy pointer data to new handle |
| _HandToPtr | $2902 | Copy handle data to existing pointer |
| _HandToHand | $2A02 | Copy handle to new handle |
| _BlockMove | $2B02 | Copy memory (handles overlapping) |
| _DisposeAll | $1102 | Free all for User ID |
| _PurgeAll | $1302 | Purge all for User ID |
| _CheckHandle | $1602 | Validate handle |

## Handle Attribute Bits

| Equate | Value | Bit | Description |
|--------|-------|-----|-------------|
| attrLocked | $0001 | 0 | Block cannot be moved |
| attrFixed | $0001 | 0 | Synonym for attrLocked |
| attrPurge1 | $0004 | 2 | Purgeable priority 1 (first) |
| attrPurge2 | $0008 | 3 | Purgeable priority 2 |
| attrPurge3 | $0010 | 4 | Purgeable priority 3 (last) |
| attrNoCross | $0020 | 5 | No bank boundary crossing |
| attrNoSpec | $0040 | 6 | No special memory |
| attrPage | $0080 | 7 | Page-align ($xx00) |
| attrAddr | $0100 | 8 | Use location hint |
| attrBank | $0200 | 9 | Allocate in specific bank |

## Purge Levels

| Equate | Value | Description |
|--------|-------|-------------|
| noPurge | $0000 | Not purgeable |
| purge1 | $0001 | First to be purged |
| purge2 | $0002 | Second priority |
| purge3 | $0003 | Last to be purged |

## Error Codes

| Equate | Value | Description |
|--------|-------|-------------|
| memErr | $0201 | Generic memory error |
| memFullErr | $0202 | Insufficient memory available |
| idErr | $0203 | Invalid or unknown User ID |
| handleErr | $0204 | Invalid handle passed |
| nilHandleErr | $0205 | NULL handle passed |
| emptyErr | $0206 | Handle purged (empty) |
| attrErr | $0207 | Invalid attributes specified |

## User ID Type Codes

Bits 15-12 of User ID identify the owner type:

| Equate | Value | Description |
|--------|-------|-------------|
| appType | $0000 | Application |
| cdaType | $1000 | Classic Desk Accessory |
| ndaType | $2000 | New Desk Accessory |
| initType | $3000 | INIT/Extension |
| driverType | $4000 | Device driver |
| toolType | $5000 | Toolbox tool |
| gsosType | $6000 | GS/OS component |
| systemType | $7000 | System software |

## Block Header Offsets

Every allocated block has a 16-byte header:

| Equate | Offset | Size | Description |
|--------|--------|------|-------------|
| blkSize | $00 | 4 | Total block size (includes header) |
| blkMaster | $04 | 4 | Pointer back to master pointer |
| blkUserID | $08 | 2 | Owner's User ID |
| blkAttr | $0A | 2 | Block attributes |
| blkReserved | $0C | 4 | Reserved/alignment |
| blkData | $10 | ... | User data starts here |

## Free Block Offsets

Free blocks are linked in a list:

| Equate | Offset | Size | Description |
|--------|--------|------|-------------|
| freeSize | $00 | 4 | Size of free block |
| freeNext | $04 | 4 | Pointer to next free block |

## System Globals (Bank $00)

| Equate | Address | Description |
|--------|---------|-------------|
| HeapStart | $E11600 | Start of managed heap |
| HeapEnd | $E11604 | End of managed heap |
| FreeList | $E11608 | Head of free block list |
| MasterTable | $E1160C | Start of master pointer table |
| MaxMasters | $E11610 | Maximum master pointer entries |

## Memory Limits

| Equate | Value | Description |
|--------|-------|-------------|
| MinBlockSize | $0020 | Minimum allocation (32 bytes) |
| HeaderSize | $0010 | Block header overhead (16 bytes) |
| MaxAllocSize | $00FF0000 | Maximum single allocation (~16MB) |
