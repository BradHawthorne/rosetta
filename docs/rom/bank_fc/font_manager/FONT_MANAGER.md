# Font Manager - Bank $FC Technical Reference

| Property | Value |
|----------|-------|
| Component | Font Manager - Bank $FC Technical Reference |
| Tool Number | $1B |
| Address Range | $FC8800 - $FCA7FF |
| Size | 8,192 bytes |
| ROM Versions | ROM 01/03/04 compatible |
| Source Files | `GSToolbox/FontMgr/fm.asm` |


Source: `GSToolbox/FontMgr/fm.asm`
ROM Address: $FCA000 - $FCAFFF (4KB)
Tool Number: $1B
Version: ROM 01/03/04 compatible

## Overview

The Font Manager provides access to bitmap fonts for text rendering, managing font loading, caching, and metric calculations for QuickDraw text operations.

**Key Capabilities:**
- Bitmap font loading and caching
- Font family and style management
- Character width and metrics queries
- Font substitution for missing styles
- Integration with QuickDraw text primitives

## Historical Context: Bitmap Fonts in 1986

### Before TrueType: The Bitmap Era

In 1986, fonts were stored as pixel patterns at specific sizes:

```
Vector Font (TrueType, 1991):       Bitmap Font (1986):
┌───────────────────────────┐      ┌───────────────────────────┐
│ Mathematical outlines     │      │ Pre-rendered pixels       │
│ Scale to any size         │      │ Fixed sizes (9,10,12,14)  │
│ Always sharp              │      │ Scaled = jagged           │
│ Compute-intensive         │      │ Fast rendering            │
└───────────────────────────┘      └───────────────────────────┘

"A" at 12pt, 24pt, 48pt:           "A" at 12pt, 24pt, 48pt:
 A   A   A   (smooth)               A   A▄▄  ▄▄▄▄ (pixelated)
                                         ▀▀  at large sizes
```

### Font Resource Structure

Fonts are stored as resources with bitmap data:

```
FONT Resource:
┌────────────────────────────────────────────────────────────┐
│ Header                                                      │
│   Type (proportional/fixed)                                │
│   First/Last character codes                               │
│   Max width, height, ascent, descent                       │
├────────────────────────────────────────────────────────────┤
│ Width Table (1 word per character)                         │
│   Width of each character in pixels                        │
├────────────────────────────────────────────────────────────┤
│ Offset Table (1 word per character)                        │
│   Bit offset into bitmap for each character                │
├────────────────────────────────────────────────────────────┤
│ Bitmap Data                                                 │
│   Packed bits for all character images                     │
└────────────────────────────────────────────────────────────┘
```

## Font Identification

### Font Family ID

Fonts are identified by a 16-bit family ID:

| ID | Family Name | Type |
|----|-------------|------|
| $0000 | Chicago | System |
| $0001 | New York | Serif |
| $0002 | Geneva | Sans-serif |
| $0003 | Monaco | Monospace |
| $0004 | Venice | Decorative |
| $0005 | London | Old English |
| $0006 | Athens | Greek |
| $0007 | San Francisco | Decorative |
| $0014 | Times | Serif |
| $0015 | Helvetica | Sans-serif |
| $0016 | Courier | Monospace |
| $0017 | Symbol | Symbol |

### Font Style Flags

| Bit | Style | Description |
|-----|-------|-------------|
| 0 | Bold | Heavier weight |
| 1 | Italic | Slanted |
| 2 | Underline | Underlined |
| 3 | Outline | Outlined characters |
| 4 | Shadow | Drop shadow |
| 5 | Condensed | Narrower |
| 6 | Extended | Wider |

## Font Record Structure

Each loaded font has a Font Record:

```
Offset  Size  Name         Description
------  ----  -----------  --------------------------------
$00     2     fontType     Font type (bitmap/outline)
$02     2     firstChar    ASCII of first character
$04     2     lastChar     ASCII of last character
$06     2     widMax       Maximum character width
$08     2     kernMax      Maximum kern adjustment
$0A     2     nDescent     Negative descent (below baseline)
$0C     2     fRectWidth   Font rect width
$0E     2     fRectHeight  Font rect height
$10     2     owTLoc       Offset to width table
$12     2     ascent       Height above baseline
$14     2     descent      Depth below baseline
$16     2     leading      Inter-line spacing
$18     2     rowWords     Row width in words
$1A     ...   widthTable   Width/offset table
```

