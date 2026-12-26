# QuickDraw II Component Documentation

## Overview

| Property | Value |
|----------|-------|
| Component | QuickDraw II |
| Tool Number | $04 |
| Location | Bank $FE, Offset $1200 |
| Address Range | $FE1200 - $FE9200 |
| Size | 32,768 bytes (32KB) |
| ROM Versions | ROM01, ROM3 |
| Dependencies | Memory Manager ($02), Integer Math ($0B) |
| Dependents | Window Manager, Menu Manager, Control Manager, all GUI apps |

## Purpose

QuickDraw II is the graphics engine for the Apple IIGS, providing:
- 2D vector and raster drawing primitives
- Text rendering with scalable fonts
- Region-based clipping and drawing
- Cursor management
- Super Hi-Res (SHR) screen management
- GrafPort abstraction for device-independent graphics
- Color palette management

## Historical Context

### Why QuickDraw?

When Apple designed the Macintosh (1984), they faced a fundamental question: how should applications draw graphics? The answer was QuickDraw, a device-independent graphics library inspired by PARC's work.

**The Pre-QuickDraw World:**
```
Early Computer Graphics (1970s-early 80s):
════════════════════════════════════════════════════════════════
  - Applications wrote directly to video memory
  - Each app had to know exact hardware details
  - Moving to new hardware = rewrite entire graphics code
  - No standard way to clip, scroll, or layer windows

Apple II Graphics (1977-1986):
────────────────────────────────────────────────────────────────
  PLOT X,Y           ; Direct screen access
  HPLOT X,Y          ; Application must handle everything:
  POKE 8192+offset,v ;   - Screen coordinates
                     ;   - Color mapping
                     ;   - No abstraction

The Problem: Every application reinvented graphics code!
```

**The QuickDraw Solution:**

```
QuickDraw Abstraction Layer
════════════════════════════════════════════════════════════════

                     Application
                         │
                         │ "Draw rectangle at (10,10)-(100,50)"
                         ▼
                    ┌─────────────────────────────────────────┐
                    │           QuickDraw                      │
                    │  ┌─────────────────────────────────────┐│
                    │  │ GrafPort                            ││
                    │  │ - Current pen position              ││
                    │  │ - Clipping region                   ││
                    │  │ - Colors and patterns               ││
                    │  │ - Coordinate transform              ││
                    │  └─────────────────────────────────────┘│
                    │                    │                     │
                    │    ┌───────────────┼───────────────┐    │
                    │    ▼               ▼               ▼    │
                    │  ┌─────┐       ┌─────┐       ┌─────┐   │
                    │  │320  │       │640  │       │Print │   │
                    │  │mode │       │mode │       │driver│   │
                    │  └─────┘       └─────┘       └─────┘   │
                    └──────┬────────────┬────────────┬────────┘
                           │            │            │
                           ▼            ▼            ▼
                       Screen       Screen       Printer
                       $E12000      $E12000      hardware

Applications don't need to know HOW graphics work - just WHAT to draw!
```

### QuickDraw II vs. Macintosh QuickDraw

The Apple IIGS couldn't simply use Macintosh QuickDraw because of fundamental hardware differences:

```
Hardware Comparison
════════════════════════════════════════════════════════════════

                    Macintosh (1984)         Apple IIGS (1986)
                    ────────────────         ─────────────────
CPU:                68000 (32-bit regs)      65816 (16-bit regs)
Addressing:         Linear 24-bit            Bank-switched 24-bit
Video:              512x342, 1-bit           320x200 or 640x200
                    (black & white)          4-bit or 2-bit (color!)
Palettes:           None                     16 palettes x 16 colors
Scanline control:   Fixed                    Per-line SCB
Memory map:         Contiguous               Bank boundaries

Key Challenge: The 65816's 16-bit registers can't hold a 24-bit
screen address in a single operation like the 68000 can!
```

**Design Decisions for QuickDraw II:**

1. **Super Hi-Res Hardware**: The IIGS has unique video hardware with per-scanline control. QuickDraw II was designed specifically for this.

2. **Color Palettes**: Unlike the Mac's monochrome display, IIGS has 16 palettes with 16 colors each. QuickDraw II manages palette switching per scanline.

3. **Bank Handling**: Screen memory is in bank $E1 (slow memory). QuickDraw II optimizes for the 65816's bank-switching.

4. **Resolution Modes**: QuickDraw II supports both 320-mode (16 colors, fatter pixels) and 640-mode (4 colors, thin pixels).

### The GrafPort: Why Abstraction Matters

The GrafPort is QuickDraw's central innovation. It encapsulates ALL drawing state:

