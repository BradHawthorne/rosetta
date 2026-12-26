# GS Scrap Types

## Overview

This reference catalogs the globally-registered *scrap type numbers* recognized by the
Apple IIgs Scrap Manager (Tool #22, `$16`). A "scrap" is a single unit of data sitting on
the system clipboard; its type number is the tag that tells every application what shape
that data is in. Because one scrap can hold several typed representations at once, a copy
operation can offer plain text, a picture, and styled text side by side, and each pasting
application simply takes the richest form it knows how to read and ignores the rest.

## Why the Registry Exists

The clipboard is a single shared channel that every program on the machine reaches into, so
the type numbers behind it only work if the assignments are coordinated. The registry does
three jobs:

- It stops two developers from independently claiming the same number for different data.
- It lets any application decode a scrap correctly from its type number alone, with no prior
  agreement between the copier and the paster.
- It guarantees that system-wide formats — text, pictures, sounds, icons, color palettes —
  carry the same meaning everywhere, which is what makes cut/copy/paste feel seamless across
  unrelated applications.

## Notation

Each entry pairs a hexadecimal type number with the constant name that source code uses for
it, followed by a short description of what the scrap holds:

```
XXXX = scrapName    what it holds
```

## Core Types ($0000–$00FF)

These four are the base vocabulary every clipboard-aware program is expected to understand.

| Type | Name | Holds |
|------|------|-------|
| `$0000` | textScrap | Plain ASCII / MacRoman text, no formatting |
| `$0001` | picScrap | A QuickDraw II picture |
| `$0002` | sampledSoundScrap | Digitized audio in `rSoundSample` format |
| `$0064` | teStyleScrap | TextEdit style-run information (`$64` = 100 decimal) |

**textScrap (`$0000`)** is the universal baseline — the one format every application should be
able to paste. It carries unformatted characters with carriage-return (`$0D`) line endings,
following the Apple line-ending convention.

**picScrap (`$0001`)** is a recorded stream of QuickDraw II drawing opcodes, built by bracketing
drawing calls between `OpenPicture` and `ClosePicture`. It is the IIgs analog of the Macintosh
PICT format.

**sampledSoundScrap (`$0002`)**, sometimes written `soundScrap`, is 8-bit unsigned PCM audio in
the `rSoundSample` resource layout: a header giving sample rate, length, encoding, and loop
points, followed by the sample bytes. Playback runs through the Ensoniq ES5503 DOC wavetable
synthesizer.

**teStyleScrap (`$0064`)** carries the per-run font, size, style, and color attributes that
TextEdit needs to reconstruct styled text. It is meant to travel *alongside* textScrap, not
instead of it, so that a plain-text-only application can still paste the characters while a
style-aware one recovers the formatting.

## HyperCard IIgs Types ($16xx)

HyperCard IIgs registered a block of object types so its stack objects can move through the
clipboard. It keeps separate card-layer and background-layer paint, and objects can be copied
between cards, backgrounds, and whole stacks.

| Type | Name | Holds |
|------|------|-------|
| `$1601` | otherScrap | General-purpose stack objects |
| `$1602` | buttonScrap | A HyperCard button object |
| `$1603` | fieldScrap | A HyperCard text-field object |
| `$1604` | cardScrap | An entire card |
| `$1605` | cardPicScrap | Card-layer (paint) graphics |
| `$1606` | bkgndScrap | A background |
| `$1607` | bkgndPicScrap | Background-layer (paint) graphics |

## Icon, Graphics, and Reference Types

| Type | Name | Holds |
|------|------|-------|
| `$4945` | iconScrap | An icon image plus its mask |
| `$8001` | maskScrap | An icon or picture mask for transparency (labeled `rIcon` in HyperCard IIgs source, matching the `rIcon` resource type of the same number) |
| `$8002` | colorTableScrap | A Super Hi-Res color palette (32 bytes) |
| `$8003` | resourceRefScrap | A reference to a resource, by type and ID |

**iconScrap (`$4945`)** uses the ASCII bytes `'IE'` as its number — most likely a mnemonic for
"Icon Editor." Numerically this value falls inside the application band (below `$8000`), but it
is an Apple assignment carried as readable characters rather than a coordinate in the reserved
range.

**maskScrap (`$8001`)** carries a transparency mask for an icon or picture. Its number `$8001`
coincides with the `rIcon` resource type of the same value — the HyperCard IIgs source labels this
scrap constant `rIcon` — following the same practice seen with `rPString` (`$8006`) of aligning a
scrap type number with the resource type it mirrors. Note the coincidence is numeric: the `rIcon`
resource is a full icon (image plus mask), whereas the maskScrap payload is the mask alone.

**colorTableScrap (`$8002`)**, also seen as `colorSetScrap` or `colorScrap`, is one Super Hi-Res
palette: 16 color entries stored as 16-bit words, so 32 bytes total. Each entry names a 12-bit
color (4 bits each of red, green, and blue). The SHR display carries 16 such palettes of 16
colors, for 256 simultaneous slots drawn from a 4096-color space.

**resourceRefScrap (`$8003`)** puts only a resource's type and ID on the clipboard rather than
its bytes, letting large payloads be shared by reference instead of copied wholesale.

## String Types

| Type | Name | Holds |
|------|------|-------|
| `$8006` | rPString | A Pascal-format (length-prefixed) string, from HyperCard IIgs |

The number here deliberately coincides with the `rPString` resource type of the same value.

## Type-Number Ranges

The whole 16-bit space is partitioned so that Apple and third parties never collide:

| Range | Owner |
|-------|-------|
| `$0000`–`$00FF` | Reserved for Apple (the core types) |
| `$0100`–`$7FFF` | Available to applications and third parties |
| `$8000`–`$FFFF` | Reserved for Apple (special/system types) |

Within the application band, a common convention is to spell a type with a two-byte creator or
format code — for example `'AW'` = `$4157` for AppleWorks. Developers who needed a genuinely
unique, globally-registered number instead of an ad-hoc creator code drew from the A2PRO
sub-allocation described next.

## Third-Party Allocations

| Range | Allocation |
|-------|------------|
| `$7000`–`$7FFF` | A2PRO (Tim Tobin / "Lunatic" Bruce E'Sex) |

This block sits inside the application band and was set aside for the A2PRO developer group,
which tracked individual assignments within it through its area on the GEnie online service.

## Related Toolsets

Scrap data is produced and consumed by several toolsets. The tool numbers below are the values
from the toolbox call registry (hex, with decimal in parentheses):

| Tool number | Toolset | Relationship to scrap |
|-------------|---------|-----------------------|
| `$16` (22) | Scrap Manager | Owns the clipboard: `ZeroScrap` / `PutScrap` / `GetScrap` |
| `$04` (4)  | QuickDraw II | Records picScrap (`$0001`) via `OpenPicture` / `ClosePicture` |
| `$22` (34) | TextEdit | Produces textScrap (`$0000`) and teStyleScrap (`$0064`) |
| `$14` (20) | LineEdit | Cut/paste via `LEToScrap` / `LEFromScrap` |
| `$08` (8)  | Sound Tool Set | Source of sampledSoundScrap (`$0002`) data |
| `$1E` (30) | Resource Manager | Target of resourceRefScrap (`$8003`) references |

The Scrap Manager itself lives in ROM bank `$FC` and, like every toolset, is entered through the
toolbox's shared Tool Locator dispatch (`JSL $E10000`, with the tool number `$16` in the low byte
and the function number in the high byte), not through a private per-tool entry vector; its
principal clipboard calls are `ZeroScrap`, `PutScrap`, `GetScrap`, `GetScrapHandle`,
`GetScrapSize`, `GetScrapCount`, `GetIndScrap`, `LoadScrap`/`UnloadScrap` (memory-to-disk
management), `GetScrapPath`/`SetScrapPath`, and `ShowClipboard`.

## Using the Registry

- **Offer several formats at once.** When copying, put the data on the clipboard under every
  type you can render — for instance both textScrap and teStyleScrap for styled text — and let
  each pasting application choose the richest form it supports.
- **Always pair styled text with plain text.** Including textScrap next to teStyleScrap keeps
  the content pasteable in applications that understand no styling at all.
- **Sound uses the rSoundSample layout.** A sampledSoundScrap header records the sample rate,
  length, encoding, and loop points ahead of the 8-bit unsigned PCM data, which plays back on
  the Ensoniq ES5503 DOC.
- **Copy the whole HyperCard object.** When placing a HyperCard object on the clipboard, carry
  its script, properties, and position along with it.
- **Register in the A2PRO band for uniqueness.** Third-party developers who needed a globally
  unique scrap type drew a number from the A2PRO-allocated range (`$7000`–`$7FFF`).

## Historical Timeline

- The scrap-type registry was originated by Dave Lyons at Apple Computer, Inc.
- It was first set down on December 14, 1992, drawn from the System 6.0 interface files.
- On March 6, 1993, the HyperCard IIgs 1.1 object types (`$1601`–`$1607`) joined the registry.
- On March 30, 1995, the `$7000`–`$7FFF` block was allocated to the A2PRO developer group.

## Sources

The published basis for this table is Apple's own developer documentation:

- **Apple IIgs Toolbox Reference, Volume 2** — the Scrap Manager chapter, covering the two core
  types (text `$0000` and picture `$0001`).
- **Apple IIgs Toolbox Reference, Volume 3** — the TextEdit chapter, describing the style-run
  structure carried by teStyleScrap (`$0064`).
- **Apple IIgs Technical Note #99, *Supplemental Scrap Types*** (Deatherage/Reimer 1991, rev.
  Dave Lyons 1992) — the supplemental types it defines: `$0002`, `$0064`, `$4945`, and `$8001`–`$8003`.
