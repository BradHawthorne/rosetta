# ACE Function Map (Tool #29/$1D)

| Property | Value |
|----------|-------|
| Component | ACE Function Map (Tool #29/$1D) |
| Tool Number | $1D (29) |
| ROM Versions | 1.3 |
| Source Files | `GSToolbox/ACE/` |


Source: `GSToolbox/ACE/`
Tool Number: $1D (29)
Version: 1.3

## ACE Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $011D | ACEBootInit | Boot-time initialization |
| 2 | $021D | ACEStartUp | Initialize with direct page |
| 3 | $031D | ACEShutDown | Release resources |
| 4 | $041D | ACEVersion | Get version ($0103) |
| 5 | $051D | ACEStatus | Check if active |
| 6 | $061D | ACEReset | Reset |
| 7 | $071D | ACEInfo | Get information |
| 8 | $081D | (spare) | Not implemented |

### Compression ($09-$0A)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $091D | ACECompBegin | Reset compression state |
| 10 | $0A1D | ACECompress | Compress audio data |

### Expansion ($0B-$0C)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 11 | $0B1D | ACEExpBegin | Reset expansion state |
| 12 | $0C1D | ACEExpand | Expand compressed data |

### State Management ($0D-$0E)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 13 | $0D1D | GetACEExpState | Get expansion state |
| 14 | $0E1D | SetACEExpState | Set expansion state |

## Call Conventions

### ACEStartUp

```
Input:
  Push dPagePtr (long) - Direct page pointer

Output:
  ACE initialized with provided DP
```

### ACEInfo

```
Input:
  Push result space (4 bytes)
  Push selector (word)

Output:
  Pop value (long)

Selectors:
  0 = DP size required (256)
```

### ACECompBegin

```
Input:
  (none)

Output:
  CompIPoint = 1
  CompMAEDA = $80
```

### ACECompress

```
Input:
  Push srcHandle (long) - Source data handle
  Push srcOffset (word) - Source offset
  Push destHandle (long) - Destination handle
  Push destOffset (word) - Destination offset
  Push numBlocks (word) - Number of 512-byte blocks
  Push method (word) - 1=4-bit, 2=3-bit

Output:
  Compressed data in destination
```

### ACEExpBegin

```
Input:
  (none)

Output:
  ExpIPoint = 0
  ExpMAEDA = $80
```

### ACEExpand

```
Input:
  Push srcHandle (long) - Compressed data handle
  Push srcOffset (word) - Source offset
  Push destHandle (long) - Destination handle
  Push destOffset (word) - Destination offset
  Push numBlocks (word) - Number of blocks
  Push method (word) - 1=4-bit, 2=3-bit

Output:
  Expanded audio in destination
```

### GetACEExpState

```
Input:
  Push bufferPtr (long) - 16-byte buffer

Output:
  Current expansion state copied to buffer
```

### SetACEExpState

```
Input:
  Push bufferPtr (long) - 16-byte state buffer

Output:
  Expansion state restored from buffer
```

## Notes

1. **Direct page required** - 256 bytes.

2. **Block-based** - Process in 512-byte blocks.

3. **State preservation** - Use Get/Set for streaming.

4. **Method 1** - Higher quality, 50% ratio.

5. **Method 2** - More compression, 37.5% ratio.

6. **Begin calls** reset internal state.

7. **Handle-based** - Uses Memory Manager handles.

8. **No overlap** - Source and dest must not overlap.

## References

- GSToolbox/ACE/
- Apple IIGS Toolbox Reference Volume 3