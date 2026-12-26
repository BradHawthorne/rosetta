# GSInfo - Apple IIgs System Identifier Reference

## Overview

| Property | Value |
|----------|-------|
| Companion tables | `docs/reference/GS *.md` (owned, re-authored fact tables) |
| Type | Owned reference tables — call numbers, offsets, and allocation registries |
| Attribution (honored) | Compiled during Apple IIgs system development by Apple II Developer Technical Support, principally Dave Lyons, across 1991–1995 |
| Purpose | System-level identifier registries and hardware/OS allocations |

## Purpose

This document is our consolidated catalog of the identifier registries that keep Apple IIgs system components — and the third-party software layered on top of them — from stepping on one another. Each registry is a numbering scheme: a range of codes, offsets, or IDs partitioned between Apple's own system software, Apple's developer-support allocations, and the community developer groups that inherited allocation authority as Apple wound down first-party IIgs work.

Everything here is a *fact table*. The numbers, offsets, addresses, tool-set assignments, and dated milestones are properties of the machine and of the historical allocation record; none of that is copyrightable. All descriptions, structure, and wording are our own.

The registries catalogued below cover:

- The full 24-bit memory map (banks, softswitches, system variables, entry points)
- Battery-backed parameter RAM (BRAM) locations
- Resource type numbers (Resource Manager)
- Scrap / clipboard type numbers (Scrap Manager)
- SendRequest inter-process request codes (Tool Locator)
- Message Center message type numbers (Tool Locator)
- Supervisory driver IDs (GS/OS Device Dispatcher)
- SysBeep2 sound-event codes (Miscellaneous Tool Set)
- Logic-analyzer trigger points used during system-software development

Full expansions of each registry live in the companion `GS *.md` tables; this document gathers the essential facts of all of them in one place.

## Allocation Model

Almost every registry here follows the same partition idea: low numbers belong to individual applications and are only meaningful in local scope, while high numbers are globally coordinated so that any component can rely on their meaning. The global ranges are then sub-divided by *who* is allowed to hand out numbers:

- **Apple Engineering** — the core system-software allocations (for example resource types `$8000–$BFFF`).
- **Apple DTS (Developer Technical Support)** — numbers granted to individual outside developers who needed a global identifier (for example resource types `$C000–$CFFF`).
- **The Foundation (Marc Wolfgram)** — a planned MacApp-style IIgs application framework granted resource types `$D000–$D7FF`.
- **A2PRO (the Apple II Programmers group on GEnie; contact Tim Tobin / "Lunatic Bruce E'Sex", `a2pro@genie.geis.com`)** — the community allocation authority that took over third-party registration in March 1995, receiving resource types `$D800–$DFFF`, request codes `$7F00–$7FFF`, scrap types `$7000–$7FFF`, SysBeep2 codes in the `$0F90–$0FFF` / `$1E00–$1FFF` bands, and supervisory driver IDs `$0010–$001F`.

Beyond fixed ranges, two of the registries support *dynamic* allocation: `MessageByName` maps a unique name string to a message type in `$8000–$FFFF` via a name lookup (a scan-and-allocate over the message queue, not a hash), and named request-procedure domains let any developer define private request codes `$8000+` under a unique prefix. Both avoid the need for a central registrar entirely.

---

## GS Memory Map

The master map of the 65816's 24-bit address space (`$00/0000`–`$FF/FFFF`, 256 banks of 64 KB) as decoded by ROM 01 and ROM 03 machines. Full expansion in [GS Memory Map](<GS Memory Map.md>).

### Bank Layout

| Banks | Contents |
|-------|----------|
| `$00` | Zero page, hardware stack, text/lo-res screens, ProDOS/GS/OS globals, softswitches (`$C0xx`), language-card/ROM area |
| `$01` | Auxiliary RAM; 80-column text; SHR shadow region; GS/OS System Service vectors at `$01/FC00` |
| `$02–$7F` | Fast RAM managed by the Memory Manager (up to 8 MB) |
| `$80–$DF` | Not decoded by stock hardware; available to accelerator / RAM-expansion cards |
| `$E0–$E1` | Slow RAM — video buffers, system vectors, toolbox tables, the BRAM mirror |
| `$F0–$F7` | Third-party ROM-disk space (period-source inference; not corroborated by the in-tree ROM map, which covers only `$FC–$FF`) |
| `$F8–$FB` | ROM-tools expansion area (period-source inference; likewise uncorroborated) |
| `$FC–$FF` | ROM image (256 KB on ROM 03 spanning `$FC–$FF`; 128 KB on ROM 01 spanning `$FE–$FF`) |

