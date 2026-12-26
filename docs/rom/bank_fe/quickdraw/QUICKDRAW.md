# QuickDraw II Documentation (Tool #04)

| Property | Value |
|----------|-------|
| Component | QuickDraw II Documentation (Tool #04) |
| Location | Bank $FE |
| Address Range | $FE1200 - $FE91FF |
| Size | 32,768 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/QD/` |


> **Note:** This file contains ROM-level details. For the complete unified documentation, see [docs/api/toolbox/QUICKDRAW.md](../../../api/toolbox/QUICKDRAW.md).

Source: `GSToolbox/QD/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 3.0

## Overview

QuickDraw II is the graphics engine for the Apple IIGS, providing 2D vector and raster drawing, text rendering, color management, and cursor handling. It supports both 320-mode (16 colors) and 640-mode (4 colors with dithering) super hi-res graphics.

### Key Features

1. **GrafPort model** - Drawing context encapsulation
2. **Region-based clipping** - Arbitrary shape clipping
3. **Pattern and color fills** - Solid and pattern drawing
4. **Text rendering** - Proportional font support
5. **Cursor management** - Hardware and software cursors
6. **Picture recording** - Vector graphics capture and playback

## Screen Architecture

### Super Hi-Res Display

```
Screen Memory Layout:
  Base Address: $E12000 (Bank $E1)
  Screen Size: 32KB ($8000 bytes)

  320 Mode (16 colors):
    Resolution: 320 x 200 pixels
    Bits per pixel: 4
    Bytes per line: 160
    Color palettes: 16 palettes of 16 colors each

  640 Mode (4 colors):
    Resolution: 640 x 200 pixels
    Bits per pixel: 2
    Bytes per line: 160 (same as 320)
    Color palettes: 16 palettes of 4 colors each

Shadow Screen:
  Bank $01 can shadow Bank $E1 for speed
  Enabled via MasterSCB bit 15 ($8000)
  Writes to $012000 automatically mirror to $E12000
```

### Scanline Control Bytes (SCB)

Each of the 200 scan lines has an SCB at $E19D00-$E19DC7:

```
SCB Bit Layout:
  Bit 7 ($80) = 640 mode (1) vs 320 mode (0)
  Bit 6 ($40) = Interrupt on this scanline
  Bit 5 ($20) = Fill mode (horizontal fill)
  Bit 4 ($10) = Reserved
  Bits 3-0    = Color palette (0-15)
```

This allows per-scanline mode and palette switching.

### Color Tables

```
Color Table Location: $E19E00
  16 palettes x 16 entries x 2 bytes = 512 bytes

Color Entry Format (word):
  Bits 15-12: Reserved (0)
  Bits 11-8:  Red (0-15)
  Bits 7-4:   Green (0-15)
  Bits 3-0:   Blue (0-15)
```

## GrafPort Architecture

### GrafPort Concept

```
Application                  GrafPort                    Screen/Image
┌─────────┐                 ┌───────────────┐           ┌─────────┐
│ Drawing │────────────────►│ PortSCB       │──────────►│ Pixels  │
│ Calls   │                 │ ImageRef ─────┼──────────►│         │
└─────────┘                 │ Width         │           └─────────┘
                            │ BoundsRect    │
   All drawing              │ ClipRgn ──────┼──► Clipping region
   through port             │ VisRgn ───────┼──► Visible region
                            │ PnLoc, PnSize │
                            │ Patterns      │
                            │ Font, Colors  │
                            └───────────────┘
```

### Key GrafPort Fields

| Field | Purpose |
|-------|---------|
| ImageRef | Pointer to pixel data (screen or offscreen) |
| Width | Bytes per row (160 for screen) |
| ClipRgn | Application clipping region |
| VisRgn | System visibility region (Window Manager) |
| PnLoc | Current pen position |
| PnPat | Pen pattern (32 bytes) |
| BkPat | Background pattern (32 bytes) |
| Font | Current font handle |
| FGColor/BGColor | Drawing colors |

## Startup Sequence

### QDStartUp Flow

```
QDStartUp(ZPToUse, MasterSCB, MaxWidth, ApID):
  1. Verify not already initialized
  2. Register in Work Area Pointer table (tool #4)
  3. Zero all three direct pages ($300 bytes)
  4. Reserve Super Hi-Res screen ($E12000, 32KB)
  5. Optionally allocate shadow screen ($012000)
  6. Enable screen linearization via $C029
  7. Allocate text rendering buffer
  8. Initialize SCBs and default color table
  9. Initialize cursor system
  10. Allocate region/clip cache (10280 bytes)
  11. Optionally load fast font cache
  12. Create and open initial GrafPort
  13. Call GrafOn to enable display
```

### MasterSCB Parameter

```
High byte (flags):
  Bit 15 = UseShadow - use shadow RAM at $012000
  Bit 14 = HiddenSpeed - performance optimization

Low byte:
  Default SCB value for all 200 scan lines
```

## Drawing Operations

### Transfer Modes

| Mode | Operation | Use Case |
|------|-----------|----------|
| ModeCopy | dest = src | Normal drawing |
| ModeOR | dest OR src | Overlay graphics |
| ModeXOR | dest XOR src | Rubberbanding, cursors |
| ModeBIC | dest AND NOT src | Masking, cutouts |

### Shape Operations

Each shape supports five drawing verbs:

```
Frame  - Draw outline with pen
Paint  - Fill with pen pattern
Erase  - Fill with background pattern
Invert - XOR all pixels
Fill   - Fill with specified pattern
```

Available shapes:
- **Rectangles** - Fast axis-aligned boxes
- **Ovals** - Ellipses bounded by rectangle
- **Rounded Rectangles** - Rects with curved corners
- **Arcs** - Partial ovals (pie slices)
- **Polygons** - Arbitrary closed paths
- **Regions** - Complex arbitrary shapes

### Line Drawing

```
MoveTo(h, v)    - Set pen position absolutely
Move(dh, dv)    - Move pen relatively
LineTo(h, v)    - Draw line to position
Line(dh, dv)    - Draw line relatively

Clipping uses Sutherland-Cohen algorithm
Lines clipped to port's clip region
```

## Region System

### Region Format

```
Simple Region (rectangle):
  Word: rgnSize (10)
  Rect: rgnBBox (8 bytes)

Complex Region:
  Word: rgnSize
  Rect: rgnBBox
  For each scan line with edges:
    Word: Y coordinate
    Word pairs: X start, X end
    Word: $7FFF (end of line)
  Word: $7FFF (end of region)
```

### Region Operations

| Operation | Description |
|-----------|-------------|
| NewRgn | Allocate empty region |
| DisposeRgn | Free region handle |
| OpenRgn/CloseRgn | Record drawing as region |
| SectRgn | Intersection of two regions |
| UnionRgn | Union of two regions |
| DiffRgn | Difference A - B |
| XorRgn | Exclusive OR |
| OffsetRgn | Move region |
| InsetRgn | Shrink/expand region |

## Text Rendering

### Font System

```
Font Selection:
  SetFont(fontHandle) - Set by handle
  Set FontID field    - Set by ID (family, style, size)

Text Drawing:
  DrawChar(char)       - Draw single character
  DrawString(pStr)     - Draw Pascal string
  DrawCString(cStr)    - Draw C string
  DrawText(ptr, len)   - Draw text buffer

Text Measurement:
  CharWidth(char)      - Width of character
  StringWidth(pStr)    - Width of string
  GetFontInfo(ptr)     - Get font metrics
```

### Text Face Styles

Styles can be combined by ORing bits:

| Style | Effect |
|-------|--------|
| Bold | Increased weight |
| Italic | Slanted text |
| Underline | Line under text |
| Outline | Hollow characters |
| Shadow | Drop shadow effect |
| Condensed | Narrower characters |
| Extended | Wider characters |

## Cursor Management

### Cursor Architecture

```
Cursor Rendering (XOR method):
  result = (screen OR mask) XOR image

  - Mask defines which pixels are affected
  - Image defines the cursor appearance
  - XOR makes cursor visible over any background
```

### Cursor Operations

| Call | Description |
|------|-------------|
| SetCursor | Set cursor image |
| InitCursor | Reset to arrow cursor |
| HideCursor | Decrement visibility level |
| ShowCursor | Increment visibility level |
| ObscureCursor | Hide until mouse moves |

### Cursor Shielding

Before drawing to screen areas that may overlap cursor:
1. QuickDraw calls iShieldCursor internally
2. If cursor overlaps drawing area, it's undrawn
3. After drawing, iUnShieldCursor redraws cursor

### Interrupt-Driven Updates

```
When UseInterrupts enabled:
  1. UpdateCursor receives mouse position
  2. Sets interrupt bit in target scanline's SCB
  3. VGC triggers interrupt at that scanline
  4. RefreshCursor handler updates cursor position
```

## Picture Recording

### Picture Operations

```
OpenPicture(rect)  - Start recording
  ... drawing calls recorded as opcodes ...
ClosePicture()     - End recording, return handle

DrawPicture(pic, rect)  - Replay picture
KillPicture(pic)        - Dispose picture
```

Pictures capture drawing operations as opcodes, allowing vector graphics to be scaled and replayed.

## Memory Architecture

### Direct Page Usage

QuickDraw requires 3 pages ($300 bytes) of direct page:

| Page | Contents |
|------|----------|
| 0 | Core state, port references, temporaries |
| 1 | Font info, system handles, patterns |
| 2 | Flags, cache pointers, dirty flags |

### Memory Allocations

| Item | Size | Purpose |
|------|------|---------|
| Screen | 32KB | Super Hi-Res display |
| Shadow | 32KB | Optional speed buffer |
| Text buffer | variable | Text rendering workspace |
| Clip cache | 10KB | Region operations |
| Cursor buffer | $400 | Cursor save/shift data |

## Default Color Tables

### Table320 (16-color mode)

| Index | Color | RGB |
|-------|-------|-----|
| 0 | Black | $0000 |
| 1 | Dark Gray | $0777 |
| 2 | Brown | $0841 |
| 3 | Purple | $072C |
| 4 | Blue | $000F |
| 5 | Dark Green | $0080 |
| 6 | Orange | $0F70 |
| 7 | Red | $0D00 |
| 8 | Flesh | $0FA9 |
| 9 | Yellow | $0FF0 |
| 10 | Green | $00E0 |
| 11 | Light Blue | $04DF |
| 12 | Lilac | $0DAF |
| 13 | Periwinkle | $078F |
| 14 | Light Gray | $0CCC |
| 15 | White | $0FFF |

### Table640 (4-color dithered)

Two alternating palettes create dithered colors:
- Palette A: Black, Red, Green, White
- Palette B: Black, Blue, Yellow, White

## Tool Calls

### Initialization ($01-$06)

| Call | Number | Description |
|------|--------|-------------|
| QDBootInit | $0104 | Boot-time initialization |
| QDStartUp | $0204 | Application startup |
| QDShutDown | $0304 | Application shutdown |
| QDVersion | $0404 | Get version ($0300) |
| QDReset | $0504 | Reset handler |
| QDStatus | $0604 | Check if active |

### Screen Management ($09-$17)

| Call | Number | Description |
|------|--------|-------------|
| GetAddress | $0904 | Get internal table address |
| GrafOn | $0A04 | Enable Super Hi-Res |
| GrafOff | $0B04 | Disable Super Hi-Res |
| SetColorTable | $0E04 | Set palette colors |
| GetColorTable | $0F04 | Get palette colors |
| SetSCB | $1204 | Set scanline SCB |
| ClearScreen | $1504 | Clear to solid color |

### Port Management ($18-$26)

| Call | Number | Description |
|------|--------|-------------|
| OpenPort | $1804 | Initialize port |
| ClosePort | $1A04 | Dispose port regions |
| SetPort | $1B04 | Make port current |
| GetPort | $1C04 | Get current port |
| SetClip | $2404 | Set clip region |
| ClipRect | $2604 | Set clip to rectangle |

### Pen Operations ($27-$36)

| Call | Number | Description |
|------|--------|-------------|
| HidePen | $2704 | Hide pen |
| ShowPen | $2804 | Show pen |
| PenSize | $2C04 | Set pen dimensions |
| PenMode | $2E04 | Set transfer mode |
| PenPat | $3004 | Set pen pattern |
| PenNormal | $3604 | Reset pen defaults |

### Line Drawing ($3A-$3D)

| Call | Number | Description |
|------|--------|-------------|
| MoveTo | $3A04 | Move pen to position |
| Move | $3B04 | Move pen relatively |
| LineTo | $3C04 | Draw line to position |
| Line | $3D04 | Draw line relatively |

### Shape Drawing ($4A-$7D)

| Call | Number | Description |
|------|--------|-------------|
| SetRect | $4A04 | Set rectangle |
| FrameRect | $5304 | Draw rectangle outline |
| PaintRect | $5404 | Fill rectangle |
| FrameOval | $5804 | Draw oval outline |
| NewRgn | $6704 | Allocate region |
| SectRgn | $7104 | Intersect regions |
| UnionRgn | $7204 | Union regions |

### Text ($94-$AF)

| Call | Number | Description |
|------|--------|-------------|
| SetFont | $9404 | Set current font |
| TextFace | $9A04 | Set text style |
| DrawChar | $A404 | Draw character |
| DrawString | $A504 | Draw Pascal string |
| CharWidth | $A804 | Get character width |
| StringWidth | $A904 | Get string width |

### Cursor ($8E-$93, $CA)

| Call | Number | Description |
|------|--------|-------------|
| SetCursor | $8E04 | Set cursor image |
| HideCursor | $9004 | Hide cursor |
| ShowCursor | $9104 | Show cursor |
| ObscureCursor | $9204 | Hide until mouse moves |
| InitCursor | $CA04 | Reset to arrow |

## Version History

| Version | Date | Changes |
|---------|------|---------|
| 1.0 | 1986 | Original implementation |
| 2.0 | 1987 | Enhanced features |
| 3.0 | 1988 | System 6.0, optimizations |

## Source Files

| File | Description |
|------|-------------|
| init.asm | Startup, shutdown, version |
| CallTable.asm | Function dispatch table |
| cursor.asm | Cursor management |
| env.asm | GrafPort environment |
| lines.asm | Line drawing |
| rects.asm | Rectangle operations |
| regions.asm | Region drawing |
| rgndefs.asm | Region boolean operations |
| text.asm | Text rendering |
| font.asm | System font data |
| polys.asm | Polygon operations |
| conics.asm | Ovals, arcs, round rects |
| clipping.asm | Clipping algorithms |
| pixelmaps.asm | Pixel transfer |
| slabs.asm | Horizontal span drawing |
| shifts.asm | Bit rotation |
| slices.asm | Pixel transfer with shifting |
| utils.asm | Utility routines |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| QuickDraw Aux (#16) | Extended drawing functions |
| Font Manager (#1B) | Font loading and caching |
| Window Manager (#0E) | Window drawing, VisRgn |
| Control Manager (#10) | Control drawing |
| Menu Manager (#0F) | Menu drawing |
| Print Manager (#13) | Printing via GrafPorts |
| Memory Manager (#02) | Handle allocation |
| Tool Locator (#01) | Tool dispatch |

## References

- GSToolbox/QD/*.asm
- Apple IIGS Toolbox Reference Volume 2
- Apple IIGS Hardware Reference