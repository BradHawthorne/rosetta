# Media Control Tool ($26)

## Overview

| Property | Value |
|----------|-------|
| Tool Number | $26 (38 decimal) |
| Tool Name | Media Control Tool |
| Version | $0100 (System 6.0) |
| Introduced | System 6.0 |
| Memory | Loadable Tool |
| Source | `GSToolbox/MediaCtlTool/` |

## Purpose

The Media Control Tool provides a standardized interface for controlling multimedia playback devices connected to the Apple IIGS, including CD-ROM drives, laser disc players, and VCRs. It abstracts device-specific protocols through loadable drivers, allowing applications to control media playback without knowledge of the underlying hardware.

## Historical Context

The Media Control Tool was developed by Dan Hitchens at Apple for System 6.0 to support the growing ecosystem of multimedia peripherals for the Apple IIGS. As CD-ROM drives and interactive multimedia became more common in educational and entertainment software, a standardized API was needed to allow applications to control playback devices.

Key features:
- Support for up to 8 simultaneous media channels
- Device driver architecture for hardware abstraction
- Transport controls (play, pause, stop, scan, jog)
- Positional control (search, stop-at)
- Audio control (volume, channel selection)
- Status and disc information queries

## Architecture

```
┌─────────────────────────────────────────────────────────────────┐
│                      Application                                 │
│            MCPlay() / MCPause() / MCSearchTo()                   │
├─────────────────────────────────────────────────────────────────┤
│                  Media Control Tool ($26)                        │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                   API Layer                               │   │
│  │  Transport, Position, Audio, Status functions             │   │
│  └──────────────────────────────────────────────────────────┘   │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                   Channel Manager                         │   │
│  │  8 independent media channels                             │   │
│  └──────────────────────────────────────────────────────────┘   │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                   Driver Interface                        │   │
│  │  omcPlay, omcPause, omcSearchTo, omcGetStatus...         │   │
│  └──────────────────────────────────────────────────────────┘   │
├─────────────────────────────────────────────────────────────────┤
│                   Device Drivers                                 │
│  ┌────────────┐  ┌────────────┐  ┌────────────┐                │
│  │  CD-ROM    │  │ Laser Disc │  │    VCR     │                │
│  │  Driver    │  │   Driver   │  │   Driver   │                │
│  └────────────┘  └────────────┘  └────────────┘                │
└─────────────────────────────────────────────────────────────────┘
```

## Data Structures

### Direct Page Layout

```
Direct Page (10 bytes minimum):
┌─────────────────────────────────────────────────────────────────┐
│ Offset │ Size │ Name    │ Description                          │
├────────┼──────┼─────────┼──────────────────────────────────────┤
│ $00    │  4   │ Temp1   │ Temporary pointer 1                  │
│ $04    │  4   │ Temp2   │ Temporary pointer 2                  │
│ $08    │  2   │ DP0-DP6 │ Additional workspace                 │
└─────────────────────────────────────────────────────────────────┘
```

### Channel Number

Media channels are numbered 1-8:

| Value | Description |
|-------|-------------|
| 1-8 | Valid channel numbers |
| 0 | Invalid (BadChannel error) |
| >8 | Invalid (BadChannel error) |

### Device Driver Interface

Device drivers export a table of function entry points:

```
Driver Call Table:
┌─────────────────────────────────────────────────────────────────┐
│ Offset │ Name            │ Description                         │
├────────┼─────────────────┼─────────────────────────────────────┤
│ $00    │ omcGetName      │ Get driver name                     │
│ $04    │ omcDStartUp     │ Driver startup                      │
│ $08    │ omcDShutDown    │ Driver shutdown                     │
│ $0C    │ omcGetFeatures  │ Get device capabilities             │
│ $10    │ omcPlay         │ Start playback                      │
│ $14    │ omcPause        │ Pause playback                      │
│ $18    │ omcSendRawData  │ Send raw device data                │
│ $1C    │ omcGetStatus    │ Get device status                   │
│ $20    │ omcControl      │ Device-specific control             │
│ $24    │ omcScan         │ Scan forward/reverse                │
│ $28    │ omcGetSpeeds    │ Get available speeds                │
│ $2C    │ omcSpeed        │ Set playback speed                  │
│ $30    │ omcStopAt       │ Set stop position                   │
│ $34    │ omcJogN         │ Jog N frames                        │
│ $38    │ omcSearchTo     │ Search to position                  │
│ $3C    │ omcSearchDone   │ Check if search complete            │
│ $40    │ omcSearchWait   │ Wait for search to complete         │
│ $44    │ omcGetPosition  │ Get current position                │
│ $48    │ omcSetAudio     │ Set audio channel selection         │
│ $4C    │ omcGetTimes     │ Get time information                │
│ $50    │ omcGetDiscTOC   │ Get disc table of contents          │
│ $54    │ omcGetDiscID    │ Get disc identification             │
│ $58    │ omcGetNoTracks  │ Get number of tracks                │
│ $5C    │ omcRecord       │ Start recording (VCR)               │
│ $60    │ omcStop         │ Stop playback/recording             │
│ $64    │ omcWaitRawData  │ Wait for raw data response          │
│ $68    │ omcSetVolume    │ Set audio volume                    │
└─────────────────────────────────────────────────────────────────┘

Driver file type: $BB
Driver auxiliary type: $0400
Driver ID: $3883
```

