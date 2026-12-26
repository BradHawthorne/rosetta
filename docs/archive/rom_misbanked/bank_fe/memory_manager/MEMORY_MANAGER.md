# Memory Manager Documentation (Tool #02)

| Property | Value |
|----------|-------|
| Component | Memory Manager Documentation (Tool #02) |
| Location | Bank $FE (Toolbox) |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/MM/` |


Source: `GSToolbox/MM/`
ROM Location: Bank $FE (Toolbox)
Version: 3.0

## Overview

The Memory Manager provides handle-based dynamic memory allocation for the Apple IIGS. Written by Rich Williams (January 1986), it manages all application and system memory through relocatable handles.

### Key Features

1. **Handle-based allocation** - Memory blocks referenced indirectly through handles
2. **Automatic compaction** - Relocates unlocked blocks to reduce fragmentation
3. **Purging support** - Releases low-priority memory under pressure
4. **User ID tracking** - Associates memory with owners for cleanup
5. **RAM Disk integration** - Tool #13 shares memory manager infrastructure
6. **Out-of-Memory callbacks** - Applications can register OOM handlers

## Handle Architecture

### Handle Concept

```
Application                  Handle Table                Memory
┌─────────┐                 ┌───────────┐              ┌─────────┐
│ Handle  │────────────────►│ Hndl_Addr │─────────────►│ Data    │
│ (4 B)   │                 │ Hndl_Attr │              │ Block   │
└─────────┘                 │ Hndl_Owner│              └─────────┘
                            │ Hndl_Size │
   Double                   │ Hndl_Prev │──► Previous handle
   indirection              │ Hndl_Next │──► Next handle
   allows                   └───────────┘
   relocation               20 bytes each
```

### Handle Structure (20 bytes)

| Offset | Field | Size | Description |
|--------|-------|------|-------------|
| $00 | Hndl_Addr | 4 | Pointer to actual memory block |
| $04 | Hndl_Attr | 2 | Attribute flags |
| $06 | Hndl_Owner | 2 | Owner user ID |
| $08 | Hndl_Size | 4 | Allocated size |
| $0C | Hndl_Prev | 4 | Previous handle in chain |
| $10 | Hndl_Next | 4 | Next handle in chain |

### Handle Attributes

```
Bit 15 ($8000) = Locked    - Cannot be moved during compaction
Bit 14 ($4000) = Fixed     - Allocated at specific location
Bit 13 ($2000) = System    - System memory (not disposed on app quit)
Bit 12 ($1000) = Handle    - Block contains other handles
Bit 9-8 ($0300) = Purge    - Purge level (0=none, 1-3=priority)
Bit 4  ($0010) = NoCross   - Cannot cross bank boundary
Bit 3  ($0008) = NoSpec    - Cannot use special memory
Bit 2  ($0004) = Page      - Page-aligned (256-byte boundary)
Bit 1  ($0002) = Addr      - Fixed address
Bit 0  ($0001) = Bank      - Fixed bank
```

## Memory Lists

The Memory Manager maintains several linked lists for efficient memory management:

### List Structure

```
$E11600 (MemList)       $E11604 (PurgeList)     $E11608 (FreeList)
      │                       │                       │
      ▼                       ▼                       ▼
┌─────────────┐         ┌─────────────┐         ┌─────────────┐
│ Used Handle │         │ Purged Hndl │         │ Free Memory │
│ (has data)  │         │ (no data)   │         │ Block       │
└──────┬──────┘         └──────┬──────┘         └──────┬──────┘
       │                       │                       │
       ▼                       ▼                       ▼
      ...                     ...                     ...
```

### Global Pointers

| Address | Name | Purpose |
|---------|------|---------|
| $E11600 | MemList | Active allocated handles |
| $E11604 | PurgeList | Purged (empty) handles |
| $E11608 | FreeList | Free memory blocks |
| $E1160C-$E1161C | Mem01-MemFF | Bank boundary markers |

## Allocation Strategy

### NewHandle Algorithm

```
NewHandle(size, userID, attributes, location):
  1. Get a free handle from handle table
  2. Search for free space:
     a. Check FreeList for suitable block
     b. Search MemList for gap between handles
  3. If not found:
     a. Compact memory (move unlocked handles)
     b. Search again
     c. If still not found, purge handles
     d. Search again
  4. If found:
     a. Split block if larger than needed
     b. Initialize handle fields
     c. Link into MemList
  5. Return handle or MFullErr
```

### Search Optimization

The MM uses `LastLowHandle` and `LastHighHandle` to accelerate searches:

```
SearchUpFast:
  Start from LastLowHandle instead of beginning
  Update LastLowHandle when handle found

SearchDownFast:
  Start from LastHighHandle instead of end
  Update LastHighHandle when handle found
```

### Bank Considerations

```
65816 Memory Layout:
  Bank $00: Main memory (with I/O hole at $C000-$CFFF)
  Bank $01: Main memory (with I/O shadow)
  Bank $02-$7F: Expansion RAM
  Bank $E0: Slow RAM / I/O
  Bank $E1: Slow RAM / Toolbox data
  Bank $FF: ROM

Constraints:
  - Handles can span banks unless Attr_NoCross set
  - Fixed allocations honor Location parameter
  - Page-aligned enforces 256-byte boundaries
  - NoSpec avoids special memory regions
```

## Compaction and Purging

### CompactMem

Moves unlocked handles to create contiguous free space:

```
CompactMem:
  For each bank:
    1. Find lowest unlocked handle
    2. Move it down to fill gap
    3. Update handle's Hndl_Addr
    4. Repeat until no gaps remain
```

### PurgeMem

Releases purgeable handles until enough memory is free:

```
PurgeMem(needed):
  While free < needed:
    1. Find handle with highest purge level
    2. Free its memory (keep handle)
    3. Move handle to PurgeList
    4. Check if enough memory freed
```

### Purge Levels

| Level | Description |
|-------|-------------|
| 0 | Unpurgeable - never released |
| 1 | Low priority - released last |
| 2 | Medium priority |
| 3 | High priority - released first |

## Out-of-Memory Queue

Applications can register callbacks for low-memory situations:

```
AddToOOMQueue(procPtr):
  Add procedure to OOM callback list

DeleteFromOOMQueue(procPtr):
  Remove procedure from OOM list

When memory allocation fails:
  1. Call each OOM callback
  2. Callback can free memory
  3. Retry allocation
```

## RAM Disk Integration (Tool #13)

The RAM Disk tool is integrated into the Memory Manager:

### RAM Disk Globals

| Address | Name | Description |
|---------|------|-------------|
| $E11640 | BlockSize | Maximum size in 512-byte blocks |
| $E11642 | CurDiskSize | Current size in bytes |
| $E11646 | DiskHandles | Handle chain (ROM 01 chunked storage) |
| $E1164A | FormatFlag | $FFFF if formatted |

### RAM Disk Commands

| Call | Number | Description |
|------|--------|-------------|
| ExecPCCmd | $0A0D | Execute protocol converter command |
| GetDiskSize | $0C0D | Get current RAM disk size |

Protocol converter commands provide ProDOS-compatible block I/O.

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| MMBootInit | $0102 | Boot-time initialization |
| MMStartUp | $0202 | Application startup |
| MMShutDown | $0302 | Application shutdown |
| MMVersion | $0402 | Get version ($0300) |
| MMReset | $0502 | Reset memory manager |
| MMStatus | $0602 | Get active status |

### Handle Allocation

| Call | Number | Parameters | Description |
|------|--------|------------|-------------|
| NewHandle | $0902 | Size, ID, Attr, Loc | Create new handle |
| ReallocHandle | $0A02 | Size, ID, Attr, Loc, Hndl | Reallocate purged handle |
| RestoreHandle | $0B02 | Handle | Restore purged handle |
| DisposeHandle | $1002 | Handle | Free handle and memory |
| DisposeAll | $1102 | UserID | Dispose all handles for ID |

### Handle Manipulation

| Call | Number | Parameters | Description |
|------|--------|------------|-------------|
| GetHandleSize | $1802 | Handle | Get allocated size |
| SetHandleSize | $1902 | Size, Handle | Resize handle |
| FindHandle | $1A02 | Pointer | Find handle for pointer |
| CheckHandle | $1E02 | Handle | Verify handle validity |

### Locking

| Call | Number | Parameters | Description |
|------|--------|------------|-------------|
| HLock | $2002 | Handle | Lock handle |
| HLockAll | $2102 | UserID | Lock all handles for ID |
| HUnlock | $2202 | Handle | Unlock handle |
| HUnlockAll | $2302 | UserID | Unlock all for ID |

### Purging

| Call | Number | Parameters | Description |
|------|--------|------------|-------------|
| SetPurge | $2402 | Level, Handle | Set purge level |
| SetPurgeAll | $2502 | Level, UserID | Set purge for all |
| PurgeHandle | $1202 | Handle | Purge specific handle |
| PurgeAll | $1302 | UserID | Purge all for ID |

### Memory Info

| Call | Number | Description |
|------|--------|-------------|
| FreeMem | $1B02 | Get total free memory |
| MaxBlock | $1C02 | Get largest free block |
| TotalMem | $1D02 | Get total memory |
| RealFreeMem | $2F02 | Get real free memory |
| CompactMem | $1F02 | Compact memory |

### Data Transfer

| Call | Number | Parameters | Description |
|------|--------|------------|-------------|
| BlockMove | $2B02 | Src, Dest, Count | Copy memory |
| PtrToHand | $2802 | Ptr, Size, Handle | Copy to handle |
| HandToPtr | $2902 | Handle, Ptr, Size | Copy from handle |
| HandToHand | $2A02 | Src, Dest | Copy handle to handle |

### OOM Queue

| Call | Number | Description |
|------|--------|-------------|
| AddToOOMQueue | $0C02 | Register OOM callback |
| DeleteFromOOMQueue | $0D02 | Unregister OOM callback |

## Patchable Vectors

The MM provides patchable vectors for customization:

| Vector | Address | Default | Purpose |
|--------|---------|---------|---------|
| MMPatcher | $E11680 | XMMPatcher | Relink RAM-based MM |
| WarmStart | $E11684 | XWarmStart | Warm start handler |
| Link | $E11688 | XLink | Link handle to list |
| CleanUp | $E1168C | XCleanUp | Cleanup after operation |
| Search | $E11690 | XSearch | Search for free space |
| CheckFit | $E11694 | XCheckFit | Check if block fits |
| Realloc | $E11698 | XRealloc | Reallocate memory |
| GetFree | $E1169C | XGetFree | Get free handle |
| CreateHandles | $E116A0 | XCreateHandles | Create handle entries |
| MoveData | $E116A4 | XMoveData | Move data block |
| SearchFail | $E116A8 | XSearchFail | Handle search failure |
| Compact | $E116AC | XCompact | Compact memory |
| Purge | $E116B0 | XPurge | Purge handles |
| UserPurge | $E116B4 | XUserPurge | User purge callback |
| Restart | $E116B8 | XRestart | Restart handler |

## Version History

| Version | Date | Author | Changes |
|---------|------|--------|---------|
| 1.0 | Jan 1986 | Rich Williams | Original implementation |
| 1.1 | - | - | Restart fixes, purge in ROM |
| 2.0 | Sep 1986 | Rich Williams | Patches integrated, BlockMove fixes |
| 3.0 | 1988 | Steven Glass | MAX conversion, search optimization |

### Key Changes in 3.0

- Added `LastLowHandle` and `LastHighHandle` for search optimization
- `SearchUpFast` and `SearchDownFast` for faster allocation
- `CheckRecent` validates cached handles after dispose
- Debug locations at $FEFFFC and $FEFFF8
- Out-of-Memory queue support

## Source Files

| File | Description |
|------|-------------|
| mm.asm | Complete Memory Manager source |
| mm.equates.asm | Handle structure and constants |
| mm.macros | Macro definitions |
| mm.loader.asm | Standalone loader |
| peeker.asm | Memory peeker utility |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Tool Locator | Routes MM calls, allocates WAPT |
| All Tools | Use MM for data structures |
| RAM Disk (#13) | Shares MM infrastructure |
| GS/OS | Uses MM for buffers |
| Applications | Primary memory allocation API |

## References

- GSToolbox/MM/*.asm
- Apple IIGS Toolbox Reference Volume 1
- Apple IIGS Toolbox Reference Volume 3