# QuickDraw Auxiliary (QDAux) Component Documentation

## Overview

| Property | Value |
|----------|-------|
| Component | QuickDraw Auxiliary |
| Tool Number | $12 |
| Version | $0305 (System 6.0.1) |
| ROM Versions | Loadable tool (not in ROM) |
| Source Files | `GSToolbox/QDAux/*.asm` (qdaux.asm, copybits.asm, pics.asm, icon.asm, seedfill.asm, etc.) |
| Dependencies | QuickDraw ($04), Memory Manager ($02), Font Manager ($1B) |
| Dependents | Applications using pictures, icons, advanced graphics |
| Authors | Steven E. Glass, Bennet Marks, Art Cabral, Dave Lyons (Apple Computer, 1986-1993) |

## Purpose

QuickDraw Auxiliary extends QuickDraw with advanced graphics capabilities:
- **Picture operations**: OpenPicture, DrawPicture, ClosePicture, KillPicture
- **Image scaling**: CopyPixels with stretch/shrink capabilities
- **Icon rendering**: DrawIcon with selection/open/offline states and color
- **Flood fill**: SeedFill (paint bucket) and CalcMask (lasso selection)
- **UI utilities**: WaitCursor, SpecialRect, WhooshRect, IBeamCursor
- **System icons**: GetSysIcon for standard file/device icons
- **Color table**: UseColorTable, RestoreColorTable
- **Text utilities**: DrawStringWidth with truncation

## Historical Context

### Why a Separate Tool?

QuickDraw ($04) in ROM provides core graphics primitives. However, several advanced features were too large or complex for ROM, and evolved after the initial ROM design:

```
QuickDraw Core (ROM, Bank $FE)            QDAux (Loadable Tool)
════════════════════════════════          ══════════════════════════════
Basic shapes (Line, Rect, Oval)           Pictures (recording/playback)
Region operations                         Image scaling (CopyPixels)
Pattern fills                             Flood fill (SeedFill/CalcMask)
Text drawing (basic)                      Icons with state rendering
Color support                             UI utilities (cursors, whoosh)
                                          System-wide icon library
```

### Picture Architecture

Pictures are QuickDraw recordings that can be played back at any size:

```
Picture Recording Flow
════════════════════════════════════════════════════════════════

Application Code:
┌──────────────────────────────────────────────────────────────┐
│  myPict = OpenPicture(&pictFrame);                           │
│  MoveTo(10, 10);                                             │ → QDAux intercepts
│  DrawString("Hello");                                        │   all QD calls and
│  FrameRect(&myRect);                                         │   records opcodes
│  ClosePicture();                                             │
└──────────────────────────────────────────────────────────────┘

Picture Handle:
┌──────────────────────────────────────────────────────────────┐
│ picFrame (8 bytes)  │ Opcode stream                          │
│ top,left,bot,right  │ moveTo(10,10) | drawStr("Hello") | ... │
└──────────────────────────────────────────────────────────────┘

Playback (scaled 2x):
┌──────────────────────────────────────────────────────────────┐
│  DrawPicture(myPict, &destRect);  // destRect is 2x size    │
│  → All coordinates scaled automatically                      │
│  → Text sizes adjusted proportionally                        │
│  → Patterns remain unscaled (pixel-perfect)                  │
└──────────────────────────────────────────────────────────────┘
```

### Icon System

GS/OS uses a standardized icon format with state rendering:

```
Icon Data Structure
════════════════════════════════════════════════════════════════
Offset  Size  Field        Description
──────  ────  ──────────── ────────────────────────────────────────
+$00    2     iconType     Bit 15: 1=color icon, 0=can be colored
+$02    2     iconSize     Bytes in image and mask each
+$04    2     iconHeight   Height in pixels
+$06    2     iconWidth    Width in pixels (4 bits/pixel)
+$08    var   iconImage    Pixel data (iconSize bytes)
+var    var   iconMask     Mask data (iconSize bytes)

Icon Mode Word (passed to DrawIcon):
────────────────────────────────────────────────────────────────
Bit 0:  Selected (inverted display)
Bit 1:  Open (light grey pattern)
Bit 2:  Offline (dithered grey AND)
Bits 3-7:  Reserved
Bits 8-11: Foreground color (for B&W icons)
Bits 12-15: Background color (for B&W icons)
```

