# Font Manager Component Documentation

## Overview

| Property | Value |
|----------|-------|
| Component | Font Manager |
| Tool Number | $1B |
| Location | Bank $FC |
| ROM Versions | ROM01, ROM3 |
## Historical Context: Typography Meets Computing

### Before WYSIWYG: The Character Cell Era

Early computers displayed text using fixed character sets burned into ROM:

```
Text Display Evolution:
┌─────────────────────────────────────────────────────────────────────────┐
│                     CHARACTER GENERATION (1970s-1980s)                  │
│                                                                         │
│  Teletype/Terminal Era:                                                 │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │  80 × 24 character grid                                          │   │
│  │  Fixed 7×9 or 8×8 character cells                               │   │
│  │  One font burned into hardware (Character ROM)                   │   │
│  │  UPPERCASE ONLY on early systems                                 │   │
│  │                                                                  │   │
│  │  Example: VT100, Apple II, TRS-80                               │   │
│  │  You got what you got - no choice                                │   │
│  └─────────────────────────────────────────────────────────────────┘   │
│                                                                         │
│  Character ROM Example (8×8 matrix for 'A'):                           │
│  ┌─────────────────────────┐                                           │
│  │     ▓▓▓▓                │  $3C = ..####..                           │
│  │   ▓▓    ▓▓              │  $66 = .##..##.                           │
│  │   ▓▓    ▓▓              │  $66 = .##..##.                           │
│  │   ▓▓▓▓▓▓▓▓              │  $7E = .######.                           │
│  │   ▓▓    ▓▓              │  $66 = .##..##.                           │
│  │   ▓▓    ▓▓              │  $66 = .##..##.                           │
│  │   ▓▓    ▓▓              │  $66 = .##..##.                           │
│  │                         │  $00 = ........                           │
│  └─────────────────────────┘                                           │
│  8 bytes × 256 characters = 2KB Character ROM                          │
└─────────────────────────────────────────────────────────────────────────┘
```

### The Macintosh Revolution (1984)

The Macintosh changed everything with proportional, styleable, scaleable fonts:

```
Macintosh Typography Innovations:
┌─────────────────────────────────────────────────────────────────────────┐
│                        BITMAP FONT BREAKTHROUGH                         │
│                                                                         │
│  Fixed-Width (Old):          Proportional (Mac):                       │
│  ┌─────────────────────┐    ┌─────────────────────┐                    │
│  │ i i i i i i i i i i │    │ iiiiiiiiii        │  ← Same 10 chars!   │
│  │ W W W W W W W W W W │    │ WWWWWWWWWW        │                      │
│  │                     │    │                    │                      │
│  │ All chars same width│    │ Width varies      │                      │
│  │ (ugly, wastes space)│    │ (beautiful, dense)│                      │
│  └─────────────────────┘    └─────────────────────┘                    │
│                                                                         │
│  Key Innovations:                                                       │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │ 1. Proportional spacing - each character has own width          │   │
│  │ 2. Multiple sizes - 9, 10, 12, 14, 18, 24 point etc.           │   │
│  │ 3. Styled variants - Bold, Italic, Underline, Outline, Shadow  │   │
│  │ 4. Multiple families - Chicago, Geneva, Monaco, Times, etc.    │   │
│  │ 5. International - accented characters, special symbols        │   │
│  │ 6. WYSIWYG - screen matches printed output                      │   │
│  └─────────────────────────────────────────────────────────────────┘   │
│                                                                         │
│  Susan Kare's Original Mac Fonts (1983-1984):                          │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │ Chicago   - System font, menus, buttons (designed for clarity)  │   │
│  │ Geneva    - Sans-serif, good for documents (like Helvetica)     │   │
│  │ New York  - Serif, book-like (like Times)                       │   │
│  │ Monaco    - Fixed-width, programming (like Courier)             │   │
│  │ Cairo     - Decorative dingbats                                 │   │
│  └─────────────────────────────────────────────────────────────────┘   │
└─────────────────────────────────────────────────────────────────────────┘
```

### The Apple IIGS Font System

The IIGS inherited the Mac's font architecture, adapted for its display hardware:

```
IIGS Font System:
┌─────────────────────────────────────────────────────────────────────────┐
│                      FONT MANAGER ARCHITECTURE                          │
│                                                                         │
│  ┌──────────────┐     ┌───────────────────────────────────────────┐    │
│  │ Application  │     │              Font Files                    │    │
│  │ "12pt Times" │     │  *:System:Fonts:Geneva, Times, etc.       │    │
│  └──────┬───────┘     └───────────────────┬───────────────────────┘    │
│         │                                  │                            │
│         ▼                                  │                            │
│  ┌─────────────────────────────────────────┴──────────────────────┐    │
│  │                      FONT MANAGER ($1B)                        │    │
│  │  ┌────────────────┐  ┌────────────────┐  ┌────────────────┐   │    │
│  │  │  Font ID       │  │   Font Cache   │  │  Scaling       │   │    │
│  │  │  Resolution    │  │   (purged if   │  │  Engine        │   │    │
│  │  │  Family+Size   │  │   memory low)  │  │  (if no match) │   │    │
│  │  │  +Style        │  │                │  │                │   │    │
│  │  └────────────────┘  └────────────────┘  └────────────────┘   │    │
│  └─────────────────────────────────────────────────────────────────┘    │
│                                  │                                      │
│                                  ▼                                      │
│  ┌─────────────────────────────────────────────────────────────────┐    │
│  │                      QUICKDRAW ($04)                             │    │
│  │  DrawText() uses current font's bitmap data for rendering       │    │
│  └─────────────────────────────────────────────────────────────────┘    │
│                                  │                                      │
│                                  ▼                                      │
│  ┌─────────────────────────────────────────────────────────────────┐    │
│  │                   SUPER HI-RES DISPLAY                           │    │
│  │              320×200 or 640×200 pixels, 16 colors               │    │
│  └─────────────────────────────────────────────────────────────────┘    │
└─────────────────────────────────────────────────────────────────────────┘
```

### Font Scaling: A Necessary Compromise

```
The Scaling Problem:
┌─────────────────────────────────────────────────────────────────────────┐
│                        BITMAP VS SCALED FONTS                           │
│                                                                         │
│  Ideal: Hand-tuned bitmap for each size                                │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │  9pt Geneva  →  Hand-drawn at 9pt  →  Crisp, perfect           │   │
│  │ 10pt Geneva  →  Hand-drawn at 10pt →  Crisp, perfect           │   │
│  │ 12pt Geneva  →  Hand-drawn at 12pt →  Crisp, perfect           │   │
│  │ 24pt Geneva  →  Hand-drawn at 24pt →  Crisp, perfect           │   │
│  │                                                                  │   │
│  │ Problem: Each size is ~2-8KB. Full font family = 50-100KB!      │   │
│  │ Memory on IIGS: Often only 256KB-1MB available                  │   │
│  └─────────────────────────────────────────────────────────────────┘   │
│                                                                         │
│  Reality: Scale from nearest available size                             │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │  9pt Geneva   →  Load from disk  →  Crisp                       │   │
│  │ 18pt Geneva   →  Scale 9pt × 2   →  OK (integer scale)         │   │
│  │ 13pt Geneva   →  Scale 9pt × 1.4 →  Fuzzy (fractional scale)   │   │
│  │                                                                  │   │
│  │  "A" at 9pt:       "A" at 18pt (2×):    "A" at 13pt (scaled):  │   │
│  │    ▓▓                ▓▓▓▓                  ▓▓▓                   │   │
│  │  ▓▓  ▓▓            ▓▓▓▓  ▓▓▓▓              ▓▓ ▓▓                │   │
│  │  ▓▓▓▓▓▓            ▓▓▓▓▓▓▓▓▓▓              ▓▓▓▓▓▓  ← jaggies!  │   │
│  │  ▓▓  ▓▓            ▓▓▓▓  ▓▓▓▓              ▓▓  ▓▓               │   │
│  │  ▓▓  ▓▓            ▓▓▓▓  ▓▓▓▓              ▓▓  ▓▓               │   │
│  │                                                                  │   │
│  │  This is why TrueType/PostScript outline fonts were invented    │   │
│  │  (but the IIGS predates widespread adoption of these formats)   │   │
│  └─────────────────────────────────────────────────────────────────┘   │
└─────────────────────────────────────────────────────────────────────────┘
```

