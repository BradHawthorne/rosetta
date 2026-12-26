# VideoKeyboard - Video Overlay On-Screen Keyboard

## Overview

| Property | Value |
|----------|-------|
| Application | VideoKeyboard |
| Type | Video Overlay Application |
| Location | System Software (video tools) |
| Source Path | `A.U.G/VideoKeyboard/` |
| Language | 65816 Assembly |
| Dependencies | Video Overlay Tool ($21), Event Manager |
| File Type | Application |

## Purpose

VideoKeyboard provides an on-screen keyboard interface for systems with video overlay hardware (Apple Video Overlay Card). Features include:

- **On-Screen Keyboard** - Visual keyboard overlay
- **Mouse Input** - Click keys with mouse
- **Video Titling** - Add text to video signals
- **Character Generation** - Generate text for video mixing

## Source Files

| File | Description | Size |
|------|-------------|------|
| `Main.a` | Application entry point | 10 KB |
| `Key.a` | Keyboard display and handling | 30 KB |
| `Key.equ` | Keyboard equates | 6 KB |
| `KeyData.a` | Keyboard layout data | 19 KB |
| `Window.a` | Window management | 45 KB |
| `Mouse.a` | Mouse handling | 19 KB |
| `MakeFile` | Build configuration | 1 KB |

## Architecture

```
VideoKeyboard Architecture
════════════════════════════════════════════════════════════════

┌─────────────────────────────────────────────────────────────┐
│                   VideoKeyboard Application                  │
├─────────────────────────────────────────────────────────────┤
│  ┌───────────────────────────────────────────────────────┐  │
│  │                    Window Manager                      │  │
│  │  • Keyboard window display                            │  │
│  │  • Text output window                                 │  │
│  └───────────────────────────────────────────────────────┘  │
│                            │                                 │
│  ┌─────────────────────────┴─────────────────────────────┐  │
│  │                   Keyboard Handler                     │  │
│  │  • Key layout management                              │  │
│  │  • Click detection                                    │  │
│  │  • Character generation                               │  │
│  └─────────────────────────────────────────────────────────┘  │
│                            │                                 │
│  ┌─────────────────────────┴─────────────────────────────┐  │
│  │                    Mouse Handler                       │  │
│  │  • Mouse tracking                                     │  │
│  │  • Button detection                                   │  │
│  │  • Key highlighting                                   │  │
│  └─────────────────────────────────────────────────────────┘  │
│                            │                                 │
└────────────────────────────┼────────────────────────────────┘
                             │
                             ▼
                    ┌─────────────────┐
                    │  Video Overlay   │
                    │  Hardware        │
                    └─────────────────┘
```

## User Interface

### On-Screen Keyboard

```
VideoKeyboard Display
════════════════════════════════════════════════════════════════

┌─────────────────────────────────────────────────────────────┐
│                      Video Keyboard                          │
├─────────────────────────────────────────────────────────────┤
│                                                              │
│  Text: [Hello World!                              ]         │
│                                                              │
│  ┌───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───────┐ │
│  │ ` │ 1 │ 2 │ 3 │ 4 │ 5 │ 6 │ 7 │ 8 │ 9 │ 0 │ - │ Delete│ │
│  ├───┴─┬─┴─┬─┴─┬─┴─┬─┴─┬─┴─┬─┴─┬─┴─┬─┴─┬─┴─┬─┴─┬─┴─┬─────┤ │
│  │ Tab │ Q │ W │ E │ R │ T │ Y │ U │ I │ O │ P │ [ │  ]  │ │
│  ├─────┴┬──┴┬──┴┬──┴┬──┴┬──┴┬──┴┬──┴┬──┴┬──┴┬──┴┬──┴─────┤ │
│  │ Caps │ A │ S │ D │ F │ G │ H │ J │ K │ L │ ; │ Return │ │
│  ├──────┴─┬─┴─┬─┴─┬─┴─┬─┴─┬─┴─┬─┴─┬─┴─┬─┴─┬─┴─┬─┴────────┤ │
│  │ Shift  │ Z │ X │ C │ V │ B │ N │ M │ , │ . │  Shift   │ │
│  ├────────┴───┴───┴───┴───┴───┴───┴───┴───┴───┴──────────┤ │
│  │                    Space Bar                           │ │
│  └────────────────────────────────────────────────────────┘ │
│                                                              │
│  [ Clear ]  [ Send ]  [ Font ▼]  [ Size ▼]  [ Close ]      │
│                                                              │
└─────────────────────────────────────────────────────────────┘
```

### Keyboard Layout

Standard QWERTY layout with:
- Letter keys (A-Z)
- Number keys (0-9)
- Punctuation and symbols
- Modifier keys (Shift, Caps Lock)
- Special keys (Tab, Return, Delete, Space)

## Features

### Text Entry

- Click keys to type characters
- Shift for uppercase/symbols
- Caps Lock for continuous uppercase
- Delete to remove characters
- Clear to reset text

### Font Selection

| Option | Description |
|--------|-------------|
| System | Standard system font |
| Geneva | Sans-serif font |
| Times | Serif font |
| Courier | Monospace font |
| Custom | User-installed fonts |

### Size Options

| Size | Use Case |
|------|----------|
| 12pt | Small text |
| 18pt | Standard |
| 24pt | Large |
| 36pt | Headlines |
| 48pt | Titles |

## Video Overlay Integration

### Output Modes

| Mode | Description |
|------|-------------|
| Overlay | Text over video input |
| Key | Chroma key text |
| Background | Solid color behind text |
| Transparent | Text only, no background |

### Positioning

- Drag text to position on screen
- Grid snap option for alignment
- Safe area guidelines for broadcast

## Technical Details

### Key Data Structure

```asm
; Key definition from KeyData.a
KeyRecord:
    dc.w    keyX        ; X position
    dc.w    keyY        ; Y position
    dc.w    keyWidth    ; Key width
    dc.w    keyHeight   ; Key height
    dc.b    keyChar     ; Character code
    dc.b    keyShifted  ; Shifted character
    dc.l    keyLabel    ; Pointer to label string
```

### Mouse Handling

```asm
; From Mouse.a
CheckKeyClick:
    ; Get mouse position
    ; Iterate through key records
    ; Check if point in key rectangle
    ; Highlight key if found
    ; Generate character on click
```

## Build Configuration

```makefile
# From MakeFile
Assembler: AsmIIGS
Linker: LinkIIGS

Objects:
  Main.a.o
  Key.a.o
  KeyData.a.o
  Window.a.o
  Mouse.a.o

Output: VideoKeyboard
Type: $B3 (Application)
```

## Hardware Requirements

- Apple IIGS
- Apple Video Overlay Card
- Video input source (optional)
- Mouse for keyboard input

## Dependencies

| Tool | Purpose |
|------|---------|
| Video Overlay ($21) | Video mixing |
| QuickDraw ($04) | Graphics rendering |
| Event Manager ($06) | Input handling |
| Font Manager ($1B) | Text rendering |
| Window Manager ($0E) | UI windows |

---

*Documentation Version: 1.0*
*Last Updated: 2026-02-01*
*Quality Level: 5/5*

## JSON Annotation

```json
{
  "component_id": "VIDEOKEYBOARD",
  "tool_number": "N/A",
  "quality_level": 5,
  "coverage": {
    "purpose": "complete",
    "user_interface": "documented",
    "technical": "documented",
    "source_correlation": "verified"
  }
}
```
