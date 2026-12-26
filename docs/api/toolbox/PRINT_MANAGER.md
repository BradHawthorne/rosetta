# Print Manager Component Documentation

## Overview

| Property | Value |
|----------|-------|
| Component | Print Manager |
| Tool Number | $13 |
| Version | $0302 (System 6.0.1) |
| ROM Versions | Loadable tool (not in ROM) |
| Source Files | `GSToolbox/PrintMgr/printmgr.asm`, `prchooser.asm`, `PrintMgr.equ` |
| Dependencies | Memory Manager ($02), List Manager ($1C), Dialog Manager ($15), Loader |
| Dependents | All printing applications, Printer Drivers, Port Drivers |
| Authors | Luc Barthelet, VersionSoft, Steven Glass, Suki Lee, Harry Yee, Dave Lyons (Apple Computer, 1986-1993) |

## Purpose

The Print Manager provides a unified printing interface between applications and printer/port drivers:
- **Driver management**: Load/unload printer and port drivers dynamically
- **Configuration storage**: Persist printer selection in Printer.Setup file
- **Print dialog support**: Page Setup (Style) and Print (Job) dialogs
- **Document printing**: Open/close documents and pages for spooled output
- **Network printing**: AppleTalk zone and printer name management
- **Driver dispatch**: Route application calls to appropriate printer/port drivers

## Historical Context

### The GS/OS Print Architecture

Unlike earlier Apple II systems with hardcoded printer routines, the Apple IIGS uses a modular driver architecture:

```
GS/OS Print Architecture
════════════════════════════════════════════════════════════════

     Application
         │
         ▼
┌─────────────────────────────────────────────────────────────┐
│                    PRINT MANAGER                             │
│ ─────────────────────────────────────────────────────────── │
│  • Loads/unloads drivers from */System/Drivers/             │
│  • Reads/writes Printer.Setup configuration                 │
│  • Dispatches calls to current printer/port drivers         │
│  • Manages AppleTalk printer selection                      │
└─────────────────────────────────────────────────────────────┘
         │                          │
         ▼                          ▼
┌─────────────────────┐    ┌─────────────────────┐
│   PRINTER DRIVER    │    │    PORT DRIVER      │
│   ────────────────  │    │    ────────────     │
│   ImageWriter       │    │    Direct Connect   │
│   LaserWriter       │    │    AppleTalk        │
│   Epson             │    │    Serial           │
│   StyleWriter       │    │                     │
└─────────────────────┘    └─────────────────────┘
         │                          │
         └──────────┬───────────────┘
                    ▼
            ┌───────────────┐
            │   HARDWARE    │
            │   ──────────  │
            │   Printer     │
            │   (via port)  │
            └───────────────┘
```

### Driver Discovery

The Print Manager scans */System/Drivers/ for printer and port drivers:

```
Driver Folder Structure
════════════════════════════════════════════════════════════════
*/System/Drivers/
├── ImageWriter          (Printer driver, type $BC)
├── LaserWriter          (Printer driver, type $BC)
├── Epson               (Printer driver, type $BC)
├── StyleWriter         (Printer driver, type $BC)
├── Direct.Connect      (Port driver, type $BB)
├── AppleTalk           (Port driver, type $BB)
├── Serial              (Port driver, type $BB)
└── Printer.Setup       (Configuration file)

File Types:
  $BC = Printer driver
  $BB = Port driver
```

### Printer.Setup Configuration

User preferences are stored in a configuration file:

```
Printer.Setup File Contents
════════════════════════════════════════════════════════════════
Offset  Size   Field              Description
──────  ─────  ─────────────────  ──────────────────────────────
+$00    33     Current Printer    Pascal string (driver name)
+$21    33     Current Port       Pascal string (driver name)
+$42    16     User Name          Network user name
+$52    33     Network Name       AppleTalk printer name
+$73    33     Zone Name          AppleTalk zone name
──────  ─────  ─────────────────  ──────────────────────────────

Location (System 6.0+):
  - If on AppleShare: "/:xxx:Users:username:Setup:Printer.Setup"
  - Otherwise: "*/System/Drivers/Printer.Setup"
```

### Print Flow

A typical print job follows this sequence:

