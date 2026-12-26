# GS Resource Types

## Overview

This reference catalogs the globally-registered resource *type numbers* that the
Apple IIgs Resource Manager (Tool #30, `$1E`) understands. A resource is a named,
typed block of data kept in a file's resource fork; applications and the system
pull resources in on demand rather than baking them into code. The type number is
the tag that tells everyone what a given block actually is.

## Why the Registry Exists

A single number space shared across every developer only works if the assignments
are coordinated. The registry does three jobs:

- It keeps two developers from independently grabbing the same number for
  different data.
- It lets any tool, compiler, or application interpret a resource correctly from
  its type alone.
- It guarantees that system-wide resources — icons, cursors, sounds, fonts,
  strings — mean the same thing everywhere.

## Notation

Each entry pairs a hexadecimal type number with the constant name that source
code uses for it:

```
XXXX = rTypeName    what it holds
```

- `XXXX` — the 16-bit hexadecimal type number.
- `rTypeName` — the symbol used in `.r`/`.rez` source and toolbox headers.

## Type-Number Ranges

The 16-bit type space is partitioned by who owns each block:

| Range | Owner / Scope |
|-------|---------------|
| `$0000` | Illegal — never a valid type |
| `$0001`–`$7FFF` | Private to an individual application (local scope) |
| `$8000`–`$FFFF` | Globally defined (shared across all applications) |

The global half is subdivided further:

| Range | Allocation |
|-------|------------|
| `$8000`–`$BFFF` | Apple engineering — core system types |
| `$C000`–`$CFFF` | Apple Developer Technical Support (DTS) hand-outs to third parties |
| `$D000`–`$D7FF` | The Foundation framework (Marc Wolfgram et al.) |
| `$D800`–`$DFFF` | A2PRO third-party allocation |
| `$E000`–`$FFFF` | Held in reserve; never assigned before IIgs development ended |

Type `$0000` is rejected outright — asking the Resource Manager to load a type-0
resource returns an error. Numbers in `$0001`–`$7FFF` may be used freely inside a
single application's own resource files without any registration, because they
carry meaning only within that application. Everything at `$8000` and above is
shared: any tool, system component, or application can create or read those
resources, so those numbers must never be repurposed.

## Apple Engineering Types (`$8000`–`$BFFF`)

These are the toolbox, GS/OS, Finder, and bundled-application resource types.
They are grouped below by role; the numbers themselves run sequentially.

### User-Interface Resources

| Type | Name | What it holds |
|------|------|---------------|
| `$8001` | rIcon | A 32×32 icon: image plus mask. The Finder uses these for file, folder, and volume icons. |
| `$8002` | rPicture | A QuickDraw II picture — a recorded stream of drawing calls that can be replayed to redraw a graphic. |
| `$8003` | rControlList | A list of control-template resource IDs naming the controls that populate a window or dialog. |
| `$8004` | rControlTemplate | One control definition: type, position, title, value, and control-specific fields. |
| `$8008` | rMenuBar | A full menu-bar definition: placement, member menu IDs, and appearance. |
| `$8009` | rMenu | One menu: its title, menu ID, and the item resource IDs it contains. |
| `$800A` | rMenuItem | One menu item: text, keyboard equivalent, mark character, style, item ID, and flags. |
| `$800E` | rWindParam1 | A window-creation parameter record (format 1): size, position, title, content region, frame type, control list. |
| `$800F` | rWindParam2 | An extended window parameter record (format 2) with fields beyond format 1. |
| `$8010` | rWindColor | A window color table for the frame parts — title bar, border, content background. |

### String Resources

| Type | Name | What it holds |
|------|------|---------------|
| `$8006` | rPString | A Pascal string: a length byte then up to 255 characters. The IIgs's most common string form — titles, labels, menu text. |
| `$8007` | rStringList | A collection of Pascal strings in one resource: a count word followed by that many rPString entries. Gathering an application's strings into one block is the usual way to make its text localizable — the whole set can be swapped for a translated one. |
| `$8015` | rAlertString | Alert-window text carrying embedded control codes for button labels and layout, with substitution slots (`^0`, `^1`, …) for runtime-inserted text. |
| `$8016` | rText | Plain, unstyled text — about-box copy, help text, and similar. Its payload is the same raw character format the clipboard carries as the text scrap (textScrap), so text moves cleanly between a resource and the scrap. |
| `$801D` | rCString | A null-terminated C string, for interfacing with C code or for text past the 255-character Pascal limit. |
| `$8020` | rErrorString | A mapping from error codes to human-readable messages. The `ErrorWindow` toolbox call looks up an error number here and posts the matching text; the system's own set of these strings lives in Sys.Resources. |
| `$8022` | rWString | A word string: a 16-bit length prefix then the characters, for text longer than a Pascal string can hold. |

### Control Resources

| Type | Name | What it holds |
|------|------|---------------|
| `$800B` | rTextForLETextBox2 | The (non-editable) text shown in a LineEdit TextBox2 display control. |
| `$800C` | rCtlDefProc | A custom Control Definition Procedure — 65816 code that draws, tracks, and manages a control type the system doesn't provide. |
| `$800D` | rCtlColorTbl | A per-control color table (frame, title, body, and so on) overriding the default control colors. |
| `$801C` | rListRef | A reference to a list control's data: its items, selection state, and scroll position. |

### TextEdit Resources

| Type | Name | What it holds |
|------|------|---------------|
| `$8011` | rTextBlock | The raw character data for a TextEdit editing session. |
| `$8012` | rStyleBlock | Style-run data paired with an rTextBlock: an array of runs, each giving an offset plus font, face, size, and color. |
| `$8025` | rTERuler | A TextEdit ruler — paragraph margins, tab stops, justification, and line spacing. |

### System and Code Resources

| Type | Name | What it holds |
|------|------|---------------|
| `$8013` | rToolStartup | A startup record listing the tool sets (by number and version) an application needs, so `StartUpTools` can bring them all up. |
| `$8014` | rResName | A human-readable name bound to a resource (type + ID), enabling the Resource Manager's name-based lookups (`RMFindNamedResource`, `RMLoadNamedResource`). |
| `$8017` | rCodeResource | Generic loadable 65816 code — plug-ins, extensions, and other code brought in at runtime. |
| `$8018` | rCDEVCode | The executable code for a Control Panel Device (e.g. General, Sound, Mouse), loaded by the Control Panel. |
| `$8019` | rCDEVFlags | A CDev's configuration flags: which messages it handles, machine requirements, and display traits. |
| `$801B` | rFileType | A mapping from file type / auxiliary type to an icon and a descriptive name, so the Finder shows the right icon per file kind. |
| `$8021` | rKTransTable | A keyboard translation table mapping physical key codes to characters, supporting alternate layouts and international character sets. |
| `$8027` | rCursor | A custom mouse cursor: a 16×16 image, a 16×16 mask, and a hot-spot coordinate. |

### Application and Finder Resources

| Type | Name | What it holds |
|------|------|---------------|
| `$801A` | rTwoRects | Two `Rect` structures, typically a source/destination pair for a UI operation. |
| `$8024` | rSoundSample | A digitized audio sample — header plus 8-bit unsigned PCM data. |
| `$8026` | rFSequence | A font-sequence resource describing a series of font changes for text rendering. |
| `$8028` | rItemStruct | One dialog item (button, text field, icon, picture, …) with its position and behavior. |
| `$8029` | rVersion | Version information: a `major.minor.bug` number, a development stage, and a version string; shown in the Finder's Get Info window. |
| `$802A` | rComment | A text comment attached to a file, displayed in the Finder's Get Info window. |
| `$802B` | rBundle | A file-type-to-icon mapping for an application, telling the Finder which icons to use for the app and its documents (the IIgs analogue of a Macintosh `BNDL`). |
| `$802C` | rFinderPath | A GS/OS pathname used by the Finder for file location and alias resolution. |
| `$802D` | rPaletteWindow | A floating tool-palette window definition — its tool icons and layout. Added in System 6.0 with floating-window support. |
| `$802E` | rTaggedStrings | Key-value pairs mapping numeric tags to strings; the Sound control panel uses it to turn SysBeep2 event codes into readable names. |
| `$802F` | rPatternList | A collection of 8×8 fill patterns for QuickDraw fills — used by paint programs and the desktop pattern picker. |

### GS/OS Class-1 String Resources

Two slots hold GS/OS *Class 1* strings. The "C1" in each name is the GS/OS string
*class*, not a compiler — TextEdit and the LineEdit control use these to move text
into and out of an editable field, such as the default contents of an edit-line
control kept as a resource and pulled in by ID. A Class 1 string prefixes its
characters with a 16-bit byte count, so it can carry text the single Pascal length
byte cannot:

| Type | Name | What it holds |
|------|------|---------------|
| `$8005` | rC1InputString | A GS/OS Class 1 *input* string — a word byte-count followed by the text — supplying a TextEdit/LineEdit field with text, e.g. an edit line's default contents (the `dataIsC1Input` data verb). |
| `$8023` | rC1OutputString | The Class 1 *output* counterpart (result-buffer form: a maximum-size word and an actual-length word ahead of the text) that TextEdit fills when handing edited text back (the `dataIsC1Output` data verb). |

### HyperCard IIgs Extensions

| Type | Name | What it holds |
|------|------|---------------|
| `$801E` | rXCMD | An External Command for HyperCard IIgs — 65816 code that adds a new HyperTalk command; it can reach the toolbox, do I/O, and interact with the HyperCard environment (the IIgs counterpart of a Macintosh HyperCard XCMD). |
| `$801F` | rXFCN | An External Function — like rXCMD, but it returns a value to the calling HyperTalk script (used for calculations, string work, and data retrieval). |
| `$8102` | *(unnamed)* | Reserved for HyperCard IIgs's own internal use; the specific meaning of the `$81xx` HyperCard block was never published. |

## Apple DTS Types (`$C000`–`$CFFF`)

Apple's Developer Technical Support handed these out to third parties who needed a
globally-defined type:

| Type | Name | What it holds |
|------|------|---------------|
| `$C001` | rRectList | An array of `Rect` structures — several rectangular regions in one resource. |
| `$C002` | rPrintRecord | A saved print configuration (paper size, orientation, printer choice, quality) stored with a document so its last print settings persist. |
| `$C003` | rFont | A bitmap or outline font definition, loaded by the Font Manager; IIgs fonts carry multiple sizes and styles. |

## Format and Behavior Notes

Facts that don't fit the one-line tables above:

- **rIcon (`$8001`).** The icon record's `iconSize` field gives the byte length
  of one plane, and the image and the mask are each that many bytes — the two
  planes are equal in size (see QDAux's icon structure in
  `docs/api/toolbox/QDAUX.md`). For the common 32×32 icon at 4 bits per pixel each
  plane is 512 bytes (16 bytes per row × 32 rows). The Finder's icon database keys
  file types to rIcon resources.
- **rPicture (`$8002`).** Produced by QuickDraw II's `OpenPicture`/`ClosePicture`
  recording pair (Tool #4).
- **rControlTemplate (`$8004`).** Consumed by `NewControl2` and by dialog
  creation. Standard control kinds include buttons, checkboxes, radio buttons,
  scroll bars, pop-up menus, and list controls, plus any custom CDEF.
- **rMenuBar (`$8008`).** Consumed by `NewMenuBar2` in the Menu Manager.
- **rAlertString (`$8015`).** The substitution codes (`^0`, `^1`, …) are filled in
  at display time by `AlertWindow`.
- **rToolStartup (`$8013`).** Drives `StartUpTools` so an application's required
  tool sets come up automatically.
- **rSoundSample (`$8024`).** The header carries sample rate, length, encoding,
  and loop points; the data is 8-bit unsigned PCM. Playback runs through the
  Ensoniq ES5503 "DOC" wavetable chip (with its 64 KB of dedicated sound RAM),
  driven by the Sound Manager (Tool #8).
- **rCursor (`$8027`).** Selected via `SetCursor` in QuickDraw. On the IIgs the
  cursor is overlaid by hardware on the Super Hi-Res display.
- **rVersion (`$8029`).** Displayed by the Finder in Get Info.

## Teach Document Types (`$7xxx`)

Teach is Apple's small word processor bundled with System 6.0 — comparable to the
Macintosh TeachText/SimpleText. Teach documents build on the TextEdit resource
types (rTextBlock, rStyleBlock) and add a couple of private types inside the
application-scoped `$7xxx` range:

- `$7001` — the document window's position and size.
- `$7100`–`$7FFF` — open for third-party Teach add-ons (spell checkers and the
  like) to stash their own per-document data.

Because these live in the application-private range, an add-on should first
confirm ownership of a block via its resource name (rResName, `$8014`) before
acting on it — that name check keeps two extensions from colliding inside the
same Teach file.

## Owning Toolbox Managers

Each type is interpreted by a specific IIgs toolbox manager. Tool numbers are
shown in decimal with the hexadecimal tool-set number in parentheses.

| Manager | Tool # | Types it owns |
|---------|--------|---------------|
| Resource Manager | 30 (`$1E`) | loads and dispatches every type |
| Tool Locator | 1 (`$01`) | rToolStartup (via `StartUpTools`) |
| QuickDraw II | 4 (`$04`) | rPicture, rCursor, rPatternList |
| Event Manager | 6 (`$06`) | rKTransTable |
| Sound Manager | 8 (`$08`) | rSoundSample |
| Print Manager | 19 (`$13`) | rPrintRecord |
| Window Manager | 14 (`$0E`) | rWindParam1, rWindParam2, rWindColor |
| Menu Manager | 15 (`$0F`) | rMenuBar, rMenu, rMenuItem |
| Control Manager | 16 (`$10`) | rControlList, rControlTemplate, rCtlDefProc, rCtlColorTbl, rTextForLETextBox2, rListRef |
| Dialog Manager | 21 (`$15`) | rAlertString, rItemStruct |
| Font Manager | 27 (`$1B`) | rFont, rFSequence |
| TextEdit | 34 (`$22`) | rTextBlock, rStyleBlock, rTERuler, rC1InputString, rC1OutputString |
| Control Panel framework | — | rCDEVCode, rCDEVFlags |
| Finder | — | rIcon, rBundle, rFileType, rFinderPath, rVersion, rComment |

## Registry History and Attribution

The following dates, names, and change notes are recorded here as historical
fact, honoring the Apple II development-era engineers who maintained the registry:

- **Compiler and maintainer:** Dave Lyons, Apple II Developer Technical Support.
- **21 Oct 1992 — Dave Lyons:** assembled the registry from the System 6.0
  interface files; the published registry note carries this date. The captured
  type set reflects the System 6.0-era toolbox.
- **6 Mar 1993 — DAL (Dave Lyons):** added `$8102` for HyperCard IIgs's internal use.
- **30 Mar 1995 — Dave Lyons:** allocated `$D800`–`$DFFF` to A2PRO.

Third-party blocks:

- **The Foundation (Marc Wolfgram et al.) — `$D000`–`$D7FF`.** The Foundation was
  a planned IIgs application framework in the spirit of MacApp; it defined its own
  resource types for UI elements and application structure.
- **A2PRO — `$D800`–`$DFFF`.** Managed by Tim Tobin (GEnie handle
  "Lunatic Bruce E'Sex"; period contact `a2pro@genie.geis.com`), this block served
  third-party developers after Apple wound down its direct developer support.

## Usage Notes

1. **Private types.** Use `$0001`–`$7FFF` freely inside your own resource files;
   they mean nothing outside your application.
2. **Global types.** If you need a number that's unique system-wide (for
   cross-application data exchange), go through Apple DTS or use an allocated
   third-party range rather than inventing a number in the Apple range.
3. **Compilation.** Resources are compiled from `.r`/`.rez` source with this
   toolchain's `reziigs` Rez compiler (`apps/reziigs`); the type number tells the
   compiler how to interpret the body.
4. **Sound.** rSoundSample (`$8024`) is 8-bit unsigned PCM played through the
   Ensoniq ES5503 DOC chip.
5. **Version display.** rVersion (`$8029`) is what the Finder shows in Get Info.

## Technical Notes

- Type `$0000` is invalid by definition.
- Resources live in the resource fork, separate from the data fork.
- Any type at `$8000` or above is global and must not be reused for a different
  purpose.
- IIgs HyperCard XCMDs/XFCNs mirror the role of Macintosh HyperCard externals.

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

The type numbers `$8001`–`$800A` (rIcon through rMenuItem), `$8012` (rStyleBlock), `$801D`
(rCString), and `$8025` (rTERuler), together with the Resource Manager's own tool identity
(Tool #`$1E`/30, version `$0103` = 1.03), are corroborated by our in-tree Resource Manager equate
table at `docs/rom/bank_fd/resource_manager/EQUATES.md`.

## Related References

- [GS Request Codes](<GS Request Codes.md>) — SendRequest/AcceptRequests request-code registry
- [GS Message Type List](<GS Message Type List.md>) — Message Center message-type registry
- [GS Scrap Types](<GS Scrap Types.md>) — clipboard/scrap data-type registry
- [GSInfo](GSInfo.md) — index of the GS/OS technical fact tables
