# Animation Toolkit ($25)

## Overview

| Property | Value |
|----------|-------|
| Tool Number | $25 (37 decimal) |
| Tool Name | Animation Toolkit |
| Version | $8100 |
| Introduced | System 5.0.3 |
| Memory | Loadable Tool |
| Source | `GSToolbox/Animation/` |

## Purpose

The Animation Toolkit provides sprite-based animation capabilities for game development on the Apple IIGS. It manages character animation, scene rendering, background handling, and timing for smooth frame-rate controlled animation. The toolkit was developed by Jim Mensch at Apple and originated from "Two Guys and a Cabbage Software."

## Historical Context

The Animation Toolkit was developed for creating action games on the Apple IIGS. It leverages the Super Hi-Res graphics mode and provides efficient sprite blitting with mask support. The toolkit was used internally at Apple and later released as part of the System 5.0.3 toolbox.

Key features:
- Sprite animation with directional phases
- Background layer management
- Frame-rate controlled timing ("Tock Tasks")
- Script-driven character animation
- Collision detection support
- Multi-bank sprite storage

## Architecture

```
┌─────────────────────────────────────────────────────────────────┐
│                      Game Application                            │
│     StartScene() / StartChar() / MoveChar() / RunAnimScripts()  │
├─────────────────────────────────────────────────────────────────┤
│                  Animation Toolkit ($25)                         │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                 Scene Management                          │   │
│  │  Background port • Refresh • Shadow control               │   │
│  └──────────────────────────────────────────────────────────┘   │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                Character Animation                        │   │
│  │  Sprite loading • Phase control • Movement               │   │
│  │  Direction handling • Script execution                   │   │
│  └──────────────────────────────────────────────────────────┘   │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                  Frame Timing                             │   │
│  │  Tock tasks • Frame timer • Idle processing              │   │
│  └──────────────────────────────────────────────────────────┘   │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                 Reblit Engine                             │   │
│  │  Mask blitting • Address tables • Fast draw              │   │
│  └──────────────────────────────────────────────────────────┘   │
├─────────────────────────────────────────────────────────────────┤
│           QuickDraw ($04)        Memory Manager ($02)            │
└─────────────────────────────────────────────────────────────────┘
```

## Data Structures

### Animation Record

Each animated character uses an animation record:

```
AnimRecordTemplate:
┌─────────────────────────────────────────────────────────────────┐
│ Offset │ Size │ Name         │ Description                     │
├────────┼──────┼──────────────┼─────────────────────────────────┤
│ +$00   │  2   │ XPosOff      │ X position offset               │
│ +$02   │  2   │ YPosOff      │ Y position offset               │
│ +$04   │  2   │ CurPOff      │ Current phase offset            │
│ +$06   │  2   │ MinPOff      │ Minimum phase offset            │
│ +$08   │  2   │ MaxPOff      │ Maximum phase offset            │
│ +$0A   │  2   │ DXOff        │ Delta X offset                  │
│ +$0C   │  2   │ DYOff        │ Delta Y offset                  │
│ +$0E   │  2   │ IterOff      │ Iteration count offset          │
│ +$10   │  2   │ CursOff      │ Cursor offset                   │
│ +$12   │  2   │ XCenter      │ X center point                  │
│ +$14   │  2   │ YCenter      │ Y center point                  │
│ +$16   │  2   │ HeightOff    │ Sprite height offset            │
│ +$18   │  2   │ WidthOff     │ Sprite width offset             │
│ +$1A   │  4   │ FTabOff      │ Frame table pointer             │
│ +$1E   │  4   │ MTabOff      │ Mask table pointer              │
│ +$22   │  4   │ NorthPhase   │ North-facing phase data         │
│ +$26   │  4   │ EastPhase    │ East-facing phase data          │
│ +$2A   │  4   │ SouthPhase   │ South-facing phase data         │
│ +$2E   │  4   │ WestPhase    │ West-facing phase data          │
│ +$32   │  8   │ ShootPhase   │ Shooting phase data (2 longs)   │
│ +$3A   │  2   │ DirOff       │ Direction offset                │
│ +$3C   │  2   │ SpeedOff     │ Speed offset                    │
│ +$3E   │  4   │ CoLInfo      │ Collision info pointer          │
└─────────────────────────────────────────────────────────────────┘
```

