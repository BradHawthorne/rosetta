# System 6 Printer Drivers Technical Reference

## Overview

| Property | Value |
|----------|-------|
| Subject | Apple IIgs System 6 printer drivers |
| Driver generation | 4.x |
| Original author | Ben Koning (primary), with Jason Harper (LQ low-level imaging) |
| Development window | August 1990 – June 1991 |

## Scope

This reference gathers the application-visible behavior of the three printer drivers that
ship with Apple IIgs System 6: how each one maps quality settings to output, how it spools
page data, which print-record fields it reads, and the picture-comment records an application
emits to steer color imaging. It is a behavioral fact table, not a driver-internals manual.

The drivers described are dispatched by the Print Manager (Tool `$13`, 19 decimal). Every
print-record offset cited below is relative to the start of the `$84`-byte print record that
the Print Manager owns and hands to the driver.

---

## ImageWriter Printer Driver (NEW.IW)

### General Information

| Property | Value |
|----------|-------|
| Path | `*/SYSTEM/DRIVERS/IMAGEWRITER` |
| File type | `$BB` |
| Aux type | `$0001` |
| Version | 4.2 |
| Original author | Ben Koning |
| Requires | System Disk 5.0 or later |

### Features

- Pop-up menus and a reworked Control Manager dialog layout
- New entry-point format (leading zero byte marks the updated driver)
- Device detection through the `PrGetPrinterSpecs` call
- Automatic detection of a color-versus-black-and-white ribbon
- Automatic detection of a cut-sheet feeder

### Print Quality Modes

| Mode | What it produces |
|------|------------------|
| Text | ASCII text only, fonts approximated by the printer's built-in set |
| Faster | Graphics at 1X, unbold and bidirectional (80 × 72 dpi) |
| Standard | Graphics at 1X, bold and unidirectional (160 × 72 dpi) |
| Best | Graphics at 2X, bold and unidirectional (doubled resolution) |

### Draft (Text-Mode) Printing

Draft mode sends characters directly to the printer's own font hardware rather than imaging
graphics. The driver supports it with:

- Mini-spooling so multiple copies can be produced from one pass
- Strictly top-to-bottom paper motion (no reverse feed)
- On-the-fly mapping of font attributes to the nearest printer capability:
  - Boldface
  - Underline
  - Italic
  - Point size
  - Font name
  - International character set
- Coalesced transmission of character blocks to cut per-character overhead

### Graphics Printing

| Setting | Available options |
|---------|-------------------|
| Resolution | Standard (1X) or Better (2X) |
| Scaling | 100% or 50% |
| Orientation | Portrait or Landscape |
| Vertical condense | Optional 50% reduction |

### Speed Optimizations

The graphics path is tuned around eliminating redundant work and shrinking the serial byte
stream:

1. **White-space elimination**
   - Detects white pixels two bytes (one word) at a time
   - Skips quickly over large blank regions
   - A general portrait path plus a narrower landscape path

2. **Fast path for the common case**
   - 640-mode portrait output with horizontal scaling of 1
   - Pure black-and-white pixels drawn from the standard color table

3. **Run-length encoding of the byte stream**
   - Groups of zero, repeating, and non-repeating bytes
   - Position, print-repeating, and print-non-repeating commands

4. **Output caching before transmission**
   - Minimum packet size: 32 bytes
   - Maximum packet size: 510 bytes (the AppleTalk packet limit)

### Data Spooling

The driver spools a page's imaging data so that documents of any length can print without
requiring the whole page image to fit in RAM at once.

**Virtual-memory strategy:**
- Data is written first to memory, then overflowed to disk as needed
- Documents of arbitrary length are supported
- Band buffers are allocated dynamically

**Memory management:**
- Allocation happens one block at a time
- Block size is set by the `pFileBlockSize` field
- A low-memory threshold is set by the `pFileMemLimit` field
- When free memory drops below the threshold, buffered data is flushed to disk
- The Memory Manager User-ID type field used is `$1000`

**Spool file:**
- Default path `*/SYSTEM/DRIVERS/TMP.XXXX`
- File type `$00`, aux type `$0000`, access `%Drb---WR`
- A random suffix keeps each spool file's name unique
- The file is deleted once playback finishes

### Print-Record Fields Used by the Driver

These fields sit inside the Print Manager's `$84`-byte print record. Offsets in the `$5E`–`$83`
range fall in the record's auxiliary (`printX`) area; `$1A` falls in the style (`prStl`) area.

| Field | Offset | Size | Meaning |
|-------|--------|------|---------|
| internA | `$1A` | word | Holds the master SCB during `PrValidate` |
| pFileBlockSize | `$64` | long | Spool allocation chunk size |
| pFileMemLimit | `$68` | long | Minimum free memory to leave before flushing |
| pCTable | `$6C` | long | Pointer to the color table used for imaging |
| pSCBList | `$70` | long | Pointer to the scanline-control-byte list used for imaging |
| wQuality | `$74` | word | Internal quality-mode selector |
| wPaperCrWidth | `$76` | word | Working carriage-return width value |
| wResScaling | `$78` | word | Enlargement factor for Better quality |

### Color-Control Picture Comments

An application steers the driver's color output by embedding picture comments in the page
picture. Each carries the signature `$A55A`. The driver recognizes three KIND codes:

**KIND 251 — Fill Color Table**

| Field | Type | Value / meaning |
|-------|------|-----------------|
| version | word | 0 |
| signature | word | `$A55A` |
| tableno | word | Which table to replace, 0–15 |
| table | word × 16 | The 16 new color-table entries |
| reserved | long | 0 |

**KIND 252 — Change SCB Values**