## Entry Points

### Tool Call Table

| Number | Function | Description |
|--------|----------|-------------|
| $0126 | MCBootInit | Initialize at boot |
| $0226 | MCStartUp | Start Media Control tool |
| $0326 | MCShutDown | Shut down Media Control tool |
| $0426 | MCVersion | Return version number |
| $0526 | MCReset | Reset Media Control state |
| $0626 | MCStatus | Return status |
| $0726 | Reserved | Not implemented |
| $0826 | Reserved | Not implemented |
| $0926 | MCLoadDriver | Load a device driver |
| $0A26 | MCUnloadDriver | Unload a device driver |
| $0B26 | MCGetFeatures | Get device capabilities |
| $0C26 | MCPlay | Start playback |
| $0D26 | MCPause | Pause playback |
| $0E26 | MCStop | Stop playback |
| $0F26 | MCScan | Scan forward/reverse |
| $1026 | MCGetSpeeds | Get available speeds |
| $1126 | MCSetSpeed | Set playback speed |
| $1226 | MCJog | Jog N frames |
| $1326 | MCSearchTo | Search to position |
| $1426 | MCSearchDone | Check if search complete |
| $1526 | MCSearchWait | Wait for search complete |
| $1626 | MCStopAt | Set stop position |
| $1726 | MCGetPosition | Get current position |
| $1826 | MCGetStatus | Get device status |
| $1926 | MCGetTimes | Get time information |
| $1A26 | MCGetDiscTOC | Get disc table of contents |
| $1B26 | MCGetDiscID | Get disc identification |
| $1C26 | MCGetNoTracks | Get number of tracks |
| $1D26 | MCSetAudio | Set audio channel selection |
| $1E26 | MCRecord | Start recording |
| $1F26 | MCSendRawData | Send raw device data |
| $2026 | MCWaitRawData | Wait for raw data response |
| $2126 | MCControl | Device-specific control |
| $2226 | MCGetName | Get driver name |
| $2326 | MCSelectDriver | Display driver selection dialog |
| $2426 | MCGetDriverInfo | Get driver information |
| $2526 | MCGetDeviceList | Get list of available devices |
| $2626 | MCGetDatabase | Get device database |
| $2726 | MCFindDevice | Find device in database |
| $2826 | MCAddDevice | Add device to database |
| $2926 | MCRemoveDevice | Remove device from database |
| $2A26 | MCModifyDevice | Modify device in database |
| $2B26 | MCCopyDevice | Copy device entry |
| $2C26 | MCNewDevice | Create new device entry |
| $2D26 | MCDisposeDevice | Dispose device entry |
| $2E26 | MCSetVolume | Set audio volume |

## Function Reference

### Lifecycle Functions

#### MCBootInit ($0126)
```
MCBootInit()

Inputs:  None
Outputs: A = 0 (no error)
         Carry clear

Called when Media Control Tool is first loaded.
```

#### MCStartUp ($0226)
```
MCStartUp(userId, directPage)

Inputs:  userId     - Word: Memory Manager user ID
         directPage - Word: Direct page address
Outputs: A = error code
         Carry set if error

Errors:  WasStarted ($2610) - Tool already started
         NoResMgr ($260D) - Resource Manager not active

Starts the Media Control Tool. Requires Resource Manager
to be active for driver selection dialogs.
```

#### MCShutDown ($0326)
```
MCShutDown()

Inputs:  None
Outputs: A = error code
         Carry set if error

Errors:  WasShutdown ($260F) - Tool already shut down

Shuts down Media Control Tool and unloads any drivers.
```

#### MCVersion ($0426)
```
MCVersion(): version

Inputs:  None
Outputs: A = version number ($0100)

Returns the Media Control Tool version number.
```

#### MCStatus ($0626)
```
MCStatus(): status

Inputs:  None
Outputs: A = status (non-zero if active)

Returns whether Media Control Tool is currently started.
```

### Driver Management

#### MCLoadDriver ($0926)
```
MCLoadDriver(channel, driverPath)

Inputs:  channel    - Word: Channel number (1-8)
         driverPath - Long: Pointer to driver pathname
Outputs: A = error code
         Carry set if error

Loads a device driver and associates it with the
specified channel.
```

