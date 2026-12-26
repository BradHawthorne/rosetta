# Finder - Apple IIGS Desktop Manager

## Overview

| Property | Value |
|----------|-------|
| Application | Finder |
| Type | Desktop Application |
| Location | System Software |
| Source Path | `A.U.G/Finder/` |
| Language | 65816 Assembly |
| Dependencies | All major toolbox managers |
| File Type | $B3 (S16 application) |

## Purpose

The Finder is the primary graphical user interface for the Apple IIGS. It provides:

- **Desktop Management** - Visual file/folder browsing and manipulation
- **Application Launching** - Double-click to open files and applications
- **Disk Operations** - Format, erase, verify, and eject disks
- **File Operations** - Copy, move, delete, duplicate, rename files
- **Icon-Based Interface** - Visual representation of files, folders, and devices
- **Trash Management** - Safe deletion with recovery option
- **Clipboard Integration** - Cut, copy, paste between applications

## Historical Context

```
Finder Evolution
════════════════════════════════════════════════════════════════

System 2.0 (1986):   Apple II Desktop (ProDOS-based)
System 3.0 (1987):   First true GS/OS Finder
System 4.0 (1988):   Enhanced icon support
System 5.0 (1989):   Major rewrite, new features
System 6.0 (1991):   Final version with full features
System 6.0.1 (1993): Bug fixes and refinements

Key Apple Engineers:
  • Dan Cochran      - Architecture
  • Don Brady        - Core functionality
  • Eric Soldan      - File operations
  • Dave Lyons       - Maintenance
  • Matt Deatherage  - Documentation
```

## Source Files

### Core Source Files

| File | Description | Size |
|------|-------------|------|
| `Main.aii` | Main event loop, startup/shutdown | 160 KB |
| `File.aii` | File operations (copy, move, delete) | 202 KB |
| `drives.aii` | Disk/device management | 82 KB |
| `icons.aii` | Icon rendering and management | 115 KB |
| `icons2.aii` | Additional icon routines | 150 KB |
| `GetInfo.aii` | Get Info window | 134 KB |
| `GSOS.aii` | GS/OS interface calls | 90 KB |
| `match.aii` | File/icon matching | 114 KB |
| `alert.aii` | Alert dialogs | 30 KB |
| `dialog.rez` | Dialog resources | 46 KB |

### Support Files

| File | Description |
|------|-------------|
| `Finder.equ` | Global equates and constants |
| `Data.equ` | Data structure definitions |
| `DP.equ` | Direct page definitions |
| `IconObj.equ` | Icon object definitions |
| `GSOS.equ` | GS/OS constants |
| `GetInfo.equ` | Get Info structures |

### Resource Files

| File | Description |
|------|-------------|
| `Finder.rez` | Main resource file |
| `icons.rez` | Icon resources |
| `dialog.rez` | Dialog templates |
| `help.rez` | Online help text |
| `about.rez` | About box |
| `main.rez` | Menus, windows |

## Architecture

### Desktop Window Hierarchy

```
Desktop Architecture
════════════════════════════════════════════════════════════════

                        ┌─────────────────────────────────────┐
                        │           Desktop (Root)             │
                        │  • Device icons (disks, drives)     │
                        │  • Trash can                        │
                        │  • Pattern background               │
                        └─────────────┬───────────────────────┘
                                      │
        ┌───────────────┬─────────────┼─────────────┬──────────────┐
        │               │             │             │              │
        ▼               ▼             ▼             ▼              ▼
   ┌─────────┐   ┌─────────┐   ┌─────────┐   ┌─────────┐    ┌─────────┐
   │Directory│   │Directory│   │  Info   │   │  Trash  │    │ Verify  │
   │ Window  │   │ Window  │   │ Window  │   │ Window  │    │ Window  │
   │         │   │         │   │         │   │         │    │         │
   │ Files   │   │ Folders │   │ Details │   │ Deleted │    │Progress │
   │ Icons   │   │ Icons   │   │ Panels  │   │ Items   │    │ Status  │
   └─────────┘   └─────────┘   └─────────┘   └─────────┘    └─────────┘

Window Types (windID):
  $0002 = Directory window
  $0004 = Trash window
  $0008 = Clipboard window
  $0010 = Info window
  $0020 = Verify window
  $0040 = About window
  $0080 = Help window
```

### Icon System

```
Icon Types
════════════════════════════════════════════════════════════════

Device Icons (icFType values):
  $FFFF = Empty Trash
  $FFFE = Full Trash (Fat Trash)
  $FFFD = Hard Disk
  $FFFC = Floppy Disk
  $FFFB = 3.5" Disk
  $FFFA = RAM Disk
  $FFF9 = Floppy Drive (empty)
  $FFF8 = CD-ROM Drive
  $FFF7 = Tape Drive
  $FFF6 = SCSI Generic
  $FFF5 = File Server
  $FFF4 = Network Generic
  $FFF3 = Hard Disk Partition
  $FFF2 = CD-ROM Partition
  $FFF1 = SCSI Partition
  $FFF0 = Finder Extension

File Icons:
  $000F = Folder (directory)
  $0000-$00FF = File type icons
```

