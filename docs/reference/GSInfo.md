# GSInfo — Apple IIgs System Reference Tables

## Overview

This page is the index for the nine GS-series reference tables (`GS *.md`) kept in
`docs/reference/`. Each companion table is an owned, re-authored fact table covering one
slice of the Apple IIgs system: its address-space architecture, its hardware registers, or
one of the globally-coordinated identifier registries that keep system components and
third-party software from colliding.

Everything catalogued across these tables is a *fact* — a property of the machine or of the
historical allocation record — and none of it is creative expression. The two kinds of fact
are sourced differently, and that split is exactly what the **Provenance and basis** section
below sets down in full. Register addresses, ROM entry vectors, GS/OS service vectors, and the
tool numbers that also appear in our own in-tree ROM, equate, and toolbox tables (under
`docs/rom/`, `docs/api/gsos/`, and `docs/api/toolbox/`) are cross-checked there and cited to
those tables. The allocation-registry values — the resource, scrap, message, request, and
supervisory-driver numbers, the SysBeep2 codes, and the extended BRAM locations — together
with the timelines and descriptions, are honored attribution to Apple's development-era DTS
registries, re-authored in our own words rather than recovered from disassembly.

For a single-file digest that folds the essential facts of all nine tables together, see
[GSINFO_REFERENCE.md](GSINFO_REFERENCE.md); this page is the shorter index and thematic
guide.

## Tables

| Table | Covers |
|-------|--------|
| [GS Memory Map](<GS Memory Map.md>) | The full 24-bit address map ($00/0000–$FF/FFFF): banks, $C0xx softswitches, system variables, ROM entry points, and the GS/OS System Service vectors at $01/FC00 — where that map counts banks $80–$DF as fast expansion RAM, note that those banks are undecoded on stock hardware (the 8 MB fast-RAM ceiling is banks $00–$7F) and are reachable only through an accelerator or RAM-expansion product |
| [GS Battery RAM](<GS Battery RAM.md>) | Battery-backed parameter-RAM (BRAM) locations, with emphasis on the extended bytes at $52 and up (ReadBParam / WriteBParam) |
| [GS Resource Types](<GS Resource Types.md>) | Resource Manager type numbers; global assignments run $8001–$C003 within the $8000–$FFFF global half |
| [GS Request Codes](<GS Request Codes.md>) | SendRequest / AcceptRequests inter-process request codes (global range $0000–$7FFF) |
| [GS Message Type List](<GS Message Type List.md>) | Message Center message-type numbers ($0001–$7FFF static; $8000–$FFFF minted dynamically by MessageByName) |
| [GS Scrap Types](<GS Scrap Types.md>) | Clipboard scrap type numbers for inter-application data exchange |
| [GS Supervisory Driver IDs](<GS Supervisory Driver IDs.md>) | GS/OS supervisory-driver ID assignments (reached through the $01/FCA4 dispatch vector) |
| [GS SysBeep2 Codes](<GS SysBeep2 Codes.md>) | Sound-event codes for the SysBeep2 toolbox call (usable range $0000–$3FFF) |
| [GS Analyzer Triggers](<GS Analyzer Triggers.md>) | ROM/RAM store addresses used as logic-analyzer trigger points during system-software development |

## Address-Space Architecture

The IIgs 65816 reaches a 24-bit address space (16 MB) split into 256 banks of 64 KB. The
banks fall into a small number of functionally distinct regions:

| Bank range | Role |
|------------|------|
| $00 | Zero page, hardware stack, text/lo-res and hi-res screens, ProDOS/GS/OS globals, softswitches ($C0xx), language-card / ROM overlay area |
| $01 | Auxiliary RAM; 80-column text; Super Hi-Res shadow window; the GS/OS System Service vector table at $01/FC00 |
| $02–$7F | Fast application RAM managed by the Memory Manager (up to the 8 MB fast-RAM ceiling) |
| $80–$DF | Not decoded by stock hardware; available to accelerator and RAM-expansion products (period sources record the TransWarp GS accelerator claiming bank $BC) |
| $E0–$E1 | Mega II "slow" RAM: displayed video buffers, system vectors, toolbox tables, and the BRAM mirror at $E1/02C0 |
| $F0–$F7 | Third-party ROM-disk space (period-source inference; not corroborated by our in-tree ROM map, which covers only $FC–$FF) |
| $F8–$FB | ROM-tools expansion area (period-source inference; likewise uncorroborated) |
| $FC–$FF | System ROM image (256 KB on ROM 03 spanning $FC–$FF; 128 KB on ROM 01 spanning $FE–$FF) |

Fast RAM (banks $00–$7F) is clocked at 2.8 MHz; the Mega II slow-RAM banks ($E0–$E1) run at
1 MHz and are the banks the video hardware actually scans. The shadowing hardware, armed
through the SHADOW register at $C035, can mirror writes from a fast-RAM copy into the
slow-RAM display buffer so the CPU touches the screen at full speed while video still reads
the slow side.

## Identifier Allocation and Authorities

Nearly every registry here follows the same partition: low numbers are private to an
individual application (meaningful only in local scope), while high numbers are globally
coordinated so that any component can rely on their meaning. The global ranges are then
sub-divided by *who* may hand out numbers:

- **Apple Engineering** — the core system-software allocations (for example, resource types
  $8000–$BFFF).
- **Apple DTS (Developer Technical Support)** — global identifiers granted to individual
  outside developers who needed one (for example, resource types $C000–$CFFF).
- **The Foundation (Marc Wolfgram)** — a planned MacApp-style IIgs application framework,
  granted resource types $D000–$D7FF.
