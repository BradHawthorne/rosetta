# Scrap Manager Component Documentation

## Overview

| Property | Value |
|----------|-------|
| Component | Scrap Manager |
| Tool Number | $16 |
| Location | Bank $FC |
| ROM Versions | ROM01, ROM3 |

## Historical Context: The Clipboard Revolution

### Before the Clipboard

In early computing, moving data between programs was painful:

```
CP/M Era (1970s):
┌──────────────────────────────────────────────────────────────┐
│  WordStar Document                                           │
│  ┌────────────────────────────────────────────────────────┐  │
│  │ The quick brown fox jumps over the lazy dog.           │  │
│  └────────────────────────────────────────────────────────┘  │
│                                                              │
│  To move this text to another program:                       │
│  1. Save document to disk                                    │
│  2. Exit WordStar                                            │
│  3. Run target program                                       │
│  4. Load file, manually extract text                         │
│  5. Delete temporary file                                    │
│                                                              │
│  No standard format - each program had its own file format!  │
└──────────────────────────────────────────────────────────────┘
```

### The Macintosh Innovation

The 1984 Macintosh introduced the **Clipboard** - a revolutionary concept:

```
The Clipboard Paradigm:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   ┌─────────────────┐      ┌───────────────┐      ┌──────────────┐ │
│   │   Application   │      │   CLIPBOARD   │      │  Application │ │
│   │      "A"        │──────│  (In Memory)  │──────│     "B"      │ │
│   └─────────────────┘ Cut/ └───────────────┘ Paste└──────────────┘ │
│                      Copy        ▲                                  │
│                                  │                                  │
│                            System-Wide                              │
│                         Shared Resource                             │
│                                                                     │
│   Key Innovation: Multiple data TYPES in same clipboard!           │
│   ┌───────────────────────────────────────────────────────────────┐│
│   │ textScrap: "Hello World"                                      ││
│   │ picScrap:  [QuickDraw picture data]                           ││
│   │ styleScrap: [Font/size/color info]                            ││
│   └───────────────────────────────────────────────────────────────┘│
│                                                                     │
│   Each app takes what it understands, ignores the rest!            │
└─────────────────────────────────────────────────────────────────────┘
```

### Why "Scrap"?

The term "scrap" comes from physical desk organization:

```
Physical Desk Metaphor:
┌─────────────────────────────────────────────────────────────────┐
│                                                                 │
│   ┌─────────────┐   ┌─────────────────────────┐                 │
│   │  CLIPBOARD  │   │     SCRAP PAPER          │                │
│   │  (Holding   │   │  ┌────────────────────┐  │                │
│   │   current   │   │  │ Quick note #1      │  │                │
│   │   content)  │   │  ├────────────────────┤  │                │
│   │             │   │  │ Clipping #2        │  │                │
│   │             │   │  ├────────────────────┤  │                │
│   │             │   │  │ Snippet #3         │  │                │
│   └─────────────┘   │  └────────────────────┘  │                │
│                     └─────────────────────────┘                 │
│                                                                 │
│   Macintosh: "Scrap" = data on the clipboard                    │
│              "Clipboard" = the visual representation            │
│                                                                 │
│   Show Clipboard in Edit menu = peek at what's on the scrap    │
└─────────────────────────────────────────────────────────────────┘
```

### The Apple IIGS Challenge

The IIGS faced unique clipboard challenges:

```
Memory Constraints:
┌────────────────────────────────────────────────────────────────────┐
│                                                                    │
│   Macintosh (1984): 128KB-512KB RAM, single-tasking               │
│   - Clipboard always in memory                                     │
│   - Lost on power off                                              │
│                                                                    │
│   Apple IIGS (1986): 256KB-8MB RAM, desk accessories               │
│   - Clipboard can be HUGE (full-color pictures)                    │
│   - Must survive app switches (DAs overlay current app)            │
│   - Need disk persistence for large scraps                         │
│                                                                    │
│   IIGS Solution: Automatic Memory/Disk Management                  │
│   ┌───────────────────────────────────────────────────────────┐   │
│   │                                                           │   │
│   │   Small scrap → Keep in memory (fast access)              │   │
│   │   Large scrap → Write to */CLIPBOARD file                 │   │
│   │                                                           │   │
│   │   UnloadScrap: Force to disk (free memory)                │   │
│   │   LoadScrap:   Bring back to memory (for access)          │   │
│   │                                                           │   │
│   └───────────────────────────────────────────────────────────┘   │
│                                                                    │
└────────────────────────────────────────────────────────────────────┘
```