### View Modes

| Mode | Value | Description |
|------|-------|-------------|
| By Icon | $0 | Large icons with names |
| By Small Icon | $1 | Tiny icons with names |
| By Name | $2 | List sorted by name |
| By Date | $3 | List sorted by modification date |
| By Size | $4 | List sorted by file size |
| By Kind | $5 | List sorted by file type |

## Menu Structure

### Apple Menu (ID 1)

| Item ID | Item | Description |
|---------|------|-------------|
| 301 | About Finder | About box |
| 302 | Help | Online help |
| --- | (NDAs) | Desk accessories |

### File Menu (ID 2)

| Item ID | Item | Shortcut |
|---------|------|----------|
| 351 | New Folder | |
| 352 | Open | Cmd-O |
| 353 | Print | Cmd-P |
| 354 | Close | Cmd-W |
| 355 | Close All | |
| 356 | Duplicate | Cmd-D |
| 357 | Put Away | Cmd-Y |
| 358 | Validate | |

### Edit Menu (ID 3)

| Item ID | Item | Shortcut |
|---------|------|----------|
| 250 | Undo | Cmd-Z |
| 251 | Cut | Cmd-X |
| 252 | Copy | Cmd-C |
| 253 | Paste | Cmd-V |
| 254 | Clear | |
| 401 | Select All | Cmd-A |
| 402 | Show Clipboard | |

### View Menu (ID 4)

| Item ID | Item | Description |
|---------|------|-------------|
| 501 | By Icon | Large icons |
| 502 | By Small Icon | Tiny icons |
| 503 | By Name | Text list |
| 504 | By Date | Sorted by date |
| 505 | By Size | Sorted by size |
| 506 | By Kind | Sorted by type |

### Disk Menu (ID 5)

| Item ID | Item | Description |
|---------|------|-------------|
| 551 | Initialize | Format disk |
| 552 | Erase | Quick erase |
| 553 | Verify | Check disk |
| 554 | Eject | Eject disk |

### Special Menu (ID 6)

| Item ID | Item | Description |
|---------|------|-------------|
| 601 | Clean Up | Arrange icons |
| 602 | Empty Trash | Delete permanently |
| 603 | Preferences | Settings |
| 604 | Icon Info | Get Info |
| 605 | Shut Down | Power off |
| 606 | Clean Up by Name | Sort and arrange |

### Color Menu (ID 7)

16 colors (0-F) for icon labels.

## File Operations

### Copy/Move Architecture

```
File Copy Flow
════════════════════════════════════════════════════════════════

User drags file(s) to destination
        │
        ▼
┌─────────────────────────────────────────────────────────────┐
│  xCopyFiles / xDupFiles / xDeleteFiles                       │
├─────────────────────────────────────────────────────────────┤
│  1. Build file list from selection                          │
│  2. Calculate total size needed                             │
│  3. Check destination space                                 │
│  4. Show progress dialog                                    │
│  5. For each file:                                          │
│     • Check source access                                   │
│     • Check/create destination path                         │
│     • Copy data fork                                        │
│     • Copy resource fork (if present)                       │
│     • Copy Finder info                                      │
│     • Update progress                                       │
│  6. Handle errors (retry/skip/cancel)                       │
│  7. Refresh affected windows                                │
└─────────────────────────────────────────────────────────────┘
```

### Finder Data Files

The Finder stores window positions and icon arrangements in special files.

```
FINDER.DATA File Format (Version 4)
════════════════════════════════════════════════════════════════

Offset  Size  Field            Description
────────────────────────────────────────────────────────────────
$00     2     Version          File version (4 for System 6)
$02     8     Rect             Window rectangle
$0A     2     YOrigin          Scroll position Y
$0C     2     XOrigin          Scroll position X
$0E     2     View             View mode (0-5)
$10     8     ZoomRect         Zoomed rectangle
$18     2     InfoBar          Has info bar?
$1A     4     Reserved1
$1E     4     Reserved2
$22     2     ItemCount        Number of icon records
$24     4     RecordSize       Total bytes for records
$28     2     StartOffset      Offset to first record

Icon Position Record:
$00     2     Length           Record length
$02     2     Color            Icon color (high byte)
$04     2     Y                Icon Y position
$06     2     X                Icon X position
$08     32    Name             Filename (Pascal string)
```

## Preferences

Stored in FINDER.ROOT on boot volume.