- **A2PRO** — the Apple II Programmers group on GEnie (contact Tim Tobin / "Lunatic Bruce
  E'Sex", `a2pro@genie.geis.com`), which took over third-party registration in March 1995 as
  Apple wound down first-party IIgs work. Its allocations span resource types $D800–$DFFF,
  request codes $7F00–$7FFF, scrap types $7000–$7FFF, SysBeep2 codes in the $0F90–$0FFF and
  $1E00–$1FFF bands, and supervisory driver IDs $0010–$001F.

### Coordination beyond fixed ranges

Two registries avoid a central registrar entirely by allocating on demand:

- **MessageByName** maps a unique name string to a message type in $8000–$FFFF, so unrelated
  developers never have to agree on a number in advance. It works by a scan-and-allocate walk
  over the message queue (a name lookup, not a hash), reusing freed IDs where they exist.
- **Named request-procedure domains** let a component register under a unique Pascal-string
  name and then define any private request codes it likes at $8000 and above, with no risk of
  colliding with anyone else's private codes.

Supervisory driver IDs are handed out from the low end on request: $0001 is the SCC
(serial/AppleTalk) Manager and $0002 the SCSI Manager, both Apple; individual third-party
grants followed (for example, the RAMFast SCSI supervisor at $0020 and a third-party Serial
Communications Manager at $0021), and the block at $0010–$001F is reserved for A2PRO to
sub-assign.

## System Versions and Codenames

| Version | Identity |
|---------|----------|
| ROM 01 | Original IIgs ROM — 128 KB at $FE/0000–$FF/FFFF |
| ROM 03 | Upgraded IIgs ROM — 256 KB at $FC/0000–$FF/FFFF, with more tools resident in ROM |
| System 5.0 / 5.0.3 | Earlier GS/OS releases (the $0001 open/print launch message dates from here) |
| System 6.0 | Development codename "SpongeBoy" (1992); introduced SysBeep2, hierarchical menus, Teach, and floating palettes |
| System 6.0.1 | Development codename "SpongeMan" (1993); the final Apple release covered here — added systemSaysDoClipboard, systemSaysForceUndim, systemSaysGetSysIcon, and the GS/OS error-return analyzer trigger |

The "SpongeBoy" and "SpongeMan" codenames are corroborated in-tree by `docs/gsos/GS.OS.md`
and by the IIgs debugger build conditionals of the same names (see `docs/reference/debugger/`).

## Cross-References Between Tables and Subsystems

The registries tie into the wider IIgs firmware, GS/OS, and toolbox documentation:

- **Memory Map** touches the firmware (serial, SmartPort, AppleTalk), GS/OS (Device
  Dispatcher, Loader, disk cache), and the toolbox (QuickDraw II, Event Manager, Memory
  Manager, Sound, Misc Tools).
- **Request Codes** are emitted and consumed by the Finder, Scrap Manager, QuickDraw
  Auxiliary (QDAux), Desk Manager, and Menu Manager.
- **SysBeep2 Codes** relate to the Sound control panel, AlertWindow, ErrorWindow, and the
  GS/OS NotifyProc mechanism.
- **Analyzer Triggers** mark code paths in the GSBug debugger context — the Memory Manager,
  QuickDraw, and the SCSI drivers among them.

## Historical Context

These registries coordinated identifier allocation across the IIgs platform through the
System 5 and System 6 era. They were compiled during Apple IIgs system development by Apple II
Developer Technical Support — principally Dave Lyons — across roughly 1991–1995, with dated
milestones tracked in each companion table's own change history. The 30 March 1995 A2PRO
allocations are notable: even after Apple had effectively ceased first-party IIgs development,
community developers were still being granted official identifier ranges for their projects.

Individual engineer credits recorded across the source registries are preserved here as
historical fact: Dave Lyons (primary compiler/registrar of nearly all of them); Mark Day (the
boot-OS parameter at BRAM $62 and the requested-but-unused network-hint bytes $63–$64); Wes
Johnson (the Ethernet network/node hint bytes $67–$69); Jawaid Bazyar (the RAMFast $0020 and
third-party serial $0021 supervisory drivers); Greg Branche (the SetStart utility behind
message type $0007); and Marc Wolfgram (The Foundation framework at resource types
$D000–$D7FF).

## Provenance and basis

The facts recorded here — addresses, tool/type/error/request/scrap numbers, version numbers,
release dates, and the names of the Apple engineers who wrote this software — are not
copyrightable, and are set down with honored attribution to their Apple development-era origin
(long-abandoned Apple IIgs system software, ~1986–1993). The wording, structure, and
descriptions throughout are our own.

Numeric addresses and constants that also appear in our own in-tree ROM disassembly tables
(under `docs/rom/bank_*/` and the GS/OS equate tables under `docs/api/gsos/`) are corroborated
there and cited to those tables. Everything else — registry entries, timelines, and
descriptive context — is honored historical attribution to Apple's development-era
documentation, re-authored in our own words rather than recovered from disassembly.

## Related References

- The nine companion fact tables linked in [Tables](#tables) above.
- [GSINFO_REFERENCE.md](GSINFO_REFERENCE.md) — the consolidated one-file digest of all nine registries.
- [ROM_MEMORY_MAP.md](../rom/ROM_MEMORY_MAP.md) — our in-tree ROM-bank layout tables (banks $FC–$FF).
- [MEMORY_ARCHITECTURE.md](../rom/MEMORY_ARCHITECTURE.md) — the wider memory-architecture write-up.
- [TOOL_NUMBERING.md](../rom/TOOL_NUMBERING.md) — the in-tree tool-set number table referenced by several of these registries.
