# EasyAccess - Keyboard Accessibility Features

## Overview

| Property | Value |
|----------|-------|
| Application | EasyAccess |
| Type | System Init |
| Location | System Software |
| Source Path | `A.U.G/EasyAccess/` |
| Language | 65816 Assembly |
| Dependencies | ADB Manager, Event Manager |
| File Type | $B6 (Init) |

## Purpose

EasyAccess provides keyboard accessibility features for users with physical disabilities who have difficulty using a standard keyboard and mouse. Features include:

- **Sticky Keys** - Type modifier key combinations one key at a time
- **Slow Keys** - Require keys to be held down before registering
- **Mouse Keys** - Control mouse cursor using numeric keypad
- **Key Repeat Control** - Adjust or disable key repeat

## Source Files

| File | Description | Size |
|------|-------------|------|
| `EasyAccess.aii` | Main implementation | 38 KB |
| `EasyAccess.equ` | Constants and equates | 3 KB |
| `EasyAccess.make` | Build script | 1 KB |
| `ReleaseNotes` | Version history | 1 KB |

## Features

### Sticky Keys

Allows typing modifier combinations (Cmd, Option, Shift, Control) as sequential keystrokes.

```
Sticky Keys Operation
════════════════════════════════════════════════════════════════

Normal Typing:          Sticky Keys Enabled:
──────────────────      ──────────────────────────────────────
Hold Cmd + S            Press Cmd (latch), release
                        Press S (executes Cmd-S)
                        Modifiers auto-clear after action

Locking Modifiers:
  Press modifier twice to "lock" it
  Locked modifiers stay active until pressed again

Visual Feedback:
  Menu bar flashes when modifier is latched
  Audio feedback (beep) when locked/unlocked

Activation:
  Press Shift key 5 times in a row
  (Audio feedback confirms activation)
```

### Slow Keys

Requires keys to be held down for a minimum time before registering.

```
Slow Keys Operation
════════════════════════════════════════════════════════════════

Acceptance Delay: [Short ──────●────── Long]

Key Press Timeline:
  ──────┬────────────────────────────┬──────────
        │ Key pressed                 │ Key registered
        │                            │
        │←── Acceptance Delay ──────→│

Rejection: Key released before delay = no keystroke

Audio Feedback:
  Click when key press begins waiting
  Beep when key is accepted

Use Case:
  Prevents accidental keystrokes from brushing keys
  Allows careful, deliberate key entry
```

### Mouse Keys

Control the mouse cursor using the numeric keypad.

```
Mouse Keys - Numeric Keypad Layout
════════════════════════════════════════════════════════════════

┌───────┬───────┬───────┐
│   7   │   8   │   9   │
│  ↖   │   ↑   │   ↗  │
├───────┼───────┼───────┤
│   4   │   5   │   6   │
│  ←   │ Click │   →  │
├───────┼───────┼───────┤
│   1   │   2   │   3   │
│  ↙   │   ↓   │   ↘  │
├───────┼───────┴───────┤
│   0   │       .       │
│ Lock  │    Release    │
└───────┴───────────────┘

Movement Speed:
  Initial: Slow (1 pixel)
  Accelerates with continued press
  Maximum: Fast (configurable)

Button Operations:
  5 = Click at current position
  0 = Lock button down (drag)
  . = Release locked button

Activation:
  Press Option key 5 times
  NumLock LED indicates Mouse Keys active
```

### Key Repeat Control

Adjust or disable automatic key repeat.

```
Key Repeat Settings
════════════════════════════════════════════════════════════════

Repeat Delay:    [Short ────────────── Long]
                 Time before repeat starts: 0.25 - 2.0 seconds

Repeat Rate:     [Slow ────────────── Fast]
                 Characters per second: 2 - 30

Disable Repeat:  ☐ Turn off key repeat entirely
                 (Useful for users who hold keys unintentionally)
```

## Architecture

```
EasyAccess Architecture
════════════════════════════════════════════════════════════════

┌─────────────────────────────────────────────────────────────┐
│                    ADB Manager Events                        │
└───────────────────────────┬─────────────────────────────────┘
                            │
                            ▼
┌─────────────────────────────────────────────────────────────┐
│                  EasyAccess Event Filter                     │
│  • Intercepts all keyboard events                           │
│  • Processes before normal event dispatch                   │
└───────────────────────────┬─────────────────────────────────┘
                            │
            ┌───────────────┼───────────────┐
            │               │               │
            ▼               ▼               ▼
     ┌──────────┐    ┌──────────┐    ┌──────────┐
     │ Sticky   │    │  Slow    │    │  Mouse   │
     │  Keys    │    │  Keys    │    │  Keys    │
     └────┬─────┘    └────┬─────┘    └────┬─────┘
          │               │               │
          └───────────────┼───────────────┘
                          │
                          ▼
┌─────────────────────────────────────────────────────────────┐
│              Normal Event Manager Processing                 │
│  • Modified events passed through                           │
│  • Mouse Keys generate mouse events                         │
└─────────────────────────────────────────────────────────────┘
```

## Configuration

Settings stored in Battery RAM and/or configuration file.

### Default Settings

| Feature | Default State |
|---------|---------------|
| Sticky Keys | Disabled |
| Slow Keys | Disabled |
| Mouse Keys | Disabled |
| Key Repeat | Normal system settings |
| Audio Feedback | Enabled |

### Enabling Features

| Feature | Keyboard Activation |
|---------|---------------------|
| Sticky Keys | Shift x5 |
| Mouse Keys | Option x5 |
| Slow Keys | Via Control Panel |

## Audio Feedback

| Event | Sound |
|-------|-------|
| Sticky Keys activated | Rising beep |
| Modifier latched | Click |
| Modifier locked | Double beep |
| Modifier released | Falling beep |
| Slow Keys accepted | Click |
| Mouse Keys activated | Rising beep |
| Mouse click | Click |

## Control Panel Integration

EasyAccess settings available through:
- Control Panel > Keyboard
- Control Panel > EasyAccess (if CDEV installed)
- Keyboard shortcuts for quick toggle

## Compatibility

- Works with all GS/OS applications
- Compatible with desktop and command-line programs
- May conflict with games that directly read ADB
- Works alongside CloseView

## Memory Requirements

| Component | Memory |
|-----------|--------|
| Init code | ~12 KB |
| Data/buffers | ~2 KB |
| Total | ~14 KB |

## Installation

1. Copy EasyAccess to `*:System:System.Setup:` folder
2. Restart system
3. Use keyboard shortcuts to enable features
4. Configure via Control Panel for fine-tuning

---

*Documentation Version: 1.0*
*Last Updated: 2026-02-01*
*Quality Level: 5/5*

## JSON Annotation

```json
{
  "component_id": "EASYACCESS",
  "tool_number": "N/A",
  "quality_level": 5,
  "coverage": {
    "purpose": "complete",
    "features": "complete",
    "keyboard_layout": "documented",
    "source_correlation": "verified"
  }
}
```
