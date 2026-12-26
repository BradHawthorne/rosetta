# GS Message Type List

## Overview

This reference catalogs the statically-assigned Message Center type numbers used
for persistent inter-process communication on the Apple IIgs. The Message Center
is a facility of the Tool Locator (Tool $01) that lets applications and system
components hand data to one another through numbered message "slots" that outlive
the call which posted them. A message is simply a typed, variable-length data
block kept in a system-owned queue; any component that knows the type number can
retrieve a copy of it.

## Why the Registry Exists

SendRequest broadcasts an event and returns once every listener has had a chance
to react — it is synchronous and leaves nothing behind. The Message Center is the
opposite model, and it fills the gaps SendRequest cannot:

- **Persistence** — a posted message stays in the queue until something explicitly
  reads-and-consumes or deletes it, so the poster and the reader never have to be
  running at the same instant.
- **Bulk data** — an entire block (a file list, a desktop picture, a font cache)
  can be handed across the boundary, not just a small event notification.
- **Named allocation** — MessageByName mints a type on demand from a unique text
  name, so unrelated developers never have to agree on a number in advance.
- **Launch hand-off** — when the Finder opens a document, it deposits the file
  path(s) as a message and the launched application picks them up at startup.

Because the numeric range below `$8000` is a shared namespace, Apple maintained a
registry of who owns which static type. This document catalogs that ownership
registry together with the surrounding Message Center mechanics that constrain how
the registered types are used.

## Type-Number Ranges

Every message carries a 16-bit type identifier. The space is split in two:

| Range | Purpose |
|-------|---------|
| `$0001`–`$7FFF` | **Static** types, hand-registered for Apple and documented third-party components (this list) |
| `$8000`–`$FFFF` | **Dynamic** types, minted at run time by MessageByName from unique name strings |

In the original registry each entry was written as a `type = description` line in
hexadecimal; the tables below carry the same facts in our column layout.

## Static Message Types (`$0001`–`$7FFF`)

| Type | Owner / Purpose |
|------|-----------------|
| `$0001` | Finder open/print file list — Pascal-string pathnames (System 5.0 / Finder 1.x) |
| `$0002` | Desktop pattern or picture used to paint the background; read by the Window Manager (Tool 14, `$0E`) (System 5.0) |
| `$0003` | Finder front-window state |
| `$0004` | Reserved for the Menu Manager — **defective, do not use** |
| `$0005` | Control-panel/CDA toolbox-vector chaining (e.g. Scrambler) |
| `$0006` | Event Manager (Tool 6, `$06`) default mouse position (System 6.0) |
| `$0007` | SetStart boot-picker utility (Greg Branche) |
| `$0011` | Finder open/print file list — GS/OS string pathnames (System 6.0 / Finder 6.0+) |
| `$0023` | FastFont pre-compiled font handle shared by QuickDraw (Tool 4, `$04`) and the Font Manager (Tool 27, `$1B`) (leading 2 bytes are a signature) |
| `$0024` | Video Overlay toolset (type value 36 decimal) |
| `$0044` | AppleShare control panel — selected file server (`MySrvrMessID`) |
| `$0046` | AppleShare control panel — auto-mount volume list (`MyVolMessID`) |
| `$0088` | Network Start / network-boot subsystem |

### Finder open/print lists — `$0001` and `$0011`

These two types carry the same idea in two encodings. When the user double-clicks
a document (or drops it on an application icon), the Finder writes the target
path(s) into a message, launches the matching application, and the application
reads the message during its own startup to learn what to open or print.

- `$0001` — a flag word, a count word, then an array of Pascal strings (a length
  byte followed by the characters). This is the original System 5.0 / Finder 1.x
  form.
- `$0011` — the same list encoded as GS/OS class-1 strings (a length **word**
  followed by the characters, with no trailing null). Added for System 6.0 so
  paths longer than 255 bytes and the full GS/OS name space could be expressed.

An application should look for `$0011` first and fall back to `$0001` only when
the newer message is absent, which keeps it working on both System 5 and System 6.
The Message Center enforces the pairing from the other side: deleting the `$0001`
message automatically deletes any `$0011` companion (see *Message Center
Mechanics* below), so a program never acts on a stale GS/OS list it cannot read.

### Desktop pattern — `$0002`

Holds the background the Window Manager (Tool 14, `$0E`) paints on the desktop:
either a small repeating fill pattern or a full QuickDraw II picture. The General
control panel writes this message whenever the user changes the desktop
appearance, and the Window Manager reads it to refresh the screen. The Message Center expects the
pattern payload to be `$28` (40) bytes; early Finders (1.0–1.2) posted a shorter
block, and the queue code compensates by resizing to `$28` and mirroring the
lower half of the pattern into the upper half.

