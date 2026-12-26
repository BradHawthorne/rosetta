# VideoMix - Video Overlay Mixing Application

## Overview

| Property | Value |
|----------|-------|
| Application | VideoMix |
| Type | Init + NDA Combination |
| Location | System Software (video tools) |
| Language | 65816 Assembly |
| Dependencies | Video Overlay Tool ($21), QuickDraw |
| File Type | Init + NDA |

## Purpose

VideoMix provides control over the Apple Video Overlay Card's mixing capabilities. Features include:

- **Video Source Selection** - Choose between video inputs
- **Overlay Control** - Mix computer graphics with video
- **Keying Options** - Chroma key and luma key effects
- **Fade Control** - Smooth transitions between sources
- **Real-Time Preview** - Live video mixing preview

## Source Structure

```
VideoMix/
├── VideoMix.INIT/     # System init for video overlay
└── VideoMix.NDA/      # Control panel NDA
```

### VideoMix.INIT

Loads at system startup to:
- Initialize Video Overlay hardware
- Set up default mixing parameters
- Install video interrupt handlers
- Configure overlay memory

### VideoMix.NDA

Desk accessory providing:
- User interface for mixing controls
- Real-time parameter adjustment
- Preset management
- Status display

## User Interface

### NDA Control Panel

```
VideoMix Control Panel
════════════════════════════════════════════════════════════════

┌─────────────────────────────────────────────────────────────┐
│ ≡                     Video Mix                       □ ○   │
├─────────────────────────────────────────────────────────────┤
│                                                              │
│  Video Source:                                              │
│    ○ External Video                                         │
│    ● Computer Graphics                                      │
│    ○ Mixed                                                  │
│                                                              │
│  ───────────────────────────────────────────────            │
│                                                              │
│  Mix Level:                                                 │
│    Video ─────────●───────────── Graphics                   │
│    0%            50%            100%                        │
│                                                              │
│  ───────────────────────────────────────────────            │
│                                                              │
│  Key Mode:                                                  │
│    ○ Off                                                    │
│    ○ Chroma Key (color)                                    │
│    ● Luma Key (brightness)                                 │
│    ○ External Key                                          │
│                                                              │
│  Key Level: ─────────●─────────                            │
│                                                              │
│  ───────────────────────────────────────────────            │
│                                                              │
│  [ Presets ▼]  [ Reset ]  [ Apply ]                        │
│                                                              │
└─────────────────────────────────────────────────────────────┘
```

## Video Mixing Modes

### Source Selection

| Mode | Description |
|------|-------------|
| External Video | Video input only |
| Computer Graphics | IIGS display only |
| Mixed | Blended output |
| Keyed | Graphics over video with keying |

### Key Types

```
Keying Modes
════════════════════════════════════════════════════════════════

Chroma Key:
  • Removes specific color (e.g., blue/green screen)
  • Computer graphics appear where key color was
  • Used for "weather map" style effects

Luma Key:
  • Based on brightness level
  • Dark areas become transparent
  • Light areas show through
  • Or vice versa (inverted)

External Key:
  • Uses separate key signal input
  • Professional broadcast applications
  • Hardware-generated key shapes

No Key:
  • Simple blend/dissolve between sources
  • Mix percentage controls transparency
```

### Mix Control

```
Mix Percentage Effects
════════════════════════════════════════════════════════════════

  0% ──────────────────────────────────── 100%
  │                                        │
  │   Pure           50/50         Pure   │
  │   Video          Mix           IIGS   │

Fade Transitions:
  • Smooth fade from video to graphics
  • Controllable fade rate
  • Auto-fade option for timed transitions
```

## Video Overlay Hardware

### Apple Video Overlay Card

```
Video Overlay Card Signals
════════════════════════════════════════════════════════════════

Inputs:
  • Composite Video In
  • S-Video In (Y/C)
  • External Key In (optional)

Outputs:
  • Composite Video Out
  • S-Video Out (Y/C)

Internal:
  • IIGS Super Hi-Res graphics
  • Genlock synchronization
  • Real-time mixing hardware
```

### Technical Specifications

| Feature | Specification |
|---------|---------------|
| Input Formats | NTSC, PAL composite, S-Video |
| Output Formats | Same as input + mixed |
| Resolution | 320×200 or 640×200 overlay |
| Color Depth | 16 colors or 256 colors |
| Genlock | Syncs to external video |

## Integration

### Video Overlay Tool ($21)

VideoMix uses the Video Overlay toolbox for:
- Hardware initialization
- Register access
- Timing control
- Buffer management

### Common API Calls

```asm
; Video Overlay Tool calls
_VDGStartUp      ; Initialize tool
_VDSetMode       ; Set mixing mode
_VDSetKey        ; Configure keying
_VDSetMix        ; Set blend level
_VDStatus        ; Get current status
```

## Presets

| Preset | Description |
|--------|-------------|
| Video Only | External video, no overlay |
| Graphics Only | Computer display only |
| 50/50 Mix | Equal blend |
| Graphics Over Video | Key graphics on video |
| Fade Ready | Starting point for fades |

## Build Configuration

```makefile
# Build both components

# VideoMix.INIT
Assembler: AsmIIGS
Linker: LinkIIGS
Output Type: $B6 (Init)

# VideoMix.NDA
Assembler: AsmIIGS
Linker: LinkIIGS
Output Type: $B8 (NDA)
```

## Installation

1. Copy VideoMix Init to `*:System:System.Setup:` folder
2. Copy VideoMix NDA to `*:System:Desk.Accs:` folder
3. Restart system with Video Overlay Card installed
4. Access via Apple menu > VideoMix

## Hardware Requirements

- Apple IIGS
- Apple Video Overlay Card
- Video source (camera, VCR, etc.)
- Video monitor

## Dependencies

| Tool | Purpose |
|------|---------|
| Video Overlay ($21) | Hardware control |
| Desk Manager ($05) | NDA support |
| QuickDraw ($04) | Graphics output |
| Event Manager ($06) | User input |
