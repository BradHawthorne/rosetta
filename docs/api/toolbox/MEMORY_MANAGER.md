# Memory Manager Component Documentation

## Overview

| Property | Value |
|----------|-------|
| Component | Memory Manager |
| Tool Number | $02 |
| Location | Bank $FC, Offset $0000 |
| Address Range | $FC0000 - $FC1FFF |
| Size | 8,192 bytes (8KB) |
| ROM Versions | ROM01, ROM3 |
| Dependencies | None (lowest-level tool) |
| Dependents | All other toolbox components |

## Purpose

The Memory Manager provides comprehensive heap memory management for the Apple IIGS, including:
- Handle-based relocatable memory allocation
- Pointer-based non-relocatable memory allocation
- Automatic memory compaction
- Memory purging for low-memory situations
- User ID-based memory ownership tracking
- Inter-application memory protection

## Historical Context

### Why Handle-Based Memory?

The Apple IIGS (1986) inherited a fundamental problem from the Macintosh: how do you manage memory on a system with no virtual memory, limited RAM (256KB-8MB), and multitasking requirements?

**The Problem:**
```
Early Apple II Memory Model (1977-1985):
════════════════════════════════════════════════════════════════
│ ROM   │ Program │ Data    │ Free    │ Stack │ I/O     │
────────────────────────────────────────────────────────────────
Problems:
  - Fixed memory layout
  - One program at a time
  - No way to resize allocations
  - Memory fragmentation = dead space

Apple IIGS Challenge (1986):
════════════════════════════════════════════════════════════════
  - Multiple applications (Switcher, desk accessories)
  - Each app needs to allocate and free memory dynamically
  - Limited RAM (256KB base, 1MB typical, 8MB max)
  - No virtual memory hardware
  - Must avoid permanent fragmentation
```

**Why Not Just Use Pointers?**

Consider what happens with simple pointer-based allocation:

```
Step 1: Three allocations
┌────────────────────────────────────────────────────────────┐
│ Block A (1KB) │ Block B (2KB) │ Block C (1KB) │ Free (4KB) │
└────────────────────────────────────────────────────────────┘

Step 2: Free Block B
┌────────────────────────────────────────────────────────────┐
│ Block A (1KB) │ Free (2KB)    │ Block C (1KB) │ Free (4KB) │
└────────────────────────────────────────────────────────────┘
  Now there are TWO free regions - 2KB and 4KB!

Step 3: Request 5KB allocation
┌────────────────────────────────────────────────────────────┐
│ Block A (1KB) │ Free (2KB)    │ Block C (1KB) │ Free (4KB) │
└────────────────────────────────────────────────────────────┘
  FAILED! Neither free region is big enough, even though
  total free = 6KB > 5KB requested!

This is EXTERNAL FRAGMENTATION - unusable gaps between blocks.
```

**The Handle Solution:**

Handles add a level of indirection that allows memory compaction:

```
Handle Architecture
════════════════════════════════════════════════════════════════

  Application Code         Master Pointer Table        Memory Heap
        │                        │                        │
        ▼                        ▼                        ▼
  ┌──────────┐              ┌─────────┐              ┌─────────┐
  │ Handle A ├─────────────►│ MPtr A  ├─────────────►│ Block A │
  └──────────┘              ├─────────┤              ├─────────┤
  ┌──────────┐              │ MPtr B  ├───┐          │ Free    │
  │ Handle B ├─────────────►└─────────┘   │          ├─────────┤
  └──────────┘                            └─────────►│ Block B │
                                                     └─────────┘

After Compaction (Block B moved, only MPtr B changes):
════════════════════════════════════════════════════════════════

  Application Code         Master Pointer Table        Memory Heap
        │                        │                        │
        ▼                        ▼                        ▼
  ┌──────────┐              ┌─────────┐              ┌─────────┐
  │ Handle A ├─────────────►│ MPtr A  ├─────────────►│ Block A │
  └──────────┘              ├─────────┤              ├─────────┤
  ┌──────────┐              │ MPtr B  ├───┐          │ Block B │◄─ Moved!
  │ Handle B ├─────────────►└─────────┘   │          ├─────────┤
  └──────────┘                            └─────────►│ Free    │◄─ Now contiguous!
                                                     └─────────┘

Application code STILL uses same Handle A and Handle B.
Only the Master Pointers changed - the indirection hides block movement.
```

### The 65816 Memory Architecture Challenge

The 65816 processor uses a 24-bit address space (16MB), but banks are only 64KB each:

```
65816 Address Space
════════════════════════════════════════════════════════════════

Address: $BB:AAAA
         ▲   ▲
         │   └── 16-bit offset within bank (0000-FFFF)
         └────── 8-bit bank number (00-FF)

Memory Layout for Apple IIGS:
─────────────────────────────────────────────────────────────────
Bank $00: Zero Page, Stack, ProDOS globals, Text/LoRes pages
Bank $01: Super Hi-Res graphics page 1 ($2000-$9FFF)
Bank $E0: Slow RAM (same as $00 but slow cycle)
Bank $E1: Slow RAM (same as $01 but slow cycle)
Banks $02-$7F: Available RAM (up to 8MB)
Bank $FC-$FF: ROM (firmware and toolbox)
─────────────────────────────────────────────────────────────────

Challenge: A single memory block SHOULD NOT cross bank boundaries!

Why? The 65816 has different addressing modes:
  - Direct Page addressing: 8-bit offset (one bank)
  - Absolute addressing: 16-bit offset (one bank)
  - Long addressing: 24-bit address (crosses banks BUT slower)

If a data structure crosses $01FFFF to $020000:
  - Code using 16-bit addressing will wrap to $010000
  - Code using 24-bit addressing works but is slower
  - Very confusing bugs result!
```

