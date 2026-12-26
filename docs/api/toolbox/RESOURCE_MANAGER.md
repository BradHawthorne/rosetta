# Resource Manager Component Documentation

## Overview

| Property | Value |
|----------|-------|
| Component | Resource Manager |
| Tool Number | $1E |
| Version | $0103 (System 6.0.1) |
| ROM Versions | ROM01, ROM3 (as loadable tool) |
| Dependencies | Memory Manager ($02), Tool Locator ($01), GS/OS File System |
| Dependents | All applications and tools using resource files |
| Author | Dan Oliver (Apple Computer, 1988-1993) |

## Purpose

The Resource Manager provides a unified system for storing and retrieving typed data blocks from resource files:
- Named, typed data storage with unique IDs
- Automatic memory management for loaded resources
- Resource sharing across applications via the system resource file
- Resource converters for version compatibility
- Multi-file resource searching with configurable depth
- Preloading for performance optimization

## Historical Context

### Why Resources?

Before resource-based architectures, application data was embedded directly in the executable:

```
Traditional Application (Pre-1984)
════════════════════════════════════════════════════════════════
┌──────────────────────────────────────────────────────────────┐
│ EXECUTABLE CODE                                               │
│ ┌──────────────────────────────────────────────────────────┐ │
│ │ lda #$48     ; 'H'                                        │ │
│ │ jsr putChar                                               │ │
│ │ lda #$65     ; 'e'                                        │ │
│ │ jsr putChar                                               │ │
│ │ lda #$6C     ; 'l' ... and so on for entire string!      │ │
│ └──────────────────────────────────────────────────────────┘ │
└──────────────────────────────────────────────────────────────┘

Problems:
  - Changing "Hello" requires recompiling entire application
  - Translators need access to source code
  - Same string data might exist multiple times
  - Graphics/sounds/menus all embedded in code
  - No way to share common resources between apps
```

**The Resource Solution:**

Separate data from code. Resources are typed, identified chunks of data stored in a structured file:

```
Resource-Based Application (1984+)
════════════════════════════════════════════════════════════════

 APPLICATION FILE               RESOURCE FORK
┌────────────────────┐        ┌────────────────────────────────┐
│ CODE FORK          │        │ Resource Map                   │
│ ──────────         │        │ ─────────────                  │
│ pea #$8015         │        │ rAlertString #1 → offset $100  │
│ pea #1             │        │ rIcon #100     → offset $200   │
│ _LoadResource      │◄───────│ rMenu #128     → offset $500   │
│ ; Returns handle   │        ├────────────────────────────────┤
│ ; to "File Error"  │        │ Resource Data                  │
│                    │        │ ─────────────                  │
│                    │        │ $100: "File not found"         │
│                    │        │ $200: [icon bitmap data]       │
│                    │        │ $500: [menu structure]         │
└────────────────────┘        └────────────────────────────────┘

Benefits:
  ✓ Change strings without recompiling
  ✓ Translators edit resources, not code
  ✓ Shared resources via Sys.Resources file
  ✓ Tools can edit resources visually (ResEdit)
  ✓ Memory loaded only when needed
```

### The GS/OS Resource File Format

Apple chose an on-disk format optimized for random access:

```
Resource Fork Structure
════════════════════════════════════════════════════════════════

┌────────────────────────────────────────────────────────────────┐
│ HEADER (128 bytes)                                              │
│ ┌────────────────┬──────────────────────────────────────────┐  │
│ │ rFileVersion   │ $00000000 - Format version                │  │
│ │ rFileToMap     │ Offset to resource map                    │  │
│ │ rFileMapSize   │ Size of map in bytes                      │  │
│ │ rFileMemo      │ 128 bytes reserved for application        │  │
│ └────────────────┴──────────────────────────────────────────┘  │
├────────────────────────────────────────────────────────────────┤
│ RESOURCE DATA AREA                                              │
│ ┌──────────────────────────────────────────────────────────┐   │
│ │ Resource #1 data bytes...                                 │   │
│ ├──────────────────────────────────────────────────────────┤   │
│ │ [Free block - previously deleted resource]                │   │
│ ├──────────────────────────────────────────────────────────┤   │
│ │ Resource #2 data bytes...                                 │   │
│ ├──────────────────────────────────────────────────────────┤   │
│ │ Resource #3 data bytes...                                 │   │
│ └──────────────────────────────────────────────────────────┘   │
├────────────────────────────────────────────────────────────────┤
│ RESOURCE MAP                                                    │
│ ┌────────────────────────────────────────────────────────────┐ │
│ │ mapNext      - Link to next map (in memory only)           │ │
│ │ mapFlag      - Bit flags (changed, read-write)             │ │
│ │ mapOffset    - Map's file position                         │ │
│ │ mapSize      - Size of map in file                         │ │
│ │ mapToIndex   - Offset to resource index                    │ │
│ │ mapFileNum   - GS/OS file reference number                 │ │
│ │ mapID        - Unique ID for this open file                │ │
│ │ mapIndexSize - Total index slots                           │ │
│ │ mapIndexUsed - Used index slots                            │ │
│ │ mapFreeList  - Free block records                          │ │
│ │ [Resource Index Array]                                     │ │
│ └────────────────────────────────────────────────────────────┘ │
└────────────────────────────────────────────────────────────────┘
```

