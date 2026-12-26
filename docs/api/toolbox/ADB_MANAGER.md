# ADB Manager Component Documentation

## Overview

| Property | Value |
|----------|-------|
| Component | ADB Manager |
| Tool Number | $09 |
| Location | Bank $FC, Offset $C000 |
| Address Range | $FCC000 - $FCCFFF |
| Size | 4,096 bytes (4KB) |
| ROM Versions | ROM01, ROM3 |
## Historical Context: The Apple Desktop Bus Revolution

### Before ADB: The Input Device Chaos

In the early 1980s, personal computers had no standardized input device interface:

```
Pre-ADB Input Landscape (1977-1986):
┌─────────────────────────────────────────────────────────────────────────┐
│                         TYPICAL 8-BIT COMPUTER                          │
│                                                                         │
│  ┌──────────────┐   Parallel Port      ┌─────────────────────────────┐ │
│  │   Keyboard   │──────(8+ wires)─────▶│  Dedicated Keyboard Port    │ │
│  └──────────────┘                       │  (Matrix scanning, 5V TTL)  │ │
│                                         └─────────────────────────────┘ │
│  ┌──────────────┐   DE-9 / Analog      ┌─────────────────────────────┐ │
│  │   Joystick   │──────────────────────▶│  Game Port (Analog pots)    │ │
│  └──────────────┘                       └─────────────────────────────┘ │
│                                                                         │
│  ┌──────────────┐   RS-232 Serial      ┌─────────────────────────────┐ │
│  │    Mouse     │──────────────────────▶│  Serial Port (9600 baud)    │ │
│  └──────────────┘                       └─────────────────────────────┘ │
│                                                                         │
│  ┌──────────────┐   Proprietary        ┌─────────────────────────────┐ │
│  │   Tablet     │──────────────────────▶│  Expansion Card Needed      │ │
│  └──────────────┘                       └─────────────────────────────┘ │
└─────────────────────────────────────────────────────────────────────────┘

Problems:
• Each device type needed different interface hardware
• No standard connectors - endless adapters
• Keyboard directly connected to CPU matrix scanning (interrupt intensive)
• Mouse required serial port (expensive UART chip)
• No hot-plugging - power off to connect/disconnect
• No device identification - manual configuration required
```

### The ADB Solution (1986)

Apple's solution was elegant: a single 4-wire serial bus connecting all input devices:

```
Apple Desktop Bus Architecture:
┌─────────────────────────────────────────────────────────────────────────┐
│                          ADB BUS TOPOLOGY                               │
│                                                                         │
│    ┌─────────────────────────────────────────────────────────────┐     │
│    │                      ADB Cable (4 wires)                    │     │
│    │   ┌───────────────────────────────────────────────────┐     │     │
│    │   │  Data (bidirectional)  ────────────────────────   │     │     │
│    │   │  +5V Power             ────────────────────────   │     │     │
│    │   │  Ground                ────────────────────────   │     │     │
│    │   │  Power-On Reset        ────────────────────────   │     │     │
│    │   └───────────────────────────────────────────────────┘     │     │
│    └─────────────────────────────────────────────────────────────┘     │
│         │            │            │            │                        │
│    ┌────┴────┐  ┌────┴────┐  ┌────┴────┐  ┌────┴────┐                  │
│    │Keyboard │  │  Mouse  │  │ Tablet  │  │  More   │                  │
│    │ Addr=2  │  │ Addr=3  │  │ Addr=4  │  │Devices  │                  │
│    │ μC=8048 │  │ μC=8048 │  │ μC=...  │  │ ...     │                  │
│    └─────────┘  └─────────┘  └─────────┘  └─────────┘                  │
│                                                                         │
│    Daisy-chain through devices (no termination needed)                  │
└─────────────────────────────────────────────────────────────────────────┘

ADB Advantages:
• Single 4-pin mini-DIN connector for ALL input devices
• Hot-pluggable (uncommon in home computers of the era)
• Self-identifying devices via handler ID
• Daisy-chain topology - 16 addresses, multiple devices
• Low cost - simple serial protocol, minimal hardware
• Bus-powered devices (500mA total budget)
• Built-in microcontroller offloads CPU from scanning
```

### The ADB Protocol

