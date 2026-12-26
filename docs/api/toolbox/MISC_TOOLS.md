# Misc Tools Component Documentation

## Overview

| Property | Value |
|----------|-------|
| Component | Misc Tools |
| Tool Number | $03 |
| Location | Bank $FE, Offset $9200 |
| Address Range | $FE9200 - $FEA1FF |
| Size | 4,096 bytes (4KB) |
| ROM Versions | ROM01, ROM3 |

## Historical Context: The "Junk Drawer" Tool

### Every System Needs a Miscellaneous Drawer

```
The Problem of Utility Functions:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Early Operating Systems (1970s-1980s):                            │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   UNIX: "Everything is a file" → utility programs in /bin   │   │
│   │         - Each utility is a separate program                │   │
│   │         - Spawning processes is expensive                   │   │
│   │         - Fine for mainframes, not for 8/16-bit             │   │
│   │                                                             │   │
│   │   Apple II: No OS services, every program writes its own:   │   │
│   │         - Sound routine                                     │   │
│   │         - String handling                                   │   │
│   │         - Timer code                                        │   │
│   │         - Massive code duplication!                         │   │
│   │                                                             │   │
│   │   Macintosh: Toolbox has "Toolbox Utilities" chapter        │   │
│   │         - Random collection of useful stuff                 │   │
│   │         - Date/time, bit manipulation, string compare       │   │
│   │         - If it doesn't fit elsewhere, put it here          │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Apple IIGS: Misc Tools = "Toolbox Utilities" + System Services    │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### Battery-Backed RAM: Persistent Settings Without Files

```
The BRAM Innovation:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Before BRAM (Apple II, early PCs):                                │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │   Settings stored in files:                                 │   │
│   │   • CONFIG.SYS, AUTOEXEC.BAT                                │   │
│   │   • Must boot from disk to read                             │   │
│   │   • If disk fails, all settings lost                        │   │
│   │                                                             │   │
│   │   Or no persistent settings at all:                         │   │
│   │   • Configure slots every boot                              │   │
│   │   • Set colors every time                                   │   │
│   │   • Remember your preferences mentally!                     │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Apple IIGS BRAM (256 bytes, battery-backed):                      │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   ┌─────────────────────────────────────────────────────┐   │   │
│   │   │  $00-$07: Slot 1-7 Configuration                    │   │   │
│   │   │  $08:     Display (40/80 col, colors)               │   │   │
│   │   │  $09:     Sound (volume, pitch)                     │   │   │
│   │   │  $0A:     Language (0=English, etc.)                │   │   │
│   │   │  $0B:     RAM Disk size                             │   │   │
│   │   │  $0C-$0F: System speed, startup options             │   │   │
│   │   │  $10-$FF: Further system parameters; $FC-$FF is a   │   │   │
│   │   │           checksum (the clock is a separate chip)   │   │   │
│   │   └─────────────────────────────────────────────────────┘   │   │
│   │                                                             │   │
│   │   Powered by lithium battery on motherboard                 │   │
│   │   Settings survive power off for 5+ years                   │   │
│   │   No disk access needed to read configuration!              │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### Heartbeat Tasks: The Predecessor to Modern Timers