### Resource Index Entry Format

Each resource is tracked by a 20-byte index entry:

```
Resource Index Entry (20 bytes)
════════════════════════════════════════════════════════════════
Offset  Size  Field       Description
──────  ────  ──────────  ────────────────────────────────────────
+$00    2     resType     Resource type (e.g., $8001 = rIcon)
+$02    4     resID       Resource ID (application-assigned)
+$06    4     resOffset   File offset to resource data
+$0A    2     resAttr     Attribute flags
+$0C    4     resSize     Size of resource in bytes
+$10    4     resHandle   Memory handle when loaded (0 if not)
──────  ────  ──────────  ────────────────────────────────────────
Total: $14 (20) bytes per resource
```

### Resource Attributes

```
resAttr Bit Field ($+0A in index entry)
════════════════════════════════════════════════════════════════
Bit   Hex     Name           Meaning
───   ────    ────────────   ──────────────────────────────────────
5     $0020   resChanged     Resource needs to be written to disk
6     $0040   resPreLoad     Load when file opens
7     $0080   resProtected   Cannot be removed or modified
10    $0400   resAbsLoad     Load at absolute address
11    $0800   resConverter   Needs converter on read/write
───   ────    ────────────   ──────────────────────────────────────

Memory Manager Attribute Pass-through (bits passed to NewHandle):
Bits 2-4, 8-9, 14-15 ($C31C mask)
```

### The System Resource File

GS/OS maintains a global "Sys.Resources" file that all applications search:

```
Resource Search Order
════════════════════════════════════════════════════════════════

Application requests LoadResource(rIcon, #100):

Search Order (controlled by SetResourceFileDepth):
┌─────────────────────────────────────────────────────────────┐
│ 1. Current Resource File (application-specific)             │
│    └─ Not found? Continue...                                │
├─────────────────────────────────────────────────────────────┤
│ 2. Other Application Files (in open order)                  │
│    └─ Not found? Continue...                                │
├─────────────────────────────────────────────────────────────┤
│ 3. System Resource File (Sys.Resources)                     │
│    └─ Contains shared icons, cursors, patterns              │
│    └─ Always ID #1, read-only                               │
└─────────────────────────────────────────────────────────────┘

Benefits:
  - Applications automatically get system resources
  - System-wide icon/cursor themes possible
  - Reduced memory - shared resources loaded once
```

## Architecture Diagram

