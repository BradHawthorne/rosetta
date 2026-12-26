# Animation Documentation (Tool #37/$25)

| Property | Value |
|----------|-------|
| Component | Animation Documentation (Tool #37/$25) |
| Tool Number | $25 (37) |
| Location | Banks $FD-$FE (Toolbox) |
| ROM Versions | 1.0 |
| Source Files | `GSToolbox/Animation/` |


Source: `GSToolbox/Animation/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 1.0
Tool Number: $25 (37)

## Overview

The Animation Tool Set provides sprite and animation capabilities for Apple IIGS game development. Created by "Two Guys and a Cabbage Software", it handles character animation, collision detection, scrolling backgrounds, and game state management.

### Key Features

1. **Sprite animation** - Multi-frame character animation
2. **Collision detection** - Stage and actor collision
3. **Background scrolling** - Tile-based map display
4. **Script system** - Animation scripting language
5. **Monster handling** - Game enemy management

## Character System

### Animation Record

```
Each character has:
  - Position (X, Y)
  - Velocity (DX, DY)
  - Animation phase range
  - Direction (8-way)
  - Speed
  - Frame/mask tables
  - Collision info
```

### Direction System

```
8-way directions:
     1 (N)
   8   2 (NE)
  7     3 (E)
   6   4 (SE)
     5 (S)

Direction 9 = Fading out
```

### Collision Detection

```
Collision Flags:
  $8000 = Stage collision (background)
  $4000 = Actor collision (other sprite)

Detected per-frame during animation.
```

## Sector System

### Sector Data

```
Each sector contains:
  - 10x10 terrain grid (100 bytes)
  - Monster information
  - Exit destinations (N/S/E/W)
  - Color scheme
  - Custom data area
```

### Sector Events

```
Event Codes:
  SSectInit         - Initialize sector
  SSpecShutDown     - Shutdown sector
  SSectCheckForMons - Check monsters
  SSectSpedHit      - Player hit
  SSectShotHit      - Shot hit
  SSectMonsDead     - Monster died
  SSectIdle         - Idle processing
```

## Monster System

### Monster Record

```
Monster definition includes:
  - Name (up to 80 chars)
  - Type and level
  - Movement method
  - Hit points
  - Damage values
  - Treasure drop info
  - Speed and flags
```

### Movement Methods

```
Movement Types:
  0 = Walking (ground)
  1 = Flying (air)
  2 = Swimming (water)
```

## Script System

```
Script Commands:
  ScriptEnd   - End of script
  GotoItem    - Jump to item
  MoveRel     - Relative movement
  MoveAbs     - Absolute movement
  SetVariable - Set value
  IncVariable - Increment
  DecVariable - Decrement
  IfVariable  - Conditional
  KillChar    - Remove character
```

## Source Files

| File | Description |
|------|-------------|
| anim.equates | Game equates |
| anim.globals | Global variables |
| Glib.aii | Graphics library |
| ScrollStuff.aii | Scrolling |
| ToolHead.aii | Tool header |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| QuickDraw | Graphics |
| Sound Manager | Sound effects |
| Event Manager | Input |
| Integer Math | Position math |

## References

- GSToolbox/Animation/
- Apple IIGS Toolbox Reference Volume 3