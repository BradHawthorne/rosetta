# GS Scrap Types

## Overview

This document defines the globally-registered scrap type numbers used by the Apple IIgs Scrap Manager (Tool #16). Scrap types identify the format of data on the system clipboard, allowing applications to exchange data in multiple representations.

## Document Purpose

The Scrap Manager enables:
- Cut, copy, and paste between applications
- Multiple data format representations on the clipboard
- Format negotiation (applications paste the richest format they understand)
- Data exchange standardization across the platform

## Document Format

Entries follow this pattern:
```
XXXX = scrapName (description)
```

Where:
- `XXXX` = Hexadecimal scrap type number
- `scrapName` = The constant name used in source code

## Standard Scrap Types

### Core Types ($0000-$00FF)
| Type | Name | Description |
|------|------|-------------|
| $0000 | textScrap | Raw ASCII text (no formatting) |
| $0001 | picScrap | QuickDraw II Picture |
| $0002 | sampledSoundScrap | Digitized audio (rSoundSample format) |
| $0064 | teStyleScrap | TextEdit styled text run information |

**textScrap ($0000)**: The most universal format. All applications should support pasting plain text. Line endings are CR (carriage return, $0D).

**picScrap ($0001)**: A recorded sequence of QuickDraw II drawing commands (like Mac PICT). Created by OpenPicture/ClosePicture calls.

**sampledSoundScrap ($0002)**: 8-bit unsigned PCM audio data with header containing sample rate, length, and encoding. Played through the Ensoniq ES5503 DOC chip.

**teStyleScrap ($0064)**: Paired with textScrap for rich text transfer. Contains font, size, style, and color attributes. Applications that don't understand styles can still paste the plain text.

### HyperCard IIgs Types ($16xx)
| Type | Name | Description |
|------|------|-------------|
| $1601 | otherScrap | General-purpose stack objects |
| $1602 | buttonScrap | HyperCard button object |
| $1603 | fieldScrap | HyperCard text field object |
| $1604 | cardScrap | Entire HyperCard card |
| $1605 | cardPicScrap | Card-layer graphics (paint) |
| $1606 | bkgndScrap | HyperCard background |
| $1607 | bkgndPicScrap | Background-layer graphics (paint) |

HyperCard IIgs uses separate card and background paint layers. Objects can be copied between cards, backgrounds, and stacks.

### Icon and Graphics Types
| Type | Name | Description |
|------|------|-------------|
| $4945 | iconScrap | Icon image and mask (rIcon format) |
| $8001 | maskScrap | Icon mask ("rIcon" in HyperCard) |
| $8002 | colorTableScrap | SHR color palette ("colorSetScrap") |
| $8003 | resourceRefScrap | Reference to a resource (type + ID) |

**iconScrap ($4945)**: ASCII "IE" - possibly mnemonic for "Icon Editor."

**colorTableScrap ($8002)**: A color palette for the Super Hi-Res display. The IIgs supports 16 palettes of 16 colors each from a master palette of 4096 colors (12-bit RGB).

### String Types
| Type | Name | Description |
|------|------|-------------|
| $8006 | rPString | Pascal-format string (HyperCard IIgs) |

Note: This type number matches the rPString resource type.

## Third-Party Allocations

| Range | Allocation |
|-------|------------|
| $7000-$7FFF | A2PRO (Tim Tobin / Lunatic Bruce E'Sex) |

Individual assignments within the A2PRO range were tracked by the A2PRO group on GEnie.

## Historical Context

- **Author**: Dave Lyons (Apple Computer, Inc.)
- **Created**: December 14, 1992 (from System 6.0 Interface files)
- **Modifications**:
  - March 6, 1993: Added more HyperCard IIgs 1.1 types
  - March 30, 1995: Allocated $7000-$7FFF for A2PRO

**References**:
- Apple IIgs Toolbox Reference Volume 2
- Scrap.h
- GS Technical Note #99, Supplemental Scrap Types
- HyperCard IIgs 1.1 source code

## Cross-References

- **GSToolbox/Tool016/**: Scrap Manager implementation
- **GSToolbox/Tool004/**: QuickDraw (picScrap creation)
- **GSToolbox/Tool034/**: TextEdit (textScrap, teStyleScrap)
- **GSToolbox/Tool023/**: Sound Manager (sampledSoundScrap)
- **GSToolbox/Tool030/**: Resource Manager (resourceRefScrap)
- **A.U.G/Finder/**: Icon copy/paste (iconScrap)

## Usage Notes

1. **Multiple Formats**: When copying, put data on the clipboard in multiple formats (e.g., both textScrap and teStyleScrap for styled text). Applications paste the richest format they support.

2. **Rich Text**: Always include textScrap alongside teStyleScrap. This ensures plain-text-only applications can still paste the content.

3. **Sound Data Format**: sampledSoundScrap uses the rSoundSample resource format:
   - Header: sample rate, length, encoding, loop points
   - Data: 8-bit unsigned PCM samples
   - Playback: Ensoniq ES5503 DOC wavetable synthesizer

4. **HyperCard Objects**: When copying HyperCard objects, include the object's script, properties, and position data.

5. **A2PRO Registration**: For globally-unique scrap types, third-party developers used the A2PRO-allocated range ($7000-$7FFF).

## Technical Notes

- The Scrap Manager is Tool #16
- Key calls: ZeroScrap, PutScrap, GetScrap, GetScrapCount
- textScrap uses CR ($0D) line endings (Apple convention)
- picScrap is analogous to Macintosh PICT format
- The SHR display supports 16 palettes x 16 colors = 256 total color slots
- Palette colors are selected from 4096 possible (4 bits each R, G, B)
- Resource references (resourceRefScrap) allow clipboard operations without copying large data blocks
