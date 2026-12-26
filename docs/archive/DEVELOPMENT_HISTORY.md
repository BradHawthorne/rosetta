# System 6 Development History

## Overview

| Property | Value |
|----------|-------|
| Sources | Multiple history files across source tree |
| Type | Technical Development History |
| Period | 1983-1993 |
| Purpose | Engineering revision history and bug fixes |

## Purpose

This document consolidates the development history from various source code history files, providing insight into the evolution of Apple IIGS system software from ProDOS through System 6.0.1.

---

## ProDOS 8 History

**Source:** `GS.OS/P8/Ancient History`

### Version Timeline

| Version | Date | Primary Authors |
|---------|------|-----------------|
| 1.0 | Dec 1983 | J.R. Huston, Dale M. Arends |
| 1.0.1 | Jan 1984 | Dale M. Arends |
| 1.0.2 | Feb 1984 | Dale M. Arends |
| 1.1 | Jun 1984 | Dale M. Arends |
| 1.1.1 | Sep 1984 | Dale M. Arends |
| 1.2 | Sep 1986 | Mike Askins, Fern Bachman |
| 1.3 | Oct 1986 | Ray Chiang, Fern Bachman |
| 1.4 | Apr 1987 | Ray Chiang, Mike Askins |
| 1.5 | Sep 1987 | Grady Ward |
| 1.6 | Jun 1988 | Grady Ward |
| 1.7 | Jul 1988 | Grady Ward |
| 1.8 | Jan 1989 | Grady Ward, Monte Benaresh |
| 1.9 | Jul 1990 | Greg Branche |

### Major Milestones

#### Version 1.0 (1983)
- Initial release by J.R. Huston
- Updated and released by Dale M. Arends

#### Version 1.1 (1984)
- Modified interrupt routine for new ROMs in //c and //e
- Removed check for OS version number in file OPEN
- Fixed 80-column card detection
- Added AUX Language Card driver support

#### Version 1.2 (1986)
- AppleBus (AppleTalk) driver support added
- SmartPort device support improvements
- Slot 5 special casing for 4 SmartPort units
- Cortland (Apple IIGS) clock driver added
- "PRODOS 8" splash screen branding

#### Version 1.3-1.4 (1986-1987)
- Index block handling for file deletion improved
- Disk phase line clearing safety improvements
- Illegal 65C02 instruction fixes for 6502 compatibility

#### Version 1.5-1.7 (1987-1988)
- MPW MAX assembler conversion
- AppleTalk booting support
- Caching support patches
- EOF cutback bitmap counting fix

#### Version 1.8 (1989)
- MPW MAX assembler syntax conversion
- DESTROY file operation critical fix
- ONLINE call buffer handling fix
- GS/OS compatibility byte added
- QuickDraw patch for GS/OS call handling

#### Version 1.9 (1990)
- Enhanced Quit handler with directory browser
- Keyboard navigation for application selection
- 80-column display support for Quit handler
- Second filename parameter support for P16 launches

### Notable Bug Fixes

| Version | Bug | Fix |
|---------|-----|-----|
| 1.0.1 | Write protect status call | Corrected test logic |
| 1.0.2 | Interrupt entry destroys accumulator | Replaced LDA with BIT |
| 1.1.1 | Disk drive phase mapping | Fixed RSETPHSE routine |
| 1.2 | Dispatcher screen hole corruption | Called SETTXT before HOME |
| 1.5 | Read call byte count incorrect | Fixed newline counting |
| 1.8 | File deletion with I/O error | Marks entry deleted even on error |
| 1.9 | "SYSTEM PROGRAM TOO LARGE" loop | Fixed counter register (DEX→DEY) |

---

## GS/OS System Call Manager (SCM) History

**Source:** `GS.OS/OS/SCM/Old SCM history`

### Authors (SCuM Lords)

| Author | Period |
|--------|--------|
| Mike Askins | Jan 1987 - Oct 1988 |
| Jim Jatczynski | Jan 1987 - Oct 1988 |
| Bryan Atsatt | Oct 1988 - Sep 1989 |
| Cary Farrier | Sep 1989 - Present |

### Version Timeline

| Version | Date | Changes |
|---------|------|---------|
| 0.10 | Dec 1987 | Initial State |
| 0.01a01 | Feb 1988 | Alpha 01 Release |
| 0.10a01 | Jun 1988 | Alpha 10 Release |
| 2.00 | Aug 1988 | First external release (System Disk 4.0) |
| 2.01 | Nov 1988 | MPW/MAX conversion |
| 3.00 | Jun 1989 | Major release |
| 3.01 | Jun 1989 | Post-release fixes |
| 3.03 | Sep 1989 | DeskShutDown ordering fix |
| 3.04 | Nov 1989 | Unclaimed interrupt fix |
| 3.05 | Jan 1990 | Quick console init |

### Major Features Added

