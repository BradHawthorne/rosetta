# Finder - Apple IIGS Desktop

## Overview

The Finder is the graphical desktop file manager for Apple IIGS System 6.0. It provides the primary user interface for file operations, application launching, disk management, and system configuration. Users interact with icons representing files, folders, and disks in a visual metaphor.

Key Features:
1. **Desktop metaphor** - Visual file/folder representation
2. **Icon views** - Multiple view modes (icon, small icon, list)
3. **Drag and drop** - Move/copy via dragging
4. **Application launching** - Double-click to open
5. **Trash can** - Recoverable deletion
6. **Finder Extensions** - Plugin architecture

## Version Information

```
Copyright: Apple Computer, Inc. 1988-92
File Type: $00C9 (Finder data)
Icon File Type: $00CA
Root Version: $0004
```

## File System Support

```
Supported FSTs:
  ProDOSFST      = 1   - ProDOS volumes
  DOS33FST       = 2   - DOS 3.3 disks
  DOS32FST       = 3   - DOS 3.2 disks
  PascalFST      = 4   - Pascal volumes
  MFSFST         = 5   - Mac MFS volumes
  HFSFST         = 6   - Mac HFS volumes
  LisaFST        = 7   - Lisa volumes
  CPMFST         = 8   - CP/M disks
  MSDOSFST       = 10  - MS-DOS disks
  HighSierraFST  = 11  - High Sierra CD
  ISO9660FST     = 12  - ISO 9660 CD
  AppleShareFST  = 13  - Network volumes
```

## Device Icon Types

```
Desktop Icon Types:
  TypeTrash     = $FFFF - Empty trash
  TypeFTrash    = $FFFE - Full trash
  TypeHard      = $FFFD - Hard disk
  TypeFloppy    = $FFFC - Floppy disk
  Type3_5       = $FFFB - 3.5" disk
  TypeRAM       = $FFFA - RAM disk
  TypeFDrive    = $FFF9 - Floppy drive
  TypeCDROM     = $FFF8 - CD-ROM drive
  TypeTape      = $FFF7 - Tape drive
  TypeSCSI      = $FFF6 - SCSI generic
  TypeServer    = $FFF5 - File server
  TypeNetwork   = $FFF4 - Network generic
  TypeHardPart  = $FFF3 - Hard partition
  TypeCDROMPart = $FFF2 - CD partition
  TypeSCSIPart  = $FFF1 - SCSI partition
  TypeExtension = $FFF0 - Finder Extension
  TypeFolder    = $000F - Directory
```

## View Modes

```
View Types:
  viewByIcon      = $0 - Large icons
  viewBySmallIcon = $1 - Small icons
  viewByName      = $2 - List by name
  viewByDate      = $3 - List by date
  viewBySize      = $4 - List by size
  viewByKind      = $5 - List by kind
```

## Preference Flags

```
User Preferences (prefer word):
  PREF_AUTO525   = $0001 - Auto-check 5.25" drives
  PREF_SHOWDISK  = $0002 - Show disk info in header
  PREF_COLOR     = $0004 - Color icon backgrounds
  PREF_DATA      = $0008 - Write Finder data files
  PREF_HDATA     = $0010 - Hide Finder data files
  PREF_SHOWDATE  = $0020 - Show date in list views
  PREF_SHOWSIZE  = $0040 - Show size in list views
  PREF_SHOWKIND  = $0080 - Show kind in list views
```

## Menu Structure

```
Menu IDs:
  APPLEID   = 1  - Apple menu
  FILEID    = 2  - File menu
  EDITID    = 3  - Edit menu
  VIEWID    = 4  - View menu
  DISKID    = 5  - Disk menu
  SPECIALID = 6  - Special menu
  COLORID   = 7  - Color menu

Key Menu Items:
  idNewFolder    - Create new folder
  idOpen         - Open selection
  idPrint        - Print selection
  idClose        - Close window
  idDuplicate    - Duplicate files
  idPutAway      - Return to original location
  idFormat       - Format disk
  idErase        - Erase disk
  idVerify       - Verify disk
  idEject        - Eject disk
  idCleanUp      - Arrange icons
  idEmptyTrash   - Delete trash contents
  idPreferences  - User preferences
  idIconInfo     - Get Info dialog
  idShutDown     - System shutdown
```

