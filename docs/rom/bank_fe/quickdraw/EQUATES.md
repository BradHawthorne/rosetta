# QuickDraw II Equates (Tool #04)

| Property | Value |
|----------|-------|
| Component | QuickDraw II Equates (Tool #04) |
| ROM Versions | 3.0 ($0300) |
| Source Files | `GSToolbox/QD/QDEquates/qd.data.asm`, `GSToolbox/QD/*.asm` |
| Address Range | $FE1200 - $FE91FF |
| Size | 32,768 bytes |


Source: `GSToolbox/QD/QDEquates/qd.data.asm`, `GSToolbox/QD/*.asm`
Version: 3.0 ($0300)

## Version and Constants

| Name | Value | Description |
|------|-------|-------------|
| TheCoreVersion | $0300 | Version 3.0 |
| TSNumber | $0004 | Tool set number |
| PortSize | 170 | GrafPort structure size |
| LocSize | 12 | LocInfo structure size |
| PatSize | 32 | Pattern size (32 bytes) |
| PnStateSize | 50 | Pen state size |
| MaskSize | 8 | Pen mask size |
| QDProcSize | 56 | GrafProcs record size |

## Super Hi-Res Memory Map

### Screen Memory

| Address | Name | Description |
|---------|------|-------------|
| $E12000 | ScreenBase | Start of SHR memory (32KB) |
| $E19D00 | FirstSCB | Scanline Control Bytes (200 bytes) |
| $E19E00 | FirstTable | Color tables (512 bytes) |
| $012000 | ShadowBase | Shadow screen (bank $01) |

### Screen Parameters

| Name | Value | Description |
|------|-------|-------------|
| NumScanLines | 200 | Visible scan lines |
| ColorTableSize | 32 | Bytes per color table |
| StandardSCB | $00 | Default SCB (320 mode, no ints) |

## Scanline Control Byte (SCB)

| Bit | Value | Description |
|-----|-------|-------------|
| 7 | $80 | 640 mode (1) vs 320 mode (0) |
| 6 | $40 | Interrupt on this scanline |
| 5 | $20 | Fill mode (horizontal fill) |
| 4 | $10 | Reserved |
| 3-0 | $0F | Color palette number (0-15) |

### MasterSCB Flags (QDStartUp parameter)

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 15 | $8000 | UseShadow | Enable shadow RAM at $012000 |
| 14 | $4000 | HiddenSpeed | Speed optimization flag |
| 7-0 | $00FF | SCB | Default SCB for all scanlines |

## GrafPort Structure (170 bytes)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | PortSCB | 2 | Port's SCB value |
| $02 | ImageRef | 4 | Pointer to pixel image |
| $06 | Width | 2 | Bytes per row |
| $08 | BoundsRect | 8 | Bounds rectangle (top,left,bottom,right) |
| $10 | PortRect | 8 | Port rectangle |
| $18 | ClipRgn | 4 | Handle to clipping region |
| $1C | VisRgn | 4 | Handle to visible region |
| $20 | BkPat | 32 | Background pattern |
| $40 | PnLoc | 4 | Pen location (v, h) |
| $44 | PnSize | 4 | Pen size (v, h) |
| $48 | PnMode | 2 | Pen transfer mode |
| $4A | PnPat | 32 | Pen pattern |
| $6A | PnMask | 8 | Pen mask |
| $72 | PnVis | 2 | Pen visibility |
| $74 | FontHandle | 4 | Current font handle |
| $78 | FontID | 4 | Font ID |
| $7C | FontFlags | 2 | Font flags |
| $7E | TxSize | 2 | Text size (points) |
| $80 | TxFace | 2 | Text face (bold, italic, etc.) |
| $82 | TxMode | 2 | Text transfer mode |
| $84 | SpExtra | 4 | Extra space width (fixed point) |
| $88 | ChExtra | 4 | Extra character width (fixed point) |
| $8C | FGColor | 2 | Foreground color |
| $8E | BGColor | 2 | Background color |
| $90 | PicSave | 4 | Picture save handle |
| $94 | RgnSave | 4 | Region recording handle |
| $98 | PolySave | 4 | Polygon recording handle |
| $9C | GrafProcs | 4 | Custom drawing procedures |
| $A0 | ArcRot | 2 | Arc rotation angle |
| $A2 | UserField | 4 | Application-defined field |
| $A6 | SysField | 4 | System-defined field |

## Transfer Modes

| Name | Value | Operation |
|------|-------|-----------|
| ModeCopy | $00 | dest = src |
| ModeOR | $01 | dest = dest OR src |
| ModeXOR | $02 | dest = dest XOR src |
| ModeBIC | $03 | dest = dest AND NOT src |
| ModeNotCopy | $04 | dest = NOT src |
| ModeNotOR | $05 | dest = dest OR NOT src |
| ModeNotXOR | $06 | dest = dest XOR NOT src |
| ModeNotBIC | $07 | dest = dest AND src |

## Drawing Verbs

| Name | Value | Operation |
|------|-------|-----------|
| FrameVerb | $00 | Draw outline |
| PaintVerb | $01 | Fill with pen pattern |
| EraseVerb | $02 | Fill with background pattern |
| InvertVerb | $03 | XOR pixels |
| FillVerb | $04 | Fill with specified pattern |

## Text Face Bits

| Bit | Value | Style |
|-----|-------|-------|
| 0 | $01 | Bold |
| 1 | $02 | Italic |
| 2 | $04 | Underline |
| 3 | $08 | Outline |
| 4 | $10 | Shadow |
| 5 | $20 | Condensed |
| 6 | $40 | Extended |

## Color Entry Format

```
Color Table Entry (word):
  Bits 15-12: Reserved (0)
  Bits 11-8:  Red (0-15)
  Bits 7-4:   Green (0-15)
  Bits 3-0:   Blue (0-15)

Example Colors:
  $0000 = Black
  $0F00 = Red
  $00F0 = Green
  $000F = Blue
  $0FFF = White
  $0777 = Dark Gray
  $0CCC = Light Gray
```

## Error Codes ($04xx)

| Name | Value | Description |
|------|-------|-------------|
| AlreadyInitialized | $0401 | QuickDraw already started |
| NotInitialized | $0403 | QuickDraw not started |
| ScreenReserved | $0410 | Screen memory reserved |
| BadRect | $0411 | Invalid rectangle |
| NotEqualChunkiness | $0420 | Pixel depth mismatch |
| RgnAlreadyOpen | $0430 | Region already being recorded |
| RgnNotOpen | $0431 | No region recording active |
| RgnScanOverflow | $0432 | Scan line overflow |
| RgnFull | $0433 | Region too complex |
| PolyAlreadyOpen | $0440 | Polygon already being recorded |
| PolyNotOpen | $0441 | No polygon recording active |
| PolyTooBig | $0442 | Polygon too complex |
| BadTableNum | $0450 | Invalid color table number |
| BadColorNum | $0451 | Invalid color index |
| BadScanLine | $0452 | Invalid scan line number |
| NotImplemented | $04FF | Function not implemented |

## Region Structure

```
Region Layout:
  Word: rgnSize    - Total size in bytes
  Rect: rgnBBox    - Bounding rectangle (8 bytes)

  For complex regions:
    Array of horizontal scanline descriptors:
      Word: Y coordinate
      Array of X coordinate pairs (start, end)
      Word: $7FFF (end of line marker)
    Word: $7FFF (end of region marker)

Simple Region (rectangle):
  Size = 10 bytes (count + bbox)
  No scanline data needed
```

## Picture Opcodes

### State Changes

| Opcode | Value | Description |
|--------|-------|-------------|
| PicNop | $00 | No operation |
| PicClipRgn | $01 | Set clip region |
| PicBkPat | $02 | Set background pattern |
| PicTxFont | $03 | Set text font |
| PicTxFace | $04 | Set text face |
| PicTxMode | $05 | Set text mode |
| PicSpExtra | $06 | Set space extra |
| PicPnSize | $07 | Set pen size |
| PicPnMode | $08 | Set pen mode |
| PicPnPat | $09 | Set pen pattern |
| PicEnd | $FF | End of picture |

### Drawing Operations

| Opcode | Value | Description |
|--------|-------|-------------|
| PicLine | $20 | Draw line |
| PicLongText | $28 | Long text string |
| PicBitsRect | $90 | Bits in rectangle |
| PicBitsRgn | $91 | Bits in region |

## Picture Nouns

| Noun | Value | Shape Type |
|------|-------|------------|
| TextNoun | $00 | Text |
| LineNoun | $20 | Line |
| RectNoun | $30 | Rectangle |
| RRectNoun | $40 | Rounded rectangle |
| OvalNoun | $50 | Oval |
| ArcNoun | $60 | Arc |
| PolyNoun | $70 | Polygon |
| RgnNoun | $80 | Region |
| MapNoun | $90 | Pixel map |

## GrafProcs Offsets

Custom drawing procedures can be installed:

| Offset | Routine | Description |
|--------|---------|-------------|
| $00 | StdText | Text drawing |
| $04 | StdLine | Line drawing |
| $08 | StdRect | Rectangle drawing |
| $0C | StdRRect | Rounded rect drawing |
| $10 | StdOval | Oval drawing |
| $14 | StdArc | Arc drawing |
| $18 | StdPoly | Polygon drawing |
| $1C | StdRgn | Region drawing |
| $20 | StdPixels | Pixel transfer |
| $24 | StdComment | Picture comment |
| $28 | StdTxMeas | Text measurement |
| $2C | StdTxBnds | Text bounds |
| $30 | StdGetPic | Picture get data |
| $34 | StdPutPic | Picture put data |

## Vector Table ($E01E00)

Located at $E01E00 in bank $E0, provides patchable entry points:

| Offset | Vector | Description |
|--------|--------|-------------|
| $00 | ToStuff | Drawing dispatch |
| $04 | StdText | Standard text proc |
| $08 | StdLine | Standard line proc |
| $0C | StdRect | Standard rect proc |
| ... | ... | ... |

## Cursor Record Format

```
Cursor Record:
  Word: Height      - Scan lines
  Word: Width       - Words per line
  var:  ImageData   - height * width * 2 bytes
  var:  MaskData    - height * width * 2 bytes
  Word: HotSpotY    - Hot spot vertical
  Word: HotSpotX    - Hot spot horizontal
```

## Cursor Flags

| Name | Value | Description |
|------|-------|-------------|
| Busy_M | $8000 | Cursor busy (drawing in progress) |
| Shielded_M | $4000 | Cursor shielded for drawing |
| ForceU_M | $2000 | Force update when unshielded |
| Obscure | $8000 | Cursor obscured until mouse moves |

## Zero Page Layout (3 pages)

### Page 0 (Core graphics)

| Offset | Name | Description |
|--------|------|-------------|
| $00 | MinRect | Minimum drawing rectangle |
| $08 | MasterSCB | Master SCB value |
| $0A | UserID | User ID for memory allocation |
| $0C | PortSCB | Current port SCB |
| $0E | ImageRef | Image pointer |
| $12 | Width | Bytes per row |
| $14 | BoundsRect | Bounds rectangle |
| $1C | PortRect | Port rectangle |

### Page 1 (Patterns and data)

| Offset | Name | Description |
|--------|------|-------------|
| $00 | RandSeed | Random number seed |
| $04 | FontWidth | Current font width |
| $06 | ScreenHandle | Screen memory handle |
| $0A | FirstPortHandle | First port handle |
| $0E | TheFillPat | Current fill pattern (32 bytes) |
| $2E | TheDrawMask | Current draw mask (32 bytes) |
| $4E | SysFont | System font pointer |
| $52 | CursorStart | Cursor data |

### Page 2 (Flags and cache)

| Offset | Name | Description |
|--------|------|-------------|
| $F8 | DirtyDPFlags | Cached state validity flags |

## DirtyDPFlags

| Bit | Value | Description |
|-----|-------|-------------|
| 15 | $8000 | DirtyFlagsOK - Flags are valid |
| 14 | $4000 | BackPatternOK - Background pattern cached |
| 13 | $2000 | PenPatOK - Pen pattern cached |
| 12 | $1000 | InvPatternOK - Inverted pattern set |
| 11 | $0800 | SolidPatOK - Solid pattern set |
| 10 | $0400 | PenMaskOK - Pen mask cached |
| 5 | $0020 | PortLocOK - Port location cached |
| 4 | $0010 | NoUserGrafProcs - No custom grafprocs |
| 3 | $0008 | NoPolyRecord - Not recording polygon |
| 2 | $0004 | NoRgnRecord - Not recording region |
| 1 | $0002 | NoPictRecord - Not recording picture |
| 0 | $0001 | PenVisOK - Pen visibility checked |

## Hardware Registers

| Address | Name | Description |
|---------|------|-------------|
| $C029 | NewVideo | Super Hi-Res control (bit 7=SHR, bit 6=linear) |
| $C035 | ShadowCtrl | Shadow register (bit 3=SHR shadow disable) |
| $E0C032 | ScanInt | Scan line interrupt register |

## References

- GSToolbox/QD/QDEquates/qd.data.asm
- GSToolbox/QD/init.asm
- GSToolbox/QD/cursor.asm
- Apple IIGS Toolbox Reference Volume 2