```
┌─────────────────────────────────────────────────────────────────────────────┐
│                      RESOURCE MANAGER ARCHITECTURE                           │
├─────────────────────────────────────────────────────────────────────────────┤
│                                                                              │
│   Application Layer                                                          │
│   ════════════════                                                           │
│   ┌─────────────────────────────────────────────────────────────────┐       │
│   │  Application Code                                                │       │
│   │  ────────────────                                                │       │
│   │  _ResourceStartUp(myUserID)      ; Log in as resource user      │       │
│   │  _OpenResourceFile(pathname)     ; Open my resource file        │       │
│   │  handle = _LoadResource(type, id) ; Load resource into memory   │       │
│   │  _ReleaseResource(purge, type, id) ; Mark as purgeable          │       │
│   │  _CloseResourceFile(fileID)       ; Close when done             │       │
│   │  _ResourceShutDown()              ; Log out                      │       │
│   └─────────────────────────────────────────────────────────────────┘       │
│                                    │                                         │
│                                    ▼                                         │
│   Resource Manager ($1E)                                                     │
│   ══════════════════════                                                     │
│   ┌────────────────────┐  ┌────────────────────┐  ┌────────────────────┐    │
│   │ File Operations    │  │ Resource Access    │  │ Search/Enumerate   │    │
│   │ ────────────────── │  │ ────────────────── │  │ ────────────────   │    │
│   │ CreateResourceFile │  │ LoadResource       │  │ CountTypes         │    │
│   │ OpenResourceFile   │  │ AddResource        │  │ GetIndType         │    │
│   │ CloseResourceFile  │  │ RemoveResource     │  │ CountResources     │    │
│   │ UpdateResourceFile │  │ WriteResource      │  │ GetIndResource     │    │
│   │                    │  │ ReleaseResource    │  │ UniqueResourceID   │    │
│   └────────────────────┘  └────────────────────┘  └────────────────────┘    │
│   ┌────────────────────┐  ┌────────────────────┐  ┌────────────────────┐    │
│   │ Attribute Control  │  │ Context Control    │  │ Converters         │    │
│   │ ────────────────── │  │ ────────────────── │  │ ────────────────── │    │
│   │ GetResourceAttr    │  │ SetCurResourceFile │  │ ResourceConverter  │    │
│   │ SetResourceAttr    │  │ SetCurResourceApp  │  │ (read/write hooks) │    │
│   │ SetResourceID      │  │ SetResourceLoad    │  │                    │    │
│   │ MarkResourceChange │  │ SetResourceFileDep │  │                    │    │
│   └────────────────────┘  └────────────────────┘  └────────────────────┘    │
│                                    │                                         │
│                                    ▼                                         │
│   Internal Subsystems                                                        │
│   ═══════════════════                                                        │
│   ┌──────────────────────────────────────────────────────────────────┐      │
│   │ Application Registry          Map Manager           Free Block   │      │
│   │ ────────────────────          ───────────           ──────────   │      │
│   │ ┌─────────────────┐      ┌─────────────────┐    ┌────────────┐  │      │
│   │ │App $401E (ResMgr)│     │mapNext─►        │    │Free List   │  │      │
│   │ │ appFiles─►map1  │      │mapFlag          │    │Records     │  │      │
│   │ │ appCur─►map1    │      │mapOffset        │    │(offset+size│  │      │
│   │ │ appConverters   │      │mapIndexSize     │    │ pairs)     │  │      │
│   │ ├─────────────────┤      │mapIndexUsed     │    └────────────┘  │      │
│   │ │App $1001        │      │[Resource Index] │                    │      │
│   │ │ appFiles─►map2  │      └────────┬────────┘                    │      │
│   │ │ appCur─►map2    │               │                             │      │
│   │ └─────────────────┘               ▼                             │      │
│   │                           ┌─────────────────────────────┐       │      │
│   │                           │ Resource Index Entry        │       │      │
│   │                           │ type=$8001, ID=$0064        │       │      │
│   │                           │ offset=$1200, size=$0400    │       │      │
│   │                           │ handle=$00020000 (loaded)   │       │      │
│   │                           └─────────────────────────────┘       │      │
│   └──────────────────────────────────────────────────────────────────┘      │
│                                    │                                         │
│                    ┌───────────────┼───────────────┐                        │
│                    ▼               ▼               ▼                        │
│              ┌──────────┐   ┌──────────┐   ┌──────────────┐                 │
│              │ Memory   │   │ GS/OS    │   │ Tool         │                 │
│              │ Manager  │   │ File I/O │   │ Locator      │                 │
│              │ ($02)    │   │          │   │ ($01)        │                 │
│              └──────────┘   └──────────┘   └──────────────┘                 │
│                                                                              │
└─────────────────────────────────────────────────────────────────────────────┘
```

## Data Structures

### Resource File Header

```
Resource File Header (rFileHeader)
════════════════════════════════════════════════════════════════
Offset  Size  Field         Value/Description
──────  ────  ────────────  ────────────────────────────────────────
+$00    4     rFileVersion  $00000000 (current format version)
+$04    4     rFileToMap    Offset from file start to map
+$08    4     rFileMapSize  Size of map in bytes
+$0C    128   rFileMemo     Application-reserved area
──────  ────  ────────────  ────────────────────────────────────────
Total: $8C (140) bytes
```

### Resource Map (In-Memory)

```
Resource Map Structure (mapRecord)
════════════════════════════════════════════════════════════════
Offset  Size  Field           Description
──────  ────  ──────────────  ────────────────────────────────────────
+$00    4     mapNext         Next map in linked list (in memory)
+$04    2     mapFlag         Bit flags (see below)
+$06    4     mapOffset       Map's file position
+$0A    4     mapSize         Size of map in file
+$0E    2     mapToIndex      Offset to index within map
+$10    2     mapFileNum      GS/OS file reference number
+$12    2     mapID           Unique file ID (1 = system file)
+$14    4     mapIndexSize    Total number of index slots
+$18    4     mapIndexUsed    Number of resources
+$1C    2     mapFreeListSize Total free block records
+$1E    2     mapFreeListUsed Used free block records
+$20    var   mapFreeList     Array of free block records
        var   [Resource Index] Array of resource entries
──────  ────  ──────────────  ────────────────────────────────────────

mapFlag Bits:
  Bit 0 ($0001): fileReadWrite - File opened read/write
  Bit 1 ($0002): mapChanged - Map needs to be written to disk
```

### Application Record

```
Application Record (appRecord)
════════════════════════════════════════════════════════════════
Offset  Size  Field          Description
──────  ────  ────────────── ────────────────────────────────────────
+$00    2     appFlag        0=available, 1=used, $FFFF=end
+$02    2     appID          User ID of application
+$04    4     appFiles       Handle to first map in linked list
+$08    4     appCur         Handle to current map
+$0C    4     appConverters  Handle to converter list
+$10    2     appReadFlag    1=load resources, 0=return handles only
+$12    2     appFileDepth   Number of files to search ($FFFF=all)
──────  ────  ──────────────  ────────────────────────────────────────
Total: $14 (20) bytes per application
```

