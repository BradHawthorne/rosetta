# What's New in System 6.0.1

## Overview

| Property | Value |
|----------|-------|
| Location | `ToolBoxMisc/ReadMeFiles/Whats.New.text` |
| Type | User Documentation |
| Version | System 6.0.1 |
| Release | 1992-1993 |

## Purpose

This document summarizes the visible changes and improvements in System 6.0.1 over the original System 6.0 release. It provides end-users with information about new features, bug fixes, and behavioral changes.

## Finder Enhancements

### User Interface Changes

| Feature | Description |
|---------|-------------|
| Column Headers | Click on Name, Size, Kind, or Last Modified at the top of list-view windows to change the view |
| Icon Renaming | Click on the icon's name (not the icon itself) to rename |
| Option Key Copy | Holding Option key always forces a copy rather than a move |
| Magic Routing | Dragging system-related files to the System folder icon does automatic placement |
| FinderExtras | Finder automatically creates the FinderExtras folder |
| SCSI ID Display | Icon Info window shows SCSI ID number for Apple SCSI devices |
| Clipboard Window | Handles text, pictures, and sounds with playback support |

### Magic Routing File Types

Files automatically routed to their proper folders:
- Control Panels → System:CDevs
- Desk Accessories → System:Desk.Accs
- Drivers → System:Drivers
- FSTs → System:FSTs
- Tools → System:Tools
- Fonts → System:Fonts
- Sounds → System:Sounds
- Inits → System:System.Setup
- Finder Extensions → System:FinderExtras

## EasyMount Enhancements

Previously limited to network servers, EasyMount now supports:

| Function | Description |
|----------|-------------|
| Disk Aliases | Create aliases to any disk volume |
| Folder Aliases | Create aliases to folders |
| Application Aliases | Create aliases to P8 or GS/OS applications |

**Usage:**
1. Select the item to alias
2. Choose "Make Alias..." from the Extras menu
3. EasyMount asks where to save the alias
4. Double-clicking the alias opens the original item

## Control Panel Updates

### DC Printer Control Panel

- Now allows selection of LaserWriter for PostScript file output

### Monitor Control Panel

| Setting | Description |
|---------|-------------|
| Smoother Mouse Cursor | Reduces cursor flicker (important for Video Overlay cards and accelerators) |

### SetStart Control Panel

| Setting | Description |
|---------|-------------|
| Show icons during startup | Toggle display of startup icons |
| Enable programmer CDAs | Allow Visit Monitor and Memory Peeker in CDA menu (ROM 1 and ROM 3) |

**Note:** The "Enable programmer CDAs" checkbox is hidden if ROM 3 Control Panel disable jumper is present.

## Startup Changes

| Feature | Description |
|---------|-------------|
| Icon Wrapping | Startup icons now wrap to the row above instead of recycling the bottom row |
| Vulcan Support | No longer need to copy Vulcan driver to Install disk |
| RAM5 Creation | Automatic RAM5 creation and restart on ROM 3 with 8MB RAM |

## Driver Updates

### RAM5 RAM Disk Driver

| Feature | Description |
|---------|-------------|
| Performance | Greatly enhanced disk performance |
| Slot 5 Flexibility | Works even when slot 5 is "Your card" (GS/OS only) |
| ROM 1 Limitation | Minimum and Maximum sizes must be equal on ROM 1 |

### Apple II Memory Expansion Card

| Feature | Description |
|---------|-------------|
| 800K Format | New optional 800K format for full megabyte cards |
| Performance | Allows faster block copies to/from other 800K disks |

## File System Translators

### MS-DOS FST (New)

| Property | Value |
|----------|-------|
| Status | New in 6.0.1 |
| Mode | Read-only |
| Requirements | Apple SuperDrive with Apple II SuperDrive Controller Card |

**Note:** This version does not allow changes to MS-DOS disks.

## ProDOS 8 Updates

| Update | Description |
|--------|-------------|
| Thunderclock Year Table | Updated for years 1993-1998 |
| Clock.Patch | Utility on SystemTools2 disk for future year updates |

---

*Documentation Version: 1.0*
*Last Updated: 2026-02-01*
*Quality Level: 5/5*

## JSON Annotation

```json
{
  "component_id": "WHATS_NEW_601",
  "tool_number": "N/A",
  "quality_level": 5,
  "coverage": {
    "finder_changes": "complete",
    "control_panel_changes": "complete",
    "driver_changes": "complete",
    "fst_changes": "complete",
    "source_correlation": "verified"
  }
}
```
