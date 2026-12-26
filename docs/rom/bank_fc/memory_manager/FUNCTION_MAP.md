# Memory Manager Function Address Map

| Property | Value |
|----------|-------|
| Component | Memory Manager Function Address Map |
| Tool Number | $02 |
| Address Range | $FC0000 - $FC1FFF |
| Size | 8,192 bytes |


ROM: Apple IIGS ROM
Tool Number: $02

## Dispatch Entry

| Address | Label | Description |
|---------|-------|-------------|
| $E10200 | MM_DISPATCH | Memory Manager toolbox dispatch |

## Boot/Startup Functions ($FC0000-$FC03FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC0000 | MMBootInit | $0102 | Cold boot heap initialization |
| $FC0020 | ScanRAM | - | Detect physical RAM boundaries |
| $FC0080 | InitHeap | - | Create initial heap structure |
| $FC00C0 | InitMasters | - | Initialize master pointer table |
| $FC0100 | MMStartUp | $0202 | Get User ID for application |
| $FC0140 | AllocUserID | - | Allocate new User ID |
| $FC0180 | MMShutDown | $0302 | Dispose all memory for User ID |
| $FC01C0 | MMVersion | $0402 | Return Memory Manager version |
| $FC01E0 | MMStatus | $0602 | Return Memory Manager status |

## Handle Allocation ($FC0400-$FC07FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC0400 | NewHandle | $0902 | Allocate relocatable block |
| $FC0420 | FindFreeBlock | - | Search free list for suitable block |
| $FC0480 | SplitBlock | - | Split oversized free block |
| $FC04C0 | AllocMaster | - | Allocate master pointer entry |
| $FC0500 | DisposeHandle | $1002 | Free handle and memory |
| $FC0540 | FreeMasterEntry | - | Return master pointer to pool |
| $FC0580 | MergeWithNext | - | Merge free block with following |
| $FC05C0 | MergeWithPrev | - | Merge free block with preceding |
| $FC0600 | RelocateHandle | - | Move block during compaction |
| $FC0680 | GetHandleSize | $1802 | Return size of handle's block |
| $FC06C0 | SetHandleSize | $1902 | Resize handle's block |
| $FC0740 | GrowHandle | - | Grow block in place if possible |
| $FC0780 | ShrinkHandle | - | Shrink block (split remainder) |
| $FC07C0 | ReallocHandle | - | Allocate new, copy, free old |

## Pointer Allocation ($FC0800-$FC0BFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC0800 | NewPointer | $1E02 | Allocate fixed (non-relocatable) block |
| $FC0880 | DisposePointer | $1F02 | Free fixed block |
| $FC08C0 | RecoverPointer | - | Get pointer from handle (internal) |

## Handle Manipulation ($FC0C00-$FC0FFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC0C00 | HLock | $0A02 | Lock handle (prevent movement) |
| $FC0C40 | HUnlock | $0B02 | Unlock handle (allow movement) |
| $FC0C80 | HGetState | $1402 | Get handle state flags |
| $FC0CC0 | HSetState | $1502 | Set handle state flags |
| $FC0D00 | SetPurge | $0F02 | Set purgeability level |
| $FC0D40 | GetPurge | - | Get current purge level |
| $FC0D80 | HPurge | $0C02 | Make handle purgeable |
| $FC0DC0 | HNoPurge | $0D02 | Make handle non-purgeable |
| $FC0E00 | DereferenceHandle | $1A02 | Validate and return master pointer |
| $FC0E40 | ValidateHandle | - | Check handle validity |
| $FC0E80 | EmptyHandle | - | Check if handle is purged |
| $FC0EC0 | ReallocateHandle | - | Re-allocate a purged handle |

## User ID Management ($FC1000-$FC11FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC1000 | DisposeAll | $1102 | Free all memory for User ID |
| $FC1040 | WalkUserHandles | - | Iterate handles for User ID |
| $FC1080 | PurgeAll | $1302 | Purge all purgeable for User ID |
| $FC10C0 | CompactMem | $1702 | Compact heap to reduce fragmentation |
| $FC1140 | DoCompact | - | Perform single compaction pass |
| $FC1180 | MoveBlock | - | Relocate single block |

## Heap Utilities ($FC1200-$FC15FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC1200 | FreeMem | $1B02 | Return total free memory |
| $FC1240 | CountFreeBlocks | - | Walk free list summing sizes |
| $FC1280 | MaxBlock | $1C02 | Return largest free block |
| $FC12C0 | FindLargest | - | Scan for largest contiguous free |
| $FC1300 | TotalMem | $1D02 | Return total managed memory |
| $FC1340 | CheckHandle | $1602 | Validate handle thoroughly |
| $FC1380 | ValidateMaster | - | Check master pointer validity |
| $FC13C0 | ValidateBlock | - | Check block header validity |
| $FC1400 | BlockMove | $2B02 | Copy memory with overlap check |
| $FC1440 | MoveForward | - | Copy forward (no overlap) |
| $FC1480 | MoveBackward | - | Copy backward (overlap safe) |
| $FC14C0 | PtrToHand | $2802 | Copy pointer data to new handle |
| $FC1500 | HandToPtr | $2902 | Copy handle data to pointer |
| $FC1540 | HandToHand | $2A02 | Duplicate handle |

## Out-of-Memory Queue ($FC1600-$FC19FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC1600 | SetGrowProc | - | Install heap grow procedure |
| $FC1640 | GrowHeap | - | Attempt to grow heap |
| $FC1680 | PurgeSome | - | Purge memory to satisfy request |
| $FC16C0 | FindPurgeable | - | Find purgeable blocks to free |
| $FC1700 | AddToOOMQueue | - | Register OOM callback |
| $FC1740 | RemoveFromOOMQueue | - | Unregister OOM callback |
| $FC1780 | NotifyOOM | - | Call OOM handlers |
| $FC17C0 | RequestMemory | - | Request memory from system |

## Peeker Utilities ($FC1A00-$FC1FFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC1A00 | PeekHeap | - | Inspect heap structure |
| $FC1A40 | DumpFreeList | - | Diagnostic free list dump |
| $FC1A80 | DumpHandleTable | - | Diagnostic handle table dump |
| $FC1AC0 | HeapCheck | - | Verify heap integrity |
| $FC1B00 | WalkHeap | - | Iterate all allocated blocks |
| $FC1B40 | FindHandle | - | Find handle for address |
| $FC1B80 | PointerZone | - | Determine zone for pointer |

## Calling Convention

All Memory Manager functions use the standard Apple IIGS toolbox calling convention:

1. Push parameters right-to-left onto stack
2. Push space for result(s) if function returns values
3. Load X with function number (e.g., `LDX #$0902` for NewHandle)
4. `JSL $E10000` (toolbox dispatch)
5. Pull result(s) from stack
6. Check A register for error (0 = success)
7. Check carry flag (clear = success, set = error)

**Example - NewHandle:**
```asm
        PushLong #0         ; Space for result (handle)
        PushLong #$8000     ; Location hint (or 0)
        PushWord #attrNoCross ; Attributes
        PushWord MyUserID   ; User ID
        PushLong #1024      ; Size requested
        LDX #$0902          ; _NewHandle
        JSL $E10000
        PullLong MyHandle   ; Get the handle
        BCS @Error          ; Branch if error
```
