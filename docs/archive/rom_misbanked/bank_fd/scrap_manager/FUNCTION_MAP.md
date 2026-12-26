# Scrap Manager Function Map (Tool #16)

| Property | Value |
|----------|-------|
| Component | Scrap Manager Function Map (Tool #16) |
| Tool Number | $16 (22) |
| ROM Versions | 3.02 |
| Source Files | `GSToolbox/Scrap/scrap.asm` |


Source: `GSToolbox/Scrap/scrap.asm`
Tool Number: $16 (22)
Version: 3.02

## Scrap Manager Call Table

### Initialization ($01-$07)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $0116 | ScrapBootInit | Boot-time initialization |
| 2 | $0216 | ScrapStartUp | Application startup |
| 3 | $0316 | ScrapShutDown | Application shutdown |
| 4 | $0416 | ScrapVersion | Get version ($0302) |
| 5 | $0516 | ScrapReset | Reset |
| 6 | $0616 | ScrapStatus | Check if active |
| 7 | $0716 | (spare) | Not implemented |

### Scrap Operations ($08-$0D)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 8 | $0816 | PutScrap | Put data into scrap |
| 9 | $0916 | GetScrap | Get scrap data |
| 10 | $0A16 | ZeroScrap | Clear all scrap data |
| 11 | $0B16 | GetScrapSize | Get size without copying |
| 12 | $0C16 | GetScrapCount | Get number of types |
| 13 | $0D16 | GetIndScrap | Get type by index |

### Disk Operations ($0E-$11)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 14 | $0E16 | LoadScrap | Load from disk |
| 15 | $0F16 | UnloadScrap | Write to disk |
| 16 | $1016 | SetScrapPath | Set clipboard path |
| 17 | $1116 | GetScrapPath | Get clipboard path |

### Display ($12-$13)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 18 | $1216 | ShowClipboard | Display clipboard window |
| 19 | $1316 | GetScrapInfo | Get scrap information |

## Call Conventions

### ScrapStartUp

```
Input:
  (none - uses system user ID)
```

### ZeroScrap

```
Input:
  (none)

Output:
  Scrap cleared
```

### GetScrap

```
Input:
  Push result space (4 bytes)
  Push DestHandle (long) - Handle to receive data
  Push ScrapType (word) - Type to retrieve

Output:
  Pop Length (long) - Bytes copied (0 if not found)
```

### PutScrap

```
Input:
  Push Length (long) - Data length
  Push ScrapType (word) - Scrap type
  Push SrcPtr (long) - Data source
```

### GetScrapSize

```
Input:
  Push result space (4 bytes)
  Push ScrapType (word) - Type to query

Output:
  Pop Size (long) - Size in bytes (0 if not found)
```

### GetScrapCount

```
Input:
  Push result space (2 bytes)

Output:
  Pop Count (word) - Number of types in scrap
```

### GetIndScrap

```
Input:
  Push result space (2 bytes)
  Push Index (word) - 1-based index

Output:
  Pop ScrapType (word) - Type at index
```

### LoadScrap

```
Input:
  (none)

Output:
  Scrap loaded from clipboard file
```

### UnloadScrap

```
Input:
  (none)

Output:
  Scrap written to clipboard file
```

### GetScrapPath

```
Input:
  Push PathPtr (long) - Buffer for path
```

### SetScrapPath

```
Input:
  Push PathPtr (long) - New path
```

### ShowClipboard

```
Input:
  (none)

Output:
  Modal clipboard window displayed
```

### GetScrapInfo

```
Input:
  Push InfoPtr (long) - Buffer for scrap info

Output:
  Info structure filled:
    scrapFlags (2)
    scrapHandle (4)
    scrapCount (2)
```

## Notes

1. **Type index** is 1-based for GetIndScrap.

2. **Multiple types** can coexist in scrap.

3. **PutScrap** replaces existing data of same type.

4. **GetScrap** allocates in destination handle.

5. **ZeroScrap** clears all types.

6. **Clipboard file** is */System/Clipboard by default.

## References

- GSToolbox/Scrap/scrap.asm
- Apple IIGS Toolbox Reference Volume 2