```
Periodic Task Scheduling:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Without Heartbeat Tasks:                                          │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   Application Event Loop (busy polling):                    │   │
│   │   ┌─────────────────────────────────────────────────────┐   │   │
│   │   │  LOOP:                                              │   │   │
│   │   │    Check time - is 1 second elapsed?                │   │   │
│   │   │      If yes: Update clock display                   │   │   │
│   │   │    Check time - is 5 seconds elapsed?               │   │   │
│   │   │      If yes: Auto-save document                     │   │   │
│   │   │    Check time - is 100ms elapsed?                   │   │   │
│   │   │      If yes: Animate cursor                         │   │   │
│   │   │    Check for events...                              │   │   │
│   │   │    GOTO LOOP                                        │   │   │
│   │   └─────────────────────────────────────────────────────┘   │   │
│   │                                                             │   │
│   │   Every app must handle ALL timing itself!                  │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   With Heartbeat Tasks (Misc Tools):                                │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   VBL Interrupt (60 Hz):                                    │   │
│   │   ┌─────────────────────────────────────────────────────┐   │   │
│   │   │  FOR each heartbeat task:                           │   │   │
│   │   │    Decrement hbCount                                │   │   │
│   │   │    IF hbCount = 0:                                  │   │   │
│   │   │      Call hbProc                                    │   │   │
│   │   │      hbCount = hbReload                             │   │   │
│   │   │  NEXT                                               │   │   │
│   │   └─────────────────────────────────────────────────────┘   │   │
│   │                                                             │   │
│   │   Application just registers tasks, system handles timing! │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### Munger: The Swiss Army Knife of String Functions

```
Why "Munger"?
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   The Macintosh Toolbox introduced "Munger" in 1984                 │
│   (from slang "munge" = transform data)                             │
│                                                                     │
│   ONE function that does MANY string operations:                    │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   Operation              │ Target Len │ Replace Len │ Ptr   │   │
│   │   ───────────────────────┼────────────┼─────────────┼───────│   │
│   │   SEARCH only            │    > 0     │    any      │  NIL  │   │
│   │   INSERT at offset       │    = 0     │    > 0      │ valid │   │
│   │   DELETE target          │    > 0     │    = 0      │ valid │   │
│   │   FIND and REPLACE       │    > 0     │    > 0      │ valid │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Without Munger, you'd need 4+ separate functions!                │
│   Macintosh philosophy: Fewer API calls, more powerful calls       │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

## Purpose

Misc Tools provides essential system utility functions:
- Battery RAM (BRAM) parameter access
- Interrupt vector management
- Heartbeat task scheduling
- String manipulation (Munger)
- Data packing/unpacking
- System timing utilities
- Queue management

## Function Reference

Call numbers follow the Misc Tools dispatch table (tool set 3): function `$nn`
is called as `$nn03`. Functions 7 and 8 are reserved, and `$2D` is an internal
entry (mouse initialisation for BASIC) rather than an application call.

### Housekeeping

| Function | Number | Description |
|----------|--------|-------------|
| MTBootInit | $0103 | Boot-time initialization |
| MTStartup | $0203 | Start Misc Tools |
| MTShutDown | $0303 | Shut down Misc Tools |
| MTVersion | $0403 | Get version number |
| MTReset | $0503 | Reset Misc Tools |
| MTStatus | $0603 | Get status |

### Battery RAM and Clock

| Function | Number | Description |
|----------|--------|-------------|
| WriteBRam | $0903 | Write the whole battery RAM from a buffer |
| ReadBRam | $0A03 | Read the whole battery RAM into a buffer |
| WriteBParam | $0B03 | Write one battery RAM parameter |
| ReadBParam | $0C03 | Read one battery RAM parameter |
| ReadTimeHex | $0D03 | Read the clock as binary fields |
| WriteTimeHex | $0E03 | Set the clock from binary fields |
| ReadAsciiTime | $0F03 | Read the clock as an ASCII string |
| ConvSeconds | $3703 | Convert between seconds and date/time forms |

### Interrupt Vectors and Heartbeat

| Function | Number | Description |
|----------|--------|-------------|
| SetVector | $1003 | Set interrupt vector |
| GetVector | $1103 | Get interrupt vector |
| SetHeartBeat | $1203 | Install heartbeat task |
| DelHeartBeat | $1303 | Remove heartbeat task |
| ClrHeartBeat | $1403 | Clear the heartbeat queue |
| IntSource | $2303 | Enable or disable an interrupt source |
| GetIRQEnable | $2903 | Get interrupt enable status |
| SetInterruptState | $3003 | Restore interrupt hardware state |
| GetInterruptState | $3103 | Save interrupt hardware state |
| GetIntStateRecSize | $3203 | Size of the interrupt state record |

### Mouse

