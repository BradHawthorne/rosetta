# Video Overlay Tool ($21)

## Overview

| Property | Value |
|----------|-------|
| Tool Number | $21 (33 decimal) |
| Tool Name | Video Overlay Tool |
| Version | $0103 (System 6.0.1) |
| Introduced | System 5.0 |
| Memory | Loadable Tool |

## Purpose

The Video Overlay Tool provides software control for the Apple II Video Overlay Card, enabling video mixing, genlock synchronization, and chromakey operations. This tool allows applications to overlay Apple IIGS graphics onto external video sources (NTSC or PAL) for video production, titling, and multimedia presentations.

## Historical Context

The Video Overlay Tool was developed by Dan D. Hitchens at Apple in 1988-1989 to support the Apple II Video Overlay Card. The card enabled professional video production capabilities on the Apple IIGS.

Key development milestones:
- **Version 1.0d5-d7** (July 1988): Initial development, bug fixes
- **Version 1.0b1-b2** (February 1989): Presence test rewrite, slot independence
- **Version 1.1f1-f2** (April 1989): Reentrancy support, message passing
- **Version 1.2b1** (August 1989): PAL support
- **Version 1.3** (February 1992): Final System 6.0.1 release

## Architecture

```
┌─────────────────────────────────────────────────────────────────┐
│                      Application                                 │
│        VDKeyControl() / VDInControl() / VDOutControl()          │
├─────────────────────────────────────────────────────────────────┤
│                  Video Overlay Tool ($21)                        │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                   Keyer Control                           │   │
│  │  Key color, dissolve levels, enable/disable               │   │
│  └──────────────────────────────────────────────────────────┘   │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                   Input Control                           │   │
│  │  Genlock, video detect, hue/saturation adjustment         │   │
│  └──────────────────────────────────────────────────────────┘   │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                   Output Control                          │   │
│  │  Video standard, chroma filter, blanking, setup           │   │
│  └──────────────────────────────────────────────────────────┘   │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │               Graphics Generator Control                  │   │
│  │  Page select, VBL interrupt, line interrupt, interlace   │   │
│  └──────────────────────────────────────────────────────────┘   │
├─────────────────────────────────────────────────────────────────┤
│              Apple II Video Overlay Card                         │
│         Slot-based hardware in slots 1-7                         │
└─────────────────────────────────────────────────────────────────┘
```

## Data Structures

### Tool State Storage

The Video Overlay Tool uses the Work Area Pointer (WAP) to store:
- Slot number (bits 0-7)
- TMO flag (bit 8): Text Mono Overlay mode
- Active flag (bit 15): Tool started

```
WAP Format (16 bits):
┌─────────────────────────────────────────────────────────────────┐
│ Bit  │ Name        │ Description                                │
├──────┼─────────────┼────────────────────────────────────────────┤
│ 0-7  │ Slot        │ Card slot number (1-7)                     │
│ 8    │ TMO Flag    │ Text Mono Overlay enabled                  │
│ 9-14 │ Reserved    │ Reserved for future use                    │
│ 15   │ Active      │ Tool is started                            │
└─────────────────────────────────────────────────────────────────┘
```

### Feature Selectors

| Value | Name | Description |
|-------|------|-------------|
| 1 | VideoOverlay | Video overlay capability |
| 2 | FrameGrabber | Frame grabber capability |
| 3 | InVStandards | Input video standards supported |
| 4 | OutVStandards | Output video standards supported |
| 5 | KeyDissLevels | Key dissolve levels (8) |
| 6 | NKeyDissLevels | Non-key dissolve levels (8) |
| 7 | AdjSideEffect | Adjustment has side effects |
| 8 | KeyColorBits | Key color bit depth (4) |
| 9 | InHueAdj | Input hue adjustment available |
| 10 | InSatAdj | Input saturation adjustment |
| 11 | InContrastAdj | Input contrast adjustment |
| 12 | InBrightAdj | Input brightness adjustment |
| 13 | OutSetup | Output setup level control |
| 14 | OutChromaFltr | Output chroma filter |
| 15 | OutExtBlank | External blanking control |
| 16 | KeyEnhDiss | Enhanced key dissolve |
| 17 | LineInterrupts | Line interrupt support |
| 18 | GGBus | Graphics generator bus control |
| 19 | DualOut | Dual output support |
| 20 | TextMonoOver | Text/mono overlay mode |

### Video Standards