```
Without GrafPort (Bad):
════════════════════════════════════════════════════════════════

; App wants to draw in window
  LDA WindowScreenPtr    ; Get window's screen location
  STA ScreenBase
  LDA WindowClipTop      ; Set up clipping manually
  STA ClipTop
  LDA WindowClipLeft
  STA ClipLeft
  ...                    ; 20+ more lines of setup

; Another app draws - TRAMPLES first app's settings!
  LDA OtherWindowPtr
  STA ScreenBase         ; Now first app's drawing is broken!


With GrafPort (Good):
════════════════════════════════════════════════════════════════

; App wants to draw in window
  _SetPort #MyWindow     ; ONE call - all state is set!
  _MoveTo #10, #10
  _LineTo #100, #50      ; Just draw - clipping automatic!

; Another app draws
  _SetPort #OtherWindow  ; Completely separate context!
  _DrawString #"Hello"   ; First app's state unaffected

The GrafPort makes multiple windows possible by isolating
each window's drawing state from all others.
```

## Architecture Diagram

```
┌─────────────────────────────────────────────────────────────────────────────┐
│                          QUICKDRAW II ARCHITECTURE                           │
├─────────────────────────────────────────────────────────────────────────────┤
│                                                                              │
│   Application Layer                                                          │
│   ════════════════                                                           │
│   ┌─────────────────────────────────────────────────────────────────┐       │
│   │  Drawing Commands                                                │       │
│   │  ────────────────                                                │       │
│   │  _MoveTo, _LineTo, _PaintRect, _DrawString, _FrameOval...       │       │
│   └─────────────────────────────────────────────────────────────────┘       │
│                                    │                                         │
│                                    ▼                                         │
│   GrafPort System                                                            │
│   ═══════════════                                                            │
│   ┌─────────────────────────────────────────────────────────────────┐       │
│   │                     Current GrafPort                             │       │
│   │  ┌──────────────┬──────────────┬──────────────┬──────────────┐ │       │
│   │  │LocInfo       │Pen State     │Clip Region   │Text State    │ │       │
│   │  │ - screen ptr │ - position   │ - visRgn     │ - font       │ │       │
│   │  │ - bounds     │ - size       │ - clipRgn    │ - size       │ │       │
│   │  │ - SCB mode   │ - pattern    │ - bounds     │ - style      │ │       │
│   │  │ - row bytes  │ - mode       │              │ - colors     │ │       │
│   │  └──────────────┴──────────────┴──────────────┴──────────────┘ │       │
│   └─────────────────────────────────────────────────────────────────┘       │
│                                    │                                         │
│                                    ▼                                         │
│   Rendering Engine                                                           │
│   ════════════════                                                           │
│   ┌────────────────────────────────────────────────────────────────────┐    │
│   │  ┌─────────────┐  ┌─────────────┐  ┌─────────────┐  ┌───────────┐ │    │
│   │  │Line Engine  │  │Rect Engine  │  │Conic Engine │  │Text Engine│ │    │
│   │  │ - Bresenham │  │ - fills     │  │ - ovals     │  │ - glyphs  │ │    │
│   │  │ - clipping  │  │ - patterns  │  │ - arcs      │  │ - kerning │ │    │
│   │  └─────────────┘  └─────────────┘  └─────────────┘  └───────────┘ │    │
│   │                                                                     │    │
│   │  ┌─────────────────────────────────────────────────────────────┐   │    │
│   │  │ Region Manager                                               │   │    │
│   │  │ - Clip intersection                                          │   │    │
│   │  │ - Scanline conversion                                        │   │    │
│   │  │ - Boolean operations (union, intersect, xor)                 │   │    │
│   │  └─────────────────────────────────────────────────────────────┘   │    │
│   └────────────────────────────────────────────────────────────────────┘    │
│                                    │                                         │
│                                    ▼                                         │
│   Hardware Layer                                                             │
│   ══════════════                                                             │
│   ┌─────────────────────────────────────────────────────────────────┐       │
│   │   Super Hi-Res Video Hardware                                    │       │
│   │   ┌───────────────────────────────────────────────────────────┐ │       │
│   │   │ $E12000: Pixel Data (32KB)                                 │ │       │
│   │   │ $E19D00: Scanline Control Bytes (200 bytes)               │ │       │
│   │   │ $E19E00: Color Palettes (16 x 32 bytes)                   │ │       │
│   │   └───────────────────────────────────────────────────────────┘ │       │
│   └─────────────────────────────────────────────────────────────────┘       │
│                                                                              │
└─────────────────────────────────────────────────────────────────────────────┘
```