## Purpose

Scrap Manager provides clipboard functionality for inter-application data transfer:
- Store and retrieve multiple data types in the scrap (clipboard)
- Automatic memory/disk management for large scraps
- Standard scrap types for text, pictures, sounds, and more
- ShowClipboard window for viewing clipboard contents (System 6.0.1+)

## Architecture

### Scrap Storage Model

The Scrap Manager maintains a collection of typed data items:
- Multiple scrap types can coexist (text + picture + sound, etc.)
- Scraps can be stored in memory or written to disk (CLIPBOARD file)
- LoadScrap/UnloadScrap manage memory-to-disk transfers

```
Scrap Data Model:
┌─────────────────────────────────────────────────────────────────────┐
│                         SCRAP MANAGER                               │
├─────────────────────────────────────────────────────────────────────┤
│                                                                     │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                    Scrap Table (Memory)                     │   │
│   ├──────────┬────────────┬─────────────────────────────────────┤   │
│   │  Type    │   Size     │   Handle → Data                     │   │
│   ├──────────┼────────────┼─────────────────────────────────────┤   │
│   │  $0000   │  1,234     │   $00/1200 → "Hello World..."       │   │
│   │ (text)   │  bytes     │                                     │   │
│   ├──────────┼────────────┼─────────────────────────────────────┤   │
│   │  $0001   │  45,678    │   $00/3400 → [QuickDraw picture]    │   │
│   │ (pict)   │  bytes     │                                     │   │
│   ├──────────┼────────────┼─────────────────────────────────────┤   │
│   │  $0002   │  12,000    │   $00/8800 → [Sound sample]         │   │
│   │ (sound)  │  bytes     │                                     │   │
│   └──────────┴────────────┴─────────────────────────────────────┘   │
│                                                                     │
│   Key Properties:                                                   │
│   • Each type appears at most ONCE                                  │
│   • PutScrap replaces existing type, doesn't append                 │
│   • Types are independent - can have text+pict+sound together       │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### Scrap State Machine

```
┌──────────────────────────────────────────────────────────────────────┐
│                         STATE MACHINE                                │
├──────────────────────────────────────────────────────────────────────┤
│                                                                      │
│                    ┌──────────────┐                                  │
│                    │   INITIAL    │                                  │
│                    │  (No Scrap)  │                                  │
│                    └──────┬───────┘                                  │
│                           │ PutScrap                                 │
│                           ▼                                          │
│   ┌────────────────────────────────────────────────────────────┐     │
│   │                                                            │     │
│   │   ┌─────────────────┐         ┌─────────────────────────┐  │     │
│   │   │   IN MEMORY     │         │      ON DISK            │  │     │
│   │   │   (State = 1)   │◄───────►│    (State = 0)          │  │     │
│   │   │                 │LoadScrap│                         │  │     │
│   │   │  - Fast access  │────────►│  - Memory freed         │  │     │
│   │   │  - Data in RAM  │         │  - Data in */CLIPBOARD  │  │     │
│   │   │                 │◄────────│                         │  │     │
│   │   │                 │UnloadSc │                         │  │     │
│   │   └─────────────────┘         └─────────────────────────┘  │     │
│   │                                                            │     │
│   └────────────────────────────────────────────────────────────┘     │
│           │                                   │                      │
│           │ ZeroScrap                         │ ZeroScrap            │
│           ▼                                   ▼                      │
│        Dispose handles              Delete CLIPBOARD file            │
│                                                                      │
└──────────────────────────────────────────────────────────────────────┘
```

### Scrap State

| State | Description |
|-------|-------------|
| 0 | Scrap is on disk (in CLIPBOARD file) |
| 1 | Scrap is in memory |

### CLIPBOARD File Format

```
*/CLIPBOARD File Structure (File Type $F9):
┌────────────────────────────────────────────────────────────────────┐
│  Offset   │ Size │ Content                                        │
├───────────┼──────┼────────────────────────────────────────────────┤
│  $0000    │  2   │ Number of scrap entries                        │
├───────────┼──────┼────────────────────────────────────────────────┤
│  $0002    │ var  │ Scrap Entry #1                                 │
│           │      │  +$00: Type (2 bytes)                          │
│           │      │  +$02: Size (4 bytes)                          │
│           │      │  +$06: Data (Size bytes)                       │
├───────────┼──────┼────────────────────────────────────────────────┤
│  ...      │ var  │ Scrap Entry #2                                 │
├───────────┼──────┼────────────────────────────────────────────────┤
│  ...      │ var  │ Scrap Entry #N                                 │
└───────────┴──────┴────────────────────────────────────────────────┘