### Monster Bitmap Record

Character bitmap data layout:

```
Monster Bitmap Header:
┌─────────────────────────────────────────────────────────────────┐
│ +$0000 │  2   │ NumChars     │ Number of character types       │
│ +$0002 │ var  │ CharIndex    │ Character index table           │
│ +$007A │ var  │ ShotIndex    │ Projectile index table          │
│ +$00F2 │ var  │ ObjIndex     │ Object index table              │
└─────────────────────────────────────────────────────────────────┘

Per-Character Record:
┌─────────────────────────────────────────────────────────────────┐
│ +$00   │  2   │ Height       │ Sprite height                   │
│ +$02   │  2   │ Width        │ Sprite width                    │
│ +$04   │  4   │ Table        │ Frame data table pointer        │
│ +$08   │  4   │ MaskTable    │ Mask data table pointer         │
│ +$0C   │  2   │ EastStart    │ East animation start frame      │
│ +$0E   │  2   │ EastEnd      │ East animation end frame        │
│ +$10   │  2   │ WestStart    │ West animation start frame      │
│ +$12   │  2   │ WestEnd      │ West animation end frame        │
│ +$14   │  2   │ NorthStart   │ North animation start frame     │
│ +$16   │  2   │ NorthEnd     │ North animation end frame       │
│ +$18   │  2   │ SouthStart   │ South animation start frame     │
│ +$1A   │  2   │ SouthEnd     │ South animation end frame       │
│ +$1C   │  2   │ ShootEast    │ Shooting east frame             │
│ +$1E   │  2   │ ShootWest    │ Shooting west frame             │
│ +$20   │  2   │ ShootNorth   │ Shooting north frame            │
│ +$22   │  2   │ ShootSouth   │ Shooting south frame            │
└─────────────────────────────────────────────────────────────────┘
```

### Tock Task Record

Frame-rate timing task:

```
TockTask (14 bytes):
┌─────────────────────────────────────────────────────────────────┐
│ +$00   │  2   │ Count        │ Countdown to firing             │
│ +$02   │  2   │ ID           │ Task ID                         │
│ +$04   │  4   │ Data         │ Reference constant              │
│ +$08   │  4   │ Ptr          │ Jump address                    │
│ +$0C   │  2   │ Spare        │ Reserved                        │
└─────────────────────────────────────────────────────────────────┘
```

### Kill Rectangle Record

Area for refresh/collision:

```
KillRectRecord (8 bytes):
┌─────────────────────────────────────────────────────────────────┐
│ +$00   │  2   │ xPosition    │ Left edge                       │
│ +$02   │  2   │ yPosition    │ Top edge                        │
│ +$04   │  2   │ width        │ Rectangle width                 │
│ +$06   │  2   │ height       │ Rectangle height                │
└─────────────────────────────────────────────────────────────────┘
```

### Directional Equates

| Value | Direction |
|-------|-----------|
| 1 | North |
| 2 | North-East |
| 3 | East |
| 4 | South-East |
| 5 | South |
| 6 | South-West |
| 7 | West |
| 8 | North-West |

## Entry Points

### Tool Call Table

| Number | Function | Description |
|--------|----------|-------------|
| $0125 | AnimBootInit | Initialize at boot |
| $0225 | AnimAppInit | Start Animation Toolkit |
| $0325 | AnimTerminate | Shut down toolkit |
| $0425 | AnimVersion | Return version number |
| $0525 | AnimReset | Reset (not supported) |
| $0625 | AnimStatus | Return status |
| $0725 | Reserved | - |
| $0825 | AnimIdleDebug | Debug idle processing |
| $0925 | StartScene | Initialize animation scene |
| $0A25 | StopScene | Stop animation scene |
| $0B25 | StartFrameTimer | Start frame timing |
| $0C25 | StopFrameTimer | Stop frame timing |
| $0D25 | SetBackGndPort | Set background port |
| $0E25 | RefreshBack | Refresh background |
| $0F25 | StartChar | Start character animation |
| $1025 | MoveChar | Move animated character |
| $1125 | GetCharRecPtr | Get character record |
| $1225 | KillChar | Remove character |
| $1325 | LoadActor | Load character data |
| $1425 | SetCharScript | Set animation script |
| $1525 | RunAnimScripts | Execute animation scripts |
| $1625 | FillAddressTbl | Fill address table |
| $1725 | CreateReblitCode | Create reblit routine |
| $1825 | StartTockTask | Start timed task |
| $1925 | FireTockTask | Fire timed task |