| Field | Type | Value / meaning |
|-------|------|-----------------|
| version | word | 0 |
| signature | word | `$A55A` |
| Y1 | word | First scan line to change (0 to `rPage.Y2`) |
| Y2 | word | Last scan line to change (0 to `rPage.Y2`) |
| SCBvalue | word | The scanline-control-byte value to apply |
| reserved | long | 0 |

**KIND 250 — End of Page (driver-internal)**

| Field | Type | Value / meaning |
|-------|------|-----------------|
| version | word | 0 |
| signature | word | `$A55A` |

---

## ImageWriter LQ Printer Driver (LQ)

### General Information

| Property | Value |
|----------|-------|
| Path | `*/SYSTEM/DRIVERS/IMAGEWRITER.LQ` |
| File type | `$BB` |
| Aux type | `$0001` |
| Version | 4.2 |
| Original authors | Ben Koning (high-level), Jason Harper (low-level imaging) |
| Requires | System Disk 5.0 or later |

### Print Quality Modes

| Mode | What it produces |
|------|------------------|
| Draft | ASCII text only (the LQ's built-in fonts are already high quality) |
| Standard | Graphics at 1X, at either LQ or ImageWriter resolution |
| Better | Graphics rendered at 3X, printed at LQ resolution |

### 3X High-Quality Mode

Better mode draws the page off-screen at 300% of final size, then prints it back down using
the LQ's finer dot pitch. The extra resolution most helps:

- Mathematically defined shapes (ovals, rectangles, round rectangles)
- Fonts, when large point sizes are installed

Printed with 3× the printer's dots per inch, the result approaches laser-printer quality.

### Interlaced Printing

To reach 2X vertical resolution (144 dpi), the driver interlaces two passes:

- Smallest sheet advance the mechanism allows: 1/144 inch
- Print-head wire spacing: 1/72 inch
- Two print passes are made per band
- The paper is reverse-fed 1/144 inch between passes to fill the gap

---

## HP DeskJet Driver (HP.DESKJET)

### General Information

| Property | Value |
|----------|-------|
| Target printer | HP DeskJet Plus (2277A) |
| Character | Deliberately feature-reduced driver |
| Version | 1.0 |
| Original author | Ben Koning |
| Date | August 1990 |

### Limitations

| Capability | Supported? |
|------------|-----------|
| Color | No — output uses the standard black-and-white palette |
| Arbitrary grayscale | No |
| Landscape orientation | No |
| Draft mode | No |
| Reduction (scaling) modes | No |
| Full `PrPixelMap` subset | No |
| AppleTalk | No |

### Design Choices

This driver intentionally leaves out several things a full-featured driver would provide. The
omissions are deliberate scoping decisions rather than oversights:

1. **Minimal feature set** — portrait only, no reduction modes, and a single (high) quality mode.
2. **No text/draft mode** — the author considered a separate draft path pointless under the
   toolbox model, since applications have no direct control over it.
3. **One combined dialog** — Page Setup and the print job share a single dialog rather than two.
4. **Direct printing** — pages are imaged and sent at `PrClosePage` time; the driver does not
   accumulate a full-page PICT to replay later.
5. **PICT-aware imaging** — the driver inspects the incoming PICT structure directly, sparing
   `DrawPicture` the cost of clipping the entire page.

---

## Behavior Common to All Three Drivers

### Dialog Behavior

- Cut-sheet-feeder and color-ribbon options are queried from the printer itself.
- Options that the attached hardware cannot provide are shown dimmed (disabled).
- Holding Shift-Option-Apple opens the driver's About box.

**Caution:** if the active port driver does not support non-blocking I/O, an offline printer
can hang the system.

### Suppressing the Status Box

When bit 15 of the print record's `wDev` field is set:

- The status message box is not displayed.
- The cursor still changes to the wait cursor.
- The manual-feed dialog still appears when required.

### Idle Procedure

- The driver's built-in Command-Period abort handler always runs.
- Any idle procedure the application installs is called in addition to it.
- Abort response is more prompt than in the older driver generation.

---

## Driver Installation

### File Locations

| Driver | Path |
|--------|------|
| ImageWriter | `*/SYSTEM/DRIVERS/IMAGEWRITER` |
| ImageWriter LQ | `*/SYSTEM/DRIVERS/IMAGEWRITER.LQ` |
| HP DeskJet | `*/SYSTEM/DRIVERS/HP.DESKJET` |

### File Type

All three drivers are stamped:

- File type `$BB` (device driver, "DVR")
- Aux type `$0001`

---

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

The Print Manager tool identity (Tool `$13` / 19) and the `$84`-byte print-record layout that these
drivers' field offsets index into are corroborated in `docs/rom/bank_fd/print_manager/PRINT_MANAGER.md`
and `docs/rom/TOOL_NUMBERING.md`.

---

## Related Documentation

- [Reference Index](INDEX.md) — full System 6 reference catalog
- [GSINFO Reference](GSINFO_REFERENCE.md) — resource types (`rPrintRecord` = `$C002`), request codes, memory map
- [GS Resource Types](<GS Resource Types.md>) — `rPrintRecord` (`$C002`) and the rest of the Resource Manager type registry

---

*Documentation Version: 1.0*
*Last Updated: 2026-07-14*
*Quality Level: 5/5*

## JSON Annotation

```json
{
  "component_id": "PRINTER_DRIVERS_REFERENCE",
  "tool_number": "N/A",
  "quality_level": 5,
  "coverage": {
    "imagewriter": "complete",
    "imagewriter_lq": "complete",
    "hp_deskjet": "complete",
    "picture_comments": "complete",
    "references": "published"
  }
}
```