### Free Block Record

```
Free Block Record (blkRecord)
════════════════════════════════════════════════════════════════
Offset  Size  Field      Description
──────  ────  ────────── ────────────────────────────────────────
+$00    4     blkOffset  File offset to free block
+$04    4     blkSize    Size of free block in bytes
──────  ────  ────────── ────────────────────────────────────────
Total: $08 (8) bytes per free block record

Note: The last free block always extends to EOF with size=$FFFFFFFF-offset
```

## Resource Type Numbers

```
Standard Resource Types (System-Defined)
════════════════════════════════════════════════════════════════
Range           Owner           Examples
──────────────  ──────────────  ────────────────────────────────
$0000           Illegal         Never use
$0001-$7FFF     Applications    Application-specific resources
$8001-$BFFF     Apple Eng.      Standard UI resources (below)
$C000-$CFFF     Apple DTS       Developer-defined
$D000-$D7FF     Foundation      Third-party frameworks
$D800-$DFFF     A2PRO           Community-allocated
$E000-$FFFF     Reserved        Future use

Common Apple-Defined Types:
────────────────────────────────────────────────────────────────
$8001 rIcon             Icon data (various sizes)
$8002 rPicture          QuickDraw picture
$8003 rControlList      List of control templates
$8004 rControlTemplate  Control definition
$8005 rC1InputString    Class 1 GS/OS pathname
$8006 rPString          Pascal string
$8007 rStringList       Array of Pascal strings
$8008 rMenuBar          Menu bar definition
$8009 rMenu             Menu definition
$800A rMenuItem         Menu item definition
$800E rWindParam1       Window parameter list (simple)
$800F rWindParam2       Window parameter list (extended)
$8014 rResName          Resource name string
$8015 rAlertString      AlertWindow message
$8017 rCodeResource     Executable code segment
$8018 rCDEVCode         Control panel code
$8027 rCursor           Cursor image data
$8029 rVersion          Version information
```

## Entry Points

| Call Number | Name | Parameters In | Parameters Out |
|-------------|------|---------------|----------------|
| $011E | ResourceBootInit | — | — |
| $021E | ResourceStartUp | userID:word | — |
| $031E | ResourceShutDown | — | — |
| $041E | ResourceVersion | — | version:word |
| $051E | ResourceReset | — | — |
| $061E | ResourceStatus | — | status:word |
| $091E | CreateResourceFile | auxType:long, fileType:word, access:word, pathname:long | — |
| $0A1E | OpenResourceFile | access:word, mapPtr:long, pathname:long | fileID:word |
| $0B1E | CloseResourceFile | fileID:word | — |
| $0C1E | AddResource | handle:long, attr:word, type:word, ID:long | — |
| $0D1E | UpdateResourceFile | fileID:word | — |
| $0E1E | LoadResource | type:word, ID:long | handle:long |
| $0F1E | RemoveResource | type:word, ID:long | — |
| $101E | MarkResourceChange | flag:word, type:word, ID:long | — |
| $111E | SetCurResourceFile | fileID:word | — |
| $121E | GetCurResourceFile | — | fileID:word |
| $131E | SetCurResourceApp | userID:word | — |
| $141E | GetCurResourceApp | — | userID:word |
| $151E | HomeResourceFile | type:word, ID:long | fileID:word |
| $161E | WriteResource | type:word, ID:long | — |
| $171E | ReleaseResource | purgeLevel:word, type:word, ID:long | — |
| $181E | DetachResource | type:word, ID:long | — |
| $191E | UniqueResourceID | IDrange:word, type:word | ID:long |
| $1A1E | SetResourceID | newID:long, type:word, ID:long | — |
| $1B1E | GetResourceAttr | type:word, ID:long | attr:word |
| $1C1E | SetResourceAttr | attr:word, type:word, ID:long | — |
| $1D1E | GetResourceSize | type:word, ID:long | size:long |
| $1E1E | MatchResourceHandle | result:long, handle:long | — |
| $1F1E | GetOpenFileRefNum | fileID:word | refNum:word |
| $201E | CountTypes | — | count:word |
| $211E | GetIndType | index:word | type:word |
| $221E | CountResources | type:word | count:long |
| $231E | GetIndResource | type:word, index:long | ID:long |
| $241E | SetResourceLoad | flag:word | oldFlag:word |
| $251E | SetResourceFileDepth | depth:word | oldDepth:word |
| $261E | GetMapHandle | fileID:word | handle:long |
| $271E | LoadAbsResource | address:long, type:word, ID:long | handle:long |
| $281E | ResourceConverter | flags:word, type:word, procedure:long | — |
| $291E | LoadResource2 | flags:word, buffer:long, type:word, ID:long | handle:long |
| $2A1E | RMFindNamedResource | type:word, name:long | ID:long |
| $2B1E | RMGetResourceName | buffer:long, type:word, ID:long | — |
| $2C1E | RMLoadNamedResource | type:word, name:long | handle:long |
| $2D1E | RMSetResourceName | name:long, type:word, ID:long | — |
| $2E1E | OpenResourceFileByID | access:word, userID:word | oldCurApp:word |
| $2F1E | CompactResourceFile | flags:word, fileID:word | — |

