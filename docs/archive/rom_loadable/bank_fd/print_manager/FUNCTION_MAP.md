# Print Manager Function Map (Tool #13)

| Property | Value |
|----------|-------|
| Component | Print Manager Function Map (Tool #13) |
| Tool Number | $13 (19) |
| ROM Versions | 3.2 |
| Source Files | `GSToolbox/PrintMgr/` |


Source: `GSToolbox/PrintMgr/`
Tool Number: $13 (19)
Version: 3.2

## Print Manager Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $0113 | PMBootInit | Boot-time initialization |
| 2 | $0213 | PMStartUp | Application startup |
| 3 | $0313 | PMShutDown | Application shutdown |
| 4 | $0413 | PMVersion | Get version ($0302) |
| 5 | $0513 | PMReset | Reset |
| 6 | $0613 | PMStatus | Check if active |
| 7 | $0713 | (spare) | Not implemented |
| 8 | $0813 | (spare) | Not implemented |

### Driver Management ($09-$0C)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $0913 | PMLoadDriver | Load printer driver |
| 10 | $0A13 | PMUnloadDriver | Unload current driver |
| 11 | $0B13 | PMGetPrinterSpecs | Get printer capabilities |
| 12 | $0C13 | PMSetPrinterSpecs | Set printer parameters |

### Print Record ($0D-$0E)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 13 | $0D13 | PrDefault | Initialize with defaults |
| 14 | $0E13 | PrValidate | Validate print record |

### Dialogs ($0F-$11)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 15 | $0F13 | PrStlDialog | Page Setup dialog |
| 16 | $1013 | PrJobDialog | Print dialog |
| 17 | $1113 | PrDlgMain | Custom dialog handler |

### Document ($12-$16)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 18 | $1213 | PrOpenDoc | Open print document |
| 19 | $1313 | PrCloseDoc | Close print document |
| 20 | $1413 | PrOpenPage | Begin page |
| 21 | $1513 | PrClosePage | End page |
| 22 | $1613 | PrPicFile | Process spool file |

### Utilities ($17-$1B)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 23 | $1713 | PrError | Get/set error |
| 24 | $1813 | PrGetPrinterList | Get available printers |
| 25 | $1913 | PrChoosePrinter | Chooser dialog |
| 26 | $1A13 | PrGetPrinterDrvr | Get driver info |
| 27 | $1B13 | PrGetPortDrvr | Get port driver info |

### Extended Calls ($1C+)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 28 | $1C13 | PrDevPrChanged | Device/printer changed |
| 29 | $1D13 | PrGetZoneName | Get AppleTalk zone |
| 30 | $1E13 | PrGetPrinterName | Get printer name |
| 31 | $1F13 | PrSetDocName | Set document name |

## Printer Driver Entry Points

| Offset | Name | Description |
|--------|------|-------------|
| $0000 | DrvDefault | Get default print record |
| $0004 | DrvValidate | Validate print record |
| $0008 | DrvStlDialog | Page setup dialog |
| $000C | DrvJobDialog | Print job dialog |
| $0010 | DrvOpenDoc | Open document |
| $0014 | DrvCloseDoc | Close document |
| $0018 | DrvOpenPage | Open page |
| $001C | DrvClosePage | Close page |
| $0020 | DrvPicFile | Process spool file |
| $0024 | DrvDlgMain | Main dialog handler |
| $0028 | DrvError | Get/set error |
| $002C | DrvGetDevInfo | Get device info |
| $0030 | DrvGetPtrName | Get printer name |
| $0034 | DrvDevPrChanged | Device/printer changed |
| $0038 | DrvChooser | Chooser support |
| $003C | DrvDevStartup | Device startup |
| $0040 | DrvDevShutDown | Device shutdown |

## Port Driver Entry Points

| Offset | Name | Description |
|--------|------|-------------|
| $0000 | PortStartup | Initialize port |
| $0004 | PortOpen | Open port |
| $0008 | PortRead | Read from port |
| $000C | PortWrite | Write to port |
| $0010 | PortClose | Close port |
| $0014 | PortShutDown | Shutdown port |
| $0018 | PortStatus | Get port status |
| $001C | PortControl | Control port |

## Call Conventions

### PMStartUp

```
Input:
  Push UserID (word) - Memory manager ID
  Push DirectPage (word) - Direct page address
```

### PMLoadDriver

```
Input:
  Push result space (4 bytes)
  Push DriverName (long) - Pointer to driver pathname

Output:
  Pop DriverHandle (long) - Handle to loaded driver
```

### PrDefault

```
Input:
  Push PrRecHandle (long) - Handle to print record

Output:
  Print record initialized with defaults
```

### PrValidate

```
Input:
  Push result space (2 bytes)
  Push PrRecHandle (long) - Handle to print record

Output:
  Pop Changed (word) - TRUE if record modified
```

### PrStlDialog

```
Input:
  Push result space (2 bytes)
  Push PrRecHandle (long) - Handle to print record

Output:
  Pop Result (word) - TRUE if OK, FALSE if cancelled
```

### PrJobDialog

```
Input:
  Push result space (2 bytes)
  Push PrRecHandle (long) - Handle to print record

Output:
  Pop Result (word) - TRUE if OK, FALSE if cancelled
```

### PrOpenDoc

```
Input:
  Push result space (4 bytes)
  Push PrRecHandle (long) - Handle to print record
  Push PrintPort (long) - Port pointer (or 0)

Output:
  Pop PrintPort (long) - Printing graphics port
```

### PrCloseDoc

```
Input:
  Push PrintPort (long) - Printing graphics port
```

### PrOpenPage

```
Input:
  Push PrintPort (long) - Printing graphics port
  Push PageRect (long) - Pointer to page rectangle (or 0)
```

### PrClosePage

```
Input:
  Push PrintPort (long) - Printing graphics port
```

### PrPicFile

```
Input:
  Push PrRecHandle (long) - Handle to print record
  Push PrintPort (long) - Printing port
  Push IdleProc (long) - Idle procedure (or 0)
  Push StatusRec (long) - Status record (or 0)
```

### PrError

```
Input/Output:
  Push result space (2 bytes)
  Push NewError (word) - New error (0 to just get)

Output:
  Pop Error (word) - Current/previous error
```

### PrDlgMain

```
Input:
  Push result space (2 bytes)
  Push PrRecHandle (long) - Handle to print record
  Push InitProc (long) - Initialization procedure

Output:
  Pop Result (word) - Dialog result
```

## Internal Functions

### Driver Management

| Label | Description |
|-------|-------------|
| LoadPrinterDriver | Load driver file |
| UnloadPrinterDriver | Release driver |
| CallDriver | Dispatch to driver |
| GetDriverInfo | Get driver information |

### Dialog Handling

| Label | Description |
|-------|-------------|
| SetupStlDialog | Setup page dialog |
| SetupJobDialog | Setup print dialog |
| HandleDialogItem | Process dialog items |
| UpdateDialogItems | Update item states |

### Spooling

| Label | Description |
|-------|-------------|
| CreateSpoolFile | Create spool file |
| WriteSpoolPage | Write page to spool |
| ProcessSpoolFile | Print spool file |
| DeleteSpoolFile | Remove spool file |

### Port I/O

| Label | Description |
|-------|-------------|
| OpenPort | Open printer port |
| WritePort | Write data to port |
| ClosePort | Close printer port |
| CheckPortStatus | Check port ready |

## Notes

1. **PMLoadDriver** must be called before printing.

2. **PrValidate** should be called after loading a saved print record.

3. **Dialogs** return FALSE if user cancels.

4. **PrOpenDoc** returns a special graphics port for printing.

5. **Spool mode** enables background printing.

6. **PrPicFile** processes spool files created during document printing.

7. **Idle procedures** allow UI updates during printing.

8. **Port drivers** abstract serial, parallel, and AppleTalk.

## References

- GSToolbox/PrintMgr/
- Apple IIGS Toolbox Reference Volume 2