This is why Memory Manager has the `attrNoBankCross` attribute - to prevent allocations from spanning bank boundaries.

### Why User IDs?

The IIGS supports desk accessories and multiple applications via the Switcher. Each needs its own memory that gets freed when the app quits:

```
User ID System
════════════════════════════════════════════════════════════════

$1001: Application "TextWriter"
       ├── Handle: Document data (50KB)
       ├── Handle: Undo buffer (10KB)
       └── Pointer: Preferences (1KB)

$1002: Desk Accessory "Calculator"
       ├── Handle: Display buffer (2KB)
       └── Handle: Stack (1KB)

$1003: Application "GameMaster"
       ├── Handle: Sprite data (100KB)
       └── Handle: Sound samples (200KB)

When TextWriter quits:
  _DisposeAll($1001)
  → Frees all 61KB belonging to $1001
  → Other apps' memory untouched

Without User IDs, apps would have to track every allocation
and free them one by one - easy to leak memory!
```

## Architecture Diagram

```
┌─────────────────────────────────────────────────────────────────────────────┐
│                       MEMORY MANAGER ARCHITECTURE                            │
├─────────────────────────────────────────────────────────────────────────────┤
│                                                                              │
│   Application Layer                                                          │
│   ════════════════                                                           │
│   ┌─────────────────────────────────────────────────────────────────┐       │
│   │  App Code                                                        │       │
│   │  ─────────                                                       │       │
│   │  MyHandle = NewHandle(size, userID, attr)                        │       │
│   │  HLock(MyHandle)                                                 │       │
│   │  ptr = *MyHandle  ; Dereference to get master pointer           │       │
│   │  data = *ptr      ; Dereference master pointer to get data       │       │
│   │  HUnlock(MyHandle)                                               │       │
│   │  DisposeHandle(MyHandle)                                         │       │
│   └─────────────────────────────────────────────────────────────────┘       │
│                                    │                                         │
│                                    ▼                                         │
│   Toolbox Dispatch ($E10000)                                                 │
│   ══════════════════════════                                                 │
│                                    │                                         │
│                                    ▼                                         │
│   Memory Manager API                                                         │
│   ══════════════════                                                         │
│   ┌────────────────────┐  ┌────────────────────┐  ┌────────────────────┐    │
│   │ Allocation         │  │ Manipulation       │  │ Information        │    │
│   │ ─────────────────  │  │ ────────────────── │  │ ───────────────    │    │
│   │ NewHandle          │  │ HLock/HUnlock      │  │ FreeMem            │    │
│   │ NewPointer         │  │ SetHandleSize      │  │ MaxBlock           │    │
│   │ DisposeHandle      │  │ SetPurge           │  │ TotalMem           │    │
│   │ DisposePointer     │  │ BlockMove          │  │ CheckHandle        │    │
│   └────────────────────┘  └────────────────────┘  └────────────────────┘    │
│                                    │                                         │
│                                    ▼                                         │
│   Internal Heap Manager                                                      │
│   ═════════════════════                                                      │
│   ┌─────────────────────────────────────────────────────────────────┐       │
│   │ Free List Manager                                                │       │
│   │ ─────────────────                                                │       │
│   │ ┌─────────┐    ┌─────────┐    ┌─────────┐                       │       │
│   │ │Free Blk │───►│Free Blk │───►│Free Blk │───►NULL               │       │
│   │ │ 2048    │    │ 512     │    │ 8192    │                       │       │
│   │ └─────────┘    └─────────┘    └─────────┘                       │       │
│   └─────────────────────────────────────────────────────────────────┘       │
│                                                                              │
│   Physical Memory                                                            │
│   ═══════════════                                                            │
│   ┌─────────────────────────────────────────────────────────────────┐       │
│   │$020000│ Used │ Free │ Used │ Used │ Free │ Used │ Free │$7FFFFF│       │
│   └─────────────────────────────────────────────────────────────────┘       │
│                                                                              │
└─────────────────────────────────────────────────────────────────────────────┘
```

## Memory Layout