Example File:
┌────────────────────────────────────────────────────────────────────┐
│  0000: 02 00                    ; 2 scrap entries                 │
│  0002: 00 00                    ; Entry 1: textScrap              │
│  0004: 0C 00 00 00              ; Size: 12 bytes                  │
│  0008: 48 65 6C 6C 6F 20 57 6F  ; "Hello Wo"                      │
│  0010: 72 6C 64 21              ; "rld!"                          │
│  0014: 01 00                    ; Entry 2: picScrap               │
│  0016: xx xx xx xx              ; Size: (picture size)            │
│  001A: ...                      ; QuickDraw picture data          │
└────────────────────────────────────────────────────────────────────┘
```

### Memory Management Strategy

```
Smart Scrap Caching:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Application Workflow:                                             │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   COPY Operation:                                           │   │
│   │   ├── ZeroScrap (clear old)                                 │   │
│   │   ├── PutScrap(textScrap, data) → Memory                    │   │
│   │   └── Data stays in memory for fast paste                   │   │
│   │                                                             │   │
│   │   MEMORY PRESSURE:                                          │   │
│   │   ├── Finder: "Need 200KB for large folder"                 │   │
│   │   ├── UnloadScrap → Write to */CLIPBOARD                    │   │
│   │   └── Memory handles disposed                               │   │
│   │                                                             │   │
│   │   PASTE Operation:                                          │   │
│   │   ├── GetScrap(textScrap)                                   │   │
│   │   ├── If on disk: LoadScrap automatically                   │   │
│   │   └── Copy data to application buffer                       │   │
│   │                                                             │   │
│   │   QUIT Application:                                         │   │
│   │   ├── UnloadScrap → Persist to disk                         │   │
│   │   └── Next app can LoadScrap to retrieve                    │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

## Entry Points

| Address | Name | Purpose |
|---------|------|---------|
| $E11600 | SCRAP_DISPATCH | Scrap Manager dispatch vector |

## Function Reference

### Initialization

| Function | Number | Description |
|----------|--------|-------------|
| ScrapBootInit | $0116 | Boot-time initialization |
| ScrapStartUp | $0216 | Start Scrap Manager (no-op) |
| ScrapShutDown | $0316 | Shut down Scrap Manager (no-op) |
| ScrapVersion | $0416 | Get version number |
| ScrapReset | $0516 | Reset - dispose all scraps |
| ScrapStatus | $0616 | Get status |

### Scrap Operations

| Function | Number | Description |
|----------|--------|-------------|
| ZeroScrap | $0B16 | Clear all scraps |
| PutScrap | $0C16 | Add data to scrap |
| GetScrap | $0D16 | Copy scrap to user buffer |
| GetScrapHandle | $0E16 | Get handle to scrap data |
| GetScrapSize | $0F16 | Get size of scrap type |

### Memory Management

| Function | Number | Description |
|----------|--------|-------------|
| UnloadScrap | $0916 | Write scrap to disk |
| LoadScrap | $0A16 | Read scrap from disk |

### Path Management

| Function | Number | Description |
|----------|--------|-------------|
| GetScrapPath | $1016 | Get clipboard file path |
| SetScrapPath | $1116 | Set clipboard file path |

### State Queries

| Function | Number | Description |
|----------|--------|-------------|
| GetScrapCount | $1216 | Get modification count |
| GetScrapState | $1316 | Get memory/disk state |
| GetIndScrap | $1416 | Get info on Nth scrap (System 6.0+) |

### User Interface

| Function | Number | Description |
|----------|--------|-------------|
| ShowClipboard | $1516 | Show/hide clipboard window (System 6.0.1+) |

## Data Structures

### ScrapRec (Scrap Record)

