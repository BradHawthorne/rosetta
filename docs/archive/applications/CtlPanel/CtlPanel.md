# Control Panel - System Settings

## Overview

The Control Panel is a New Desk Accessory (NDA) that hosts Control Panel Devices (CDEVs) for configuring system settings. It provides a unified interface for adjusting display, keyboard, mouse, sound, network, and other system preferences.

Key Features:
1. **CDEV architecture** - Modular configuration panels
2. **NDA wrapper** - Accessible from any application
3. **Real-time changes** - Immediate effect on settings
4. **Battery RAM** - Persistent configuration storage
5. **Extensible** - Third-party CDEVs supported

## CDEVs Included

| CDEV | Description |
|------|-------------|
| GeneralCDEV | General system settings |
| KeyboardCDEV | Keyboard repeat rate, layout |
| MonitorCDEV | Display resolution, colors |
| ModemCDEV | Modem/serial port settings |
| AppleShareCDEV | Network configuration |
| LogonCDEV | Network login settings |
| DirectConnectCDEV | Direct connection settings |
| FolderPrivCDEV | Folder privileges |
| MIDICDEV | MIDI configuration |
| SoundCDEV | Sound volume and settings |
| MouseCDEV | Mouse tracking speed |
| SlotsCDEV | Slot configuration |
| StartupCDEV | Startup disk selection |
| RAMCDEV | RAM disk settings |
| TimeCDEV | Date and time |

## CDEV Manager Interface

```
CDEV Interface Files:
  CDEVMgr.pii      - Pascal interface
  CDEVMgrData.aii  - Data structures
  NewInterface.h   - C header
  NewControls.h    - Control definitions
```

## Control Panel NDA

```
NDA Files:
  CtlPanel.aii     - NDA entry point
  CtlPanel.rez     - Resources
  cbp.aii          - Control button processing
```

## CDEV Message Protocol

```
CDEV receives messages for:
  - Initialization (open)
  - Event handling
  - Control hit notification
  - Update requests
  - Shutdown (close)

Message flow:
  1. Control Panel opens
  2. CDEV receives init message
  3. CDEV creates controls
  4. Events forwarded to CDEV
  5. CDEV updates settings
  6. Close message on exit
```

## AppleShare CDEV

```
Source Files:
  AppleShare.aii     - Main CDEV code
  AppleShareEqu.aii  - Equates
  AutoLogon.aii      - Auto-login support
  DES.aii            - Encryption
  globals.aii        - Global variables

Features:
  - Server browsing
  - Volume mounting
  - Auto-login configuration
  - Password management
```

## Logon CDEV

```
Source Files:
  Appleshare.c       - AppleShare integration
  AutoLogon.c        - Auto-login logic
  ASPCalls.c         - ASP protocol calls
  Dialog1.c/Dialog2.c- Dialog handling
  PasswordDialog.c   - Password entry
  VolumePassword.c   - Volume passwords
  ErrorHandling.c    - Error processing
  GSOS.c             - File system interface
  DES.aii            - DES encryption
  AlphaSort.aii      - Sorting routines
```

## DirectConnect CDEV

```
Source Files:
  DirectConnect.c    - Main CDEV code
  ASPCalls.c         - ASP calls
  ErrorHandling.c    - Error handling
  GSOS.c             - GS/OS interface
  dc.aii             - Assembly support
  sul.aii            - Setup utilities

Features:
  - Direct serial connection
  - AppleTalk configuration
  - Connection testing
```

## General CDEV

```
Source Files:
  general.aii        - Main assembly code
  General.pii        - Pascal interface
  General.r          - Resources
  GeneralData.aii    - Data definitions

Settings:
  - Desktop pattern
  - Menu blinking
  - Insertion point blink
  - System beep
```

## Keyboard CDEV

```
Source Files:
  keyboard.aii       - Main code
  Keyboard.pii       - Pascal interface
  Keyboard.r         - Resources
  KeyboardData.aii   - Data

Settings:
  - Key repeat rate
  - Delay until repeat
  - Keyboard layout
```

## Monitor CDEV

```
Source Files:
  monitor.aii        - Main code
  Monitor.pii        - Pascal interface
  Monitor.r          - Resources
  MonitorData.aii    - Data

Settings:
  - Screen resolution (320/640)
  - Color depth
  - Monitor type
```

## Modem CDEV

```
Source Files:
  modem.aii          - Main code
  Modem.pii          - Pascal interface
  Modem.r            - Resources
  ModemData.aii      - Data

Settings:
  - Baud rate
  - Parity
  - Stop bits
  - Flow control
```

## MIDI CDEV

```
Source Files:
  midi.aii           - Main code
  midi.r             - Resources
  sul.aii            - Setup utilities

Settings:
  - MIDI interface selection
  - Channel configuration
  - Clock source
```

## Common Headers

```
Shared Files:
  cdev.h             - CDEV interface
  commonmacros.h     - Common macros
  dp.h               - Direct page
  TYPES.H            - Type definitions
  RESMGR.H           - Resource Manager
  LIST.H             - List Manager
  NewControls.h      - Control definitions
  NewInterface.h     - Interface definitions
```

## Build System

```
Build Script:
  BuildEverything    - Master build

Each CDEV has:
  makefile           - Individual build
  *.r                - Resource definitions
```

## Files

| File | Description |
|------|-------------|
| CtlPanelNDA/ | NDA wrapper code |
| GeneralCDEV/ | General settings |
| KeyboardCDEV/ | Keyboard settings |
| MonitorCDEV/ | Display settings |
| ModemCDEV/ | Modem settings |
| AppleShareCDEV/ | AppleShare network |
| LogonCDEV/ | Network login |
| DirectConnectCDEV/ | Direct connection |
| FolderPrivCDEV/ | Folder privileges |
| MIDICDEV/ | MIDI settings |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Desk Manager | NDA hosting |
| ADB Manager | Keyboard/mouse |
| Sound Manager | Sound settings |
| Serial Tool | Modem/serial |
| AppleTalk | Network settings |
| Battery RAM | Setting storage |
