# Apple IIgs System 6.0.1 — User-Visible Changes

## Overview

| Property | Value |
|----------|-------|
| Subject | User-facing feature and behavior changes introduced by System 6.0.1 |
| Category | End-user documentation |
| Software version | System 6.0.1 (GS/OS 6.0.1) |
| Release | 1993 — the final official Apple IIgs system-software release |
| Predecessor | System 6.0 (1992) |

## Purpose

This page catalogs the changes an ordinary user would notice moving from System 6.0
to System 6.0.1: new Finder behaviors, extended aliasing, revised control panels,
driver and startup tweaks, one new file-system translator, and a ProDOS 8 clock fix.
See also the companion *Shortcuts* file that shipped on the SystemTools2 disk for
keyboard shortcuts and tips (captured in `SHORTCUTS_GUIDE.md`).
System 6.0.1 was largely a maintenance and refinement release layered on top of 6.0,
and it stands as the last system software Apple shipped for the IIgs. The entries below
are drawn from the period *Whats.New* ReadMe distributed on the 6.0.1 disks; every item
is a factual account of released behavior.

## Finder

### Interface and interaction changes

| Change | What it does |
|--------|--------------|
| Sortable column headers | In a list-view window, clicking the **Name**, **Size**, **Kind**, or **Last Modified** heading re-sorts the listing by that column. |
| Click-to-rename | To rename an icon, click its text label. In System 6.0, clicking the icon graphic also began a rename; in 6.0.1 only the text label does, so clicking the graphic no longer starts one. |
| File Copy Alternatives dialog removed | The **File Copy Alternatives** dialog that System 6.0 presented during certain copy operations has been removed; copies now proceed without it. |
| Option forces a copy | Holding the **Option** key during a drag always copies the item instead of moving it, even within the same volume. |
| Magic Routing | Dropping a system-related file onto the **System** folder icon files it automatically into the correct subfolder (see the routing table below). |
| Automatic FinderExtras folder | The Finder creates the `FinderExtras` folder on its own when one is needed. |
| SCSI ID in Icon Info | The Icon Info window now reports the SCSI ID number for Apple SCSI devices. |
| Enhanced Clipboard window | The Clipboard window holds text, pictures, and sounds; when a sound is on the clipboard (for example, copied with the Sound control panel), clicking the **Speaker** icon on the clipboard plays it back. **Teach** presents the same Clipboard window. |

### Magic Routing destinations

When a recognized system file is dropped on the System folder icon, the Finder places it
in the matching subfolder automatically:

| Dropped item | Destination folder |
|--------------|--------------------|
| Control Panels (CDEVs) | `System:CDevs` |
| Desk Accessories | `System:Desk.Accs` |
| Drivers | `System:Drivers` |
| File System Translators (FSTs) | `System:FSTs` |
| Tools | `System:Tools` |
| Fonts | `System:Fonts` |
| Sounds | `System:Sounds` |
| Inits | `System:System.Setup` |
| Finder Extensions | `System:FinderExtras` |

**Caveat:** Magic Routing only fires when the item is dropped onto the **System** folder *icon*
itself on the current boot (startup) volume. Dropping onto a System folder that lives on a
non-boot volume, or dropping into an already-open System-folder window rather than onto its icon,
files the item in place with no automatic routing.

## EasyMount aliasing

In earlier releases EasyMount could only build aliases to network file servers. System 6.0.1
broadens it to cover local objects as well:

| Alias target | Notes |
|--------------|-------|
| Disk volumes | An alias to any mounted disk. |
| Folders | An alias to any folder. |
| Applications | An alias to a ProDOS 8 (P8) or GS/OS application. |

**How to create an alias**

1. Select the disk, folder, or application you want to point at.
2. Pick **Make Alias...** from the Extras menu.
3. EasyMount prompts for where the alias file should be saved.
4. Later, double-clicking the alias opens (or mounts) the original object.

The Installer places EasyMount into your `System.Setup` folder automatically, so this
local-object aliasing is available without any manual setup.

## Control panels

### DC Printer

The DC Printer control panel can target a **LaserWriter**, writing its PostScript output to a
file. This capability was actually present in System 6.0 but shipped undocumented; System 6.0.1
does not add it — it documents the existing behavior for the first time.

### Monitor

| Setting | Effect |
|---------|--------|
| Smoother Mouse Cursor | Reduces cursor flicker. This is particularly useful with Video Overlay cards and with accelerator cards. |

### SetStart

| Setting | Effect |
|---------|--------|
| Show icons during startup | Toggles whether the startup icons appear as the system boots. |
| Enable programmer CDAs | Adds the **Visit Monitor** and **Memory Peeker** entries to the Classic Desk Accessory menu (applies to ROM 1 and ROM 3 machines). |

**Note:** The "Enable programmer CDAs" checkbox is not shown when a ROM 3 machine has its
Control Panel disable jumper installed.

## Startup behavior

| Change | What it does |
|--------|--------------|
| Startup-icon wrapping | When the startup icons fill a row, they now wrap to the row above instead of overwriting the bottom row. |
| Vulcan installation | Installing to a Vulcan drive no longer requires manually copying the Vulcan driver onto the Install disk. |
| Automatic RAM5 | On a ROM 3 machine with 8 MB of RAM, the system creates a RAM5 disk automatically and restarts. |

## Drivers

### RAM5 RAM-disk driver

| Improvement | Detail |
|-------------|--------|
| Faster access | Overall RAM-disk performance is substantially improved. |
| Flexible slot 5 | RAM5 works even when slot 5 is set to "Your Card" (under GS/OS only). |
| ROM 1 constraint | On a ROM 1 machine, the RAM disk's minimum and maximum sizes must be set equal. |

### Apple II Memory Expansion Card

| Improvement | Detail |
|-------------|--------|
| Optional 800K format | A card carrying a full megabyte of memory can be formatted as either **1,024K** or **800K**. |
| 224K blocked out | Choosing the 800K format blocks out the remaining 224K of the card. |
| Faster copies | In exchange, the 800K format speeds block copies to and from other 800K disks. |

## File System Translators

### MS-DOS FST (new in 6.0.1)

| Property | Value |
|----------|-------|
| Status | Newly added in System 6.0.1 |
| Access | Read-only |
| Hardware requirement | Apple SuperDrive attached through the Apple II SuperDrive Controller Card |

This FST lets the system read MS-DOS floppies but cannot write to them; MS-DOS disks
cannot be modified.

## ProDOS 8

| Change | Detail |
|--------|--------|
| Thunderclock year table | The year lookup table is extended to cover 1993 through 1998. |
| Clock.Patch | A `Clock.Patch` utility ships on the SystemTools2 disk so the year table can be updated again in the future. |

## Provenance and basis

These are behavioral facts about the System 6.0.1 user experience — keyboard shortcuts, dialog
behaviors, and user-facing feature changes — from long-abandoned Apple IIgs system software
(~1986–1993), recorded here with honored attribution to Apple's development-era user documentation.
The wording and organization are our own.

---

*Documentation Version: 1.0*
*Last Updated: 2026-07-14*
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
    "source_basis": "whats_new_readme"
  }
}
```