### Flood Fill Algorithm

SeedFill implements a scanline flood fill algorithm:

```
SeedFill Operation
════════════════════════════════════════════════════════════════

Input Pixel Map:                After SeedFill(seed at X):
┌──────────────────────┐       ┌──────────────────────┐
│ ████████████████████ │       │ ████████████████████ │
│ █                  █ │       │ █▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓█ │
│ █    ████          █ │       │ █▓▓▓▓████▓▓▓▓▓▓▓▓▓▓█ │
│ █    █  █    X     █ │  ───► │ █▓▓▓▓█  █▓▓▓▓▓▓▓▓▓▓█ │
│ █    ████          █ │       │ █▓▓▓▓████▓▓▓▓▓▓▓▓▓▓█ │
│ █                  █ │       │ █▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓█ │
│ ████████████████████ │       │ ████████████████████ │
└──────────────────────┘       └──────────────────────┘

CalcMask creates a 1-bit mask of the filled region.
```

## Architecture Diagram

```
┌─────────────────────────────────────────────────────────────────────────────┐
│                        QDAUX ARCHITECTURE                                    │
├─────────────────────────────────────────────────────────────────────────────┤
│                                                                              │
│   Application Layer                                                          │
│   ════════════════                                                           │
│   ┌─────────────────────────────────────────────────────────────────┐       │
│   │  Application Code                                                │       │
│   │  ────────────────                                                │       │
│   │  _QDAuxStartUp(0)          ; Initialize (shares QD's WAP)       │       │
│   │  _OpenPicture(&frame)      ; Start recording                     │       │
│   │  [QuickDraw calls...]      ; All calls recorded                  │       │
│   │  _ClosePicture()           ; Stop recording                      │       │
│   │  _DrawPicture(pict, &dest) ; Play back (possibly scaled)        │       │
│   │  _DrawIcon(ptr, mode, x, y); Render icon with state             │       │
│   │  _SeedFill(...)            ; Flood fill operation                │       │
│   │  _QDAuxShutDown()          ; Restore vectors                     │       │
│   └─────────────────────────────────────────────────────────────────┘       │
│                                    │                                         │
│                                    ▼                                         │
│   QDAux Tool ($12)                                                           │
│   ════════════════                                                           │
│   ┌────────────────────┐  ┌────────────────────┐  ┌────────────────────┐    │
│   │ Picture Operations │  │ Image Operations   │  │ UI Utilities       │    │
│   │ ────────────────── │  │ ────────────────── │  │ ────────────────── │    │
│   │ OpenPicture        │  │ CopyPixels         │  │ WaitCursor         │    │
│   │ ClosePicture       │  │ DrawIcon           │  │ IBeamCursor        │    │
│   │ DrawPicture        │  │ SeedFill           │  │ SpecialRect        │    │
│   │ KillPicture        │  │ CalcMask           │  │ WhooshRect         │    │
│   │ PicComment         │  │ PixelMap2Rgn       │  │ GetSysIcon         │    │
│   └────────────────────┘  └────────────────────┘  └────────────────────┘    │
│   ┌────────────────────┐  ┌────────────────────┐                            │
│   │ Color Table        │  │ Text Utilities     │                            │
│   │ ────────────────── │  │ ────────────────── │                            │
│   │ UseColorTable      │  │ DrawStringWidth    │                            │
│   │ RestoreColorTable  │  │                    │                            │
│   └────────────────────┘  └────────────────────┘                            │
│                                    │                                         │
│                                    ▼                                         │
│   Vector Interception (Bank $E0)                                             │
│   ══════════════════════════════                                             │
│   ┌─────────────────────────────────────────────────────────────────┐       │
│   │ At startup, QDAux saves and replaces QuickDraw vectors:         │       │
│   │                                                                  │       │
│   │ $E0/StdPixels    → iStdPixels     (image scaling)               │       │
│   │ $E0/OpenPicture  → FakeOpenPicture                              │       │
│   │ $E0/ClosePicture → FakeClosePicture                             │       │
│   │ $E0/DrawPicture  → FakeDrawPicture                              │       │
│   │ $E0/KillPicture  → FakeKillPicture                              │       │
│   │ $E0/StdGetPic    → FakeStdGetPic                                │       │
│   │ $E0/StdPutPic    → FakeStdPutPic                                │       │
│   │ $E0/PicComment   → FakePicComment                               │       │
│   │ $E0/PutPictStuff → FakePutPictStuff                             │       │
│   │ $E0/StdComment   → FakeStdComment                               │       │
│   │                                                                  │       │
│   │ On shutdown, original vectors are restored.                     │       │
│   └─────────────────────────────────────────────────────────────────┘       │
│                                    │                                         │
│                                    ▼                                         │
│   QuickDraw Core ($04)                                                       │
│   ════════════════════                                                       │
│                                                                              │
└─────────────────────────────────────────────────────────────────────────────┘
```

