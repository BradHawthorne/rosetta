# Font Manager Documentation (Tool #1B)

| Property | Value |
|----------|-------|
| Component | Font Manager Documentation (Tool #1B) |
| Tool Number | $1B (27) |
| Location | Banks $FD-$FE (Toolbox) |
| ROM Versions | 3.2 |
| Source Files | `GSToolbox/FontMgr/` |


Source: `GSToolbox/FontMgr/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 3.2
Tool Number: $1B (27)

## Overview

The Font Manager handles font loading, scaling, and management for the Apple IIGS. Written by Cheryl Ewy and Bennet Marks (1986-1987) with subsequent updates, it provides proportional font rendering and maintains a cache of loaded fonts for efficient text display.

### Key Features

1. **Font loading** - Load fonts from disk or ROM
2. **Font scaling** - Scale fonts to arbitrary sizes
3. **Font caching** - Keep frequently used fonts in memory
4. **Family/style matching** - Find best matching font
5. **Proportional fonts** - Variable-width character support

## Font Identification

### Font ID Structure

```
Font ID (4 bytes):
  ┌─────────────────────────────────────┐
  │ Family ID (word)    │ Style │ Size │
  │ Bytes 0-1           │ Byte 2│Byte 3│
  └─────────────────────────────────────┘

Example: Shaston 8-point bold
  Family: $FFFE (System)
  Style:  $01 (Bold)
  Size:   $08 (8 point)
  FontID: $FFFE0108
```

### Style Bits

```
Font Style Byte:
  Bit 0 = Bold
  Bit 1 = Italic
  Bit 2 = Underline
  Bit 3 = Outline
  Bit 4 = Shadow

Combinations allowed (e.g., Bold+Italic = $03)
```

## Font Record Structure

### IIGS Font Header

```
IIGS Font Header (Version 1.02, 14 bytes):
  ┌────────────────────────────────────────┐
  │ offsetToMF   (2) - Offset to Mac record│
  │ famNum       (2) - Family number       │
  │ fontStyle    (2) - Style flags         │
  │ fontSize     (2) - Point size          │
  │ fontVersion  (2) - Version ($0105)     │
  │ fbrExtent    (2) - Bounds extent       │
  │ highOwTLoc   (2) - High word of O/W    │
  └────────────────────────────────────────┘
```

### Mac Font Record

```
Mac Font Record (26 bytes header):
  ┌────────────────────────────────────────┐
  │ fFormat      (2) - Font type           │
  │ fMinChar     (2) - First character     │
  │ fMaxChar     (2) - Last character      │
  │ fMaxWd       (2) - Maximum width       │
  │ fBBox        (2) - Left offset (kern)  │
  │ fBBoY        (2) - Negative descent    │
  │ fBBDX        (2) - Maximum rect width  │
  │ fBBDY        (2) - Font height         │
  │ owTLoc       (2) - O/W table offset    │
  │ fAscent      (2) - Ascent              │
  │ fDescent     (2) - Descent             │
  │ fLeading     (2) - Line spacing        │
  │ fRaster      (2) - Row words in strike │
  ├────────────────────────────────────────┤
  │ Font Strike Data (bitmap)              │
  │ Location Table                         │
  │ Offset/Width Table                     │
  └────────────────────────────────────────┘
```

### Font Strike

```
Font Strike:
  - Bitmap containing all character images
  - Characters packed horizontally
  - rowWords = width in 16-bit words
  - Height = fAscent + fDescent

Location Table:
  - One entry per character + 1
  - Gives pixel offset of character in strike
  - Last entry = total strike width

Offset/Width Table:
  - One entry per character + 1
  - High byte = character offset from baseline
  - Low byte = character width
  - $FFFF = missing symbol
```

## Font Matching Algorithm

### InstallFont Matching

```
Match Priority:
  Level 0: Exact match (family, style, size)
  Level 1: Family + style, nearest size
  Level 2: Family + size, apply style synthetically
  Level 3: Family only, apply style + scale
  Level 4: Fallback to system font

Search Process:
  1. Scan all fonts in resource chain
  2. Calculate match level for each
  3. Keep best match found
  4. If perfect match, stop searching
  5. Apply synthetic styles if needed
  6. Scale font if size unavailable
```

### Synthetic Styles

```
Applied by QuickDraw when font unavailable:
  Bold:      Double-strike with 1-pixel offset
  Italic:    Shear transform
  Underline: Line drawn below baseline
  Outline:   XOR with offset copy
  Shadow:    Offset + filled original
```

## Font Scaling

### Scale Algorithm

```
ScaleFont Process:
  1. Calculate scale ratio (wantSize/bestSize)
  2. Allocate new font buffer
  3. Scale font metrics (ascent, descent, etc.)
  4. For each character:
     a. Get source rectangle in strike
     b. Calculate destination size
     c. Scale bitmap using DDA
  5. Build new offset/width table
  6. Build new location table

DDA Scaling:
  - Uses error accumulation
  - Handles stretch and shrink
  - Preserves relative proportions
```

### Scale Buffer Management

```
Scaling Buffers:
  SrcBuf:      One scanline of source
  DstBuf:      One scanline of destination
  ScratchHandle: Combined buffer memory

Scale Variables:
  quotient:    Integer part of scale
  remainder:   Fractional part of scale
  bucket:      Accumulator for rounding
```

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| FMBootInit | $011B | Boot-time initialization |
| FMStartUp | $021B | Application startup |
| FMShutDown | $031B | Application shutdown |
| FMVersion | $041B | Get version number |
| FMReset | $051B | Reset |
| FMStatus | $061B | Check if active |

### Font Loading

| Call | Number | Description |
|------|--------|-------------|
| LoadFont | $091B | Load font into memory |
| InstallFont | $0A1B | Install font for QuickDraw |
| SetPurgeStat | $0B1B | Set font purge status |
| ChooseFont | $0C1B | Display font selection dialog |

### Font Information

| Call | Number | Description |
|------|--------|-------------|
| CountFonts | $0D1B | Count available fonts |
| FindFontInfo | $0E1B | Find font information |
| GetFamInfo | $0F1B | Get family information |
| GetFamNum | $101B | Get family ID by name |

### Font Manipulation

| Call | Number | Description |
|------|--------|-------------|
| FixFontMenu | $111B | Update font menu |
| FMSetSysFont | $121B | Set system font |
| FMGetSysFont | $131B | Get system font |
| LoadSysFont | $141B | Load system font |
| AddFontVar | $151B | Add font variation |
| AddFamily | $161B | Add font family |

## Font Cache

```
Cache Management:
  - Fonts loaded into relocatable handles
  - Marked purgeable when not in use
  - SetPurgeStat controls purge behavior
  - Scaled fonts cached separately

Cache Benefits:
  - Avoid repeated disk access
  - Share fonts between applications
  - Memory reclaimed under pressure
```

## FastFont Optimization

```
FastFont Record:
  ┌────────────────────────────────────────┐
  │ FFAscent       (2) - Font ascent       │
  │ FFDescent      (2) - Font descent      │
  │ FFMaxWidth     (2) - Maximum width     │
  │ FFLeading      (2) - Line spacing      │
  │ FFRowBytes     (2) - Bytes per row     │
  │ oldFontHandle  (4) - Original font     │
  │ StrikeSize     (4) - Strike size       │
  │ FFWidthTable   (256) - Character widths│
  │ FFOffsetTable  (512) - Char offsets    │
  └────────────────────────────────────────┘

FastFont is an optimized format for
frequently used fonts, with pre-computed
lookup tables for character metrics.
```

## ChooseFont Dialog

```
ChooseFont Dialog:
  - Modal window for font selection
  - Lists available font families
  - Shows available sizes
  - Style checkboxes (bold, italic, etc.)
  - Sample text preview
  - Returns selected FontID

Uses Window Manager 2 (NewWindow2)
for extended window features.
```

## Source Files

| File | Description |
|------|-------------|
| fm.asm | Main Font Manager source |
| common.asm | Common strip routines |
| scale.asm | Font scaling code |
| SOMEFMEQUS | Zero page equates |
| special.macros | FM-specific macros |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| QuickDraw | Text rendering engine |
| Resource Manager | Font resources (type $8001) |
| Memory Manager | Font memory allocation |
| TextEdit | Styled text display |
| Menu Manager | Font menu population |
| Window Manager | ChooseFont dialog |

## References

- GSToolbox/FontMgr/fm.asm
- GSToolbox/FontMgr/scale.asm
- Apple IIGS Toolbox Reference Volume 2