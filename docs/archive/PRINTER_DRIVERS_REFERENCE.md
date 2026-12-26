# System 6 Printer Drivers Technical Reference

## Overview

| Property | Value |
|----------|-------|
| Type | Technical Documentation |
| Version | 4.x |
| Original Author | Ben Koning (primarily) |
| Date | August 1990 - June 1991 |

## Purpose

This document is a technical reference for the Apple IIgs System 6 printer drivers: the print quality modes, spooling behavior, print-record fields, and color PicComment formats an application interacts with.

---

## ImageWriter Printer Driver (NEW.IW)

### General Information

| Property | Value |
|----------|-------|
| Path | `*/SYSTEM/DRIVERS/IMAGEWRITER` |
| Type | $BB |
| Aux Type | $0001 |
| Version | 4.2 |
| Requirements | System Disk 5.0 or later |

### Features

- Pop-up menus and improved Control Manager
- New entry point format (starting with zero byte)
- PrGetPrinterSpecs call for device detection
- Color/B&W ribbon detection
- Cut Sheet Feeder detection

### Print Quality Modes

| Mode | Description |
|------|-------------|
| Text Mode | ASCII text only with approximate font mapping |
| Faster | Graphics at 1X, unbold/bidirectional (80x72 dpi) |
| Standard | Graphics at 1X, bold/unidirectional (160x72 dpi) |
| Best | Graphics at 2X, bold/unidirectional (double resolution) |

### Draft Printing Features

- Mini-spooling for multiple-copy support
- Top-to-bottom printing (no reverse paper feed)
- Dynamic font attribute mapping:
  - Boldface
  - Underline
  - Italic
  - Point size
  - Font name
  - International characters
- Optimized character block transmission

### Graphics Printing Features

| Feature | Options |
|---------|---------|
| Resolution | Standard (1X), Better (2X) |
| Scaling | 100%, 50% |
| Orientation | Portrait, Landscape |
| Vertical Condense | 50% option |

### Speed Optimizations

1. **White Space Elimination**
   - 2-byte word white pixel detection
   - Fast skip over large white areas
   - General-case (portrait) and limited (landscape) versions

2. **Fast Path for Common Cases**
   - 640-mode portrait with hscaling=1
   - Pure B&W pixels from standard color table

3. **Run-Length Encoding**
   - Zero, repeating, non-repeating byte groups
   - Position, print-repeating, print-non-repeating commands

4. **Output Caching**
   - Minimum packet size: 32 bytes
   - Maximum packet size: 510 bytes (AppleTalk limit)

### Data Spooling

**Virtual Memory Method:**
- Memory allocation to memory then disk
- Arbitrary-length document support
- Dynamic band buffer allocation

**Memory Management:**
- Block-at-a-time allocation
- Configurable via `pFileBlockSize`
- Memory threshold via `pFileMemLimit`
- Flush to disk when memory low
- User ID type field: $1000

**Spool File:**
- Default path: `*/SYSTEM/DRIVERS/TMP.XXXX`
- Type: $00, Aux: $0000, Access: %Drb---WR
- Random suffix for unique naming
- Deleted after playback

### New Print Record Fields

| Field | Offset | Size | Description |
|-------|--------|------|-------------|
| internA | $1A | word | MasterSCB during PrValidate |
| pFileBlockSize | $64 | long | Spool malloc chunk size |
| pFileMemLimit | $68 | long | Spool min memory left |
| pCTable | $6C | long | Color table for imaging |
| pSCBList | $70 | long | SCB list for imaging |
| wQuality | $74 | word | Internal quality mode |
| wPaperCrWidth | $76 | word | Variable crWidth value |
| wResScaling | $78 | word | Blow-up for Better quality |

### Color Control PicComments

**PicComment KIND=251 - Fill Color Table:**
```
version     WORD    set to 0
signature   WORD    set to $A55A
tableno     WORD    0..15 (table to modify)
table       WORDS[16]  new color table values
reserved    LONG    set to 0
```