| Value | Name | Description |
|-------|------|-------------|
| 1 | NTSC | NTSC composite video |
| 2 | PAL | PAL composite video |
| 4 | SECAM | SECAM (not supported) |
| 8 | SNTSC | S-Video NTSC |
| 16 | SPAL | S-Video PAL |
| 32 | SSECAM | S-Video SECAM |
| 64 | RGB60 | RGB 60Hz |
| 128 | RGB50 | RGB 50Hz |

### Status Selectors

| Value | Name | Description |
|-------|------|-------------|
| 50 | Genlock | Genlock enable/disable |
| 51 | VideoDetect | External video detected |
| 52 | Genlocked | Currently genlocked |

### Adjustment Functions

| Value | Name | Description |
|-------|------|-------------|
| 80 | AdjInc | Increment adjustment |
| 81 | AdjDec | Decrement adjustment |
| 82 | AdjSave | Save adjustment to XICOR |

### Keyer Selectors

| Value | Name | Description |
|-------|------|-------------|
| 100 | KColorEnable | Key color enable |

### Graphics Generator Selectors

| Value | Name | Description |
|-------|------|-------------|
| 130 | VerticalBlank | Vertical blank status |
| 200 | MainPageLin | Main page linearization |
| 201 | RAMPageSel | RAM page select (Aux/Main/Interlace) |
| 202 | VBLInterrupt | VBL interrupt enable |
| 203 | InterlaceMode | Interlace mode |
| 204 | ClearVBLInt | Clear VBL interrupt |
| 205 | ClearLineInt | Clear line interrupt |
| 206 | DisplayField | Current display field |
| 207 | VBLIntRequest | VBL interrupt pending |
| 208 | LineIntRequest | Line interrupt pending |

### RAM Page Select Values

| Value | Name | Description |
|-------|------|-------------|
| 0 | Aux | Auxiliary memory page |
| 16 | Main | Main memory page |
| 48 | Interlace | Interlaced mode |

## Entry Points

### Tool Call Table

| Number | Function | Description |
|--------|----------|-------------|
| $0121 | VDBootInit | Initialize at boot |
| $0221 | VDStartup | Start Video Overlay tool |
| $0321 | VDShutDown | Shut down Video Overlay tool |
| $0421 | VDVersion | Return version number |
| $0521 | VDReset | Reset Video Overlay state |
| $0621 | VDStatus | Return status |
| $0721 | Reserved | Not implemented |
| $0821 | Reserved | Not implemented |
| $0921 | VDInStatus | Get input status |
| $0A21 | VDInSetStd | Set input video standard |
| $0B21 | VDInGetStd | Get input video standard |
| $0C21 | VDInConvAdj | Input converter adjustment |
| $0D21 | VDKeyControl | Keyer control |
| $0E21 | VDKeyStatus | Keyer status |
| $0F21 | VDKeySetKCol | Set key color |
| $1021 | VDKeyGetKRCol | Get key red component |
| $1121 | VDKeyGetKGCol | Get key green component |
| $1221 | VDKeyGetKBCol | Get key blue component |
| $1321 | VDKeySetKDiss | Set key dissolve level |
| $1421 | VDKeyGetKDiss | Get key dissolve level |
| $1521 | VDKeySetNKDiss | Set non-key dissolve level |
| $1621 | VDKeyGetNKDiss | Get non-key dissolve level |
| $1721 | VDOutSetStd | Set output video standard |
| $1821 | VDOutGetStd | Get output video standard |
| $1921 | VDOutControl | Output control |
| $1A21 | VDOutStatus | Output status |
| $1B21 | VDGetFeatures | Get feature capabilities |
| $1C21 | VDInControl | Input control |
| $1D21 | VDGGControl | Graphics generator control |
| $1E21 | VDGGStatus | Graphics generator status |

## Function Reference

### Lifecycle Functions

#### VDBootInit ($0121)
```
VDBootInit()

Inputs:  None
Outputs: A = 0 (no error)
         Carry clear

Initializes the WAP to zero at boot time.
```

#### VDStartup ($0221)
```
VDStartup(programId)

Inputs:  programId - Word: Program ID (not used)
Outputs: A = error code
         Carry set if error

Errors:  NoVideoDevice ($2110) - No video overlay card found
         AlreadyStarted ($2111) - Tool already started

Starts the Video Overlay Tool. Searches slots 1-7 for the
Video Overlay Card by timing the VBL status bit. Uses the
Message Center to cache card location between sessions.
```