ADB uses an asynchronous serial protocol with the computer as bus master:

```
ADB Signal Timing:
┌─────────────────────────────────────────────────────────────────────────┐
│                      COMMAND/DATA TRANSMISSION                          │
│                                                                         │
│                 Attention   Sync   Command Byte    Stop                 │
│    ───┐         ┌─────────┐      ┌───┬───┬───┬───┐                     │
│       │         │         │      │ 0 │ 1 │ 0 │ 1 │   ┌──               │
│       │         │         │      │   │   │   │   │   │                  │
│       └─────────┘         └──────┴───┴───┴───┴───┴───┘                  │
│       │← 800μs →│← 70μs →│       ← 8 bits data →                       │
│                                                                         │
│    Bit Cell Timing:                                                     │
│    ┌────────────────────────────────────────────────────────────────┐  │
│    │  "0" Bit:           "1" Bit:           Stop Bit:               │  │
│    │  ───┐     ┌───      ───┐   ┌───────   ───────┐   ┌──          │  │
│    │     │     │            │   │                 │   │            │  │
│    │     └─────┘            └───┘                 └───┘            │  │
│    │   35μs 65μs          65μs 35μs            70μs ~0μs           │  │
│    └────────────────────────────────────────────────────────────────┘  │
│                                                                         │
│    Service Request (SRQ):                                               │
│    • Device pulls line low during stop bit to signal data ready        │
│    • Computer polls with Talk commands to retrieve data                │
└─────────────────────────────────────────────────────────────────────────┘
```

### Why This Architecture Matters

```
Comparison: Serial Port Mouse vs ADB Mouse

RS-232 Serial Mouse:                    ADB Mouse:
┌─────────────────────────┐            ┌─────────────────────────┐
│  UART Chip (6551/8250)  │            │  ADB GLU (single chip)  │
│  • 8 data + handshake   │            │  • 4 wires total        │
│  • $10-20 per port      │            │  • ~$3 integrated       │
│  • Consumes serial port │            │  • Multiple devices     │
│  • Manual baud setup    │            │  • Auto-configuration   │
│  • No device ID         │            │  • Device identification│
└─────────────────────────┘            └─────────────────────────┘

Result: ADB enabled the IIGS and Macintosh II to ship with
built-in support for modern input devices at minimal cost.
```

## Purpose

The ADB (Apple Desktop Bus) Manager controls input devices:
- Keyboard communication and key code translation
- Mouse/trackball handling with delta motion
- Graphics tablets with absolute positioning
- Service Request (SRQ) polling for asynchronous events
- Device data transfer via 4-register model
- Keyboard microcontroller communication

## Architecture

### Hardware Block Diagram

```
ADB Hardware Architecture in Apple IIGS:
┌─────────────────────────────────────────────────────────────────────────┐
│                          APPLE IIGS MOTHERBOARD                         │
│                                                                         │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │                           65C816 CPU                             │   │
│  │                      (16-bit, 2.8 MHz)                           │   │
│  └───────────────────────────────┬─────────────────────────────────┘   │
│                                  │ System Bus                           │
│                                  ▼                                      │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │                         MEGA II Chip                             │   │
│  │              (Apple IIe compatibility + I/O)                     │   │
│  └───────────────────────────────┬─────────────────────────────────┘   │
│                                  │                                      │
│                                  ▼                                      │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │                   ADB GLU (General Logic Unit)                   │   │
│  │  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────────┐  │   │
│  │  │   TX/RX     │  │  Protocol   │  │   SRQ Detection         │  │   │
│  │  │   Shift     │  │  State      │  │   & Polling             │  │   │
│  │  │   Register  │  │  Machine    │  │                         │  │   │
│  │  └─────────────┘  └─────────────┘  └─────────────────────────┘  │   │
│  └───────────────────────────────┬─────────────────────────────────┘   │
│                                  │ ADB Bus (4 wires)                    │
│                                  ▼                                      │
│  ══════════════════════════════════════════════════════════════════    │
│        │                    │                    │                      │
│        ▼                    ▼                    ▼                      │
│  ┌───────────┐        ┌───────────┐        ┌───────────┐               │
│  │ KEYBOARD  │        │   MOUSE   │        │  TABLET   │               │
│  │┌─────────┐│        │┌─────────┐│        │┌─────────┐│               │
│  ││  8048   ││        ││  8048   ││        ││  μC     ││               │
│  ││  μC     ││        ││  μC     ││        ││         ││               │
│  │└─────────┘│        │└─────────┘│        │└─────────┘│               │
│  │ • Matrix │        │ • Encoder │        │ • Coords  │               │
│  │ • Repeat │        │ • Button  │        │ • Pressure│               │
│  │ • LEDs   │        │ • Deltas  │        │           │               │
│  └───────────┘        └───────────┘        └───────────┘               │
└─────────────────────────────────────────────────────────────────────────┘
```