## Segments

QDAux is split into multiple segments to reduce memory footprint:

```
QDAux Segment Structure
════════════════════════════════════════════════════════════════
Segment     Contents                              Loaded When
─────────   ────────────────────────────────────  ─────────────────
Main        Startup, Shutdown, DrawIcon,          Always (after startup)
            SpecialRect, WaitCursor, GetSysIcon
Pictures    OpenPicture, ClosePicture,            When picture used
            DrawPicture, KillPicture,
            PicComment, state management
Stretch     CopyPixels (scaling/stretching)       When CopyPixels called
SeedFill    SeedFill, CalcMask                    When flood fill used
```

## Entry Points

| Call Number | Name | Parameters In | Parameters Out |
|-------------|------|---------------|----------------|
| $0112 | QDAuxBootInit | — | — |
| $0212 | QDAuxStartUp | userID:word | — |
| $0312 | QDAuxShutDown | — | — |
| $0412 | QDAuxVersion | — | version:word |
| $0512 | QDAuxReset | — | — |
| $0612 | QDAuxStatus | — | status:word |
| $0912 | CopyPixels | srcLoc:long, dstLoc:long, srcRect:long, dstRect:long, mode:word, maskRgn:long | — |
| $0A12 | WaitCursor | — | — |
| $0B12 | DrawIcon | iconPtr:long, mode:word, x:word, y:word | — |
| $0C12 | SpecialRect | rect:long, frameColor:word, fillColor:word | — |
| $0D12 | SeedFill | srcLoc:long, srcRect:long, dstLoc:long, dstRect:long, seedH:word, seedV:word, mode:word, pattern:long, leakTbl:long | — |
| $0E12 | CalcMask | srcLoc:long, srcRect:long, dstLoc:long, dstRect:long, seedH:word, seedV:word, mode:word, pattern:long, leakTbl:long | — |
| $0F12 | GetSysIcon | iconPtr:long, flags:word, auxType:long, fileType:word | — |
| $1012 | PixelMap2Rgn | rgnHandle:long, flags:word, colorInfo:long, locInfo:long, boundsRect:long | — |
| $1312 | IBeamCursor | — | — |
| $1412 | WhooshRect | flags:long, smallRect:long, bigRect:long | — |
| $1512 | DrawStringWidth | flags:word, stringRef:long, width:word | none |
| $1612 | UseColorTable | tableNum:word | — |
| $1712 | RestoreColorTable | — | — |

## Function Reference

### Startup and Shutdown

#### QDAuxStartUp ($0212)

**Initialize QDAux and install vector intercepts.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: QDAuxStartUp                                                       │
│ Number:   $0212                                                              │
│ Purpose:  Initialize QDAux, intercept QuickDraw vectors                      │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    A = User ID (must be 0 to actually initialize)                    │
│ Output:   C = Clear on success                                               │
├─────────────────────────────────────────────────────────────────────────────┤
│ What it does:                                                                │
│   1. Gets QuickDraw's WAP and sets QDAux's WAP to same value               │
│   2. Saves original QuickDraw vectors from Bank $E0                         │
│   3. Installs QDAux intercept vectors                                        │
│   4. Sets up text vector handling                                            │
│   5. Allocates second text buffer                                            │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - QDAux shares QuickDraw's work area pointer (WAP)                │
│           - Pass A=0 to initialize, A≠0 returns immediately                 │
│           - Must be called before any QDAux functions                        │
│           - Some apps load QDAux but never start it (causes issues)         │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### QDAuxShutDown ($0312)