### Finder front window — `$0003`

Describes the Finder's current frontmost window — its path and view settings.
Finder extensions read it to track what the user is looking at.

### Reserved / internal — `$0004`–`$0007`

- `$0004` was set aside for the Menu Manager, but the fall-down (pull-down) menu
  tracking code that would have posted it contained a bug, so the type is
  effectively dead and must not be reused.
- `$0005` lets control-panel devices and CDAs that patch toolbox vectors chain
  their patches through a shared record, so multiple hookers (such as Scrambler)
  can coexist without clobbering one another.
- `$0006` carries the Event Manager's (Tool 6, `$06`) default mouse position; it
  was added in the System 6.0 era.
- `$0007` belongs to the SetStart startup-application picker (by Greg Branche).

### FastFont cache — `$0023`

A handle to pre-compiled font-rendering data that QuickDraw (Tool 4, `$04`) and the
Font Manager (Tool 27, `$1B`) can reuse instead of recomputing metrics and bitmaps
for frequently-drawn fonts. The first two bytes are a signature word so the
consumer can detect and discard a stale cache.

### Video Overlay — `$0024`

Reserved for the Video Overlay toolset (the type value `$0024` is 36 in decimal),
used to configure video-digitizer and genlock hardware.

### AppleShare control panel — `$0044` and `$0046`

The AppleShare control panel stashes its network preferences here: `$0044`
(`MySrvrMessID`) records the currently-selected file server, and `$0046`
(`MyVolMessID`) records the list of volumes to auto-mount at boot.

### Network Start — `$0088`

Used when the machine boots from an AppleShare server; carries the boot volume
and server configuration for the Network Start subsystem. Network booting was
common in school and lab deployments. This use of type `$88` was recorded in the
registry in October 1992.

## Dynamic Message Types (`$8000`–`$FFFF`)

Types at `$8000` and above are **not** hand-assigned. They are minted at run time
by **MessageByName**, which lets unrelated developers name a message with a unique
text string instead of coordinating on a number:

```
MessageByName("\pMyCompany.MyApp.prefs")
```

The routine walks the message queue looking for an existing developer message
whose embedded name matches, using a 7-bit, case-insensitive comparison (the top
bit of each character is masked, so upper/lower case and high-bit characters
compare equal). Names may be 1 to 64 characters. The behaviour is:

- Same name, same boot session → the same type number every time, so two callers
  that agree on a name automatically share a slot.
- **Never** hard-code a static type in this range; always go through
  MessageByName so the system can guarantee non-collision.

### Allocation strategy

MessageByName assigns a fresh ID by scanning the queue for messages whose type is
`>= $8000`, tracking the count and the highest ID seen:

1. No developer messages exist yet → use `$8000`.
2. A message with the requested name already exists → return its ID, allocate
   nothing.
3. Gaps ("holes") exist in the sequence because some IDs were allocated and later
   deleted → reuse the first free hole.
4. No holes → use `MaxID + 1` (as long as `MaxID < $FFFF`).
5. All 32,768 IDs in use → fail with error `$0112`.

Holes are detected by comparing the expected dense count `(MaxID & $7FFF) + 1`
against the actual message count; a shortfall means at least one ID in the middle
was freed.

### MessageByName error codes

| Code | Name | Meaning |
|------|------|---------|
| `$0111` | MessNotFound | Requested name is absent and the create flag was false |
| `$0112` | IdNotAvailable | All 32,768 dynamic IDs are already in use |
| `$0113` | NameTooLong | Supplied name exceeds 64 characters |

## Known Static-in-Dynamic Violations

Two components broke the rule and planted fixed numbers inside the dynamic range.
They are recorded here so nobody trips over them — not as patterns to copy:

| Type | User | Note |
|------|------|------|
| `$B002` | Memory Manager | RAM-based Memory Manager loader — obsolete, internal only |
| `$B0B0` | Claris | Hard-wired by AppleWorks GS |

`$B0B0` was used by AppleWorks GS for communication among its component modules
(word processor, spreadsheet, database, page layout, and communications). Because
it is a fixed number sitting in the MessageByName ($8000+) region, it contradicts
the naming convention — a documented historical exception, not an example to
follow. `$B002` was recorded in the registry in October 1992.

## Message Center Mechanics

The following implementation detail explains the constraints the registry above
operates under.

### Message record layout