#### MCUnloadDriver ($0A26)
```
MCUnloadDriver(channel)

Inputs:  channel - Word: Channel number (1-8)
Outputs: A = error code
         Carry set if error

Unloads the device driver from the specified channel.
```

#### MCGetFeatures ($0B26)
```
MCGetFeatures(channel): features

Inputs:  channel - Word: Channel number (1-8)
Outputs: X/A = feature flags
         Carry set if error

Returns a bitmap of device capabilities.
```

### Transport Control

#### MCPlay ($0C26)
```
MCPlay(channel)

Inputs:  channel - Word: Channel number (1-8)
Outputs: A = error code
         Carry set if error

Starts playback from the current position.
```

#### MCPause ($0D26)
```
MCPause(channel)

Inputs:  channel - Word: Channel number (1-8)
Outputs: A = error code
         Carry set if error

Pauses playback at the current position.
```

#### MCStop ($0E26)
```
MCStop(channel)

Inputs:  channel - Word: Channel number (1-8)
Outputs: A = error code
         Carry set if error

Stops playback and returns to stopped state.
```

#### MCScan ($0F26)
```
MCScan(channel, direction)

Inputs:  channel   - Word: Channel number (1-8)
         direction - Word: Scan direction (positive=forward)
Outputs: A = error code
         Carry set if error

Errors:  OnlyOnce ($260C) - Scans only once

Scans forward or reverse at high speed.
```

### Speed Control

#### MCGetSpeeds ($1026)
```
MCGetSpeeds(channel, speedTable)

Inputs:  channel    - Word: Channel number (1-8)
         speedTable - Long: Pointer to speed table buffer
Outputs: A = error code
         Carry set if error

Returns list of available playback speeds.
```

#### MCSetSpeed ($1126)
```
MCSetSpeed(channel, speed)

Inputs:  channel - Word: Channel number (1-8)
         speed   - Word: Speed value
Outputs: A = error code
         Carry set if error

Errors:  BadSpeed ($2602) - Invalid speed specified

Sets the playback speed.
```

### Position Control

#### MCJog ($1226)
```
MCJog(channel, frames)

Inputs:  channel - Word: Channel number (1-8)
         frames  - Word: Number of frames (signed)
Outputs: A = error code
         Carry set if error

Jogs forward or backward by the specified number of frames.
```

#### MCSearchTo ($1326)
```
MCSearchTo(channel, position)

Inputs:  channel  - Word: Channel number (1-8)
         position - Long: Target position
Outputs: A = error code
         Carry set if error

Initiates a search to the specified position.
```

#### MCSearchDone ($1426)
```
MCSearchDone(channel): done

Inputs:  channel - Word: Channel number (1-8)
Outputs: A = done flag (non-zero if complete)
         Carry set if error

Checks if a search operation has completed.
```

#### MCSearchWait ($1526)
```
MCSearchWait(channel)

Inputs:  channel - Word: Channel number (1-8)
Outputs: A = error code
         Carry set if error

Errors:  TimeOutErr ($2604) - Timed out during device read

Waits for a search operation to complete.
```

#### MCStopAt ($1626)
```
MCStopAt(channel, position)

Inputs:  channel  - Word: Channel number (1-8)
         position - Long: Stop position
Outputs: A = error code
         Carry set if error

Sets a position at which playback should automatically stop.
```

#### MCGetPosition ($1726)
```
MCGetPosition(channel): position

Inputs:  channel - Word: Channel number (1-8)
Outputs: X/A = current position
         Carry set if error

Returns the current playback position.
```

### Status Information

#### MCGetStatus ($1826)
```
MCGetStatus(channel): status

Inputs:  channel - Word: Channel number (1-8)
Outputs: A = device status
         Carry set if error

Errors:  UnRecStatus ($2608) - Unrecognizable status

Returns the current device status.
```

#### MCGetTimes ($1926)
```
MCGetTimes(channel, timesPtr)

Inputs:  channel  - Word: Channel number (1-8)
         timesPtr - Long: Pointer to times buffer
Outputs: A = error code
         Carry set if error

Returns time information (current, start, end, etc.).
```

### Disc Information

#### MCGetDiscTOC ($1A26)
```
MCGetDiscTOC(channel, tocPtr)

Inputs:  channel - Word: Channel number (1-8)
         tocPtr  - Long: Pointer to TOC buffer
Outputs: A = error code
         Carry set if error

Returns the disc's table of contents.
```

#### MCGetDiscID ($1B26)
```
MCGetDiscID(channel): discId

Inputs:  channel - Word: Channel number (1-8)
Outputs: X/A = disc identification
         Carry set if error

Returns a unique identifier for the current disc.
```