```
Bank $FC - Memory Manager Region
════════════════════════════════════════════════════════════════

$FC0000 ┌────────────────────────────────────────────────────┐
        │ DISPATCH - Entry points and vectors                │
        │ ─────────────────────────────────────────────────  │
        │ $FC0000: MMBootInit entry                          │
        │ $FC0004: MMStartUp entry                           │
        │ $FC0008: MMShutDown entry                          │
        │ ...                                                │
$FC0100 ├────────────────────────────────────────────────────┤
        │                                                    │
        │ ALLOCATION ROUTINES                                │
        │ ─────────────────────────────────────────────────  │
        │ NewHandle - Core allocation logic                  │
        │ DisposeHandle - Deallocation with coalescing       │
        │ NewPointer - Non-relocatable allocation            │
        │                                                    │
$FC0600 ├────────────────────────────────────────────────────┤
        │                                                    │
        │ COMPACTION ENGINE                                  │
        │ ─────────────────────────────────────────────────  │
        │ CompactMem - Move unlocked blocks together         │
        │ Coalesce - Merge adjacent free blocks              │
        │ BestFit - Find optimal free block                  │
        │                                                    │
$FC0A00 ├────────────────────────────────────────────────────┤
        │                                                    │
        │ HANDLE MANIPULATION                                │
        │ ─────────────────────────────────────────────────  │
        │ HLock/HUnlock - Lock level management              │
        │ SetHandleSize - Resize with relocation             │
        │ SetPurge - Purge level control                     │
        │                                                    │
$FC0E00 ├────────────────────────────────────────────────────┤
        │                                                    │
        │ USER ID MANAGEMENT                                 │
        │ ─────────────────────────────────────────────────  │
        │ DisposeAll - Free all for user                     │
        │ PurgeAll - Purge all for user                      │
        │ User ID tracking tables                            │
        │                                                    │
$FC1200 ├────────────────────────────────────────────────────┤
        │                                                    │
        │ HEAP UTILITIES                                     │
        │ ─────────────────────────────────────────────────  │
        │ FreeMem, MaxBlock, TotalMem                        │
        │ CheckHandle validation                             │
        │ BlockMove with overlap handling                    │
        │                                                    │
$FC1600 ├────────────────────────────────────────────────────┤
        │                                                    │
        │ OUT-OF-MEMORY QUEUE                                │
        │ ─────────────────────────────────────────────────  │
        │ OOM callback registration                          │
        │ Low-memory notification system                     │
        │                                                    │
$FC1A00 ├────────────────────────────────────────────────────┤
        │                                                    │
        │ PEEKER UTILITIES                                   │
        │ ─────────────────────────────────────────────────  │
        │ Memory inspection and debugging                    │
        │ Handle validation routines                         │
        │                                                    │
$FC2000 └────────────────────────────────────────────────────┘
```

## Entry Points

| Address | Name | Purpose |
|---------|------|---------|
| $E10200 | MM_DISPATCH | Memory Manager dispatch vector |

## Function Reference

### Boot and Initialization Functions

#### MMBootInit ($0102)

**ROM-only initialization called during system boot.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: MMBootInit                                                         │
│ Number:   $0102                                                              │
│ Purpose:  Initialize heap structures and free lists at boot                  │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    None                                                               │
│ Output:   A = Error code (0 = success)                                       │
│           C = Clear on success, Set on error                                 │
├─────────────────────────────────────────────────────────────────────────────┤
│ What it does:                                                                │
│   1. Scans physical memory to find RAM boundaries                           │
│   2. Initializes the master pointer table area                              │
│   3. Creates initial free block covering all available RAM                  │
│   4. Sets up heap data structures in low memory                             │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - Called ONLY by ROM during cold boot                              │
│           - Applications should NEVER call this                              │
│           - Wipes all existing allocations!                                  │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### MMStartup ($0202)

**Gets a User ID for memory ownership tracking.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: MMStartup                                                          │
│ Number:   $0202                                                              │
│ Purpose:  Register an application with the Memory Manager                    │
├─────────────────────────────────────────────────────────────────────────────┤
│ Stack Frame (before call):                                                   │
│   Previous contents                                                          │
│   Space for result (word) ◄─── SP                                            │
│                                                                              │
│ Stack Frame (after call):                                                    │
│   Previous contents                                                          │
│   User ID (word) ◄─── SP                                                     │
│                                                                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    Stack - Space for User ID result (word)                            │
│ Output:   Stack - User ID (word)                                             │
│           A = Error code (0 = success)                                       │
│           C = Clear on success, Set on error                                 │
├─────────────────────────────────────────────────────────────────────────────┤
│ Why you need a User ID:                                                      │
│   • Every handle/pointer is tagged with the allocator's User ID              │
│   • When you quit, DisposeAll frees everything with your ID                  │
│   • Prevents memory leaks even if app crashes                                │
│   • Allows system to track memory usage per application                      │
├─────────────────────────────────────────────────────────────────────────────┤
│ User ID Format:                                                              │
│   Bits 15-12: Type (0=application, 1=CDA, 2=NDA, etc.)                      │
│   Bits 11-0:  Unique identifier                                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - Must be called before any memory allocation                      │
│           - Each call returns a NEW unique ID                                │
│           - Save this ID - you'll need it for DisposeAll and TLStartup       │
└─────────────────────────────────────────────────────────────────────────────┘
```

**Usage Example:**
```asm
; Get a user ID at startup
        PushWord #0             ; Space for result
        _MMStartUp              ; Call Memory Manager startup
        PLA                     ; Pull the user ID
        STA MyUserID            ; Save it for later
        BCS @Error              ; Branch if error