**PicComment KIND=252 - Change SCB Values:**
```
version     WORD    set to 0
signature   WORD    set to $A55A
Y1          WORD    first line to change (0..rPage.Y2)
Y2          WORD    last line to change (0..rPage.Y2)
SCBvalue    WORD    scanline-control-byte
reserved    LONG    set to 0
```

**PicComment KIND=250 - End of Page (Internal):**
```
version     WORD    set to 0
signature   WORD    set to $A55A
```

---

## ImageWriter LQ Printer Driver (LQ)

### General Information

| Property | Value |
|----------|-------|
| Path | `*/SYSTEM/DRIVERS/IMAGEWRITER.LQ` |
| Type | $BB |
| Aux Type | $0001 |
| Version | 4.2 |
| Original Authors | Ben Koning (high-level), Jason Harper (low-level) |
| Requirements | System Disk 5.0 or later |

### Print Quality Modes

| Mode | Description |
|------|-------------|
| Draft Mode | ASCII text only (LQ has nice fonts) |
| Standard | Graphics at 1X, LQ or IW resolution |
| Better | Graphics at 3X, printed at LQ resolution |

### 3X High-Quality Mode

- Off-screen graphics drawn at 300% life size
- Improved resolution for:
  - Mathematically defined objects (ovals, rects, roundrects)
  - Fonts (if large sizes installed)
- Printed using 3× printer pixels/inch
- Near-laser printer quality

### Interlaced Printing

For 2X vertical resolution (144 dpi):
- Minimum sheet feed: 1/144"
- Print head wire spacing: 1/72"
- Double print passes required
- 1/144" reverse line feeds

---

## HP DeskJet Driver (HP.DESKJET)

### General Information

| Property | Value |
|----------|-------|
| Printer | HP DeskJet Plus (2277A) |
| Type | Feature-reduced driver |
| Version | 1.0 |
| Original Author | Ben Koning |
| Date | August 1990 |

### Limitations

| Feature | Status |
|---------|--------|
| Color Support | No (must use standard B&W palette) |
| Grayscale | No arbitrary grayscale |
| Landscape Mode | Not supported |
| Draft Mode | Not supported |
| Reduction Modes | Not supported |
| PrPixelMap Subset | Not supported |
| AppleTalk | Not supported |

### Design Decisions

This driver intentionally breaks several "rules" for legitimate drivers:

1. **Minimal Feature Set**
   - Portrait only
   - No reduction modes
   - One (high) quality mode only

2. **No Text/Draft Mode**
   - Considered a fallacy in toolbox environment
   - Applications have no control over it

3. **Combined Dialogs**
   - Page Setup and Print Job use same dialog

4. **Direct Printing**
   - Pages printed at PrClosePage time
   - No PICT definition save-up

5. **PICT Optimization**
   - Internal PICT structure examination
   - Relieves DrawPicture of full-page clipping

---

## Common Driver Features

### Dialog Behavior

- Cut Sheet Feeder and Color Ribbon options polled from printer
- Enabled/disabled (dimmed) based on actual availability
- Shift-Option-Apple shows About box

**Warning:** Without non-blocking I/O port drivers, offline printers cause system hang.

### Status Suppression

If bit 15 of wDev is set in print record:
- Status message box not shown
- Cursor still changes to WaitCursor
- Manual feed dialog still appears

### Idle Procedure

- Internal Command-Period handler always runs
- User-installed idle procedure called additionally
- Better abort response than older drivers

---

## Driver Installation

### File Locations

| Driver | Path |
|--------|------|
| ImageWriter | `*/SYSTEM/DRIVERS/IMAGEWRITER` |
| ImageWriter LQ | `*/SYSTEM/DRIVERS/IMAGEWRITER.LQ` |
| HP DeskJet | `*/SYSTEM/DRIVERS/HP.DESKJET` |

### File Type

All drivers use:
- Type: $BB (Printer Driver)
- Aux Type: $0001