Fast RAM (banks `$00–$7F`) runs at 2.8 MHz; slow RAM (banks `$E0–$E1`) runs at 1 MHz. The shadowing hardware (`$C035`) can mirror writes from fast RAM into slow RAM so that video stays live.

### Slow-RAM Video and State (bank `$E1` / `$E0`)

| Range | Contents |
|-------|----------|
| `$E0/0400–$07FF` | Displayed 40-column text (the address the video hardware actually scans) |
| `$E0/1D00–$1DFF` | Desk Manager state (must be preserved across CDA entry/exit) |
| `$E1/02C0` | 256-byte firmware mirror of battery RAM (`BRAMBUFFER`) |
| `$E1/2000–$9CFF` | Super Hi-Res frame buffer (32 KB) |
| `$E1/9D00–$9DFF` | Scan-line Control Bytes (SCBs) |
| `$E1/9E00–$9FFF` | Color palettes — 16 palettes of 16 colors |

### Key Hardware Registers

| Address | Name | Function |
|---------|------|----------|
| `$C000` | KBD / CLR80COL | Keyboard data (read) / clear 80STORE (write) |
| `$C019` | RDVBL | Vertical-blank status; bit 7 = 1 during VBL on the IIgs — inverted relative to the Apple IIe's RDVBLBAR, whose bit 7 = 0 during VBL |
| `$C022` | TBCOLOR | Text foreground/background color |
| `$C025` | KEYMODREG | Keyboard modifier flags |
| `$C029` | NEWVIDEO | Super Hi-Res mode control |
| `$C033` | CLOCKDATA | Clock/BRAM serial data register |
| `$C034` | CLOCKCTL | Clock control plus border color |
| `$C035` | SHADOW | RAM shadowing control |
| `$C036` | CYAREG | Speed control (2.8 MHz / 1 MHz) |
| `$C03C–$C03F` | SOUNDCTL/DOC | Ensoniq ES5503 sound-chip interface |

---

## GS Battery RAM

The IIgs holds 256 bytes of battery-backed CMOS RAM inside its clock/calendar chip, retained by an on-board 3.6 V lithium cell while the machine is off. It stores control-panel settings, toolbox preferences, network configuration, accessibility options, and the boot-OS choice. The firmware copies BRAM into the slow-RAM mirror `BRAMBUFFER` at `$E1/02C0` during boot for fast read access; system software should go through the toolbox parameter calls rather than poking that buffer. Full expansion in [GS Battery RAM](<GS Battery RAM.md>).

### Access

| Call | MiscTool function | Behavior |
|------|-------------------|----------|
| `WriteBRam` | `$0903` | Write a raw byte range |
| `ReadBRam` | `$0A03` | Read a raw byte range |
| `WriteBParam` | `$0B03` | Write one logical parameter byte (updates checksum) |
| `ReadBParam` | `$0C03` | Read one logical parameter byte (handles ROM 03 remapping, checksum-safe) |

Standard control-panel parameters occupy logical bytes `$00–$51` and are covered by the published parameter table. The registry below documents the *additional* locations at `$52` and above.

### Extended Locations

| Location | Purpose |
|----------|---------|
| `$52` | Disk Eject 1 |
| `$53` | Disk Eject 2 |
| `$54` | Clear RAM on next Reset |
| `$55` | Boot delay, in seconds |
| `$56` | Acceleration / CPU-speed setting |
| `$57` | Maximum CPU speed cap |
| `$58` | ROM 03 "new Slot 1" configuration |
| `$59` | ROM 03: bit 7 auto-installs the Visit-Monitor and Memory-Peeker CDAs at boot |
| `$5A` | Keyboard translation table selection (Event Manager) |
| `$5B` | CloseView accessibility settings (see bit table) |
| `$5C–$5D` | Unassigned (no documented use) |
| `$5E` | `AUG_Param` miscellaneous preferences (see bit table) |
| `$5F` | Toolbox miscellaneous flags, new in System 6.0 (see bit table) |
| `$60` | WaitUntil timing scale |
| `$61` | Network medium (1 = LocalTalk, 2 = EtherTalk) |
| `$62` | Boot OS (1 = GS/OS, 2 = ProDOS 8) — allocated at Mark Day's request |
| `$63–$64` | Reserved for EtherTalk network hints (requested by Mark Day; never implemented) |
| `$65` | Hierarchical-menu drag grace period, in ticks |
| `$66` | Hierarchical-menu pop-up delay, in ticks |
| `$67–$68` | Ethernet network-number hint, 16-bit (Wes Johnson) |
| `$69` | Ethernet node-number hint, 8-bit (Wes Johnson) |
| `$80` | LocalTalk AppleTalk node number |
| `$81` | GS/OS disk-cache size |
| `$84` | Read by the Device Dispatcher (`config_ram`); purpose undocumented even in the period notes |
| `$A1–$B6` | Observed to be overwritten by at least one non-conforming application; treat as unsafe |
| `$FC–$FF` | Checksum over the other bytes |