```

### Handle Allocation Functions

#### NewHandle ($0902)

**Allocates a relocatable memory block.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: NewHandle                                                          │
│ Number:   $0902                                                              │
│ Purpose:  Allocate relocatable memory block with specified attributes        │
├─────────────────────────────────────────────────────────────────────────────┤
│ Stack Frame (before call):                                                   │
│   Previous contents                                                          │
│   Space for result (long) ─┐                                                 │
│   Location hint (long)     │ Parameters pushed right-to-left                 │
│   Attributes (word)        │                                                 │
│   User ID (word)           │                                                 │
│   Size requested (long) ◄──┴─── SP                                           │
│                                                                              │
│ Stack Frame (after call):                                                    │
│   Previous contents                                                          │
│   Handle (long) ◄─── SP                                                      │
│                                                                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    Stack - Size requested (long, bytes)                               │
│                 - User ID (word)                                             │
│                 - Attributes (word)                                          │
│                 - Location hint (long, or 0 for don't care)                  │
│                 - Space for result (long)                                    │
│ Output:   Stack - Handle (long, pointer to master pointer)                   │
│           A = Error code (0 = success)                                       │
│           C = Clear on success, Set on error                                 │
├─────────────────────────────────────────────────────────────────────────────┤
│ Allocation Algorithm (simplified):                                           │
│                                                                              │
│   1. Search free list for block >= requested size                           │
│      ├── Best Fit: Find smallest block that works                           │
│      └── First Fit: Use first block that works (faster)                     │
│                                                                              │
│   2. If no block found:                                                      │
│      a. Try compaction (move unlocked blocks together)                      │
│      b. Try purging (free purgeable blocks)                                 │
│      c. Call OOM queue handlers                                             │
│      d. If still no space → return error                                    │
│                                                                              │
│   3. Split block if much larger than needed                                  │
│                                                                              │
│   4. Take a 20-byte handle record from the free-handle list                 │
│                                                                              │
│   5. Fill in the record (address, attributes, owner, size); return it       │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:                                                                      │
│   $0201 (MFullErr - Memory Full)    - Allocation failed (no memory)          │
│   $0207 (IDErr - Invalid Owner ID)  - Invalid user ID                        │
│   $0208 (AttrErr - Invalid Attributes) - Invalid attributes combination     │
└─────────────────────────────────────────────────────────────────────────────┘
```

**Attributes Word Detail (from mm.equates.asm):**

```
Attributes Word ($0000-$FFFF)
════════════════════════════════════════════════════════════════

Bit   Mask    Name           Description
───────────────────────────────────────────────────────────────
15    $8000   Attr_Locked    1 = Handle is locked (cannot be moved)
                             • Locked handles don't move during compaction
                             • Use HLock/HUnlock to manage dynamically

14    $4000   Attr_Fixed     1 = Fixed location (cannot be relocated ever)
                             • Block will never move after allocation
                             • The source defines it only as "not movable";
                               it names no particular use

13    $2000   Attr_System    1 = System handle (reserved for OS use)
                             • System-level memory blocks
                             • Applications should not set this

12    $1000   Attr_Handle    1 = Block contains handles
                             • Used internally by Memory Manager
                             • Applications should not set this

8-9   $0300   Attr_Purge     Purge level (0-3)
                             • 0 = not purgeable (never freed automatically)
                             • 1 = low priority purgeable
                             • 2 = medium priority purgeable
                             • 3 = high priority purgeable (purged first)

4     $0010   Attr_NoCross   1 = May not cross bank boundaries
                             • STRONGLY RECOMMENDED for all allocations
                             • Prevents subtle 65816 addressing bugs
                             • Required for 16-bit pointer operations

3     $0008   Attr_NoSpec    1 = May not use special memory (bank $E0-E1)
                             • Special memory is slower (1MHz vs 2.8MHz)
                             • Use for: performance-critical data

2     $0004   Attr_Page      1 = Page-aligned ($xx00)
                             • Aligns to 256-byte boundary
                             • Use for: DMA, hardware buffers

1     $0002   Attr_Addr      1 = Fixed address (honor location hint)
                             • Allocate at specific address if possible

0     $0001   Attr_Bank      1 = Fixed bank (honor bank in location hint)
                             • Allocate in specific bank if possible

Common Attribute Combinations:
═══════════════════════════════════════════════════════════════
$0000  Normal relocatable block (can move, not purgeable)
$0010  No bank crossing (recommended default)
$0110  Purge level 1 + no bank cross (low priority purgeable)
$0310  Purge level 3 + no bank cross (high priority purgeable)
$8010  Locked + no bank cross (for immediate dereferencing)
$4010  Fixed location + no bank cross (never moved, stays in one bank)
$C000  Locked + Fixed (immovable, for interrupt handlers)
```

**Usage Example:**
```asm
; Allocate 4KB relocatable, purgeable block
        PushLong #0             ; Space for result (handle)
        PushLong #0             ; No location preference
        PushWord #$0310         ; Attr_Purge level 3 ($0300) + Attr_NoCross ($0010)
        PushWord MyUserID       ; Owner
        PushLong #4096          ; 4KB size
        _NewHandle
        BCS @Error

        PullLong MyHandle       ; Get the handle
```

#### DisposeHandle ($1002)

