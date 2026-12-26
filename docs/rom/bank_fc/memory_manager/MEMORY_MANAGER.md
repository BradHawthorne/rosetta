# Memory Manager - Bank $FC Technical Reference

| Property | Value |
|----------|-------|
| Component | Memory Manager - Bank $FC Technical Reference |
| Tool Number | $02 |
| Address Range | $FC0000 - $FC1FFF |
| Size | 8,192 bytes |
| ROM Versions | ROM 01/03/04 compatible |
| Source Files | `GSToolbox/MM/mm.asm`, `GSToolbox/MM/peeker.asm` |


Source: `GSToolbox/MM/mm.asm`, `GSToolbox/MM/peeker.asm`
ROM Address: $FC0000 - $FC1FFF (8KB)
Tool Number: $02
Version: ROM 01/03/04 compatible

## Overview

The Memory Manager is the foundational toolbox component providing comprehensive heap memory management for the Apple IIGS. Every other toolbox component depends on it.

**Key Responsibilities:**
- Handle-based relocatable memory allocation
- Pointer-based non-relocatable memory allocation
- Automatic memory compaction to reduce fragmentation
- Memory purging for low-memory conditions
- User ID-based memory ownership tracking
- Inter-application memory protection

## Why Handle-Based Memory Architecture

### The Problem (1986)

The Apple IIGS faced a fundamental challenge: manage memory on a system with:
- No virtual memory hardware
- Limited RAM (256KB-8MB)
- Multiple applications (Switcher, desk accessories)
- 65816's segmented 24-bit address space (256 banks x 64KB)

**Pointer-based allocation causes fragmentation:**
```
Step 1: Allocate A(1KB), B(2KB), C(1KB)
[Block A][Block B][Block C][Free 4KB]

Step 2: Free Block B
[Block A][Free 2KB][Block C][Free 4KB]
  Now there are TWO free regions!

Step 3: Request 5KB
FAILED! Neither 2KB nor 4KB region is large enough,
even though total free = 6KB > 5KB requested.
```

### The Handle Solution

Handles add indirection that enables memory compaction:

```
Application      Master Pointer Table      Memory Heap
    |                   |                      |
    v                   v                      v
[Handle A]--->[MasterPtr A]--->[Block A]
[Handle B]--->[MasterPtr B]--->[Block B]

After Compaction (Block B moved):
[Handle A]--->[MasterPtr A]--->[Block A]
[Handle B]--->[MasterPtr B]--->[ Block B ]<- Moved!
                                [  Free  ]<- Now contiguous!

Application code still uses same Handle values.
Only Master Pointers change - indirection hides movement.
```

### 65816 Bank Boundary Constraints

The 65816's 24-bit addressing ($BB:AAAA) creates challenges:

```
Address Format: $BB:AAAA
                 |   |
                 |   +-- 16-bit offset (0000-FFFF within bank)
                 +------ 8-bit bank number (00-FF)

A memory block crossing $01FFFF to $020000 causes problems:
- 16-bit addressing wraps to $010000 (wrong data!)
- 24-bit addressing works but is slower
- Very confusing bugs result

Solution: attrNoBankCross attribute prevents cross-bank allocations.
```

### User ID System

Each application gets a unique User ID for memory tracking:
```
$1001: Application "TextWriter"
       - Handle: Document (50KB)
       - Handle: Undo (10KB)

$1002: Desk Accessory "Calculator"
       - Handle: Display (2KB)

When TextWriter quits:
  _DisposeAll($1001)
  -> Frees all 60KB for $1001
  -> Calculator's memory untouched
```

## Memory Layout

### Bank $FC Organization ($FC0000 - $FC1FFF)

| Address Range | Size | Function |
|---------------|------|----------|
| $FC0000-$FC03FF | 1KB | Boot/Startup: MMBootInit, MMStartUp, MMShutDown |
| $FC0400-$FC07FF | 1KB | Handle Allocation: NewHandle, DisposeHandle, DereferenceHandle |
| $FC0800-$FC0BFF | 1KB | Pointer Allocation: NewPointer, DisposePointer |
| $FC0C00-$FC0FFF | 1KB | Handle Manipulation: HLock, HUnlock, SetPurge, SetHandleSize |
| $FC1000-$FC11FF | 512B | User ID Management: DisposeAll, PurgeAll |
| $FC1200-$FC15FF | 1KB | Heap Utilities: FreeMem, MaxBlock, TotalMem, CheckHandle |
| $FC1600-$FC19FF | 1KB | Out-of-Memory Queue: OOM callbacks, low-memory notification |
| $FC1A00-$FC1FFF | 1.5KB | Peeker Utilities: Memory inspection, handle validation |

### Data Structures

#### Handle Block Header (16 bytes)

