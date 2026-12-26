# GS Request Codes

## Overview

This reference catalogs the globally-registered SendRequest request codes that drive inter-process communication (IPC) on the Apple IIgs. SendRequest and its companion AcceptRequests are Tool Locator (Tool #1) services: a component installs a *request procedure* with AcceptRequests, and any other component can then hand that procedure a message with SendRequest. The result is an event-style notification bus that lets applications, desk accessories, inits, and the operating system itself talk to one another. It fills the same role on the IIgs that Apple Events fill on the Macintosh.

## Document Purpose

The SendRequest bus lets a component:

- Broadcast a notification to every registered listener
- Watch for a system event and step in to handle or veto it
- Expose a plug-in surface that other code can extend at run time
- Exchange messages between an application and the Finder

Because request codes are a shared, global namespace, they have to be coordinated; this file is that coordination table.

## Document Format

Each entry pairs a hexadecimal code with the symbolic constant used in source, plus a short description:

```
XXXX = requestName, description
```

Where:

- `XXXX` = the 16-bit request code, in hexadecimal
- `requestName` = the constant name that source code refers to
- The remaining text describes when the code is sent and who consumes it

## Code Numbering Convention

Globally-defined request codes occupy the range `$0000`-`$7FFF`. They are allotted along a loose, self-documenting scheme:

- **`$00xx`** — general-purpose system events with no better home
- **`$01xx`** — set aside entirely for the Finder
- **`$TTxx`** — codes chiefly emitted by tool set `TT`, where `TT` (the high byte) is that tool set's number
- **`$7Fxx`** — the third-party block, handed to A2PRO
- **`$8000`+** — off-limits globally; reserved for private use inside named domains (see below)

For a code that a specific tool set sends, the convention puts the tool set number in the high byte, and often folds the sending call's function number into the low byte. Note that this is the *reverse* of the byte order a toolbox call word uses: a call word carries the function number in its high byte and the tool set number in its low byte. So Desk Manager's DeskStartUp — function `$02` of tool set `$05`, i.e. call word `$0205` — sends request code `$0502`. The two values deliberately do not match, but the mirrored layout keeps them recognizably related.

When there is cause to open a brand-new run of codes, the safe practice is to allocate *downward* from `$7FFF`. There is a wide margin before such codes would run into a `$TTxx` tool-set code: at the time this registry was maintained the highest tool-set number assigned was `$26` (tool 38), leaving a wide span above `$26` largely unused and thus available for downward allocation. (The `$00xx` block is treated as the catch-all for one-off system codes; the Tool Locator's own codes, if it ever sends any, would land there, since `$01xx` already belongs to the Finder.)

A couple of codes carry loose ASCII mnemonics rather than tool-derived numbering: `$000D` (the ASCII code for Carriage Return) stands in for "force undim," and `$000E` (the ASCII code for Shift Out) stands in for "ejecting." These associations are a stretch and are not a pattern to imitate.

## System Request Codes ($00xx)

| Code | Name | Description |
|------|------|-------------|
| $0001 | systemSaysBeep | Emitted whenever SysBeep2 runs |
| $0002 | systemSaysUnknownDisk | Disk-insert handler found a disk no FST recognizes |
| $0003 | srqGoAway | Asks a process or application to quit |
| $0004 | srqGetrSoundSample | Ask a provider to hand back sound-sample data |
| $0005 | srqSynchronize | Coordinate/flush pending work before proceeding |
| $0006 | srqPlayrSoundSample | Play back a retrieved sound sample |
| $0008 | systemSaysNewDeskMsg | Desktop pattern or picture was replaced |
| $000C | systemSaysDoClipboard | On-demand clipboard conversion (System 6.0.1) |
| $000D | systemSaysForceUndim | Wake the screen from dimming (System 6.0.1) |
| $000E | systemSaysEjectingDev | A device is being ejected |
| $0010 | srqOpenOrPrint | Open or print files (file list arrives via Message Center $0011) |
| $0011 | srqQuit | Request that an application quit |

Notes on the individual codes:

- **`$0001` systemSaysBeep** — SysBeep2 (Miscellaneous Tool Set call `$3803`) posts this before playing its sound, so inits, CDAs, and NDAs can supply their own audio or suppress the default. A request procedure may take over the sound entirely (reporting the request as handled) or defer to the system tone.
- **`$0002` systemSaysUnknownDisk** — Raised by the system's disk-insertion handler (HandleDiskInsert) when no installed File System Translator claims a newly-inserted disk, giving a third-party FST or disk utility a chance to recognize it.
- **`$0003` srqGoAway** — A polite request for a process to shut down; the analog of the Macintosh "Quit Application" Apple Event. A well-behaved recipient saves outstanding work and releases resources.
- **`$0004` srqGetrSoundSample** — Used by the sound subsystem to pull custom sample data from a registered provider ("Getr" = get resource sound sample).
- **`$0005` srqSynchronize** — A rendezvous request; lets participants line up their state — for example, flushing outstanding I/O — before some operation continues.
- **`$0006` srqPlayrSoundSample** — The playback half that complements `$0004`: it triggers actual playback of a retrieved sample ("Playr" = play resource sound sample).
- **`$0008` systemSaysNewDeskMsg** — The Window Manager's desktop code sends this when a new desktop pattern or picture is installed, so applications can repaint or refresh accordingly.
- **`$000C` systemSaysDoClipboard** — Added for System 6.0.1 and issued by the Scrap Manager when clipboard data needs converting. It enables a *lazy* clipboard: an application keeps its data in a private form and only renders it to the standard scrap types (text, picture, etc.) when this request arrives, instead of on every Cut or Copy — a real performance win.
- **`$000D` systemSaysForceUndim** — Forces a dimmed screen back to full brightness (waking a screen blanker). In System 6.0.1 GS/OS raises it ahead of alerts, and SysBeep2 raises it as well, so the user can actually see what triggered the sound or dialog.
- **`$000E` systemSaysEjectingDev** — Announces that a device is being ejected. The disk-insertion handler sends it, and it is consumed by EasyMount 1.0 (an AppleShare volume-mounting feature) to notice when network volumes are being dismounted.
- **`$0010` srqOpenOrPrint** — Tells an application to open or print a set of files. The code itself is only the trigger; the file list travels separately through the Message Center as message type `$0011`. This is the path the Finder uses to make an application open documents that were double-clicked or dropped onto its icon.
- **`$0011` srqQuit** — A quit request sent by the Finder or another system component when the user chooses Quit or the machine is shutting down.

## Finder Request Codes ($01xx)

The whole `$01xx` range belongs to the Finder. Third-party Finder extensions register a request procedure to receive these notifications and hook into Finder behavior.

| Code | Name | Description |
|------|------|-------------|
| $0100 | finderSaysHello | The Finder has started up |
| $0101 | finderSaysGoodbye | The Finder is about to quit |
| $0102 | finderSaysSelectionChanged | The file/folder selection changed |
| $0103 | finderSaysMItemSelected | A Finder menu item was chosen |
| $0104 | finderSaysBeforeOpen | About to open the selected item |
| $0105 | finderSaysOpenFailed | An attempt to open a file failed |
| $0106 | finderSaysBeforeCopy | A copy operation is about to start |
| $0107 | finderSaysIdle | The Finder is idle |
| $0108 | finderSaysExtrasChosen | An item on the Extras menu was chosen |
| $0109 | finderSaysBeforeRename | A rename is about to start |
| $010A | finderSaysKeyHit | A key was pressed with the Finder frontmost |

Notes on the individual codes:

- **`$0100` / `$0101`** bracket the Finder's lifetime: an extension can perform Finder-specific setup on hello (install menus, patch hooks) and tear it down on goodbye (issued at shutdown, or when the Finder yields to a launched application on a system without MultiFinder).
- **`$0102` finderSaysSelectionChanged** — Fires when the highlighted file or folder changes, so an extension can refresh its own display (for instance, a floating file-info window).
- **`$0103` finderSaysMItemSelected** — Lets an extension observe or augment Finder menu choices.
- **`$0104` finderSaysBeforeOpen** — Sent immediately before the Finder launches the selected item, giving an extension the chance to cancel the open or reroute it.
- **`$0105` finderSaysOpenFailed** — Reports a failed open — wrong file type, missing application, not enough memory, and so on.
- **`$0106` finderSaysBeforeCopy** — Precedes a copy, so an extension can adjust the copy or run a pre-copy step such as a virus scan.
- **`$0107` finderSaysIdle** — Delivered during Finder idle time, a window in which an extension can run background chores such as indexing.
- **`$0108` finderSaysExtrasChosen** — Fired when the user picks an entry from the Finder's Extras menu — the menu where extensions publish their own commands.
- **`$0109` finderSaysBeforeRename** — Precedes a rename, letting an extension validate or rewrite the proposed name, or cancel outright.
- **`$010A` finderSaysKeyHit** — Delivered for each keystroke while the Finder is frontmost, enabling extension-defined keyboard shortcuts beyond the built-in set.

## Desk Manager Codes ($05xx)

| Code | Name | Description |
|------|------|-------------|
| $0502 | systemSaysDeskStartUp | Desk-accessory environment came up |
| $0503 | systemSaysDeskShutDown | Desk-accessory environment is tearing down |
| $051E | systemSaysFixedAppleMenu | The Apple (desk-accessory) menu was rebuilt |

- **`$0502` systemSaysDeskStartUp** — Sent by DeskStartUp (Desk Manager call `$0205`) once the desk-accessory environment is initialized, cueing CDAs and NDAs to do their own setup.
- **`$0503` systemSaysDeskShutDown** — The counterpart, sent by the Desk Manager's shutdown path so accessories can release resources.
- **`$051E` systemSaysFixedAppleMenu** — Sent after the Apple menu is rebuilt, which happens whenever an NDA or CDA is installed or removed. Unlike `$0502`, this code does *not* follow the function-in-low-byte convention: its low byte `$1E` (30 decimal) does not correspond to the Desk Manager's Apple-menu-fixup call, which our ROM Desk Manager call table (`docs/rom/bank_fe/desk_manager/FUNCTION_MAP.md`) places at function `$11` (FixAppleMenu, call word `$1105`) — the Desk Manager has no function `$1E` at all. The `$1E` low byte is simply the assigned request-code value.

## Menu Manager Codes ($0Fxx)

| Code | Name | Description |
|------|------|-------------|
| $0F01 | systemSaysMenuKey | A menu keyboard equivalent was typed |

- **`$0F01` systemSaysMenuKey** — Sent by the Menu Manager (Tool #15, `$0F`) when a menu-key shortcut is pressed, letting an extension intercept the shortcut before the application acts on it.

## QDAux Codes ($12xx)

| Code | Name | Description |
|------|------|-------------|
| $1201 | systemSaysGetSysIcon | Request for a custom system icon (System 6.0.1) |

- **`$1201` systemSaysGetSysIcon** — Added for System 6.0.1. GetSysIcon (QuickDraw Auxiliary, Tool #18, `$12`) posts this before falling back to a built-in icon, so an extension can return alternative icon artwork for a given file type, device, or other object. The high byte `$12` encodes the QDAux tool number (18 decimal).

## Third-Party Allocations ($7Fxx)

| Range | Allocation |
|-------|------------|
| $7F00-$7FFF | A2PRO third-party block (Tim Tobin / "Lunatic" Bruce E'Sex) |
| $8000+ | Private codes, valid only inside a named domain |

The `$7F00`-`$7FFF` block was carved off the top of the global range and handed to A2PRO for community allocation, positioned high to keep its distance from Apple's tool-set-based numbering.

## Named Domains ($8000+)

Codes at `$8000` and above have no global meaning at all — they are defined solely within a *named domain*. A component registers a request procedure under a unique Pascal-string name (for example `"~MyApp~"`) and is then free to assign any private codes it likes in this range, with no risk of colliding with anyone else's private codes.

This gives the mechanism effectively unlimited extensibility without any central coordination:

- Register the named procedure with AcceptRequests.
- Send private messages with SendRequest, passing the name together with a `$8000`+ code.

## Historical Context

The dates and attributions below record the SendRequest registry's own modification history. They are historical facts, honored as such.

- **Maintainer / registrar** — Dave Lyons of Apple's Apple II engineering group.
- **3 Sep 1992** — Registry file assembled from the System 6.0 interface files together with the new 6.0.1 additions. This baseline covers the `systemSays*` / `srq*` system codes (`$00xx`), the Finder codes (`$01xx`), the Desk Manager codes (`$05xx`), and the Menu Manager code (`$0F01`).
- **8 Sep 1992** — `systemSaysDoClipboard` (`$000C`) added (a System 6.0.1 feature).
- **21 Oct 1992** — `srqQuit` (`$0011`) and `srqOpenOrPrint` (`$0010`) added.
- **30 Mar 1995** — `$7F00`-`$7FFF` allocated to A2PRO for third-party request codes; the A2PRO contacts of record were Tim Tobin and "Lunatic" Bruce E'Sex (`a2pro@genie.geis.com`).

The remaining System 6.0.1 additions — `systemSaysForceUndim` (`$000D`) and `systemSaysGetSysIcon` (`$1201`) — belong to the same 6.0.1 wave.

## Cross-References (Emitting and Consuming Tool Sets)

The tool sets that raise or consume these codes are identified below by tool number, using the assignments in this project's ROM tool table (`docs/rom/TOOL_NUMBERING.md`). Tool numbers are given in decimal with the hexadecimal value used as the `$TTxx` high byte:

- **Tool Locator (Tool #1, `$01`)** — hosts SendRequest and AcceptRequests
- **Miscellaneous Tool Set (Tool #3, `$03`)** — SysBeep2 (call `$3803`) raises systemSaysBeep (`$0001`); the disk-insertion handler raises systemSaysUnknownDisk (`$0002`) and systemSaysEjectingDev (`$000E`)
- **Desk Manager (Tool #5, `$05`)** — `$0502`, `$0503`, `$051E`
- **Window Manager (Tool #14, `$0E`)** — systemSaysNewDeskMsg (`$0008`)
- **Menu Manager (Tool #15, `$0F`)** — systemSaysMenuKey (`$0F01`)
- **Scrap Manager (Tool #22, `$16`)** — systemSaysDoClipboard (`$000C`, System 6.0.1)
- **QuickDraw Auxiliary / QDAux (Tool #18, `$12`)** — systemSaysGetSysIcon (`$1201`, System 6.0.1)
- **Finder** — the entire `$01xx` group
- **GS/OS Message Center** — carries the srqOpenOrPrint file list as message type `$0011` (GS/OS-string pathnames)

## Usage Notes

1. **Finder extensions** — Register a request procedure for the `$01xx` codes to extend Finder behavior. Publish your own commands on the Extras menu and watch for finderSaysExtrasChosen (`$0108`) to run them.

2. **Custom system sounds** — Handle systemSaysBeep (`$0001`) to substitute your own audio or to mute the default beep.

3. **Lazy clipboard** — Under System 6.0.1, respond to systemSaysDoClipboard (`$000C`) to convert your private clipboard data into the standard scrap types only when it is actually needed, instead of on every cut or copy.

4. **Launch with documents** — When the Finder launches your application to open files, the trigger is srqOpenOrPrint (`$0010`); read the accompanying file list from Message Center message type `$0011` (GS/OS-string pathnames).

5. **Private channels** — For messaging strictly between your own components, work in a named domain. A unique domain name keeps your `$8000`+ codes from clashing with anyone else's.

## Technical Notes

- SendRequest and AcceptRequests are Tool Locator (Tool #1) calls.
- A request procedure can report a request as *handled*, signaling that it dealt with the event.
- More than one procedure may register for the same code; each gets a chance at the message.
- `$000D` ("force undim") and `$000E` ("ejecting") are numbered from ASCII mnemonics (CR and SO), not from a tool set.
- Room to allocate downward from `$7FFF` depends on the highest tool-set number in use. The period registry recorded `$26` (tool 38) as that ceiling. In this project's ROM tool table (`docs/rom/TOOL_NUMBERING.md`), `$26` is MIDI Synth (tool 38) and Media Control is tool `$29` (tool 41) — but it is the numeric collision boundary, not any particular tool label, that governs safe allocation.
- systemSaysEjectingDev (`$000E`) is consumed by EasyMount 1.0 (an AppleShare volume-mounting feature) to track volume dismounts.

## Provenance and basis

The facts recorded here — ROM and RAM addresses, tool/type/error/request numbers, version
numbers, release dates, and the names of the Apple engineers who wrote this software — are not
copyrightable, and are set down with honored attribution to their Apple development-era origin
(long-abandoned Apple IIgs system software, ~1986–1993). The wording, structure, and descriptions
throughout are our own.

Numeric addresses and constants that also appear in our own in-tree ROM tables — the disassembly
tables under `docs/rom/bank_*/`, the ROM tool table `docs/rom/TOOL_NUMBERING.md`, and the GS/OS
equate tables under `docs/api/gsos/` — are corroborated there and cited to those tables. Everything else — registry entries, version timelines, engineer rosters, and
descriptive context — is honored historical attribution to Apple's development-era documentation,
re-authored here in our own words rather than recovered from disassembly.