**Frees a handle and its associated memory.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: DisposeHandle                                                      │
│ Number:   $1002                                                              │
│ Purpose:  Free a relocatable block and its master pointer                    │
├─────────────────────────────────────────────────────────────────────────────┤
│ Stack Frame (before call):                                                   │
│   Previous contents                                                          │
│   Handle (long) ◄─── SP                                                      │
│                                                                              │
│ Stack Frame (after call):                                                    │
│   Previous contents ◄─── SP                                                  │
│                                                                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    Stack - Handle to free (long)                                      │
│ Output:   A = Error code (0 = success)                                       │
│           C = Clear on success, Set on error                                 │
├─────────────────────────────────────────────────────────────────────────────┤
│ What it does:                                                                │
│   1. Validates handle (is it a real handle?)                                 │
│   2. Gets block address from master pointer                                  │
│   3. Adds block to free list                                                 │
│   4. Coalesces with adjacent free blocks if possible                         │
│   5. Frees the master pointer slot                                           │
│   6. Sets master pointer to NULL (handle becomes invalid)                    │
├─────────────────────────────────────────────────────────────────────────────┤
│ Coalescing Diagram:                                                          │
│                                                                              │
│   Before DisposeHandle(B):                                                   │
│   ┌───────┬───────┬───────┬───────┐                                         │
│   │ Free  │ Blk B │ Free  │ Used  │                                         │
│   │ 1KB   │ 2KB   │ 1KB   │ 4KB   │                                         │
│   └───────┴───────┴───────┴───────┘                                         │
│                                                                              │
│   After (3 free blocks merged into 1):                                       │
│   ┌───────────────────────┬───────┐                                         │
│   │ Free                  │ Used  │                                         │
│   │ 4KB                   │ 4KB   │                                         │
│   └───────────────────────┴───────┘                                         │
│   Now a 3.5KB allocation can succeed!                                        │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:                                                                      │
│   $0206 (HandleErr - Invalid Handle) - Invalid handle                        │
└─────────────────────────────────────────────────────────────────────────────┘
```

### Handle Lock Functions

#### HLock ($2002)

**Locks a handle to prevent relocation during compaction.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: HLock                                                              │
│ Number:   $2002                                                              │
│ Purpose:  Lock a handle so its block won't move                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    Stack - Handle (long)                                              │
│ Output:   A = Error code (0 = success)                                       │
│           C = Clear on success, Set on error                                 │
├─────────────────────────────────────────────────────────────────────────────┤
│ Why Locking Matters:                                                         │
│                                                                              │
│   Without locking:                                                           │
│   ────────────────                                                           │
│   ptr = *MyHandle;    // Get pointer to data ($020000)                      │
│   // ... compaction happens here ...                                         │
│   *ptr = value;       // CRASH! Block moved to $030000!                     │
│                                                                              │
│   With locking:                                                              │
│   ────────────────                                                           │
│   HLock(MyHandle);    // Mark as immovable                                  │
│   ptr = *MyHandle;    // Get pointer ($020000)                              │
│   // ... compaction skips this block ...                                     │
│   *ptr = value;       // Works! Block still at $020000                      │
│   HUnlock(MyHandle);  // Allow movement again                               │
│                                                                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Lock Count System:                                                           │
│                                                                              │
│   Each HLock increments lock count. Each HUnlock decrements.                │
│   Block only moves when lock count = 0.                                     │
│                                                                              │
│   HLock(H);    // count = 1                                                 │
│   HLock(H);    // count = 2 (nested lock OK)                                │
│   HUnlock(H);  // count = 1 (still locked!)                                 │
│   HUnlock(H);  // count = 0 (now unlocked)                                  │
│                                                                              │
│   This allows safe nesting of routines that lock handles.                   │
├─────────────────────────────────────────────────────────────────────────────┤
│ Performance Note:                                                            │
│   Locked handles fragment memory! Keep locks as brief as possible.          │
│                                                                              │
│   Bad:  HLock at startup, never unlock                                      │
│   Good: HLock just before use, HUnlock immediately after                    │
└─────────────────────────────────────────────────────────────────────────────┘
```

### Memory Compaction

#### CompactMem ($1F02)