#### MCGetNoTracks ($1C26)
```
MCGetNoTracks(channel): tracks

Inputs:  channel - Word: Channel number (1-8)
Outputs: A = number of tracks
         Carry set if error

Returns the number of tracks on the disc.
```

### Audio Control

#### MCSetAudio ($1D26)
```
MCSetAudio(channel, audioMode)

Inputs:  channel   - Word: Channel number (1-8)
         audioMode - Word: Audio channel selection
Outputs: A = error code
         Carry set if error

Errors:  BadAudio ($2606) - Invalid audio value

Sets which audio channels are active (left, right, both).
```

#### MCSetVolume ($2E26)
```
MCSetVolume(channel, volume)

Inputs:  channel - Word: Channel number (1-8)
         volume  - Word: Volume level
Outputs: A = error code
         Carry set if error

Sets the audio output volume level.
```

### Recording

#### MCRecord ($1E26)
```
MCRecord(channel)

Inputs:  channel - Word: Channel number (1-8)
Outputs: A = error code
         Carry set if error

Starts recording (for VCR-type devices).
```

### Raw Device Communication

#### MCSendRawData ($1F26)
```
MCSendRawData(channel, dataPtr, dataLen)

Inputs:  channel - Word: Channel number (1-8)
         dataPtr - Long: Pointer to data buffer
         dataLen - Word: Length of data
Outputs: A = error code
         Carry set if error

Sends raw data directly to the device.
```

#### MCWaitRawData ($2026)
```
MCWaitRawData(channel, bufferPtr, bufferLen)

Inputs:  channel   - Word: Channel number (1-8)
         bufferPtr - Long: Pointer to receive buffer
         bufferLen - Word: Buffer length
Outputs: A = error code or bytes received
         Carry set if error

Errors:  FunnyData ($260A) - Funny data received

Waits for and receives raw data from the device.
```

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $2601 | UnImp | Unimplemented for this device |
| $2602 | BadSpeed | Invalid speed specified |
| $2603 | BadUnitType | Invalid unit type specified |
| $2604 | TimeOutErr | Timed out during device read |
| $2605 | NotLoaded | Driver was not loaded |
| $2606 | BadAudio | Invalid audio value |
| $2607 | DevRtnError | Device returned error |
| $2608 | UnRecStatus | Unrecognizable status from device |
| $2609 | BadSelector | Invalid selector value |
| $260A | FunnyData | Invalid data received (retry) |
| $260B | InvalidPort | Invalid port specified |
| $260C | OnlyOnce | Scans only once |
| $260D | NoResMgr | Resource Manager not active |
| $260E | ItemNotThere | Item not found in database |
| $260F | WasShutdown | Tool was already shut down |
| $2610 | WasStarted | Tool was already started |
| $2611 | BadChannel | Invalid channel number |
| $2612 | InvalidParam | Invalid parameter |
| $2613 | CallNotSupported | Call not supported by device |

### ProDOS Errors

| Code | Name | Description |
|------|------|-------------|
| $2B | WriteProtected | Access: file not write-enabled |
| $43 | InvalidRefNum | Invalid reference number |
| $45 | VolumeNotFound | Volume not found |
| $46 | FileNotFound | File not found |
| $4E | FileLocked | File is locked |

## Implementation Notes

### Channel Management

- 8 independent channels (1-8)
- Each channel can have a different device driver
- Channels operate independently for multi-device setups
- Channel 0 is invalid

### Device Driver Requirements

Device drivers must:
- Be ProDOS files with type $BB and aux type $0400
- Export the standard function table
- Return UnImp ($2601) for unsupported operations
- Handle timeout conditions gracefully

### Resource Manager Dependency

The Media Control Tool requires the Resource Manager to be
active for driver selection dialogs. Applications that use
the tool should ensure Resource Manager startup before
Media Control startup.

### Timing Considerations

- Search operations may take several seconds
- Use MCSearchDone for polling or MCSearchWait for blocking
- TimeOutErr indicates the device didn't respond in time
- FunnyData suggests a retry may succeed

## Version History

| Version | Date | Changes |
|---------|------|---------|
| $0100 | 1991 | Initial System 6.0 release |
| 6.0d23 | 1992 | Added MCSetVolume call |

## See Also

- Sound Manager ($08) - Audio playback
- MIDI Tools ($20) - MIDI device control
- Resource Manager ($1E) - Driver selection dialogs

## Source Files

| File | Description |
|------|-------------|
| `MediaCtrlMgr.asm` | Main implementation |
| `MediaCtrlMgr.equ` | Equates and error codes |
| `dialogdata.asm` | Dialog resources |
| `special.macros` | Assembly macros |
| `Release Notes.MediaCtlTool` | Version history |

---
*Last Updated: 2026-02-01*
*Media Control Tool Documentation*
