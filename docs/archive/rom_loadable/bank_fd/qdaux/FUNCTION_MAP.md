# QuickDraw Auxiliary Function Map (Tool #18/$12)

| Property | Value |
|----------|-------|
| Component | QuickDraw Auxiliary Function Map (Tool #18/$12) |
| Tool Number | $12 (18) |
| ROM Versions | 3.2 |
| Source Files | `GSToolbox/QDAux/` |


Source: `GSToolbox/QDAux/`
Tool Number: $12 (18)
Version: 3.2

## QDAux Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $0112 | QDAuxBootInit | Boot-time initialization |
| 2 | $0212 | QDAuxStartUp | Initialize QDAux |
| 3 | $0312 | QDAuxShutDown | Release QDAux |
| 4 | $0412 | QDAuxVersion | Get version |
| 5 | $0512 | QDAuxStatus | Check if active |
| 6 | $0612 | QDAuxReset | Reset |
| 7 | $0712 | (spare) | Not implemented |
| 8 | $0812 | (spare) | Not implemented |

### Picture Operations ($09-$0D)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $0912 | OpenPicture | Begin recording picture |
| 10 | $0A12 | ClosePicture | Stop recording picture |
| 11 | $0B12 | DrawPicture | Playback picture |
| 12 | $0C12 | KillPicture | Dispose picture |
| 13 | $0D12 | PicComment | Insert picture comment |

### Pixel Operations ($0E-$12)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 14 | $0E12 | CopyPixels | Copy pixel block |
| 15 | $0F12 | ScalePt | Scale point by factor |
| 16 | $1012 | MapPt | Map point between rects |
| 17 | $1112 | MapRect | Map rectangle |
| 18 | $1212 | MapRgn | Map region |

### Icon Operations ($13-$15)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 19 | $1312 | DrawIcon | Draw icon at position |
| 20 | $1412 | GetSysIcon | Get system icon |
| 21 | $1512 | PlotIcon | Plot icon in rectangle |

### Text Operations ($16-$19)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 22 | $1612 | StringWidth | Calculate string width |
| 23 | $1712 | DrawStringWidth | Draw string to fit width |
| 24 | $1812 | TextWidth | Calculate text range width |
| 25 | $1912 | CharWidth | Get character width |

### Fill Operations ($1A)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 26 | $1A12 | SeedFill | Flood fill from point |

### Utility Operations ($1B-$1C)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 27 | $1B12 | SpecialRect | Frame and fill rectangle |
| 28 | $1C12 | PixelMap2Rgn | Convert pixmap to region |

## Call Conventions

### OpenPicture

```
Input:
  Push result space (4 bytes)
  Push framePtr (long) - Bounding rectangle

Output:
  Pop picHandle (long) - New picture handle
```

### ClosePicture

```
Input:
  (none)

Output:
  Picture recording stopped
  Picture data finalized
```

### DrawPicture

```
Input:
  Push picHandle (long) - Picture handle
  Push destRectPtr (long) - Destination rectangle

Output:
  Picture drawn, scaled to destRect
```

### KillPicture

```
Input:
  Push picHandle (long) - Picture to dispose

Output:
  Picture memory freed
```

### PicComment

```
Input:
  Push kind (word) - Comment type
  Push dataSize (word) - Data size
  Push dataHandle (long) - Comment data

Output:
  Comment inserted in current picture
```

### CopyPixels

```
Input:
  Push srcLocPtr (long) - Source LocInfo
  Push destLocPtr (long) - Destination LocInfo
  Push srcRectPtr (long) - Source rectangle
  Push destRectPtr (long) - Destination rectangle
  Push xferMode (word) - Transfer mode
  Push maskRgn (long) - Clipping region (or 0)

Output:
  Pixels copied/scaled
```

### ScalePt

```
Input:
  Push factorPtr (long) - Scale factor
  Push pointPtr (long) - Point to scale

Output:
  Point modified in place
```

### MapPt

```
Input:
  Push pointPtr (long) - Point to map
  Push srcRectPtr (long) - Source rectangle
  Push destRectPtr (long) - Destination rectangle

Output:
  Point mapped from src to dest coords
```

### MapRect

```
Input:
  Push rectPtr (long) - Rectangle to map
  Push srcRectPtr (long) - Source rectangle
  Push destRectPtr (long) - Destination rectangle

Output:
  Rectangle mapped
```

### MapRgn

```
Input:
  Push rgnHandle (long) - Region to map
  Push srcRectPtr (long) - Source rectangle
  Push destRectPtr (long) - Destination rectangle

Output:
  Region mapped
```

### DrawIcon

```
Input:
  Push iconPtr (long) - Icon data pointer
  Push displayMode (word) - Drawing mode
  Push xPos (word) - X position
  Push yPos (word) - Y position

Output:
  Icon drawn at position
```

### GetSysIcon

```
Input:
  Push result space (4 bytes)
  Push iconID (word) - System icon ID
  Push flagsPtr (long) - Flags buffer (or 0)
  Push iconPtr (long) - Icon buffer

Output:
  Pop result (long) - Icon data
  Icon copied to buffer
```

### PlotIcon

```
Input:
  Push iconPtr (long) - Icon data
  Push rectPtr (long) - Destination rectangle
  Push xferMode (word) - Transfer mode

Output:
  Icon drawn in rectangle
```

### StringWidth

```
Input:
  Push result space (2 bytes)
  Push strPtr (long) - Pascal string

Output:
  Pop width (word) - String width in pixels
```

### DrawStringWidth

```
Input:
  Push strPtr (long) - Pascal string
  Push width (word) - Target width

Output:
  String drawn to fit width
```

### TextWidth

```
Input:
  Push result space (2 bytes)
  Push textPtr (long) - Text buffer
  Push offset (word) - Starting offset
  Push count (word) - Character count

Output:
  Pop width (word) - Text width in pixels
```

### CharWidth

```
Input:
  Push result space (2 bytes)
  Push char (word) - Character

Output:
  Pop width (word) - Character width
```

### SeedFill

```
Input:
  Push srcLocPtr (long) - LocInfo
  Push seedPt (long) - Seed point (packed)
  Push rectPtr (long) - Bounding rectangle
  Push patPtr (long) - Fill pattern

Output:
  Area filled from seed point
```

### SpecialRect

```
Input:
  Push rectPtr (long) - Rectangle
  Push frameColor (word) - Frame color
  Push fillColor (word) - Fill color

Output:
  Rectangle framed and filled
```

### PixelMap2Rgn

```
Input:
  Push result space (4 bytes)
  Push pixMapPtr (long) - Pixel map
  Push colorMatch (word) - Color to match

Output:
  Pop rgnHandle (long) - Region matching color
```

## Notes

1. **OpenPicture/ClosePicture** must be paired.

2. **DrawPicture** scales automatically to destRect.

3. **CopyPixels** handles 320/640 mode conversion.

4. **SeedFill** respects current clip region.

5. **StringWidth** uses current port's font.

6. **Picture recording** captures all QD calls.

7. **PicComment** for app-specific extensions.

8. **PixelMap2Rgn** for hit testing.

## References

- GSToolbox/QDAux/
- Apple IIGS Toolbox Reference Volume 2