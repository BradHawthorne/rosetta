# GS Resource Types

## Overview

This document defines the globally-registered resource type numbers used by the Apple IIgs Resource Manager (Tool #30). Resources are named, typed data blocks stored in resource forks of files, loaded on demand by applications and the system.

## Document Purpose

Resource types identify the format and purpose of data stored in resource files. This registry ensures that:
- Different developers don't accidentally use the same type numbers
- Tools and applications can correctly interpret resource data
- System-wide resources (like icons, sounds, fonts) are consistently typed

## Document Format

Entries follow this pattern:
```
XXXX = rTypeName    description
```

Where:
- `XXXX` = Hexadecimal resource type number
- `rTypeName` = The constant name used in source code

## Type Number Ranges

| Range | Allocation |
|-------|------------|
| $0000 | Illegal (reserved) |
| $0001-$7FFF | Application-defined (local scope) |
| $8000-$BFFF | Apple Engineering (global scope) |
| $C000-$CFFF | Apple DTS (third-party registration) |
| $D000-$D7FF | The Foundation (Marc Wolfgram) |
| $D800-$DFFF | A2PRO allocation |
| $E000-$FFFF | Reserved for future allocation |

## Apple Engineering Types ($8000-$BFFF)

### UI Resources
| Type | Name | Description |
|------|------|-------------|
| $8001 | rIcon | 32x32 pixel icon image and mask |
| $8002 | rPicture | QuickDraw II Picture (recorded drawing commands) |
| $8003 | rControlList | List of control template resource IDs |
| $8004 | rControlTemplate | Single control definition |
| $8008 | rMenuBar | Complete menu bar definition |
| $8009 | rMenu | Single menu definition |
| $800A | rMenuItem | Single menu item definition |
| $800E | rWindParam1 | Window parameter record (format 1) |
| $800F | rWindParam2 | Window parameter record (format 2) |
| $8010 | rWindColor | Window color table |

### String Resources
| Type | Name | Description |
|------|------|-------------|
| $8006 | rPString | Pascal string (length byte + chars) |
| $8007 | rStringList | List of Pascal strings |
| $801D | rCString | C-format string (null-terminated) |
| $8015 | rAlertString | Alert dialog text with control codes |
| $8016 | rText | Raw text (no formatting) |
| $8020 | rErrorString | Error code to message mapping |
| $8022 | rWString | Word string (16-bit length prefix) |

### Control Resources
| Type | Name | Description |
|------|------|-------------|
| $800B | rTextForLETextBox2 | Text content for TextBox2 controls |
| $800C | rCtlDefProc | Custom Control Definition Procedure (CDEF) |
| $800D | rCtlColorTbl | Control color table |
| $801C | rListRef | List control data reference |

### Text Edit Resources
| Type | Name | Description |
|------|------|-------------|
| $8011 | rTextBlock | Styled text character data |
| $8012 | rStyleBlock | Text style run information |
| $8025 | rTERuler | TextEdit ruler (margins, tabs, justification) |

### System Resources
| Type | Name | Description |
|------|------|-------------|
| $8013 | rToolStartup | Tool startup record (required tools list) |
| $8014 | rResName | Resource name record |
| $8017 | rCodeResource | Generic executable code |
| $8018 | rCDEVCode | Control Panel Device code |
| $8019 | rCDEVFlags | CDev configuration flags |
| $801B | rFileType | File type to icon/name mapping |
| $8021 | rKTransTable | Keyboard translation table |
| $8027 | rCursor | Custom mouse cursor (16x16 + mask) |

### Application Resources
| Type | Name | Description |
|------|------|-------------|
| $801A | rTwoRects | Source/destination rectangle pair |
| $8024 | rSoundSample | Digitized audio sample |
| $8026 | rFSequence | Font sequence |
| $8028 | rItemStruct | Dialog item structure |
| $8029 | rVersion | Version information |
| $802A | rComment | File comment text |
| $802B | rBundle | File type to icon mapping (like Mac BNDL) |
| $802C | rFinderPath | GS/OS pathname |
| $802D | rPaletteWindow | Floating tool palette definition |
| $802E | rTaggedStrings | Key-value string pairs |
| $802F | rPatternList | Collection of 8x8 fill patterns |

### HyperCard IIgs Extensions
| Type | Name | Description |
|------|------|-------------|
| $801E | rXCMD | External Command (extends HyperTalk) |
| $801F | rXFCN | External Function (extends HyperTalk) |
| $8102 | (unnamed) | Internal HyperCard IIgs use |

## Apple DTS Types ($C000-$CFFF)

| Type | Name | Description |
|------|------|-------------|
| $C001 | rRectList | Array of rectangles |
| $C002 | rPrintRecord | Saved print configuration |
| $C003 | rFont | Bitmap or outline font |

## Teach File Types ($7xxx)

Within Teach (Apple's simple word processor) documents:
- $7001 = Window position and size
- $7100-$7FFF = Available for third-party Teach extensions

Third-party extensions should use resource names (rResName, type $8014) to ensure the resource belongs to them before interpreting it.

## Historical Context

- **Author**: Dave Lyons (Apple Computer, Inc.)
- **Created**: October 21, 1992 (from System 6.0 Interface files)
- **Modifications**:
  - March 6, 1993: Added $8102
  - March 30, 1995: Allocated $D800-$DFFF for A2PRO

- **Third-Party Allocations**:
  - The Foundation (Marc Wolfgram): $D000-$D7FF
  - A2PRO (Tim Tobin / Lunatic Bruce E'Sex): $D800-$DFFF

The Foundation was a planned application framework for the Apple IIgs, similar to MacApp, that defined its own resource types for UI elements.

## Cross-References

- **GSToolbox/Tool030/**: Resource Manager implementation
- **GSToolbox/Tool004/**: QuickDraw (rPicture, rCursor)
- **GSToolbox/Tool021/**: Dialog Manager (rAlertString, rItemStruct)
- **GSToolbox/Tool015/**: Menu Manager (rMenuBar, rMenu, rMenuItem)
- **GSToolbox/Tool014/**: Window Manager (rWindParam1, rWindParam2)
- **GSToolbox/Tool034/**: TextEdit (rTextBlock, rStyleBlock)
- **GSToolbox/Tool023/**: Sound Manager (rSoundSample)
- **GSToolbox/Tool027/**: Font Manager (rFont, rFSequence)
- **A.U.G/ControlPanel/**: CDev framework (rCDEVCode, rCDEVFlags)
- **A.U.G/Finder/**: Icon handling (rIcon, rBundle, rFileType)

## Usage Notes

1. **Application-Defined Types**: Use types $0001-$7FFF freely within your application's resource files. These are only meaningful in your application's context.

2. **Global Type Registration**: If you need a globally-unique type (for system-wide data exchange), contact Apple DTS or use the A2PRO-allocated ranges.

3. **Resource Compilation**: Resources are compiled from .r/.rez source files using RezIIGS. The type number determines how the compiler interprets the data.

4. **Sound Resources**: rSoundSample ($8024) contains 8-bit unsigned PCM data played through the Ensoniq ES5503 DOC chip.

5. **Version Resources**: rVersion ($8029) is displayed in the Finder's Get Info window.

## Technical Notes

- Resource type 0 is explicitly invalid
- Resources are stored in the resource fork, separate from data fork content
- The Resource Manager is Tool #30
- Types $8000+ are "globally defined" and should not be reused for different purposes
- HyperCard XCMDs/XFCNs are analogous to Macintosh HyperCard extensions