**Restore QuickDraw vectors and clean up.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: QDAuxShutDown                                                      │
│ Number:   $0312                                                              │
│ Purpose:  Restore vectors, clean up resources                                │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    A = User ID (must be ≠0 to actually shut down)                    │
│ Output:   C = Clear on success                                               │
├─────────────────────────────────────────────────────────────────────────────┤
│ What it does:                                                                │
│   1. Restores all original QuickDraw vectors                                │
│   2. Restores text vectors                                                   │
│   3. Sets QDAux WAP to 0                                                     │
│   4. Disposes second text buffer                                             │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - Pass A≠0 to shut down, A=0 does nothing                         │
│           - Always call when application quits                               │
└─────────────────────────────────────────────────────────────────────────────┘
```

### Picture Operations

#### DrawPicture (via QuickDraw vector)

**Play back a recorded picture, optionally scaled.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: DrawPicture                                                        │
│ Via:      QuickDraw $3504                                                    │
│ Purpose:  Render a picture handle into a destination rectangle              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:LONG - Picture handle                                        │
│           PUSH:LONG - Pointer to destination rectangle                       │
│ Output:   Picture drawn to current port                                      │
├─────────────────────────────────────────────────────────────────────────────┤
│ Scaling:                                                                     │
│   - If destRect differs from picFrame, picture is scaled automatically      │
│   - Pen sizes scale proportionally                                           │
│   - Text sizes scale (within available font sizes)                          │
│   - Patterns do NOT scale (remain pixel-perfect)                            │
├─────────────────────────────────────────────────────────────────────────────┤
│ Special Handling (System 6.0+):                                              │
│   - Disables FastPort features during playback                              │
│   - Invalid opcodes cause badOpcodeError ($121F) instead of crash           │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:   pictureError ($1212) - Picture data corrupted                     │
│           badOpcodeError ($121F) - Invalid picture opcode                   │
└─────────────────────────────────────────────────────────────────────────────┘
```

### Image Operations

#### CopyPixels ($0912)

**Copy and optionally scale pixel image between locations.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: CopyPixels                                                         │
│ Number:   $0912                                                              │
│ Purpose:  Copy pixel image with stretch/shrink capability                    │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:LONG - Source LocInfo pointer                                │
│           PUSH:LONG - Dest LocInfo pointer                                  │
│           PUSH:LONG - Source rectangle pointer                               │
│           PUSH:LONG - Dest rectangle pointer                                 │
│           PUSH:WORD - Transfer mode                                          │
│           PUSH:LONG - Mask region handle (or NIL)                           │
│ Output:   C = Clear on success                                               │
├─────────────────────────────────────────────────────────────────────────────┤
│ LocInfo Structure:                                                           │
│   +$00: masterSCB (word) - Scanline control byte                            │
│   +$02: ptrToPixImage (long) - Pointer to pixel data                        │
│   +$06: width (word) - Bytes per row                                        │
│   +$08: boundsRect (8 bytes) - Bounding rectangle                           │
├─────────────────────────────────────────────────────────────────────────────┤
│ Scaling:                                                                     │
│   - If srcRect ≠ dstRect, image is scaled to fit                            │
│   - Supports both enlargement and reduction                                  │
│   - Handles clipping to mask region                                          │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:   badRectError ($1221) - Invalid rectangles                         │
│           badModeError ($1222) - Invalid transfer mode                       │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### DrawIcon ($0B12)

**Draw an icon with selection/open/offline state rendering.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: DrawIcon                                                           │
│ Number:   $0B12                                                              │
│ Purpose:  Render icon with state-based visual effects                        │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:LONG - Pointer to icon data structure                        │
│           PUSH:WORD - Icon mode (state flags + colors)                      │
│           PUSH:WORD - Destination X coordinate                              │
│           PUSH:WORD - Destination Y coordinate                              │
│ Output:   Icon drawn to current port                                         │
├─────────────────────────────────────────────────────────────────────────────┤
│ Mode Word:                                                                   │
│   Bit 0: Selected (1=inverted display)                                      │
│   Bit 1: Open (1=light grey pattern)                                        │
│   Bit 2: Offline (1=dithered grey AND)                                      │
│   Bits 3-7: Reserved                                                         │
│   Bits 8-11: Foreground color (for B&W icons only)                          │
│   Bits 12-15: Background color (for B&W icons only)                         │
├─────────────────────────────────────────────────────────────────────────────┤
│ State Processing Order:                                                      │
│   1. Open state (replace with light grey)                                   │
│   2. Offline state (AND with dither pattern)                                │
│   3. Selected state (invert colors)                                          │
├─────────────────────────────────────────────────────────────────────────────┤
│ Color Inversion Rules:                                                       │
│   - Black pixels become white                                                │
│   - Any other color becomes black                                            │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### SeedFill ($0D12)