## Function Reference

### Startup and Shutdown

#### ResourceStartUp ($021E)

**Register an application with the Resource Manager.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: ResourceStartUp                                                    │
│ Number:   $021E                                                              │
│ Purpose:  Log in as a Resource Manager user                                  │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:WORD - Application's User ID                                  │
│ Output:   C = Clear on success                                               │
│           A = 0 on success, error code on failure                            │
├─────────────────────────────────────────────────────────────────────────────┤
│ What it does:                                                                │
│   1. Finds available slot in application registry                           │
│   2. Records user ID in slot                                                 │
│   3. Adds system resource file to application's search list                 │
│   4. Sets default search depth to $FFFF (all files)                         │
│   5. Sets resource load flag to TRUE                                         │
│   6. Makes this application the current resource app                        │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:   resDupStartUp ($1E12) - Already started with this user ID         │
│           memErr - Cannot allocate application record                        │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - Must be called before any other Resource Manager calls          │
│           - The Resource Manager itself uses user ID $401E                  │
│           - System file (Sys.Resources) is automatically added              │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### ResourceShutDown ($031E)

**Unregister from Resource Manager and free resources.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: ResourceShutDown                                                   │
│ Number:   $031E                                                              │
│ Purpose:  Log out and clean up all resources                                 │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    None                                                               │
│ Output:   C = Clear on success                                               │
│           A = 0 on success, error code on failure                            │
├─────────────────────────────────────────────────────────────────────────────┤
│ What it does:                                                                │
│   1. Closes all resource files opened by this application                   │
│   2. Frees all resources in system file loaded by this app                  │
│   3. Removes application from registry                                       │
│   4. Frees application's converter list                                      │
│   5. Sets Resource Manager ($401E) as current app                           │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:   resInvalidShutDown ($1E0F) - Cannot shut down $401E               │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - Always call this when application quits                         │
│           - Resources loaded from system file are freed if owned by app     │
│           - The $401E user ID (Resource Manager itself) cannot be shut down │
└─────────────────────────────────────────────────────────────────────────────┘
```

### File Operations

#### CreateResourceFile ($091E)

**Create or initialize a resource fork.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: CreateResourceFile                                                 │
│ Number:   $091E                                                              │
│ Purpose:  Create file with empty resource fork or initialize existing       │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:LONG - Auxiliary type (if creating new file)                 │
│           PUSH:WORD - File type (if creating new file)                       │
│           PUSH:WORD - Access ($E3 = read/write/rename/delete)               │
│           PUSH:LONG - Pointer to GS/OS Class 1 pathname                     │
│ Output:   C = Clear on success                                               │
│           A = 0 on success, error code on failure                            │
├─────────────────────────────────────────────────────────────────────────────┤
│ Behavior:                                                                    │
│   If file doesn't exist:                                                     │
│     - Creates file with extended storage type ($0005)                       │
│     - Initializes empty resource fork                                        │
│   If file exists with empty resource fork:                                   │
│     - Initializes resource fork                                              │
│   If file exists with non-empty resource fork:                               │
│     - Returns resForkUsed error                                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:   resForkUsed ($1E01) - Resource fork already has data              │
│           GS/OS errors - File system errors                                  │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### OpenResourceFile ($0A1E)

**Open a resource file and add to search list.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: OpenResourceFile                                                   │
│ Number:   $0A1E                                                              │
│ Purpose:  Open resource file and make it current                             │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:WORD - Space for result (file ID)                            │
│           PUSH:WORD - Request access (1=read, 3=read/write)                 │
│                       Bit 15 = don't preload resources                       │
│           PUSH:LONG - Map address in memory (NIL = read from disk)          │
│           PUSH:LONG - Pathname (NIL = open system file)                     │
│ Output:   WORD - Unique file ID for this open file                          │
│           C = Clear on success                                               │
├─────────────────────────────────────────────────────────────────────────────┤
│ What it does:                                                                │
│   1. Opens resource fork using GS/OS Open                                   │
│   2. Reads and validates resource map                                        │
│   3. Allocates memory for map (or uses provided map address)                │
│   4. Assigns unique file ID (1 = system file)                               │
│   5. Adds map to application's file list (becomes current file)             │
│   6. Preloads resources marked resPreLoad (unless bit 15 set)               │
├─────────────────────────────────────────────────────────────────────────────┤
│ Special: Pathname = NIL opens Sys.Resources (returns resSysIsOpen if open)  │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:   resBadFormat ($1E02) - Unknown resource fork format               │
│           resSysIsOpen ($1E0B) - System file already open                   │
│           resNoUniqueID ($1E09) - Too many open files                       │
│           GS/OS errors - File not found, no access, etc.                    │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### CloseResourceFile ($0B1E)

**Close resource file and remove from search list.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: CloseResourceFile                                                  │
│ Number:   $0B1E                                                              │
│ Purpose:  Close resource file, flush changes, free resources                 │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:WORD - File ID (0 = close all app's files)                   │
│                       Bit 15 = force close even on error                    │
│ Output:   C = Clear on success                                               │
│           A = 0 on success, error code on failure                            │
├─────────────────────────────────────────────────────────────────────────────┤
│ What it does:                                                                │
│   1. Writes any changed resources to disk                                    │
│   2. Writes map if changed                                                   │
│   3. Closes GS/OS file                                                       │
│   4. Frees all loaded resources from this file                              │
│   5. Frees map handle                                                        │
│   6. Removes from application's file list                                    │
├─────────────────────────────────────────────────────────────────────────────┤
│ Special: File ID = 0 closes all files opened by current application         │
│          Bit 15 forces close even if flush fails (file may be corrupted)    │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:   resFileNotFound ($1E07) - Invalid file ID (if ID != 0)            │
│           GS/OS errors - Write errors during flush                           │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### UpdateResourceFile ($0D1E)

**Write all changed resources and map to disk.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: UpdateResourceFile                                                 │
│ Number:   $0D1E                                                              │
│ Purpose:  Flush changes without closing file                                 │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:WORD - File ID                                               │
│ Output:   C = Clear on success                                               │
│           A = 0 on success, error code on failure                            │
├─────────────────────────────────────────────────────────────────────────────┤
│ What it does:                                                                │
│   1. Walks resource index looking for resChanged flag                       │
│   2. Writes each changed resource to disk                                    │
│   3. Clears resChanged flag                                                  │
│   4. Writes map if mapChanged flag set                                       │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:   resFileNotFound ($1E07) - Invalid file ID                         │
│           resDiskFull ($1E0E) - Not enough disk space                       │
│           GS/OS errors - Write errors                                        │
└─────────────────────────────────────────────────────────────────────────────┘
```

