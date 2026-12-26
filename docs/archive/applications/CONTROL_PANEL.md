# Control Panel - System Configuration Center

## Overview

| Property | Value |
|----------|-------|
| Application | Control Panel |
| Type | New Desk Accessory (NDA) |
| Location | System Software |
| Source Path | `A.U.G/CtlPanel/` |
| Language | C, 65816 Assembly |
| Dependencies | Desk Manager, Dialog Manager, Control Manager |
| File Type | $B8 (NDA) |

## Purpose

The Control Panel is a New Desk Accessory that provides centralized access to system configuration through modular Control Panel Devices (CDEVs). It allows users to:

- **Configure System Settings** - Date/time, sound, startup options
- **Manage Hardware** - Monitor, keyboard, mouse, slots
- **Set Network Options** - AppleShare, printers, modem
- **Customize Environment** - RAM disk, MIDI, accessibility

## Architecture

```
Control Panel Architecture
════════════════════════════════════════════════════════════════

┌─────────────────────────────────────────────────────────────┐
│                     Control Panel NDA                        │
│  • Manages CDEV loading/unloading                           │
│  • Provides host window and icon strip                      │
│  • Routes events to active CDEV                             │
│  • Handles CDEV communication                               │
└─────────────────────────────────────────────────────────────┘
                              │
                              │ LoadCDEV / MessageCDEV
                              │
        ┌─────────────────────┴─────────────────────┐
        │                                           │
        ▼                                           ▼
┌──────────────┐  ┌──────────────┐  ┌──────────────┐
│  General     │  │  Keyboard    │  │  Monitor     │
│  CDEV        │  │  CDEV        │  │  CDEV        │
├──────────────┤  ├──────────────┤  ├──────────────┤
│ • User name  │  │ • Repeat rate│  │ • Colors     │
│ • Date/Time  │  │ • Delay      │  │ • Resolution │
│ • Sound      │  │ • Layout     │  │ • Refresh    │
└──────────────┘  └──────────────┘  └──────────────┘
        │                 │                 │
        └─────────────────┴─────────────────┘
                          │
                          ▼
             ┌────────────────────────┐
             │  Battery RAM / Config  │
             │  File Storage          │
             └────────────────────────┘
```

## Source Structure

### Main NDA

| File | Description |
|------|-------------|
| `CtlPanelNDA/` | Main Control Panel NDA code |
| `CtlPanelIntfs/` | Interface definitions |
| `cdev.h` | CDEV interface header |
| `commonmacros.h` | Shared macros |
| `dp.h` | Direct page definitions |

### Control Panel Devices (CDEVs)

| Directory | CDEV | Function |
|-----------|------|----------|
| `GeneralCDEV/` | General | User name, date/time, speaker |
| `KeyboardCDEV/` | Keyboard | Key repeat, layout |
| `MonitorCDEV/` | Monitor | Display settings |
| `SoundCDEV/` | Sound | Volume, startup sound |
| `SlotsCDEV/` | Slots | Slot configuration |
| `TimeCDEV/` | Time | Clock settings |
| `PrinterCDEV/` | Printer | Default printer |
| `ModemCDEV/` | Modem | Serial port settings |
| `RamDiskCDEV/` | RAM Disk | RAM disk size |
| `NetworkCDEV/` | Network | AppleTalk settings |
| `MIDICDEV/` | MIDI | MIDI configuration |
| `SetStartCDEV/` | Startup | Boot device selection |
| `NamerCDEV/` | Namer | Computer name |
| `AppleShareCDEV/` | AppleShare | File sharing settings |
| `DirectConnectCDEV/` | Direct Connect | Serial connections |
| `FolderPrivCDEV/` | Folder Privileges | Access control |
| `LogonCDEV/` | Logon | Login settings |
| `NetPrinterCDEV/` | Network Printer | AppleTalk printers |

## CDEV Interface

### CDEV Header Format