| Function | Number | Description |
|----------|--------|-------------|
| ReadMouse | $1703 | Read mouse position and status |
| InitMouse | $1803 | Initialize mouse |
| SetMouse | $1903 | Set mouse mode |
| HomeMouse | $1A03 | Move mouse to minimum clamp |
| ClearMouse | $1B03 | Set mouse position to 0 |
| ClampMouse | $1C03 | Set X and Y clamps |
| GetMouseClamp | $1D03 | Get X and Y clamps |
| PosMouse | $1E03 | Set mouse position |
| ServeMouse | $1F03 | Service mouse interrupt |
| SetAbsClamp | $2A03 | Set absolute device clamps |
| GetAbsClamp | $2B03 | Get absolute device clamps |
| ReadMouse2 | $3303 | Read mouse (second form, added 1989) |

### User IDs

| Function | Number | Description |
|----------|--------|-------------|
| GetNewID | $2003 | Get new user ID |
| DeleteID | $2103 | Delete user ID |
| StatusID | $2203 | Get user ID status |

### Strings and Data

| Function | Number | Description |
|----------|--------|-------------|
| PackBytes | $2603 | Pack data |
| UnPackBytes | $2703 | Unpack data |
| Munger | $2803 | Multi-purpose string manipulation |
| StringToText | $3B03 | Translate 8-bit (Shaston-style) text to text-screen characters |
| VersionString | $3903 | Format a version number as a string |

### System Utilities

| Function | Number | Description |
|----------|--------|-------------|
| SysFailMgr | $1503 | System failure manager |
| GetAddr | $1603 | Get the address of a system parameter |
| FWEntry | $2403 | Call a firmware entry point |
| GetTick | $2503 | Get the tick counter |
| SysBeep | $2C03 | Generate system beep |
| SysBeep2 | $3803 | System beep with a beep type |
| AddToQueue | $2E03 | Add an element to a header-linked queue |
| DeleteFromQueue | $2F03 | Remove an element from such a queue |
| GetCodeResConverter | $3403 | Get the code-resource converter |
| GetROMResource | $3503 | Get a ROM resource |
| ReleaseROMResource | $3603 | Release a ROM resource |
| WaitUntil | $3A03 | Delay until a target time |

There is no TickCount call in Misc Tools. TickCount is the Event Manager call
`$1006`; the Misc Tools equivalent is GetTick, `$2503`.

## Function Details

### WriteBParam ($0B03)

```
Input:  Stack - Parameter value (word)
              - Parameter number (word)
Output: Accumulator - Error code
```

Writes a value to battery-backed RAM. BRAM preserves settings when power is off.

**Common BRAM Parameters:**
| Number | Name | Description |
|--------|------|-------------|
| $00 | Slot 1 Config | Serial port 1 |
| $01 | Slot 2 Config | Serial port 2 |
| $02 | Slot 3 Config | 80-column |
| $03 | Slot 4 Config | Mouse |
| $04 | Slot 5 Config | SmartPort |
| $05 | Slot 6 Config | Disk II |
| $06 | Slot 7 Config | AppleTalk |
| $08 | Display Config | Monitor settings |
| $09 | Sound Config | Volume/pitch |
| $0A | Language | System language |
| $0B | RAM Disk | RAM disk size |

### ReadBParam ($0C03)

```
Input:  Stack - Parameter number (word)
Output: Stack - Parameter value (word)
        Accumulator - Error code
```

Reads a value from battery-backed RAM.

### SetVector ($1003)

```
Input:  Stack - Vector number (word)
              - New vector address (long)
Output: Accumulator - Error code
```

Sets an interrupt or system vector.

**Vector Numbers:**
| Number | Name | Description |
|--------|------|-------------|
| $01 | COP | COP instruction |
| $02 | BRK | BRK instruction |
| $03 | ABORT | Abort |
| $04 | NMI | Non-maskable interrupt |
| $05 | IRQ | Maskable interrupt |
| $06 | VBL | Vertical blank |
| $07 | 1-Second | 1-second interrupt |
| $08 | Keyboard | Keyboard interrupt |
| $09 | ADB | ADB data interrupt |
| $0A | Sound | Sound interrupt |
| $0B | Desk Acc | Desk accessory |
| $0C | FlushBuffer | Flush buffer |
| $0D | Mouse | Mouse movement |
| $0E | AppleTalk | AppleTalk |
| $0F | Serial | Serial I/O |