### Resource Access

#### LoadResource ($0E1E)

**Load a resource into memory.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: LoadResource                                                       │
│ Number:   $0E1E                                                              │
│ Purpose:  Find and load resource, return handle                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:LONG - Space for result (handle)                             │
│           PUSH:WORD - Resource type                                          │
│           PUSH:LONG - Resource ID                                            │
│ Output:   LONG - Handle to resource data (NIL if error)                     │
│           C = Clear on success                                               │
│           A = 0 on success, error code on failure                            │
├─────────────────────────────────────────────────────────────────────────────┤
│ Search Order:                                                                │
│   1. Current file first                                                      │
│   2. Other open files (up to SetResourceFileDepth limit)                    │
│   3. System resource file                                                    │
├─────────────────────────────────────────────────────────────────────────────┤
│ What it does:                                                                │
│   1. Searches for resource by type and ID                                   │
│   2. If already loaded, returns existing handle                             │
│   3. If not loaded, allocates handle using resAttr for MM attributes        │
│   4. Reads resource data from disk                                           │
│   5. Calls converter if resConverter attribute set                          │
│   6. Stores handle in resHandle field of index                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:   resNotFound ($1E06) - Resource not found                          │
│           resNoConverter ($1E03) - Converter needed but not registered      │
│           Memory Manager errors - Cannot allocate                            │
│           GS/OS errors - Read errors                                         │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### AddResource ($0C1E)

**Add a new resource to the current file.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: AddResource                                                        │
│ Number:   $0C1E                                                              │
│ Purpose:  Add resource to current resource file                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:LONG - Handle to resource data                               │
│           PUSH:WORD - Resource attributes                                    │
│           PUSH:WORD - Resource type                                          │
│           PUSH:LONG - Resource ID                                            │
│ Output:   C = Clear on success                                               │
│           A = 0 on success, error code on failure                            │
├─────────────────────────────────────────────────────────────────────────────┤
│ What it does:                                                                │
│   1. Validates type != 0 and ID != 0                                        │
│   2. Checks file is open read/write                                          │
│   3. Checks resource doesn't already exist                                   │
│   4. Ensures free records available for map growth                          │
│   5. Finds or allocates space in file (allocates past EOF if needed)        │
│   6. Adds index entry with handle, attr, type, ID, offset, size             │
│   7. Marks resource as changed for WriteResource                            │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:   resDupID ($1E05) - Type/ID already exists                         │
│           resNoCurFile ($1E04) - No current resource file                   │
│           resInvalidTypeOrID ($1E13) - Type=0 or ID=0                       │
│           invalidAccess ($004E) - File not opened read/write                │
│           resDiskFull ($1E0E) - Cannot allocate disk space                  │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### RemoveResource ($0F1E)

