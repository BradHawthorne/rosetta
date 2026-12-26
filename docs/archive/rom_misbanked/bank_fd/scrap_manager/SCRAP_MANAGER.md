# Scrap Manager Documentation (Tool #16)

| Property | Value |
|----------|-------|
| Component | Scrap Manager Documentation (Tool #16) |
| Tool Number | $16 (22) |
| Location | Banks $FD-$FE (Toolbox) |
| ROM Versions | 3.02 |
| Source Files | `GSToolbox/Scrap/` |


Source: `GSToolbox/Scrap/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 3.02
Tool Number: $16 (22)

## Overview

The Scrap Manager provides clipboard functionality for Apple IIGS applications, enabling cut, copy, and paste operations between applications. It manages both in-memory and on-disk scrap storage, supporting multiple data types for cross-application data exchange.

### Key Features

1. **Clipboard operations** - Get, put, and clear scrap data
2. **Multiple types** - Text, pictures, sound, styled text
3. **Disk persistence** - Scrap saved to */System/Clipboard
4. **ShowClipboard** - Display clipboard contents window
5. **Type conversion** - Multiple types can coexist

## Scrap Architecture

### Memory Storage

```
Scrap Handle Structure:
  ┌────────────────────────────────────────┐
  │ Entry 1                                │
  │   Type (2) | Length (4) | Data (n)     │
  ├────────────────────────────────────────┤
  │ Entry 2                                │
  │   Type (2) | Length (4) | Data (n)     │
  ├────────────────────────────────────────┤
  │ ...                                    │
  └────────────────────────────────────────┘
```

### File Storage

```
Clipboard File: */System/Clipboard

Written when:
  - Application calls UnloadScrap
  - Application quits with keepScrap

Read when:
  - Application calls LoadScrap
  - New application starts
```

## Scrap Types

### Text Scrap ($0000)

```
Text Format:
  - Null-terminated string
  - CR ($0D) for line endings
  - No length prefix

Example:
  "Hello, World!\r\0"
```

### Picture Scrap ($0001)

```
Picture Format:
  - Complete QuickDraw picture
  - Includes all drawing opcodes
  - Self-contained

Copy: Draw selection to picture, put to scrap
Paste: Get from scrap, draw picture
```

### Sound Scrap ($0002)

```
Sound Format:
  - Waveform data
  - Compatible with Sound Manager
```

### Styled Text ($0064)

```
TextEdit Style (type 100):
  - Paired with text scrap
  - Contains style runs
  - Preserves formatting

Style Run:
  offset    - Character position
  fontID    - Font identification
  textStyle - Bold, italic, etc.
  textSize  - Point size
  colors    - Fore/background
```

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| ScrapBootInit | $0116 | Boot initialization |
| ScrapStartUp | $0216 | Application startup |
| ScrapShutDown | $0316 | Application shutdown |
| ScrapVersion | $0416 | Get version number |
| ScrapReset | $0516 | Reset |
| ScrapStatus | $0616 | Check if active |

### Scrap Operations

| Call | Number | Description |
|------|--------|-------------|
| ZeroScrap | $0A16 | Clear all scrap data |
| GetScrap | $0916 | Get scrap data |
| PutScrap | $0816 | Put data into scrap |
| GetScrapSize | $0B16 | Get size without copying |
| GetScrapCount | $0C16 | Get number of types |
| GetIndScrap | $0D16 | Get type by index |

### Disk Operations

| Call | Number | Description |
|------|--------|-------------|
| LoadScrap | $0E16 | Load from disk |
| UnloadScrap | $0F16 | Write to disk |
| GetScrapPath | $1116 | Get clipboard path |
| SetScrapPath | $1016 | Set clipboard path |

### Display

| Call | Number | Description |
|------|--------|-------------|
| ShowClipboard | $1216 | Display clipboard window |
| GetScrapInfo | $1316 | Get scrap information |

## Application Switching

### Scrap Exchange Protocol

```
Application Quit:
  1. Call UnloadScrap
  2. Scrap written to clipboard file
  3. Memory freed

New Application:
  1. Call LoadScrap
  2. Scrap read from file
  3. Available for paste
```

## ShowClipboard

```
Clipboard Window:
  - Modal window
  - Shows current scrap contents
  - Handles standard types
  - Displays type and size info
```

## Source Files

| File | Description |
|------|-------------|
| scrap.asm | Complete Scrap Manager source |
| ScrapEquates | Scrap constants |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| TextEdit | Styled text scrap |
| QuickDraw | Picture scrap |
| Sound Manager | Sound scrap |
| Finder | Clipboard file |
| Desk Manager | ShowClipboard NDA |

## References

- GSToolbox/Scrap/scrap.asm
- Apple IIGS Toolbox Reference Volume 2