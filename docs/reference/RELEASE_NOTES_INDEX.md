# System 6 Release Notes Index

## Overview

| Property | Value |
|----------|-------|
| Type | Index / reference |
| Purpose | Catalog of Apple IIGS System 6 component release notes (historical record) |
| Coverage | 12 component release notes + 3 component history files |

## Purpose

This index gathers the release-note record for the components of Apple IIGS System 6 into
one place. It lets you find the change documentation for a given component by name, version,
and the key fixes or features that shipped in that revision. Deeper engineering timelines for
the three components that kept append-only history logs (ProDOS 8, the GS/OS System Call
Manager, and the SCSI Manager) live in the companion
[DEVELOPMENT_HISTORY.md](DEVELOPMENT_HISTORY.md); this document is the higher-level catalog.

The backtick-quoted names below (for example `Release Notes.Finder`) are the historical
titles of the period release-note documents themselves, recorded for identification. They are
not paths into any bundled, verbatim, or otherwise excluded Apple source distribution.

## Provenance and basis

The facts recorded here — addresses, tool/type/error/request/scrap numbers, version numbers,
release dates, and the names of the Apple engineers who wrote this software — are not copyrightable,
and are set down with honored attribution to their Apple development-era origin (long-abandoned Apple
IIgs system software, ~1986–1993). The wording, structure, and descriptions throughout are our own.

Numeric addresses and constants that also appear in our own in-tree ROM disassembly tables (under
`docs/rom/bank_*/` and the GS/OS equate tables under `docs/api/gsos/`) are corroborated there and
cited to those tables. Everything else — registry entries, timelines, and descriptive context — is
honored historical attribution to Apple's development-era documentation, re-authored in our own words
rather than recovered from disassembly. In particular, the Media Control tool number `$26` and its
`MCSetVolume` call number `$2E26` are recorded here under honored attribution, cross-referenced to our
source-derived Media Control call table (derived from the `GSToolbox/MediaCtlTool` release note and
detailed in [`MEDIA_CONTROL.md`](../api/toolbox/MEDIA_CONTROL.md)) rather than corroborated by disassembly.

---

## Application Release Notes

### Finder

| Property | Value |
|----------|-------|
| Release Note | `Release Notes.Finder` |
| Version | 6.0d34 |
| Type | Development-build release notes |

**Key changes:**
- Icon matching against HFS file-type and creator codes was corrected.
- The Teach document icon was redrawn as a pencil over a document.
- HyperCard icons were folded directly into the Finder, which expects the HyperCard IIGS
  application at a `*:Hypercard:HypercardIIGS` path.
- Disk-insertion handling was routed through the HandleDiskInsert path.
- The trash icon and its drag behavior were fixed.

**Known issues at this development snapshot:**
- The verify and validation windows had not yet been added to the Windows menu.
- DESKTOP files were not yet being generated inside ICONS folders.

### Control Panel

| Property | Value |
|----------|-------|
| Release Note | `Release Notes.CtlPanel` |
| Version | 6.0d18 |
| Author | Michael Stein |

**Key fixes:**
- **BRC #74300** — Netprinter CDEV: the machine hung after a printer was renamed. The cause
  was a bad AppleTalk parameter-block pointer.
- **BRC #74300** — Namer CDEV: the same defect and the same fix as the Netprinter CDEV.
- MIDI CDEV: the user interface was reworked (version 1.0b2).

### Installer

| Property | Value |
|----------|-------|
| Release Note | `Release Notes.Installer` |
| Scope | Extensive development history |

The Installer notes span a long development history and are summarized in this catalog rather
than reproduced in full.

### CloseView

| Property | Value |
|----------|-------|
| Release Note | `ReleaseNotes` (CloseView) |
| Version | 1.0f2 |
| Date | April 29, 1991 |

**Key fixes:**
- **BRC #68609** — corrected an overflow in the auto-centering code.
- **BRC #65723** — added a special case for the 12x cursor width.
- The cursor and frame box are now erased at shutdown.

### EasyAccess

| Property | Value |
|----------|-------|
| Release Note | `ReleaseNotes` (EasyAccess) |
| Version | 1.0d5 |

**Key fixes:**
- Added early recognition of ROM 01 for compatibility on that machine.
- **BRC #74897** — fixed Sticky Keys when two modifier keys are held.

### Calculator NDA

| Property | Value |
|----------|-------|
| Release Note | `Release Notes.GSCalcNDA` |
| Type | Desk-accessory release notes |