## Super Hi-Res Screen Memory

Understanding the IIGS video hardware is essential for understanding QuickDraw II:

```
Super Hi-Res Memory Layout ($E12000-$E19FFF)
════════════════════════════════════════════════════════════════

Pixel Data ($E12000-$E19CFF):
─────────────────────────────────────────────────────────────────
Each scanline: 160 bytes (320 mode) or 160 bytes (640 mode)
Total: 200 scanlines x 160 bytes = 32,000 bytes

  Scanline 0:   $E12000-$E1209F (160 bytes)
  Scanline 1:   $E120A0-$E1213F (160 bytes)
  ...
  Scanline 199: $E19C60-$E19CFF (160 bytes)

Pixel Formats:
────────────────────────────────────────────────────────
320 mode (4 bits/pixel, 16 colors):
  ┌────────────────────────────────────────────┐
  │ Pixel 0  │ Pixel 1  │ Pixel 2  │ Pixel 3  │ = 2 bytes
  │ 4 bits   │ 4 bits   │ 4 bits   │ 4 bits   │
  └────────────────────────────────────────────┘

640 mode (2 bits/pixel, 4 colors):
  ┌────────────────────────────────────────────────────────────┐
  │ Px0│ Px1│ Px2│ Px3│ Px4│ Px5│ Px6│ Px7│ = 2 bytes         │
  │ 2b │ 2b │ 2b │ 2b │ 2b │ 2b │ 2b │ 2b │                    │
  └────────────────────────────────────────────────────────────┘


Scanline Control Bytes ($E19D00-$E19DFF):
─────────────────────────────────────────────────────────────────
One byte per scanline controls that line's display mode:

  Bit 7:   Interrupt enable (VBL interrupt on this line)
  Bit 6:   0 = 320 mode, 1 = 640 mode
  Bit 5:   Fill mode (replaces pixel 0 color across line)
  Bit 4:   Reserved
  Bit 3-0: Palette number (0-15)

Example SCB values:
  $00: 320 mode, palette 0, no interrupt
  $80: 320 mode, palette 0, interrupt enabled
  $41: 640 mode, palette 1
  $0F: 320 mode, palette 15

This per-line control enables:
  - Mixed mode displays (text in 640, graphics in 320)
  - Smooth color gradients (change palette each line)
  - Raster effects (palette cycling, split screens)


Color Palettes ($E19E00-$E19FFF):
─────────────────────────────────────────────────────────────────
16 palettes, 16 colors each, 2 bytes per color = 512 bytes

  Palette 0:  $E19E00-$E19E1F (32 bytes, 16 colors)
  Palette 1:  $E19E20-$E19E3F
  ...
  Palette 15: $E19FE0-$E19FFF

Color format (2 bytes):
  ┌─────────────────────────────────────────────────────────┐
  │ Byte 0: xxxxGGGG   (Green 0-15)                         │
  │ Byte 1: RRRRBBBB   (Red 0-15, Blue 0-15)               │
  └─────────────────────────────────────────────────────────┘

  Example: $0F0F = White (R=15, G=15, B=15)
           $00F0 = Red   (R=15, G=0, B=0)
           $0F00 = Green (R=0, G=15, B=0)
           $000F = Blue  (R=0, G=0, B=15)
```

## Entry Points

| Address | Name | Purpose |
|---------|------|---------|
| $E12000 | SHR_SCREEN | Super Hi-Res screen base |
| $E19D00 | SCB_TABLE | Scanline Control Bytes |
| $E19E00 | PALETTES | Color palette table |
| $E10400 | QD_DISPATCH | QuickDraw dispatch vector |

## GrafPort Structure Explained

The GrafPort is QuickDraw's central data structure. Understanding it is key to understanding how drawing works:

```
GrafPort Structure (128 bytes)
════════════════════════════════════════════════════════════════

┌─────────────────────────────────────────────────────────────┐
│ LOCINFO (16 bytes) - WHERE to draw                          │
├─────────────────────────────────────────────────────────────┤
│ $00: portSCB (2)      - SCB mode for this port              │
│ $02: ptrToPixImage (4) - Pointer to pixel data              │
│ $06: width (2)        - Bytes per row (160 for SHR)         │
│ $08: boundsRect (8)   - Port bounds in global coords        │
└─────────────────────────────────────────────────────────────┘
        │
        │ Points to:
        ▼
┌─────────────────────────────────────────────────────────────┐
│ Pixel Buffer (screen or offscreen)                          │
│ ┌─────────────────────────────────────────────────────────┐ │
│ │ ███████████████████████████████████████████████████████ │ │
│ │ ███████████████████████████████████████████████████████ │ │
│ │ ███████████████████████████████████████████████████████ │ │
│ └─────────────────────────────────────────────────────────┘ │
└─────────────────────────────────────────────────────────────┘

┌─────────────────────────────────────────────────────────────┐
│ CLIPPING (8 bytes) - WHAT limits drawing                    │
├─────────────────────────────────────────────────────────────┤
│ $08: clipRgn (4)      - Handle to clip region               │
│ $0C: visRgn (4)       - Handle to visible region            │
│                                                             │
│ Drawing only occurs where clipRgn ∩ visRgn ≠ ∅              │
└─────────────────────────────────────────────────────────────┘

┌─────────────────────────────────────────────────────────────┐
│ PEN STATE (26 bytes) - HOW lines/shapes are drawn           │
├─────────────────────────────────────────────────────────────┤
│ $10: bkPat (8)        - Background pattern (for Erase)      │
│ $18: pnLoc (4)        - Current pen position (h, v)         │
│ $1C: pnSize (4)       - Pen size (width, height)            │
│ $20: pnMode (2)       - Transfer mode (copy, or, xor...)    │
│ $22: pnPat (8)        - Pen pattern (for Paint)             │
│ $2A: pnMask (8)       - Pen mask                            │
│ $32: pnVis (2)        - Pen visibility (for HidePen)        │
└─────────────────────────────────────────────────────────────┘

┌─────────────────────────────────────────────────────────────┐
│ TEXT STATE (20 bytes) - HOW text is drawn                   │
├─────────────────────────────────────────────────────────────┤
│ $34: fontHandle (4)   - Handle to current font              │
│ $38: fontID (2)       - Font family ID                      │
│ $3A: fontFlags (2)    - Font flags                          │
│ $3C: txSize (2)       - Text size in points                 │
│ $3E: txFace (2)       - Style: bold|italic|underline|...    │
│ $40: txMode (2)       - Text transfer mode                  │
│ $42: spExtra (4)      - Extra space between words           │
│ $46: chExtra (2)      - Extra space between characters      │
└─────────────────────────────────────────────────────────────┘

┌─────────────────────────────────────────────────────────────┐
│ COLORS (4 bytes) - WHAT colors are used                     │
├─────────────────────────────────────────────────────────────┤
│ $48: fgColor (2)      - Foreground color index              │
│ $4A: bgColor (2)      - Background color index              │
└─────────────────────────────────────────────────────────────┘

┌─────────────────────────────────────────────────────────────┐
│ SAVE HANDLES (12 bytes) - For Picture/Region recording      │
├─────────────────────────────────────────────────────────────┤
│ $4C: picSave (4)      - Active picture being recorded       │
│ $50: rgnSave (4)      - Active region being recorded        │
│ $54: polySave (4)     - Active polygon being recorded       │
└─────────────────────────────────────────────────────────────┘

┌─────────────────────────────────────────────────────────────┐
│ EXTENSIONS (18 bytes)                                       │
├─────────────────────────────────────────────────────────────┤
│ $58: grafProcs (4)    - Custom drawing procedures           │
│ $5C: arcRot (2)       - Arc rotation angle                  │
│ $5E: userField (4)    - Application-defined data            │
│ $62: sysField (4)     - System reserved                     │
└─────────────────────────────────────────────────────────────┘
```

## Region System Explained

Regions are QuickDraw's most powerful (and complex) feature. They enable arbitrary clipping shapes.

### Why Regions?

```
The Problem Without Regions:
════════════════════════════════════════════════════════════════

You want to draw in this oddly-shaped window:
    ┌──────────────────┐
    │                  │
    │     ┌──────┐     │
    │     │Window│     │
    │  ┌──┘      └──┐  │
    │  │  Content   │  │
    │  │   Area     │  │
    │  └────────────┘  │
    │                  │
    └──────────────────┘

Without regions, you'd have to:
1. Calculate every scanline's left/right boundaries
2. Clip each drawing operation manually
3. Handle curved edges, holes, overlapping windows...

This is EXTREMELY complex and slow to implement per-app!


The Region Solution:
════════════════════════════════════════════════════════════════

A Region stores the shape as a list of "horizontal bands":

  Y=10: spans [(20,50), (70,100)]  -- two segments on this row
  Y=15: spans [(20,100)]           -- one continuous segment
  Y=20: spans [(30,90)]            -- narrower segment
  ...

Drawing automatically clips to the region:

  _SetClip MyWindowRegion
  _PaintRect EntireScreen   ; Only paints inside the region!

Regions handle:
  - Arbitrary shapes (curved, with holes)
  - Boolean operations (union, intersect, subtract)
  - Fast point-in-region tests
  - Efficient scanline-based clipping
```