| Version | Feature |
|---------|---------|
| 0.01a01 | Alerts, sessions support |
| 0.03a01 | Signals added |
| 0.04a01 | ':' path separators, legal pathname chars widened |
| 2.01 | parse_pathname system service |
| 2.01 | os_event handler |
| 2.01 | os_add_queue and os_delete_queue calls |
| 2.01 | '@' prefix support |
| 3.00 | close_all_files routine |
| 3.05 | Console I/O speedups (28% faster) |

### Notable Bug Fixes

| Date | Bug | Fix |
|------|-----|-----|
| Feb 1988 | Swapout bit sense reversed | Corrected polarity |
| Mar 1988 | Out of memory in allocate | Added cache purge |
| Jun 1988 | Signal bugs | Fixed signal dispatch |
| Jan 1989 | Device dispatcher restructure | New dispatcher support |
| Feb 1989 | Error dialogs suppressed | Added sys_prefs bits |
| Apr 1989 | VCR release on warm shutdown | Fixed shutdown sequence |
| Sep 1989 | Notification queue ordering | Moved _DeskShutDown earlier |

### Architecture Notes

**Memory Segments:**
- seg_0: Main code ($a280 start)
- seg_1: Core routines
- seg_2: Event queue, scripts
- seg_3: LC area (globals_end limit)
- seg_4: $E1DC00-$E1DFFF (GQuit space)

**Key System Preferences Bits:**
- Bit 14: Mount dialog mode (0=normal, 1=no cancel)
- Bit 13: Suppress one-button error dialogs

---

## SCSI Manager History

**Source:** `GS.OS/SupervisoryDrivers/SCSI.Manager(1meg)/SCSIM.History`

### Authors

| Author | Period |
|--------|--------|
| Gus Andrade | 1988 initial development |
| Matt Gulick | Jun 1989 - Present |

### Version Timeline

| Version | Date | Major Changes |
|---------|------|---------------|
| D0.01 | May 1988 | Start SCSI Manager development |
| 0.01A | Dec 1988 | Alpha release |
| 0.0D | Mar 1989 | Initial beta release |
| 1.01 | Jul 1989 | GS/OS 5.0 merge |
| 2.01-2.08 | Jul-Oct 1989 | New card support, DMA |
| 6.00 | Jan 1991 | ROM writes for timing, System RAM DMA |

### Hardware Support Evolution

| Version | Hardware |
|---------|----------|
| 0.01A | Original Apple SCSI card |
| 0.02A | Autosensing support added |
| 0.0C | WarmStart and shutdown support |
| 0.0D | Rev C SCSI ROM detection |
| 2.01 | New SCSI card (Sandwich/Cocoon) |
| 2.03 | Pseudo DMA mode for Cocoon |

### Key Technical Issues

| Issue | Resolution |
|-------|------------|
| No cards present crash | Added bus float check |
| Autosense mode sense failure | Special case handling |
| Old SCSI card SDAT rebuild | Zero internal parameters on P8 launch |
| DMA interrupt performance | Disabled interrupt stops, IRQ window at bank boundaries |
| Unbind_irq at shutdown | Install NotifyProc via $E1103A vector |

---

## Release Notes Summary

### Component Release Notes

| Component | Version | Key Changes |
|-----------|---------|-------------|
| Finder | 6.0d34 | Icon matching, trash fixes, HandleDiskInsert |
| Control Panel | 6.0d18 | Netprinter/Namer AppleTalk bug fix, MIDI UI |
| CloseView | 1.0f2 | Auto-centering overflow, 12x cursor width |
| EasyAccess | 1.0d5 | ROM01 compatibility, Sticky Keys two-modifier fix |
| ACE Toolkit | 1.2P(d2) | Direct page reorganization for saxel info |
| MediaCtl Tool | 6.0d23 | MCSetVolume call $2E26 added |

### Application Release Notes Format

Standard release notes contain:
1. Version number and date
2. BRC (Bug Report Center) numbers for fixes
3. Description of bug and fix
4. New features or changes
5. Known issues (if any)

---

## Development Tools and Practices

### Build System

| Tool | Purpose |
|------|---------|
| AsmIIGS | 65816 assembly |
| LinkIIGS | Object linking |
| MPW/MAX | Later development environment |
| ASM816 | Cross-reference assembler |

### Version Control

- BRC (Bug Report Center) tracking system
- Sequential version numbering
- Alpha (a), Beta (b), Development (d) suffixes
- History files maintained in source code

### Testing

- Internal QA teams
- Third-party beta testers
- Compatibility testing across ROM versions
- Hardware configuration testing

---

*Documentation Version: 1.0*
*Last Updated: 2026-02-01*
*Quality Level: 5/5*

## JSON Annotation

```json
{
  "component_id": "DEVELOPMENT_HISTORY",
  "tool_number": "N/A",
  "quality_level": 5,
  "coverage": {
    "prodos8_history": "complete",
    "scm_history": "complete",
    "scsi_history": "complete",
    "release_notes": "complete",
    "source_correlation": "verified"
  }
}
```