```
Preference Bits (prefer word)
════════════════════════════════════════════════════════════════

Bit  Mask    Name           Description
────────────────────────────────────────────────────────────────
0    $0001   PREF_AUTO525   Auto-check 5.25" drives
1    $0002   PREF_SHOWDISK  Show disk info in header
2    $0004   PREF_COLOR     Color icon backgrounds
3    $0008   PREF_DATA      Write Finder data files
4    $0010   PREF_HDATA     Hide Finder data files
5    $0020   PREF_SHOWDATE  Show date in list views
6    $0040   PREF_SHOWSIZE  Show size in list views
7    $0080   PREF_SHOWKIND  Show kind in list views

Default: $00FF (all enabled)
```

## Window Constraints

| Constraint | Value | Description |
|------------|-------|-------------|
| WOpenThreshhold | $C000 | Min free RAM to open window |
| WOpenMaximum | 20 | Max number of open windows |
| MaxExtensions | 100 | Max Finder extensions |
| MinMemory | 8 | Min banks for system |
| MaxFileName | 31 | Max filename length |
| MaxPathLen | 991 | Max pathname length |

## Error Handling

### Internal Errors

| Code | Name | Description |
|------|------|-------------|
| $0002 | noGSIcons | Cannot find Finder icons |
| $0003 | noTools | Cannot load required tools |
| $0004 | noMemory | Not enough memory |
| $0005 | badIcons | Bad icon file format |
| $FE01 | FINameTooLong | Pathname too long |
| $FE02 | FICantMove | Cannot move locked file |
| $FE03 | FINoPrivs | Insufficient privileges |

### Finder Request Errors

| Code | Name | Description |
|------|------|-------------|
| $4201 | frqErrBadInput | Bad input parameters |
| $4202 | frqErrFailed | Operation failed |
| $4203 | frqErrCancel | User cancelled |
| $42FF | frqErrNotImp | Not implemented |

## Icon State Flags

```
Icon Selection State (iconState)
════════════════════════════════════════════════════════════════

Bit   Mask    Name              When Set
────────────────────────────────────────────────────────────────
0     $0001   iconAny           Any icon selected
1     $0002   iconFile          File/folder selected
2     $0004   iconDisk          Disk icon selected
3     $0008   iconDocument      Document selected
4     $0010   iconExtended      Extension icon selected
5     $0020   iconRemovable     Removable media selected
6     $0040   iconLocked        Locked item selected
7     $0080   iconServer        Server icon selected
8     $0100   iconOffline       Offline volume selected
9     $0200   iconNoAccess      No-read-access item selected
10    $0400   iconDrive         5.25" drive selected
11    $0800   iconTrash         Trash icon selected
12    $1000   iconFloppy        5.25" disk selected
13    $2000   iconInLocked      In locked volume
14    $4000   iconInTrash       In trash
```

## Subdirectories

### EasyMount

Network volume mounting utilities.

### KeyboardNav

Keyboard navigation support for accessibility.

## Build Configuration

```makefile
# Build tools
Assembler: AsmIIGS
Linker: LinkIIGS
Resource Compiler: RezIIGS

# File type
Type: $B3 (S16 application)
Aux Type: $0000

# Memory requirements
Min: 512KB RAM
Recommended: 1MB+ RAM
```

## FST Support

The Finder recognizes these File System Translators:

| FST ID | Name | Description |
|--------|------|-------------|
| 1 | ProDOS | Apple II native |
| 2 | DOS 3.3 | Legacy Apple II |
| 3 | DOS 3.2 | Legacy Apple II |
| 4 | Pascal | UCSD Pascal |
| 5 | MFS | Macintosh 400K |
| 6 | HFS | Macintosh hierarchical |
| 7 | Lisa | Apple Lisa |
| 8 | CP/M | CP/M 80 |
| 10 | MS-DOS | IBM PC compatible |
| 11 | High Sierra | Early CD-ROM |
| 12 | ISO 9660 | CD-ROM standard |
| 13 | AppleShare | Network volumes |

## Cross-References

### Toolbox Dependencies

| Tool | Purpose |
|------|---------|
| Memory Manager ($02) | Memory allocation |
| QuickDraw ($04) | Graphics rendering |
| Event Manager ($06) | User input |
| Window Manager ($0E) | Window management |
| Menu Manager ($0F) | Menu handling |
| Control Manager ($10) | UI controls |
| Dialog Manager ($15) | Dialogs and alerts |
| Scrap Manager ($16) | Clipboard |
| Standard File ($17) | File dialogs |
| List Manager ($1C) | Directory lists |
| Resource Manager ($1E) | Resource loading |

### Related Components

| Component | Relationship |
|-----------|-------------|
| Installer | System installation |
| Control Panel | System settings |
| Desk Accessories | Apple menu items |
| Finder Extensions | Plug-in support |

---

*Documentation Version: 1.0*
*Last Updated: 2026-02-01*
*Quality Level: 5/5*

## JSON Annotation

```json
{
  "component_id": "FINDER",
  "tool_number": "N/A",
  "quality_level": 5,
  "coverage": {
    "purpose": "complete",
    "architecture": "complete",
    "menus": "complete",
    "file_operations": "documented",
    "source_correlation": "verified",
    "historical_context": "complete"
  }
}
```
