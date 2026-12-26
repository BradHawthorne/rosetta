# GS Analyzer Triggers

## Overview

This reference catalogs the ROM and RAM addresses that Apple IIgs system-software
engineers used as logic-analyzer trigger points while developing and debugging the
toolbox and GS/OS. The idea is deliberately simple: write a known value to a fixed
ROM address, and the resulting bus cycle becomes a hardware breakpoint that a logic
analyzer can latch onto without ever stopping the 65816.

## Why Store Into ROM?

ROM is read-only, so a store to a ROM address changes nothing in memory. What it
*does* do is drive a specific, recognizable write cycle onto the address and data
buses. A logic analyzer watching those buses can be armed to fire the moment it sees
that exact address/value pair. Because the store completes at full CPU speed and has
no side effects, the technique gives developers several things at once:

- Execution tracing that never perturbs timing or program state
- Hardware breakpoints that do not halt or single-step the processor
- Timing measurements across a region of code (arm on the entry marker, stop on the
  exit marker)
- A window into memory-manager activity, by tagging each allocation and disposal

This was a standard embedded-debugging idiom of the era, and the IIgs firmware team
leaned on it throughout the toolbox and OS.

## How the Technique Works

A `STA` (store accumulator) instruction targeting a ROM address produces a normal
write bus cycle. On that cycle the analyzer sees three things line up:

1. The address bus presents the ROM address being "written."
2. The data bus presents the value in the accumulator.
3. The write strobe asserts.

Configure the analyzer to trigger on that combination and it captures the exact
moment the marked code path executes. Since the value written is chosen to be
distinctive (often a memorable hex pattern), a developer can spot the event at a
glance on the analyzer display.

## Reading an Entry

Each row records a store and what it signifies:

```
BB/AAAA   BB/AAAA   description
  │         │           │
  │         │           └─ the event this marker announces
  │         └───────────── ROM address written to (the trigger the analyzer watches)
  └─────────────────────── address of the STA instruction that performs the store
```

The first column is where the store lives in code; the second is the fixed ROM
address it writes to; the third is the meaning we assign to that path.
Addresses use the 65816 `bank/offset` form (24-bit).

## ROM-Based Trigger Points

These live in ROM, so they are stable across every boot on a given ROM revision.

### Control Manager — Tool #16 ($10)

`CtlStartUp` is the Control Manager's startup entry. `DragRectPtr` is the pointer to
the rectangle that bounds control-drag operations; startup resolves it and marks the
event so the analyzer can confirm the pointer was established.

| Code Location | Trigger | Meaning |
|---------------|---------|---------|
| $FD/9152 | $FD/9094 | Control Manager startup resolved the drag-bounds rectangle pointer (low word) |
| $FD/9157 | $FD/9096 | Same event, high word of the pointer (offset +2) |

The Control Manager resides in ROM bank $FD, matching where our disassembly places
these code and trigger addresses (`rom/bank_fd/control_manager/`).

### Memory Manager — Tool #2 ($02)

The Memory Manager tags every allocation and disposal so the analyzer can follow the
lifetime of each block. `NewDebugLoc` fires on allocation (`NewHandle`/`NewPointer`);
`DisposeDebugLoc` fires on disposal. Each writes a full 24-bit block address as a
low-word/high-word pair.

| Code Location | Trigger | Meaning |
|---------------|---------|---------|
| $FC/056D | $FE/FFFC | Allocation marker (`NewDebugLoc`) — new block address, low word |
| $FC/0573 | $FE/FFFE | Allocation marker (`NewDebugLoc+2`) — new block address, high word |
| $FC/0635 | $FE/FFF8 | Disposal marker (`DisposeDebugLoc`) — disposed block address, low word |
| $FC/063B | $FE/FFFA | Disposal marker (`DisposeDebugLoc+2`) — disposed block address, high word |

Watching the allocation and disposal streams together makes use-after-free and
double-dispose bugs visible. The Memory Manager lives in ROM bank $FC
(`rom/bank_fc/memory_manager/`), consistent with these code addresses.

### Text Tool Set — Tool #12 ($0C)

A single marker announces that the Text Tool Set is returning to its caller. The
"ROM 3" qualifier ties it to the final shipped ROM revision (see *ROM Revisions*).

| Code Location | Trigger | Meaning |
|---------------|---------|---------|
| $FE/C538 | $FF/0010 | Text Tool Set returning to caller (ROM 03 build) |