### ADB Device Register Model

Every ADB device exposes 4 registers accessible via Talk/Listen commands:

```
ADB Device Register Layout:
┌─────────────────────────────────────────────────────────────────────────┐
│                    STANDARD ADB DEVICE REGISTERS                        │
│                                                                         │
│  Register 0: Device Data (application-specific)                         │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │ Keyboard: Key codes   Mouse: Motion deltas   Tablet: Position   │   │
│  └─────────────────────────────────────────────────────────────────┘   │
│                                                                         │
│  Register 1: Reserved (device-specific extensions)                      │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │ Usually unused or device-specific configuration                  │   │
│  └─────────────────────────────────────────────────────────────────┘   │
│                                                                         │
│  Register 2: Device-Specific Status                                     │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │ Keyboard: LED state, Modifier status                             │   │
│  │ Mouse: Button count, Enhanced features                           │   │
│  └─────────────────────────────────────────────────────────────────┘   │
│                                                                         │
│  Register 3: Address/Handler Configuration                              │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │ Bits 0-3:  Device Address (0-15)                                 │   │
│  │ Bits 4-7:  Reserved                                              │   │
│  │ Bits 8-15: Handler ID (device type identifier)                   │   │
│  └─────────────────────────────────────────────────────────────────┘   │
└─────────────────────────────────────────────────────────────────────────┘

ADB Command Format (single byte):
┌─────────────────────────────────────────────────────────────────────────┐
│  Bit 7  │  Bit 6  │  Bit 5  │  Bit 4  │  Bit 3  │  Bit 2-0            │
├─────────┴─────────┴─────────┴─────────┼─────────┼─────────────────────┤
│         Device Address (0-15)         │   Cmd   │  Register Number    │
│                                       │  0=Res  │  0, 1, 2, or 3      │
│                                       │  1=Flsh │                     │
│                                       │  2=Lstn │                     │
│                                       │  3=Talk │                     │
└───────────────────────────────────────┴─────────┴─────────────────────┘

Examples:
  $2C = Talk Register 0 from device address 2 (keyboard)
  $38 = Listen Register 0 to device address 3 (mouse)
  $3F = Talk Register 3 from device address 3 (get handler ID)
```

### Device Addresses

| Address | Default Device | Handler ID Range |
|---------|----------------|------------------|
| 0 | Reserved (host) | - |
| 1 | Reserved | - |
| 2 | Keyboard | $01-$03 |
| 3 | Mouse | $01-$04 |
| 4-7 | Additional devices | Varies |
| 8-14 | Reserved for future | - |
| 15 | Broadcast (all devices) | - |

## Entry Points

| Address | Name | Purpose |
|---------|------|---------|
| $E10900 | ADB_DISPATCH | ADB Manager dispatch vector |

## Function Reference

### Standard Tool Functions

| Function | Number | Stack Frame |
|----------|--------|-------------|
| ADBBootInit | $0109 | Boot-time initialization |
| ADBStartup | $0209 | Start ADB Manager |
| ADBShutDown | $0309 | Shut down ADB Manager |
| ADBVersion | $0409 | Get version number |
| ADBReset | $0509 | Reset ADB bus |
| ADBStatus | $0609 | Get ADB status |

### Device Communication Functions

#### SendInfo ($0909) - Send Data to ADB Device