## API Reference

### Initialization

#### FMBootInit ($011B) - ROM-only
Initialize Font Manager during cold boot.
**Never call from applications.**

#### FMStartUp ($021B)
Initialize Font Manager for application use.
```
Input:  Stack - User ID (word)
               Direct page address (word)
Output: A = error code
```

#### FMShutDown ($031B)
Release Font Manager resources.
```
Input:  None
Output: A = error code
```

### Font Loading

#### InstallFont ($091B)
Install a font from resource or memory.
```
Input:  Stack - Font family ID (word)
               Font resource handle (long)
Output: A = error code
```

#### SetFontFamily ($0A1B)
Set the current font family for drawing.
```
Input:  Stack - Font family ID (word)
Output: A = error code
```

#### GetFontFamily ($0B1B)
Get current font family ID.
```
Input:  Stack - Space for result (word)
Output: Stack - Family ID (word)
```

#### SetFontSize ($0C1B)
Set font size for drawing.
```
Input:  Stack - Point size (word)
Output: A = error code
```

#### GetFontSize ($0D1B)
Get current font size.
```
Input:  Stack - Space for result (word)
Output: Stack - Point size (word)
```

#### SetFontStyle ($0E1B)
Set font style flags.
```
Input:  Stack - Style flags (word)
Output: A = error code
```

#### GetFontStyle ($0F1B)
Get current font style.
```
Input:  Stack - Space for result (word)
Output: Stack - Style flags (word)
```

### Font Information

#### GetFontInfo ($101B)
Get metrics for current font.
```
Input:  Stack - FontInfo record pointer (long)
Output: A = error code

FontInfo structure:
  +$00: ascent (word)
  +$02: descent (word)
  +$04: widMax (word)
  +$06: leading (word)
```

#### CharWidth ($111B)
Get width of a single character.
```
Input:  Stack - Character (word)
               Space for result (word)
Output: Stack - Width in pixels (word)
```

#### StringWidth ($121B)
Get width of a string.
```
Input:  Stack - String pointer (long, Pascal string)
               Space for result (word)
Output: Stack - Width in pixels (word)
```

### Font Enumeration

#### CountFamilies ($131B)
Get number of installed font families.
```
Input:  Stack - Space for result (word)
Output: Stack - Count (word)
```

#### GetFamilyList ($141B)
Get list of installed family IDs.
```
Input:  Stack - Buffer pointer (long)
               Buffer size (word)
Output: A = error code
```

#### GetFamilyName ($151B)
Get name of font family.
```
Input:  Stack - Family ID (word)
               Buffer pointer (long)
Output: A = error code
```

## Font Cache

The Font Manager caches recently used fonts in memory:

```
┌────────────────────────────────────────────────────────────┐
│                    Font Cache                               │
├────────────────────────────────────────────────────────────┤
│ Entry 1: Geneva 12pt Plain      (most recent)              │
│ Entry 2: Monaco 9pt Plain                                  │
│ Entry 3: Geneva 12pt Bold                                  │
│ Entry 4: Times 14pt Italic      (least recent - may purge) │
└────────────────────────────────────────────────────────────┘

When cache is full:
1. Purge least-recently-used entry
2. Load requested font from resource
3. Add to cache as most-recent
```

## Style Derivation

If a styled variant isn't available, the Font Manager derives it:

```
Bold:    Overdraw shifted 1 pixel right
         █ → ██

Italic:  Shear by shifting rows
         ██     ██
         ██  → ██
         ██   ██

Outline: XOR with shifted copies
         ██   ┌──┐
         ██ → │  │
              └──┘

Shadow:  Offset copy behind
         ██   ██
         ██ → ██░░
             ░░
```

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $1B01 | fmFontNotFound | Requested font not installed |
| $1B02 | fmNoRoom | Font cache full |
| $1B03 | fmBadFontID | Invalid font family ID |
| $1B04 | fmBadSize | Invalid font size |

## Historical Notes

The Font Manager design reflects 1986 constraints:

1. **Bitmap Only**: Outline fonts came later (TrueType, 1991)
2. **Size-Specific**: Each size required separate bitmap data
3. **Style Derivation**: Algorithmic styles saved memory but looked poor
4. **Cache Management**: Essential due to limited RAM
5. **QuickDraw Integration**: Fonts rendered via QuickDraw text primitives