**Delete a resource from its file.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: RemoveResource                                                     │
│ Number:   $0F1E                                                              │
│ Purpose:  Remove resource from file and free memory                          │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:WORD - Resource type                                          │
│           PUSH:LONG - Resource ID                                            │
│ Output:   C = Clear on success                                               │
│           A = 0 on success, error code on failure                            │
├─────────────────────────────────────────────────────────────────────────────┤
│ What it does:                                                                │
│   1. Finds resource in current file                                          │
│   2. Checks file is open read/write                                          │
│   3. Disposes memory handle if loaded                                        │
│   4. Adds resource's file space to free list                                │
│   5. Removes index entry                                                     │
│   6. Decrements mapIndexUsed                                                 │
│   7. Marks map as changed                                                    │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:   resNotFound ($1E06) - Resource not found                          │
│           invalidAccess ($004E) - File not opened read/write                │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### ReleaseResource ($171E)

**Mark a resource as purgeable or dispose it.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: ReleaseResource                                                    │
│ Number:   $171E                                                              │
│ Purpose:  Make loaded resource purgeable or dispose it                       │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:WORD - Purge level (0-3, or special values)                  │
│           PUSH:WORD - Resource type                                          │
│           PUSH:LONG - Resource ID                                            │
│ Output:   C = Clear on success                                               │
│           A = 0 on success, error code on failure                            │
├─────────────────────────────────────────────────────────────────────────────┤
│ Purge Levels:                                                                │
│   0     - Not purgeable                                                      │
│   1-3   - Purgeable (higher = purge first)                                  │
│   $8000 - Dispose the resource handle immediately                           │
├─────────────────────────────────────────────────────────────────────────────┤
│ What it does:                                                                │
│   1. Finds resource                                                          │
│   2. If purge level 0-3: calls SetPurge on handle                           │
│   3. If $8000: calls DisposeHandle and clears resHandle                     │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:   resNotFound ($1E06) - Resource not found                          │
│           resHasChanged ($1E0C) - Cannot release changed resource           │
└─────────────────────────────────────────────────────────────────────────────┘
```

### Enumeration

#### CountResources ($221E)

**Count resources of a given type.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: CountResources                                                     │
│ Number:   $221E                                                              │
│ Purpose:  Return number of resources of specified type                       │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:LONG - Space for result (count)                              │
│           PUSH:WORD - Resource type ($0000 = count all types)               │
│ Output:   LONG - Count of matching resources                                │
│           C = Clear (always succeeds)                                        │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - Searches all files (respects SetResourceFileDepth)              │
│           - Type $0000 counts all resources across all open files           │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### UniqueResourceID ($191E)

**Generate a unique ID for a new resource.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: UniqueResourceID                                                   │
│ Number:   $191E                                                              │
│ Purpose:  Find an unused ID for a given type                                 │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:LONG - Space for result (ID)                                 │
│           PUSH:WORD - ID range ($FFFF = any, 0-$07FE = specific range)      │
│           PUSH:WORD - Resource type                                          │
│ Output:   LONG - Unique ID not used by any resource of that type            │
│           C = Clear on success                                               │
├─────────────────────────────────────────────────────────────────────────────┤
│ ID Ranges:                                                                   │
│   $FFFF       - Any ID ($00000001 to $07FEFFFF)                             │
│   $0000       - Range $00000001 to $0000FFFF                                │
│   $0001-$07FE - Range $XXXX0000 to $XXXXFFFF                                │
├─────────────────────────────────────────────────────────────────────────────┤
│ Algorithm:                                                                   │
│   1. Try highest used ID + 1                                                 │
│   2. Try lowest used ID - 1                                                  │
│   3. If both fail, hash all IDs to find any gap                             │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:   resNoUniqueID ($1E09) - All IDs in range are used                 │
│                                                                              │
│ Notes:    - IDs in range $07FF0000-$07FFFFFF are reserved for ROM overrides │
│           - Never returns $00000000 (illegal ID)                            │
└─────────────────────────────────────────────────────────────────────────────┘
```

## Error Codes

```
Resource Manager Error Codes
════════════════════════════════════════════════════════════════
Code    Hex     Name                  Description
─────   ──────  ──────────────────    ────────────────────────────────
$1E01   1+$1E00 resForkUsed           Resource fork already has data
$1E02   2+$1E00 resBadFormat          Unknown resource fork format
$1E03   3+$1E00 resNoConverter        No converter for resource type
$1E04   4+$1E00 resNoCurFile          No current resource file
$1E05   5+$1E00 resDupID              Duplicate type/ID combination
$1E06   6+$1E00 resNotFound           Resource was not found
$1E07   7+$1E00 resFileNotFound       Resource file not found
$1E08   8+$1E00 resBadAppID           User ID not in application list
$1E09   9+$1E00 resNoUniqueID         No unique ID available
$1E0A   10+$1E00 resIndexRange        Index out of range
$1E0B   11+$1E00 resSysIsOpen         System file already open
$1E0C   12+$1E00 resHasChanged        Resource marked as changed
$1E0D   13+$1E00 resDiffConverter     Different converter registered
$1E0E   14+$1E00 resDiskFull          Disk full during write
$1E0F   15+$1E00 resInvalidShutDown   Cannot shut down $401E
$1E10   16+$1E00 resNameNotFound      Resource name not found
$1E11   17+$1E00 resBadNameVers       Unknown rResName format
$1E12   18+$1E00 resDupStartUp        Duplicate startup with same ID
$1E13   19+$1E00 resInvalidTypeOrID   Type=0 or ID=0 is illegal
─────   ──────  ──────────────────    ────────────────────────────────
```