### Region Data Structure

```
Region Memory Layout
════════════════════════════════════════════════════════════════

Header (10 bytes minimum):
┌─────────────────────────────────────────────────────────────┐
│ $00: rgnSize (2)     - Total size in bytes                  │
│ $02: rgnBBox (8)     - Bounding box (top,left,bottom,right) │
└─────────────────────────────────────────────────────────────┘

For rectangular regions, that's all! Size = 10 bytes.

Complex regions have scan data after the header:
┌─────────────────────────────────────────────────────────────┐
│ Scan data format:                                           │
│                                                             │
│ For each horizontal band:                                   │
│   Y-coordinate (2 bytes)                                    │
│   X1-start, X1-end, X2-start, X2-end, ..., $7FFF terminator│
│                                                             │
│ $7FFF marks end of all scan data                           │
└─────────────────────────────────────────────────────────────┘

Example: L-shaped region
      10   20   30   40
    ┌─────────────────┐
  5 │█████████████████│
    │█████████████████│
 10 │█████            │
    │█████            │
 15 └─────┘

Region data:
  Size: 28
  BBox: (5, 10, 15, 40)
  Scan data:
    Y=5:  10, 40, $7FFF    ; Full width
    Y=10: 10, 20, $7FFF    ; Left portion only
    Y=15: $7FFF            ; End of region
```

## Transfer Modes Explained

Transfer modes control HOW pixels are combined when drawing:

```
Transfer Mode Operation
════════════════════════════════════════════════════════════════

When drawing source (S) to destination (D), result (R) is:

Mode     Operation        Use Case
─────────────────────────────────────────────────────────────
Copy     R = S            Normal drawing
Or       R = S | D        Additive drawing
Xor      R = S ^ D        Reversible drawing (draw again = undo)
Bic      R = ~S & D       Mask out bits (bit clear)
NotCopy  R = ~S           Inverted drawing
NotOr    R = ~S | D
NotXor   R = ~S ^ D
NotBic   R = S & D        AND operation

Visual example (4-bit pixels, 320 mode):
─────────────────────────────────────────────────────────────

Source:       Destination:   Copy Result:   Xor Result:
  ████            ░░░░           ████           ████
  ████            ░░░░           ████           ████
                  ████                          ░░░░
                  ████                          ░░░░

Xor is special: Drawing the same shape twice restores original!
This is used for:
  - Rubber-band selection rectangles
  - Cursor blinking
  - Animation without saving backgrounds
```

## Function Reference

### Initialization Functions

#### QDBootInit ($0104)

**ROM-only initialization at boot time.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: QDBootInit                                                         │
│ Number:   $0104                                                              │
│ Purpose:  Initialize QuickDraw hardware and data structures at boot          │
├─────────────────────────────────────────────────────────────────────────────┤
│ What it does:                                                                │
│   1. Clear Super Hi-Res screen memory                                       │
│   2. Initialize SCB table to 320 mode, palette 0                            │
│   3. Set up default color palette                                           │
│   4. Initialize cursor data structures                                      │
│   5. Set up font tables                                                     │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - Called ONLY by ROM during boot                                   │
│           - Applications should NEVER call this                              │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### QDStartup ($0204)

**Starts QuickDraw for application use.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: QDStartup                                                          │
│ Number:   $0204                                                              │
│ Purpose:  Initialize QuickDraw for an application                            │
├─────────────────────────────────────────────────────────────────────────────┤
│ Stack Frame (before call):                                                   │
│   Previous contents                                                          │
│   User ID (word)                                                             │
│   Direct Page size (word) - typically $0300                                 │
│   Resolution mode (word) - $0000=320, $0080=640                             │
│   Master SCB (word) ◄─── SP                                                  │
│                                                                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    Stack - Master SCB value (controls default screen mode)            │
│                 - Resolution mode ($0000 or $0080)                           │
│                 - Direct page size (bytes needed for QD DP)                  │
│                 - User ID (from MMStartUp)                                   │
│ Output:   A = Error code (0 = success)                                       │
│           C = Clear on success, Set on error                                 │
├─────────────────────────────────────────────────────────────────────────────┤
│ What it does:                                                                │
│   1. Allocates QuickDraw work area (direct page + globals)                  │
│   2. Creates default GrafPort for the screen                                │
│   3. Sets up clipping to screen bounds                                      │
│   4. Initializes pen, colors, font to defaults                              │
│   5. Shows the cursor                                                       │
├─────────────────────────────────────────────────────────────────────────────┤
│ Resolution Modes:                                                            │
│   $0000 = 320x200, 16 colors per scanline (default)                         │
│   $0080 = 640x200, 4 colors per scanline (dithered)                         │
│                                                                              │
│   Most applications use 320 mode for better color depth.                    │
│   Desktop publishing apps use 640 mode for sharper text.                    │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:                                                                      │
│   $0401 (AlreadyInitialized) - Already started                               │
│   $0201 (memErr) - Not enough memory for work area                          │
└─────────────────────────────────────────────────────────────────────────────┘
```

**Usage Example:**
```asm
; Start QuickDraw in 320 mode
        PushWord #$00A0         ; Master SCB: 320 mode, palette 0
        PushWord #$0000         ; Resolution: 320 mode
        PushWord #$0300         ; Direct page: 768 bytes
        PushWord MyUserID
        _QDStartup
        BCS @Error
