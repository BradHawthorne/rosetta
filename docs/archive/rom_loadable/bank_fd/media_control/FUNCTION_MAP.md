# Media Control Function Map (Tool #38/$26)

| Property | Value |
|----------|-------|
| Component | Media Control Function Map (Tool #38/$26) |
| Tool Number | $26 (38) |
| ROM Versions | 1.0 |
| Source Files | `GSToolbox/MediaCtlTool/` |


Source: `GSToolbox/MediaCtlTool/`
Tool Number: $26 (38)
Version: 1.0

## Media Control Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $0126 | MCBootInit | Boot initialization |
| 2 | $0226 | MCStartUp | Initialize |
| 3 | $0326 | MCShutDown | Release resources |
| 4 | $0426 | MCVersion | Get version ($0100) |
| 5 | $0526 | MCStatus | Check if active |
| 6 | $0626 | MCReset | Reset |
| 7 | $0726 | (spare) | Not implemented |
| 8 | $0826 | (spare) | Not implemented |

### Transport Control ($09-$0D)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $0926 | MCPlay | Begin playback |
| 10 | $0A26 | MCPause | Pause playback |
| 11 | $0B26 | MCStop | Stop and reset |
| 12 | $0C26 | MCScan | Fast scan |
| 13 | $0D26 | MCJogN | Jog by frames |

### Position Control ($0E-$11)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 14 | $0E26 | MCSearchTo | Seek to position |
| 15 | $0F26 | MCSearchDone | Check complete |
| 16 | $1026 | MCSearchWait | Wait for search |
| 17 | $1126 | MCGetPosition | Get position |

### Device Information ($12-$17)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 18 | $1226 | MCGetFeatures | Get capabilities |
| 19 | $1326 | MCGetSpeeds | Get speed mask |
| 20 | $1426 | MCGetTimes | Get start/end |
| 21 | $1526 | MCGetDiscTOC | Get TOC |
| 22 | $1626 | MCGetDiscID | Get disc ID |
| 23 | $1726 | MCGetNoTracks | Get track count |

### Recording ($18-$19)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 24 | $1826 | MCRecord | Begin recording |
| 25 | $1926 | MCStopAt | Set auto-stop |

### Audio Control ($1A-$1B)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 26 | $1A26 | MCSetAudio | Configure audio |
| 27 | $1B26 | MCSetVolume | Set volume |

### Device Control ($1C-$20)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 28 | $1C26 | MCSpeed | Set speed |
| 29 | $1D26 | MCControl | Device control |
| 30 | $1E26 | MCGetStatus | Get status |
| 31 | $1F26 | MCSendRawData | Send raw |
| 32 | $2026 | MCWaitRawData | Wait for data |

### Driver Management ($21-$23)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 33 | $2126 | MCGetName | Get driver name |
| 34 | $2226 | MCDStartUp | Start driver |
| 35 | $2326 | MCDShutDown | Stop driver |

## Call Conventions

### MCStartUp

```
Input:
  Push userID (word) - Memory manager ID

Output:
  Loads available drivers
```

### MCPlay / MCPause / MCStop

```
Input:
  Push channel (word) - Channel number
```

### MCScan

```
Input:
  Push channel (word)
  Push direction (word) - Forward/backward
  Push speed (word) - Scan rate
```

### MCJogN

```
Input:
  Push channel (word)
  Push frames (word) - Frame count (+/-)
```

### MCSearchTo

```
Input:
  Push channel (word)
  Push position (long) - Time code
```

### MCSearchDone

```
Input:
  Push result space (2 bytes)
  Push channel (word)

Output:
  Pop done (word) - TRUE if complete
```

### MCGetPosition

```
Input:
  Push result space (4 bytes)
  Push channel (word)

Output:
  Pop position (long) - Current time code
```

### MCSetVolume

```
Input:
  Push channel (word)
  Push volume (word) - 0-255
```

## Notes

1. **8 channels** maximum.

2. **Driver-based** architecture.

3. **Time code** position format.

4. **Unified API** for all devices.

5. **Async search** with Done/Wait.

6. **Raw mode** for device-specific.

7. **CD Remote** uses this tool.

8. **Resource Manager** for drivers.

## References

- GSToolbox/MediaCtlTool/
- Apple IIGS Toolbox Reference Volume 3