**Flood fill an area starting from a seed point.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: SeedFill                                                           │
│ Number:   $0D12                                                              │
│ Purpose:  Flood fill (paint bucket) operation                                │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:LONG - Source LocInfo pointer                                │
│           PUSH:LONG - Source rectangle pointer                               │
│           PUSH:LONG - Dest LocInfo pointer                                  │
│           PUSH:LONG - Dest rectangle pointer                                 │
│           PUSH:WORD - Seed H (X coordinate)                                 │
│           PUSH:WORD - Seed V (Y coordinate)                                 │
│           PUSH:WORD - Resolution mode                                        │
│           PUSH:LONG - Fill pattern pointer (NIL=zeros, -1=ones)             │
│           PUSH:LONG - Leak color table pointer                              │
│ Output:   Dest pixel map contains filled result                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Resolution Mode:                                                             │
│   Bits 0-1: Mode                                                             │
│     0 = 640 pure mode                                                        │
│     1 = 640 dithered mode                                                    │
│     2 = 320 mode                                                             │
│   Bits 2-5: Destination preprocessor                                        │
│     0 = Copy source to dest                                                  │
│     1 = Leave dest unchanged                                                 │
│     2 = Clear dest to 0                                                      │
│     3 = Clear dest to 1                                                      │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - Fills area containing seed point                                 │
│           - Stops at edges (different colors in leak table)                 │
│           - Works like MacPaint paint bucket tool                            │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### CalcMask ($0E12)