```
Application Print Sequence
════════════════════════════════════════════════════════════════

1. Initialization:
   PMStartUp(userID)              ; Load Print Manager
   PrDefault(&printRec)           ; Get default print settings

2. Configuration (one-time or on user request):
   PrStlDialog(&printRec)         ; Page Setup dialog
   PrJobDialog(&printRec)         ; Print dialog

3. Print Document:
   PrOpenDoc(&printRec, 0, 0)     ; Open print job
   for each page:
     PrOpenPage(0, 0)             ; Start page
     [QuickDraw calls]            ; Draw page content
     PrClosePage()                ; End page
   PrCloseDoc()                   ; End job (spool to printer)

4. Cleanup:
   PMShutDown()                   ; Unload manager
```

## Architecture Diagram

```
┌─────────────────────────────────────────────────────────────────────────────┐
│                       PRINT MANAGER ARCHITECTURE                             │
├─────────────────────────────────────────────────────────────────────────────┤
│                                                                              │
│   Application Layer                                                          │
│   ════════════════                                                           │
│   ┌─────────────────────────────────────────────────────────────────┐       │
│   │  Application Code                                                │       │
│   │  ────────────────                                                │       │
│   │  _PMStartUp(userID)              ; Initialize                    │       │
│   │  _PrDefault(&printRec)           ; Get defaults                  │       │
│   │  _PrStlDialog(&printRec)         ; Page Setup                    │       │
│   │  _PrJobDialog(&printRec)         ; Print dialog                  │       │
│   │  _PrOpenDoc(&printRec, 0, 0)     ; Start job                    │       │
│   │  _PrOpenPage(0, 0)               ; Start page                    │       │
│   │  [QuickDraw drawing...]          ; Draw content                  │       │
│   │  _PrClosePage()                  ; End page                      │       │
│   │  _PrCloseDoc()                   ; End job                       │       │
│   └─────────────────────────────────────────────────────────────────┘       │
│                                    │                                         │
│                                    ▼                                         │
│   Print Manager ($13)                                                        │
│   ═══════════════════                                                        │
│   ┌────────────────────┐  ┌────────────────────┐  ┌────────────────────┐    │
│   │ Startup/Config     │  │ Printer Calls      │  │ Port Calls         │    │
│   │ ────────────────── │  │ ────────────────── │  │ ────────────────── │    │
│   │ PMStartUp          │  │ PrDefault          │  │ PrDevStartup       │    │
│   │ PMShutDown         │  │ PrValidate         │  │ PrDevShutdown      │    │
│   │ PMLoadDriver       │  │ PrStlDialog        │  │ PrDevOpen          │    │
│   │ PMUnloadDriver     │  │ PrJobDialog        │  │ PrDevRead          │    │
│   │ PrChooser          │  │ PrOpenDoc/Page     │  │ PrDevWrite         │    │
│   │                    │  │ PrCloseDoc/Page    │  │ PrDevClose         │    │
│   │                    │  │ PrPicFile          │  │ PrDevStatus        │    │
│   │                    │  │ PrPixelMap         │  │ PrDevIsItSafe      │    │
│   │                    │  │ PrControl          │  │                    │    │
│   └────────────────────┘  └────────────────────┘  └────────────────────┘    │
│   ┌────────────────────┐  ┌────────────────────┐                            │
│   │ Name Management    │  │ Document Info      │                            │
│   │ ────────────────── │  │ ────────────────── │                            │
│   │ PMGet/SetPrinter   │  │ PMGetDocName       │                            │
│   │ PMGet/SetPort      │  │ PMSetDocName       │                            │
│   │ PMGet/SetUser      │  │                    │                            │
│   │ PMGet/SetNetwork   │  │                    │                            │
│   │ PMGet/SetZone      │  │                    │                            │
│   └────────────────────┘  └────────────────────┘                            │
│                                    │                                         │
│                    ┌───────────────┴───────────────┐                        │
│                    ▼                               ▼                        │
│   ┌────────────────────────────┐   ┌────────────────────────────┐          │
│   │     PRINTER DRIVERS        │   │      PORT DRIVERS          │          │
│   │ ────────────────────────── │   │ ──────────────────────────  │          │
│   │ ┌─────────────────────┐    │   │ ┌─────────────────────┐    │          │
│   │ │ ImageWriter         │    │   │ │ Direct.Connect      │    │          │
│   │ │ ─────────────────── │    │   │ │ ─────────────────── │    │          │
│   │ │ PrDefault           │    │   │ │ DevStartup          │    │          │
│   │ │ PrValidate          │    │   │ │ DevOpen/Close       │    │          │
│   │ │ PrStlDialog         │    │   │ │ DevRead/Write       │    │          │
│   │ │ PrJobDialog         │    │   │ │ DevStatus           │    │          │
│   │ │ PrOpen/CloseDoc     │    │   │ └─────────────────────┘    │          │
│   │ │ PrOpen/ClosePage    │    │   │ ┌─────────────────────┐    │          │
│   │ └─────────────────────┘    │   │ │ AppleTalk           │    │          │
│   │ ┌─────────────────────┐    │   │ │ ─────────────────── │    │          │
│   │ │ LaserWriter         │    │   │ │ + Network browsing  │    │          │
│   │ │ Epson               │    │   │ │ + Zone selection    │    │          │
│   │ │ StyleWriter         │    │   │ └─────────────────────┘    │          │
│   │ │ ...                 │    │   │                            │          │
│   │ └─────────────────────┘    │   │                            │          │
│   └────────────────────────────┘   └────────────────────────────┘          │
│                                                                              │
└─────────────────────────────────────────────────────────────────────────────┘
```