## Function Reference

### Lifecycle Functions

#### AnimBootInit ($0125)
```
AnimBootInit()

Inputs:  None
Outputs: A = 0 (no error)
         Carry clear

Initializes Animation Toolkit at boot time.
```

#### AnimAppInit ($0225)
```
AnimAppInit(memID, directPage, modeFlag, patchTable)

Inputs:  memID      - Word: Memory Manager user ID
         directPage - Word: Direct page address
         modeFlag   - Long: Mode flags
         patchTable - Long: Patch table pointer
Outputs: A = error code
         Carry set if error

Starts the Animation Toolkit with the specified
configuration.
```

#### AnimTerminate ($0325)
```
AnimTerminate()

Inputs:  None
Outputs: A = 0 (no error)
         Carry clear

Shuts down the Animation Toolkit and releases resources.
```

#### AnimVersion ($0425)
```
AnimVersion(): version

Inputs:  None
Outputs: A = version number ($8100)

Returns the Animation Toolkit version number.
```

#### AnimStatus ($0625)
```
AnimStatus(): status

Inputs:  None
Outputs: A = status (non-zero if active)

Returns toolkit activation status.
```

### Scene Management

#### StartScene ($0925)
```
StartScene(scenePtr)

Inputs:  scenePtr - Long: Pointer to scene definition
Outputs: A = error code
         Carry set if error

Initializes an animation scene with background and
character setup.
```

#### StopScene ($0A25)
```
StopScene()

Inputs:  None
Outputs: A = error code
         Carry set if error

Stops the current animation scene.
```

#### SetBackGndPort ($0D25)
```
SetBackGndPort(portPtr)

Inputs:  portPtr - Long: Pointer to background port
Outputs: A = error code
         Carry set if error

Sets the background graphics port for scene rendering.
```

#### RefreshBack ($0E25)
```
RefreshBack(rectPtr)

Inputs:  rectPtr - Long: Pointer to refresh rectangle
Outputs: A = error code
         Carry set if error

Refreshes a portion of the background.
```

### Frame Timing

#### StartFrameTimer ($0B25)
```
StartFrameTimer(rate)

Inputs:  rate - Word: Frame rate (ticks per frame)
Outputs: A = error code
         Carry set if error

Starts the frame timing system at the specified rate.
```

#### StopFrameTimer ($0C25)
```
StopFrameTimer()

Inputs:  None
Outputs: A = error code
         Carry set if error

Stops the frame timing system.
```

#### StartTockTask ($1825)
```
StartTockTask(taskPtr)

Inputs:  taskPtr - Long: Pointer to TockTask record
Outputs: A = error code
         Carry set if error

Registers a timed task to be fired after a countdown.
```

#### FireTockTask ($1925)
```
FireTockTask(taskID)

Inputs:  taskID - Word: Task ID to fire
Outputs: A = error code
         Carry set if error

Manually fires a timed task immediately.
```

### Character Animation

#### LoadActor ($1325)
```
LoadActor(actorNum, dataPtr)

Inputs:  actorNum - Word: Actor/character number
         dataPtr  - Long: Pointer to character data
Outputs: A = error code
         Carry set if error

Loads character sprite and animation data.
```

#### StartChar ($0F25)
```
StartChar(charNum, x, y, direction)

Inputs:  charNum   - Word: Character number
         x         - Word: Initial X position
         y         - Word: Initial Y position
         direction - Word: Initial facing direction
Outputs: A = error code
         Carry set if error

Starts a character animation at the specified position.
```

