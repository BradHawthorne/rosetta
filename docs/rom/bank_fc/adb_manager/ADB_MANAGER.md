# ADB Manager - Bank $FC Technical Reference

| Property | Value |
|----------|-------|
| Component | ADB Manager - Bank $FC Technical Reference |
| Tool Number | $09 |
| Address Range | $FCC000 - $FCCFFF |
| Size | 4,096 bytes |
| ROM Versions | ROM 01/03/04 compatible |
| Source Files | `GSToolbox/ADB/adb.asm` |


Source: `GSToolbox/ADB/adb.asm`
ROM Address: $FC2800 - $FC3FFF (6KB)
Tool Number: $09
Version: ROM 01/03/04 compatible

## Overview

The ADB (Apple Desktop Bus) Manager provides access to the Apple IIGS's daisy-chainable peripheral bus, handling keyboards, mice, graphics tablets, and other input devices through a unified protocol.

**Key Capabilities:**
- Device enumeration and addressing
- Keyboard and mouse input polling
- Device-specific command transmission
- Service Request (SRQ) interrupt handling
- Multiple device support on single bus

## Historical Context: The Apple Desktop Bus Revolution (1986)

### Before ADB: The Cable Nightmare

Pre-ADB Apple computers required separate ports for each device:

```
Apple IIe (1983):                    Apple IIGS with ADB (1986):
┌─────────────────┐                  ┌─────────────────┐
│    Computer     │                  │    Computer     │
├─────────────────┤                  ├─────────────────┤
│ □ Keyboard Port │─ Keyboard        │ ○ ADB Port      │─┬─ Keyboard
│ □ Mouse Port    │─ Mouse           └─────────────────┘ │    │
│ □ Joystick Port │─ Joystick                            ├────┼─ Mouse
│ □ Paddle Port   │─ Paddles                             │    │
└─────────────────┘                                      └────┴─ Tablet
   4 ports, 4 cables                      1 port, daisy-chain
```

### The ADB Protocol

ADB is a synchronous serial bus running at ~10 Kbps:

```
Signal Levels:
  +5V ─────┐    ┌────┐    ┌────────
           │    │    │    │
  0V  ─────┴────┴────┴────┴────────
          Start  Attention  Data

Timing:
  - Attention pulse: 800μs low
  - Sync pulse: 70μs low
  - Bit time: 100μs (65μs low=0, 35μs low=1)
  - Stop bit: 70μs low minimum
```

### Device Addressing

Each ADB device has a 4-bit address (0-15):

| Address | Default Device |
|---------|----------------|
| $0 | Reserved (host polling) |
| $1 | Reserved |
| $2 | Keyboard (default) |
| $3 | Mouse (default) |
| $4-$F | Available for other devices |

Devices can be reassigned to avoid conflicts during enumeration.

## Hardware Architecture

### GLU (Gate Logic Unit) Interface

The ADB bus is controlled by the GLU chip, which handles low-level timing:

```
┌─────────────────────────────────────────────────────────────┐
│                       Apple IIGS                             │
│  ┌───────────┐    ┌─────────────┐    ┌─────────────────┐   │
│  │   65816   │◄──►│     GLU     │◄──►│  ADB Keyboard   │   │
│  │    CPU    │    │  (ADB ctrl) │    │  Microcontroller│   │
│  └───────────┘    └──────┬──────┘    └────────┬────────┘   │
│                          │                     │            │
│                    ┌─────▼─────┐         ┌────▼────┐       │
│                    │ ADB Port  │─────────│ Devices │       │
│                    │  $C026-7  │         │ (chain) │       │
│                    └───────────┘         └─────────┘       │
└─────────────────────────────────────────────────────────────┘
```

### I/O Registers

| Address | Name | Description |
|---------|------|-------------|
| $C000 | KBD | Keyboard data (7-bit ASCII + strobe) |
| $C010 | KBDSTRB | Clear keyboard strobe |
| $C024 | MOUSEX | Mouse X delta (read) |
| $C025 | MOUSEY | Mouse Y delta (read) |
| $C026 | ADBDATA | ADB data register |
| $C027 | ADBSTAT | ADB status/command register |

### ADB Status Register ($C027)

| Bit | Name | Description |
|-----|------|-------------|
| 7 | DATA_FULL | Data available in ADBDATA |
| 6 | MOUSE_IRQ | Mouse SRQ pending |
| 5 | CMD_BUSY | Command in progress |
| 4 | KEY_IRQ | Keyboard SRQ pending |
| 3-0 | CMD_RESULT | Command result code |

