# GS Message Type List

## Overview

This document defines the statically-assigned Message Center message types used for persistent inter-process communication on the Apple IIgs. The Message Center is a GS/OS facility that allows applications and system components to exchange data through numbered message "slots."

## Document Purpose

Unlike SendRequest (which is synchronous), the Message Center provides:
- **Persistent storage**: Messages remain until explicitly consumed
- **Named messages**: MessageByName allocates types dynamically from unique strings
- **Data exchange**: Large data blocks can be passed between components
- **Launch parameters**: Finder passes open/print file lists through messages

## Document Format

Entries follow this pattern:
```
XXXX = description
```

Where:
- `XXXX` = Hexadecimal message type number
- Static types are $0001-$7FFF
- Dynamic types (from MessageByName) are $8000-$FFFF

## Static Message Types

### Finder Messages ($0001, $0011)
| Type | Description |
|------|-------------|
| $0001 | Pascal-string pathnames to open or print (System 5.0) |
| $0011 | GS/OS string pathnames to open or print (System 6.0) |

When the user double-clicks a document, the Finder:
1. Creates a message with the file path(s)
2. Launches the appropriate application
3. The application reads the message at startup

**Format**:
- $0001: Flag word + count word + array of Pascal-string paths
- $0011: GS/OS class-1 strings (length word + characters, no null terminator)

Applications should check for $0011 first, then fall back to $0001 for System 5.0 compatibility.

### Window Manager ($0002)
| Type | Description |
|------|-------------|
| $0002 | Desktop pattern/picture (System 5.0) |

Contains the desktop pattern or picture used by the Window Manager to draw the desktop background. Can be a simple 8x8 pattern or a full QuickDraw II picture.

Written by the General control panel; read by the Window Manager.

### Finder Window State ($0003)
| Type | Description |
|------|-------------|
| $0003 | Finder front-window message |

Contains information about the Finder's current front window, including path and view settings. Used by Finder extensions.

### Reserved/Internal ($0004-$0007)
| Type | Description |
|------|-------------|
| $0004 | Reserved for Menu Manager (broken - do not use) |
| $0005 | CDA toolbox vector chaining (Scrambler, etc.) |
| $0006 | Event Manager default mouse position (6.0) |
| $0007 | SetStart utility (Greg Branche) |

**$0004 Warning**: The Menu Manager's fall-down menu tracking code had a bug that made this message type unreliable. Never used in practice.

### QuickDraw ($0023)
| Type | Description |
|------|-------------|
| $0023 | FastFont handle (first 2 bytes are signature) |

Contains a handle to pre-compiled font rendering data. QuickDraw uses this to cache frequently-used font metrics and bitmaps. The 2-byte signature detects stale cache data.

### Video Overlay ($0024)
| Type | Description |
|------|-------------|
| $0024 | Video Overlay toolset (decimal 36) |

Used by the Video Overlay toolset for video digitizer and genlock hardware configuration.

### AppleShare Control Panel ($0044, $0046)
| Type | Description |
|------|-------------|
| $0044 | MySrvrMessID - selected file server |
| $0046 | MyVolMessID - auto-mount volume list |

The AppleShare control panel stores file server preferences and auto-mount lists in these messages.

### Network Boot ($0088)
| Type | Description |
|------|-------------|
| $0088 | Network boot configuration (AppleShare server boot) |

Used when the IIgs boots from an AppleShare server. Contains boot volume and server configuration. Network boot was common in school and lab environments.

## Dynamic Message Types ($8000+)

**MessageByName** dynamically allocates message types from $8000-$FFFF based on unique Pascal-string names:

```
MessageByName("\pMyCompany.MyApp.prefs")
```

- The name is hashed to a type in $8000-$FFFF
- The allocation is consistent within a boot session
- Multiple callers with the same name get the same type
- **NEVER use a static type in this range**

### Known Violations
| Type | User | Description |
|------|------|-------------|
| $B002 | Memory Manager | RAM-based MM loader (obsolete, internal) |
| $B0B0 | Claris AWGS | Used by AppleWorks GS |

$B0B0 was used by Claris for AppleWorks GS inter-module communication (word processor, spreadsheet, database, etc.). This used a static type in the dynamic range, contrary to the MessageByName convention.

## Historical Context

The static Message Center type assignments were originally documented by Apple engineer Dave Lyons, beginning in 1991, with later additions (Event Manager mouse position, the $0011 GS/OS-string variant, and the $B002 internal entry) through 1992.

## Related GS/OS Facilities

- **Message Center**: MessageCenter call ($0115), MessageByName
- **Window Manager** (Tool $14): reads the desktop pattern message ($0002)
- **Event Manager** (Tool $06): default mouse position ($0006)
- **QuickDraw** (Tool $04) / **Font Manager** (Tool $27): FastFont cache ($0023)
- **Finder**: document launch (writes $0001, $0011)
- **AppleShare control panel**: server/volume preferences ($0044, $0046)

## Usage Notes

1. **Third-Party Convention**: Always use MessageByName instead of static types in the $8000+ range. Use unique company/product name strings.

2. **System 5.0 vs 6.0**: For open/print file lists, check for message $0011 (GS/OS strings) first, then fall back to $0001 (Pascal strings) for older systems.

3. **Updating This File**: If you need a static message type, record it here so other developers know what you're using.

4. **CDA Coordination**: CDAs that hook toolbox vectors can use message $0005 to coordinate their patches and prevent conflicts.

5. **Desktop Pattern**: The General control panel writes message $0002 when the user changes the desktop pattern. The Window Manager reads it to update the display.

## Technical Notes

- MessageCenter is GS/OS call $0115
- MessageByName provides namespace safety through unique naming
- Messages persist until explicitly deleted or consumed
- Static types $0001-$7FFF are for Apple and documented third-party use
- Dynamic types $8000-$FFFF should only be allocated via MessageByName
- The hash algorithm ensures consistent allocation within a boot session