### GetVector ($1103)

```
Input:  Stack - Vector number (word)
Output: Stack - Vector address (long)
        Accumulator - Error code
```

Returns the current address for a system vector.

### SetHeartBeat ($1203)

```
Input:  Stack - Task record pointer (long)
Output: Accumulator - Error code
```

Installs a heartbeat task that runs at 60Hz (every VBL).

**Heartbeat Task Record:**
| Offset | Size | Name | Description |
|--------|------|------|-------------|
| $00 | 4 | hbNext | Next task pointer |
| $04 | 2 | hbCount | Countdown value |
| $06 | 2 | hbReload | Reload value |
| $08 | 4 | hbProc | Task procedure |

The task procedure is called when hbCount reaches zero. hbCount is then reloaded from hbReload.

### DelHeartBeat ($1303)

```
Input:  Stack - Task record pointer (long)
Output: Accumulator - Error code
```

Removes a previously installed heartbeat task.

### Munger ($2803)

```
Input:  Stack - Dest ptr (long)
              - Dest offset (word)
              - Dest length (word)
              - Target ptr (long) - string to find
              - Target length (word)
              - Replace ptr (long) - replacement string
              - Replace length (word)
Output: Stack - Result offset (word)
        Accumulator - Error code
```

Powerful string manipulation function:
- Find and replace substrings
- Insert strings
- Delete substrings
- Search for patterns

**Munger Operations:**
- If target length = 0: Insert replace at dest offset
- If replace length = 0: Delete target from dest
- If both > 0: Find target, replace with replace string
- If replace ptr = 0: Just search, return offset

### PackBytes ($2603)

```
Input:  Stack - Source ptr (long)
              - Source length (word)
              - Dest ptr (long)
              - Dest buffer size (word)
Output: Stack - Packed size (word)
        Accumulator - Error code
```

Compresses data using Run-Length Encoding (RLE). Repeated bytes are encoded as escape + count + byte.

### UnPackBytes ($2703)

```
Input:  Stack - Source ptr (long)
              - Source length (word)
              - Dest ptr (long)
              - Dest buffer size (word)
Output: Stack - Unpacked size (word)
        Accumulator - Error code
```

Decompresses RLE-packed data.

### SysBeep ($2C03)

```
Input:  None
Output: Accumulator - Error code
```

Generates the system alert sound.

### GetNewID ($2003)

```
Input:  Stack - ID type (word)
Output: Stack - New user ID (word)
        Accumulator - Error code
```

Allocates a new user ID for memory ownership tracking.

**ID Types:**
| Type | Description |
|------|-------------|
| $1000 | Application |
| $2000 | Desk Accessory |
| $4000 | System |
| $8000 | Privileged |

### DeleteID ($2103)

```
Input:  Stack - User ID (word)
Output: Accumulator - Error code
```

Releases a user ID when application terminates.

## Data Structures

### Heartbeat Task Record