## Purpose

The Font Manager provides comprehensive font handling:
- Font loading from disk and installation into memory
- Font family and style management
- Font scaling when exact size unavailable
- Font menu building for applications
- Choose Font dialog for user selection
- Font metrics (height, ascent, descent, leading)

## Architecture

### Font Identification System

```
Font ID: 32-bit Identifier
┌─────────────────────────────────────────────────────────────────────────┐
│                           FONT ID STRUCTURE                             │
│                                                                         │
│  31              16 15       8 7        0                               │
│  ┌────────────────┬──────────┬──────────┐                              │
│  │   Family (16)  │ Size (8) │ Style (8)│                              │
│  └────────────────┴──────────┴──────────┘                              │
│                                                                         │
│  Examples:                                                              │
│  ┌──────────────────────────────────────────────────────────────────┐  │
│  │  Font ID        Family    Size    Style    Description           │  │
│  │  $00010C00      1         12      $00      12pt Geneva Plain     │  │
│  │  $00010C01      1         12      $01      12pt Geneva Bold      │  │
│  │  $00010C02      1         12      $02      12pt Geneva Italic    │  │
│  │  $00010C03      1         12      $03      12pt Geneva Bold+Ital │  │
│  │  $00140900      20        9       $00      9pt Times Plain       │  │
│  │  $FFFE0800      65534     8       $00      8pt Shaston (system)  │  │
│  └──────────────────────────────────────────────────────────────────┘  │
│                                                                         │
│  Style Bits:                                                            │
│  ┌──────────────────────────────────────────────────────────────────┐  │
│  │  Bit 0 ($01): Bold       Bit 4 ($10): Shadow                    │  │
│  │  Bit 1 ($02): Italic     Bit 5 ($20): Superscript               │  │
│  │  Bit 2 ($04): Underline  Bit 6 ($40): Subscript                 │  │
│  │  Bit 3 ($08): Outline    Bit 7:       Reserved                  │  │
│  └──────────────────────────────────────────────────────────────────┘  │
└─────────────────────────────────────────────────────────────────────────┘
```

### Bitmap Font Data Structure

```
FONT Resource Format (rFontFamily type $8001):
┌─────────────────────────────────────────────────────────────────────────┐
│                         FONT RECORD STRUCTURE                           │
│                                                                         │
│  Offset  Size  Name              Description                            │
│  ──────────────────────────────────────────────────────────────────────│
│  $00     2     fontType          Font type flags                        │
│  $02     2     firstChar         First character code (usually $00)     │
│  $04     2     lastChar          Last character code (usually $FF)      │
│  $06     2     widMax            Maximum character width                │
│  $08     2     kernMax           Negative of max kern (0 for no kern)   │
│  $0A     2     nDescent          Negative descent (below baseline)      │
│  $0C     2     fRectWidth        Width of font bitmap rectangle         │
│  $0E     2     fRectHeight       Height of font bitmap rectangle        │
│  $10     2     owTLoc            Offset to offset/width table           │
│  $12     2     ascent            Ascent (baseline to top)               │
│  $14     2     descent           Descent (baseline to bottom)           │
│  $16     2     leading           Recommended line spacing               │
│  $18     2     rowWords          Bytes per row ÷ 2                      │
│  ──────────────────────────────────────────────────────────────────────│
│  $1A     var   bitImage[]        Bitmap data (all glyphs packed)        │
│  ...     var   locTable[]        Location table (char start pixels)     │
│  ...     var   owTable[]         Offset/width table                     │
│                                                                         │
│  Total size = $1A + (rowWords × 2 × fRectHeight) +                     │
│               (lastChar - firstChar + 3) × 4                           │
└─────────────────────────────────────────────────────────────────────────┘

Offset/Width Table Entry:
┌─────────────────────────────────────────────────────────────────────────┐
│  For each character (firstChar to lastChar + 1 "missing" char):        │
│                                                                         │
│  Bits 15-8: Offset - horizontal offset to start drawing glyph          │
│  Bits 7-0:  Width - how far to advance after drawing                   │
│                                                                         │
│  Example for 'W' (wide character):                                      │
│  ┌──────────────────────────────────────────────────────────────────┐  │
│  │  Offset = 0, Width = 14 pixels                                   │  │
│  │  Entry = $000E                                                    │  │
│  └──────────────────────────────────────────────────────────────────┘  │
│                                                                         │
│  Example for 'i' (narrow character with kern):                         │
│  ┌──────────────────────────────────────────────────────────────────┐  │
│  │  Offset = -1 (kern left), Width = 3 pixels                       │  │
│  │  Entry = $FF03                                                    │  │
│  └──────────────────────────────────────────────────────────────────┘  │
└─────────────────────────────────────────────────────────────────────────┘
```

