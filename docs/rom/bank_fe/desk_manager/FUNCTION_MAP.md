# Desk Manager Function Map (Tool #05)

| Property | Value |
|----------|-------|
| Component | Desk Manager Function Map (Tool #05) |
| Tool Number | $05 |
| Address Range | $FEAA00 - $FEB9FF |
| Size | 4,096 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/Desk/` |


Source: `GSToolbox/Desk/`
Tool Number: $05
Version: 3.0

## Desk Manager Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $0105 | DeskBootInit | Boot-time initialization |
| 2 | $0205 | DeskStartUp | Application startup |
| 3 | $0305 | DeskShutDown | Application shutdown |
| 4 | $0405 | DeskVersion | Get version ($0300) |
| 5 | $0505 | DeskReset | Reset |
| 6 | $0605 | DeskStatus | Check if active |
| 7 | $0705 | (spare) | Not implemented |
| 8 | $0805 | (spare) | Not implemented |

### NDA Management ($09-$0D)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $0905 | InstallNDA | Install NDA in Apple menu |
| 10 | $0A05 | RemoveNDA | Remove NDA from menu |
| 11 | $0B05 | OpenNDA | Open NDA window |
| 12 | $0C05 | CloseNDA | Close NDA window |
| 13 | $0D05 | GetNumNDAs | Get count of installed NDAs |

### CDA Management ($0E-$10)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 14 | $0E05 | InstallCDA | Install Classic DA |
| 15 | $0F05 | RemoveCDA | Remove Classic DA |
| 16 | $1005 | ChooseCDA | Display CDA menu |

### Apple Menu ($11-$12)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 17 | $1105 | FixAppleMenu | Update Apple menu with DAs |
| 18 | $1205 | GetDeskAccInfo | Get DA information |

### Run Queue ($13-$14)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 19 | $1305 | AddToRunQ | Add item to run queue |
| 20 | $1405 | RemoveFromRunQ | Remove from run queue |

### System Window ($15-$18)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 21 | $1505 | SystemClick | Handle system window click |
| 22 | $1605 | CloseNDAbyWinPtr | Close NDA by window |
| 23 | $1705 | GetDeskGlobal | Get desk global value |
| 24 | $1805 | SetDeskGlobal | Set desk global value |

### Extended Calls ($19+)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 25 | $1905 | GetDAStrPtr | Get DA string pointer |
| 26 | $1A05 | SystemEdit | Edit menu dispatch |
| 27 | $1B05 | SystemTask | System task processing |
| 28 | $1C05 | SystemEvent | System event processing |

## NDA Entry Points

| Entry | Name | Description |
|-------|------|-------------|
| ndaOpen | Open | Create NDA window |
| ndaClose | Close | Destroy NDA window |
| ndaAction | Action | Handle events/messages |
| ndaInit | Init | Initialization |

## CDA Entry Points

| Entry | Name | Description |
|-------|------|-------------|
| cdaOpen | Open | CDA activation |
| cdaClose | Close | CDA deactivation |

## Internal Functions

### NDA Management

| Label | Description |
|-------|-------------|
| LoadNDA | Load NDA from disk |
| UnloadNDA | Unload NDA |
| InitNDA | Initialize NDA record |
| CallNDAAction | Dispatch to NDA action |

### CDA Management

| Label | Description |
|-------|-------------|
| LoadCDA | Load CDA from disk |
| UnloadCDA | Unload CDA |
| DisplayCDAMenu | Show CDA menu |
| RunCDA | Execute selected CDA |

### Menu Management

| Label | Description |
|-------|-------------|
| BuildAppleMenu | Build Apple menu |
| AddDAItem | Add DA to menu |
| RemoveDAItem | Remove DA from menu |
| SortDAMenu | Sort DA entries |

### Run Queue

| Label | Description |
|-------|-------------|
| ServiceRunQ | Service run queue |
| CheckRunTime | Check if service due |
| CallRunEntry | Call run queue entry |

## Call Conventions

### DeskStartUp

```
Input:
  (none - uses system user ID)
```

### InstallNDA

```
Input:
  Push result space (2 bytes)
  Push NDAHandle (long) - Handle to NDA

Output:
  Pop ItemID (word) - Apple menu item ID
```

### RemoveNDA

```
Input:
  Push NDAHandle (long) - Handle to NDA
```

### OpenNDA

```
Input:
  Push ItemID (word) - Apple menu item ID

Output:
  NDA window opened
```

### CloseNDA

```
Input:
  Push ItemID (word) - Apple menu item ID

Output:
  NDA window closed
```

### GetNumNDAs

```
Input:
  Push result space (2 bytes)

Output:
  Pop Count (word) - Number of installed NDAs
```

### InstallCDA

```
Input:
  Push CDAHandle (long) - Handle to CDA
```

### RemoveCDA

```
Input:
  Push CDAHandle (long) - Handle to CDA
```

### ChooseCDA

```
Input:
  (none)

Output:
  CDA menu displayed and selection handled
```

### FixAppleMenu

```
Input:
  Push MenuID (word) - Apple menu ID

Output:
  Menu updated with DA entries
```

### GetDeskAccInfo

```
Input:
  Push InfoPtr (long) - Buffer for info
  Push NDAHandle (long) - NDA to query

Output:
  Buffer filled with NDA record
```

### AddToRunQ

```
Input:
  Push ItemPtr (long) - Pointer to run queue item

Output:
  Item added to queue
```

### RemoveFromRunQ

```
Input:
  Push ItemPtr (long) - Pointer to run queue item

Output:
  Item removed from queue
```

### SystemClick

```
Input:
  Push result space (2 bytes)
  Push EventPtr (long) - Event record
  Push WindowPtr (long) - Window pointer

Output:
  Pop Handled (word) - TRUE if handled
```

### CloseNDAbyWinPtr

```
Input:
  Push WindowPtr (long) - NDA window pointer

Output:
  NDA closed
```

### GetDeskGlobal

```
Input:
  Push result space (4 bytes)
  Push Selector (word) - Global selector

Output:
  Pop Value (long) - Global value
```

### SetDeskGlobal

```
Input:
  Push Selector (word) - Global selector
  Push Value (long) - New value
```

### SystemEdit

```
Input:
  Push result space (2 bytes)
  Push EditCode (word) - Edit action code

Output:
  Pop Handled (word) - TRUE if NDA handled
```

## Notes

1. **InstallNDA** adds NDA to Apple menu.

2. **ChooseCDA** is invoked by Control-OpenApple-Escape.

3. **FixAppleMenu** should be called after InstallNDA/RemoveNDA.

4. **Run queue** items must have valid signature ($A55A).

5. **SystemClick** routes clicks to NDA windows.

6. **NDA Action** routine receives all event types in mask.

7. **CDA mode** suspends the entire desktop.

8. **SystemEdit** dispatches Edit menu to front NDA.

## References

- GSToolbox/Desk/
- Apple IIGS Toolbox Reference Volume 1