```
Stack Frame (SendInfo $0909):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Data Length (Word)        │ SP+14  │ Number of bytes to send          │
├─────────────────────────────────────────────────────────────────────────┤
│  Data Buffer Ptr (Long)    │ SP+10  │ Pointer to data bytes            │
├─────────────────────────────────────────────────────────────────────────┤
│  Command (Word)            │ SP+08  │ ADB command byte                 │
├─────────────────────────────────────────────────────────────────────────┤
│  Device Address (Word)     │ SP+06  │ ADB device address (0-15)        │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)  │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  Previous Bank (1 byte)    │ SP+02  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

Output: A = Error code (0 = success)
```

#### SyncADBReceive ($0B09) - Synchronous Receive

```
Stack Frame (SyncADBReceive $0B09):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Result: Bytes Received    │ SP+16  │ ◄ OUTPUT: actual byte count      │
├─────────────────────────────────────────────────────────────────────────┤
│  Buffer Size (Word)        │ SP+14  │ Maximum bytes to receive         │
├─────────────────────────────────────────────────────────────────────────┤
│  Data Buffer Ptr (Long)    │ SP+10  │ Pointer to receive buffer        │
├─────────────────────────────────────────────────────────────────────────┤
│  Command (Word)            │ SP+08  │ ADB Talk command                 │
├─────────────────────────────────────────────────────────────────────────┤
│  Device Address (Word)     │ SP+06  │ ADB device address               │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)  │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  Previous Bank (1 byte)    │ SP+02  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

Behavior: Blocks until data received or timeout (260ms default)
```

#### AsyncADBReceive ($0A09) - Asynchronous Receive

```
Stack Frame (AsyncADBReceive $0A09):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Completion Routine (Long) │ SP+10  │ Address called when data ready   │
├─────────────────────────────────────────────────────────────────────────┤
│  Command (Word)            │ SP+08  │ ADB Talk command                 │
├─────────────────────────────────────────────────────────────────────────┤
│  Device Address (Word)     │ SP+06  │ ADB device address               │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)  │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

Completion Routine receives:
  A = Number of bytes received
  X = Low word of data buffer pointer
  Y = High word of data buffer pointer
```

### Absolute Positioning Functions

For graphics tablets and digitizers:

| Function | Number | Description |
|----------|--------|-------------|
| AbsOn | $0C09 | Enable absolute mode |
| AbsOff | $0D09 | Disable absolute mode |
| ReadAbs | $0E09 | Read absolute position |
| SetAbsScale | $0F09 | Set coordinate scale |
| GetAbsScale | $1009 | Get coordinate scale |

```
Absolute vs Relative Mode:
┌─────────────────────────────────────────────────────────────────────────┐
│                          POINTING DEVICE MODES                          │
│                                                                         │
│  Relative Mode (Mouse):         Absolute Mode (Tablet):                 │
│  ┌─────────────────────┐       ┌─────────────────────────────────────┐ │
│  │ Device sends deltas │       │ Device sends actual coordinates     │ │
│  │ (ΔX, ΔY)           │       │ (X, Y) mapped to tablet surface     │ │
│  │                     │       │                                     │ │
│  │ Cursor moves from   │       │ Cursor position = tablet position   │ │
│  │ current position    │       │ (1:1 mapping or scaled)             │ │
│  │ by delta amount     │       │                                     │ │
│  └─────────────────────┘       └─────────────────────────────────────┘ │
│                                                                         │
│  SetAbsScale Parameters:                                                │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │  X Scale = Screen Width (e.g., 640 for SHR mode)                │   │
│  │  Y Scale = Screen Height (e.g., 200 for SHR mode)               │   │
│  │                                                                  │   │
│  │  Tablet coordinates 0..16383 mapped to 0..Scale-1               │   │
│  └─────────────────────────────────────────────────────────────────┘   │
└─────────────────────────────────────────────────────────────────────────┘
```

### Service Request Handling

| Function | Number | Description |
|----------|--------|-------------|
| SRQPoll | $1109 | Poll for service requests |
| SRQRemove | $1209 | Remove SRQ handler |
| ClearSRQTable | $1309 | Clear SRQ table |

### Keyboard Microcontroller Access

| Function | Number | Description |
|----------|--------|-------------|
| ReadKeyMicroData | $1409 | Read keyboard μC data register |
| ReadKeyMicroMem | $1509 | Read keyboard μC memory |
| GetABSCData | $1609 | Get absolute cursor data |

## Data Structures

### Keyboard Register 0 Data (Key Codes)