### Bitmap Packing

```
Font Bitmap Layout:
┌─────────────────────────────────────────────────────────────────────────┐
│                      PACKED GLYPH BITMAP                                │
│                                                                         │
│  All glyphs are packed horizontally into a single bitmap:              │
│                                                                         │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │    !  "  #  $  %  &  '  (  )  *  ... A  B  C  D  E  F  ...     │   │
│  │   ▓▓ ▓▓ ▓▓ ▓▓ ▓▓ ▓▓ ▓▓ ▓▓ ▓▓ ▓▓     ▓▓ ▓▓ ▓▓ ▓▓ ▓▓ ▓▓        │   │
│  │   ▓▓ ▓▓ ▓▓ ▓▓ ▓▓ ▓▓ ▓▓ ▓▓ ▓▓ ▓▓     ▓▓ ▓▓ ▓▓ ▓▓ ▓▓ ▓▓        │   │
│  │   ▓▓ ▓▓ ▓▓ ▓▓ ▓▓ ▓▓ ▓▓ ▓▓ ▓▓ ▓▓     ▓▓ ▓▓ ▓▓ ▓▓ ▓▓ ▓▓        │   │
│  │   ...                                ...                        │   │
│  └─────────────────────────────────────────────────────────────────┘   │
│     ↑                                   ↑                              │
│     locTable[' '] = 0                   locTable['A'] = 543            │
│                                                                         │
│  To draw character 'A':                                                 │
│  1. Look up locTable['A'] → pixel offset 543                           │
│  2. Look up locTable['B'] → pixel offset 558                           │
│  3. Character width = 558 - 543 = 15 pixels                            │
│  4. Copy 15 × fRectHeight pixels from bitmap                           │
│  5. Apply offset from owTable['A']                                     │
│  6. Advance pen by width from owTable['A']                             │
└─────────────────────────────────────────────────────────────────────────┘
```

## Entry Points

| Address | Name | Purpose |
|---------|------|---------|
| $E11B00 | FM_DISPATCH | Font Manager dispatch vector |

## Function Reference

### Standard Tool Functions

| Function | Number | Description |
|----------|--------|-------------|
| FMBootInit | $011B | Boot-time initialization |
| FMStartUp | $021B | Start Font Manager |
| FMShutDown | $031B | Shut down Font Manager |
| FMVersion | $041B | Get version number |
| FMReset | $051B | Reset Font Manager |
| FMStatus | $061B | Get Font Manager status |

### FMStartUp ($021B) - Initialize Font Manager

```
Stack Frame (FMStartUp $021B):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Direct Page Address (Word) │ SP+08  │ DP for Font Manager workspace   │
├─────────────────────────────────────────────────────────────────────────┤
│  User ID (Word)             │ SP+06  │ Application's Memory Manager ID │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

Output: A = Error code (0 = success)

Prerequisites: Memory Manager, QuickDraw must be started
```

### Font Loading Functions

#### LoadFont ($091B) - Load Font into Memory

```
Stack Frame (LoadFont $091B):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Result: Font Handle (Long) │ SP+10  │ ◄ OUTPUT: handle to loaded font │
├─────────────────────────────────────────────────────────────────────────┤
│  Font ID (Long)             │ SP+06  │ Family|Size|Style identifier    │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

Behavior:
1. Search font cache for exact match
2. If not found, search font files in *:System:Fonts:
3. If exact size unavailable, find closest size and scale
4. Return handle to font data (purgeable)
```

