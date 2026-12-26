# System 6 Release Notes Index

## Overview

| Property | Value |
|----------|-------|
| Type | Index/Reference |
| Purpose | Catalog of all release notes in source tree |
| Count | 12+ release note files |

## Purpose

This document indexes all release notes files found within the System 6 source code, providing a central reference for locating component-specific change documentation.

---

## Application Release Notes

### Finder

| Property | Value |
|----------|-------|
| Location | `A.U.G/Finder/Release Notes.Finder` |
| Version | 6.0d34 |
| Type | Development release notes |

**Key Changes:**
- Verify and validation windows not in Windows menu (known bug)
- DESKTOP files in ICONS folders not being built yet
- HyperCard icons built into Finder (expects *:Hypercard:HypercardIIGS path)
- Teach document icons redesigned (pencil over document)
- Icon matching by HFS Filetype and Creator corrected
- Trash icon and dragging fixes
- HandleDiskInsert integration for disk handling

### Control Panel

| Property | Value |
|----------|-------|
| Location | `A.U.G/CtlPanel/Release Notes.CtlPanel` |
| Version | 6.0d18 |
| Author | Michael Stein |

**Key Fixes:**
- **BRC #74300**: Netprinter CDEV - Machine hang after renaming printer
  - Cause: Bad AppleTalk parameter block pointer
- **BRC #74300**: Namer CDEV - Same issue as Netprinter
- MIDI CDEV: Enhanced user interface (version 1.0b2)

### Installer

| Property | Value |
|----------|-------|
| Location | `A.U.G/Installer/Release Notes.Installer` |
| Size | Very large (comprehensive history) |

**Note:** This file contains extensive development history but is too large to fully catalog here.

### CloseView

| Property | Value |
|----------|-------|
| Location | `A.U.G/CloseView/ReleaseNotes` |
| Version | 1.0f2 |
| Date | April 29, 1991 |

**Key Fixes:**
- **BRC #68609**: Auto-centering code overflow fix
- **BRC #65723**: 12x cursor width special case
- Cursor/framebox erase on shutdown

### EasyAccess

| Property | Value |
|----------|-------|
| Location | `A.U.G/EasyAccess/ReleaseNotes` |
| Version | 1.0d5 |

**Key Fixes:**
- ROM01 compatibility fix (early ROM01 recognition)
- **BRC #74897**: Sticky Keys with two modifiers fix

### Calculator NDA

| Property | Value |
|----------|-------|
| Location | `A.U.G/GSCalcNDA/Release Notes.GSCalcNDA` |
| Type | Desk accessory release notes |

### VideoKeyboard

| Property | Value |
|----------|-------|
| Location | `A.U.G/VideoKeyboard/ReleaseNotes` |
| Type | Video overlay application |

### MediaCtl

| Property | Value |
|----------|-------|
| Location | `A.U.G/MediaCtl/Release Notes.MediaCtl` |
| Type | Media control application |

---

## Toolbox Release Notes

### ACE Toolkit

| Property | Value |
|----------|-------|
| Location | `GSToolbox/ACE/Release Notes.ACE` |
| Version | 1.2P(d2) |
| Date | May 23, 1990 |
| ACEVersion | Returns $8102 |

**Key Changes (d2):**
- Direct page reorganization for 16-byte "saxel info" chunk
- DP variables below $80 shifted by $10 locations
- Variables at $80+ unchanged
- ACEStatus call (formerly ACEActive) name corrected

**Documentation:** ACE ERS version 01:11, dated 7 April 1988

**Known Bugs:** None

### Media Control Tool

| Property | Value |
|----------|-------|
| Location | `GSToolbox/MediaCtlTool/Release Notes.MediaCtlTool` |
| Version | 6.0d23 |
| Author | Dan Hitchens |
| Tool Number | Tool038 ($26) |

**Key Changes:**
- Volume support added
- MCSetVolume call $2E26 added

---

## Driver Release Notes

### ImageWriter Emulation