Every allocated block has this header preceding the user data:
```
Offset  Size  Name         Description
------  ----  -----------  --------------------------------
$00     4     Size         Total block size including header
$04     4     MasterPtr    Pointer back to master pointer
$08     2     UserID       Owner's User ID
$0A     2     Attributes   Block attributes (locked, purgeable, etc.)
$0C     4     Reserved     Alignment padding
$10     ...   UserData     Start of user-accessible memory
```

#### Master Pointer Table Entry (4 bytes)

```
Offset  Size  Description
------  ----  -----------
$00     4     Pointer to block header (or NULL if purged)
```

#### Free Block Structure

```
Offset  Size  Description
------  ----  -----------
$00     4     Block size (includes header)
$04     4     Pointer to next free block (or NULL)
```

## Handle Attributes

| Bit | Mask | Name | Description |
|-----|------|------|-------------|
| 0 | $0001 | attrLocked | Block cannot be moved during compaction |
| 1 | $0002 | attrFixed | Synonym for attrLocked |
| 2 | $0004 | attrPurge1 | Purgeable, priority 1 (first purged) |
| 3 | $0008 | attrPurge2 | Purgeable, priority 2 |
| 4 | $0010 | attrPurge3 | Purgeable, priority 3 (last purged) |
| 5 | $0020 | attrNoCross | Do not cross 64KB bank boundary |
| 6 | $0040 | attrNoSpec | Do not use special memory |
| 7 | $0080 | attrPage | Align to page boundary ($xx00) |
| 8 | $0100 | attrAddr | Allocate at specific address (location hint) |
| 9 | $0200 | attrBank | Allocate in specific bank |

**Common Combinations:**
- `$0000`: Default relocatable block
- `$0001`: Locked (use for buffers accessed by hardware)
- `$0024`: Purgeable, no bank cross (typical application data)
- `$0081`: Locked, page-aligned (DMA buffers)

## API Reference

### Initialization

#### MMBootInit ($0102) - ROM-only
Cold boot initialization. Creates initial heap from detected RAM.
**Never call from applications.**

#### MMStartUp ($0202)
Get User ID for memory ownership.
```
Input:  Stack - space for result (word)
Output: Stack - User ID (word)
        A = error code, C = error flag
```

#### MMShutDown ($0302)
Dispose all memory for a User ID.
```
Input:  Stack - User ID (word)
Output: A = error code
```

### Handle Allocation

#### NewHandle ($0902)
Allocate relocatable memory block.
```
Input:  Stack - Size (long), User ID (word), Attributes (word),
               Location hint (long), space for result (long)
Output: Stack - Handle (long)
        A = error code
```

#### DisposeHandle ($1002)
Free a handle and its memory.
```
Input:  Stack - Handle (long)
Output: A = error code
```

#### DereferenceHandle ($1A02)
Get master pointer from handle (validates handle first).
```
Input:  Stack - Handle (long), space for result (long)
Output: Stack - Master pointer (long)
        A = error code ($0000 = valid, $FFFF = invalid)
```

### Handle Manipulation

#### HLock ($0A02)
Lock handle to prevent movement during compaction.
```
Input:  Stack - Handle (long)
Output: A = error code
```

#### HUnlock ($0B02)
Unlock handle to allow movement.
```
Input:  Stack - Handle (long)
Output: A = error code
```

#### SetPurge ($0F02)
Set purgeability level (0-3, 0=not purgeable).
```
Input:  Stack - Purge level (word), Handle (long)
Output: A = error code
```

#### SetHandleSize ($1902)
Resize a handle's block.
```
Input:  Stack - New size (long), Handle (long)
Output: A = error code
```

### Information

#### FreeMem ($1B02)
Get total free memory.
```
Input:  Stack - space for result (long)
Output: Stack - Free bytes (long)
```

#### MaxBlock ($1C02)
Get largest contiguous free block.
```
Input:  Stack - space for result (long)
Output: Stack - Largest block size (long)
```

#### TotalMem ($1D02)
Get total managed memory.
```
Input:  Stack - space for result (long)
Output: Stack - Total bytes (long)
```

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0201 | memErr | Generic memory error |
| $0202 | memFullErr | Insufficient memory |
| $0203 | idErr | Invalid User ID |
| $0204 | handleErr | Invalid handle |

## Historical Context

The Memory Manager's design directly descends from the original Macintosh Memory Manager (1984), but with significant enhancements for the 65816:

1. **24-bit Addressing**: Handles the 65816's bank-crossing issues that the 68000-based Mac never faced
2. **User ID System**: Enhanced for GS/OS's multi-application environment
3. **Purge Priorities**: Three-level purging vs. Mac's single level
4. **Bank Attribute**: New for 65816 bank boundary handling

The handle architecture proved so successful it remained the standard through System 6.0.1 (1992), the final Apple IIGS system software release.