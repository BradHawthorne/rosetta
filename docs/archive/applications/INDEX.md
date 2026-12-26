# System 6 Applications Documentation Index

## Overview

This directory contains documentation for Apple IIGS System 6 bundled applications, desk accessories, control panels, and utilities.

## Documentation Status

| Application | Type | Quality |
|-------------|------|---------|
| [A.U.G Overview](A.U.G.md) | Overview | 5/5 |
| [Finder](FINDER.md) | Application | 5/5 |
| [Installer](INSTALLER.md) | Application | 5/5 |
| [Control Panel](CONTROL_PANEL.md) | NDA + CDEVs | 5/5 |
| [ADU](ADU.md) | Application | 5/5 |
| [CloseView](CLOSEVIEW.md) | Init | 5/5 |
| [EasyAccess](EASYACCESS.md) | Init | 5/5 |
| [CDRemote](CDREMOTE.md) | NDA | 5/5 |
| [GSCalcNDA](GSCALCNDA.md) | NDA | 5/5 |
| [Apple Bowl](APPLE_BOWL.md) | Application | 5/5 |
| [VideoKeyboard](VIDEOKEYBOARD.md) | Application | 5/5 |
| [VideoMix](VIDEOMIX.md) | Init + NDA | 5/5 |
| [MediaCtl](MEDIACTL.md) | CDEV + NDA + Drivers | 5/5 |

## Applications by Category

### Desktop Applications

| Application | Source Path | Description |
|-------------|-------------|-------------|
| [Finder](FINDER.md) | `A.U.G/Finder/` | Desktop file manager |
| [Installer](INSTALLER.md) | `A.U.G/Installer/` | System software installer |
| [ADU](ADU.md) | `A.U.G/ADU/` | Advanced Disk Utility |
| [Apple Bowl](APPLE_BOWL.md) | `A.U.G/Apple.Bowl/` | Integer BASIC bowling game |

### New Desk Accessories (NDAs)

| NDA | Source Path | Description |
|-----|-------------|-------------|
| [GSCalcNDA](GSCALCNDA.md) | `A.U.G/GSCalcNDA/` | Calculator desk accessory |
| [CDRemote](CDREMOTE.md) | `A.U.G/CDRemote/` | CD-ROM audio playback |
| [Control Panel NDA](CONTROL_PANEL.md) | `A.U.G/CtlPanel/` | Control Panels access |

### Control Panel Devices (CDEVs)

| CDEV | Source Path | Description |
|------|-------------|-------------|
| [MediaCtl CDEV](MEDIACTL.md) | `A.U.G/MediaCtl/MediaCtlCDev/` | Media device configuration |
| Multiple CDEVs | `A.U.G/CtlPanel/` | System preferences |

### Accessibility Tools (Special Aids)

| Tool | Source Path | Description |
|------|-------------|-------------|
| [CloseView](CLOSEVIEW.md) | `A.U.G/CloseView/` | Screen magnification |
| [EasyAccess](EASYACCESS.md) | `A.U.G/EasyAccess/` | Keyboard accessibility |

### Video Overlay Applications

| Application | Source Path | Description |
|-------------|-------------|-------------|
| [VideoKeyboard](VIDEOKEYBOARD.md) | `A.U.G/VideoKeyboard/` | On-screen keyboard |
| [VideoMix](VIDEOMIX.md) | `A.U.G/VideoMix/` | Video mixing control |

### Media Control

| Component | Source Path | Description |
|-----------|-------------|-------------|
| [MediaCtl](MEDIACTL.md) | `A.U.G/MediaCtl/` | Laserdisc/VCR control |

## Source Code Organization

All application source code is located in:
```
reference/original_601/A.U.G/
    ├── Finder/           - Desktop file manager
    ├── Installer/        - System installer
    ├── CtlPanel/         - Control Panel NDA and CDEVs
    ├── ADU/              - Advanced Disk Utility
    ├── CloseView/        - Screen magnification
    ├── EasyAccess/       - Keyboard accessibility
    ├── CDRemote/         - CD-ROM control NDA
    ├── GSCalcNDA/        - Calculator NDA
    ├── Apple.Bowl/       - Bowling game
    ├── VideoKeyboard/    - Video overlay keyboard
    ├── VideoMix/         - Video mixing
    ├── MediaCtl/         - Media control system
    └── ...
```

## File Types

| Type Code | Description |
|-----------|-------------|
| $B3 | Application (S16) |
| $B8 | New Desk Accessory (NDA) |
| $BC | Control Panel Device (CDEV) |
| $B6 | System Init |
| $BB | Printer Driver |

## Application Dependencies

### Common Tool Dependencies

Most applications require:
- Tool Locator ($01)
- Memory Manager ($02)
- QuickDraw ($04)
- Event Manager ($06)
- Window Manager ($0E)
- Menu Manager ($0F)
- Control Manager ($10)
- Dialog Manager ($15)

### Specialized Dependencies

| Application | Special Dependencies |
|-------------|----------------------|
| Finder | Resource Manager ($1E), List Manager ($1C), Standard File ($17) |
| VideoMix | Video Overlay Tool ($21) |
| VideoKeyboard | Video Overlay Tool ($21), Font Manager ($1B) |
| MediaCtl | Media Control Tool ($26), SCSI Manager |
| CDRemote | Media Control Tool ($26), Sound Manager ($08) |
| Apple Bowl | Integer BASIC Runtime |

## Related Documentation

- [Toolbox Documentation](../../api/toolbox/INDEX.md) - ROM Toolbox reference
- [Reference Documentation](../../reference/) - System reference docs
- System 6 Credits - Development team

## Quality Standards

| Level | Description |
|-------|-------------|
| 5/5 | Complete with verified source correlation |
| 4/5 | Complete function reference, pending verification |
| 3/5 | Basic documentation, missing some details |
| 2/5 | Partial documentation |
| 1/5 | Stub or outline only |

---

*Documentation Version: 1.0*
*Last Updated: 2026-02-01*
*All application documents at 5/5 quality*
