# A.U.G. - Apple User Group Applications

## Overview

A.U.G. (Apple User Group) contains the bundled applications, desk accessories, and control panels that ship with Apple IIGS System 6.0. These include the Finder desktop environment, system utilities, accessibility features, and sample applications.

## Applications

| Application | Description |
|-------------|-------------|
| **Finder** | Desktop file manager and application launcher |
| **Installer** | System software installation utility |
| **ADU** | Advanced Disk Utility for disk management |
| **CtlPanel** | Control Panel NDA with system CDEVs |
| **CloseView** | Screen magnification accessibility tool |
| **EasyAccess** | Keyboard accessibility features |
| **GSCalcNDA** | Calculator desk accessory |
| **CDRemote** | CD-ROM player control application |
| **VideoMix** | Video overlay and mixing utility |
| **Apple.Bowl** | Sample game application |

## Architecture

### Application Types

```
Application Categories:
┌─────────────────────────────────────────────────────────────────────────┐
│ Type          │ Extension │ Description                                │
├───────────────┼───────────┼────────────────────────────────────────────┤
│ Application   │ .S16/.EXE │ Standalone GS/OS applications             │
│ NDA           │ .NDA      │ New Desk Accessories                      │
│ CDA           │ .CDA      │ Classic Desk Accessories                  │
│ CDEV          │ .CDEV     │ Control Panel devices                     │
│ INIT/INDEV    │ -         │ System extensions                         │
└─────────────────────────────────────────────────────────────────────────┘
```

### Common Programming Patterns

```
Event Loop Pattern:
  1. Initialize toolbox (StartUpTools)
  2. Create menus, windows
  3. Enter TaskMaster loop
  4. Handle events (mouse, keyboard, menu)
  5. Clean up and quit

Resource-Based UI:
  - Menus defined in .r/.rez files
  - Dialogs use Dialog Manager
  - Controls via Control Manager
  - Icons via Resource Manager
```

### Build System

```
Build Components:
  Build.All     - Master build script
  makefile      - Per-application build
  *.make        - MPW make files

Languages Used:
  - 65816 Assembly (.aii/.asm)
  - TML Pascal (.p/.pii)
  - C (.c/.h)
  - Rez resources (.r/.rez)
```

## Source Organization

```
A.U.G/
├── Finder/           - Desktop file manager
│   ├── Main.aii      - Main entry point
│   ├── *.aii         - Assembly source files
│   ├── *.equ         - Equate files
│   ├── *.rez         - Resource definitions
│   └── EasyMount/    - Network volume mounting
│
├── Installer/        - Software installer
│   ├── Main.asm      - Entry point
│   ├── Install.asm   - Installation logic
│   └── Subroutines.asm
│
├── ADU/              - Advanced Disk Utility
│   ├── *.pii         - Pascal source
│   └── Data.aii      - Assembly data
│
├── CtlPanel/         - Control Panel
│   ├── CtlPanelNDA/  - NDA wrapper
│   ├── GeneralCDEV/  - General settings
│   ├── KeyboardCDEV/ - Keyboard settings
│   ├── MonitorCDEV/  - Display settings
│   ├── ModemCDEV/    - Modem settings
│   ├── AppleShareCDEV/- Network settings
│   └── ...
│
├── CloseView/        - Screen magnifier
├── EasyAccess/       - Keyboard accessibility
├── GSCalcNDA/        - Calculator NDA
├── CDRemote/         - CD player
├── VideoMix/         - Video mixing
├── Apple.Bowl/       - Sample game
└── InstallerScripts/ - Installer script files
```

## Common Equates

### GS/OS Call Numbers

```
File Operations:
  CREATE      = $01    DESTROY     = $02
  OPEN        = $10    CLOSE       = $14
  READ        = $12    WRITE       = $13
  GET_FILE_INFO = $06  SET_FILE_INFO = $05

Directory:
  GET_PREFIX  = $0A    SET_PREFIX  = $09
  GET_DIR_ENTRY = $1C  EXPAND_PATH = $0E

Volume:
  VOLUME      = $08    FORMAT      = $24
  ERASE_DISK  = $25    GET_BOOT_VOL = $28

Device:
  D_INFO      = $2C    D_STATUS    = $2D
  D_CONTROL   = $2E    D_READ      = $2F
```

### Event Types

```
Event Manager Events:
  mouseDownEvt = $0001  keyDownEvt  = $0003
  autoKeyEvt   = $0005  updateEvt   = $0006
  activateEvt  = $0008  switchEvt   = $0009
```

### Control Panel Interface

```
CDEV Message Codes:
  machineCDEV  - Machine identification
  initCDEV     - Initialize CDEV
  hitCDEV      - Control was hit
  closeCDEV    - CDEV closing
  eventsCDEV   - Event occurred
  updateCDEV   - Update display
```

## Cross-References

| Component | Relationship |
|-----------|--------------|
| GS/OS | File and device I/O |
| GSToolbox | UI and graphics |
| Resource Manager | Application resources |
| Desk Manager | NDA/CDA hosting |