This code sits in ROM bank $FE, consistent with where our tables place the Text Tool
Set — but only the bank-$FE placement is corroborated by our disassembly, which
covers $FEA200–$FEA9FF (`rom/bank_fe/text_tools/`). The specific $FE/C538 marker
address falls outside that disassembled range, so tying $FE/C538 to the Text Tool Set
is honored historical attribution rather than an in-tree corroboration.

### QuickDraw II — Tool #4 ($04)

QuickDraw marks the transition into its region-clipped (non-rectangular) drawing
path. That path is far more expensive on the 65816 than simple rectangular fills, so
the marker doubles as a hot-spot flag when profiling screen output.

| Code Location | Trigger | Meaning |
|---------------|---------|---------|
| $FE/8906 | $FF/3000 | QuickDraw entered the non-rectangular (region-clipped) draw path |

### GS/OS Error Return (6.0.1d14 and later)

Added during System 6.0.1 development (developer build d14), this marker fires
whenever any GS/OS call returns to its caller with a nonzero error code — a cheap way
to catch unexpected failures during testing without instrumenting each call site.

| Code Location | Trigger | Meaning |
|---------------|---------|---------|
| (varies) | $FC/4242 | A GS/OS call is exiting with a nonzero error result |

The value $4242 reads as "BB" in ASCII, chosen because it stands out clearly on an
analyzer display. The GS/OS call dispatcher is covered under `api/gsos/OS/`.

## RAM-Based Trigger Points (Session-Specific / Historical)

The markers below were placed in code that loads into RAM. Their code-location
addresses were only valid during the specific debugging sessions in which they were
captured — GS/OS, tools, drivers, and applications load to different addresses on
each boot depending on installed RAM, active drivers, and system configuration. They
are preserved here as a historical record of what was being traced, not as addresses
to reuse. (Note that several of these reuse the same trigger addresses across
different subsystems; that is harmless, since only one subsystem was under
observation in any given session.)

### Video Keyboard (Accessibility Utility)

The Video Keyboard drew an on-screen keyboard for the IIgs and responded to
mouse/joystick input, serving as an accessibility aid.

| Code Location | Trigger | Meaning |
|---------------|---------|---------|
| $0B/0080 | $FC/000E | Video Keyboard |
| $0B/07C9 | $FC/0080 | Video Keyboard invoked `ReadMouse` (commonly `$2C03`), reading the pointer over the ADB |
| $0B/084E | $FC/0000 | Video Keyboard |
| $0B/088D | $FC/0002 | Video Keyboard |

`ReadMouse` reads the pointer position through the Apple Desktop Bus, which is managed by
a dedicated ADB microcontroller via the ADB GLU (General Logic Unit) — a subsystem
distinct from the Mega II. The dev-era note attributes the read to the ADB. Its Toolbox
call number is not consistent across our in-tree references — the mouse-firmware map
(`rom/bank_ff/components/mouse_firmware/EQUATES.md`) labels `$1703`, which our
Miscellaneous Tool Set dispatch table (`rom/bank_fe/misc_tools/FUNCTION_MAP.md`) instead
assigns to `GetVector`, while `ReadMouse` is more commonly documented as `$2C03` — so we
treat the specific number as honored historical attribution rather than a
disassembly-corroborated fact.

### Finder (Application)

| Code Location | Trigger | Meaning |
|---------------|---------|---------|
| $1B/F181 | $FC/0002 | Finder invoked `GetCtlValue` |

`GetCtlValue` returns a control's current value (for example, a scroll bar's
position); this row captured the Finder reading a control during one session.

### TextEdit — Tool #34 ($22)

Several markers trace execution through TextEdit's internal routines.

| Code Location | Trigger | Meaning |
|---------------|---------|---------|
| $0D/173A | $FE/1202 | TextEdit internal path A |
| $0D/179A | $FE/1202 | TextEdit internal path A (second site) |
| $0D/171F | $FE/1212 | TextEdit internal path B |
| $0D/1727 | $FE/1212 | TextEdit internal path B (second site) |

### QuickDraw Auxiliary (QDAux) — Tool #18 ($12)

| Code Location | Trigger | Meaning |
|---------------|---------|---------|
| $05/5D60 | $FE/1234 | QDAux internal cursor-draw routine (`iDrawCursor`) |