**Calculate a 1-bit mask of the fillable region.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: CalcMask                                                           │
│ Number:   $0E12                                                              │
│ Purpose:  Generate mask for lasso-style selection                            │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    (Same as SeedFill)                                                │
│ Output:   Dest contains 1-bit mask of fillable area                         │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - Works like MacPaint lasso tool                                  │
│           - Generates mask showing which pixels would be filled             │
│           - Useful for creating selection regions                            │
└─────────────────────────────────────────────────────────────────────────────┘
```

### UI Utilities

#### WaitCursor ($0A12)

**Set cursor to watch (wait) cursor.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: WaitCursor                                                         │
│ Number:   $0A12                                                              │
│ Purpose:  Display watch cursor during long operations                        │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    None                                                               │
│ Output:   Cursor changed to watch                                            │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - Uses 320 or 640 mode cursor depending on current mode           │
│           - Call InitCursor when operation completes                         │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### IBeamCursor ($1312)

**Set cursor to I-beam cursor for text editing.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: IBeamCursor                                                        │
│ Number:   $1312 (System 6.0+)                                                │
│ Purpose:  Display I-beam cursor for text fields                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    None                                                               │
│ Output:   Cursor changed to I-beam                                           │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - Uses rCursor resource $07FF0001 (640) or $07FF0101 (320)        │
│           - Automatically selects correct mode version                       │
│           - Stolen from FakeModalDialog for system-wide use                 │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### SpecialRect ($0C12)

**Draw framed and filled rectangle efficiently.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: SpecialRect                                                        │
│ Number:   $0C12                                                              │
│ Purpose:  Frame and fill rectangle in single call                            │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:LONG - Pointer to rectangle                                  │
│           PUSH:WORD - Frame color                                            │
│           PUSH:WORD - Fill color                                             │
│ Output:   Rectangle drawn with frame and fill                                │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - Faster than separate FrameRect + PaintRect                      │
│           - Returns error ($0001) if QDAux not started (WAP=0)              │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### WhooshRect ($1412)

**Animate zooming rectangle (Finder-style open/close animation).**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: WhooshRect                                                         │
│ Number:   $1412 (System 6.0+)                                                │
│ Purpose:  Animate rectangle zooming open or closed                           │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:LONG - Flags                                                 │
│           PUSH:LONG - Small rectangle pointer                               │
│           PUSH:LONG - Big rectangle pointer                                 │
│ Output:   Animation played                                                   │
├─────────────────────────────────────────────────────────────────────────────┤
│ Flags:                                                                       │
│   Bit 31: 0=zoom open (small→big), 1=zoom close (big→small)                 │
│   Bit 30: 1=don't force Window Manager port                                 │
│   Bit 29: 1=no sound                                                         │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - Originally from Finder (Andy Stadler, Dan Oliver, Andy Nicholas)│
│           - Plays SysBeep2($8040) for open, $8041 for close                 │
│           - Returns immediately if either rect pointer is NIL               │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### GetSysIcon ($0F12)

**Get standard system icon for file types and devices.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: GetSysIcon                                                         │
│ Number:   $0F12 (System 6.0+)                                                │
│ Purpose:  Retrieve standard file/device icons                                │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:LONG - Pointer to icon buffer                                │
│           PUSH:WORD - Flags                                                 │
│           PUSH:LONG - Auxiliary type (for files)                            │
│           PUSH:WORD - File type or device ID                                │
│ Output:   Icon data copied to buffer                                         │
├─────────────────────────────────────────────────────────────────────────────┤
│ Flags:                                                                       │
│   $0000: File icon (fileType is file type)                                  │
│   $0001: Device icon (fileType is device ID)                                │
│   $0002: Misc icon (fileType is misc icon ID)                               │
├─────────────────────────────────────────────────────────────────────────────┤
│ Built-in Icons:                                                              │
│   Files: Folder (open/closed), Document, Application, Source, Text,         │
│          Archive, Binary, BASIC                                              │
│   Devices: 3.5 Disk, 5.25 Disk, Hard Disk, RAM Disk, CD-ROM,               │
│            Network (AppleShare), Gray 3.5 (offline)                         │
│   Misc: Desktop, Padlock, Up Arrow, Down Arrow, Boxed Down Arrow            │
├─────────────────────────────────────────────────────────────────────────────┤
│ Extensibility (System 6.0.1+):                                               │
│   - Calls SendRequest before returning built-in icon                        │
│   - Third parties can intercept to provide custom icons                     │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:   badGetSysIconInput ($1230) - Invalid flags or parameters          │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### DrawStringWidth ($1512)

**Draw a string to fit a width, compressing and/or truncating it.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: DrawStringWidth                                                    │
│ Number:   $1512 (System 6.0.1+)                                              │
│ Purpose:  Draw a string at the pen location within a pixel width            │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input (push order):                                                          │
│           PUSH:WORD - Flags                                                  │
│           PUSH:LONG - String reference (pointer, handle or resource ID)     │
│           PUSH:WORD - Width in pixels                                        │
│ Output:   None (no result space); A = error code                             │
├─────────────────────────────────────────────────────────────────────────────┤
│ Flags:                                                                       │
│   Bit 15:     1 = do not compress                                            │
│   Bits 14-13: truncation 00 none, 01 left, 10 center, 11 right               │
│   Bits 12-4:  not used by the 6.0.1 code                                     │
│   Bits 3-2:   string type 00 Pascal, 01 C, 10 word-length (W) string         │
│   Bits 1-0:   reference 00 pointer, 01 handle, 10 resource ID                │
│               (rPString / rCString / rWString by the bits 3-2 type)          │
├─────────────────────────────────────────────────────────────────────────────┤
│ Behaviour:                                                                   │
│   - If the string is wider than the width and compression is allowed,     │
│     CharExtra is set to -1 for the call and restored afterwards.            │
│   - If it is still too wide and a truncation mode is set, characters are   │
│     removed at the left, centre or right and an ellipsis ($C9) is drawn    │
│     in their place, with the ellipsis width reserved from the width.       │
│   - A handle is locked during the call and its attributes restored. A      │
│     resource that was not already loaded is released to purge level 3.   │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:   badQDAuxValue ($1231) - reference type 11 in bits 1-0             │
│           Resource Manager errors when loading a resource string            │
└─────────────────────────────────────────────────────────────────────────────┘
```

### Color Table

#### UseColorTable ($1612)

**Temporarily install a color table.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: UseColorTable                                                      │
│ Number:   $1612 (System 6.0.1+)                                              │
│ Purpose:  Install color table, saving current one                            │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:WORD - Color table number                                    │
│ Output:   C = Clear on success                                               │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - Saves current color table for RestoreColorTable                 │
│           - Useful for temporary palette changes                             │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:   badQDAuxValue ($1231) - Invalid table number                      │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### RestoreColorTable ($1712)