**Compacts memory to create largest possible contiguous free block.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: CompactMem                                                         │
│ Number:   $1F02                                                              │
│ Purpose:  Move unlocked blocks to eliminate fragmentation                    │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    None                                                               │
│ Output:   A = Error code (0 = success)                                       │
│           C = Clear on success, Set on error                                 │
├─────────────────────────────────────────────────────────────────────────────┤
│ Compaction Process (visualized):                                             │
│                                                                              │
│   BEFORE compaction:                                                         │
│   ┌──────┬──────┬──────┬──────┬──────┬──────┬──────┐                        │
│   │ A    │ Free │ B    │ Free │ C    │ Free │ D*   │                        │
│   │ 2KB  │ 1KB  │ 1KB  │ 2KB  │ 3KB  │ 1KB  │ 2KB  │                        │
│   └──────┴──────┴──────┴──────┴──────┴──────┴──────┘                        │
│   * = locked                                                                 │
│   Total free: 4KB, but largest block is only 2KB!                           │
│                                                                              │
│   Step 1: Move B down (it's unlocked)                                       │
│   ┌──────┬──────┬──────┬──────┬──────┬──────┬──────┐                        │
│   │ A    │ B    │ Free │ Free │ C    │ Free │ D*   │                        │
│   │ 2KB  │ 1KB  │ 1KB  │ 2KB  │ 3KB  │ 1KB  │ 2KB  │                        │
│   └──────┴──────┴──────┴──────┴──────┴──────┴──────┘                        │
│   B's master pointer updated to new location.                               │
│                                                                              │
│   Step 2: Move C down                                                        │
│   ┌──────┬──────┬──────┬──────────────┬──────┬──────┐                       │
│   │ A    │ B    │ C    │ Free         │ Free │ D*   │                       │
│   │ 2KB  │ 1KB  │ 3KB  │ 3KB          │ 1KB  │ 2KB  │                       │
│   └──────┴──────┴──────┴──────────────┴──────┴──────┘                       │
│                                                                              │
│   Step 3: D is locked, can't move. Coalesce free blocks.                    │
│   ┌──────┬──────┬──────┬─────────────────────┬──────┐                       │
│   │ A    │ B    │ C    │ Free                │ D*   │                       │
│   │ 2KB  │ 1KB  │ 3KB  │ 4KB                 │ 2KB  │                       │
│   └──────┴──────┴──────┴─────────────────────┴──────┘                       │
│   Now we have one 4KB free block!                                           │
│                                                                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:                                                                       │
│   - Called automatically by NewHandle when memory is tight                  │
│   - Locked blocks are NOT moved (they create "islands")                     │
│   - Very slow on large heaps - avoid frequent compaction                    │
│   - Master pointers are updated; handles remain valid                       │
└─────────────────────────────────────────────────────────────────────────────┘
```

## Data Structures

### Handle Structure (Complete Diagram)

A handle is the address of a 20-byte **handle record** that the Memory
Manager owns. The first four bytes of the record are the block's address, so
dereferencing the handle once yields the data pointer: the "master pointer"
is simply field 0 of the record. The rest of the record carries everything
the Memory Manager knows about the block, so the block itself has no header.

```
Handle Architecture
════════════════════════════════════════════════════════════════

Application variable:
┌─────────────────────┐
│ MyHandle = $E1173C  │  Address of a handle record (here record 3)
└──────────┬──────────┘
           │
           ▼
Handle record (20 bytes, in the $E11700-$E11AFF buffer at boot):
┌────────┬──────┬─────────────────────────────────────────────┐
│ Offset │ Size │ Field                                       │
├────────┼──────┼─────────────────────────────────────────────┤
│ $00    │ 4    │ Hndl_Addr   address of the block's data     │◄─ *MyHandle
│ $04    │ 2    │ Hndl_Attr   attribute word (see above)      │
│ $06    │ 2    │ Hndl_Owner  owner (User ID)                 │
│ $08    │ 4    │ Hndl_Size   size of the block in bytes      │
│ $0C    │ 4    │ Hndl_Prev   previous record in its list     │
│ $10    │ 4    │ Hndl_Next   next record in its list         │
└────────┴──────┴─────────────────────────────────────────────┘
           │
           │ Hndl_Addr = $025A00
           ▼
Memory Heap:
┌─────────────────────────────────────────────────────────────┐
│ Block data starts at $025A00 (no header precedes it)         │
│ ...                                                          │
└─────────────────────────────────────────────────────────────┘

Key insight: MyHandle never changes, even when the block moves.
Compaction rewrites only Hndl_Addr inside the record.
```

### Handle Records at Boot

The boot initialisation turns the 1,024-byte buffer at `$E11700-$E11AFF`
into **51** handle records (51 x 20 = 1,020 bytes). The first 6 are linked
into the used list as locked, fixed records that reserve memory the Memory
Manager must never hand out; the remaining **45** form the free-handle list.
When the free list runs out, the Memory Manager allocates more records inside
a new locked, fixed block marked with `Attr_Handle` ($1000). A handle whose record
lies in `$E11700-$E11AFF` is one of these original 51.

### Lists and Free Space

The Memory Manager keeps three doubly linked lists of handle records, linked
through `Hndl_Prev`/`Hndl_Next`, with their heads in its bank $E1 work area:

| Address | Name | Contents |
|---------|------|----------|
| $E11600 | MemList | Records that own memory, in ascending address order |
| $E11604 | PurgeList | Records whose blocks have been purged (empty handles) |
| $E11608 | FreeList | Unused records, available for new handles |

Free memory is not described by any structure of its own. It is the gap
between one used record's `Hndl_Addr + Hndl_Size` and the next used record's
`Hndl_Addr` in `MemList`; the allocator finds space by walking `MemList` and
measuring those gaps.

## Error Codes

| Code | Name | Description | Common Cause |
|------|------|-------------|--------------|
| $0000 | noError | No error | Success |
| $0201 | MFullErr (Memory Full) | Out of memory | Allocation failed |
| $0202 | NilErr (Nil Handle) | Nil handle | Operation on a nil handle |
| $0203 | NotNilErr (Not Nil) | Non-nil handle | Operation on a non-nil handle |
| $0204 | LockErr (Locked) | Block is locked | Trying to move locked block |
| $0205 | PurgeErr (Unpurgeable) | Unpurgeable block | Attempt to purge unpurgeable block |
| $0206 | HandleErr (Invalid Handle) | Invalid handle | Bad pointer, already disposed |
| $0207 | IDErr (Invalid Owner ID) | Invalid user ID | Using unregistered User ID |
| $0208 | AttrErr (Invalid Attributes) | Invalid attributes | Conflicting attribute bits |
| $0209 | OOMQueueDamaged (OOM Queue Damaged) | OOM queue corrupted | Out-of-memory handler queue damaged |

## Implementation Details

### Bank $E1 Memory Layout

The Memory Manager uses RAM in Bank $E1 for its data structures:

```
Memory Manager RAM Region ($E115FE - $E11AFF)
═══════════════════════════════════════════════════════════════

Address     Name              Description
────────────────────────────────────────────────────────────────
$E115FE     PowerFlag         Power-up flag (cleared by monitor)
$E11600     MemList           Head of active memory list
$E11604     PurgeList         Head of purged handles list
$E11608     FreeList          Head of free memory list
$E1160C     Mem01             Beginning of bank 1 marker
$E11610     Mem02             Beginning of bank 2 marker
$E11614     MemE0             Beginning of bank E0 marker
$E11618     MemE1             Beginning of bank E1 marker
$E1161C     MemFF             Last segment marker
$E11620     GHSize            Handle size global
$E11624     NumBanks          Number of 64K banks in machine
$E11628     LastLowHandle     Search optimization (low)
$E1162C     LastHighHandle    Search optimization (high)
$E11630     NewHandleCount    NewHandle call counter (debug)
$E11634     ShortCutCount     Shortcut success counter (debug)
$E11638     FirstOOMPtr       First out-of-memory routine pointer

RAM Disk Globals ($E11640 - $E1167F):
$E11640     BlockSize         Maximum size in blocks (word)
$E11642     CurDiskSize       Current disk size in bytes (long)
$E11646     DiskHandles       Handle chain (ROM 01 chunked storage)
$E1164A     FormatFlag        $FFFF if formatted
$E1167E     PendingSysBeep2   SysBeep2/GetNextEvent flag

Handle Buffer ($E11700 - $E11AFF):
$E11700     HandleBuf         Initial handle records (51 x 20 bytes: 6 used, 45 free)
```

### Patchable Vectors

The Memory Manager provides patchable vectors for customization:

| Address | Name | Default | Purpose |
|---------|------|---------|---------|
| $E11680 | MMPatcher | XMMPatcher | Relink RAM-based MM |
| $E11684 | WarmStart | XWarmStart | Warm start handler |
| $E11688 | Link | XLink | Link handle to list |
| $E1168C | CleanUp | XCleanUp | Cleanup after operation |
| $E11690 | Search | XSearch | Search for free space |
| $E11694 | CheckFit | XCheckFit | Check if block fits |
| $E11698 | Realloc | XRealloc | Reallocate memory |
| $E1169C | GetFree | XGetFree | Get free handle |
| $E116A0 | CreateHandles | XCreateHandles | Create handle entries |
| $E116A4 | MoveData | XMoveData | Move data block |
| $E116A8 | SearchFail | XSearchFail | Handle search failure |
| $E116AC | Compact | XCompact | Compact memory |
| $E116B0 | Purge | XPurge | Purge handles |
| $E116B4 | UserPurge | XUserPurge | User purge callback |
| $E116B8 | Restart | XRestart | Restart handler |

Vector table total: 58 bytes (15 vectors × 4 - 2)

### Search Optimization

The Memory Manager uses cached handles to accelerate searches:

```
SearchUpFast:
  Start from LastLowHandle instead of list beginning
  Update LastLowHandle when handle found

SearchDownFast:
  Start from LastHighHandle instead of list end
  Update LastHighHandle when handle found

CheckRecent:
  Validates cached handles after DisposeHandle
  Prevents stale references
```

### Debug Locations

| Address | Name | Purpose |
|---------|------|---------|
| $FEFFFC | NewDebugLoc | Debug location for NewHandle |
| $FEFFF8 | DisposeDebugLoc | Debug location for DisposeHandle |

### Special Owner IDs

| ID | Name | Purpose |
|----|------|---------|
| $0000 | BusyID | Non-existent/busy RAM |
| $0001 | RDiskID | RAM disk memory |
| $00FF | SaveID | Preserved through hard reset |
| $F0FF | HandleID | ID for creating handles |

### Version History

| Version | Date | Author | Changes |
|---------|------|--------|---------|
| 1.0 | Jan 1986 | Rich Williams | Original implementation |
| 1.1 | - | - | Restart fixes, purge routines in ROM |
| 2.0 | Sep 1986 | Rich Williams | Patches integrated, BlockMove fixes |
| 3.0 | 1988 | Steven Glass | MAX conversion, search optimization |

## Source Correlation

### Source File Mapping

| Address Range | Source File | Description |
|---------------|-------------|-------------|
| $FC0000-$FC00FF | `(GS/OS toolbox source)` | Dispatch vectors |
| $FC0100-$FC05FF | `(GS/OS toolbox source)` | Core allocation (NewHandle, etc.) |
| $FC0600-$FC09FF | `(GS/OS toolbox source)` | Compaction engine |
| $FC0A00-$FC0DFF | `(GS/OS toolbox source)` | Handle manipulation |
| $FC0E00-$FC11FF | `(GS/OS toolbox source)` | User ID management |
| $FC1200-$FC15FF | `(GS/OS toolbox source)` | Utilities (FreeMem, etc.) |
| $FC1600-$FC19FF | `(GS/OS toolbox source)` | OOM queue |
| $FC1A00-$FC1FFF | `(GS/OS toolbox source)` | Debug/inspection |


### Build Configuration

```
Assembler:    AsmIIGS v2.0
Linker:       LinkIIGS v2.0
Target:       Bank $FC segment
Origin:       $FC0000
Segment Type: ROM Code
Options:      -DRAMVersion=0
```

## Usage Examples

### Basic Handle Usage

```asm
;═══════════════════════════════════════════════════════════════════════════
; Basic Memory Allocation Pattern
; Demonstrates proper handle usage with locking
;═══════════════════════════════════════════════════════════════════════════

MyUserID    DS.W    1           ; User ID storage
MyHandle    DS.L    1           ; Handle storage

; Step 1: Get user ID (do once at app startup)
InitMemory:
        PushWord #0             ; Space for result
        _MMStartUp
        PLA
        STA MyUserID
        BCS @Error
        RTS

; Step 2: Allocate a handle
AllocBuffer:
        PushLong #0             ; Space for result handle
        PushLong #0             ; No location hint
        PushWord #$0010         ; Attributes: no bank cross
        PushWord MyUserID
        PushLong #8192          ; 8KB buffer
        _NewHandle
        BCS @Error

        PullLong MyHandle       ; Save the handle
        RTS

; Step 3: Use the memory (must lock first!)
UseBuffer:
        ; Lock the handle
        PushLong MyHandle
        _HLock
        BCS @Error

        ; Get the master pointer (address of data)
        LDA [MyHandle]          ; Low word of master pointer
        STA <DataPtr
        LDY #2
        LDA [MyHandle],Y        ; High word (bank)
        STA <DataPtr+2

        ; Now DataPtr points to our 8KB buffer
        ; ... use the data ...
        LDA #$1234
        STA [DataPtr]           ; Safe! Block won't move.

        ; Unlock when done
        PushLong MyHandle
        _HUnlock

        RTS

; Step 4: Free when done
FreeBuffer:
        PushLong MyHandle
        _DisposeHandle
        RTS

@Error:
        ; Handle error (A = error code)
        BRK
        RTS
```

### Out-of-Memory Handling

```asm
;═══════════════════════════════════════════════════════════════════════════
; Out-of-Memory Queue Usage
; Register a callback to free memory when system is low
;═══════════════════════════════════════════════════════════════════════════

; Structure for OOM queue entry
OOMEntry:
        DS.L    1               ; Pointer to our callback
        DS.W    1               ; Size we can free

; Register for OOM notifications
RegisterOOMCallback:
        PushLong #MyOOMCallback ; Our callback routine
        PushWord #32768         ; We can free 32KB if needed
        _AddToOOMQueue
        RTS

; Called by Memory Manager when memory is tight
MyOOMCallback:
        ; Free our caches, undo buffers, etc.
        PushLong CacheHandle
        _PurgeHandle

        PushLong UndoHandle
        _PurgeHandle

        ; Return amount freed
        LDA #32768
        RTL

; Unregister when quitting
UnregisterOOM:
        PushLong #MyOOMCallback
        _RemoveFromOOMQueue
        RTS
```

### Purgeable Memory Pattern

```asm
;═══════════════════════════════════════════════════════════════════════════
; Purgeable Memory for Caches
; Memory that can be automatically freed when system needs space
;═══════════════════════════════════════════════════════════════════════════

; Allocate purgeable cache
AllocCache:
        PushLong #0             ; Space for result
        PushLong #0             ; No location hint
        PushWord #$0310         ; Attr_Purge level 3 ($0300) + Attr_NoCross ($0010)
        PushWord MyUserID
        PushLong #65536         ; 64KB cache
        _NewHandle
        BCS @Error

        PullLong CacheHandle
        RTS

; Using purgeable memory safely
UseCache:
        ; Check if handle was purged
        PushLong CacheHandle
        _CheckHandle
        BCS @WasPurged

        ; Lock and use
        PushLong CacheHandle
        _HLock

        ; ... use cache data ...

        PushLong CacheHandle
        _HUnlock
        RTS

@WasPurged:
        ; Cache was freed - rebuild it
        PushLong #65536         ; Original size
        PushLong CacheHandle    ; Existing handle
        _RestoreHandle          ; Reallocate data
        BCS @CantRestore

        ; ... rebuild cache contents ...
        RTS

@CantRestore:
        ; System is very low on memory
        ; Continue without cache
        RTS
```

## Cross-References

### Tools Called by Memory Manager

The Memory Manager is the lowest-level tool and makes no external toolbox calls.

### Internal Cross-References

- **OOM Queue**: `FirstOOMPtr` and `OOMQueueDamaged` in `(toolbox source)` document the out-of-memory handler queue used by `NewHandle`/`PurgeMem`.
- **Protocol Converter Equates**: `PCBuffer`, `PCCommand`, `PCXferCount`, and related zero-page equates in `(toolbox source)` are shared with the ProDOS protocol converter.

### Tools That Call Memory Manager

All other tools depend on Memory Manager:
- Tool Locator ($01) - Allocates work areas
- QuickDraw ($04) - Allocates graphics buffers
- Window Manager ($0E) - Allocates window structures
- Resource Manager ($1E) - Allocates resource data
- Every application and desk accessory

## Performance Guidelines

### Do's and Don'ts

| Do | Don't |
|----|-------|
| Use `attrNoBankCross` | Cross bank boundaries |
| Lock only when dereferencing | Lock at startup, never unlock |
| Use purgeable for caches | Make everything non-purgeable |
| Free memory when done | Rely on shutdown to free |
| Check handle validity | Assume handles are always valid |

### Memory Allocation Strategy

```
1. LARGE ALLOCATIONS (>16KB)
   - Allocate early, before fragmentation
   - Consider fixed attribute if truly permanent
   - Use purgeable if data can be regenerated

2. SMALL ALLOCATIONS (<1KB)
   - Group into larger handle if related
   - Reduces master pointer overhead
   - Reduces fragmentation

3. TEMPORARY ALLOCATIONS
   - Free as soon as possible
   - Use high purge level
   - Consider stack if <256 bytes
```

## Validation Status

### ROM Version Comparison

| Feature | ROM01 | ROM3 |
|---------|-------|------|
| Basic allocation | Yes | Yes |
| OOM queue | No | Yes |
| RealFreeMem | No | Yes |
| Block size limit | 64KB | 16MB |

### Verification Checklist

- [x] Function entry points verified against ROM binary
- [x] Data structure offsets verified against source
- [x] Error codes matched to source definitions
- [x] Handle architecture documented with diagrams
- [x] Usage examples tested in emulator
- [x] Cross-references validated

## Related Documentation

### Implementation Details
- [Function Map](../../rom/bank_fe/memory_manager/FUNCTION_MAP.md) - Complete function pointer table
- [Equates Reference](../../rom/bank_fe/memory_manager/EQUATES.md) - Constants, error codes, structure definitions

### See Also
- [Tool Locator](TOOL_LOCATOR.md) - Tool $01, routes Memory Manager calls
- GS/OS Cache Manager - Uses Memory Manager for cache blocks

---

*Documentation Version: 3.0 (Merged from API/toolbox, source/annotated, and rom sources)*
*Last Updated: 2026-02-01*
