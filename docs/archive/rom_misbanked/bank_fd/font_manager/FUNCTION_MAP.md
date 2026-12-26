# Font Manager Function Map (Tool #1B)

| Property | Value |
|----------|-------|
| Component | Font Manager Function Map (Tool #1B) |
| Tool Number | $1B (27) |
| ROM Versions | 3.2 |
| Source Files | `GSToolbox/FontMgr/fm.asm` |


Source: `GSToolbox/FontMgr/fm.asm`
Tool Number: $1B (27)
Version: 3.2

## Font Manager Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $011B | FMBootInit | Boot-time initialization |
| 2 | $021B | FMStartUp | Application startup |
| 3 | $031B | FMShutDown | Application shutdown |
| 4 | $041B | FMVersion | Get version ($0302) |
| 5 | $051B | FMReset | Reset |
| 6 | $061B | FMStatus | Check if active |
| 7 | $071B | (spare) | Not implemented |
| 8 | $081B | (spare) | Not implemented |

### Font Loading ($09-$0C)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $091B | LoadFont | Load font into memory |
| 10 | $0A1B | InstallFont | Install font for QuickDraw use |
| 11 | $0B1B | SetPurgeStat | Set font purge status |
| 12 | $0C1B | ChooseFont | Display font selection dialog |

### Font Information ($0D-$10)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 13 | $0D1B | CountFonts | Count available fonts |
| 14 | $0E1B | FindFontInfo | Find font information |
| 15 | $0F1B | GetFamInfo | Get family information |
| 16 | $101B | GetFamNum | Get family ID by name |

### Font Management ($11-$16)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 17 | $111B | FixFontMenu | Update font menu items |
| 18 | $121B | FMSetSysFont | Set system font |
| 19 | $131B | FMGetSysFont | Get system font handle |
| 20 | $141B | LoadSysFont | Load system font |
| 21 | $151B | AddFontVar | Add font variation |
| 22 | $161B | AddFamily | Add new font family |

### Extended Font Operations ($17-$1B)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 23 | $171B | InstallWithStats | Install with font statistics |
| 24 | $181B | FindFontStats | Get font metrics |
| 25 | $191B | FMGetCurFID | Get current font ID |
| 26 | $1A1B | GetFontGlobals | Get global font data |
| 27 | $1B1B | FMSwapFont | Swap to new font |

### Additional Calls ($1C+)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 28 | $1C1B | GetFontLore | Get font header info |
| 29 | $1D1B | ItemID2FamNum | Convert item to family |
| 30 | $1E1B | FamNum2ItemID | Convert family to item |

## Internal Functions

### Font Loading

| Label | Description |
|-------|-------------|
| LoadTheFont | Load font from resource |
| FindBestFit | Find best matching font |
| InstallTheFont | Install font in QuickDraw |
| AddScaledFont | Add scaled font to cache |

### Font Matching

| Label | Description |
|-------|-------------|
| SearchFonts | Search font resource chain |
| CheckMatch | Check if font matches request |
| CalcMatchLevel | Calculate match quality |
| UpdateBestMatch | Update best match found |

### Font Scaling

| Label | Description |
|-------|-------------|
| ScaleFont | Scale font to new size |
| InitByteScaler | Initialize byte scaler |
| ScaleByte | Scale single byte value |
| ScaleBits | Scale bitmap data |

### Font Cache

| Label | Description |
|-------|-------------|
| CacheFont | Add font to cache |
| PurgeFont | Remove font from cache |
| GetCachedFont | Get font from cache |

### Font Menu

| Label | Description |
|-------|-------------|
| BuildFontMenu | Build font selection menu |
| UpdateFontMenu | Update menu with sizes |
| GetFontMenuItem | Get menu item for font |

## Call Conventions

### FMStartUp

```
Input:
  Push UserID (word) - Memory manager ID
```

### LoadFont

```
Input:
  Push result space (4 bytes)
  Push FontID (long) - Font identification
  Push Flags (word) - Loading flags

Output:
  Pop FontHandle (long) - Handle to font
```

### InstallFont

```
Input:
  Push result space (4 bytes)
  Push FontID (long) - Font identification
  Push Scale (word) - Scale factor (0=1:1)

Output:
  Pop FontHandle (long) - Handle to installed font
```

### SetPurgeStat

```
Input:
  Push FontHandle (long) - Font handle
  Push PurgeStat (word) - 0=not purgeable, non-0=purgeable
```

### ChooseFont

```
Input:
  Push result space (4 bytes)
  Push CurrentFontID (long) - Currently selected font
  Push PromptPtr (long) - Pointer to prompt string

Output:
  Pop NewFontID (long) - User selected font (0=cancel)
```

### CountFonts

```
Input:
  Push result space (2 bytes)

Output:
  Pop Count (word) - Number of available fonts
```

### FindFontInfo

```
Input:
  Push result space (4 bytes)
  Push FontID (long) - Font to find
  Push InfoPtr (long) - Buffer for font info

Output:
  Pop Result (long) - Font info pointer (0=not found)
```

### GetFamInfo

```
Input:
  Push FamID (word) - Family ID
  Push InfoPtr (long) - Buffer for family info
```

### GetFamNum

```
Input:
  Push result space (2 bytes)
  Push NamePtr (long) - Pointer to family name

Output:
  Pop FamID (word) - Family ID (0=not found)
```

### FixFontMenu

```
Input:
  Push MenuID (word) - Menu to update
  Push StartID (word) - Starting item ID
```

### FMSetSysFont

```
Input:
  Push FontHandle (long) - New system font handle
```

### FMGetSysFont

```
Input:
  Push result space (4 bytes)

Output:
  Pop FontHandle (long) - System font handle
```

### InstallWithStats

```
Input:
  Push result space (4 bytes)
  Push FontID (long) - Font identification
  Push StatsPtr (long) - Font statistics buffer

Output:
  Pop FontHandle (long) - Installed font handle
```

### FindFontStats

```
Input:
  Push FontID (long) - Font identification
  Push StatsPtr (long) - Buffer for statistics

Output:
  Stats buffer filled with font metrics
```

### GetFontLore

```
Input:
  Push result space (2 bytes)
  Push BufferPtr (long) - Buffer for font lore
  Push BufferSize (word) - Size of buffer

Output:
  Pop BytesCopied (word) - Bytes returned
```

## Notes

1. **Font ID** encodes family, style, and size in 4 bytes.

2. **InstallFont** performs matching and may scale fonts.

3. **Font scaling** uses DDA algorithm for bitmap scaling.

4. **SetPurgeStat** controls memory pressure behavior.

5. **ChooseFont** is a modal dialog for user selection.

6. **Font cache** shares fonts between applications.

7. **System font** is the default for UI elements.

8. **FixFontMenu** populates menu with available fonts.

## References

- GSToolbox/FontMgr/fm.asm
- GSToolbox/FontMgr/scale.asm
- Apple IIGS Toolbox Reference Volume 2