```
ScrapRec Structure (10 bytes):
┌────────────────────────────────────────────────────────────────────┐
│  Offset   │ Size │ Name        │ Description                      │
├───────────┼──────┼─────────────┼──────────────────────────────────┤
│  +$00     │  2   │ ScrapType   │ Type identifier ($0000-$FFFF)    │
│  +$02     │  4   │ ScrapSize   │ Size of data in bytes            │
│  +$06     │  4   │ ScrapHandle │ Memory Manager handle to data    │
├───────────┴──────┴─────────────┴──────────────────────────────────┤
│  Total Size: 10 bytes per entry                                   │
└────────────────────────────────────────────────────────────────────┘

Memory Layout Example:
┌────────────────────────────────────────────────────────────────────┐
│  ScrapRec for text clipboard:                                     │
│  ┌──────────┬──────────────────────────────────────────────────┐  │
│  │ $0000    │ ScrapType = $0000 (textScrap)                    │  │
│  │ $0002    │ ScrapSize = $0000000C (12 bytes)                 │  │
│  │ $0006    │ ScrapHandle = $00/1200                           │  │
│  └──────────┴──────────────────────────────────────────────────┘  │
│                        │                                          │
│                        ▼                                          │
│  ┌──────────────────────────────────────────────────────────────┐ │
│  │ Handle $00/1200 → "Hello World!"                             │ │
│  └──────────────────────────────────────────────────────────────┘ │
└────────────────────────────────────────────────────────────────────┘
```

### Standard Scrap Types

```
Scrap Type Hierarchy:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   APPLE RESERVED ($0000-$00FF):                                     │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  $0000 textScrap     Plain ASCII/MacRoman text              │   │
│   │  $0001 picScrap      QuickDraw II picture (PICT)            │   │
│   │  $0002 soundScrap    rSoundSample resource format           │   │
│   │  $0064 teStyleScrap  TextEdit style runs ($64 = 100)        │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   APPLICATION RANGE ($0100-$7FFF):                                  │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  Applications define their own types here                   │   │
│   │  Convention: Use 4-char creator codes as 2 bytes            │   │
│   │  Example: 'AW' = $4157 for AppleWorks                       │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   APPLE RESERVED - SPECIAL ($8000-$FFFF):                           │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  $4945 iconScrap     Icon + name/owner ('IE' = Icon Edit)   │   │
│   │  $8001 maskScrap     Picture mask (for transparency)        │   │
│   │  $8002 colorScrap    Color tables (32 bytes each)           │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

| Type | Value | Description |
|------|-------|-------------|
| textScrap | $0000 | Plain text |
| picScrap | $0001 | QuickDraw II picture |
| soundScrap | $0002 | Sound (rSoundSample format) |
| teStyleScrap | $0064 | TextEdit style information |
| iconScrap | $4945 | Icon with name/owner info ('IE') |
| maskScrap | $8001 | Picture mask |
| colorScrap | $8002 | Color tables (32 bytes each) |

### Scrap Type Ranges

| Range | Owner |
|-------|-------|
| $0000-$00FF | Reserved for Apple |
| $0100-$7FFF | Available for applications |
| $8000-$FFFF | Reserved for Apple |

### Multiple Type Scrap Example

```
Rich Copy Operation (TextEdit):
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   User selects styled text: "Hello World" (Bold, 14pt Geneva)       │
│                                                                     │
│   TextEdit copies THREE scrap types:                                │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   1. textScrap ($0000): Plain text for simple editors       │   │
│   │      ┌───────────────────────────────────────────────────┐  │   │
│   │      │ "Hello World"  (11 bytes)                         │  │   │
│   │      └───────────────────────────────────────────────────┘  │   │
│   │                                                             │   │
│   │   2. picScrap ($0001): Picture for graphics apps            │   │
│   │      ┌───────────────────────────────────────────────────┐  │   │
│   │      │ QuickDraw picture with styled text rendering       │  │   │
│   │      └───────────────────────────────────────────────────┘  │   │
│   │                                                             │   │
│   │   3. teStyleScrap ($0064): Style runs for TextEdit          │   │
│   │      ┌───────────────────────────────────────────────────┐  │   │
│   │      │ +$00: Number of runs (1)                          │  │   │
│   │      │ +$02: Run 0: offset 0, length 11                  │  │   │
│   │      │       Font: Geneva, Size: 14, Style: Bold         │  │   │
│   │      └───────────────────────────────────────────────────┘  │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Paste behavior:                                                   │
│   • Another TextEdit: Takes textScrap + teStyleScrap (preserves style)│
│   • SimpleText: Takes textScrap only (loses style)                  │
│   • Paint program: Takes picScrap (renders as image)                │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