## Implementation Notes

### GS/OS Event Handling

The Resource Manager registers an OS event handler for system transitions:

```
OS Event Flags Handled
════════════════════════════════════════════════════════════════
toP8     ($0002)  - Switching to ProDOS 8
                    → Closes system file, shuts down Resource Manager
toGSOS   ($0004)  - Returning to GS/OS
                    → Re-initializes and reopens Sys.Resources
osShutdown ($0020) - System shutdown
                    → Only handles toP8, NOT shutdown (to keep
                      AlertWindow working during restart dialog)
```

### Resource Converters

Applications can register converters to transform resources on read/write:

```asm
; Register a converter for rPicture resources
        pea     $0001           ; Login flag (1 = register)
        pea     $8002           ; Resource type (rPicture)
        pea     MyConverter>>16 ; Converter routine address
        pea     MyConverter
        _ResourceConverter
```

Converter routine is called with:
- Input: Handle to raw resource data
- Output: Handle to converted data (can be same or different handle)

### Preload Optimization

Resources marked with `resPreLoad` are loaded when the file opens:

```
Preload Algorithm (v$0103):
════════════════════════════════════════════════════════════════
1. Scan index for resPreLoad attributes
2. Sort by file offset (faster sequential reads)
3. Load resources in disk order
4. Honor SetResourceLoad flag (can disable preloading)
5. Skip if OpenResourceFile bit 15 is set
```

### Map Growth

When adding resources exceeds index capacity:

```
Map Resize Process
════════════════════════════════════════════════════════════════
1. Current map has mapIndexSize slots, mapIndexUsed resources
2. AddResource finds no free slots
3. Allocate new map with +10 slots
4. Copy existing index entries
5. Update mapIndexSize
6. Free block management ensures space in file
7. Mark map as changed for next update
```

### Free Block Coalescing

When resources are removed, their file space becomes free:

```
Free Block Management
════════════════════════════════════════════════════════════════
Before RemoveResource:
┌───────────┬───────────┬───────────┬───────────┬───────┐
│ Res A     │ Free      │ Res B     │ Res C     │ EOF   │
│ $100      │ $200      │ $300      │ $400      │ free  │
└───────────┴───────────┴───────────┴───────────┴───────┘

Remove Res C:
┌───────────┬───────────┬───────────┬─────────────────────┐
│ Res A     │ Free      │ Res B     │ Free (coalesced)    │
│ $100      │ $200      │ $300      │ Was $400 + EOF      │
└───────────┴───────────┴───────────┴─────────────────────┘

The free block at $400 merges with EOF free block.
```

## Version History

```
Resource Manager Version History
════════════════════════════════════════════════════════════════
Version  Date        Changes
───────  ──────────  ────────────────────────────────────────────
$8100    Sep 1988    Alpha release
$8101    Dec 1988    Status version 5, disk full handling
$8102    Dec 1990    System-level file opens, LoadResource2
$0102    Feb 1992    System 6.0 final
$8103    Apr 1992    System 6.0.1d3, CompareNames fix
$0103    Apr 1993    System 6.0.1 final
                     - CompactResourceFile ($2F1E)
                     - fileReadWrite flag in mapFlag
                     - Write access validation
───────  ──────────  ────────────────────────────────────────────
```

## Known Issues and Limitations

### ROM 3 Control Manager Kludge

LoadResource contains a special case that detects calls from the ROM 3 Control Manager loading Code resources (recognized by the caller's return address falling within the ROM 3 Control Manager, near $FD/9DCB). When detected, system preferences are adjusted to prompt for a boot disk without a Cancel button. Because it depends on a specific ROM return address, this path is not ROMable.

### Maximum Open Files

The Resource Manager uses a 12-bit file ID hash, limiting to approximately 4095 open resource files system-wide.

### Map in Memory vs On Disk

The in-memory map structure differs from on-disk:
- `mapNext` is only meaningful in memory (linked list of open files)
- `resHandle` is zero on disk (populated when resource loads)

### System File Ownership

Resources loaded from Sys.Resources track which application loaded them. On shutdown, only that application's resources are freed - not all system resources.

---

## See Also

- [Memory Manager](MEMORY_MANAGER.md) - Handle management
- [Tool Locator](TOOL_LOCATOR.md) - Tool dispatch
- GS/OS Reference - File system operations
- Apple IIGS Toolbox Reference, Volume 3, Chapter 45

---

*Documents the GS/OS Resource Manager API (Tool $1E).*
