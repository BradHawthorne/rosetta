# QuickDraw II Function Map (Tool #04)

| Property | Value |
|----------|-------|
| Component | QuickDraw II Function Map (Tool #04) |
| Tool Number | $04 |
| Address Range | $FE1200 - $FE91FF |
| Size | 32,768 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/QD/CallTable.asm` |


Source: `GSToolbox/QD/CallTable.asm`
Tool Number: $04
Version: 3.0

## QuickDraw Call Table

### Initialization and Status ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $0104 | CoreBootInit | System boot initialization |
| 2 | $0204 | CoreApInit | QDStartUp - application init |
| 3 | $0304 | CoreTerminate | QDShutDown |
| 4 | $0404 | CoreVersion | Get version ($0300) |
| 5 | $0504 | CoreReset | Handle Reset button |
| 6 | $0604 | QDStatus | Check if QD active |
| 7 | $0704 | (spare) | Reserved |
| 8 | $0804 | (spare) | Reserved |

### Screen and Color Management ($09-$17)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $0904 | GetAddress | Get internal table address |
| 10 | $0A04 | GrafOn | Enable Super Hi-Res |
| 11 | $0B04 | GrafOff | Disable Super Hi-Res |
| 12 | $0C04 | GetStandardSCB | Get default SCB value |
| 13 | $0D04 | InitColorTable | Set default colors |
| 14 | $0E04 | SetColorTable | Set palette for table N |
| 15 | $0F04 | GetColorTable | Get palette from table N |
| 16 | $1004 | SetColorEntry | Set single color entry |
| 17 | $1104 | GetColorEntry | Get single color entry |
| 18 | $1204 | SetSCB | Set scanline's SCB |
| 19 | $1304 | GetSCB | Get scanline's SCB |
| 20 | $1404 | SetAllSCBs | Set all 200 SCBs |
| 21 | $1504 | ClearScreen | Clear to solid color |
| 22 | $1604 | SetMasterSCB | Set master mode |
| 23 | $1704 | GetMasterSCB | Get master mode |

### GrafPort Management ($18-$24)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 24 | $1804 | OpenPort | Allocate clip/vis regions, init port |
| 25 | $1904 | InitPort | Initialize port to defaults |
| 26 | $1A04 | ClosePort | Dispose port's regions |
| 27 | $1B04 | SetPort | Make port current |
| 28 | $1C04 | GetPort | Get current port pointer |
| 29 | $1D04 | SetPortLoc | Set port location info |
| 30 | $1E04 | GetPortLoc | Get port location info |
| 31 | $1F04 | SetPortRect | Set port rectangle |
| 32 | $2004 | GetPortRect | Get port rectangle |
| 33 | $2104 | SetPortSize | Set port dimensions |
| 34 | $2204 | MovePortTo | Move port origin |
| 35 | $2304 | SetOrigin | Set coordinate origin |
| 36 | $2404 | SetClip | Set clipping region |

### Clipping ($25-$26)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 37 | $2504 | GetClip | Get clipping region |
| 38 | $2604 | ClipRect | Set clip to rectangle |

### Pen Management ($27-$36)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 39 | $2704 | HidePen | Decrement pen visibility |
| 40 | $2804 | ShowPen | Increment pen visibility |
| 41 | $2904 | GetPen | Get pen location |
| 42 | $2A04 | SetPenState | Set complete pen state |
| 43 | $2B04 | GetPenState | Get complete pen state |
| 44 | $2C04 | PenSize | Set pen width/height |
| 45 | $2D04 | GetPenSize | Get pen dimensions |
| 46 | $2E04 | PenMode | Set pen transfer mode |
| 47 | $2F04 | GetPenMode | Get pen mode |
| 48 | $3004 | PenPat | Set pen pattern |
| 49 | $3104 | GetPenPat | Get pen pattern |
| 50 | $3204 | SetPenMask | Set pen mask |
| 51 | $3304 | GetPenMask | Get pen mask |
| 52 | $3404 | BackPat | Set background pattern |
| 53 | $3504 | GetBackPat | Get background pattern |
| 54 | $3604 | PenNormal | Reset pen to defaults |

### Patterns ($37-$39)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 55 | $3704 | SolidPenPat | Set solid color pen |
| 56 | $3804 | SolidBackPat | Set solid color background |
| 57 | $3904 | SolidPattern | Create solid pattern |

### Line Drawing ($3A-$3D)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 58 | $3A04 | MoveTo | Move pen to absolute position |
| 59 | $3B04 | Move | Move pen relative |
| 60 | $3C04 | LineTo | Draw line to absolute position |
| 61 | $3D04 | Line | Draw line relative |

### Port State Accessors ($3E-$49)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 62-63 | $3E04-$3F04 | Set/GetPicSave | Picture save state |
| 64-65 | $4004-$4104 | Set/GetRgnSave | Region save state |
| 66-67 | $4204-$4304 | Set/GetPolySave | Polygon save state |
| 68-69 | $4404-$4504 | Set/GetGrafProcs | Custom drawing procs |
| 70-71 | $4604-$4704 | Set/GetUserField | User data field |
| 72-73 | $4804-$4904 | Set/GetSysField | System data field |

### Rectangle Operations ($4A-$57)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 74 | $4A04 | SetRect | Set rectangle coordinates |
| 75 | $4B04 | OffsetRect | Move rectangle |
| 76 | $4C04 | InsetRect | Shrink/expand rectangle |
| 77 | $4D04 | SectRect | Intersection of rectangles |
| 78 | $4E04 | UnionRect | Union of rectangles |
| 79 | $4F04 | PtInRect | Test point in rectangle |
| 80 | $5004 | Pt2Rect | Create rect from 2 points |
| 81 | $5104 | EqualRect | Compare rectangles |
| 82 | $5204 | NotEmptyRect | Test if rect has area |
| 83 | $5304 | FrameRect | Draw rectangle outline |
| 84 | $5404 | PaintRect | Fill rectangle with pen |
| 85 | $5504 | EraseRect | Fill with background |
| 86 | $5604 | InvertRect | XOR rectangle |
| 87 | $5704 | FillRect | Fill with pattern |

### Oval Operations ($58-$5C)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 88 | $5804 | FrameOval | Draw oval outline |
| 89 | $5904 | PaintOval | Fill oval |
| 90 | $5A04 | EraseOval | Erase oval |
| 91 | $5B04 | InvertOval | XOR oval |
| 92 | $5C04 | FillOval | Fill oval with pattern |

### Rounded Rectangle Operations ($5D-$61)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 93 | $5D04 | FrameRRect | Draw rounded rect outline |
| 94 | $5E04 | PaintRRect | Fill rounded rect |
| 95 | $5F04 | EraseRRect | Erase rounded rect |
| 96 | $6004 | InvertRRect | XOR rounded rect |
| 97 | $6104 | FillRRect | Fill rounded rect with pattern |

### Arc Operations ($62-$66)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 98 | $6204 | FrameArc | Draw arc outline |
| 99 | $6304 | PaintArc | Fill arc |
| 100 | $6404 | EraseArc | Erase arc |
| 101 | $6504 | InvertArc | XOR arc |
| 102 | $6604 | FillArc | Fill arc with pattern |

### Region Operations ($67-$7D)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 103 | $6704 | NewRgn | Allocate new region |
| 104 | $6804 | DisposeRgn | Free region |
| 105 | $6904 | CopyRgn | Copy region |
| 106 | $6A04 | SetEmptyRgn | Make region empty |
| 107 | $6B04 | SetRectRgn | Set to rectangle |
| 108 | $6C04 | RectRgn | Convert rect to region |
| 109 | $6D04 | OpenRgn | Begin region definition |
| 110 | $6E04 | CloseRgn | End region definition |
| 111 | $6F04 | OffsetRgn | Move region |
| 112 | $7004 | InsetRgn | Shrink/expand region |
| 113 | $7104 | SectRgn | Intersection |
| 114 | $7204 | UnionRgn | Union |
| 115 | $7304 | DiffRgn | Difference |
| 116 | $7404 | XorRgn | Exclusive OR |
| 117 | $7504 | PtInRgn | Test point in region |
| 118 | $7604 | RectInRgn | Test rect in region |
| 119 | $7704 | EqualRgn | Compare regions |
| 120 | $7804 | EmptyRgn | Test if empty |
| 121 | $7904 | FrameRgn | Draw region outline |
| 122 | $7A04 | PaintRgn | Fill region |
| 123 | $7B04 | EraseRgn | Erase region |
| 124 | $7C04 | InvertRgn | XOR region |
| 125 | $7D04 | FillRgn | Fill region with pattern |

### Scrolling and Pixels ($7E-$7F)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 126 | $7E04 | ScrollRect | Scroll rectangle contents |
| 127 | $7F04 | PaintPixels | Blit pixel data |

### Point Operations ($80-$85)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 128 | $8004 | AddPt | Add two points |
| 129 | $8104 | SubPt | Subtract points |
| 130 | $8204 | SetPt | Set point coordinates |
| 131 | $8304 | EqualPt | Compare points |
| 132 | $8404 | LocalToGlobal | Convert to global coords |
| 133 | $8504 | GlobalToLocal | Convert to local coords |

### Random and Pixel Access ($86-$88)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 134 | $8604 | Random | Generate random number |
| 135 | $8704 | SetRandSeed | Set random seed |
| 136 | $8804 | GetPixel | Read pixel color |

### Mapping ($89-$8D)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 137 | $8904 | ScalePt | Scale a point |
| 138 | $8A04 | MapPt | Map point between rects |
| 139 | $8B04 | MapRect | Map rectangle |
| 140 | $8C04 | MapRgn | Map region |
| 141 | $8D04 | SetStdProcs | Fill proc table with defaults |

### Cursor Management ($8E-$93)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 142 | $8E04 | SetCursor | Set cursor image |
| 143 | $8F04 | GetCursorAdr | Get cursor data pointer |
| 144 | $9004 | HideCursor | Hide cursor |
| 145 | $9104 | ShowCursor | Show cursor |
| 146 | $9204 | ObscureCursor | Hide until mouse moves |
| 147 | $9304 | SetMouseLoc | (internal) |

### Font and Text ($94-$A7)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 148 | $9404 | SetFont | Set current font |
| 149 | $9504 | GetFont | Get current font |
| 150 | $9604 | GetFontInfo | Get font metrics |
| 151 | $9704 | GetFontGlobals | Get global font data |
| 152-153 | $9804-$9904 | Set/GetFontFlags | Font rendering flags |
| 154-155 | $9A04-$9B04 | TextFace/GetTextFace | Text style |
| 156-157 | $9C04-$9D04 | TextMode/GetTextMode | Text transfer mode |
| 158-159 | $9E04-$9F04 | SpaceExtra/GetSpaceExtra | Space width |
| 160-161 | $A004-$A104 | Set/GetForeColor | Foreground color |
| 162-163 | $A204-$A304 | Set/GetBackColor | Background color |
| 164 | $A404 | DrawChar | Draw single character |
| 165 | $A504 | DrawString | Draw Pascal string |
| 166 | $A604 | DrawCString | Draw C string |
| 167 | $A704 | DrawText | Draw text buffer |

### Text Measurement ($A8-$AF)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 168 | $A804 | CharWidth | Width of character |
| 169 | $A904 | StringWidth | Width of Pascal string |
| 170 | $AA04 | CStringWidth | Width of C string |
| 171 | $AB04 | TextWidth | Width of text buffer |
| 172-175 | $AC04-$AF04 | CharBounds/StringBounds/CStringBounds/TextBounds | Bounding rectangles |

### Arc Rotation and System Font ($B0-$B3)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 176-177 | $B004-$B104 | Set/GetArcRot | Arc rotation angle |
| 178-179 | $B204-$B304 | Set/GetSysFont | System font handle |

### Visibility Region ($B4-$B6)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 180 | $B404 | SetVisRgn | Set visibility region |
| 181 | $B504 | GetVisRgn | Get visibility region |
| 182 | $B604 | SetIntUse | Set interrupt usage flag |

### Picture Operations ($B7-$BB)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 183 | $B704 | OpenPicture | Begin picture recording |
| 184 | $B804 | PicComment | Add picture comment |
| 185 | $B904 | ClosePicture | End picture recording |
| 186 | $BA04 | DrawPicture | Render picture |
| 187 | $BB04 | KillPicture | Dispose picture |

### Polygon Operations ($BC-$C5)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 188 | $BC04 | FramePoly | Draw polygon outline |
| 189 | $BD04 | PaintPoly | Fill polygon |
| 190 | $BE04 | ErasePoly | Erase polygon |
| 191 | $BF04 | InvertPoly | XOR polygon |
| 192 | $C004 | FillPoly | Fill polygon with pattern |
| 193 | $C104 | OpenPoly | Begin polygon definition |
| 194 | $C204 | ClosePoly | End polygon definition |
| 195 | $C304 | KillPoly | Dispose polygon |
| 196 | $C404 | OffsetPoly | Move polygon |
| 197 | $C504 | MapPoly | Map polygon between rects |

### Handle Access ($C6-$C9)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 198-199 | $C604-$C704 | Set/GetClipHandle | Clip region handle |
| 200-201 | $C804-$C904 | Set/GetVisHandle | Vis region handle |

### Post-ROM Additions ($CA-$D9)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 202 | $CA04 | InitCursor | User-callable cursor init |
| 203-206 | $CB04-$CE04 | Buffer dimension calls | Added May 9, 1986 |
| 207 | $CF04 | GetFGSize | Added May 7, 1986 |
| 208-213 | $D004-$D504 | FontID and text size calls | Added May 1986 |
| 214 | $D604 | PPToPort | Added Aug 21, 1986 |
| 215 | $D704 | InflateTextBuffer | Added Dec 23, 1986 |
| 216-217 | $D804-$D904 | GetROMFont/GetFontLore | ROM font access |

## Internal Functions

### Initialization (init.asm)

| Label | Description |
|-------|-------------|
| CoreBootInit | Install cursor vector, copy E0Vectors |
| CoreApInit | Full QDStartUp sequence |
| CoreTerminate | Full QDShutDown sequence |
| CannotInitialize | Error handler for startup failures |
| QDStart | Common entry point setup |
| TestGPs | Test for custom GrafProcs |

### Drawing Setup (env.asm)

| Label | Description |
|-------|-------------|
| PortLoc2ZP | Copy port location to zero page |
| Pen2ZP | Copy pen state to zero page |
| BkPat2ZP | Copy background pattern to zero page |
| Clip2ZP | Copy clip region to zero page |
| ValidateDP | Validate dirty flags |

### Cursor (cursor.asm)

| Label | Description |
|-------|-------------|
| InitCursor | Initialize cursor system |
| iDrawCursor | Draw cursor at position |
| iUndrawCursor | Restore screen from save |
| iShieldCursor | Hide cursor for drawing |
| iUnShieldCursor | Restore cursor after drawing |
| UpdateCursor | Mouse position update handler |
| RefreshCursor | Scanline interrupt handler |
| HandleCursor | Common cursor update logic |

### Line Drawing (lines.asm)

| Label | Description |
|-------|-------------|
| iLineTo | Internal line drawing |
| ClipLine | Sutherland-Cohen line clipping |
| BresenhamLine | Line rasterization |

### Rectangle Drawing (rects.asm)

| Label | Description |
|-------|-------------|
| iFrameRect | Draw rectangle outline |
| iPaintRect | Fill rectangle |
| SetupSlab | Prepare for horizontal spans |

### Region Drawing (regions.asm)

| Label | Description |
|-------|-------------|
| iFrameRgn | Draw region outline |
| iPaintRgn | Fill region |
| ScanConvert | Convert region to spans |

### Region Boolean (rgndefs.asm)

| Label | Description |
|-------|-------------|
| iSectRgn | Region intersection |
| iUnionRgn | Region union |
| iDiffRgn | Region difference |
| iXorRgn | Region XOR |
| WalkRegion | Scan through region structure |

### Text Rendering (text.asm)

| Label | Description |
|-------|-------------|
| iDrawChar | Draw single character |
| iDrawString | Draw Pascal string |
| iMeasureText | Measure text width |
| iCharBounds | Get character bounding box |

## Call Conventions

### QDStartUp

```
Input:
  Push ZPToUse (word) - Direct page pointer
  Push MasterSCB (word) - SCB value + flags
  Push MaxWidth (word) - Maximum scan line width
  Push ApID (word) - Application user ID
```

### SetCursor

```
Input:
  Push CursorRecordPtr (long)
```

### DrawString

```
Input:
  Push StringPtr (long) - Pascal string pointer
```

### SetColorTable

```
Input:
  Push TableNum (word) - Table number (0-15)
  Push TableDataPtr (long) - Pointer to 32 bytes
```

### NewRgn

```
Input:
  Push result space (4 bytes)

Output:
  Pop RegionHandle (long)
```

### SectRgn

```
Input:
  Push DestRgnHandle (long)
  Push SrcRgnB (long)
  Push SrcRgnA (long)
```

## Vector Table ($E01E00)

| Offset | Name | Description |
|--------|------|-------------|
| $00 | ToStuff | Drawing dispatch |
| $04 | StdText | Standard text proc |
| $08 | StdLine | Standard line proc |
| $0C | StdRect | Standard rect proc |
| $10 | StdRRect | Standard round rect |
| $14 | StdOval | Standard oval |
| $18 | StdArc | Standard arc |
| $1C | StdPoly | Standard polygon |
| $20 | StdRgn | Standard region |
| $24 | StdPixels | Standard pixel transfer |
| ... | ... | ... |

## Notes

1. **Address-1 Convention**: All addresses in CallTable stored as (address-1) for RTL compatibility.

2. **Function Numbering**: Functions $01-$D9. $00 is reserved for count.

3. **Spare Entries**: Functions $07-$08 are spare slots.

4. **ROM vs RAM**: Core functions ($01-$CA) are in ROM. Later additions ($CB+) may be patches.

5. **Window Manager Integration**: SetVisHandle/GetVisHandle support Window Manager visibility clipping.

## References

- GSToolbox/QD/CallTable.asm
- GSToolbox/QD/init.asm
- Apple IIGS Toolbox Reference Volume 2