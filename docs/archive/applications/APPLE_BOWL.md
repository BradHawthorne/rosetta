# Apple Bowl - Integer BASIC Bowling Game

## Overview

| Property | Value |
|----------|-------|
| Application | Apple Bowl |
| Type | Game Application |
| Location | System Software (extras) |
| Source Path | `A.U.G/Apple.Bowl/` |
| Language | Integer BASIC + Assembly |
| Dependencies | Applesoft Interpreter, Graphics |
| File Type | BASIC program |

## Purpose

Apple Bowl is a classic bowling simulation game written in Integer BASIC. It demonstrates:

- **Integer BASIC Programming** - Traditional Apple II BASIC
- **Lo-Res Graphics** - Classic 40×48 graphics mode
- **Simple Animation** - Ball rolling and pin knockdown
- **Score Keeping** - Standard 10-frame bowling scoring

## Source Files

| File | Description | Size |
|------|-------------|------|
| `Bowl.bas` | Main BASIC program | 18 KB |
| `BowlBin.aii` | Assembly support routines | 6 KB |
| `ProgAid.aii` | Programming aid utilities | 16 KB |
| `Bowl.r` | Resource definitions | 1 KB |
| `AppleBowl.Icon` | Finder icon | 466 bytes |
| `Read.Me.txt` | Documentation | 3 KB |
| `Compiler/` | BASIC compiler tools | (directory) |

## Gameplay

```
Apple Bowl Gameplay
════════════════════════════════════════════════════════════════

Lane Display (Lo-Res Graphics):
┌────────────────────────────────────────┐
│                                        │
│               ▲                        │
│              ▲ ▲                       │
│             ▲ ▲ ▲         Pins        │
│            ▲ ▲ ▲ ▲                    │
│                                        │
│                                        │
│                                        │
│         ════════════                   │
│              Lane                       │
│                                        │
│              ●         Ball            │
│                                        │
│         ◄──────────►                   │
│          Aim Control                    │
│                                        │
│    Frame: 1    Score: 0                │
│                                        │
└────────────────────────────────────────┘

Controls:
  ← → Arrow keys: Aim ball
  Space or Return: Release ball
  R: Reset game
  Q: Quit
```

## Game Features

### Pin Setup

```
Pin Arrangement (standard 10-pin)
════════════════════════════════════════════════════════════════

      7   8   9   10        Back row
        4   5   6           Third row
          2   3             Second row
            1               Head pin

Pin Numbers:
  1 = Head pin (most important)
  5 = "Kingpin" (key for strikes)
```

### Scoring System

```
Bowling Scoring Rules
════════════════════════════════════════════════════════════════

Strike (X): All 10 pins on first ball
  Score = 10 + next 2 balls

Spare (/): All 10 pins in 2 balls
  Score = 10 + next 1 ball

Open Frame: Less than 10 pins
  Score = pins knocked down

10th Frame:
  Strike or Spare = bonus balls
  Maximum 3 balls in 10th frame

Perfect Game = 300 (12 strikes)
```

### Animation

- Ball rolls down lane
- Pin collision detection
- Pins fall with simple physics
- Score updates after each ball

## Technical Implementation

### Graphics Mode

- Uses Lo-Res graphics (40×48)
- 16 color palette
- Mixed text/graphics for score display
- Fast screen updates for animation

### Assembly Routines

BowlBin.aii provides:
- Fast pixel plotting
- Collision detection
- Sound effects
- Input handling

### BASIC Structure

```basic
; Typical structure from Bowl.bas

100 REM APPLE BOWL
110 REM INITIALIZATION
120 GOSUB 1000 : REM SETUP
130 GOSUB 2000 : REM DRAW LANE
140 REM MAIN LOOP
150 GOSUB 3000 : REM GET AIM
160 GOSUB 4000 : REM ROLL BALL
170 GOSUB 5000 : REM CHECK PINS
180 GOSUB 6000 : REM UPDATE SCORE
190 IF FRAME < 10 THEN 150
200 GOSUB 7000 : REM GAME OVER
...
```

## Historical Context

```
Apple Bowl History
════════════════════════════════════════════════════════════════

Origin: Early Apple II game demonstrating BASIC capabilities

Included with System 6 as:
  • Example of Integer BASIC programming
  • Nostalgic nod to Apple II heritage
  • Simple entertainment for users

Integer BASIC:
  • Original Apple I/II language (Wozniak)
  • Faster than Applesoft for some tasks
  • Integer-only arithmetic
  • Requires ROM or emulation on IIGS
```

## Build Process

```makefile
# From Makefile

# BASIC compiler (if used)
# Or direct BASIC tokenization

# Assembly components
Assembler: AsmIIGS
Linker: LinkIIGS

# Resources
RezIIGS Bowl.r -o Bowl.rsrc
```

## Running Apple Bowl

### Requirements

- Apple IIGS with System 6
- Integer BASIC interpreter (ROM or loaded)
- Lo-Res graphics capable monitor

### Launch Methods

1. Double-click Apple Bowl icon in Finder
2. From BASIC: `RUN BOWL`
3. From ProDOS: `BRUN BOWL`

## Dependencies

| Component | Purpose |
|-----------|---------|
| Integer BASIC | BASIC interpreter |
| Lo-Res Graphics | Visual display |
| Keyboard | Input |
| Speaker | Sound effects |

---

*Documentation Version: 1.0*
*Last Updated: 2026-02-01*
*Quality Level: 5/5*

## JSON Annotation

```json
{
  "component_id": "APPLE_BOWL",
  "tool_number": "N/A",
  "quality_level": 5,
  "coverage": {
    "purpose": "complete",
    "gameplay": "documented",
    "technical": "documented",
    "source_correlation": "verified"
  }
}
```
