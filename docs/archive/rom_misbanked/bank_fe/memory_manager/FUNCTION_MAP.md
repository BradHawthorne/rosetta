# Memory Manager Function Map (Tool #02)

| Property | Value |
|----------|-------|
| Component | Memory Manager Function Map (Tool #02) |
| Tool Number | $02 |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/MM/mm.asm` |


Source: `GSToolbox/MM/mm.asm`
Tool Number: $02
Version: 3.0

## Memory Manager Call Table (MMCallTable)

| Index | Call Number | Label | Parms | Description |
|-------|-------------|-------|-------|-------------|
| 1 | $0102 | MMBootInit | 0 | Boot-time initialization |
| 2 | $0202 | MMStartUp | 4 | Application startup |
| 3 | $0302 | MMShutDown | 0 | Application shutdown |
| 4 | $0402 | MMVersion | 0 | Get version number |
| 5 | $0502 | MMReset | 0 | Reset memory manager |
| 6 | $0602 | MMStatus | 0 | Get active status |
| 7 | $0702 | NotImp | - | Not implemented |
| 8 | $0802 | NotImp | - | Not implemented |
| 9 | $0902 | NewHandle | 12 | Allocate new handle |
| 10 | $0A02 | ReallocHandle | 16 | Reallocate purged handle |
| 11 | $0B02 | RestoreHandle | 4 | Restore purged handle |
| 12 | $0C02 | AddToOOMQueue | 4 | Add OOM callback |
| 13 | $0D02 | DeleteFromOOMQueue | 4 | Remove OOM callback |
| 14 | $0E02 | NotImp | - | Not implemented |
| 15 | $0F02 | NotImp | - | Not implemented |
| 16 | $1002 | DisposeHandle | 4 | Free handle |
| 17 | $1102 | DisposeAll | 2 | Dispose all for user ID |
| 18 | $1202 | PurgeHandle | 4 | Purge specific handle |
| 19 | $1302 | PurgeAll | 2 | Purge all for user ID |
| 20-23 | - | NotImp | - | Not implemented |
| 24 | $1802 | GetHandleSize | 4 | Get handle size |
| 25 | $1902 | SetHandleSize | 8 | Set handle size |
| 26 | $1A02 | FindHandle | 4 | Find handle for pointer |
| 27 | $1B02 | FreeMem | 0 | Get free memory |
| 28 | $1C02 | MaxBlock | 0 | Get largest block |
| 29 | $1D02 | TotalMem | 0 | Get total memory |
| 30 | $1E02 | CheckHandle | 4 | Verify handle |
| 31 | $1F02 | CompactMem | 0 | Compact memory |
| 32 | $2002 | HLock | 4 | Lock handle |
| 33 | $2102 | HLockAll | 2 | Lock all for user ID |
| 34 | $2202 | HUnlock | 4 | Unlock handle |
| 35 | $2302 | HUnlockAll | 2 | Unlock all for user ID |
| 36 | $2402 | SetPurge | 6 | Set purge level |
| 37 | $2502 | SetPurgeAll | 4 | Set purge for all |
| 38 | $2602 | NotImp | - | DeRef (not implemented) |
| 39 | $2702 | NotImp | - | Not implemented |
| 40 | $2802 | PtrToHand | 10 | Copy ptr to handle |
| 41 | $2902 | HandToPtr | 10 | Copy handle to ptr |
| 42 | $2A02 | HandToHand | 8 | Copy handle to handle |
| 43 | $2B02 | BlockMove | 12 | Copy memory block |
| 44-46 | - | NotImp | - | Not implemented |
| 47 | $2F02 | RealFreeMem | 0 | Get real free memory |

## RAM Disk Call Table (RDCallTable) - Tool #13

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $010D | RDNotImp | Boot (not implemented) |
| 2 | $020D | RDNotImp | Startup (not implemented) |
| 3 | $030D | RDNotImp | Shutdown (not implemented) |
| 4 | $040D | MMVersion | Version (shares with MM) |
| 5 | $050D | RDNotImp | Reset (not implemented) |
| 6 | $060D | MMStatus | Status (shares with MM) |
| 7-9 | - | RDNotImp | Not implemented |
| 10 | $0A0D | ExecPCCmd | Execute PC command |
| 11 | $0B0D | RDNotImp | SetDiskSize (not implemented) |
| 12 | $0C0D | GetDiskSize | Get disk size |

## Internal Functions

### Initialization

| Label | Description |
|-------|-------------|
| MMBootInit | Initialize memory at boot |
| TestMem | Test available memory |
| Validate | Validate handle table |
| ScanHandles | Scan and verify handles |
| TrimFree | Trim free list |

### Dispatch Support

| Label | Description |
|-------|-------------|
| Vectors | Vector table (patchable) |
| RDLink | RAM disk link routine |
| XLink | Default link handler |
| XCleanup | Default cleanup handler |
| QuickExit | Fast exit routine |

### Handle Operations

| Label | Description |
|-------|-------------|
| NewHandle | Allocate new handle |
| DisposeHandle (DisposHandle) | Free handle and memory |
| DisposeAll (DisposAll) | Dispose all for user ID |
| ReallocHandle | Reallocate purged handle |
| RestoreHandle | Restore purged handle |
| SetHandleSize | Resize handle |
| GetHandleSize | Get handle size |
| FindHandle | Find handle for pointer |
| CheckHandle | Verify handle validity |

### Memory Management

| Label | Description |
|-------|-------------|
| FreeMem | Get total free memory |
| RealFreeMem | Get actual free memory |
| MaxBlock | Get largest contiguous block |
| TotalMem | Get total memory |
| CompactMem | Compact memory |

### Locking

| Label | Description |
|-------|-------------|
| HLock | Lock single handle |
| HLockAll | Lock all handles for user ID |
| HUnlock | Unlock single handle |
| HUnlockAll | Unlock all for user ID |

### Purging

| Label | Description |
|-------|-------------|
| SetPurge | Set purge level for handle |
| SetPurgeAll | Set purge for all handles |
| PurgeHandle | Purge specific handle |
| PurgeAll | Purge all for user ID |

### Data Transfer

| Label | Description |
|-------|-------------|
| BlockMove | Copy memory region |
| PtrToHand | Copy pointer to handle |
| HandToPtr | Copy handle to pointer |
| HandToHand | Copy handle to handle |

### OOM Queue

| Label | Description |
|-------|-------------|
| AddToOOMQueue | Register OOM callback |
| DeleteFromOOMQueue | Unregister OOM callback |

## Patchable Vector Functions (X-prefixed)

| Label | Vector | Description |
|-------|--------|-------------|
| XMMPatcher | $E11680 | Relink RAM-based MM |
| XWarmStart | $E11684 | Warm start handler |
| XLink | $E11688 | Link handle to list |
| XCleanup | $E1168C | Post-operation cleanup |
| XSearch | $E11690 | Search for free space |
| XCheckFit | $E11694 | Check if block fits |
| XRealloc | $E11698 | Reallocate memory |
| XGetFree | $E1169C | Get free handle entry |
| XCreateHandles | $E116A0 | Create new handle entries |
| XMoveData | $E116A4 | Move data block |
| XSearchFail | $E116A8 | Handle search failure |
| XCompact | $E116AC | Compact memory |
| XPurge | $E116B0 | Purge handles |
| XUserPurge | $E116B4 | User purge callback |
| XRestart | $E116B8 | Restart handler |

## Search Optimization Functions

| Label | Description |
|-------|-------------|
| SearchUpFast | Fast search from LastLowHandle |
| SearchDownFast | Fast search from LastHighHandle |
| CheckRecent | Validate cached handle pointers |

## RAM Disk Functions

| Label | Description |
|-------|-------------|
| GetDiskSize | Return current RAM disk size |
| RDFormat | Format RAM disk if needed |
| ExecPCCmd | Execute protocol converter command |
| RDRead | Read block from RAM disk |
| RDWrite | Write block to RAM disk |
| RDStatus | Get RAM disk status |

## Helper Functions

| Label | Description |
|-------|-------------|
| RemoveHandle | Remove handle from list |
| InsertHandle | Insert handle into list |
| MakeHandle | Initialize handle fields |
| CalcSize | Calculate block size |
| GetNext | Get next handle in chain |
| GetPrev | Get previous handle in chain |

## Call Conventions

### NewHandle

```
Input:
  Push result space (4 bytes)
  Push Size (long)
  Push UserID (word)
  Push Attributes (word)
  Push Location (long)

Output:
  Pop Handle (long)
```

### DisposeHandle

```
Input:
  Push Handle (long)
```

### SetHandleSize

```
Input:
  Push NewSize (long)
  Push Handle (long)
```

### GetHandleSize

```
Input:
  Push result space (4 bytes)
  Push Handle (long)

Output:
  Pop Size (long)
```

### BlockMove

```
Input:
  Push SourcePtr (long)
  Push DestPtr (long)
  Push Count (long)
```

### HLock / HUnlock

```
Input:
  Push Handle (long)
```

### SetPurge

```
Input:
  Push PurgeLevel (word)
  Push Handle (long)
```

### FreeMem / TotalMem / MaxBlock

```
Input:
  Push result space (4 bytes)

Output:
  Pop Size (long)
```

## Memory Map Summary

```
Bank $E1:
  $E115FE ┌─────────────────────────────────────┐
          │ PowerFlag (1 word)                  │
  $E11600 ├─────────────────────────────────────┤
          │ Segment Lists (MemList, PurgeList,  │
          │ FreeList, Mem01-MemFF)              │
  $E11620 ├─────────────────────────────────────┤
          │ Globals (GHSize, NumBanks)          │
  $E11628 ├─────────────────────────────────────┤
          │ Search Optimization                 │
          │ (LastLow/HighHandle, counts)        │
  $E11640 ├─────────────────────────────────────┤
          │ RAM Disk Globals                    │
          │ (BlockSize, CurDiskSize, etc.)      │
  $E11680 ├─────────────────────────────────────┤
          │ Patchable Vectors (15 × 4 bytes)    │
  $E116BC ├─────────────────────────────────────┤
          │ (padding)                           │
  $E11700 ├─────────────────────────────────────┤
          │ Handle Buffer                       │
          │ (~48 handles × 20 bytes each)       │
  $E11AFF └─────────────────────────────────────┘
```

## Notes

1. **Handle entries** are 20 bytes each, stored in HandleBuf at $E11700.

2. **User IDs** should be unique per application; system uses special IDs.

3. **BlockMove** ignores the high byte of 4-byte addresses (bank is masked).

4. **SetHandleSize** temporarily makes handle unpurgeable during resize.

5. **DisposeHandle** cannot dispose the first handle in the table.

6. **CheckRecent** is called by Dispose/Purge to invalidate cached pointers.

7. **RAM Disk** (Tool #13) uses protocol converter interface for ProDOS compatibility.

## References

- GSToolbox/MM/mm.asm
- GSToolbox/MM/mm.equates.asm
- Apple IIGS Toolbox Reference Volume 1
- Apple IIGS Toolbox Reference Volume 3