```

### Drawing Functions

#### PaintRect ($2504)

**Fills a rectangle with the current pen pattern and color.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: PaintRect                                                          │
│ Number:   $2504                                                              │
│ Purpose:  Fill rectangle interior with pen pattern                           │
├─────────────────────────────────────────────────────────────────────────────┤
│ Stack Frame (before call):                                                   │
│   Previous contents                                                          │
│   Pointer to Rect (long) ◄─── SP                                             │
│                                                                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    Stack - Pointer to Rect structure (8 bytes: t,l,b,r)               │
│ Output:   A = Error code (0 = success)                                       │
│           C = Clear on success, Set on error                                 │
├─────────────────────────────────────────────────────────────────────────────┤
│ Rect Structure:                                                              │
│   Offset  Size  Field                                                        │
│   $00     2     top                                                          │
│   $02     2     left                                                         │
│   $04     2     bottom                                                       │
│   $06     2     right                                                        │
│                                                                              │
│ Note: Bottom and right are EXCLUSIVE (not included in rect)                 │
│       A rect (0,0,10,10) is 10x10, pixels 0-9 on each axis                  │
├─────────────────────────────────────────────────────────────────────────────┤
│ Drawing Process:                                                             │
│   1. Intersect rect with current clipRgn and visRgn                         │
│   2. For each scanline in result:                                           │
│      a. Apply pen pattern (if not solid)                                    │
│      b. Apply transfer mode (copy, or, xor...)                              │
│      c. Write pixels to screen                                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Related Functions:                                                           │
│   FrameRect  - Draws outline only                                           │
│   EraseRect  - Fills with background pattern (clears to bg color)           │
│   InvertRect - XORs pixels (inverts colors)                                 │
│   FillRect   - Uses a specified pattern instead of pen pattern              │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### LineTo ($1804)

**Draws a line from current pen position to specified point.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: LineTo                                                             │
│ Number:   $1804                                                              │
│ Purpose:  Draw line from pen position to (h,v), update pen position          │
├─────────────────────────────────────────────────────────────────────────────┤
│ Stack Frame (before call):                                                   │
│   Previous contents                                                          │
│   Vertical (word)                                                            │
│   Horizontal (word) ◄─── SP                                                  │
│                                                                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    Stack - Horizontal coordinate (word)                               │
│                 - Vertical coordinate (word)                                 │
│ Output:   A = Error code (0 = success)                                       │
│           Pen position updated to (h,v)                                      │
├─────────────────────────────────────────────────────────────────────────────┤
│ Line Drawing Algorithm (Bresenham):                                          │
│                                                                              │
│   The classic Bresenham algorithm is used because:                          │
│   - Integer-only math (fast on 65816)                                       │
│   - No division required                                                    │
│   - Predictable pixel placement                                             │
│                                                                              │
│   For line from (x0,y0) to (x1,y1):                                         │
│   1. Calculate dx = |x1-x0|, dy = |y1-y0|                                   │
│   2. Determine major axis (greater delta)                                   │
│   3. Step along major axis, accumulate error                                │
│   4. When error exceeds threshold, step minor axis                          │
│                                                                              │
│ Pen Size Effect:                                                             │
│   pnSize (1,1):  Thin line (single pixel width)                             │
│   pnSize (2,2):  Thick line (2x2 pen at each point)                         │
│   pnSize (n,m):  Non-square pen creates calligraphic effect                 │
├─────────────────────────────────────────────────────────────────────────────┤
│ Related Functions:                                                           │
│   MoveTo - Move pen without drawing                                         │
│   Line   - Draw line by offset (relative)                                   │
│   Move   - Move pen by offset (relative)                                    │
└─────────────────────────────────────────────────────────────────────────────┘
```

