# GS SysBeep2 Codes

## What SysBeep2 is

`SysBeep2` is the sound-event call that Apple IIgs System 6.0 layered on top of the
original `SysBeep`. Where the old call could only sound one fixed tone, `SysBeep2` takes
a numbered *sound event* and lets the Sound control panel map that number to whatever
digitized sound the user has chosen — so a disk insertion, a rejected keystroke, an
emptied Trash, or an arriving message can each carry its own sound. Applications and the
system pass the event number; the control panel decides what actually plays, routed
through the machine's Ensoniq 5503 DOC.

`SysBeep2` lives in the Miscellaneous Tool Set (MiscTool, tool set `$03`) as function
`$38`, giving the toolbox call word `$3803`. This distinguishes it from the earlier
`SysBeep` (`$2C03`), which remains available.

## The 14-bit code and its two flag bits

The value handed to `SysBeep2` is a 16-bit word. The top two bits are additive flags; the
remaining 14 bits are the sound-event code, so codes occupy the range `$0000`-`$3FFF`
(16,384 possible events):

| Bit | Mask | Name | Meaning |
|-----|------|------|---------|
| 15 | `$8000` | `sbSilence` | Stay silent instead of falling back to the standard beep when no sound is assigned to this event. Set it for optional, non-critical notifications. |
| 14 | `$4000` | `sbDefer` | Hold the sound until the next `GetNextEvent` call that admits keyboard or mouse events. Set it when the beep would otherwise fire at interrupt time or during a time-critical stretch; the Event Manager plays it later in the main event loop. |
| 13-0 | `$3FFF` | (event code) | The actual sound-event number. |

Because the flags are additive, OR-ing them onto a base code lands the word in `$4000`-`$FFFF`.
Those higher values are not new events — they are flagged variants of the same
`$0000`-`$3FFF` codes. Bit 13 was left free as a spare third flag but was never put to use.

A live in-tree example of the flags in practice: the QuickDraw Auxiliary window-zoom code
calls `SysBeep2($8040)` on open and `SysBeep2($8041)` on close — that is `sbWhooshOpen` /
`sbWhooshClosed` with `sbSilence` set, so the zoom animation stays quiet if the user has
not assigned a whoosh sound (see `docs/api/toolbox/QDAUX.md`).

### Reading the tables

Two markers appear alongside individual codes in the assignment list:

- **`v`** — the code produces a *visual indication*. If the user has checked "give visual
  indication of sound," the screen border flashes when this event fires, as an
  accessibility aid for anyone who cannot rely on the audio. The IIgs border color lives in
  the low nibble of the CLOCKCTL register at `$C034`.
- **`+`** — the code's name is shown to the user in the Sound control panel pop-up menu, as
  shipped in System 6.0 / 6.0.1. Codes without `+` are still valid; they simply are not
  user-configurable in the stock configuration.

## Complete code assignments

Apple assigns these codes, sometimes on behalf of a third party. All values are hex.

### Alert and operation feedback (`$0000`-`$003F`)

| Marker | Code | Name | Event |
|--------|------|------|-------|
| `v`  | `$0000` | `sbAlertStage0` | Alert dialog, stage 0 (least severe of the four progressive stages) |
| `v`  | `$0001` | `sbAlertStage1` | Alert dialog, stage 1 |
| `v`  | `$0002` | `sbAlertStage2` | Alert dialog, stage 2 |
| `v`  | `$0003` | `sbAlertStage3` | Alert dialog, stage 3 (most severe) |
| `v+` | `$0004` | `sbOutsideWindow` | Click landed outside a modal dialog |
| `v+` | `$0005` | `sbOperationComplete` | A long operation (copy, format, etc.) finished |
| `v`  | `$0006`-`$0007` | — | Reserved |
| `v+` | `$0008` | `sbBadKeypress` | Keystroke rejected (e.g. a letter typed into a numeric field) |
| `v+` | `$0009` | `sbBadInputValue` | An entered value failed validation (e.g. out of range) |
| `v+` | `$000A` | `sbInputFieldFull` | Typing attempted in a text field already at its character limit |
| `v+` | `$000B` | `sbOperationImpossible` | The requested action cannot be performed at all (locked disk, paste with empty clipboard) |
| `v+` | `$000C` | `sbOperationFailed` | An action was attempted but failed while running (write error, print failure) |
|      | `$000D`-`$0010` | — | Reserved |
|      | `$0011` | `sbGSOStoP8` | Switching from GS/OS down to a ProDOS 8 application |
|      | `$0012` | `sbP8toGSOS` | Returning from ProDOS 8 back up to GS/OS |
| `+`  | `$0013` | `sbDiskInserted` | A disk was inserted in any drive (3.5", 5.25", SCSI, ...) |
| `+`  | `$0014` | `sbDiskEjected` | A disk was ejected |
| `+`  | `$0015` | `sbSystemShutdown` | The shutdown sequence has begun, ahead of power-off |
|      | `$0016` | — | Reserved for a planned "volume contents changed" notification; never shipped |
|      | `$0017`-`$002F` | — | Reserved for other NotifyProc (device-status) events |
| `v+` | `$0030` | `sbDiskRequest` | The system needs the user to insert a named disk |
| `+`  | `$0031` | `sbSystemStartup` | Boot completed toolbox startup — the System 6.0 startup chime |
|      | `$0032` | `sbSystemRestart` | A soft restart (Ctrl-Reset or programmatic) |
| `v+` | `$0033` | `sbBadDisk` | An inserted disk was not recognized by any FST (unformatted, damaged, unknown filesystem) |
|      | `$0034` | `sbKeyClick` | Per-keystroke click, when key click is enabled in the General control panel |
|      | `$0035` | `sbReturnKey` | Optional distinct sound for the Return/Enter key |
|      | `$0036` | `sbSpaceKey` | Optional distinct sound for the Space bar |
|      | `$0037`-`$003F` | — | Reserved |

