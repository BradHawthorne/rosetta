# Window Manager Function Map (Tool #0E)

| Property | Value |
|----------|-------|
| Component | Window Manager Function Map (Tool #0E) |
| Tool Number | $0E (14) |
| Address Range | $FD0000 - $FD3FFF |
| Size | 16,384 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/WindMgr/windmgr.asm` |


Source: `GSToolbox/WindMgr/windmgr.asm`
Tool Number: $0E (14)
Version: 3.0

## Window Manager Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $010E | WindBootInit | Boot-time initialization |
| 2 | $020E | WindStartUp | Application startup |
| 3 | $030E | WindShutDown | Application shutdown |
| 4 | $040E | WindVersion | Get version number |
| 5 | $050E | WindReset | Reset |
| 6 | $060E | WindStatus | Check if active |
| 7 | $070E | (spare) | Not implemented |
| 8 | $080E | (spare) | Not implemented |

### Window Creation/Management ($09-$14)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $090E | NewWindow | Create window from params |
| 10 | $0A0E | OpenWindow | Create and show window |
| 11 | $0B0E | CloseWindow | Close and dispose |
| 12 | $0C0E | DisposeWindow | Dispose without close |
| 13 | $0D0E | GetWKind | Get window kind |
| 14 | $0E0E | SetWKind | Set window kind |
| 15 | $0F0E | SetWTitle | Set window title |
| 16 | $100E | GetWTitle | Get window title |
| 17 | $110E | SelectWindow | Bring to front |
| 18 | $120E | ShowWindow | Make visible |
| 19 | $130E | HideWindow | Make invisible |
| 20 | $140E | HiliteWindow | Set highlight state |

### Window Navigation ($15-$18)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 21 | $150E | FrontWindow | Get front window |
| 22 | $160E | GetNextWindow | Get next in Z-order |
| 23 | $170E | FindWindow | Find window at point |
| 24 | $180E | TrackGoAway | Track close box |

### Window Movement/Sizing ($19-$1D)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 25 | $190E | MoveWindow | Move to position |
| 26 | $1A0E | DragWindow | Interactive drag |
| 27 | $1B0E | GrowWindow | Interactive resize |
| 28 | $1C0E | SizeWindow | Change size directly |
| 29 | $1D0E | ZoomWindow | Toggle zoom state |

### Update Management ($1E-$21)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 30 | $1E0E | BeginUpdate | Begin update drawing |
| 31 | $1F0E | EndUpdate | End update drawing |
| 32 | $200E | GetWMgrPort | Get WM port |
| 33 | $210E | InvalRect | Invalidate rectangle |

### Window Ordering ($22-$25)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 34 | $220E | SendBehind | Move behind another |
| 35 | $230E | ShowHide | Toggle visibility |
| 36 | $240E | BringToFront | Move to front |
| 37 | $250E | SetWFrame | Set frame flags |

### RefCon and Properties ($26-$2A)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 38 | $260E | SetWRefCon | Set refcon |
| 39 | $270E | GetWRefCon | Get refcon |
| 40 | $280E | SetContentDraw | Set content draw proc |
| 41 | $290E | GetContentDraw | Get content draw proc |
| 42 | $2A0E | SetDefProc | Set definition proc |

### Region Access ($2B-$32)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 43 | $2B0E | GetContentRgn | Get content region |
| 44 | $2C0E | GetStructRgn | Get structure region |
| 45 | $2D0E | GetUpdateRgn | Get update region |
| 46 | $2E0E | GetVisHandle | Get visible region handle |
| 47 | $2F0E | SetContentRgn | Set content region |
| 48 | $300E | SetStructRgn | Set structure region |
| 49 | $310E | InvalRgn | Invalidate region |
| 50 | $320E | ValidRgn | Validate region |

### Miscellaneous ($33-$3A)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 51 | $330E | ValidRect | Validate rectangle |
| 52 | $340E | SetOriginMask | Set origin behavior |
| 53 | $350E | DrawControls | Draw all controls |
| 54 | $360E | TaskMaster | High-level event loop |
| 55 | $370E | CheckUpdate | Check for update |
| 56 | $380E | CompileText | Compile text template |
| 57 | $390E | RefreshDesktop | Redraw desktop |
| 58 | $3A0E | InvalPath | Invalidate path |

### Desktop and System ($3B-$43)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 59 | $3B0E | GetSysWindow | Get system window |
| 60 | $3C0E | GetFirstWindow | Get first window |
| 61 | $3D0E | WindNewRes | Window new resolution |
| 62 | $3E0E | AlertSound | Play alert sound |
| 63 | $3F0E | SetWFrame2 | Set frame flags (extended) |
| 64 | $400E | DoModalWindow | Run modal window |
| 65 | $410E | EndModalWindow | End modal window |
| 66 | $420E | GetWFrame | Get frame flags |
| 67 | $430E | SetDeskPat | Set desktop pattern |

### Extended Calls ($44-$62)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 68 | $440E | GetDeskPat | Get desktop pattern |
| 69 | $450E | DrawInfoBar | Draw info bar |
| 70 | $460E | SetInfoDraw | Set info draw proc |
| 71 | $470E | GetContentOrigin | Get content origin |
| 72 | $480E | SetContentOrigin | Set content origin |
| 73 | $490E | GetDataSize | Get data size |
| 74 | $4A0E | SetDataSize | Set data size |
| 75 | $4B0E | GetMaxGrow | Get max grow size |
| 76 | $4C0E | SetMaxGrow | Set max grow size |
| 77 | $4D0E | GetScroll | Get scroll values |
| 78 | $4E0E | SetScroll | Set scroll values |
| 79 | $4F0E | GetPage | Get page size |
| 80 | $500E | SetPage | Set page size |
| 81 | $510E | GetContentDraw2 | Get content draw (extended) |
| 82 | $520E | SetContentDraw2 | Set content draw (extended) |
| 83 | $530E | GetInfoRefCon | Get info bar refcon |
| 84 | $540E | SetInfoRefCon | Set info bar refcon |
| 85 | $550E | GetZoomRect | Get zoom rectangle |
| 86 | $560E | SetZoomRect | Set zoom rectangle |
| 87 | $570E | StartInfoDraw | Begin info drawing |
| 88 | $580E | EndInfoDraw | End info drawing |
| 89 | $590E | GetWindowMgrGlobals | Get WM globals |
| 90 | $5A0E | TrackZoom | Track zoom box |
| 91 | $5B0E | ResizeWindow | Resize window (new) |
| 92 | $5C0E | HandleCheck | Handle checkbox |
| 93 | $5D0E | AlertWindow | Create alert window |
| 94 | $5E0E | StartFrameDrawing | Begin frame drawing |
| 95 | $5F0E | TaskMasterDA | DA-aware TaskMaster |
| 96 | $600E | EndFrameDrawing | End frame drawing |
| 97 | $610E | NewWindow2 | Extended window creation |
| 98 | $620E | UpdateWindow | Force window update |

## Internal Functions

### Window Management

| Label | Description |
|-------|-------------|
| find_top | Find topmost visible window |
| make_front | Move window to front |
| calc_regions | Calculate structure/content regions |
| update_windows | Process update events |

### Drawing

| Label | Description |
|-------|-------------|
| draw_frame | Draw window frame |
| draw_grow | Draw grow box |
| draw_close | Draw close box |
| draw_zoom | Draw zoom box |
| draw_title | Draw title bar |

### Hit Testing

| Label | Description |
|-------|-------------|
| hit_test | Test point against window |
| in_content | Check if in content region |
| in_drag | Check if in drag region |
| in_grow | Check if in grow region |

### TaskMaster Support

| Label | Description |
|-------|-------------|
| do_menu_key | Handle menu key equivalent |
| do_update | Handle update event |
| do_content | Handle content click |
| do_drag | Handle window drag |
| do_grow | Handle window grow |
| do_close | Handle close box |
| do_zoom | Handle zoom box |

## Call Conventions

### NewWindow

```
Input:
  Push result space (4 bytes)
  Push ParamPtr (long) - Pointer to parameter block

Output:
  Pop WindowPtr (long)
```

### TaskMaster

```
Input:
  Push result space (2 bytes)
  Push TaskMask (long) - Feature mask
  Push TaskRecPtr (long) - Extended task record

Output:
  Pop Action (word) - Return code
  Task record filled with event/return data
```

### FindWindow

```
Input:
  Push result space (2 bytes)
  Push Y (word) - Y position
  Push X (word) - X position
  Push WindowPtrPtr (long) - Pointer to receive window

Output:
  Pop PartCode (word)
  Window pointer stored at WindowPtrPtr
```

### DragWindow

```
Input:
  Push StartY (word) - Initial Y
  Push StartX (word) - Initial X
  Push BoundsRect (long) - Drag bounds
  Push WindowPtr (long)
```

### GrowWindow

```
Input:
  Push result space (4 bytes)
  Push StartY (word)
  Push StartX (word)
  Push MinSize (long) - Minimum size rect
  Push MaxSize (long) - Maximum size rect
  Push WindowPtr (long)

Output:
  Pop NewSize (long) - New height, width
```

### BeginUpdate / EndUpdate

```
Input:
  Push WindowPtr (long)
```

## DefProc Interface

### wDraw (draw frame)

```
Input:
  param = draw mode (0=unhilite, 1=hilite)
```

### wHit (hit test)

```
Input:
  param = point (Y, X)

Output:
  A = part code
```

### wCalcRgns (calculate regions)

```
Input:
  Window record has bounds set

Output:
  wStrucRgn and wContRgn updated
```

## Notes

1. **Window record** contains embedded GrafPort at offset $04.

2. **wFrame flags** control appearance (title, close, zoom, grow, scrollbars).

3. **TaskMaster** provides automatic handling of common operations.

4. **DefProc** allows custom window types (document, dialog, alert).

5. **Zero page** is shared with Event Manager starting at offset $80.

6. **GrayRgn** represents available desktop area.

## References

- GSToolbox/WindMgr/windmgr.asm
- GSToolbox/WindMgr/task.asm
- Apple IIGS Toolbox Reference Volume 1