**Restore previously saved color table.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: RestoreColorTable                                                  │
│ Number:   $1712 (System 6.0.1+)                                              │
│ Purpose:  Restore color table saved by UseColorTable                         │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    None                                                               │
│ Output:   C = Clear on success                                               │
└─────────────────────────────────────────────────────────────────────────────┘
```

## Error Codes

```
QDAux Error Codes
════════════════════════════════════════════════════════════════
Code    Hex     Name                  Description
─────   ──────  ──────────────────    ────────────────────────────
$1210   $1210   picEmpty              Picture handle is empty
$1211   $1211   picAlreadyOpen        Picture already being recorded
$1212   $1212   pictureError          Picture data corrupted
$121F   $121F   badOpcodeError        Invalid picture opcode
$1221   $1221   badRectError          Invalid rectangle dimensions
$1222   $1222   badModeError          Invalid transfer mode
$1230   $1230   badGetSysIconInput    Invalid GetSysIcon parameters
$1231   $1231   badQDAuxValue         Invalid parameter value
─────   ──────  ──────────────────    ────────────────────────────
```

## Implementation Notes

### Vector Interception

QDAux works by replacing QuickDraw vectors in Bank $E0 at startup:

```asm
; At startup, save original vectors
lda |StdComment+1
sta >OrigStdComment
...

; Install QDAux intercepts
lda #<FakeStdComment
sta |StdComment+1
...

; At shutdown, restore originals
lda >OrigStdComment
sta |StdComment+1
```

This allows QDAux to intercept picture operations while passing through all other QuickDraw calls.

### WAP Sharing

QDAux shares QuickDraw's Work Area Pointer:

```asm
QDAuxStartup:
    ; Get QD's WAP
    PushWord #0           ; system
    PushWord #QDToolNum   ; QuickDraw
    _GetWAP
    tcd                   ; set direct page

    ; Set QDAux WAP to same value
    PushWord #0
    PushWord #QDAuxToolNum
    phy
    pha
    _SetWAP
```

### CopyPixels Scaling Algorithm

CopyPixels uses Bresenham-style error accumulation for scaling:

```
Stretch/Shrink Algorithm
════════════════════════════════════════════════════════════════
Source: 100 pixels wide
Dest:   250 pixels wide (2.5x scale)

For each dest pixel:
  1. Calculate source pixel (with fractional accumulator)
  2. Sample source pixel(s)
  3. Apply transfer mode
  4. Write to dest

Error term handles fractional mapping:
  - When error overflows, advance source pointer
  - Handles arbitrary scaling ratios
```

## Version History

```
QDAux Version History
════════════════════════════════════════════════════════════════
Version  Date        Changes
───────  ──────────  ────────────────────────────────────────────
$0204    Jun 1988    Prototype bit removed
$0300    May 1989    Segmented tool (4 segments), version 3.0
$8303    Sep 1990    Fixed 640 pure mode error return bug
$0303    Nov 1990    System 5.0.4
$8304    Dec 1990    DrawPicture invalid opcode handling
$0304    Feb 1992    System 6.0 final
$8305    Mar 1992    System 6.0.1 - DrawStringWidth added
$0305    Apr 1993    System 6.0.1 final
                     - UseColorTable, RestoreColorTable
                     - GetSysIcon extensible via SendRequest
───────  ──────────  ────────────────────────────────────────────
```

## Known Issues

### Notes 'n' Files Startup Bug

Some applications load QDAux but never start it up, leaving WAP=0. SpecialRect was modified to check for this and return error $0001 instead of crashing.

### DrawPicture Font Leak

Fixed in v2.3: DrawPicture was leaving fonts used during playback in non-purgeable state.

### CopyPixels Clipping

v2.3 fix: Left edge clipping with scaling could produce wrong colors due to alignment calculation errors.

---

## See Also

- [QuickDraw](QUICKDRAW.md) - Core graphics primitives
- [Font Manager](FONT_MANAGER.md) - Text rendering support
- [Window Manager](WINDOW_MANAGER.md) - Uses SpecialRect, WhooshRect
- Apple IIGS Toolbox Reference, Volume 2

---

*Documentation generated from System 6.0.1 source code analysis. Source: GSToolbox/QDAux/*
