# Media Control Documentation (Tool #38/$26)

| Property | Value |
|----------|-------|
| Component | Media Control Documentation (Tool #38/$26) |
| Tool Number | $26 (38) |
| Location | Banks $FD-$FE (Toolbox) |
| ROM Versions | 1.0 |
| Source Files | `GSToolbox/MediaCtlTool/` |


Source: `GSToolbox/MediaCtlTool/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 1.0
Tool Number: $26 (38)

## Overview

The Media Control Tool provides a unified interface for controlling multimedia devices on the Apple IIGS, including CD-ROM drives, LaserDisc players, and video recorders. It abstracts device-specific protocols behind a consistent API.

### Key Features

1. **Device abstraction** - Unified API
2. **Transport control** - Play, pause, stop, scan
3. **Position control** - Seek, search, time code
4. **Audio control** - Volume, channel routing
5. **Multi-channel** - Up to 8 channels
6. **Driver model** - Loadable drivers

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| MCBootInit | $0126 | Boot initialization |
| MCStartUp | $0226 | Initialize |
| MCShutDown | $0326 | Release resources |
| MCVersion | $0426 | Returns $0100 |
| MCStatus | $0526 | Check if active |

### Transport Control

| Call | Number | Description |
|------|--------|-------------|
| MCPlay | $0926 | Begin playback |
| MCPause | $0A26 | Pause playback |
| MCStop | $0B26 | Stop and reset |
| MCScan | $0C26 | Fast scan |
| MCJogN | $0D26 | Jog by frames |

### Position Control

| Call | Number | Description |
|------|--------|-------------|
| MCSearchTo | $0E26 | Seek to position |
| MCSearchDone | $0F26 | Check if complete |
| MCSearchWait | $1026 | Wait for search |
| MCGetPosition | $1126 | Get current position |

### Device Information

| Call | Number | Description |
|------|--------|-------------|
| MCGetFeatures | $1226 | Get capabilities |
| MCGetSpeeds | $1326 | Get speed options |
| MCGetTimes | $1426 | Get start/end times |
| MCGetDiscTOC | $1526 | Get table of contents |
| MCGetDiscID | $1626 | Get disc identifier |
| MCGetNoTracks | $1726 | Get track count |

### Recording

| Call | Number | Description |
|------|--------|-------------|
| MCRecord | $1826 | Begin recording |
| MCStopAt | $1926 | Set auto-stop |

### Audio/Volume

| Call | Number | Description |
|------|--------|-------------|
| MCSetAudio | $1A26 | Configure audio |
| MCSetVolume | $1B26 | Set volume |

### Device Control

| Call | Number | Description |
|------|--------|-------------|
| MCSpeed | $1C26 | Set speed |
| MCControl | $1D26 | Device control |
| MCGetStatus | $1E26 | Get status |
| MCSendRawData | $1F26 | Send raw command |
| MCWaitRawData | $2026 | Wait for response |

### Driver Management

| Call | Number | Description |
|------|--------|-------------|
| MCGetName | $2126 | Get driver name |
| MCDStartUp | $2226 | Start driver |
| MCDShutDown | $2326 | Stop driver |

## Driver Architecture

```
Driver Entry Points (longword offsets):
  GetName, DStartUp, DShutDown
  GetFeatures, Play, Pause
  SendRawData, GetStatus, Control
  Scan, GetSpeeds, Speed
  StopAt, JogN, SearchTo
  SearchDone, SearchWait, GetPosition
  SetAudio, GetTimes, GetDiscTOC
  GetDiscID, GetNoTracks, Record
  Stop, WaitRawData, SetVolume
```

## Supported Devices

```
Device Types:
  - CD-ROM drives
  - LaserDisc players
  - Video recorders
  - Video disc players

Drivers located in:
  */System/Drivers/
```

## Source Files

| File | Description |
|------|-------------|
| MediaCtrlMgr.asm | Main implementation |
| MediaCtrlMgr.equ | Equates |
| dialogdata.asm | Dialog resources |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Resource Manager | Driver loading |
| GS/OS | File I/O |
| CD Remote | User interface |
| VideoMix | Video control |

## References

- GSToolbox/MediaCtlTool/
- Apple IIGS Toolbox Reference Volume 3