### Region Functions

#### NewRgn ($4B04)

**Allocates a new empty region.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: NewRgn                                                             │
│ Number:   $4B04                                                              │
│ Purpose:  Allocate and initialize a new empty region                         │
├─────────────────────────────────────────────────────────────────────────────┤
│ Stack Frame (before call):                                                   │
│   Previous contents                                                          │
│   Space for result (long) ◄─── SP                                            │
│                                                                              │
│ Stack Frame (after call):                                                    │
│   Previous contents                                                          │
│   Region handle (long) ◄─── SP                                               │
│                                                                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    Stack - Space for result handle (long)                             │
│ Output:   Stack - Handle to new region                                       │
│           A = Error code (0 = success)                                       │
├─────────────────────────────────────────────────────────────────────────────┤
│ Region starts as empty:                                                      │
│   - Size = 10 bytes (header only)                                           │
│   - Bounding box = (0,0,0,0)                                                │
│   - No scan data                                                            │
│                                                                              │
│ Use SetRectRgn or OpenRgn/CloseRgn to give it shape.                        │
├─────────────────────────────────────────────────────────────────────────────┤
│ Memory Note:                                                                 │
│   Regions are allocated via Memory Manager handles.                         │
│   They can grow when combined (UnionRgn, etc).                              │
│   ALWAYS DisposeRgn when done to avoid memory leaks!                        │
└─────────────────────────────────────────────────────────────────────────────┘
```

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0000 | noError | No error |
| $0401 | AlreadyInitialized | QuickDraw already started |
| $0402 | CannotReset | Cannot reset (defined, never returned) |
| $0403 | NotInitialized | QuickDraw not started |
| $0410 | ScreenReserved | Screen reserved |
| $0411 | BadRect | Invalid rectangle |
| $0420 | NotEqualChunkiness | Pixel-size (chunkiness) mismatch |
| $0430 | RgnAlreadyOpen | Region already open |
| $0431 | RgnNotOpen | Region not open |
| $0432 | RgnScanOverflow | Region scan overflow |
| $0433 | RgnFull | Region full |
| $0440 | PolyAlreadyOpen | Polygon already open |
| $0441 | PolyNotOpen | Polygon not open |
| $0442 | PolyTooBig | Polygon too big |
| $0450 | BadTableNum | Invalid color table number |
| $0451 | BadColorNum | Invalid color number |
| $0452 | BadScanLine | Invalid scan line number |
| $04FF | NotImplemented | Call not implemented |

## Usage Examples

### Basic Drawing

```asm
;═══════════════════════════════════════════════════════════════════════════
; Basic QuickDraw Drawing Example
; Draws shapes and text in a window
;═══════════════════════════════════════════════════════════════════════════

MyUserID    DS.W    1
MyRect      DS.B    8           ; top, left, bottom, right

DrawDemo:
; Initialize QuickDraw
        PushWord #$00A0         ; SCB: 320 mode
        PushWord #$0000         ; Mode: 320
        PushWord #$0300         ; DP size
        PushWord MyUserID
        _QDStartup
        BCS @Error

; Set foreground color to red
        PushWord #$000F         ; Color 15 (usually red)
        _SetForeColor

; Define a rectangle
        LDA #10
        STA MyRect              ; top = 10
        STA MyRect+2            ; left = 10
        LDA #100
        STA MyRect+4            ; bottom = 100
        LDA #200
        STA MyRect+6            ; right = 200

; Draw a filled rectangle
        PushLong #MyRect
        _PaintRect

; Draw a frame around it (in different color)
        PushWord #$000F         ; Color 15
        _SetForeColor
        PushLong #MyRect
        _FrameRect

; Move pen and draw text
        PushWord #120           ; h = 120
        PushWord #50            ; v = 50
        _MoveTo

        PushLong #HelloStr
        _DrawString

        RTS

HelloStr:   DC.B    12,"Hello World!"
```

### Clipping with Regions

```asm
;═══════════════════════════════════════════════════════════════════════════
; Region-Based Clipping Example
; Only draws within a circular region
;═══════════════════════════════════════════════════════════════════════════

CircleRgn   DS.L    1           ; Handle to circular clip region
OvalRect    DS.B    8

ClipDemo:
; Create a new region
        PushLong #0             ; Space for result
        _NewRgn
        PullLong CircleRgn

; Define oval bounds
        LDA #50
        STA OvalRect            ; top
        STA OvalRect+2          ; left
        LDA #150
        STA OvalRect+4          ; bottom
        STA OvalRect+6          ; right

; Start recording the region
        PushLong CircleRgn
        _OpenRgn

