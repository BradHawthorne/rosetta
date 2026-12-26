# System 6 Reference Documentation Index

## Overview

This directory collects our owned reference material for Apple IIgs System 6.0.1
(GS/OS 6.0.1). It has three kinds of content:

- **Identifier and allocation fact tables** — the `GS *.md` set covering the
  24-bit memory map and the globally-coordinated numbering schemes (request codes,
  resource types, message types, driver IDs, scrap types, beep codes, battery-RAM
  parameters, and debug trigger addresses).
- **User guides and development history** — release-change summaries, keyboard
  shortcuts, printer-driver behavior, a component revision timeline, and a
  release-notes catalog.
- **Subsystem source references** — the `basic/` and `debugger/` subdirectories,
  which document the ProDOS 8 BASIC.SYSTEM command interpreter and the GSBug
  system debugger respectively.

Every numeric assignment below is a fact about the machine or the historical
allocation record; the descriptions, organization, and annotations are our own.

## Provenance and basis

The facts recorded here — addresses, tool/type/error/request/scrap numbers, version numbers,
release dates, and the names of the Apple engineers who wrote this software — are not copyrightable,
and are set down with honored attribution to their Apple development-era origin (long-abandoned Apple
IIgs system software, ~1986–1993). The wording, structure, and descriptions throughout are our own.

Numeric addresses and constants that also appear in our own in-tree ROM disassembly tables (under
`docs/rom/bank_*/` and the GS/OS equate tables under `docs/api/gsos/`) are corroborated there and
cited to those tables. Everything else — registry entries, timelines, and descriptive context — is
honored historical attribution to Apple's development-era documentation, re-authored in our own words
rather than recovered from disassembly.

## Reference Tables

Owned identifier and allocation tables for Apple IIgs System 6.0.1. Each expands a
single numbering scheme; the two GSInfo entries tie the set together.

| Document | Contents |
|----------|----------|
| [GS Memory Map](GS%20Memory%20Map.md) | Full 24-bit address map ($00/0000–$FF/FFFF): softswitches, hardware registers, fast/slow (Mega II) RAM and ROM regions, system globals, and firmware/GS/OS/toolbox entry points (ROM 01 and ROM 03) |
| [GS Request Codes](GS%20Request%20Codes.md) | `SendRequest`/`AcceptRequests` request codes ($0000–$7FFF) for the Tool Locator inter-process notification bus |
| [GS Resource Types](GS%20Resource%20Types.md) | Globally-defined Resource Manager type numbers ($8001–$C003), plus the private, Apple-engineering, DTS, and third-party allocation ranges |
| [GS Message Type List](GS%20Message%20Type%20List.md) | Message Center statically-assigned message type numbers ($0001–$7FFF static; $8000–$FFFF minted dynamically by `MessageByName`) |
| [GS Supervisory Driver IDs](GS%20Supervisory%20Driver%20IDs.md) | GS/OS supervisory-driver ID assignments (load file type $BB, aux type $0140) and the SIB header / command-table packaging |
| [GS SysBeep2 Codes](GS%20SysBeep2%20Codes.md) | Sound-event codes for the `SysBeep2` Miscellaneous Tool Set call ($0000–$3FFF), with the `sbSilence`/`sbDefer` parameter-word flags |
| [GS Battery RAM](GS%20Battery%20RAM.md) | Extended battery-backed RAM (BRAM) parameter locations ($52–$FF) reached via `ReadBParam`/`WriteBParam`, plus the ROM 03 logical-to-physical remapping |
| [GS Analyzer Triggers](GS%20Analyzer%20Triggers.md) | ROM/RAM store addresses used as logic-analyzer trigger points during system-software development |
| [GS Scrap Types](GS%20Scrap%20Types.md) | Clipboard scrap type numbers for inter-application data exchange (Scrap Manager, tool $16 / 22) |
| [GSInfo](GSInfo.md) | Orientation index to the nine GS-series tables: address-space architecture, allocation authorities, and version context |
| [GSINFO_REFERENCE](GSINFO_REFERENCE.md) | Consolidated one-file digest of all nine registries — memory map, BRAM, resource/scrap/request/message types, supervisory driver IDs, SysBeep2 codes, and analyzer triggers |

## Guides & History

| Document | Category | Description |
|----------|----------|-------------|
| [WHATS_NEW_601](WHATS_NEW_601.md) | User Documentation | Summary of the visible changes and improvements in System 6.0.1 over System 6.0 (1993, the last official IIgs release) |
| [SHORTCUTS_GUIDE](SHORTCUTS_GUIDE.md) | User Documentation | Keyboard shortcuts, startup key options, and usage tips |
| [PRINTER_DRIVERS_REFERENCE](PRINTER_DRIVERS_REFERENCE.md) | Technical Reference | Printer-driver behavior, quality modes, spooling, and PicComments: ImageWriter, ImageWriter LQ, and HP DeskJet |
| [DEVELOPMENT_HISTORY](DEVELOPMENT_HISTORY.md) | Technical History | Revision timelines for ProDOS 8, the GS/OS System Call Manager (SCM), and the SCSI Manager |
| [RELEASE_NOTES_INDEX](RELEASE_NOTES_INDEX.md) | Index/Reference | Catalog of System 6 component release notes (Finder, Control Panel, Installer, and the rest) |

## Subsystem Source References

Two subdirectories carry deeper, source-derived documentation for individual
subsystems rather than identifier tables.

| Directory | Subsystem | Description |
|-----------|-----------|-------------|
| [basic/](basic/BASIC.SYSTEM.md) | BASIC.SYSTEM | The ProDOS 8 command interpreter — the bridge between Applesoft BASIC and the ProDOS 8 MLI; memory layout, command set, and loader |
| [debugger/](debugger/Debugger.md) | GSBug | The Apple IIgs 65816 system machine-language debugger — breakpoints, single-step, trace recording, disassembly, and mini-assembler |

## Related Documentation

- [Documentation Home](../README.md) — top-level navigation and current status
- [Toolbox API Reference](../api/toolbox/INDEX.md) — ROM toolbox function reference
- GS/OS Documentation — operating-system reference
- [ROM Firmware Reference](../rom/README.md) — ROM address/symbol/bank reference
- [Hardware Reference](../hardware/INDEX.md) — memory map, I/O registers, softswitches
- [Application Docs (archived)](../archive/applications/INDEX.md) — legacy application notes

## Quality Standards

| Level | Description |
|-------|-------------|
| 5/5 | Complete; numeric facts corroborated against in-tree disassembly/equate tables, prose re-authored |
| 4/5 | Complete content, pending a verification pass |
| 3/5 | Basic documentation, missing some details |
| 2/5 | Partial documentation |
| 1/5 | Stub or outline only |

---

*Documentation Version: 1.0*
*Last Updated: 2026-07-14*