```
Keyboard Data Format (Register 0):
┌─────────────────────────────────────────────────────────────────────────┐
│  Byte 0 (First Key)                  Byte 1 (Second Key)               │
│  ┌───┬───────────────────────┐      ┌───┬───────────────────────┐      │
│  │ R │   Key Code (0-127)    │      │ R │   Key Code (0-127)    │      │
│  └───┴───────────────────────┘      └───┴───────────────────────┘      │
│    │                                   │                                │
│    └── Release bit:                    └── Release bit:                 │
│        0 = Key pressed (make)              0 = Key pressed              │
│        1 = Key released (break)            1 = Key released             │
│                                                                         │
│  Key Code Examples:                                                     │
│  ┌──────────────────────────────────────────────────────────────────┐  │
│  │  $00 = 'A'          $0C = 'Q'          $24 = Return             │  │
│  │  $01 = 'S'          $0D = 'W'          $30 = Tab                │  │
│  │  $02 = 'D'          $0E = 'E'          $31 = Space              │  │
│  │  $03 = 'F'          $0F = 'R'          $33 = Delete             │  │
│  │  ...                ...                ...                       │  │
│  │  $38 = Left Shift   $3A = Left Option  $37 = Command (Apple)    │  │
│  │  $3C = Right Shift  $3D = Right Option $36 = Control            │  │
│  └──────────────────────────────────────────────────────────────────┘  │
│                                                                         │
│  Note: $FF in a key position means no key (only one key pressed)       │
└─────────────────────────────────────────────────────────────────────────┘
```

### Mouse Register 0 Data (Motion)

```
Mouse Data Format (Register 0):
┌─────────────────────────────────────────────────────────────────────────┐
│         Byte 0 (Y motion)                  Byte 1 (X motion)           │
│  ┌───┬───────────────────────┐      ┌───┬───────────────────────┐      │
│  │ B │  Y Delta (signed 7)   │      │ 1 │  X Delta (signed 7)   │      │
│  └───┴───────────────────────┘      └───┴───────────────────────┘      │
│    │                                   │                                │
│    └── Button state:                   └── Always 1 (data valid)        │
│        0 = Button down                                                  │
│        1 = Button up                                                    │
│                                                                         │
│  Delta Values (-63 to +63):                                            │
│  ┌──────────────────────────────────────────────────────────────────┐  │
│  │  Positive = Down/Right movement                                  │  │
│  │  Negative = Up/Left movement                                     │  │
│  │  7-bit two's complement: $3F = +63, $41 = -63                   │  │
│  └──────────────────────────────────────────────────────────────────┘  │
│                                                                         │
│  Extended Mouse (Handler $02) adds:                                     │
│  - Second button support                                                │
│  - Scroll wheel data                                                   │
│  - Higher resolution deltas                                            │
└─────────────────────────────────────────────────────────────────────────┘
```

### Device Register 3 (Address/Handler)

```
Register 3 Format (All Devices):
┌─────────────────────────────────────────────────────────────────────────┐
│         Byte 0 (Address)                   Byte 1 (Handler ID)         │
│  ┌───────────────────────────┐      ┌───────────────────────────┐      │
│  │  0 0 0 0 │  Addr (0-15)   │      │     Handler ID (1-255)    │      │
│  └───────────────────────────┘      └───────────────────────────┘      │
│                                                                         │
│  Handler IDs identify device capabilities:                              │
│  ┌──────────────────────────────────────────────────────────────────┐  │
│  │  Keyboards:                                                      │  │
│  │    $01 = Apple Standard Keyboard (ADB Keyboard)                  │  │
│  │    $02 = Apple Extended Keyboard (function keys, keypad)         │  │
│  │    $03 = ISO keyboard variant                                    │  │
│  │                                                                  │  │
│  │  Pointing Devices:                                               │  │
│  │    $01 = Apple Desktop Bus Mouse (100 dpi)                       │  │
│  │    $02 = Extended Mouse (button 2, higher resolution)            │  │
│  │    $03 = Mouse with scroll wheel                                 │  │
│  │    $3A = Graphics tablet (Wacom, etc.)                          │  │
│  │    $38 = Trackball                                              │  │
│  └──────────────────────────────────────────────────────────────────┘  │
│                                                                         │
│  Address Change Protocol:                                               │
│  1. Talk Register 3 to get current address/handler                      │
│  2. Listen Register 3 with new address (same handler)                   │
│  3. Device moves to new address                                         │
│  This allows resolving address conflicts when multiple same-type        │
│  devices are connected (e.g., two mice)                                │
└─────────────────────────────────────────────────────────────────────────┘
```