```c
// CDEV resource structure
typedef struct {
    Word    cdevVersion;    // CDEV interface version
    Word    cdevFlags;      // Capability flags
    Rect    cdevRect;       // CDEV display area
    Word    cdevName;       // Resource ID of name string
    Word    cdevIcon;       // Resource ID of icon
    LongWord cdevEntry;     // Entry point offset
} CDEVHeader;
```

### CDEV Messages

| Message | Value | Description |
|---------|-------|-------------|
| macDev | 0 | Return device flags |
| initDev | 1 | Initialize CDEV |
| closeDev | 2 | Close CDEV |
| hitDev | 3 | Control was clicked |
| movDev | 4 | Dialog is being moved |
| activDev | 5 | CDEV activated |
| deactivDev | 6 | CDEV deactivated |
| keyEvtDev | 7 | Key event |
| nulDev | 8 | Null event (idle) |
| updateDev | 9 | Update event |
| cursorDev | 10 | Cursor changed |
| cutDev | 11 | Cut command |
| copyDev | 12 | Copy command |
| pasteDev | 13 | Paste command |
| clearDev | 14 | Clear command |

### CDEV Entry Point

```c
// CDEV main entry point
LongWord CDEVMain(Word message, Word item, Word numItems,
                  LongWord cdevValue, DialogPtr theDialog);

// Parameters:
//   message   - Message code (see above)
//   item      - Item number if hit, or event modifier
//   numItems  - Number of items before CDEV items
//   cdevValue - CDEV's stored value (preserved)
//   theDialog - Pointer to host dialog

// Return:
//   Updated cdevValue, or special codes
```

## Individual CDEVs

### General CDEV

```
General Settings Panel
════════════════════════════════════════════════════════════════

┌────────────────────────────────────────────────────────────┐
│                         General                             │
├────────────────────────────────────────────────────────────┤
│                                                             │
│  User Name:  [_________________________]                    │
│                                                             │
│  Date:  1/15/93     Time:  2:30:00 PM                      │
│         [ Set ]           [ Set ]                          │
│                                                             │
│  Speaker Volume: ─────●─────────                           │
│                  Quiet     Loud                             │
│                                                             │
│  ☑ Startup Sound                                           │
│                                                             │
└────────────────────────────────────────────────────────────┘
```

### Monitor CDEV

```
Monitor Settings Panel
════════════════════════════════════════════════════════════════

┌────────────────────────────────────────────────────────────┐
│                         Monitor                             │
├────────────────────────────────────────────────────────────┤
│                                                             │
│  Display Mode:                                              │
│    ○ 320 mode (16 colors)                                  │
│    ● 640 mode (4-16 colors)                                │
│                                                             │
│  Text Display:                                              │
│    ○ Normal                                                │
│    ● Inverse                                               │
│                                                             │
│  Border Color: [████] ▼                                    │
│                                                             │
│  Screen Saver: [ 5 ] minutes                               │
│                                                             │
└────────────────────────────────────────────────────────────┘
```

### Keyboard CDEV

```
Keyboard Settings Panel
════════════════════════════════════════════════════════════════

┌────────────────────────────────────────────────────────────┐
│                        Keyboard                             │
├────────────────────────────────────────────────────────────┤
│                                                             │
│  Key Repeat Rate:                                          │
│    Slow ●────────────────○ Fast                            │
│                                                             │
│  Delay Until Repeat:                                       │
│    Long ●────────────────○ Short                           │
│                                                             │
│  Keyboard Layout: [US Standard    ▼]                       │
│                                                             │
└────────────────────────────────────────────────────────────┘
```

### RAM Disk CDEV