- **Dave Lyons's *Apple IIgs Scrap Types* registry** (1992–1995) — the later assignments beyond the
  technote: the HyperCard IIgs types, the string type (`$8006`), and the A2PRO allocation, all of
  which post-date TN #99 (see the Historical Timeline).

The original interface header (`Scrap.h`) and the HyperCard IIgs 1.1 source were the development-era
files these constants were drawn from.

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

The Scrap Manager's own tool identity — Tool #22 / `$16`, resident in ROM bank `$FC` — is
corroborated by our in-tree ROM tool table at `docs/rom/TOOL_NUMBERING.md` and by the bank-`$FC`
disassembly at `docs/rom/bank_fc/scrap_manager/SCRAP_MANAGER.md` (which places the tool's code in the
`$FC8000` region). Like every toolset, it is actually reached through the shared Tool Locator
dispatch at `$E10000` with the tool number in the low byte and the function number in the high
byte — the Scrap Manager's own `_ScrapStartUp` loads `LDX #$0216` (tool `$16` in the low byte,
function `$02` in the high byte) — not through a private entry vector of its own.

We do **not** claim a disassembly-corroborated private dispatch address for the Scrap Manager. Some of
our in-tree scaffolding tables label `$E11600` as a `SCRAP_DISPATCH` vector, but that address is
honored/uncertain and appears mis-attributed: `$E11600` is a bank-`$E1` RAM location — not a
bank-`$FC` ROM entry point — and our own Memory Manager tables document it as `MemList`, the head of
the active memory list (`docs/api/toolbox/MEMORY_MANAGER.md:844`). The bank-`$FC` `SCRAP_MANAGER.md`
disassembly does not contain `$E11600` at all. Treat any specific Scrap Manager dispatch address as
unverified pending a fresh disassembly cross-check.

## Related References

- [GS Resource Types](<GS Resource Types.md>) — the resource-type registry (`rIcon`, `rSoundSample`, `rPString`, and the rest)
- [GS Request Codes](<GS Request Codes.md>) — SendRequest/AcceptRequests request-code registry
- [GS Message Type List](<GS Message Type List.md>) — Message Center message-type registry