## Device Communication

### ADB Commands

Commands are 8-bit values: `AAAA CCCC`
- AAAA: Device address (0-15)
- CCCC: Command code

| Code | Command | Description |
|------|---------|-------------|
| $0 | SendReset | Reset all devices |
| $1 | Flush | Flush device buffers |
| $2-$3 | Reserved | - |
| $4-$7 | Reserved | - |
| $8-$B | Listen Reg 0-3 | Send data to device register |
| $C-$F | Talk Reg 0-3 | Request data from device register |

### Register Usage by Device

**Keyboard:**
| Register | Contents |
|----------|----------|
| 0 | Key data (keycode + modifiers) |
| 1 | Reserved |
| 2 | LED state, key repeat rate |
| 3 | Device handler ID, address |

**Mouse:**
| Register | Contents |
|----------|----------|
| 0 | Position deltas + button state |
| 1 | Reserved |
| 2 | Reserved |
| 3 | Device handler ID, address |

## API Reference

### Initialization

#### ADBBootInit ($0109) - ROM-only
Initialize ADB during cold boot. Enumerates all devices.
**Never call from applications.**

#### ADBStartUp ($0209)
Initialize ADB Manager for application use.
```
Input:  None
Output: A = error code
```

#### ADBShutDown ($0309)
Release ADB Manager resources.
```
Input:  None
Output: A = error code
```

### Device Communication

#### SendInfo ($0909)
Send data to a device register.
```
Input:  Stack - Device address (word)
               Command (word, Listen Reg 0-3)
               Buffer pointer (long)
               Byte count (word)
Output: A = error code
```

#### GetInfo ($0A09)
Request data from a device register.
```
Input:  Stack - Device address (word)
               Command (word, Talk Reg 0-3)
               Buffer pointer (long)
               Space for count (word)
Output: Stack - Bytes received (word)
        A = error code
```

### Keyboard Access

#### ReadKeyMicroData ($0B09)
Read raw data from keyboard microcontroller.
```
Input:  Stack - Space for data (word)
Output: Stack - Raw keyboard data (word)
```

#### ReadKeyMicroMem ($0C09)
Read keyboard microcontroller memory.
```
Input:  Stack - Address (word)
               Space for data (word)
Output: Stack - Memory byte (word)
```

### Mouse Access

#### GetMouseData ($0D09)
Get current mouse position and button state.
```
Input:  Stack - Space for data (long)
Output: Stack - X delta (word), Y delta (word), buttons (byte)
```

### Device Management

#### SetADBVector ($0E09)
Install custom SRQ handler for a device.
```
Input:  Stack - Device address (word)
               Handler pointer (long)
Output: A = error code
```

#### ClearADBVector ($0F09)
Remove custom SRQ handler.
```
Input:  Stack - Device address (word)
Output: A = error code
```

## Keyboard Data Format

### Keycode Structure

```
Bit 7 6 5 4 3 2 1 0
    │ └─────────────┴── Keycode (0-127)
    └────────────────── 0=down, 1=up
```

### Modifier Keys (Register 2)

| Bit | Modifier |
|-----|----------|
| 7 | Command (Apple key) |
| 6 | Option |
| 5 | Caps Lock |
| 4 | Shift |
| 3 | Control |
| 2 | Reset |
| 1 | Num Lock |
| 0 | Scroll Lock |

## Mouse Data Format

### Register 0 Data

```
Byte 0:     Byte 1:
┌─────────┐ ┌─────────┐
│B YYYYYYY│ │B XXXXXXX│
└┬┴───────┘ └┬┴───────┘
 │    │      │    │
 │    │      │    └── X delta (signed 7-bit)
 │    │      └─────── Button 2 (0=up, 1=down)
 │    └────────────── Y delta (signed 7-bit)
 └─────────────────── Button 1 (0=up, 1=down)
```

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0901 | adbBusy | ADB transaction in progress |
| $0902 | adbTimeout | Device did not respond |
| $0903 | adbBadAddr | Invalid device address |
| $0904 | adbBadCmd | Invalid command code |
| $0905 | adbNotFound | Device not present |

## Historical Notes

ADB was a significant Apple innovation:
1. **First Use**: Apple IIGS and Macintosh SE/II (both 1986/87)
2. **Industry Influence**: USB borrowed ADB's daisy-chain concept
3. **Longevity**: Used in Macs until 1999 (Blue & White G3)
4. **Patents**: Apple held key patents, limiting third-party adoption
5. **Legacy**: ADB keyboard layout and keycodes still influence USB HID