## Driver Call Tables

### Printer Driver Calls

Printer drivers export a jump table at the start of their code:

```
Printer Driver Jump Table
════════════════════════════════════════════════════════════════
Index  Offset  Name              PM Call   Description
─────  ──────  ────────────────  ────────  ─────────────────────────
0      $00     PrDefault         $0913     Initialize print record
1      $04     PrValidate        $0A13     Validate print record
2      $08     PrStlDialog       $0B13     Page Setup dialog
3      $0C     PrJobDialog       $0C13     Print dialog
4      $10     PrDrvrVer         $2313     Driver version
5      $14     PrOpenDoc         $0E13     Start document
6      $18     PrCloseDoc        $0F13     End document
7      $1C     PrOpenPage        $1013     Start page
8      $20     PrClosePage       $1113     End page
9      $24     PrPicFile         $1213     Print from picture file
10     $28     PrControl         $1313     Driver control
11     $2C     PrError           $1413     Get error status
12     $30     PrSetError        $1513     Set error status
13     $34     GetDeviceName     $1713     Get printer name
14     $38     PrPixelMap        $0D13     Print pixel map
15     $3C     PrGetPrinterSpecs $1813     Get printer capabilities
16     $40     PrGetPgOrientation $3813    Get page orientation
─────  ──────  ────────────────  ────────  ─────────────────────────
```

### Port Driver Calls

Port drivers export their own jump table:

```
Port Driver Jump Table
════════════════════════════════════════════════════════════════
Index  Offset  Name           PM Call   Description
─────  ──────  ─────────────  ────────  ─────────────────────────
0      $00     DevPrChanged   $1913     Printer selection changed
1      $04     DevStartup     $1A13     Initialize port
2      $08     DevShutdown    $1B13     Shutdown port
3      $0C     DevOpen        $1C13     Open connection
4      $10     DevRead        $1D13     Read from port
5      $14     DevWrite       $1E13     Write to port
6      $18     DevClose       $1F13     Close connection
7      $1C     DevStatus      $2013     Get port status
8      $20     DevAsyncRead   $2113     Asynchronous read
9      $24     DevWriteBack   $2213     Write-back (bidirectional)
10     $28     PrPortVer      $2413     Port driver version
11     $2C     DevIsItSafe    $3013     Check if safe to print
─────  ──────  ─────────────  ────────  ─────────────────────────
```

## Entry Points