## ADB Commands Reference

| Command | Code | Register | Description |
|---------|------|----------|-------------|
| SendReset | $00 | - | Reset all devices |
| Flush | $01 | - | Clear device buffer |
| Listen R0 | $08 | 0 | Send data to Register 0 |
| Listen R1 | $09 | 1 | Send data to Register 1 |
| Listen R2 | $0A | 2 | Send data to Register 2 |
| Listen R3 | $0B | 3 | Send data to Register 3 |
| Talk R0 | $0C | 0 | Read data from Register 0 |
| Talk R1 | $0D | 1 | Read data from Register 1 |
| Talk R2 | $0E | 2 | Read data from Register 2 |
| Talk R3 | $0F | 3 | Read data from Register 3 |

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0000 | noError | Success |
| $0901 | adbTimeout | Device did not respond (260ms timeout) |
| $0902 | adbBadAddress | Invalid device address (>15) |
| $0903 | adbBusErr | Bus error (collision or hardware fault) |
| $0904 | adbNoDevice | No device at specified address |
| $0905 | adbBadCmd | Invalid ADB command code |

## Source Correlation

### Source Files

| File | Content |
|------|---------|
| `(GS/OS toolbox source)` | Complete ADB Manager implementation |

### Key Labels (from ROM disassembly)

| Label | Address | Purpose |
|-------|---------|---------|
| ADBInit | $FCC000 | Initialization entry |
| ADBCmd | $FCC080 | Command processor |
| SRQHandler | $FCC200 | SRQ interrupt handler |
| KeyMicro | $FCC400 | Keyboard μC interface |

### Build Configuration

```
Assembler: AsmIIGS
Linker: LinkIIGS
Target Segment: bankFC
Origin: $FCC000
Size: 4096 bytes ($1000)
```

## Usage Examples

### Polling Keyboard for Key Data

```asm
;=============================================================================
; Poll keyboard and process key codes
; Returns: KeyCode = ADB key code, KeyState = up/down
;=============================================================================
PollKeyboard:
        ; Talk Register 0 from keyboard (address 2)
        pha                         ; Space for bytes received
        PushWord #8                 ; Buffer size
        PushLong #KeyBuffer         ; Data buffer
        PushWord #$2C               ; Command: Talk R0 (addr 2)
        PushWord #2                 ; Device address
        _SyncADBReceive
        pla                         ; Bytes received
        bcs @error

        cmp #0
        beq @noKey                  ; No key data available

        ; Process first key
        lda KeyBuffer
        cmp #$FF                    ; $FF means no key
        beq @noKey

        and #$7F                    ; Extract key code (bits 0-6)
        sta KeyCode

        lda KeyBuffer
        and #$80                    ; Extract release bit (bit 7)
        sta KeyState                ; 0=pressed, $80=released
        rts

@noKey: lda #$FF
        sta KeyCode
        rts

@error: ; Handle error in A
        rts

KeyBuffer:  ds 8                    ; ADB receive buffer
KeyCode:    ds 2
KeyState:   ds 2
```

### Reading Mouse Motion

```asm
;=============================================================================
; Read mouse motion deltas and button state
; Returns: MouseX/MouseY = deltas, MouseButton = state
;=============================================================================
ReadMouse:
        pha                         ; Space for bytes received
        PushWord #8                 ; Buffer size
        PushLong #MouseBuffer       ; Data buffer
        PushWord #$3C               ; Command: Talk R0 (addr 3)
        PushWord #3                 ; Device address (mouse)
        _SyncADBReceive
        pla
        bcs @error

        cmp #0
        beq @noData                 ; No motion to report

        ; Extract X delta (byte 1, bits 0-6, signed)
        lda MouseBuffer+1
        and #$7F
        bit MouseBuffer+1
        bpl @xPositive
        ora #$FF80                  ; Sign extend negative
@xPositive:
        sta MouseX

        ; Extract Y delta (byte 0, bits 0-6, signed)
        lda MouseBuffer
        and #$7F
        bit MouseBuffer
        bpl @yPositive
        ora #$FF80                  ; Sign extend negative
@yPositive:
        sta MouseY

        ; Extract button state (byte 0, bit 7)
        lda MouseBuffer
        and #$80
        eor #$80                    ; Invert: 0=up, $80=down
        sta MouseButton
        rts

@noData:
        stz MouseX
        stz MouseY
        rts

@error: rts

MouseBuffer:    ds 8
MouseX:         ds 2
MouseY:         ds 2
MouseButton:    ds 2
```