#### InstallFont ($0E1B) - Install Font for Use

```
Stack Frame (InstallFont $0E1B):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Result: FontStatRec (4)    │ SP+10  │ ◄ OUTPUT: actual font info      │
├─────────────────────────────────────────────────────────────────────────┤
│  Font ID (Long)             │ SP+06  │ Requested font                   │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

FontStatRec Output:
  Word 0: Actual font ID loaded (may differ if substituted)
  Word 1: Font statistics flags
```

### Font Information Functions

#### CountFamilies ($091B) - Count Available Families

```
Stack Frame (CountFamilies $091B):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Result: Count (Word)       │ SP+06  │ ◄ OUTPUT: number of families    │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘
```

#### GetFamInfo ($0B1B) - Get Family Information

```
Stack Frame (GetFamInfo $0B1B):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  FamRec Pointer (Long)      │ SP+08  │ Buffer to receive family info   │
├─────────────────────────────────────────────────────────────────────────┤
│  Index (Word)               │ SP+06  │ Family index (1-based)          │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘
```

#### FMFontMetrics ($121B) - Get Detailed Metrics

```
Stack Frame (FMFontMetrics $121B):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  FontMetricsRec Ptr (Long)  │ SP+06  │ Buffer for metrics              │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

FontMetricsRec Layout:
┌─────────────────────────────────────────────────────────────────────────┐
│  Offset  Size  Name       Description                                   │
├─────────────────────────────────────────────────────────────────────────┤
│  $00     2     fmHeight   Total line height (ascent + descent + lead)  │
│  $02     2     fmAscent   Pixels above baseline                        │
│  $04     2     fmDescent  Pixels below baseline                        │
│  $06     2     fmLeading  Extra space between lines                    │
│  $08     2     fmMaxWidth Maximum character width in pixels            │
└─────────────────────────────────────────────────────────────────────────┘

Visual Explanation:
┌─────────────────────────────────────────────────────────────────────────┐
│                          TEXT METRICS                                   │
│                                                                         │
│                    ┌───────────────────────────┐                       │
│           Leading →│                           │                       │
│                    ├───────────────────────────┤                       │
│                    │    ▓▓▓▓                   │ ←┐                    │
│           Ascent   │   ▓▓  ▓▓                  │  │                    │
│             ↓      │   ▓▓▓▓▓▓▓  ▓▓▓▓▓    ▓▓   │  │ fmAscent          │
│                    │   ▓▓  ▓▓  ▓▓   ▓▓   ▓▓   │  │                    │
│  Baseline ─────────┼───▓▓──▓▓──▓▓───▓▓───▓▓───┤ ←┘                    │
│                    │            ▓▓▓▓▓         │ ←─ fmDescent          │
│                    └───────────────────────────┘                       │
│                                                                         │
│  fmHeight = fmAscent + fmDescent + fmLeading                           │
└─────────────────────────────────────────────────────────────────────────┘
```

### Font Selection Functions

#### ChooseFont ($111B) - Display Font Chooser Dialog

```
Stack Frame (ChooseFont $111B):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Result: Font ID (Long)     │ SP+12  │ ◄ OUTPUT: selected font         │
├─────────────────────────────────────────────────────────────────────────┤
│  Result: Button (Word)      │ SP+10  │ ◄ OUTPUT: 1=OK, 2=Cancel        │
├─────────────────────────────────────────────────────────────────────────┤
│  Current Font ID (Long)     │ SP+06  │ Initially selected font         │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

The dialog displays:
- Font family list (scrollable)
- Style checkboxes (Bold, Italic, Underline, etc.)
- Size entry field
- Sample text preview
- Color selector (if supported)
```

#### FMSetSysFont ($0F1B) - Set System Font

```
Stack Frame (FMSetSysFont $0F1B):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Font ID (Long)             │ SP+06  │ Font for system UI               │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

System font is used for:
- Window titles
- Menu bar and menus
- Dialog button labels
- Default text in controls
```

### Menu Support Functions

#### FixFontMenu ($141B) - Populate Font Menu