| Call Number | Name | Parameters In | Parameters Out |
|-------------|------|---------------|----------------|
| $0113 | PMBootInit | — | — |
| $0213 | PMStartUp | userID:word, dpage:word | — |
| $0313 | PMShutDown | — | — |
| $0413 | PMVersion | — | version:word |
| $0513 | PMReset | — | — |
| $0613 | PMActive | — | active:word |
| $0913 | PrDefault | printRec:long | — |
| $0A13 | PrValidate | printRec:long | changed:word |
| $0B13 | PrStlDialog | printRec:long | ok:word |
| $0C13 | PrJobDialog | printRec:long | ok:word |
| $0D13 | PrPixelMap | srcLoc:long, srcRect:long, colorFlag:word | — |
| $0E13 | PrOpenDoc | printRec:long, printPort:long, ioBuf:long | — |
| $0F13 | PrCloseDoc | printPort:long | — |
| $1013 | PrOpenPage | printPort:long, pageFrame:long | — |
| $1113 | PrClosePage | printPort:long | — |
| $1213 | PrPicFile | printRec:long, printPort:long, ioBuf:long, devBuf:long, prStatus:long | — |
| $1313 | PrControl | prPort:long, ctlNum:word, ctlData:long | — |
| $1413 | PrError | — | error:word |
| $1513 | PrSetError | error:word | — |
| $1613 | PrChooser | — | result:word |
| $1713 | PrGetDeviceName | — | name:long |
| $1813 | PrGetPrinterSpecs | specs:long | — |
| $1913 | PrDevPrChanged | — | — |
| $1A13 | PrDevStartup | — | — |
| $1B13 | PrDevShutdown | — | — |
| $1C13 | PrDevOpen | — | — |
| $1D13 | PrDevRead | buffer:long, count:word | actual:word |
| $1E13 | PrDevWrite | buffer:long, count:word | actual:word |
| $1F13 | PrDevClose | — | — |
| $2013 | PrDevStatus | — | status:word |
| $2113 | PrDevAsyncRead | buffer:long, count:word, callback:long | — |
| $2213 | PrDevWriteBack | buffer:long, count:word | actual:word |
| $2313 | PrDrvrVer | — | version:word |
| $2413 | PrPortVer | — | version:word |
| $2513 | PMGetZoneName | — | name:long |
| $2613 | PMSetZoneName | name:long | — |
| $2713 | PMInsertDisk | — | — |
| $2813 | PMGetPrinterName | — | name:long |
| $2913 | PMGetPortName | — | name:long |
| $2A13 | PMGetUserName | — | name:long |
| $2B13 | PMGetNetWorkName | — | name:long |
| $2C13 | PMSetPrinterName | name:long | — |
| $2D13 | PMSetPortName | name:long | — |
| $2E13 | PMSetUserName | name:long | — |
| $2F13 | PMSetNetWorkName | name:long | — |
| $3013 | PrDevIsItSafe | — | safe:word |
| $3413 | PMUnloadDriver | which:word | — |
| $3513 | PMLoadDriver | which:word | — |
| $3613 | PMGetDocName | — | name:long |
| $3713 | PMSetDocName | name:long | — |
| $3813 | PrGetPgOrientation | — | orient:word |

## Function Reference

### Startup and Configuration

#### PMStartUp ($0213)

**Initialize Print Manager and load configured drivers.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: PMStartUp                                                          │
│ Number:   $0213                                                              │
│ Purpose:  Initialize Print Manager, load drivers                             │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:WORD - User ID                                               │
│           PUSH:WORD - Direct page address                                    │
│ Output:   C = Clear on success                                               │
├─────────────────────────────────────────────────────────────────────────────┤
│ What it does:                                                                │
│   1. Initializes internal state                                              │
│   2. Loads List Manager if not already loaded                               │
│   3. Scans */System/Drivers/ for printer/port drivers                       │
│   4. Reads Printer.Setup configuration file                                  │
│   5. Loads currently selected printer and port drivers                      │
│   6. Initializes document name pointer to "Unknown"                         │
│   7. Sets Work Area Pointer (WAP)                                           │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - If Drivers folder cannot be opened, returns without loading     │
│           - Creates default Printer.Setup if missing                         │
│           - System 6.0+: Supports AppleShare user folder for config         │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### PrChooser ($1613)