```
Heartbeat Task Record (12 bytes):
┌────────────────────────────────────────────────────────────────────┐
│  Offset   │ Size │ Name      │ Description                        │
├───────────┼──────┼───────────┼────────────────────────────────────┤
│  +$00     │  4   │ hbNext    │ Pointer to next task (linked list) │
│  +$04     │  2   │ hbCount   │ Current countdown (decrements)     │
│  +$06     │  2   │ hbReload  │ Reset value when fired             │
│  +$08     │  4   │ hbAddr    │ JSL address of task routine        │
├───────────┴──────┴───────────┴────────────────────────────────────┤
│  Total Size: 12 bytes                                             │
└────────────────────────────────────────────────────────────────────┘

Linked List Structure:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   HeartbeatHead → ┌─────────────┐    ┌─────────────┐    ┌─────┐    │
│                   │ Task A      │───►│ Task B      │───►│ NIL │    │
│                   │ Count: 60   │    │ Count: 1    │    └─────┘    │
│                   │ Reload: 60  │    │ Reload: 1   │               │
│                   │ Addr: $xx   │    │ Addr: $yy   │               │
│                   └─────────────┘    └─────────────┘               │
│                                                                     │
│   Task A: Fires every 60 ticks (1 second)                          │
│   Task B: Fires every tick (16.67ms) - animation, cursor blink     │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘

Timing Examples:
┌──────────────────────────────────────────────────────────────────────┐
│  hbReload Value  │  Frequency        │  Typical Use                 │
├──────────────────┼───────────────────┼──────────────────────────────┤
│  1               │  60 Hz (16.67ms)  │  Cursor animation, smooth    │
│  10              │  6 Hz (166ms)     │  Cursor blink                │
│  30              │  2 Hz (500ms)     │  Clock seconds update        │
│  60              │  1 Hz (1 second)  │  Auto-save timer             │
│  3600            │  1/min (60 sec)   │  Periodic cleanup            │
└──────────────────┴───────────────────┴──────────────────────────────┘
```

| Offset | Size | Name | Description |
|--------|------|------|-------------|
| $00 | 4 | hbNext | Link to next task |
| $04 | 2 | hbCount | Current countdown |
| $06 | 2 | hbReload | Reset value |
| $08 | 4 | hbAddr | Task routine address |

### Interrupt Vector Table

```
System Vector Organization:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Vector Table (Bank $E0, Low Memory):                              │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  Vector │ Number │ Address │ Description                   │   │
│   ├─────────┼────────┼─────────┼───────────────────────────────┤   │
│   │  COP    │  $01   │  $E003XX│ COP instruction trap          │   │
│   │  BRK    │  $02   │  $E003XX│ BRK instruction trap          │   │
│   │  ABORT  │  $03   │  $E003XX│ Abort (not used on IIGS)      │   │
│   │  NMI    │  $04   │  $E003XX│ Non-maskable interrupt        │   │
│   │  IRQ    │  $05   │  $E003XX│ Main interrupt dispatcher     │   │
│   ├─────────┼────────┼─────────┼───────────────────────────────┤   │
│   │  VBL    │  $06   │  ─►────►│ Vertical blank (60Hz)         │   │
│   │  1Sec   │  $07   │  ─►────►│ 1-second interrupt            │   │
│   │  Keybd  │  $08   │  ─►────►│ Keyboard data ready           │   │
│   │  ADB    │  $09   │  ─►────►│ ADB transaction complete      │   │
│   │  Sound  │  $0A   │  ─►────►│ Sound buffer interrupt        │   │
│   │  Desk   │  $0B   │  ─►────►│ Desk accessory                │   │
│   │  FlshBf │  $0C   │  ─►────►│ Flush buffer                  │   │
│   │  Mouse  │  $0D   │  ─►────►│ Mouse movement                │   │
│   │  ATalk  │  $0E   │  ─►────►│ AppleTalk                     │   │
│   │  Serial │  $0F   │  ─►────►│ Serial I/O                    │   │
│   └─────────┴────────┴─────────┴───────────────────────────────┘   │
│                                                                     │
│   Each vector is 4 bytes (bank/address long pointer)               │
│   SetVector installs custom handlers                               │
│   GetVector retrieves current handler address                      │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

Located in bank $E0 system area. Each vector is 4 bytes (long address).

### BRAM Memory Map

```
Battery RAM Layout (256 bytes):
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   $00-$0F: Slot and System Configuration                            │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  $00: Slot 1 - Serial Port 1 (Printer)                      │   │
│   │  $01: Slot 2 - Serial Port 2 (Modem)                        │   │
│   │  $02: Slot 3 - 80-column text (internal)                    │   │
│   │  $03: Slot 4 - Mouse (internal)                             │   │
│   │  $04: Slot 5 - SmartPort (internal)                         │   │
│   │  $05: Slot 6 - Disk II (internal)                           │   │
│   │  $06: Slot 7 - AppleTalk (internal)                         │   │
│   │  $07: (Reserved)                                            │   │
│   │  $08: Display - Border color, text mode, 40/80 col          │   │
│   │  $09: Sound - Volume (0-15), Pitch enable                   │   │
│   │  $0A: Language - 0=English, 1=French, 2=German, etc.        │   │
│   │  $0B: RAM Disk - Size (0=none, 1-8=64KB-512KB)              │   │
│   │  $0C: Speed - 0=Normal, 1=Fast                              │   │
│   │  $0D: Startup - Boot slot, startup options                  │   │
│   │  $0E-$0F: (Reserved)                                        │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   $10-$7F: Further system parameters (see note below)               │
│                                                                     │
│   $80-$FF: Also system-allocated, not an application area           │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  $80 AppleTalk node number, $81 GS/OS cache size            │   │
│   │  $FC-$FF checksum                                           │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