```
Stack Frame (FixFontMenu $141B):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Menu ID (Word)             │ SP+08  │ Menu to populate                 │
├─────────────────────────────────────────────────────────────────────────┤
│  Start Item (Word)          │ SP+06  │ First menu item number to use   │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

Behavior:
1. Removes existing font items from menu
2. Adds all available font families alphabetically
3. Each item displays family name in its own font (WYSIWYG menu)
```

## Data Structures

### FamRec (Family Record)

```
Family Record Structure:
┌─────────────────────────────────────────────────────────────────────────┐
│  Offset  Size  Name       Description                                   │
├─────────────────────────────────────────────────────────────────────────┤
│  $00     2     famNum     Family number (0-65535)                      │
│  $02     2     famStyle   Available style flags (OR of valid styles)   │
│  $04     2     famSize    Bitmap of available sizes                    │
│  $06     var   famName    Pascal string (length byte + chars)          │
└─────────────────────────────────────────────────────────────────────────┘

famSize Bitmap:
  Bit 0:  9pt available
  Bit 1:  10pt available
  Bit 2:  12pt available
  Bit 3:  14pt available
  Bit 4:  18pt available
  Bit 5:  24pt available
  Bit 6:  36pt available
  Bit 7:  48pt available
  ...etc
```

### Standard Font Families

| Number | Family Name | Description |
|--------|-------------|-------------|
| $0000 | Chicago | System font (menus, buttons) |
| $0001 | Geneva | Sans-serif, general purpose |
| $0002 | New York | Serif, document text |
| $0003 | Monaco | Fixed-width, programming |
| $0004 | Venice | Script/decorative |
| $0005 | London | Old English/decorative |
| $0006 | Athens | Greek |
| $0007 | San Francisco | Ransom note/decorative |
| $0014 | Times | Serif, publishing |
| $0015 | Helvetica | Sans-serif, professional |
| $0016 | Courier | Fixed-width, typewriter |
| $0017 | Symbol | Greek/math symbols |
| $0018 | Taliesin | Decorative |
| $FFFE | Shaston | 8-point system font |

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0000 | noError | Success |
| $1B01 | fmFontNtFnd | Requested font not found |
| $1B02 | fmNoFontName | Font family name not found |
| $1B03 | fmBadFamNum | Invalid family number |
| $1B04 | fmBadSize | Invalid or unsupported size |
| $1B05 | fmBadParam | Invalid parameter value |
| $1B06 | fmCantLoad | Cannot load font (file error) |

## Source Correlation

### Source Files

| File | Content |
|------|---------|
| `(GS/OS toolbox source)` | Main Font Manager (185KB) |
| `(GS/OS toolbox source)` | Font scaling routines |
| `(GS/OS toolbox source)` | Common routines |
| `(GS/OS toolbox source)` | Equates file |

### Version History

```
From source comments:
- V1.0 11/19/86 Cheryl Ewy
- V1.1 04/09/87 Bennet Marks, Cheryl Ewy
- V2.0 05/14/87 Bennet Marks, Cheryl Ewy
- V3.2 (later ROM revision)
```

## Usage Examples

### Starting Font Manager

```asm
;=============================================================================
; Initialize Font Manager for application use
;=============================================================================
InitFonts:
        ; Start Font Manager
        PushWord MyDirectPage           ; Direct page for FM workspace
        PushWord MyUserID               ; Memory Manager user ID
        _FMStartUp
        bcs @error

        ; Load system font for immediate use
        _LoadSysFont
        bcs @error

        rts

@error: ; Handle initialization error
        rts
```

### Loading and Using a Specific Font