Each queued message is a Memory Manager handle with this structure:

| Offset | Size | Field | Description |
|--------|------|-------|-------------|
| `+0` | 4 | `messNext` | Handle of the next message, or 0 at the tail |
| `+4` | 2 | `messType` | The 16-bit type number |
| `+6` | var | `messData` | Caller-defined payload |

Messages form a singly-linked list whose head handle lives in the Memory
Manager's Work Area Pointer (WAP) for system tool `$02`. New messages are linked
at the head, and allocations use Tool Locator user ID `$9001` with `attrNoSpec`
attributes.

### Operations

MessageCenter takes an action word selecting one of three primitives:

| Action | Operation | Effect |
|--------|-----------|--------|
| 1 | Add | Delete any existing message of the same type, then clone the caller's data into a new head-of-list record |
| 2 | Get | Clone a copy of the matching message into the caller's handle, leaving the queue unchanged (so several readers can each get their own copy) |
| 3 | Delete | Unlink and dispose the matching message |

If Get or Delete cannot find the requested type, the call returns `$0111`
(MessNotFound).

### MessageByName record format

When MessageByName creates a message it prepends its own header to the queue
record: the standard `messNext`/`messType`, then a data-length word, then the
Pascal name (length byte plus characters), then any optional initialization data
the caller supplied. Lookups skip past that header to compare names.

## Toolbox Call Reference

MessageCenter and MessageByName are **Tool Locator** (Tool `$01`) calls, not GS/OS
system calls. The Tool Locator lives in ROM bank `$FE` (`$FE0000`–`$FE0FFF`,
version 3.0), and its function-pointer table places these two entries at:

| Call | Number (`$FFTT`) | Function `$FF` / Tool `$TT` | FPT index |
|------|------------------|-----------------------------|-----------|
| MessageCenter | `$1501` | function `$15`, tool `$01` | 21 |
| MessageByName | `$1701` | function `$17`, tool `$01` | 23 |

`MessNotFound` (`$0111`) is a general Tool Locator error; the MessageByName-specific
failures are `IdNotAvailable` (`$0112`) and `NameTooLong` (`$0113`).

## Version History and Attribution

**Registry milestones.** The dates and engineer credits below track Apple's
developer-support *type-number registry*:

| Date | Engineer | Change |
|------|----------|--------|
| 7-Feb-91 | Dave Lyons | Created the message-type registry |
| 24-Feb-91 | Dave Lyons | Added `$0006` (Event Manager default mouse position) |
| 21-Oct-92 | Dave Lyons | Recorded `$0088` (Network Start); added `$0011` and `$B002` |

The `$0007` static type is credited to Greg Branche's SetStart utility.

**Implementation change-history.** The code that backs the registry has its own
authorship lineage:

| Date | Engineer | Change | Source file |
|------|----------|--------|-------------|
| 1985–1988 | (various) | Original MessageCenter queue | `MessageCenter.asm` |
| 1988 | Pete MacDonald | Original MessageByName implementation | `msgbyname.asm` |
| 1988 | Steven Glass | Converted MessageByName to the MAX assembler | `msgbyname.asm` |
| 30-Mar-89 | Mensch | Corrected the name-length limit from 63 to 64 bytes | `msgbyname.asm` |
| 2-Dec-91 | Dave Lyons | `$0001`/`$0011` auto-delete pairing | `MessageCenter.asm` |

## Usage Notes

1. **Third-party messages** — never hand-pick a number in the `$8000+` range;
   call MessageByName with a unique company/product string and let the system
   assign the type.
2. **System 5 vs System 6 launch lists** — read `$0011` (GS/OS strings) first and
   fall back to `$0001` (Pascal strings) so the application runs on either system.
3. **Register what you take** — if you genuinely need a static type below `$8000`,
   record it here so other developers can see it is spoken for.
4. **CDA/vector coordination** — CDAs and control panels that patch toolbox
   vectors can chain through message `$0005` to keep their patches from colliding.
5. **Desktop pattern updates** — the General control panel writes `$0002` when the
   user changes the desktop; the Window Manager reads it to repaint.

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

Specifically, the Tool Locator ROM range `$FE0000`–`$FE0FFF`, the dispatcher entry `$E10000`, the
call numbers `$1501` (MessageCenter) and `$1701` (MessageByName), the `MessNotFound = $0111` and
`TLUserID = $9001` equates, and the `messNext`/`messType`/`messData` record offsets are corroborated
in `docs/rom/bank_fe/tool_locator/EQUATES.md` and `FUNCTION_MAP.md`.