**Display printer selection dialog (legacy).**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: PrChooser                                                          │
│ Number:   $1613                                                              │
│ Purpose:  Display printer selection (replaced by Control Panel)              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    None                                                               │
│ Output:   WORD - TRUE (always, for compatibility)                           │
├─────────────────────────────────────────────────────────────────────────────┤
│ System 6.0+ Behavior:                                                        │
│   - Displays alert: "Please use the Control Panel desk accessory            │
│     to select a printer."                                                    │
│   - Always returns TRUE for compatibility with apps expecting               │
│     a result indicating "OK" was clicked                                     │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - The Choose Printer functionality was moved to Control Panel     │
│           - This call kept for compatibility with older applications        │
└─────────────────────────────────────────────────────────────────────────────┘
```

### Document Printing

#### PrOpenDoc ($0E13)

**Start a print document.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: PrOpenDoc                                                          │
│ Number:   $0E13                                                              │
│ Purpose:  Begin a print job                                                  │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:LONG - Pointer to print record                               │
│           PUSH:LONG - Pointer to print port (or NIL)                        │
│           PUSH:LONG - Pointer to I/O buffer (or NIL)                        │
│ Output:   Print port initialized for drawing                                 │
├─────────────────────────────────────────────────────────────────────────────┤
│ What it does:                                                                │
│   1. Dispatches to printer driver's PrOpenDoc                               │
│   2. Sets up print port for QuickDraw calls                                 │
│   3. Initializes spooling if needed                                          │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - Must be followed by PrOpenPage before drawing                   │
│           - Print port becomes current QuickDraw port                        │
│           - Call PrCloseDoc when document is complete                       │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### PrOpenPage ($1013) / PrClosePage ($1113)

**Start and end a page.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Functions: PrOpenPage / PrClosePage                                          │
│ Numbers:   $1013 / $1113                                                     │
│ Purpose:   Bracket page content                                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ PrOpenPage Input:                                                            │
│   PUSH:LONG - Print port (or NIL for current)                               │
│   PUSH:LONG - Page frame rectangle (or NIL for default)                     │
│                                                                              │
│ PrClosePage Input:                                                           │
│   PUSH:LONG - Print port (or NIL for current)                               │
├─────────────────────────────────────────────────────────────────────────────┤
│ Usage:                                                                       │
│   for each page:                                                             │
│     PrOpenPage(printPort, pageFrame)                                        │
│     [QuickDraw drawing calls - MoveTo, DrawString, etc.]                    │
│     PrClosePage(printPort)                                                  │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - All drawing between Open/Close goes to page                     │
│           - Page frame can override default page size                        │
│           - Call for each page of document                                   │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### PrCloseDoc ($0F13)

**End print document and spool to printer.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: PrCloseDoc                                                         │
│ Number:   $0F13                                                              │
│ Purpose:  Complete print job and send to printer                             │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:LONG - Print port                                            │
│ Output:   Document sent to printer                                           │
├─────────────────────────────────────────────────────────────────────────────┤
│ What it does:                                                                │
│   1. Closes spooling                                                         │
│   2. Sends data to printer (may take time)                                  │
│   3. Cleans up print port                                                    │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - This is where actual printing occurs                            │
│           - May display progress dialog                                      │
│           - Check PrError afterward for status                              │
└─────────────────────────────────────────────────────────────────────────────┘
```

### Dialogs

#### PrStlDialog ($0B13)

**Display Page Setup dialog.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: PrStlDialog                                                        │
│ Number:   $0B13                                                              │
│ Purpose:  Page Setup (style) dialog                                          │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:LONG - Pointer to print record                               │
│ Output:   WORD - TRUE if OK, FALSE if Cancel                                │
│           Print record updated with user selections                          │
├─────────────────────────────────────────────────────────────────────────────┤
│ Dialog Options (typical):                                                    │
│   - Paper size (US Letter, A4, Legal, etc.)                                 │
│   - Orientation (Portrait/Landscape)                                         │
│   - Scaling percentage                                                       │
│   - Printer-specific options                                                 │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - Usually accessed via File > Page Setup menu                     │
│           - Save print record with document for later printing              │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### PrJobDialog ($0C13)

**Display Print dialog.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: PrJobDialog                                                        │
│ Number:   $0C13                                                              │
│ Purpose:  Print (job) dialog                                                 │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:LONG - Pointer to print record                               │
│ Output:   WORD - TRUE if OK (print), FALSE if Cancel                        │
│           Print record updated with job options                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Dialog Options (typical):                                                    │
│   - Number of copies                                                         │
│   - Page range (All, From/To)                                               │
│   - Quality/Draft mode                                                       │
│   - Paper source                                                             │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - Usually accessed via File > Print menu                          │
│           - Only call PrOpenDoc if this returns TRUE                        │
└─────────────────────────────────────────────────────────────────────────────┘
```

### Driver Management

#### PMLoadDriver ($3513) / PMUnloadDriver ($3413)

**Explicitly load or unload drivers.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Functions: PMLoadDriver / PMUnloadDriver                                     │
│ Numbers:   $3513 / $3413                                                     │
│ Purpose:   Manual driver loading/unloading                                   │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    PUSH:WORD - Which driver (0=printer, 1=port)                      │
│ Output:   C = Clear on success                                               │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - Normally drivers are loaded automatically                        │
│           - Use for forced reload after configuration change                 │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:   BadParam ($1309) - Invalid which parameter                        │
│           MissingDriver ($1301) - Driver file not found                     │
└─────────────────────────────────────────────────────────────────────────────┘
```

### Name Management

#### PMGetPrinterName ($2813) / PMSetPrinterName ($2C13)