### `$5B` — CloseView (screen magnification)

| Bits | Mask | Meaning |
|------|------|---------|
| 0–3 | `cvPowerMask` | Magnification power (zoom level) |
| 4 | `cvUseKeys` | Keyboard shortcuts enabled |
| 5 | `cvMagnify` | Magnification currently active |
| 6 | `cvInvert` | Inverted-color display |
| 7 | `cvEnabled` | CloseView master enable |

### `$5E` — `AUG_Param`

| Bits | Meaning |
|------|---------|
| 0 | Set to disable closed captioning (Video Overlay Card) |
| 1 | Set for standard time; clear for daylight saving time |
| 2 | Set to disable automatic DST; clear to enable it |
| 3–4 | Menu-item blink count (0–3) |

### `$5F` — Toolbox miscellaneous (System 6.0+)

| Bits | Meaning |
|------|---------|
| 7–6 | Initialization signature; must read binary `10` (default byte value `$81`) |
| 5–4 | Reserved |
| 3 | Suppress AppleTalk configuration warnings (added for 6.0.1) |
| 2 | Have QDStartUp call `SetIntUse(0)` |
| 1 | Suppress the ShowBootInfo boot icons |
| 0 | Alphabetize desk-accessory lists |

The default value `$81` therefore reads as "initialized, desk-accessory lists alphabetized." If bits 7–6 are not `10`, the system reinitializes the byte to defaults.

### ROM 03 Logical-to-Physical Remapping

ROM 03 reorganized the physical CMOS layout while keeping the logical byte numbers stable for software. The relevant remap entries:

| Logical | Physical | Parameter |
|---------|----------|-----------|
| `$52` | `$32` | Disk Eject 1 |
| `$53` | `$33` | Disk Eject 2 |
| `$54` | `$38` | Clear RAM on next Reset |
| `$55` | `$3B` | Boot delay |
| `$56` | `$3C` | Acceleration |
| `$57` | `$3D` | Maximum speed |
| `$58` | `$58` | New Slot 1 (identity — no remap) |

A dead battery makes the boot-time checksum fail, at which point BRAM is reset to factory defaults and the first-time setup screen appears — which is why a failing cell makes the machine forget its settings on every power-up. ROM 01 uses a simpler direct mapping; the toolbox parameter calls hide the difference, so software should always go through them.

---

## GS Resource Types