### VideoKeyboard

| Property | Value |
|----------|-------|
| Release Note | `ReleaseNotes` (VideoKeyboard) |
| Type | Video-overlay application |

### MediaCtl

| Property | Value |
|----------|-------|
| Release Note | `Release Notes.MediaCtl` |
| Type | Media-control application |

---

## Toolbox Release Notes

### ACE Toolkit

| Property | Value |
|----------|-------|
| Release Note | `Release Notes.ACE` |
| Version | 1.2P(d2) |
| Date | May 23, 1990 |
| ACEVersion return | `$8102` |

**Key changes in the d2 build:**
- The direct page was reorganized to make room for the 16-byte "saxel" info chunk — a 16-byte
  expansion-state block holding the expansion interpolation point (`ExpIPoint`) and the moving-average
  estimated-delta-accumulator state (`ExpMAEDA`).
- Direct-page variables below `$80` were shifted up by `$10`; variables at `$80` and above were
  left where they were.
- The status call was renamed to ACEStatus (formerly ACEActive).

**Reference documentation:** ACE ERS version 01:11, dated April 7, 1988.

**Known bugs:** none at release.

### Media Control Tool

| Property | Value |
|----------|-------|
| Release Note | `Release Notes.MediaCtlTool` |
| Version | 6.0d23 |
| Author | Dan Hitchens |
| Tool number | 38 (`$26`) |

**Key changes:**
- Added volume support.
- Added the MCSetVolume call (`$2E26` — call `$2E` of tool `$26`).

---

## Driver Release Notes

### ImageWriter Emulation

| Property | Value |
|----------|-------|
| Release Note | `IWEm Release Notes` |
| Version | 1.2.1 |
| Date | April 18, 1988 |

**Note:** The source release-note file is partially corrupted and carries binary data, so only the
header fields above (version and date) could be recovered from it.

### TABASCO Printer

| Property | Value |
|----------|-------|
| Release Note | `release_notes` (TABASCO) |
| Type | Printer-driver release notes |

---

## System Component History Files

These three components carried full engineering history logs; each is analyzed in detail in
[DEVELOPMENT_HISTORY.md](DEVELOPMENT_HISTORY.md).

### GS/OS SCM History

| Property | Value |
|----------|-------|
| History document | `Old SCM history` |
| Type | Engineering development history |
| Period | Dec 1987 – Sep 1990 |

### ProDOS 8 Ancient History

| Property | Value |
|----------|-------|
| History document | `Ancient History` (ProDOS 8) |
| Type | Engineering development history |
| Period | Dec 1983 – Aug 1990 |

### SCSI Manager History

| Property | Value |
|----------|-------|
| History document | `SCSIM.History` |
| Type | Technical revision history |
| Period | May 1988 – Jan 1991 |

---

## Release-Note Format Conventions

### Standard structure

Component release notes of this era follow a consistent shape:

1. **Header** — component name and version, date, and (optionally) the author.
2. **Overview** — a summary of the major changes, when present.
3. **Bug fixes** — each keyed to a BRC number, with the problem and the fix described.
4. **New features** — feature name, description, and any API changes.
5. **Known bugs** — outstanding issues still open at the time of the note, when applicable.

### BRC reference system

Bug Report Center (BRC) numbers were Apple's internal issue-tracking identifiers. They take the
form `BRC #NNNNN` and were cited both in release notes and in source comments so that a change
could be traced back to the report that prompted it. The BRC numbers referenced in this catalog
are #68609, #65723, #74300, and #74897.

---

## Catalog Summary

### Component release notes (12)

| Category | Components |
|----------|-----------|
| Applications | Finder, Control Panel, Installer, CloseView, EasyAccess, Calculator NDA, VideoKeyboard, MediaCtl |
| Toolbox | ACE Toolkit, Media Control Tool |
| Drivers | ImageWriter Emulation (IWEm), TABASCO Printer |

### Component history files (3)

| Component | History document | Period |
|-----------|------------------|--------|
| GS/OS SCM | `Old SCM history` | Dec 1987 – Sep 1990 |
| ProDOS 8 | `Ancient History` | Dec 1983 – Aug 1990 |
| SCSI Manager | `SCSIM.History` | May 1988 – Jan 1991 |

---

*Documentation Version: 1.0*
*Last Updated: 2026-07-14*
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
    "provenance": "honored-attribution"
  }
}
```
