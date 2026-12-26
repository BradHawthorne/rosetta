# Control Manager Function Map (Tool #10)

| Property | Value |
|----------|-------|
| Component | Control Manager Function Map (Tool #10) |
| Tool Number | $10 (16) |
| Address Range | $FD7000 - $FDAFFF |
| Size | 16,384 bytes |
| ROM Versions | 3.2 |
| Source Files | `GSToolbox/ControlMgr/ControlMgr.asm` |


Source: `GSToolbox/ControlMgr/ControlMgr.asm`
Tool Number: $10 (16)
Version: 3.2

## Control Manager Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $0110 | CtlBootInit | Boot-time initialization |
| 2 | $0210 | CtlStartUp | Application startup |
| 3 | $0310 | CtlShutDown | Application shutdown |
| 4 | $0410 | CtlVersion | Get version number |
| 5 | $0510 | CtlReset | Reset |
| 6 | $0610 | CtlStatus | Check if active |
| 7 | $0710 | (spare) | Not implemented |
| 8 | $0810 | (spare) | Not implemented |

### Control Creation ($09-$0B)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $0910 | NewControl | Create new control |
| 10 | $0A10 | DisposeControl | Dispose control |
| 11 | $0B10 | KillControls | Dispose all in window |

### Reserved ($0C-$0F)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 12 | $0C10 | (reserved) | Reserved |
| 13 | $0D10 | (reserved) | Reserved |
| 14 | $0E10 | (reserved) | Reserved |
| 15 | $0F10 | (reserved) | Reserved |

### Drawing ($10-$13)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 16 | $1010 | DrawControls | Draw all controls in window |
| 17 | $1110 | HiliteControl | Set highlight state |
| 18 | $1210 | ShowControl | Make control visible |
| 19 | $1310 | HideControl | Make control invisible |

### Interaction ($14-$18)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 20 | $1410 | TrackControl | Track mouse in control |
| 21 | $1510 | TestControl | Hit test point |
| 22 | $1610 | FindControl | Find control at point |
| 23 | $1710 | SetCtlAction | Set action procedure |
| 24 | $1810 | GetCtlAction | Get action procedure |

### Values ($19-$1D)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 25 | $1910 | GetCtlValue | Get current value |
| 26 | $1A10 | SetCtlValue | Set current value |
| 27 | $1B10 | SetCtlRefCon | Set reference constant |
| 28 | $1C10 | SetCtlParams | Set min/max values |
| 29 | $1D10 | GetCtlParams | Get min/max values |

### Movement ($1E-$1F)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 30 | $1E10 | MoveControl | Move control to position |
| 31 | $1F10 | DragControl | Drag with constraints |

### Title ($20-$21)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 32 | $2010 | SetCtlTitle | Set control title |
| 33 | $2110 | GetCtlTitle | Get control title |

### Miscellaneous ($22-$27)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 34 | $2210 | DragRect | Drag rectangle (links to WM) |
| 35 | $2310 | SetCtlColor | Set color table |
| 36 | $2410 | EraseControl | Erase control |
| 37 | $2510 | DrawOneCtl | Draw single control |
| 38 | $2610 | GetCtlRefCon | Get reference constant |
| 39 | $2710 | GetCtlColor | Get color table |

### Target ($28)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 40 | $2810 | MakeThisCtlTarget | Make control target |

### Rectangle ($29-$2A)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 41 | $2910 | SetCtlRect | Set bounding rectangle |
| 42 | $2A10 | GetCtlRect | Get bounding rectangle |

### Control ID ($2B-$2C)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 43 | $2B10 | GetCtlID | Get control ID |
| 44 | $2C10 | SetCtlID | Set control ID |

### Data ($2D-$2E)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 45 | $2D10 | GetCtlData | Get control data |
| 46 | $2E10 | SetCtlData | Set control data |

### Extended Flags ($2F-$30)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 47 | $2F10 | GetCtlMoreFlags | Get extended flags |
| 48 | $3010 | SetCtlMoreFlags | Set extended flags |

### Extended Creation ($31-$33)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 49 | $3110 | NewControl2 | Extended control creation |
| 50 | $3210 | FindTargetControl | Find target control |
| 51 | $3310 | HandleControl | Handle control event |

### Handle/Owner ($34-$35)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 52 | $3410 | GetCtlHandleFromID | Get handle from ID |
| 53 | $3510 | NotifyControls | Notify all controls |

### Extended ($36-$39)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 54 | $3610 | SendEventToCtl | Send event to control |
| 55 | $3710 | CMGetCtlPart | Get control part |
| 56 | $3810 | CMNextCtl | Get next control |
| 57 | $3910 | CMPreviousCtl | Get previous control |

### InvalCtl ($3A)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 58 | $3A10 | InvalCtl | Invalidate control area |

## Internal Functions

### Control Drawing

| Label | Description |
|-------|-------------|
| draw_button | Draw simple button |
| draw_check | Draw checkbox |
| draw_radio | Draw radio button |
| draw_scroll | Draw scroll bar |
| draw_thumb | Draw thumb only |
| draw_arrows | Draw arrow icons |

### Control Tracking

| Label | Description |
|-------|-------------|
| track_button | Track button click |
| track_check | Track checkbox click |
| track_radio | Track radio button click |
| track_scroll | Track scroll bar |
| track_thumb | Track thumb dragging |
| track_arrow | Track arrow click |
| track_page | Track page region click |

### Hit Testing

| Label | Description |
|-------|-------------|
| test_button | Test button bounds |
| test_check | Test checkbox bounds |
| test_radio | Test radio button bounds |
| test_scroll | Test scroll bar parts |
| in_thumb | Test if in thumb |
| in_arrow | Test if in arrow |
| in_page | Test if in page region |

### Scroll Bar Calculations

| Label | Description |
|-------|-------------|
| calc_thumb | Calculate thumb position |
| scroll_init | Initialize scroll bar |
| newview | Calculate new view size |
| move_thumb | Move thumb to position |
| validate_value | Validate scroll value |

### DefProc Support

| Label | Description |
|-------|-------------|
| call_defproc | Call control defProc |
| get_recsize | Get record size from defProc |
| init_control | Initialize control via defProc |
| dispose_control | Dispose via defProc |

## Call Conventions

### CtlStartUp

```
Input:
  Push ZPToUse (word) - Direct page address
  Push UserID (word) - Memory manager ID
```

### NewControl

```
Input:
  Push result space (4 bytes)
  Push WindowPtr (long) - Owning window
  Push BoundsRect (long) - Pointer to rectangle
  Push Title (long) - Pointer to title string
  Push Flags (word) - Control flags
  Push Value (word) - Initial value
  Push Param1 (long) - Control-specific
  Push Param2 (long) - Control-specific
  Push DefProc (long) - Definition procedure
  Push RefCon (long) - Reference constant
  Push ColorTable (long) - Color table pointer

Output:
  Pop CtlHandle (long)
```

### DisposeControl

```
Input:
  Push CtlHandle (long)
```

### TrackControl

```
Input:
  Push result space (2 bytes)
  Push StartPoint (long) - Initial point
  Push ActionProc (long) - Action procedure (or 0)
  Push CtlHandle (long)

Output:
  Pop PartCode (word) - Part clicked (0 if outside)
```

### TestControl

```
Input:
  Push result space (2 bytes)
  Push Point (long) - Test point
  Push CtlHandle (long)

Output:
  Pop PartCode (word) - Part at point (0 if none)
```

### FindControl

```
Input:
  Push result space (2 bytes)
  Push CtlHandlePtr (long) - Pointer to receive handle
  Push Point (long) - Test point
  Push WindowPtr (long)

Output:
  Pop PartCode (word)
  Control handle stored at CtlHandlePtr
```

### GetCtlValue / SetCtlValue

```
GetCtlValue:
  Push result space (2 bytes)
  Push CtlHandle (long)
  Pop Value (word)

SetCtlValue:
  Push Value (word)
  Push CtlHandle (long)
```

### GetCtlParams / SetCtlParams

```
GetCtlParams:
  Push result space (4 bytes)
  Push CtlHandle (long)
  Pop Max (word)
  Pop Min (word)

SetCtlParams:
  Push Max (word)
  Push Min (word)
  Push CtlHandle (long)
```

### MoveControl

```
Input:
  Push H (word) - New X position
  Push V (word) - New Y position
  Push CtlHandle (long)
```

### DragControl

```
Input:
  Push StartPoint (long) - Initial point
  Push LimitRect (long) - Drag limit rectangle
  Push SlopRect (long) - Slop rectangle
  Push Axis (word) - Axis constraint
  Push ActionProc (long) - Action procedure
  Push CtlHandle (long)
```

### HiliteControl

```
Input:
  Push HiliteState (word) - 0=normal, 255=inactive
  Push CtlHandle (long)
```

## DefProc Interface

### drawCntl (0)

```
Input:
  param = hilite state
  CtlRect valid

Output:
  Control drawn
```

### calcCRect (1)

```
Input:
  Control rect set

Output:
  X = drag rect pointer
```

### testCntl (2)

```
Input:
  param = point (Y, X)

Output:
  A = part code (0 if not in control)
```

### initCntl (3)

```
Input:
  Control record allocated

Output:
  Additional init done
```

### dispCntl (4)

```
Input:
  Control being disposed

Output:
  Resources freed
```

### posCntl (5)

```
Input:
  param = delta (dY, dX)

Output:
  Control repositioned
```

### thumbCntl (6)

```
Output:
  X = pointer to drag info block
```

### dragCntl (7)

```
Input:
  Dragging in progress

Output:
  Visual feedback provided
```

### autoTrack (8)

```
Input:
  Called during tracking

Output:
  Continuous updates done
```

### newValue (9)

```
Input:
  param = new value

Output:
  Value applied
```

### setParams (10)

```
Input:
  param = min, max

Output:
  Range applied
```

### moveCntl (11)

```
Input:
  param = delta (dY, dX)

Output:
  Control moved
```

### recSize (12)

```
Output:
  A = additional record size
```

## Notes

1. **Control list** is walked front to back for drawing, back to front for hit testing.

2. **CtlHilite = 255** means inactive (dimmed).

3. **Scroll bar value** is validated against max-view size.

4. **Action procedures** enable continuous tracking feedback.

5. **DragControl** shares limit/slop rect behavior with Window Manager.

6. **Graphics mode** (320/640) affects arrow icon sizing.

## References

- GSToolbox/ControlMgr/ControlMgr.asm
- GSToolbox/ControlMgr/defprocs.asm
- Apple IIGS Toolbox Reference Volume 2