### Setting Up Tablet for Absolute Mode

```asm
;=============================================================================
; Initialize graphics tablet for absolute positioning
;=============================================================================
InitTablet:
        ; Enable absolute mode
        _AbsOn
        bcs @error

        ; Set scale to match 640x200 SHR screen
        PushWord #640               ; X scale (screen width)
        PushWord #200               ; Y scale (screen height)
        _SetAbsScale
        bcs @error

        rts

@error: ; Handle error
        rts

;=============================================================================
; Read tablet position and convert to screen coordinates
;=============================================================================
ReadTabletPosition:
        pha                         ; Space for Y position
        pha                         ; Space for X position
        _ReadAbs
        pla
        sta TabletX                 ; Already scaled to screen coords
        pla
        sta TabletY
        rts

TabletX:    ds 2
TabletY:    ds 2
```

### Identifying Connected Devices

```asm
;=============================================================================
; Scan ADB bus and identify all connected devices
;=============================================================================
ScanADBDevices:
        ldx #2                      ; Start at address 2 (0,1 reserved)

@scanLoop:
        phx

        ; Read Register 3 to get device info
        pha                         ; Space for bytes received
        PushWord #8                 ; Buffer size
        PushLong #ScanBuffer        ; Data buffer
        phx                         ; Command: Talk R3 from current addr
        lda #$0F                    ; Talk R3 opcode
        ora 1,s                     ; OR in address << 4 would be here
        ; Actually construct proper command
        txa
        asl
        asl
        asl
        asl
        ora #$0F                    ; Talk R3
        sta 3,s
        phx                         ; Device address
        _SyncADBReceive
        pla                         ; Bytes received
        bcs @noDevice

        cmp #0
        beq @noDevice

        ; Device found - ScanBuffer has address/handler
        ; Byte 0 = address, Byte 1 = handler ID
        plx

        ; Store device info
        lda ScanBuffer+1            ; Handler ID
        sta DeviceHandlers,x

        bra @nextAddr

@noDevice:
        plx
        lda #0
        sta DeviceHandlers,x        ; No device at this address

@nextAddr:
        inx
        cpx #16                     ; Check addresses 2-15
        bcc @scanLoop

        rts

ScanBuffer:     ds 8
DeviceHandlers: ds 16               ; Handler ID for each address (0=none)
```

## Cross-References

### Calls Made (External)

| Target | Purpose |
|--------|---------|
| Misc Tools ($03) | Interrupt vector management |

### Tools That Use ADB Manager

- **Event Manager ($06)** - Translates ADB data to keyboard/mouse events
- **Window Manager ($0E)** - Cursor tracking and positioning
- **Control Panel** - Device configuration and testing

## Hardware Notes

### ADB GLU Chip

The General Logic Unit handles:
- Bus protocol timing (attention, sync, bit cells)
- Automatic service request detection
- Optional auto-polling (polls keyboard/mouse continuously)
- Data buffering for CPU

### Keyboard Microcontroller

The 8048/8042 microcontroller in the keyboard:
- Scans 8x16 key matrix at ~60Hz
- Implements key repeat (initial delay + repeat rate)
- Controls Caps Lock and Num Lock LEDs
- Handles Power key for soft power control
- Buffers up to 8 key events

### Bus Electrical Characteristics

| Parameter | Value |
|-----------|-------|
| Voltage | +5V ±5% |
| Current | 500mA total bus budget |
| Data rate | ~10 Kbps |
| Cable length | 5m maximum |
| Devices | 16 addresses max |

---
*Documentation Version: 2.0*
*Last Updated: 2026-01-26*