## Function Details

### ZeroScrap ($0B16)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │    (empty)          │  No input parameters
         └─────────────────────┘

Output:  Accumulator = Error code (0 = success)
```

Clears all scrap data. If scrap is on disk, deletes the CLIPBOARD file. Increments the scrap count.

**Implementation Logic:**
```
ZeroScrap Algorithm:
┌─────────────────────────────────────────────────────────────────┐
│  1. Get current scrap state                                    │
│  2. IF state = IN_MEMORY:                                      │
│     ├── FOR each scrap entry:                                  │
│     │   └── DisposeHandle(ScrapHandle)                         │
│     └── Clear scrap table                                      │
│  3. IF state = ON_DISK:                                        │
│     └── Delete */CLIPBOARD file (GS/OS DestroyFile)            │
│  4. Increment scrap count                                      │
│  5. Set state = IN_MEMORY (empty but valid)                    │
└─────────────────────────────────────────────────────────────────┘
```

### PutScrap ($0C16)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │   SourcePtr (low)   │  Pointer to data to copy
  SP+02  │   SourcePtr (high)  │
  SP+04  │   ScrapType         │  Type identifier ($0000-$FFFF)
  SP+06  │   Length (low)      │  Number of bytes to store
  SP+08  │   Length (high)     │
         └─────────────────────┘
         Total: 10 bytes of parameters

Output:  Accumulator = Error code
```

Adds or replaces data of the specified type in the scrap. If the type already exists, it is replaced. Increments the scrap count.

**Implementation Logic:**
```
PutScrap Algorithm:
┌─────────────────────────────────────────────────────────────────┐
│  1. IF scrap is on disk:                                       │
│     └── LoadScrap (bring to memory)                            │
│  2. Search scrap table for ScrapType:                          │
│     ├── IF found:                                              │
│     │   ├── SetHandleSize(existingHandle, newLength)           │
│     │   └── Update ScrapSize field                             │
│     └── IF not found:                                          │
│         ├── NewHandle(Length, userid=ScrapMgr)                 │
│         └── Add new ScrapRec to table                          │
│  3. BlockMove(SourcePtr, *Handle, Length)                      │
│  4. Increment scrap count                                      │
└─────────────────────────────────────────────────────────────────┘
```

### GetScrap ($0D16)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │   ScrapType         │  Type to retrieve
  SP+02  │   DestHandle (low)  │  Handle for data copy (caller owns)
  SP+04  │   DestHandle (high) │
         └─────────────────────┘
         Total: 6 bytes of parameters

Output:  Data copied to DestHandle
         Handle resized to fit
         Accumulator = Error code
```

Copies the scrap data of the specified type to the user's handle. The handle is resized to fit the data.

**Key Behavior:** The caller provides a handle they own. GetScrap resizes it and copies data into it. This is safer than GetScrapHandle because the caller controls the memory.

### GetScrapHandle ($0E16)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │   ScrapType         │  Type to retrieve
  SP+02  │   ResultSpace (low) │  Space for returned handle
  SP+04  │   ResultSpace (high)│
         └─────────────────────┘
         Total: 6 bytes of parameters

Output:  Stack - ScrapHandle (long) - SHARED handle to scrap data
         Accumulator = Error code
```

Returns the handle to the scrap data **without copying**.

**Warning:** The caller should NOT dispose this handle - it belongs to Scrap Manager!

```
Handle Ownership:
┌─────────────────────────────────────────────────────────────────┐
│  GetScrap:        Caller provides handle, data is COPIED       │
│                   Caller owns handle, can dispose anytime       │
│                                                                 │
│  GetScrapHandle:  Scrap Manager owns handle, data is SHARED    │
│                   Do NOT dispose! Do NOT resize!               │
│                   Handle may become invalid after next          │
│                   ZeroScrap or PutScrap                         │
└─────────────────────────────────────────────────────────────────┘
```

### GetScrapSize ($0F16)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │   ScrapType         │  Type to query
  SP+02  │   ResultSpace (low) │  Space for returned size
  SP+04  │   ResultSpace (high)│
         └─────────────────────┘
         Total: 6 bytes of parameters