The clock is **not** stored in battery RAM. The clock chip keeps a binary
count of seconds; ReadTimeHex reads that count through the firmware and
derives the date and time fields from it by division (days = seconds div
86400, and so on), and WriteTimeHex performs the reverse conversion. Nothing
is stored in BCD. Apple's 1991-92 battery RAM allocation note lists
locations `$59`-`$69`, `$80`, `$81` and `$FC`-`$FF` in use by system
software; a RAM copy of battery RAM lives at `$E102C0`.

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0000 | noError | No error |
| $0301 | badInputErr | Bad input parameter |
| $0302 | noDevParamErr | No device for the input parameter |
| $0303 | taskInstlErr | Task already in the queue |
| $0304 | noSigTaskErr | No signature in the task header |
| $0305 | queueDmgdErr | Damaged heartbeat queue (fatal) |
| $0306 | taskNtFdErr | Task not in the queue |
| $0307 | firmTaskErr | Firmware task failed |
| $0308 | hbQueueBadErr | Damaged heartbeat queue (fatal) |
| $0309 | unCnctdDevErr | Dispatch to an unconnected device |
| $030B | idTagNtAvlErr | No ID tag available |
| $0380 | recordNotFound | Record not found (queue calls) |
| $0381 | badSignature | Bad queue-element signature |
| $0382 | alreadyInQueue | Element already in the queue |

## Usage Examples

### Heartbeat Task

```asm
; Install a heartbeat task that runs every second (60 ticks)
MyHeartbeat:
        DC.L    0               ; hbNext (filled by system)
        DC.W    60              ; hbCount (60 ticks)
        DC.W    60              ; hbReload
        DC.L    MyTask          ; hbAddr

        PushLong #MyHeartbeat
        _SetHeartBeat
        BCS @error

; ... later, remove it
        PushLong #MyHeartbeat
        _DelHeartBeat
        RTS

MyTask:
        ; Called every second
        ; Do periodic work here
        RTL
```

### Battery RAM Access

```asm
; Read current sound volume
        PushWord #$09           ; Sound config param
        _ReadBParam
        PullWord SoundVolume

; Set new volume
        PushWord #5             ; New volume (0-15)
        PushWord #$09           ; Sound config param
        _WriteBParam
```

### String Manipulation with Munger

```asm
; Find and replace "old" with "new" in string
        PushLong #MyString      ; Destination
        PushWord #0             ; Start at beginning
        PushWord #256           ; Max length
        PushLong #OldStr        ; Target to find
        PushWord #3             ; "old" length
        PushLong #NewStr        ; Replacement
        PushWord #3             ; "new" length
        _Munger
        PullWord ResultOffset   ; Where found/modified

OldStr: DC.B    "old"
NewStr: DC.B    "new"
```

## Cross-References

### Calls Made (External)

| Target | Purpose |
|--------|---------|
| Memory Manager | ID allocation |
| Sound Manager | SysBeep |

### Tools That Use Misc Tools

- All tools use GetNewID/DeleteID for memory ownership
- Event Manager uses vectors
- Applications use heartbeat tasks

---
*Documentation Version: 2.0*