#### VDShutDown ($0321)
```
VDShutDown()

Inputs:  None
Outputs: A = 0 (no error)
         Carry clear

Shuts down the Video Overlay Tool and updates the Message
Center with the current state.
```

#### VDVersion ($0421)
```
VDVersion(): version

Inputs:  None
Outputs: A = version number ($0103)

Returns the Video Overlay Tool version number.
```

#### VDStatus ($0621)
```
VDStatus(): status

Inputs:  None
Outputs: A = status ($0001 if active, $0000 if inactive)

Returns whether the Video Overlay Tool is currently started.
```

### Feature Query

#### VDGetFeatures ($1B21)
```
VDGetFeatures(selector): feature

Inputs:  selector - Word: Feature selector (1-20)
Outputs: A = feature value
         Carry set if invalid selector

Returns capability information for the specified feature.
```

### Input Control

#### VDInControl ($1C21)
```
VDInControl(selector, value)

Inputs:  selector - Word: Control selector (Genlock)
         value    - Word: Control value (0=disable, 1=enable)
Outputs: A = error code
         Carry set if error

Controls input settings. Currently only Genlock is supported.
```

#### VDInStatus ($0921)
```
VDInStatus(selector): status

Inputs:  selector - Word: Status selector
Outputs: A = status value
         Carry set if error

Selectors:
- Genlock (50): Returns genlock enable state
- VideoDetect (51): Returns external video presence
- Genlocked (52): Returns current genlock state
```

#### VDInSetStd ($0A21)
```
VDInSetStd(standard)

Inputs:  standard - Word: Video standard (NTSC or PAL)
Outputs: A = error code
         Carry set if standard doesn't match hardware

Sets the input video standard. Must match the detected
hardware standard (NTSC or PAL based on language switch).
```

#### VDInGetStd ($0B21)
```
VDInGetStd(): standard

Inputs:  None
Outputs: A = current video standard (NTSC or PAL)

Returns the current input video standard.
```

#### VDInConvAdj ($0C21)
```
VDInConvAdj(selector, function)

Inputs:  selector - Word: Adjustment selector (InHueAdj or InSatAdj)
         function - Word: Adjustment function (AdjInc/AdjDec/AdjSave)
Outputs: A = error code
         Carry set if error

Adjusts input video converter settings using the XICOR
digital potentiometer. Changes are saved to non-volatile
memory with AdjSave.
```

### Keyer Control

#### VDKeyControl ($0D21)
```
VDKeyControl(selector, value)

Inputs:  selector - Word: Control selector
         value    - Word: Control value (0=disable, 1=enable)
Outputs: A = error code
         Carry set if error

Selectors:
- KColorEnable (100): Enable/disable key color
- KeyEnhDiss (16): Enable/disable enhanced dissolve
```

#### VDKeyStatus ($0E21)
```
VDKeyStatus(selector): status

Inputs:  selector - Word: Status selector
Outputs: A = status value
         Carry set if error

Returns keyer status for the specified selector.
```

#### VDKeySetKCol ($0F21)
```
VDKeySetKCol(red, green, blue)

Inputs:  red   - Word: Red component (0-$F000)
         green - Word: Green component (0-$F000)
         blue  - Word: Blue component (0-$F000)
Outputs: A = error code
         Carry set if error

Sets the key color for chromakey operations. Values are
4-bit precision, with high nibble of high byte used.
```

#### VDKeyGetKRCol/VDKeyGetKGCol/VDKeyGetKBCol ($1021/$1121/$1221)
```
VDKeyGetK[R|G|B]Col(): value

Inputs:  None
Outputs: A = color component value (0-$F000)

Returns the red, green, or blue component of the key color.
```

#### VDKeySetKDiss ($1321)
```
VDKeySetKDiss(dissolve)

Inputs:  dissolve - Word: Dissolve level (0-65535)
Outputs: A = error code
         Carry set if error

Sets the key color dissolve level. Value is quantized to
8 discrete levels:
- 0: 0
- 1: 5462
- 2: 16384
- 3-4: 27308
- 5: 38230
- 6: 49152
- 7: 65535
```

#### VDKeyGetKDiss ($1421)
```
VDKeyGetKDiss(): dissolve

Inputs:  None
Outputs: A = dissolve level (0-65535)

Returns the current key color dissolve level.
```