### Finder, alert-window, and screen-blanker events (`$0040`-`$006F`)

| Marker | Code | Name | Event |
|--------|------|------|-------|
| `+`  | `$0040` | `sbWhooshOpen` | Finder opening a folder (zoom-open animation) |
| `+`  | `$0041` | `sbWhooshClosed` | Finder closing a window (zoom-close animation) |
| `+`  | `$0042` | `sbFillTrash` | Items moved into the Trash |
| `+`  | `$0043` | `sbEmptyTrash` | Trash emptied (files permanently removed) |
|      | `$0044`-`$004F` | — | Reserved |
| `v+` | `$0050` | `sbAlertWindow` | Generic AlertWindow appearance (unspecified alert type) |
| `v+` | `$0052` | `sbAlertStop` | Stop alert — a serious problem that blocks the operation |
| `v+` | `$0053` | `sbAlertNote` | Note alert — informational, not an error |
| `v+` | `$0054` | `sbAlertCaution` | Caution alert — proceed, but be aware of the consequences |
| `v`  | `$0055`-`$0059` | — | Reserved for AlertWindow use |
|      | `$005A`-`$005F` | — | Reserved |
|      | `$0060` | `sbScreenBlanking` | Screen blanker activating (screen going dark) |
|      | `$0061` | `sbScreenUnblanking` | Screen blanker deactivating (user returned) |
|      | `$0062`-`$006F` | — | Reserved |

### Long operations, mail, and error windows (`$0070`-`$0EFF`)

| Marker | Code | Name | Event |
|--------|------|------|-------|
|      | `$0070` | `sbBeginningLongOperation` | Starting a lengthy operation (assigned 3-Sep-93; not present in the 6.0.1 interface files) |
|      | `$0071`-`$00FF` | — | Reserved |
| `+`  | `$0100` | `sbYouHaveMail` | Electronic mail arrived (telecom / online-service clients) |
|      | `$0101`-`$0DFF` | — | Reserved |
| `v`  | `$0Exx` | `sbErrorWindowBase` | ErrorWindow maps GS/OS errors `$0000`-`$00FF` here — the low byte of the code equals the error number (error `$0027` → sound `$0E27`) |
| `v`  | `$0EFF` | `sbErrorWindowOther` | ErrorWindow collapses every error `$0100`-`$FFFF` onto this single code, since the code's low byte can only carry `$00`-`$FF` |

### The visually-flagged `$0Fxx` band

Every code in `$0Fxx` is treated as visually indicated: when the "give visual indication of
sounds" box is checked, the Sound control panel flashes the border for any sound in this
range regardless of volume. The band is split so that Apple and third parties each have
room while keeping that accessibility guarantee.

| Marker | Code / Range | Name | Notes |
|--------|--------------|------|-------|
| `v` | `$0F00`-`$0F7F` | — | Codes Apple reserved for itself, all with visual indication |
| `v` | `$0F80`-`$0FFF` | — | Codes third parties requested, all with visual indication |
| `v` | `$0F80` | `sbFileTransferred` | A file upload or download has run to completion (raised by telecom / terminal programs) |
| `v` | `$0F81` | `sbRealtimeMessage` | An incoming real-time message is waiting on the user (chat / messaging clients) |
| `v` | `$0F90`-`$0FFF` | — | **Allocated to A2PRO** for third-party sub-assignment (Tim Tobin / "Lunatic Bruce E'Sex", `a2pro@genie.geis.com`) |

### General third-party band and the clean high range (`$1000`-`$3FFF`)

Codes in `$1xxx` are general third-party assignments for events that do not fit better
elsewhere. Unlike `$0Fxx`, this band does **not** confer automatic visual indication.