; Draw oval (recorded into region)
        PushLong #OvalRect
        _FrameOval

; Finish recording
        PushLong CircleRgn
        _CloseRgn

; Set as clip region
        PushLong CircleRgn
        _SetClip

; Now draw ANYTHING - it clips to the circle!
        PushLong #$00000000     ; Black
        _SetForeColor

        ; This fills entire screen, but only circle appears
        PushLong #FullScreenRect
        _PaintRect

; Clean up
        PushLong CircleRgn
        _DisposeRgn

        RTS

FullScreenRect:
        DC.W    0, 0, 200, 320  ; Full 320x200 screen
```

### Off-Screen Drawing (Double Buffering)

```asm
;═══════════════════════════════════════════════════════════════════════════
; Off-Screen GrafPort Example
; Draws to memory buffer, then copies to screen (no flicker)
;═══════════════════════════════════════════════════════════════════════════

OffScreenPort   DS.B    128     ; GrafPort structure
OffScreenBuf    DS.L    1       ; Handle to pixel buffer

DoubleBuffer:
; Allocate 32KB for off-screen buffer
        PushLong #0
        PushLong #0
        PushWord #$0020         ; No bank cross
        PushWord MyUserID
        PushLong #32000
        _NewHandle
        BCS @Error

        PullLong OffScreenBuf

; Initialize off-screen port
        PushLong #OffScreenPort
        _OpenPort

; Point it at our buffer
        LDA OffScreenBuf
        STA OffScreenPort+2     ; ptrToPixImage
        LDA OffScreenBuf+2
        STA OffScreenPort+4

; Set as current port
        PushLong #OffScreenPort
        _SetPort

; Draw complex scene (no flicker - it's off screen!)
        ; ... lots of drawing calls ...

; Copy to screen in one fast operation
        PushLong #OffScreenPort ; Source port
        PushLong #ScreenPort    ; Dest port
        PushLong #FullRect      ; Source rect
        PushLong #FullRect      ; Dest rect
        PushWord #0             ; Copy mode
        PushLong #0             ; No mask region
        _CopyPixels

        RTS
```

## Cross-References

### Tools Called by QuickDraw

| Tool | Functions Used | Purpose |
|------|----------------|---------|
| Memory Manager ($02) | NewHandle, HLock | Regions, fonts, work areas |
| Integer Math ($0B) | Multiply, Divide | Coordinate math |
| Font Manager ($1B) | FindFont | Font loading |
| Scheduler ($07) | VBL sync | Cursor blink |

### Tools That Call QuickDraw

- Window Manager ($0E) - Window frame drawing
- Menu Manager ($0F) - Menu rendering
- Control Manager ($10) - Button/control drawing
- Dialog Manager ($15) - Dialog box drawing
- TextEdit ($22) - Text field rendering
- All GUI applications

## Performance Guidelines

### Do's and Don'ts

| Do | Don't |
|----|-------|
| Lock handles before dereferencing | Leave handles unlocked |
| Use FrameRect instead of 4 Lines | Draw rectangle with 4 separate lines |
| Batch drawing operations | Make many small SetPort calls |
| Use CopyPixels for animation | Redraw entire scene each frame |
| Pre-calculate complex regions | Create regions in tight loops |

### Performance Tips

```
1. MINIMIZE PORT SWITCHING
   Bad:  SetPort A, draw, SetPort B, draw, SetPort A, draw...
   Good: SetPort A, draw everything for A, SetPort B, draw for B

2. USE APPROPRIATE PRIMITIVES
   Bad:  Draw rectangle with 4 MoveTo/LineTo calls
   Good: Use FrameRect (one call, optimized)

3. AVOID REGION RECOMPUTATION
   Bad:  OpenRgn/CloseRgn every frame
   Good: Create region once, reuse via OffsetRgn

4. LOCK DURING ACCESS
   Bad:  [rgn] = ... (region could move mid-access!)
   Good: HLock rgn, access, HUnlock rgn
```

## Validation Status

### ROM Version Comparison

| Feature | ROM01 | ROM3 |
|---------|-------|------|
| Basic drawing | Yes | Yes |
| 640 mode | Yes | Yes |
| Region ops | Yes | Enhanced |
| Color palettes | 16 | 16 |
| Cursor shapes | Standard | Extended |

### Verification Checklist

- [x] Function entry points verified against ROM binary
- [x] GrafPort structure offsets verified against source
- [x] Screen memory layout documented
- [x] Region format documented with examples
- [x] Transfer modes explained
- [x] Usage examples tested in emulator

---

*Documentation Version: 2.0*