#### VDKeySetNKDiss/VDKeyGetNKDiss ($1521/$1621)

Same as key dissolve functions but for non-key colors.

### Output Control

#### VDOutSetStd ($1721)
```
VDOutSetStd(standard)

Inputs:  standard - Word: Video standard (NTSC or PAL)
Outputs: A = error code
         Carry set if standard doesn't match hardware

Sets the output video standard.
```

#### VDOutGetStd ($1821)
```
VDOutGetStd(): standard

Inputs:  None
Outputs: A = current video standard

Returns the current output video standard.
```

#### VDOutControl ($1921)
```
VDOutControl(selector, value)

Inputs:  selector - Word: Control selector
         value    - Word: Control value
Outputs: A = error code
         Carry set if error

Selectors:
- TextMonoOver (20): Text mono overlay mode
- OutChromaFltr (14): Output chroma filter
- OutSetup (13): Output setup level
- OutExtBlank (15): External blanking source
```

#### VDOutStatus ($1A21)
```
VDOutStatus(selector): status

Inputs:  selector - Word: Status selector
Outputs: A = status value
         Carry set if error

Returns output status for the specified selector.
```

### Graphics Generator Control

#### VDGGControl ($1D21)
```
VDGGControl(selector, value)

Inputs:  selector - Word: Control selector
         value    - Word: Control value
Outputs: A = error code
         Carry set if error

Selectors:
- MainPageLin (200): Main page linearization
- RAMPageSel (201): RAM page select (Aux/Main/Interlace)
- VBLInterrupt (202): VBL interrupt enable
- InterlaceMode (203): Interlace mode
- ClearVBLInt (204): Clear VBL interrupt
- ClearLineInt (205): Clear line interrupt
- LineInterrupts (17): Line interrupt enable
- GGBus (18): Graphics generator bus control
```

#### VDGGStatus ($1E21)
```
VDGGStatus(selector): status

Inputs:  selector - Word: Status selector
Outputs: A = status value
         Carry set if error

Returns graphics generator status for the specified selector.
Additional selectors:
- DisplayField (206): Current display field (0 or 1)
- VBLIntRequest (207): VBL interrupt pending
- LineIntRequest (208): Line interrupt pending
```

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $2110 | NoVideoDevice | No video overlay card found |
| $2111 | AlreadyStarted | Tool already started |
| $2112 | InvalidSelect | Invalid selector value |
| $2113 | InvalidParam | Invalid parameter |

## Implementation Notes

### Card Detection

The tool uses a sophisticated timing-based detection algorithm:
1. Monitors bit 2 of the status register at $C0n0
2. Measures the 0-to-1 transition timing
3. A valid card shows timing between $42-$55 loops
4. Must pass 10 consecutive timing tests
5. Detection requires ~1/6 second with interrupts disabled

### NTSC/PAL Detection

The video standard is determined from the language selection
soft switch at $C02B:
- Bit 4 = 0: NTSC
- Bit 4 = 1: PAL

### Message Center Usage

The tool uses Message Center (message #36) to cache:
- Card slot location
- Active state
- TMO flag

This avoids the slow detection process on subsequent startups.

### Register Map

The Video Overlay Card uses I/O space at $C0n0-$C0n7:

| Address | Read | Write |
|---------|------|-------|
| $C0n0 | Status (VBL, video detect) | Clear VBL interrupt |
| $C0n1 | Graphics control | Graphics control |
| $C0n3 | Dissolve levels | Dissolve levels |
| $C0n4 | Key color B/G | Key color B/G |
| $C0n5 | Key color R/flags | Key color R/flags |
| $C0n6 | - | XICOR adjustment |

### Text Mono Overlay Mode

TMO mode requires a specific initialization sequence:
1. Wait for vertical interval
2. Clear page 0, set page 1
3. Toggle luma prefilter OFF then ON
4. Clear page 1

This ensures clean switching between graphics and video.

## Version History

| Version | Date | Changes |
|---------|------|---------|
| 1.0d5 | July 1988 | Initial development |
| 1.0b1 | Feb 1989 | Presence test rewrite |
| 1.1f1 | April 1989 | Reentrancy, message passing |
| 1.2b1 | Aug 1989 | PAL support |
| $0103 | Feb 1992 | System 6.0.1 final |

## See Also

- QuickDraw ($04) - Graphics rendering
- Animation Toolkit ($25) - Sprite animation

---
*Video Overlay Tool Documentation*
