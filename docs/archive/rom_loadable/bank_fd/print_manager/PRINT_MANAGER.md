# Print Manager Documentation (Tool #13)

| Property | Value |
|----------|-------|
| Component | Print Manager Documentation (Tool #13) |
| Tool Number | $13 (19) |
| Location | Banks $FD-$FE (Toolbox) |
| ROM Versions | 3.2 |
| Source Files | `GSToolbox/PrintMgr/` |


Source: `GSToolbox/PrintMgr/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 3.2
Tool Number: $13 (19)

## Overview

The Print Manager provides a unified printing interface for Apple IIGS applications, abstracting different printer types through a driver architecture. It handles print dialogs, page setup, spooling, and coordinates with printer-specific and port-specific drivers.

### Key Features

1. **Printer abstraction** - Unified API for all printers
2. **Driver architecture** - Pluggable printer drivers
3. **Print dialogs** - Standard setup and job dialogs
4. **Spool printing** - Background print queue
5. **Multiple ports** - Serial, parallel, AppleTalk

## Three-Layer Architecture

```
┌─────────────────────────────────────┐
│         Application Layer            │
│    (Print Manager API - Tool #13)    │
├─────────────────────────────────────┤
│       Printer Driver Layer           │
│  ImageWriter, LaserWriter, Epson...  │
├─────────────────────────────────────┤
│         Port Driver Layer            │
│   Serial, Parallel, AppleTalk        │
└─────────────────────────────────────┘
```

## Print Record

### Structure Overview

```
Print Record ($84 bytes):
  ┌────────────────────────────────────────┐
  │ prVersion   (2)  - Record version      │
  │ prInfo      (14) - Page information    │
  │ rPage       (8)  - Paper rectangle     │
  │ prStl       (12) - Style settings      │
  │ prInfoPT    (14) - Printer-specific    │
  │ prXInfo     (24) - Extended info       │
  │ prJob       (20) - Job settings        │
  │ printX      (38) - Auxiliary data      │
  └────────────────────────────────────────┘
```

### Page Information

```
prInfo Subrecord:
  iDev   - Device identifier
  iVRes  - Vertical DPI (72, 144, 300...)
  iHRes  - Horizontal DPI
  rPage  - Printable area rectangle
```

### Style Settings

```
prStl Subrecord:
  wDev      - Printer/quality code
  feed      - Paper feed method
  port      - Output port
  quality   - Print quality level
  paperType - Paper size selection
  vMargin   - Vertical margin
```

### Job Settings

```
prJob Subrecord:
  iFstPage  - First page to print
  iLstPage  - Last page to print
  iCopies   - Number of copies
  bJDocLoop - Spool mode
  pIdleProc - Background idle procedure
  pFileName - Spool file path
```

## Printing Sequence

### Standard Print Loop

```
1. PMLoadDriver (driverName)
   Load appropriate printer driver

2. PrDefault (prRecHandle)
   Initialize print record with defaults

3. PrValidate (prRecHandle)
   Validate and update record

4. PrStlDialog (prRecHandle)
   Display Page Setup dialog
   User selects paper, orientation

5. PrJobDialog (prRecHandle)
   Display Print dialog
   User selects pages, copies

6. prPort = PrOpenDoc (prRecHandle)
   Open printing graphics port

7. For each page:
     PrOpenPage (prPort, pageRect)
     [draw page content using QuickDraw]
     PrClosePage (prPort)

8. PrCloseDoc (prPort)
   Close document, finish printing

9. PrPicFile (...)
   Process spool file if spooling
```

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| PMBootInit | $0113 | Boot-time initialization |
| PMStartUp | $0213 | Application startup |
| PMShutDown | $0313 | Application shutdown |
| PMVersion | $0413 | Get version number |
| PMReset | $0513 | Reset |
| PMStatus | $0613 | Check if active |

### Driver Management

| Call | Number | Description |
|------|--------|-------------|
| PMLoadDriver | $0913 | Load printer driver |
| PMUnloadDriver | $0A13 | Unload current driver |
| PMGetPrinterSpecs | $0B13 | Get printer capabilities |
| PMSetPrinterSpecs | $0C13 | Set printer parameters |

### Print Record

| Call | Number | Description |
|------|--------|-------------|
| PrDefault | $0D13 | Initialize with defaults |
| PrValidate | $0E13 | Validate print record |

### Dialogs

| Call | Number | Description |
|------|--------|-------------|
| PrStlDialog | $0F13 | Page Setup dialog |
| PrJobDialog | $1013 | Print dialog |
| PrDlgMain | $1113 | Custom dialog handler |

### Document

| Call | Number | Description |
|------|--------|-------------|
| PrOpenDoc | $1213 | Open print document |
| PrCloseDoc | $1313 | Close print document |
| PrOpenPage | $1413 | Begin page |
| PrClosePage | $1513 | End page |
| PrPicFile | $1613 | Process spool file |

### Utilities

| Call | Number | Description |
|------|--------|-------------|
| PrError | $1713 | Get/set error |
| PrGetPrinterList | $1813 | Get available printers |
| PrChoosePrinter | $1913 | Chooser dialog |

## Printer Drivers

### ImageWriter

```
ImageWriter.IIGS:
  - 72 DPI draft
  - 80 DPI standard
  - 144 DPI high quality
  - Serial connection
  - Color ribbon support

ImageWriter.LQ:
  - Letter quality
  - 216 DPI
  - Serial connection
```

### LaserWriter

```
LaserWriter:
  - 300 DPI
  - PostScript output
  - AppleTalk connection
  - Page description language
```

### StyleWriter

```
StyleWriter:
  - 360 DPI inkjet
  - Serial connection
  - Color support
```

## Spool Printing

### Spool Process

```
Spool Mode (bJDocLoop = 1):
  1. Application draws to spool port
  2. QuickDraw pictures saved to file
  3. PrCloseDoc returns immediately
  4. PrPicFile processes in background
  5. Print Monitor handles queue

Benefits:
  - Application not blocked
  - Background printing
  - Print queue management
```

### Spool File Format

```
Spool File:
  Header:
    - Version
    - Page count
    - Print record copy
  Pages:
    - QuickDraw picture per page
    - Complete drawing opcodes
```

## Idle Processing

```
Background Printing:
  pIdleProc called during:
    - Data transmission
    - Waiting for printer
    - Spool processing

  Idle Procedure:
    - Check for user cancel
    - Update progress display
    - Handle background tasks
```

## Source Files

| File | Description |
|------|-------------|
| PrintMgr.asm | Print Manager dispatch |
| PrintMgr.equ | Equates and structures |
| PrCommon/ | Common printing code |
| ImageWriter/ | ImageWriter driver |
| LaserWriter/ | LaserWriter driver |
| Epson/ | Epson driver |
| StyleWriter/ | StyleWriter driver |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| QuickDraw | Graphics rendering |
| Dialog Manager | Print dialogs |
| Resource Manager | Dialog resources |
| Serial Tools | Serial port access |
| AppleTalk | Network printing |

## References

- GSToolbox/PrintMgr/
- Apple IIGS Toolbox Reference Volume 2