The IIgs cursor is composited by XORing against the screen buffer, so drawing and
erasing use the same operation. (The dev-era notes label this tool "TS3 / Tool Set 3";
in the System 6.0.1 tool map it is QDAux, Tool #18 — see *Subsystem Index*.)

### GSBug (System Debugger)

GSBug is the machine-level IIgs debugger that runs alongside GS/OS, providing
breakpoints, memory dumps, disassembly, and register inspection for the 65816.

| Code Location | Trigger | Meaning |
|---------------|---------|---------|
| $06/2259 | $FE/1234 | GSBug |
| $06/6A20 | $FE/DCBA | GSBug |
| $06/4B09 | $FF/1234 | GSBug |
| $06/2D4F | $FF/6789 | GSBug invoked `UserShutDown` |

`UserShutDown` (a System Loader call — Loader tool set, Tool #17/$11, function $12,
"Shutdown user's segments") shuts down all segments loaded under a specific
application's memory (user) ID; GSBug uses it while dismantling the environment of a
crashed application.

### SCSI Subsystem (GS/OS Supervisory Driver)

Entry/exit marker pairs let the analyzer time SCSI operations. The SCSI Manager is
the supervisory driver (driver ID $0002); SCSIHD.Driver is the block-level hard-disk
driver above it.

| Code Location | Trigger | Meaning |
|---------------|---------|---------|
| $02/9E40 | $FF/0400 | SCSI Manager entry |
| $02/9F45 | $FF/0402 | SCSI Manager exit |
| $03/B63B | $FF/0500 | SCSIHD.Driver entry |
| $03/B6DE | $FF/0502 | SCSIHD.Driver exit (normal-completion path) |
| $03/B6EF | $FF/0502 | SCSIHD.Driver exit (alternate/error path) |

Two distinct SCSIHD exit sites suggest separate success and error return paths. The
period hardware was the NCR 5380 controller on Apple's High-Speed SCSI card; driver
sources map to `api/gsos/Drivers/SCSI.Drivers/`.

### DOS 3.3 FST (GS/OS File System Translator)

The DOS 3.3 File System Translator lets GS/OS mount and read Apple II DOS 3.3 disks
(35 tracks × 16 sectors, 140 KB).

| Code Location | Trigger | Meaning |
|---------------|---------|---------|
| $04/2DFF | $FF/0500 | DOS 3.3 FST entry |
| $04/2E9C | $FF/0510 | DOS 3.3 FST second entry (a different FST call) |

FST sources map to `api/gsos/FSTs/DOS3.3/`.

### GS/OS Kernel

| Code Location | Trigger | Meaning |
|---------------|---------|---------|
| $00/AF9C | $FF/3000 | GS/OS |
| $00/AFF0 | $FF/3000 | GS/OS |

These sit in bank $00, where the OS keeps its dispatcher and hottest routines: bank-0
addressing modes are shorter on the 65816, so placing frequently called code there
saves both bytes and cycles. The two nearby addresses are likely the entry and exit
of one key routine.

## Recognizable Marker Values

Trigger values were picked to be instantly recognizable on an analyzer readout:

| Value | Why it reads well |
|-------|-------------------|
| $1234 | Ascending nibbles — a generic debug marker |
| $4242 | Spells "BB" in ASCII |
| $6789 | Ascending decimal-looking digits |
| $DCBA | Descending nibbles |

Some trigger *addresses* also encode structure — for example the Memory Manager's
`$FE/FFF8..FFFE` block clusters allocation and disposal into adjacent slots, and the
SCSI/FST entry/exit pairs step by two (`$0400`/`$0402`, `$0500`/`$0502`).

## ROM Bank Layout

The IIgs ROM occupies the top 256 KB of the 24-bit address space (ROM 01 was 128 KB).
Grouping the trigger banks:

| Bank | Role |
|------|------|
| $FC | Core toolbox and managers — Memory Manager, ADB, Scheduler, SANE, Font, Scrap, List, LineEdit, Dialog, Sound base |
| $FD | Primary toolbox — QuickDraw, Window, Menu, Control, Event, Resource, TextEdit, plus Sound/MIDI overflow |
| $FE | Tool Locator dispatch, common strip routines, and tool-implementation overflow (including Text Tools and QuickDraw overflow) |
| $FF | Firmware and vectors — CPU vectors, Monitor/autostart, SmartPort, serial, AppleTalk |

## Subsystem Index

Every trigger belongs to a toolbox tool set, a GS/OS component, or a utility.
Tool-set numbers below are the authoritative System 6.0.1 assignments and
cross-check against [`TOOL_NUMBERING.md`](../rom/TOOL_NUMBERING.md). (Where the
dev-era notes named a tool number, a few were off — e.g. they wrote #15 for the
Control Manager and #28 for the Text Tools; the numbers here follow that
authoritative map.)

| Subsystem | Tool set / component | Triggers |
|-----------|----------------------|----------|
| Control Manager | Tool #16 ($10) | `CtlStartUp` / drag-bounds pointer |
| Memory Manager | Tool #2 ($02) | `NewDebugLoc`, `DisposeDebugLoc` |
| Text Tool Set | Tool #12 ($0C) | Text Tool Set return (ROM 03) |
| QuickDraw II | Tool #4 ($04) | non-rectangular drawing |
| QuickDraw Auxiliary (QDAux) | Tool #18 ($12) | `iDrawCursor` |
| TextEdit | Tool #34 ($22) | internal-routine tracing |
| System Loader | Tool #17 ($11) | `UserShutDown` (via GSBug) |
| GSBug (system debugger) | utility | breakpoint markers ($1234, $DCBA, $6789) |
| SCSI Manager / SCSIHD driver | GS/OS supervisory driver (driver ID $0002) + block driver | entry/exit pairs |
| DOS 3.3 FST | GS/OS File System Translator | FST entry points |
| GS/OS kernel | operating system | dispatcher markers (bank $00) |
| Video Keyboard | accessibility utility | on-screen keyboard |
| Finder | application | `GetCtlValue` |

## Hardware Context

A few period hardware details anchor the entries above:

- **ADB** (Apple Desktop Bus) carries keyboard and mouse; it is managed by a
  dedicated ADB microcontroller through the ADB GLU (General Logic Unit), a subsystem
  distinct from the Mega II. (The Mega II's only mouse tie is the classic $C041
  mouse-interrupt enable soft switch — separate from ADB.) The Video Keyboard's
  `ReadMouse` marker rides on the ADB path.
- **SCSI** used the NCR 5380 controller on Apple's High-Speed SCSI card, driven
  through the SCSI Manager supervisory driver and SCSIHD block driver.
- **Super Hi-Res** video is 320×200 or 640×200; QuickDraw's region-clipped path
  (the non-rectangular marker) is where the expensive off-rectangle blitting happens.
- **DOS 3.3 media** is 140 KB, 35 tracks × 16 sectors — the format the DOS 3.3 FST
  exists to read.

## ROM Revisions

Our ROM tables cover ROM 01, ROM 03, and the unreleased ROM 04 (Mark Twain). Apple
never shipped a "ROM 02" in the field, so the dev-era notes' "ROM 3" tag on the Text
Tool Set marker refers to the 1989 revision — the last one broadly shipped. The
256 KB ROM 03 layout ($FC0000–$FFFFFF) is what the bank assignments in this document
assume; ROM 01 (1987) was half that size, 128 KB.

## Practical Uses

1. **Memory debugging.** The `NewDebugLoc`/`DisposeDebugLoc` pair emits a full block
   address on every allocation and disposal. Correlating the two streams exposes
   leaks, use-after-free, and double-dispose faults.
2. **Timing analysis.** Entry/exit marker pairs (e.g. SCSI Manager `$0400`/`$0402`)
   let the analyzer measure how long an operation takes, at full speed.
3. **Path confirmation.** Single markers (QuickDraw's non-rectangular flag, the
   GS/OS nonzero-error flag) confirm whether an expensive or exceptional code path
   was taken.
4. **Historical study.** As a set, these entries document how the IIgs firmware team
   instrumented the system during development.

## Historical Background and Attribution

The store-into-ROM trigger technique dates to Apple IIgs system-software development
in the late 1980s and early 1990s, and reflects standard embedded-debugging practice
of the period: hardware breakpoints a logic analyzer could latch without halting the
65816. Analyzers in common use then came from HP, Tektronix, and Gould.

The specific list of trigger addresses was compiled by Apple IIgs engineer
**Dave Lyons**, who dated the source file **6 March 1993** and noted it was drawn
from his own **1990** development notes. That authorship and those dates are recorded
here as honored historical fact.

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