Globally registered resource type numbers for the Resource Manager (Tool #30). Resources are named, typed data blocks stored in a file's resource fork and loaded on demand. Full expansion in [GS Resource Types](<GS Resource Types.md>).

### Type-Number Ranges

| Range | Allocation |
|-------|------------|
| `$0000` | Illegal (reserved) |
| `$0001–$7FFF` | Application-defined (local scope) |
| `$8000–$BFFF` | Apple Engineering (global scope) |
| `$C000–$CFFF` | Apple DTS (third-party registration) |
| `$D000–$D7FF` | The Foundation (Marc Wolfgram) |
| `$D800–$DFFF` | A2PRO (allocated 30 Mar 1995) |
| `$E000–$FFFF` | Reserved for future allocation (never assigned) |

### Apple Engineering Types (`$8000–$BFFF`)

| Type | Name | Description |
|------|------|-------------|
| `$8001` | rIcon | 32×32 icon image and mask |
| `$8002` | rPicture | QuickDraw II Picture (recorded drawing commands) |
| `$8003` | rControlList | List of control-template resource IDs |
| `$8004` | rControlTemplate | Single control definition |
| `$8005` | rC1InputString | GS/OS Class 1 input string (`dataIsC1Input`; supplies text to a TextEdit/LineEdit field) |
| `$8006` | rPString | Pascal string (length byte + characters) |
| `$8007` | rStringList | List of Pascal strings |
| `$8008` | rMenuBar | Complete menu-bar definition |
| `$8009` | rMenu | Single menu definition |
| `$800A` | rMenuItem | Single menu-item definition |
| `$800B` | rTextForLETextBox2 | Text content for a TextBox2 control |
| `$800C` | rCtlDefProc | Custom control-definition procedure (CDEF code) |
| `$800D` | rCtlColorTbl | Control color table |
| `$800E` | rWindParam1 | Window parameter record (format 1) |
| `$800F` | rWindParam2 | Window parameter record (format 2) |
| `$8010` | rWindColor | Window color table |
| `$8011` | rTextBlock | TextEdit character data |
| `$8012` | rStyleBlock | TextEdit style-run data |
| `$8013` | rToolStartup | Required-tools startup record |
| `$8014` | rResName | Resource-name record |
| `$8015` | rAlertString | Alert text with formatting/substitution codes |
| `$8016` | rText | Raw text (no formatting) |
| `$8017` | rCodeResource | Generic loadable 65816 code |
| `$8018` | rCDEVCode | Control-panel device (CDev) code |
| `$8019` | rCDEVFlags | CDev configuration flags |
| `$801A` | rTwoRects | Source/destination rectangle pair |
| `$801B` | rFileType | File-type to icon/name mapping |
| `$801C` | rListRef | List-control data reference |
| `$801D` | rCString | C-format (null-terminated) string |
| `$801E` | rXCMD | HyperCard IIgs external command |
| `$801F` | rXFCN | HyperCard IIgs external function |
| `$8020` | rErrorString | Error-code to message mapping |
| `$8021` | rKTransTable | Keyboard translation table |
| `$8022` | rWString | Word string (16-bit length prefix) |
| `$8023` | rC1OutputString | GS/OS Class 1 output string (`dataIsC1Output`; receives edited text from a TextEdit/LineEdit field) |
| `$8024` | rSoundSample | Digitized 8-bit PCM audio (Ensoniq DOC) |
| `$8025` | rTERuler | TextEdit ruler (margins, tabs, justification) |
| `$8026` | rFSequence | Font sequence |
| `$8027` | rCursor | Custom cursor (16×16 image + mask + hot spot) |
| `$8028` | rItemStruct | Dialog-item structure |
| `$8029` | rVersion | Version information (shown in Get Info) |
| `$802A` | rComment | File comment text |
| `$802B` | rBundle | File-type to icon mapping (Mac BNDL analog) |
| `$802C` | rFinderPath | GS/OS pathname |
| `$802D` | rPaletteWindow | Floating tool-palette definition |
| `$802E` | rTaggedStrings | Tag-to-string key/value pairs |
| `$802F` | rPatternList | Collection of 8×8 fill patterns |
| `$8102` | — | Internal HyperCard IIgs use (added 6 Mar 1993) |

### Apple DTS Types (`$C000–$CFFF`)

| Type | Name | Description |
|------|------|-------------|
| `$C001` | rRectList | Array of rectangles |
| `$C002` | rPrintRecord | Saved print configuration |
| `$C003` | rFont | Bitmap or outline font |

### Teach Document Types (`$7xxx`)

Teach — the System 6.0 sample text editor — keeps its own per-document metadata in the low, application-defined `$7xxx` slice of a document's resource fork. Type `$7001` holds the saved window frame (position and size) so a document reopens exactly where it was left. The block above it, `$7100–$7FFF`, is left open for third-party Teach add-ons; since those numbers are first-come with no central registrar, an extension should first read a resource's name record (`rResName`, type `$8014`) and confirm the resource is its own before acting on the contents.

---

## GS Request Codes

Globally registered SendRequest codes for inter-process communication. SendRequest / AcceptRequests are Tool Locator (Tool #1) facilities — the IIgs analog of Apple Events. Full expansion in [GS Request Codes](<GS Request Codes.md>).

### Numbering Convention

| Range | Allocation |
|-------|------------|
| `$0000–$7FFF` | Globally defined (listed below) |
| `$00xx` | Miscellaneous system events |
| `$01xx` | Reserved for the Finder |
| `$TTxx` | High byte = the tool set that mainly sends the code |
| `$7F00–$7FFF` | A2PRO third-party allocation |
| `$8000–$FFFF` | Private codes within a named request-procedure domain |

By convention a code's high byte is the sending tool set and its low byte can echo the toolbox function number — for example DeskStartUp (Desk Manager function `$02`) sends `$0502`. The highest tool-set number the period registry recorded was `$26` (MIDI Synth, Tool #38), so new global codes are best allocated downward from `$7FFF` to stay clear; it is that numeric boundary, not any particular tool label, that governs safe allocation (Media Control is a higher tool set still, `$29`, Tool #41).

### System Codes (`$00xx`)

| Code | Name | Sent when |
|------|------|-----------|
| `$0001` | systemSaysBeep | SysBeep2 is called |
| `$0002` | systemSaysUnknownDisk | HandleDiskInsert cannot identify an inserted disk |
| `$0003` | srqGoAway | System asks a process to quit |
| `$0004` | srqGetrSoundSample | Retrieve sound-sample data |
| `$0005` | srqSynchronize | Coordinate/flush before a transition |
| `$0006` | srqPlayrSoundSample | Play a sound sample |
| `$0008` | systemSaysNewDeskMsg | Desktop pattern/picture changed (Window Manager) |
| `$000C` | systemSaysDoClipboard | On-demand clipboard conversion (added 6.0.1) |
| `$000D` | systemSaysForceUndim | Force the screen to un-dim (added 6.0.1) |
| `$000E` | systemSaysEjectingDev | A device is being ejected |
| `$0010` | srqOpenOrPrint | Open/print files (the list arrives via Message Center `$0011`) |
| `$0011` | srqQuit | Application quit request |

### Finder Codes (`$01xx`)

| Code | Name | Sent when |
|------|------|-----------|
| `$0100` | finderSaysHello | Finder has launched |
| `$0101` | finderSaysGoodbye | Finder is quitting |
| `$0102` | finderSaysSelectionChanged | The selection changed |
| `$0103` | finderSaysMItemSelected | A Finder menu item was chosen |
| `$0104` | finderSaysBeforeOpen | About to open the selected item |
| `$0105` | finderSaysOpenFailed | An open failed |
| `$0106` | finderSaysBeforeCopy | A copy is about to begin |
| `$0107` | finderSaysIdle | Finder idle time |
| `$0108` | finderSaysExtrasChosen | An Extras-menu item was chosen |
| `$0109` | finderSaysBeforeRename | A rename is about to begin |
| `$010A` | finderSaysKeyHit | A key was pressed with the Finder frontmost |

### Other Tool-Set Codes

| Code | Name | Origin |
|------|------|--------|
| `$0502` | systemSaysDeskStartUp | Desk Manager environment started |
| `$0503` | systemSaysDeskShutDown | Desk Manager environment shutting down |
| `$051E` | systemSaysFixedAppleMenu | Apple menu rebuilt |
| `$0F01` | systemSaysMenuKey | Menu keyboard equivalent pressed (Menu Manager) |
| `$1201` | systemSaysGetSysIcon | GetSysIcon requests a custom system icon (QDAux, added 6.0.1) |

---

## GS Scrap Types

Globally registered clipboard format numbers for the Scrap Manager (tool `$16`, 22 decimal). Multiple formats can coexist on the clipboard; a receiver pastes the richest format it understands. Full expansion in [GS Scrap Types](<GS Scrap Types.md>).

| Type | Name | Description |
|------|------|-------------|
| `$0000` | textScrap | Raw ASCII text; CR (`$0D`) line endings |
| `$0001` | picScrap | QuickDraw II Picture (Mac PICT analog) |
| `$0002` | sampledSoundScrap | Digitized audio in rSoundSample format |
| `$0064` | teStyleScrap | TextEdit style-run information (pairs with textScrap) |
| `$1601` | otherScrap | HyperCard general stack objects |
| `$1602` | buttonScrap | HyperCard button object |
| `$1603` | fieldScrap | HyperCard text-field object |
| `$1604` | cardScrap | Entire HyperCard card |
| `$1605` | cardPicScrap | HyperCard card-layer graphics |
| `$1606` | bkgndScrap | HyperCard background |
| `$1607` | bkgndPicScrap | HyperCard background-layer graphics |
| `$4945` | iconScrap | Icon image and mask (rIcon format; ASCII "IE") |
| `$8001` | maskScrap | Icon mask |
| `$8002` | colorTableScrap | Super Hi-Res color palette |
| `$8003` | resourceRefScrap | Reference to a resource (type + ID) |
| `$8006` | rPString | Pascal-format string (matches the rPString resource type number) |
| `$7000–$7FFF` | — | A2PRO third-party allocation (individual assignments tracked on GEnie) |

The two core formats — text (`$0000`) and picture (`$0001`) — are the universally supported ones; the HyperCard IIgs object types (`$16xx`) entered the registry with HyperCard IIgs 1.1.

---

## GS Message Types

Statically assigned Message Center message-type numbers. Unlike synchronous SendRequest, the Message Center is a persistent mailbox: messages remain until consumed, carry arbitrary data blocks, and are how the Finder hands launch parameters to an application. MessageCenter is toolbox call `$1501` and MessageByName is `$1701` (both Tool Locator, Tool #1). Full expansion in [GS Message Type List](<GS Message Type List.md>).

### Static Types (`$0001–$7FFF`)

| Type | Description |
|------|-------------|
| `$0001` | Pascal-string open/print pathnames (System 5.0) |
| `$0002` | Desktop pattern or picture (Window Manager; written by the General control panel) |
| `$0003` | Finder front-window state |
| `$0004` | Reserved for the Menu Manager — unreliable due to a tracking bug; not used in practice |
| `$0005` | CDA toolbox-vector chaining (e.g. Scrambler) |
| `$0006` | Event Manager default mouse position (added 6.0) |
| `$0007` | SetStart utility (Greg Branche) |
| `$0011` | GS/OS-string open/print pathnames (System 6.0; check this before `$0001`) |
| `$0023` | FastFont handle (first two bytes are a staleness signature) |
| `$0024` | Video Overlay tool set (36 decimal) |
| `$0044` | AppleShare selected file server (`MySrvrMessID`) |
| `$0046` | AppleShare auto-mount volume list (`MyVolMessID`) |
| `$0088` | Network-boot subsystem configuration |

### Dynamic Types (`$8000–$FFFF`)

`MessageByName` maps a unique Pascal-string name (e.g. `"\pMyCompany.MyApp.prefs"`) to a type in this range via a name lookup — scanning the queue for a matching name and allocating the next free ID when none exists — consistent within a boot session; static values must never be placed here. Two historical exceptions are recorded for completeness, not as patterns to imitate:

| Type | User | Note |
|------|------|------|
| `$B002` | Memory Manager | Obsolete internal RAM-based loader |
| `$B0B0` | Claris AppleWorks GS | A fixed value hard-placed in the dynamic range for inter-module communication |

---

## GS Supervisory Driver IDs

Supervisory drivers sit between GS/OS and device drivers to arbitrate shared hardware (a serial channel, a SCSI bus). The Device Dispatcher builds an 8-byte-per-entry table indexed by driver ID at boot, so IDs are kept low to conserve table space (the practical ceiling is on the order of 1024 entries). Full expansion in [GS Supervisory Driver IDs](<GS Supervisory Driver IDs.md>).

| ID | Driver | Notes |
|----|--------|-------|
| `$0001` | SCC Manager (AppleTalk supervisory driver) | Arbitrates the Zilog Z8530 SCC (`$C038–$C03B`) between LocalTalk/AppleTalk and serial drivers |
| `$0002` | SCSI Manager | Arbitrates the NCR 5380 on the Apple II High-Speed SCSI Card, driven by the card's DMA logic — the DMA capability that distinguishes it from the earlier PIO Apple II SCSI Card and is the source of its well-known DMA-vs-memory-card compatibility constraints |
| `$0010–$001F` | A2PRO allocation block | Sixteen IDs granted to A2PRO for third-party distribution (30 Mar 1995) |
| `$0020` | RAMFast SCSI interface | CV Technologies / Sequential Systems card with an on-board 65C816 and cache RAM (Jawaid Bazyar, 23 Sep 1993) |
| `$0021` | Third-party serial communications manager | Enhanced serial-port management (Jawaid Bazyar, 23 Sep 1993) |

---

## GS Analyzer Triggers

A catalog of the store-to-ROM trigger points Apple's engineers used to drive a logic analyzer during system-software development. Writing a known value to a ROM address has no effect on ROM contents, but the write cycle (address bus + data bus + write strobe) is visible to a logic analyzer, giving a non-intrusive hardware breakpoint that never halts the 65816. Full expansion in [GS Analyzer Triggers](<GS Analyzer Triggers.md>).

### ROM-Resident Trigger Points

| Code location | Trigger address | Meaning |
|---------------|-----------------|---------|
| `$FD/9152` | `$FD/9094` | CtlStartUp resolved the drag-rectangle pointer (low word) |
| `$FD/9157` | `$FD/9096` | CtlStartUp resolved the drag-rectangle pointer (high word) |
| `$FC/0635` | `$FE/FFF8` | DisposeDebugLoc — freed block address, low |
| `$FC/063B` | `$FE/FFFA` | DisposeDebugLoc — freed block address, high |
| `$FC/056D` | `$FE/FFFC` | NewDebugLoc — new allocation address, low |
| `$FC/0573` | `$FE/FFFE` | NewDebugLoc — new allocation address, high |
| `$FE/C538` | `$FF/0010` | Text Tool Set (ROM 03) exiting |
| `$FE/8906` | `$FF/3000` | QuickDraw chose a non-rectangular draw path |
| (varies) | `$FC/4242` | GS/OS call returning a nonzero error (added 6.0.1d14) |

The `NewDebugLoc` / `DisposeDebugLoc` high-word trigger entries (`$FE/FFFE` and `$FE/FFFA`) are the matching *base* addresses (`$FE/FFFC` and `$FE/FFF8`) plus two. The `$4242` value spells "BB" in ASCII, chosen to stand out on an analyzer display; other recognizable markers used in the RAM-resident triggers include `$1234`, `$6789`, and `$DCBA`.

RAM-resident trigger points (for GSBug, the Finder, TextEdit, QDAux's iDrawCursor, the SCSI Manager/driver entry-exit pairs, the DOS 3.3 FST, and the GS/OS kernel) also exist but their code addresses depend on load configuration and are recorded only as historical reference.

---

## GS SysBeep2 Codes

Sound-event codes for SysBeep2, the System 6.0 replacement for the original single SysBeep. SysBeep2 is a Miscellaneous Tool Set call (tool `$03`, function `$38`, i.e. the toolbox word `$3803`); the Sound control panel maps each event code to a user-selected sound played through the Ensoniq ES5503 DOC. Full expansion in [GS SysBeep2 Codes](<GS SysBeep2 Codes.md>).

### Parameter Word

| Bits | Flag | Meaning |
|------|------|---------|
| 15 | sbSilence (`$8000`) | Suppress the default beep when no sound is assigned |
| 14 | sbDefer (`$4000`) | Defer playback until the next GetNextEvent |
| 13–0 | — | Sound-event code (`$0000–$3FFF`) |

### Representative Event Codes

| Code(s) | Group | Examples |
|---------|-------|----------|
| `$0000–$000F` | Alert / feedback | sbAlertStage0–3, sbOutsideWindow, sbOperationComplete, sbBadKeypress, sbBadInputValue, sbInputFieldFull, sbOperationImpossible, sbOperationFailed |
| `$0010–$003F` | System events | sbGSOStoP8, sbP8toGSOS, sbDiskInserted/Ejected, sbSystemShutdown, sbDiskRequest, sbSystemStartup, sbSystemRestart, sbBadDisk, sbKeyClick |
| `$0040–$004F` | Finder | sbWhooshOpen, sbWhooshClosed, sbFillTrash, sbEmptyTrash |
| `$0050–$005F` | Alert window | sbAlertWindow, sbAlertStop, sbAlertNote, sbAlertCaution |
| `$0060–$006F` | Screen saver | sbScreenBlanking, sbScreenUnblanking |
| `$0100+` | Application | sbYouHaveMail |
| `$0E00–$0EFF` | Error window | `$0Exx` maps GS/OS errors `$0000–$00FF`; `$0EFF` covers `$0100–$FFFF` |
| `$0F90–$0FFF`, `$1E00–$1FFF` | A2PRO | Third-party sound-event allocations |
| `$1000–$1FFF` | Third-party general | Non-A2PRO third-party events |

The `$2000–$3FFF` band stayed unallocated through the end of IIgs development. Events flagged for visual indication flash the screen border when that accessibility option is on; only events flagged for the popup appear as user-configurable entries in the Sound control panel.

---

## System Versions and Codenames Referenced

| Version | Identity |
|---------|----------|
| ROM 01 | Original IIgs ROM — 128 KB at `$FE/0000–$FF/FFFF` |
| ROM 03 | Upgraded IIgs ROM — 256 KB at `$FC/0000–$FF/FFFF`, more tools in ROM |
| System 5.0 / 5.0.3 | Earlier GS/OS releases (the `$0001` open/print message dates from here) |
| System 6.0 | Development codename "SpongeBoy"; introduced SysBeep2, hierarchical menus, Teach, floating palettes |
| System 6.0.1 | Development codename "SpongeMan"; latest release covered — added systemSaysDoClipboard, systemSaysForceUndim, systemSaysGetSysIcon, and the GS/OS error-return trigger |

## Engineer Attribution (Honored Fact)

The individuals credited across the source registries, preserved here as historical fact:

| Person | Contribution recorded in these registries |
|--------|-------------------------------------------|
| Dave Lyons (Apple II DTS) | Primary compiler/registrar of nearly all of these registries, 1991–1995 |
| Mark Day | Boot-OS parameter (`$62`) and the requested-but-unused network-hint bytes (`$63–$64`) |
| Wes Johnson | Ethernet network/node hint BRAM bytes (`$67–$69`) |
| Jawaid Bazyar | RAMFast (`$0020`) and third-party serial (`$0021`) supervisory drivers; also authored GNO/ME |
| Greg Branche | SetStart utility (message `$0007`) |
| Marc Wolfgram | The Foundation framework (resource types `$D000–$D7FF`) |
| Tim Tobin / "Lunatic Bruce E'Sex" (A2PRO) | Community allocation authority for the March-1995 third-party ranges |

## Modification History

The dated milestones from the underlying registries, preserved as honored attribution to the development-era record:

| Date | Registry | Change |
|------|----------|--------|
| 7-Feb-91 | Battery RAM | Initial release |
| 7-Feb-91 | Message Types | Initial release |
| 24-Feb-91 | Message Types | Added message `$0006` (Event Manager) |
| 22-Feb-92 | Battery RAM | Documented `$5F` bits 1–2 |
| 6-Apr-92 | Battery RAM | Allocated `$63–$64` for EtherTalk |
| 4-Jun-92 | Battery RAM | Allocated `$65`, hierarchical-menu drag delay |
| 8-Jun-92 | Battery RAM | Allocated `$66`, hierarchical pop-up delay |
| 3-Sep-92 | Request Codes | Created from the 6.0 interface files (plus 6.0.1 material) |
| 8-Sep-92 | Request Codes | Added systemSaysDoClipboard |
| 17-Sep-92 | Battery RAM | Note on the mysterious `$84` |
| 21-Oct-92 | Battery RAM | Corrected `$61`; reserved `$5F` bit 3 |
| 21-Oct-92 | Resource Types | Created from the 6.0 interface files |
| 21-Oct-92 | Request Codes | Added srqQuit and srqOpenOrPrint |
| 21-Oct-92 | Message Types | Noted `$0088` network start; added `$0011` and `$B002` |
| 14-Dec-92 | Scrap Types | First registered |
| 12-Feb-93 | Battery RAM | Revision |
| 6-Mar-93 | Resource Types | Added `$8102` (HyperCard IIgs) |
| 6-Mar-93 | Scrap Types | Added HyperCard IIgs 1.1 object types |
| 22-Sep-93 | Supervisory Driver IDs | Registry opened |
| 23-Sep-93 | Supervisory Driver IDs | RAMFast (`$0020`) and third-party serial (`$0021`) |
| 3-Sep-93 | SysBeep2 Codes | Created (from 6.0.1 MiscTool.h and the System 6.0 Programmer's Reference) |
| 30-Mar-95 | All registries | A2PRO third-party range allocations |

## Provenance and basis

The facts recorded here — ROM and RAM addresses, tool/type/error/request numbers, version
numbers, release dates, and the names of the Apple engineers who wrote this software — are not
copyrightable, and are set down with honored attribution to their Apple development-era origin
(long-abandoned Apple IIgs system software, ~1986–1993). The wording, structure, and descriptions
throughout are our own.

Numeric addresses and constants that also appear in our own in-tree ROM disassembly tables (under
`docs/rom/bank_*/` and the GS/OS equate tables under `docs/api/gsos/`) are corroborated there and
cited to those tables. Everything else — registry entries, version timelines, engineer rosters, and
descriptive context — is honored historical attribution to Apple's development-era documentation,
re-authored here in our own words rather than recovered from disassembly.

In this document, the Memory Manager debug-trigger base addresses `$FE/FFFC` (`NewDebugLoc`) and `$FE/FFF8` (`DisposeDebugLoc`) are corroborated in `docs/rom/bank_fe/memory_manager/EQUATES.md`.

---

*Documentation Version: 1.0*
*Last Updated: 2026-07-14*
*Quality Level: 5/5*

## JSON Annotation

```json
{
  "component_id": "GSINFO_REFERENCE",
  "tool_number": "N/A",
  "quality_level": 5,
  "sourcing": "honored Apple development-era attribution; numeric addresses/constants corroborated in in-tree docs/rom/bank_* and docs/api/gsos tables; wording our own",
  "coverage": {
    "memory_map": "summary",
    "battery_ram": "complete",
    "resource_types": "complete",
    "request_codes": "complete",
    "scrap_types": "complete",
    "message_types": "complete",
    "supervisory_driver_ids": "complete",
    "analyzer_triggers": "summary",
    "sysbeep2_codes": "summary",
    "rom_disassembly_corroborated": true
  }
}
```