## Window Structure

```
Window ID Types:
  NoWindID      = $0000 - No window
  SysWindID     = $0001 - System window
  DirWindID     = $0002 - Directory window
  TrashWindID   = $0004 - Trash window
  ClipWindID    = $0008 - Clipboard window
  InfoWindID    = $0010 - Info window
  VerifyWindID  = $0020 - Verify window
  aboutWindID   = $0040 - About window
  helpWindID    = $0080 - Help window
```

## Icon State Flags

```
Icon Selection State:
  iconAny       = $0001 - Any icon selected
  iconFile      = $0002 - File/folder selected
  iconDisk      = $0004 - Disk selected
  iconDocument  = $0008 - Document selected
  iconExtended  = $0010 - Extension selected
  iconRemovable = $0020 - Removable selected
  iconLocked    = $0040 - Locked item selected
  iconServer    = $0080 - Server selected
  iconOffline   = $0100 - Offline selected
  iconNoAccess  = $0200 - No-access selected
  iconDrive     = $0400 - 5.25 drive selected
  iconTrash     = $0800 - Trash selected
  iconFloppy    = $1000 - 5.25 disk selected
  iconInLocked  = $2000 - In locked device
  iconInTrash   = $4000 - In trash
```

## Finder Data Files

```
FINDER.DATA Format:
  FDataVersion   ($00) - Version number
  FDataRect      ($02) - Window rectangle
  FDataYOrigin   ($0A) - Y scroll origin
  FDataXOrigin   ($0C) - X scroll origin
  FDataView      ($0E) - View mode
  FDataZoomRect  ($10) - Zoom rectangle
  FDataInfoBar   ($18) - Info bar flag
  FDataItems     ($22) - Number of items
  FDataRecSize   ($24) - Record bytes
  FDataStartAt   ($28) - Record offset

Icon Position Record:
  IconPOSLength  ($00) - Record length
  IconPOSColor   ($02) - Icon color
  IconPOSy       ($04) - Y position
  IconPOSx       ($06) - X position
  IconPOSname    ($08) - Filename (32 bytes)
```

## Error Codes

```
Finder Errors:
  noGSIcons     = $0002 - Icons not found
  noTools       = $0003 - Tools failed to load
  noMemory      = $0004 - Insufficient memory
  badIcons      = $0005 - Bad icon format

Internal Errors:
  FINameTooLong = $FE01 - Path too long
  FICantMove    = $FE02 - Can't move locked
  FINoPrivs     = $FE03 - Insufficient privileges

Request Handler Returns:
  frqErrNoError = 0
  frqErrBadInput = $4201
  frqErrFailed  = $4202
  frqErrCancel  = $4203
  frqErrNotImp  = $42FF
```

## Resource Files

```
Resource Files:
  Finder.rez      - Main resources
  about.rez       - About box
  dialog.rez      - Dialogs
  help.rez        - Help system
  icons.rez       - Icon resources
  main.rez        - Menu resources
  prefs.rez       - Preferences
  shutdown.rez    - Shutdown dialog
```

## Files

| File | Description |
|------|-------------|
| Main.aii | Main entry and event loop |
| Finder.equ | Master equates file |
| DP.equ | Direct page layout |
| Data.equ | Data structures |
| icons.aii | Icon handling |
| File.aii | File operations |
| menu.aii | Menu handling |
| GSOS.aii | GS/OS interface |
| GetInfo.aii | Get Info dialog |
| Help.aii | Help system |
| drives.aii | Drive management |
| util.aii | Utilities |
| Strings.aii | String resources |

## Subcomponents

| Directory | Description |
|-----------|-------------|
| EasyMount | AppleShare volume mounting |
| KeyboardNav | Keyboard navigation support |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| GS/OS | File system operations |
| Window Manager | Desktop windows |
| Menu Manager | Menu bar |
| Resource Manager | Icons and dialogs |
| Desk Manager | NDA support |