Output:  Stack - Size (long) - 0 if type not present
         Accumulator = Error code
```

Returns the size of the specified scrap type, or 0 if not present. Use this to check if a type exists and allocate appropriate buffers.

### UnloadScrap ($0916)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │    (empty)          │  No input parameters
         └─────────────────────┘

Output:  Accumulator = Error code
```

Writes the in-memory scrap to the CLIPBOARD file on disk. Use before quitting to preserve clipboard contents.

```
UnloadScrap File I/O:
┌─────────────────────────────────────────────────────────────────┐
│  1. IF already on disk → return (no-op)                        │
│  2. IF scrap table empty → return (nothing to save)            │
│  3. Create/overwrite */CLIPBOARD file:                         │
│     ├── GS/OS Create (fileType = $F9)                          │
│     ├── GS/OS Open                                             │
│     ├── Write entry count (word)                               │
│     ├── FOR each ScrapRec:                                     │
│     │   ├── Write ScrapType (word)                             │
│     │   ├── Write ScrapSize (long)                             │
│     │   └── Write *ScrapHandle (ScrapSize bytes)               │
│     └── GS/OS Close                                            │
│  4. DisposeHandle for each entry                               │
│  5. Set state = ON_DISK                                        │
└─────────────────────────────────────────────────────────────────┘
```

### LoadScrap ($0A16)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │    (empty)          │  No input parameters
         └─────────────────────┘

Output:  Accumulator = Error code
```

Reads the CLIPBOARD file from disk into memory. The file is deleted after successful load.

### GetScrapPath ($1016)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │   ResultSpace (low) │  Space for pathname pointer
  SP+02  │   ResultSpace (high)│
         └─────────────────────┘
         Total: 4 bytes of parameters

Output:  Stack - PathPtr (long) - pointer to GS/OS Class 1 pathname
         Accumulator = Error code
```

Returns a pointer to the current clipboard file path. Default is `*/CLIPBOARD` (boot volume).

### SetScrapPath ($1116)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │   PathPtr (low)     │  Pointer to new pathname
  SP+02  │   PathPtr (high)    │
         └─────────────────────┘
         Total: 4 bytes of parameters

Output:  Accumulator = Error code
```

Sets the path for the CLIPBOARD file. The pathname should be a GS/OS Class 1 pathname.

### GetScrapCount ($1216)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │   ResultSpace       │  Space for count (word)
         └─────────────────────┘
         Total: 2 bytes of parameters

Output:  Stack - Count (word) - modification count
         Accumulator = Error code
```

Returns a count that increments each time the scrap is modified (ZeroScrap or PutScrap). Applications can monitor this to detect clipboard changes.

```
Clipboard Change Detection:
┌─────────────────────────────────────────────────────────────────┐
│                                                                 │
│  Application maintains: LastKnownCount (word)                   │
│                                                                 │
│  In event loop idle time:                                       │
│  ┌───────────────────────────────────────────────────────────┐  │
│  │  currentCount = GetScrapCount()                           │  │
│  │  IF currentCount ≠ LastKnownCount:                        │  │
│  │      LastKnownCount = currentCount                        │  │
│  │      UpdatePasteMenuState()  ; Enable/disable Paste       │  │
│  │      InvalidateClipboardPreview()                         │  │
│  └───────────────────────────────────────────────────────────┘  │
│                                                                 │
│  This is MUCH faster than calling GetScrapSize every time!     │
│                                                                 │
└─────────────────────────────────────────────────────────────────┘
```

### GetScrapState ($1316)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │   ResultSpace       │  Space for state (word)
         └─────────────────────┘
         Total: 2 bytes of parameters

Output:  Stack - State (word) - 0=on disk, 1=in memory
         Accumulator = Error code
```

Returns whether the scrap is currently in memory or on disk.

### GetIndScrap ($1416)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │   BufferPtr (low)   │  Pointer to 10-byte buffer
  SP+02  │   BufferPtr (high)  │
  SP+04  │   Index             │  1-based scrap index
         └─────────────────────┘
         Total: 6 bytes of parameters

Output:  Buffer filled with ScrapRec (10 bytes):
           +$00: ScrapType (word)
           +$02: ScrapSize (long)
           +$06: ScrapHandle (long)
         Accumulator = Error code (error if index out of range)
```

Gets information about the Nth scrap entry. Use for enumerating all scrap types.

