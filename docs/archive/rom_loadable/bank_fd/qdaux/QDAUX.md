# QuickDraw Auxiliary Documentation (Tool #18/$12)

| Property | Value |
|----------|-------|
| Component | QuickDraw Auxiliary Documentation (Tool #18/$12) |
| Tool Number | $12 (18) |
| Location | Banks $FD-$FE (Toolbox) |
| ROM Versions | 3.2 |
| Source Files | `GSToolbox/QDAux/` |


Source: `GSToolbox/QDAux/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 3.2
Tool Number: $12 (18)

## Overview

QuickDraw Auxiliary provides extended graphics capabilities beyond the core QuickDraw II tool set. It handles picture recording/playback, advanced pixel operations, icon drawing, text measurement, and seed fills.

### Key Features

1. **Picture support** - Record and playback QuickDraw pictures
2. **CopyPixels** - Advanced pixel block transfer with scaling
3. **Icon drawing** - System icon rendering
4. **Seed fill** - Flood fill operations
5. **Text width** - String width calculation

## Picture Recording

### Opening a Picture

```
OpenPicture creates a new picture:
  1. Allocates picture handle
  2. Stores initial port state
  3. Redirects drawing to picture
  4. All QD calls are recorded

ClosePicture finalizes:
  1. Flushes pending operations
  2. Stores final size
  3. Returns to normal drawing
```

### Picture Structure

```
Picture Header:
  PicSize  (2) - Total size of picture data
  PicFrame (8) - Bounding rectangle
  PicData  (var) - Opcode stream

Picture Opcodes:
  Single-byte codes for common operations
  Variable data follows each opcode
  Compact encoding for efficiency
```

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| QDAuxBootInit | $0112 | Boot initialization |
| QDAuxStartUp | $0212 | Initialize QDAux |
| QDAuxShutDown | $0312 | Release QDAux |
| QDAuxVersion | $0412 | Returns version |
| QDAuxStatus | $0512 | Returns active status |

### Picture Operations

| Call | Number | Description |
|------|--------|-------------|
| OpenPicture | $0912 | Begin recording |
| ClosePicture | $0A12 | Stop recording |
| DrawPicture | $0B12 | Playback picture |
| KillPicture | $0C12 | Dispose picture |
| PicComment | $0D12 | Insert comment |

### Pixel Operations

| Call | Number | Description |
|------|--------|-------------|
| CopyPixels | $0912 | Copy pixel block |
| ScalePt | $0A12 | Scale point |
| MapPt | $0B12 | Map point between rects |
| MapRect | $0C12 | Map rectangle |
| MapRgn | $0D12 | Map region |

### Icon Operations

| Call | Number | Description |
|------|--------|-------------|
| DrawIcon | $0E12 | Draw icon at position |
| GetSysIcon | $0F12 | Get system icon |
| PlotIcon | $1012 | Plot icon in rect |

### Text Operations

| Call | Number | Description |
|------|--------|-------------|
| StringWidth | $1112 | Calculate string width |
| DrawStringWidth | $1212 | Draw string to fit width |
| TextWidth | $1312 | Calculate text range width |
| CharWidth | $1412 | Get character width |

### Fill Operations

| Call | Number | Description |
|------|--------|-------------|
| SeedFill | $1512 | Flood fill from point |

### Utility Operations

| Call | Number | Description |
|------|--------|-------------|
| SpecialRect | $1612 | Frame and fill rectangle |
| PixelMap2Rgn | $1712 | Convert pixmap to region |

## CopyPixels

CopyPixels is a powerful block transfer routine:

```
CopyPixels (srcLocPtr, destLocPtr, srcRect,
            destRect, xferMode, maskRgn)

Features:
  - Transfers between any two LocInfos
  - Automatic scaling if rects differ
  - Mode conversion (320/640)
  - Clipping to mask region
  - Multiple transfer modes
```

## Seed Fill Algorithm

```
SeedFill:
  1. Start at seed point
  2. Examine color at seed
  3. Expand in all directions
  4. Fill matching pixels with pattern
  5. Stop at different colors or bounds
```

## Picture Playback

```
DrawPicture:
  1. Parse picture opcodes
  2. Map operations to destination rect
  3. Execute each drawing command
  4. Scale text and graphics
  5. Maintain state through playback
```

## Source Files

| File | Description |
|------|-------------|
| qdaux.asm | Main QDAux implementation |
| pics.asm | Picture recording/playback |
| copybits.asm | Pixel copy operations |
| icon.asm | Icon drawing |
| seedfill.asm | Seed fill algorithm |
| text.asm | Text width calculations |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| QuickDraw | Core graphics (extends) |
| Font Manager | Text measurement |
| Window Manager | Window pictures |
| Resource Manager | Icon resources |
| Print Manager | Picture printing |

## References

- GSToolbox/QDAux/
- Apple IIGS Toolbox Reference Volume 2