| Code / Range | Name | Notes |
|--------------|------|-------|
| `$1000` | `sbConnectedToService` | A link to an interactive online service has just been established |
| `$1001` | `sbDisconnectedFromService` | The link to an interactive online service has just dropped |
| `$1002` | `sbEnteredRealtimeChat` | The user has entered an online service's live chat area |
| `$1003` | `sbLeftRealtimeChat` | The user has departed an online service's live chat area |
| `$1004`-`$100F` | — | Reserved |
| `$1010` | `sbFeatureEnabled` | Generic "feature turned on" tone |
| `$1011` | `sbFeatureDisabled` | Generic "feature turned off" tone |
| `$1012`-`$1DFF` | — | Reserved |
| `$1E00`-`$1FFF` | — | **Allocated to A2PRO** (second block, without automatic visual indication) |
| `$2000`-`$3FFF` | — | Unassigned through the end of IIgs system-software development; the block earmarked for a possible bit-13 flag that was never taken |
| `$4000`-`$FFFF` | — | Not distinct codes — these are `$0000`-`$3FFF` events with `sbDefer` (`$4000`), `sbSilence` (`$8000`), or both (`$C000`) OR-ed in |

## Related toolbox facilities

The tool-set numbers below are the standard IIgs assignments; the associations describe how
each facility produces or consumes `SysBeep2` events.

- **Miscellaneous Tool Set** (MiscTool, tool set `$03`) — defines and implements
  `SysBeep2` (`$3803`) and the disk-insertion handler behind `sbDiskInserted` / `sbDiskEjected`.
- **Sound control panel** (System 6.0 control-panel suite) — maps each event code to the
  user's chosen sound. Its `rTaggedStrings` resource (type `$802E`) supplies the code-to-name
  text shown in the pop-up menu, and the sounds themselves are `rSoundSample` resources
  (type `$8024`, 8-bit unsigned PCM).
- **Dialog Manager** (tool set `$15`) — raises the alert-stage sounds (`$0000`-`$0003`), the
  AlertWindow sounds (`$0050`-`$0054`), and the ErrorWindow sounds (`$0Exx`).
- **Event Manager** (tool set `$06`) — honors the `sbDefer` flag, playing the queued sound
  at the next qualifying `GetNextEvent`.
- **Window Manager** (tool set `$0E`) — source of the click-outside-modal event (`$0004`).
- **TextEdit** (tool set `$22`) — source of the rejected-keystroke and field-full events
  (`$0008`, `$000A`).
- **Finder** — uses the whoosh sounds (`$0040`/`$0041`) and the Trash sounds
  (`$0042`/`$0043`), and triggers shutdown (`$0015`).

## Usage notes

1. **`sbSilence`** is for optional sounds: with it set, an unassigned event stays quiet
   rather than falling back to the default beep.
2. **`sbDefer`** is for sounds that would otherwise fire at interrupt time; the Event
   Manager plays them later from the main event loop.
3. **Visual indication** flashes the screen border for any `v`-marked event (and for the
   entire `$0Fxx` band) when the accessibility option is enabled.
4. **Control-panel visibility**: only `+`-marked codes appear in the stock Sound control
   panel pop-up; the rest are valid but not user-selectable there.

## Historical context

- **Author**: Dave Lyons (Apple Computer, Inc.).
- **Created**: 3 September 1993 — compiled from the System 6.0.1 `MiscTool.h` interface and
  the System 6.0 Programmer's Reference.
- **Last revised**: 30 March 1995 — A2PRO allocations recorded.
- **A2PRO** (the Apple II Programmers group on GEnie, the General Electric Network for
  Information Exchange) served as the community allocation authority for third-party code
  assignments. Its contact for these bands was Tim Tobin / "Lunatic Bruce E'Sex"
  (`a2pro@genie.geis.com`), who took the SysBeep2 ranges `$0F90`-`$0FFF` and `$1E00`-`$1FFF`.

## Provenance and basis

The facts recorded here — addresses, tool/type/error numbers, version numbers,
release dates, and the names of the Apple engineers who wrote this software — are not copyrightable,
and are set down with honored attribution to their Apple development-era origin (long-abandoned Apple
IIgs system software, ~1986–1993). The wording, structure, and descriptions throughout are our own.

Numeric addresses and constants that also appear in our own in-tree ROM disassembly tables (under
`docs/rom/bank_*/`) are corroborated there and cited to those tables. Everything else — registry
entries, timelines, and descriptive context — is
honored historical attribution to Apple's development-era documentation, re-authored in our own words
rather than recovered from disassembly.

The deferred-sound flag has a live counterpart in those tables: `PendingSysBeep2` at `$E1167E`
(the `SysBeep2`/`GetNextEvent` hand-off) is corroborated in `docs/rom/bank_fe/memory_manager/EQUATES.md`,
and the border-flash register CLOCKCTL at `$C034` in `docs/rom/bank_ff/components/Firmware.Equates.aii.md`.
