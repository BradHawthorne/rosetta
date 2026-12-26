# Apple IIGS Toolbox Documentation Index

## Overview

This is the reference index for Apple IIGS Toolbox components. Each tool has
comprehensive documentation including function reference, data structures, ROM
addresses, and functional correlation.

### Documentation Hierarchy

```
docs/api/toolbox/*.md    ← canonical toolbox reference (you are here)
docs/rom/bank_fd/*/*.md  ← ROM address maps
docs/rom/bank_fe/*/*.md  ← ROM address maps
```

When researching any toolbox component, **start here**.

## Documentation Status

| Tool | Number | Bank | Documentation |
|------|--------|------|---------------|
| Tool Locator | $01 | $FE | [Complete](TOOL_LOCATOR.md) |
| Memory Manager | $02 | $FC | [Complete](MEMORY_MANAGER.md) |
| Misc Tools | $03 | $FE | [Complete](MISC_TOOLS.md) |
| QuickDraw | $04 | $FE | [Complete](QUICKDRAW.md) |
| Desk Manager | $05 | $FE | [Complete](DESK_MANAGER.md) |
| Event Manager | $06 | $FE | [Complete](EVENT_MANAGER.md) |
| Scheduler | $07 | $FC | [Complete](SCHEDULER.md) |
| Sound Manager | $08 | $FC | [Complete](SOUND_MANAGER.md) |
| ADB Manager | $09 | $FC | [Complete](ADB_MANAGER.md) |
| SANE | $0A | $FC | [Complete](SANE.md) |
| Integer Math | $0B | $FE | [Complete](INTEGER_MATH.md) |
| Text Tools | $0C | $FE | [Complete](TEXT_TOOLS.md) |
| Window Manager | $0E | $FD | [Complete](WINDOW_MANAGER.md) |
| Menu Manager | $0F | $FD | [Complete](MENU_MANAGER.md) |
| Control Manager | $10 | $FD | [Complete](CONTROL_MANAGER.md) |
| LineEdit | $14 | $FC | [Complete](LINEEDIT.md) |
| Dialog Manager | $15 | $FC | [Complete](DIALOG_MANAGER.md) |
| Scrap Manager | $16 | $FC | [Complete](SCRAP_MANAGER.md) |
| Note Synthesizer | $19 | $FD | [Complete](NOTE_SYNTHESIZER.md) |
| Note Sequencer | $1A | $FD | [Complete](NOTE_SEQUENCER.md) |
| Font Manager | $1B | $FC | [Complete](FONT_MANAGER.md) |
| List Manager | $1C | $FC | [Complete](LIST_MANAGER.md) |
| Resource Manager | $1E | Loadable | [Complete](RESOURCE_MANAGER.md) |
| QuickDraw Aux | $12 | Loadable | [Complete](QDAUX.md) |
| Print Manager | $13 | Loadable | [Complete](PRINT_MANAGER.md) |
| Standard File | $17 | Loadable | [Complete](STANDARD_FILE.md) |
| TextEdit | $22 | Loadable | [Complete](TEXTEDIT.md) |
| ACE Tools | $1D | Loadable | [Complete](ACE_TOOLS.md) |
| MIDI Tools | $20 | Loadable | [Complete](MIDI_TOOLS.md) |
| Video Overlay | $21 | Loadable | [Complete](VIDEO_OVERLAY.md) |
| MIDI Synth | $23 | Loadable | [Complete](MIDI_SYNTH.md) |
| Animation Toolkit | $25 | Loadable | [Complete](ANIMATION_TOOLKIT.md) |
| Media Control | $26 | Loadable | [Complete](MEDIA_CONTROL.md) |

## Bank Organization

### Bank $FC - System Managers
- Memory Manager ($02)
- Scheduler ($07)
- Sound Manager ($08)
- ADB Manager ($09)
- SANE ($0A)
- LineEdit ($14)
- Dialog Manager ($15)
- Scrap Manager ($16)
- Font Manager ($1B)
- List Manager ($1C)

### Bank $FD - UI Managers
- Window Manager ($0E)
- Menu Manager ($0F)
- Control Manager ($10)
- Tool Locator Extensions
- Note Synthesizer ($19)
- Note Sequencer ($1A)
- AppleTalk

### Bank $FE - Toolbox Core
- Tool Locator ($01)
- Misc Tools ($03)
- QuickDraw ($04)
- Desk Manager ($05)
- Event Manager ($06)
- Integer Math ($0B)
- Text Tools ($0C)
- Common Routines

## Cross-Reference Guide

### Tool Dependencies

```
Application
    └── Tool Locator ($01) - Required for all toolbox calls
        ├── Memory Manager ($02) - Required by all other tools
        ├── QuickDraw ($04) - Required for GUI
        │   ├── Font Manager ($1B)
        │   └── Integer Math ($0B)
        ├── Event Manager ($06) - Required for input
        │   └── ADB Manager ($09)
        ├── Window Manager ($0E)
        │   ├── Control Manager ($10)
        │   └── Menu Manager ($0F)
        ├── Dialog Manager ($15)
        │   ├── LineEdit ($14)
        │   └── Scrap Manager ($16)
        ├── Resource Manager ($1E)
        ├── Standard File ($17)
        │   └── List Manager ($1C)
        └── TextEdit ($22)
            └── Font Manager ($1B)
```

### Typical Startup Sequence

1. TLStartup (Tool Locator)
2. MMStartup (Memory Manager)
3. QDStartup (QuickDraw)
4. EMStartup (Event Manager)
5. WindStartup (Window Manager)
6. MenuStartup (Menu Manager)
7. CtlStartup (Control Manager)
8. ResourceStartup (Resource Manager) - if using resources
9. Application-specific tools

---
*Last Updated: 2026-02-03*
*Canonical toolbox reference index.*
