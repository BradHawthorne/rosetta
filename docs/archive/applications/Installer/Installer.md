# Installer - System Software Installation

## Overview

The Installer is Apple's official system software installation utility for the Apple IIGS. Written by Ron Lichty and "Jay" Schaffer, it provides guided installation of system updates, applications, and drivers using script-based configuration files.

Key Features:
1. **Script-driven** - Installation defined by script files
2. **Custom/Easy modes** - Simple or detailed installation
3. **Disk spanning** - Multi-disk installations
4. **Verification** - File integrity checking
5. **Remove capability** - Uninstall support
6. **Help system** - Context-sensitive help

## Version Information

```
Version: 2.0
Authors: Ron Lichty, "Jay" Schaffer
Copyright: Apple Computer, Inc. 1987-1991
```

## Direct Page Layout

```
Direct Page Variables:
┌─────────────────────────────────────────────────────────────────────────┐
│ Offset │ Name           │ Size │ Description                           │
├────────┼────────────────┼──────┼───────────────────────────────────────┤
│ $00    │ ZPTemp         │ 4    │ Temporary storage                     │
│ $04    │ ZPTemp1        │ 4    │ Temporary storage                     │
│ $08    │ ZPTemp2        │ 4    │ Temporary storage                     │
│ $0C    │ ErrMsgTemp     │ 4    │ Error message pointer                 │
│ $10    │ NameTemp       │ 4    │ Name pointer                          │
│ $14    │ HelpBuffer     │ 4    │ Help text buffer                      │
│ $18    │ CurDirHdl      │ 4    │ Current directory handle              │
│ $1C    │ CurDirPtr      │ 4    │ Current directory pointer             │
│ $20    │ AppDirHdl      │ 4    │ Application directory handle          │
│ $24    │ AppDirPtr      │ 4    │ Application directory pointer         │
│ $28    │ PopUpStringPtr │ 4    │ Popup menu string                     │
│ $30    │ PathBuf        │ 4    │ Path buffer                           │
│ $34    │ ZPDeRef        │ 4    │ Dereference temporary                 │
│ $38    │ PrefixHandle   │ 4    │ Prefix handle                         │
│ $3C    │ ScriptListPtr  │ 4    │ Script name list                      │
│ $40    │ ScriptFilePtr  │ 4    │ Script filename list                  │
│ $44    │ ScriptHdl      │ 4    │ SuperScript handle                    │
│ $48    │ ScriptPtr      │ 4    │ SuperScript pointer                   │
│ $4C    │ ScriptHandle   │ 4    │ Current script handle                 │
│ $50    │ SourcePfxPtr   │ 4    │ Source prefix pointer                 │
│ $54    │ SourcePtr      │ 4    │ Source pathname                       │
│ $58    │ DestPtr        │ 4    │ Destination pathname                  │
│ $5C    │ ScriptFilename │ 4    │ Script prefix                         │
│ $60    │ DiskNamesHdl   │ 4    │ DiskNames resource handle             │
│ $64    │ DiskNamesPtr   │ 4    │ DiskNames resource pointer            │
└─────────────────────────────────────────────────────────────────────────┘
```

## Script System

```
Script Resources:
  rStdUpdateScript = $0001 - Standard update script type
  StdUpdateScriptID = $00000001 - Default script ID
  rDiskNames = $0002 - Disk name resource type

Script Fields:
  ScriptVerField    = 9  - Version field offset
  ScriptFlagField   = 15 - Flags field offset
  ScriptFlagPrvtBoot = 18 - PreventBoot flag offset
  ScriptFlagEnd     = $0D0D - End marker (2 CRs)
  ScriptHelpEnd     = '\\' - Help section end
  HighestParent     = 9  - Max parent level (0-9)
```

## Script Flags

```
Internal Script Flags:
  bDirReq       = $8000 - Requires directory selection
  bNoRemove     = $2000 - Remove not permitted
  bPreventBoot  = $1000 - Prevent install to boot disk

Install/Remove Mode:
  bWriteProtect = $8000 - Volume is write-protected
  bNoVols       = $4000 - No volumes online
  bNoScripts    = $0800 - No scripts selected
```

## Menu Structure

```
Menu IDs:
  AppleMenuID = 1
  FileMenuID  = 2
  EditMenuID  = 3
  HelpMenuID  = 4

Menu Items:
  AboutItemID     = $100 - About Installer
  QuitItemID      = $101 - Quit
  ShortcutsItemID = $103 - Keyboard shortcuts
  EraseDiskItemID = $104 - Erase disk
  HelpItemID      = $105 - Help
  CreatingItemID  = $106 - Creating disk help
  UpdatingItemID  = $107 - Updating help
  HardDiskItemID  = $108 - Hard disk help
```

## Window Dimensions

```
Custom Installation Window:
  Width  = 636
  Height = 142
  Top    = 105 - Height/2
  Left   = 320 - Width/2
  ButtonWidth = 100
  AppWindowLeft = Width - 256

Easy Update Window:
  eWidth  = 496
  eHeight = 115
  eTop    = 105 - eHeight/2
  eLeft   = 320 - eWidth/2
```

## Control Flags

```
UI Control States:
  InstallButton     = $0100
  RemoveButton      = $0080
  SelectionWindow   = $0040
  ScriptWindow      = $0020
  EjectButton       = $0010
  NewFolderButton   = $0008
  OpenButton        = $0004
  DiskButton        = $0002
  HelpButton        = $0001
```

## File System Constants

```
File Types:
  ListFileType    = $400F - Directory listing
  ExtendedType    = $0005 - Extended storage
  SubDirectory    = $000F - Subdirectory

File System IDs:
  ProDOSFileSys   = $0001
  NetworkFileSys  = $000D

Device Types:
  FileServer        = $0010 - Generic server
  AppleShareFileServ = $001E - AppleShare

Device Characteristics:
  RAMorROMdisk     = $8000
  RemovableMedia   = $0004
  FormatableMedia  = $0008
```

## GS/OS Error Handling

```
GS/OS Errors:
  InvalidDevNum   = $11
  drvrIOError     = $27
  WriteProtected  = $2B
  PathSyntax      = $40
  PathNotFound    = $44
  VolumeNotFound  = $45
  FileNotFound    = $46
  DupPathname     = $47
  EndOfFile       = $4C
  invalidAccess   = $4E
  BufferTooSmall  = $4F
  FileIsOpen      = $50
  NotProDOSDisk   = $52
  DuplicateVolume = $57
  EndOfDir        = $61

Query Codes:
  QInitIt         = $96 - Initialize?
  QInitFormatted  = $97 - Disk formatted but...
```

## Alert Messages

```
Alert Types:
  AlertNoMsg  = 0
  AlertMsg1-6 = 1-6
  AlertMsg5   = $8005 - Keep on screen
  AlertRemain = $8000 - Keep on screen flag
```

## Files

| File | Description |
|------|-------------|
| Main.asm | Main entry point |
| Install.asm | Installation logic |
| Startup.asm | Initialization |
| Subroutines.asm | Utility routines |
| Data.asm | Data definitions |
| Installer.Equates | Constants and equates |
| Installer.Records | Data structures |
| Installer.r | Resources |
| Version.Macros | Version macros |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| GS/OS | File operations |
| Window Manager | UI windows |
| Dialog Manager | Dialogs and alerts |
| Resource Manager | Script resources |
| List Manager | File lists |