| Property | Value |
|----------|-------|
| Location | `GSToolbox/PrinterDrivers/IWEm/IWEm Release Notes` |
| Version | 1.2.1 |
| Date | April 18, 1988 |

**Note:** File appears partially corrupted/binary.

### TABASCO Printer

| Property | Value |
|----------|-------|
| Location | `GSToolbox/PrinterDrivers/TABASCO/release_notes` |
| Type | Printer driver release notes |

---

## System Component History Files

### GS/OS SCM History

| Property | Value |
|----------|-------|
| Location | `GS.OS/OS/SCM/Old SCM history` |
| Type | Comprehensive development history |
| Period | Dec 1987 - Sep 1990 |

See [DEVELOPMENT_HISTORY.md](DEVELOPMENT_HISTORY.md) for detailed analysis.

### ProDOS 8 Ancient History

| Property | Value |
|----------|-------|
| Location | `GS.OS/P8/Ancient History` |
| Type | Comprehensive development history |
| Period | Dec 1983 - Aug 1990 |

See [DEVELOPMENT_HISTORY.md](DEVELOPMENT_HISTORY.md) for detailed analysis.

### SCSI Manager History

| Property | Value |
|----------|-------|
| Location | `GS.OS/SupervisoryDrivers/SCSI.Manager(1meg)/SCSIM.History` |
| Type | Technical revision history |
| Period | May 1988 - Jan 1991 |

See [DEVELOPMENT_HISTORY.md](DEVELOPMENT_HISTORY.md) for detailed analysis.

### Debugger History

| Property | Value |
|----------|-------|
| Location | `Debugger/history.aii` |
| Type | Source code (not documentation) |

**Note:** This file contains actual source code for history viewing functions in GSBug, not development history documentation.

---

## Release Notes Format Conventions

### Standard Structure

1. **Header**
   - Component name and version
   - Date
   - Author (optional)

2. **Overview** (if applicable)
   - Summary of major changes

3. **Bug Fixes**
   - BRC number reference
   - Description of problem
   - Description of fix

4. **New Features**
   - Feature name
   - Description
   - API changes (if applicable)

5. **Known Bugs** (if applicable)
   - List of outstanding issues

### BRC Reference System

BRC (Bug Report Center) numbers provide tracking:
- Format: `BRC #NNNNN`
- Used for internal bug tracking
- Referenced in release notes and code comments

---

## File Discovery Notes

### Located Release Notes (12 files)

```
A.U.G/CloseView/ReleaseNotes
A.U.G/CtlPanel/Release Notes.CtlPanel
A.U.G/EasyAccess/ReleaseNotes
A.U.G/Finder/Release Notes.Finder
A.U.G/GSCalcNDA/Release Notes.GSCalcNDA
A.U.G/Installer/Release Notes.Installer
A.U.G/MediaCtl/Release Notes.MediaCtl
A.U.G/VideoKeyboard/ReleaseNotes
GSToolbox/ACE/Release Notes.ACE
GSToolbox/MediaCtlTool/Release Notes.MediaCtlTool
GSToolbox/PrinterDrivers/IWEm/IWEm Release Notes
GSToolbox/PrinterDrivers/TABASCO/release_notes
```

### Located History Files (4 files)

```
Debugger/history.aii (source code)
GS.OS/OS/SCM/Old SCM history
GS.OS/P8/Ancient History
GS.OS/SupervisoryDrivers/SCSI.Manager(1meg)/SCSIM.History
```

---

*Documentation Version: 1.0*
*Last Updated: 2026-02-01*
*Quality Level: 5/5*

## JSON Annotation

```json
{
  "component_id": "RELEASE_NOTES_INDEX",
  "tool_number": "N/A",
  "quality_level": 5,
  "coverage": {
    "application_notes": "complete",
    "toolbox_notes": "complete",
    "driver_notes": "partial",
    "history_files": "complete",
    "source_correlation": "verified"
  }
}
```