#### MoveChar ($1025)
```
MoveChar(charNum, dx, dy)

Inputs:  charNum - Word: Character number
         dx      - Word: Delta X movement
         dy      - Word: Delta Y movement
Outputs: A = error code
         Carry set if error

Moves an animated character by the specified amount.
```

#### KillChar ($1225)
```
KillChar(charNum)

Inputs:  charNum - Word: Character number
Outputs: A = error code
         Carry set if error

Removes a character from the animation scene.
```

#### GetCharRecPtr ($1125)
```
GetCharRecPtr(charNum): recordPtr

Inputs:  charNum - Word: Character number
Outputs: A/X = pointer to character record
         Carry set if error

Returns a pointer to the character's animation record.
```

### Script Control

#### SetCharScript ($1425)
```
SetCharScript(charNum, scriptPtr)

Inputs:  charNum   - Word: Character number
         scriptPtr - Long: Pointer to script data
Outputs: A = error code
         Carry set if error

Assigns an animation script to a character.
```

#### RunAnimScripts ($1525)
```
RunAnimScripts()

Inputs:  None
Outputs: A = error code
         Carry set if error

Executes all active character animation scripts.
```

### Low-Level Functions

#### FillAddressTbl ($1625)
```
FillAddressTbl(tablePtr, width, height)

Inputs:  tablePtr - Long: Pointer to address table
         width    - Word: Screen width
         height   - Word: Screen height
Outputs: A = error code
         Carry set if error

Fills a scanline address table for fast blitting.
```

#### CreateReblitCode ($1725)
```
CreateReblitCode(codePtr, width, height)

Inputs:  codePtr - Long: Pointer to code buffer
         width   - Word: Sprite width
         height  - Word: Sprite height
Outputs: A = error code
         Carry set if error

Creates optimized reblit code for a sprite size.
```

#### AnimIdleDebug ($0825)
```
AnimIdleDebug()

Inputs:  None
Outputs: A = debug information

Debug-mode idle processing routine.
```

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $2500 | NoError | No error |
| $2501 | NotSupportedCall | Function not supported |
| $2502 | NotStarted | Toolkit not started |
| $2503 | BadParameter | Invalid parameter |

## Implementation Notes

### Memory Banks

The Animation Toolkit uses multiple RAM banks:
- **Bank $01**: Draw buffer (shadowed screen)
- **Bank $E1**: Visible screen
- **Banks $03-$08**: Sprite data storage

### Shadow Register Control

The toolkit manages Super Hi-Res shadowing via SHDWREG ($C035):
- Shadow ON: AND #$F7 (enable shadowing)
- Shadow OFF: ORA #$08 (disable shadowing)

### Sprite Blitting

Sprites are drawn using masked blitting:
1. Load sprite data from frame table
2. Apply mask from mask table
3. Combine with background
4. Write to draw buffer

### Frame Rate Control

The "Tock Task" system provides frame-rate independent timing:
1. Tasks are registered with countdown values
2. Each frame, countdowns are decremented
3. When count reaches zero, task fires
4. Tasks can be one-shot or repeating

### Directional Animation

Characters have separate animation phases for each direction:
- North, South, East, West facing
- Shooting animations per direction
- Phase cycling within direction

## Version History

| Version | Date | Changes |
|---------|------|---------|
| $8100 | 1990 | Initial System 5.0.3 release |

## See Also

- QuickDraw ($04) - Graphics primitives
- Sound Manager ($08) - Game audio
- Event Manager ($06) - Input handling

## Source Files

| File | Description |
|------|-------------|
| `ToolHead.aii` | Tool call table, lifecycle |
| `InitSeg.aii` | Initialization routines |
| `Glib.aii` | Graphics library |
| `IOLib.aii` | I/O routines |
| `ScrollStuff.aii` | Scrolling support |
| `ToolYank.aii` | Sprite blitting ("yanking") |
| `anim.equates` | Constants and equates |
| `anim.globals` | Global data structures |
| `anim.macros` | Assembly macros |

---
*Last Updated: 2026-02-01*
*Animation Toolkit Documentation*