**Get or set current printer name.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Functions: PMGetPrinterName / PMSetPrinterName                               │
│ Numbers:   $2813 / $2C13                                                     │
│ Purpose:   Access current printer selection                                  │
├─────────────────────────────────────────────────────────────────────────────┤
│ PMGetPrinterName:                                                            │
│   Output: LONG - Pointer to Pascal string (printer driver name)             │
│                                                                              │
│ PMSetPrinterName:                                                            │
│   Input:  PUSH:LONG - Pointer to Pascal string                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - Name is driver filename (e.g., "ImageWriter")                   │
│           - Changes take effect on next print job                            │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### PMGetZoneName ($2513) / PMSetZoneName ($2613)

**Get or set AppleTalk zone.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Functions: PMGetZoneName / PMSetZoneName                                     │
│ Numbers:   $2513 / $2613                                                     │
│ Purpose:   Access AppleTalk zone selection                                   │
├─────────────────────────────────────────────────────────────────────────────┤
│ PMGetZoneName:                                                               │
│   Output: LONG - Pointer to zone name string (NIL if direct connect)        │
│                                                                              │
│ PMSetZoneName:                                                               │
│   Input:  PUSH:LONG - Pointer to Pascal string                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Notes:    - Returns NIL if AppleTalk not selected                           │
│           - Zone is AppleTalk network zone containing printer               │
└─────────────────────────────────────────────────────────────────────────────┘
```

## Error Codes

```
Print Manager Error Codes
════════════════════════════════════════════════════════════════
Code    Hex     Name              Description
─────   ──────  ────────────────  ────────────────────────────────
$1301   $1301   MissingDriver     Printer or port driver not found
$1302   $1302   PortNotOn         Port not available (e.g., AppleTalk off)
$1309   $1309   BadParam          Invalid parameter to PMLoad/UnloadDriver
$130A   $130A   CallNotSupported  Driver doesn't support this call
─────   ──────  ────────────────  ────────────────────────────────
```

## Implementation Notes

### Driver Version Detection

System 6.0+ drivers have a header to indicate supported calls:

```asm
; New driver header format (System 6.0+)
DriverHeader:
    dc.w    0           ; Signature (0 = new format)
    dc.w    CallCount   ; Number of supported calls
    ; Jump table follows...

; Dispatch checks call number against CallCount before dispatching
```

### Cursor Management

Print Manager saves/restores cursor during driver loading:

```asm
; Only save cursor when actually loading driver
jsr WaitCursor          ; Show watch
jsr LoadSomething       ; Load driver
jsr InitCursor          ; Restore cursor
```

### AppleShare Support (System 6.0+)

User-specific Printer.Setup location:

```
Network Path: "/:xxx:Users:username:Setup:Printer.Setup"
Fallback:     "*/System/Drivers/Printer.Setup"

BuildSetupPath checks GetFileInfo on user folder first;
if error, falls back to system Drivers folder.
```

## Version History

```
Print Manager Version History
════════════════════════════════════════════════════════════════
Version  Date        Changes
───────  ──────────  ────────────────────────────────────────────
$0201    Jun 1988    Version 2.1 - AppleTalk chooser fixes
$0300    Nov 1988    Version 3.0 - PrGetPrinterSpecs, PrGetPgOrientation
                     Choose Printer moved to Control Panel
$8301    Mar 1991    System 6.0 - AppleShare Printer.Setup support
$0301    Feb 1992    System 6.0 final
$8302    Nov 1992    System 6.0.1 - Fixed BadParam error code
$0302    Apr 1993    System 6.0.1 final
───────  ──────────  ────────────────────────────────────────────
```

## Known Issues

### Empty Driver List

If no drivers are in */System/Drivers/, the Print Manager could trash memory by attempting to copy a default driver name from an empty list. Fixed in v2.1d3 to check for empty lists.

### Locked Disk Configuration

If Printer.Setup cannot be written (locked disk), changes are lost. The alert message was improved in v2.2d1 to be more generic.

### Direct Connect Zone Names

PMGetZoneName, PMGetUserName, and PMGetNetWorkName return NIL when AppleTalk is not selected. Applications must check for NIL before using these values.

---

## See Also

- [Dialog Manager](DIALOG_MANAGER.md) - Print dialogs
- [QuickDraw](QUICKDRAW.md) - Drawing to print port
- [QDAux](QDAUX.md) - Picture printing support
- Apple IIGS Toolbox Reference, Volume 3, Chapter 44

---

*Documentation generated from System 6.0.1 source code analysis. Source: GSToolbox/PrintMgr/*