### ShowClipboard ($1516)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │   RectPtr (low)     │  Window position (or 0 = default)
  SP+02  │   RectPtr (high)    │
  SP+04  │   Flags             │  Operation flags
  SP+06  │   ResultSpace (low) │  Space for window pointer
  SP+08  │   ResultSpace (high)│
         └─────────────────────┘
         Total: 10 bytes of parameters

Flags:
  Bit 15 (0x8000): Open/bring to front the clipboard window
  Bit 14 (0x4000): Close the clipboard window if open

Output:  Stack - WindowPtr (long) - clipboard window pointer (or 0)
         Accumulator = Error code
```

The clipboard window displays the current scrap contents with type-specific rendering:
- **textScrap**: Scrollable text view
- **picScrap**: QuickDraw picture rendering
- **soundScrap**: Sound preview with playback button

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0000 | noError | No error |
| $1610 | scrapTypeError | Scrap type not found |
| $16FF | scrapNotImpError | Function not implemented |

## Version History

- Version 1.3d1 (Mar 1988): made ROMmable
- Version 1.4 (Jun 1988): System Disk 4.0
- Version 3.0 ($0300): April 1989
- Version $8301: GetIndScrap added (System 6.0)
- Version $8302: ShowClipboard added (System 6.0.1)
- Version $0302: Final 6.0.1 release

## Usage Examples

### Basic Cut/Copy Operation

```asm
; Application performs "Copy" - put text on clipboard
        _ZeroScrap                  ; Clear existing scrap
        bcs @error

        PushLong #TextLength        ; Length of text
        PushWord #textScrap         ; Type = text
        PushLong #TextBuffer        ; Pointer to text
        _PutScrap
        bcs @error
```

### Basic Paste Operation

```asm
; Application performs "Paste" - get text from clipboard
        pha                         ; Space for result
        pha
        PushWord #textScrap         ; Type we want
        _GetScrapSize
        pla                         ; Size low
        plx                         ; Size high
        bcs @noText                 ; Error = no text available

        ; Allocate buffer and get data
        PushLong MyHandle           ; Our handle
        PushWord #textScrap
        _GetScrap
        bcs @error
```

### Checking for Clipboard Changes

```asm
; Monitor clipboard for changes
        pha                         ; Space for count
        _GetScrapCount
        pla
        cmp LastScrapCount
        beq @noChange
        sta LastScrapCount
        ; Clipboard changed - update Paste menu item state
```

### Preserving Clipboard on Quit

```asm
; Before quitting, save clipboard to disk
        _UnloadScrap
        ; Ignore errors - clipboard may already be on disk
```

### Adding Multiple Types

```asm
; Copy with both text and styled text
        _ZeroScrap

        ; Add plain text
        PushLong #PlainTextLen
        PushWord #textScrap
        PushLong #PlainTextPtr
        _PutScrap

        ; Add styled text
        PushLong #StyledTextLen
        PushWord #teStyleScrap
        PushLong #StyledTextPtr
        _PutScrap
```

### Enumerating Scrap Contents

```asm
; List all scrap types (System 6.0+)
        lda #1                      ; Start at index 1
@loop:
        pha                         ; Save index
        pha                         ; Index parameter
        PushLong #ScrapBuffer       ; 10-byte buffer
        _GetIndScrap
        pla                         ; Restore index
        bcs @done                   ; Error = no more scraps

        ; ScrapBuffer now contains type, size, handle
        lda ScrapBuffer             ; Get type
        ; Process this scrap type...

        inc a                       ; Next index
        bra @loop
@done:
```

## Cross-References

### Tools Used

| Target | Purpose |
|--------|---------|
| Memory Manager ($02) | Handle allocation |
| GS/OS | File I/O for CLIPBOARD file |
| Window Manager ($0E) | ShowClipboard window |
| QuickDraw ($04) | Picture rendering in clipboard viewer |
| Sound Manager ($08) | Sound playback in clipboard viewer |

### Tools That Use Scrap Manager

- Finder - File/folder clipboard operations
- TextEdit ($22) - Text cut/copy/paste
- All applications with clipboard support
- Desk Accessories with edit capabilities

### Related Features

- SendRequest ($000C) - systemSaysDoClipboard for custom scrap rendering
- rSoundSample ($8024) - Sound scrap format

---
*Documentation Version: 2.0*