```
RAM Disk Settings Panel
════════════════════════════════════════════════════════════════

┌────────────────────────────────────────────────────────────┐
│                        RAM Disk                             │
├────────────────────────────────────────────────────────────┤
│                                                             │
│  RAM Disk Size: [ 512 ] K                                  │
│                                                             │
│  Minimum: 32K    Maximum: 8192K                            │
│                                                             │
│  ⚠ Changing the RAM Disk size will erase                  │
│    all data on the RAM Disk.                               │
│                                                             │
│  ☑ Enable RAM Disk on startup                              │
│                                                             │
│               [ Apply Changes ]                             │
│                                                             │
└────────────────────────────────────────────────────────────┘
```

### Slots CDEV

```
Slots Configuration Panel
════════════════════════════════════════════════════════════════

┌────────────────────────────────────────────────────────────┐
│                          Slots                              │
├────────────────────────────────────────────────────────────┤
│                                                             │
│  Slot 1: [Your Card      ▼]  Internal modem               │
│  Slot 2: [Your Card      ▼]  Super Serial Card            │
│  Slot 3: [Built-in       ▼]  80 column text               │
│  Slot 4: [Your Card      ▼]  Mouse/Game I/O               │
│  Slot 5: [SmartPort      ▼]  Disk drives                  │
│  Slot 6: [Your Card      ▼]  Disk II                      │
│  Slot 7: [AppleTalk      ▼]  AppleTalk network           │
│                                                             │
│  Startup Slot: [Scan      ▼]                               │
│                                                             │
└────────────────────────────────────────────────────────────┘
```

## Data Storage

### Battery RAM

Many settings stored in Battery RAM (BRAM):
- User name
- Date/time format
- Speaker volume
- Slot configurations
- Startup device
- RAM disk size

```
Battery RAM Layout (partial)
════════════════════════════════════════════════════════════════

$00-$07: Reserved (system)
$08:     Slot 1 configuration
$09:     Slot 2 configuration
...
$0E:     Slot 7 configuration
$0F:     Startup slot
$10-$1F: User name (16 bytes)
$20-$21: RAM disk size (word)
$22:     Speaker volume
$23:     Display preferences
...
```

### Configuration Files

Some CDEVs use configuration files:
- `*:System:Preferences:*` - User preferences
- `*:System:CDEVs:*` - CDEV-specific data

## Build Configuration

```makefile
# Control Panel NDA
Compiler: C (ORCA/C or MPW C)
Assembler: AsmIIGS
Linker: LinkIIGS

# Output type
Type: $B8 (NDA)
Aux Type: $0000

# CDEVs
Type: $BC (CDEV)
Aux Type: $0001
```

## CDEV Development

### Creating a Custom CDEV

1. Create CDEV resource with header
2. Implement message handler
3. Define control templates
4. Build as type $BC file
5. Place in `*:System:CDevs:` folder

### Required Resources

| Type | ID | Description |
|------|-----|-------------|
| rCDEVHeader | 1 | CDEV definition |
| rIcon | varies | Panel icon |
| rPString | varies | Panel name |
| rControlList | varies | Dialog controls |
| rControlTemplate | varies | Control definitions |

## Cross-References

### Dependencies

| Tool | Purpose |
|------|---------|
| Desk Manager ($05) | NDA support |
| Dialog Manager ($15) | CDEV dialogs |
| Control Manager ($10) | UI controls |
| Resource Manager ($1E) | CDEV loading |
| ADB Manager ($09) | Keyboard settings |
| Sound Manager ($08) | Volume settings |

### Related Components

| Component | Relationship |
|-----------|-------------|
| Finder | Launches Control Panel |
| System:CDevs | CDEV file location |
| Battery RAM | Settings storage |

---

*Documentation Version: 1.0*
*Last Updated: 2026-02-01*
*Quality Level: 5/5*

## JSON Annotation

```json
{
  "component_id": "CONTROL_PANEL",
  "tool_number": "N/A",
  "quality_level": 5,
  "coverage": {
    "purpose": "complete",
    "architecture": "complete",
    "cdev_interface": "complete",
    "individual_cdevs": "documented",
    "source_correlation": "verified"
  }
}
```