```asm
;=============================================================================
; Load 12-point Geneva Bold and install for drawing
;=============================================================================
UseGenevaFont:
        ; Construct Font ID: Family=1 (Geneva), Size=12, Style=$01 (Bold)
        ; Font ID = $00010C01

        ; Load the font
        pha                             ; Space for result handle
        pha
        PushLong #$00010C01             ; Font ID
        _LoadFont
        pla                             ; Font handle (low)
        sta FontHandle
        pla                             ; Font handle (high)
        sta FontHandle+2
        bcs @error

        ; Install font (makes it current for drawing)
        pha                             ; Space for FontStatRec
        pha
        PushLong #$00010C01             ; Same Font ID
        _InstallFont
        pla                             ; Actual font ID loaded
        sta ActualFontID
        pla                             ; Font stats
        sta FontStats
        bcs @error

        ; Now DrawText will use 12pt Geneva Bold
        ; Get metrics for line spacing calculation
        PushLong #MetricsRec
        _FMFontMetrics

        lda MetricsRec+fmHeight
        sta LineHeight

        rts

@error: rts

FontHandle:     ds 4
ActualFontID:   ds 4
FontStats:      ds 2
MetricsRec:     ds 10                   ; FontMetricsRec
LineHeight:     ds 2
```

### Building a Font Menu

```asm
;=============================================================================
; Add all available fonts to a menu
;=============================================================================
BuildFontMenu:
        ; Assume FontMenuID is already created with divider at item 2

        ; Add fonts starting at item 3
        PushWord #FontMenuID            ; Menu ID
        PushWord #3                     ; Start item number
        _FixFontMenu
        bcs @error

        ; Menu now contains:
        ; 1. Some item
        ; 2. --------
        ; 3. Chicago
        ; 4. Courier
        ; 5. Geneva
        ; 6. Helvetica
        ; ... (alphabetically sorted)

        rts

@error: rts

FontMenuID:     equ 5                   ; Font menu ID
```

### Using Choose Font Dialog

```asm
;=============================================================================
; Let user select a font via standard dialog
;=============================================================================
AskUserForFont:
        ; Show Choose Font dialog with current font pre-selected
        pha                             ; Space for new Font ID
        pha
        pha                             ; Space for button hit
        PushLong CurrentFontID          ; Currently selected font
        _ChooseFont
        pla                             ; Button: 1=OK, 2=Cancel
        sta ButtonHit
        pla                             ; New Font ID (low)
        sta NewFontID
        pla                             ; New Font ID (high)
        sta NewFontID+2
        bcs @error

        ; Check if user clicked OK
        lda ButtonHit
        cmp #1
        bne @cancelled

        ; User selected a new font - install it
        pha
        pha
        PushLong NewFontID
        _InstallFont
        pla
        pla
        bcs @error

        ; Update our current font tracking
        lda NewFontID
        sta CurrentFontID
        lda NewFontID+2
        sta CurrentFontID+2

@cancelled:
        rts

@error: rts

CurrentFontID:  ds 4
NewFontID:      ds 4
ButtonHit:      ds 2
```

### Getting Text Width for Layout

```asm
;=============================================================================
; Calculate pixel width of a string for centering
;=============================================================================
GetTextWidth:
        ; String at TextBuffer, length in TextLen

        ; Get metrics to determine character widths
        ; (Font must already be installed)

        ; Use QuickDraw's TextWidth for actual measurement
        pha                             ; Space for result
        PushLong #TextBuffer            ; String pointer
        PushWord #0                     ; First char offset
        PushWord TextLen                ; Number of chars
        _TextWidth
        pla
        sta StringWidth

        ; Center calculation:
        ; X = (WindowWidth - StringWidth) / 2
        lda WindowWidth
        sec
        sbc StringWidth
        lsr a                           ; Divide by 2
        sta CenterX

        rts

TextBuffer:     ds 256
TextLen:        ds 2
StringWidth:    ds 2
WindowWidth:    ds 2
CenterX:        ds 2
```

## Cross-References

### Calls Made (External)

| Target | Purpose |
|--------|---------|
| Memory Manager ($02) | Font memory allocation, handle management |
| Resource Manager ($1E) | Load FONT resources from font files |
| QuickDraw ($04) | Text rendering, font installation |
| Dialog Manager ($15) | ChooseFont dialog display |
| Menu Manager ($0F) | Font menu population |

### Tools That Use Font Manager

- **QuickDraw ($04)** - All text rendering
- **Window Manager ($0E)** - Window titles
- **Menu Manager ($0F)** - Menu text
- **TextEdit ($22)** - Text editing with font support
- **All applications with text** - Documents, dialogs, etc.

---
*Documentation Version: 2.0*
*Last Updated: 2026-01-26*
